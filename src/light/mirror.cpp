#include "mirror.hpp"

#include "frame.hpp"

#include <algorithm>
#include <cmath>

namespace nvmen::light {

namespace {

constexpr float kFaintGlow = 0.08f;

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / std::max(b - a, 1e-6f), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

Vec3 mix(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

int quantise(float value, int levels) { return std::clamp(static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) * static_cast<float>(levels - 1))), 0, levels - 1); }

bool sameVec(Vec3 a, Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

bool sameLook(const render::Material &a, const render::Material &b) {
    const render::SurfaceLook &x = a.surface, &y = b.surface;
    const render::TerrainPalette &p = a.palette, &q = b.palette;
    return a.shading == b.shading && a.followsCamera == b.followsCamera && a.snap == b.snap && sameVec(x.tint, y.tint) && x.roughness == y.roughness &&
           x.metalness == y.metalness && sameVec(x.emissive, y.emissive) && x.emissiveIntensity == y.emissiveIntensity && x.uvScale.x == y.uvScale.x &&
           x.uvScale.y == y.uvScale.y && x.uvOffset.x == y.uvOffset.x && x.uvOffset.y == y.uvOffset.y && sameVec(p.grass, q.grass) &&
           sameVec(p.meadow, q.meadow) && sameVec(p.rock, q.rock) && sameVec(p.snow, q.snow) && sameVec(p.sand, q.sand) && p.snowLine == q.snowLine &&
           p.snowBlend == q.snowBlend && p.snowSlope == q.snowSlope && p.rockSlope == q.rockSlope && p.rockBlend == q.rockBlend &&
           p.sandHeight == q.sandHeight && p.waterLevel == q.waterLevel && a.look.kind == b.look.kind;
}

int levelFor(const render::TextureData &texture) {
    int level = 0;
    while (level + 1 < texture.levelCount() && texture.levelWidth(level) > 64) ++level;
    return level;
}

Vec4 sampleAt(const render::TextureData &texture, int level, float u, float v) {
    int w = texture.levelWidth(level), h = texture.levelHeight(level);
    float x = u * static_cast<float>(w) - 0.5f, y = v * static_cast<float>(h) - 0.5f;
    int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
    Vec4 a = texture.texel(level, x0, y0), b = texture.texel(level, x0 + 1, y0);
    Vec4 c = texture.texel(level, x0, y0 + 1), d = texture.texel(level, x0 + 1, y0 + 1);
    Vec4 top = a * (1 - fx) + b * fx, bottom = c * (1 - fx) + d * fx;
    return top * (1 - fy) + bottom * fy;
}

Vec3 rgb(Vec4 v) { return {v.x, v.y, v.z}; }

}

Vec3 terrainColour(const render::TerrainPalette &p, Vec3 position, Vec3 normal, float &roughness) {
    float upness = normal.y;
    Vec3 grass = mix(p.grass, p.meadow, 0.5f);
    float rockW = 1 - smooth(p.rockSlope - p.rockBlend, p.rockSlope + p.rockBlend, upness);
    float snowW = smooth(p.snowLine - p.snowBlend, p.snowLine + p.snowBlend, position.y) * smooth(p.snowSlope - 0.1f, p.snowSlope + 0.05f, upness);
    float above = position.y - p.waterLevel;
    float sandW = 1 - smooth(p.sandHeight * 0.4f, p.sandHeight, above);
    Vec3 albedo = mix(grass, p.rock * 0.92f, rockW);
    albedo = mix(albedo, p.sand, sandW * (1 - rockW * 0.6f));
    albedo = mix(albedo, p.snow * 0.97f, snowW);
    float wet = 1 - smooth(-0.3f, 0.5f, above);
    albedo = albedo * (1 - 0.5f * wet);
    roughness = (0.92f + (0.72f - 0.92f) * rockW);
    roughness = (roughness + (0.42f - roughness) * snowW) * (1 - 0.55f * wet);
    return albedo;
}

Vec3 sampleColour(const render::TextureData &texture, float u, float v) {
    if (texture.empty()) return {1, 1, 1};
    return rgb(sampleAt(texture, levelFor(texture), u, v));
}

Mirror::Mirror() {
    settings.mode = Mode::Hybrid;
    settings.denoise = true;
    settings.samplesPerFrame = 1;
    settings.maxBounces = 4;
}

void Mirror::start(const render::Camera &camera, const render::Environment &environment, int width, int height) {
    for (auto &[key, entry] : entries_) entry.seen = false;
    lights_.clear();
    camera_ = camera;
    Camera view;
    view.position = camera.position;
    view.target = camera.target;
    view.up = camera.up;
    view.verticalFov = camera.verticalFov;
    view.nearPlane = camera.nearPlane;
    view.farPlane = camera.farPlane;
    world_.camera = view;
    world_.settings.width = std::max(width, 1);
    world_.settings.height = std::max(height, 1);
    render::Daylight day = render::daylightFor(environment.sun, environment.atmosphere);
    Vec3 towards = environment.sun.direction();
    world_.sun.direction = towards;
    world_.sun.colour = day.sunRadiance;
    world_.sun.intensity = towards.y > -0.02f ? 1.0f : 0.0f;
    world_.sun.angularRadius = std::max(environment.atmosphere.discRadius * 0.5f, 0.002f);
    world_.sky.zenith = day.zenith;
    world_.sky.horizon = day.horizon;
    world_.sky.ground = day.ground;
    world_.sky.intensity = 1;
    world_.sky.clouds = 0;
    world_.sky.glow = 0;
    world_.points.clear();
}

bool Mirror::wants(std::uint64_t key, std::int64_t revision, const render::Material &material) const {
    auto found = entries_.find(key);
    if (found == entries_.end()) return true;
    return found->second.revision != revision || !sameLook(found->second.material, material);
}

int Mirror::materialFor(bool water, float roughness, float metalness, Vec3 emission) {
    bool glowing = emission.x > 0 || emission.y > 0 || emission.z > 0;
    int r = quantise(roughness, 32), m = quantise(metalness, 8);
    std::uint64_t key = (water ? 1ull : 0ull) | (static_cast<std::uint64_t>(r) << 1) | (static_cast<std::uint64_t>(m) << 6);
    if (glowing) {
        auto bits = [](float f) { return static_cast<std::uint64_t>(std::clamp(std::lround(f * 64.0f), 0l, 65535l)); };
        key |= (1ull << 9) | (bits(emission.x) << 10) | (bits(emission.y) << 26) | (bits(emission.z) << 42);
    }
    auto found = materials_.find(key);
    if (found != materials_.end()) return found->second;
    Material made;
    made.colour = {1, 1, 1};
    made.roughness = std::max(static_cast<float>(r) / 31.0f, 0.02f);
    made.metallic = static_cast<float>(m) / 7.0f;
    made.emission = emission;
    if (water) {
        made.colour = {0.92f, 0.97f, 0.98f};
        made.roughness = 0.05f;
        made.metallic = 0;
        made.transmission = 1;
        made.ior = 1.333f;
    }
    int index = world_.addMaterial(made);
    materials_[key] = index;
    return index;
}

void Mirror::build(std::uint64_t key, std::int64_t revision, const render::MeshData &data, const render::Material &material, const render::TextureData *albedo,
                   const render::TextureData *orm, const render::TextureData *emissive) {
    Entry &entry = entries_[key];
    entry.revision = revision;
    entry.material = material;
    entry.water = material.shading == render::Shading::Water;
    std::size_t vertices = data.vertexCount();
    std::size_t indices = data.indexCount() - data.indexCount() % 3;
    bool terrain = material.shading == render::Shading::Terrain;
    const render::SurfaceLook &look = material.surface;
    bool surfaced = data.hasSurface();
    bool mapped = surfaced && ((albedo && !albedo->empty()) || (orm && !orm->empty()));
    Vec3 glow = look.emissive * look.emissiveIntensity;
    if (emissive && !emissive->empty() && look.emissiveIntensity > 0) {
        glow = glow * rgb(emissive->average(std::max(emissive->levelCount() - 1, 0)));
        if (0.2126f * glow.x + 0.7152f * glow.y + 0.0722f * glow.z < kFaintGlow) glow = {};
    }
    Mesh mesh;
    mesh.positions.resize(vertices);
    mesh.normals.resize(vertices);
    mesh.colours.resize(vertices);
    std::vector<float> roughness(vertices), metalness(vertices);
    Mat4 placed = Transform().matrix();
    for (std::size_t i = 0; i < vertices; ++i) {
        const float *v = data.vertices.data() + i * render::kVertexFloats;
        Vec3 p{v[0], v[1], v[2]};
        Vec3 n{v[3], v[4], v[5]};
        float len = length(n);
        n = len > 1e-8f ? n / len : Vec3{0, 1, 0};
        Vec3 colour{v[6], v[7], v[8]};
        float rough = v[9], metal = v[10];
        if (terrain) {
            float terrainRough = rough;
            colour = colour * terrainColour(material.palette, placed.transformPoint(p), n, terrainRough);
            rough = terrainRough;
            metal = 0;
        } else if (!entry.water) {
            colour = colour * look.tint;
            rough *= look.roughness;
            metal *= look.metalness;
            if (mapped) {
                const float *s = data.surface.data() + i * render::kSurfaceFloats;
                float u = s[0] * look.uvScale.x + look.uvOffset.x, w = s[1] * look.uvScale.y + look.uvOffset.y;
                if (albedo && !albedo->empty()) colour = colour * sampleColour(*albedo, u, w);
                if (orm && !orm->empty()) {
                    Vec3 o = sampleColour(*orm, u, w);
                    rough *= o.y;
                    metal *= o.z;
                }
            }
        }
        mesh.positions[i] = p;
        mesh.normals[i] = n;
        mesh.colours[i] = {std::clamp(colour.x, 0.0f, 1.0f), std::clamp(colour.y, 0.0f, 1.0f), std::clamp(colour.z, 0.0f, 1.0f)};
        roughness[i] = std::clamp(rough, 0.0f, 1.0f);
        metalness[i] = std::clamp(metal, 0.0f, 1.0f);
    }
    mesh.indices.reserve(indices);
    mesh.materials.reserve(indices / 3);
    for (std::size_t t = 0; t + 2 < indices; t += 3) {
        std::uint32_t a = data.indices[t], b = data.indices[t + 1], c = data.indices[t + 2];
        if (a >= vertices || b >= vertices || c >= vertices) continue;
        mesh.indices.insert(mesh.indices.end(), {a, b, c});
        float r = (roughness[a] + roughness[b] + roughness[c]) / 3, m = (metalness[a] + metalness[b] + metalness[c]) / 3;
        mesh.materials.push_back(static_cast<std::uint32_t>(materialFor(entry.water, r, m, glow)));
    }
    if (entry.mesh < 0) {
        entry.mesh = world_.addMesh(mesh);
        entry.instance = world_.addInstance(entry.mesh, Transform().matrix());
    } else if (entry.vertices == vertices && entry.indices == mesh.indices.size() && mesh.indices == world_.mesh(entry.mesh).indices &&
               mesh.materials == world_.mesh(entry.mesh).materials) {
        world_.updateMesh(entry.mesh, mesh.positions, mesh.normals);
    } else {
        world_.replaceMesh(entry.mesh, mesh);
    }
    entry.vertices = vertices;
    entry.indices = mesh.indices.size();
    world_.setPrimary(entry.instance, !entry.water);
}

void Mirror::place(std::uint64_t key, const Transform &transform, bool visible, bool castsShadow) {
    auto found = entries_.find(key);
    if (found == entries_.end() || found->second.instance < 0) return;
    Entry &entry = found->second;
    entry.seen = true;
    Mat4 matrix = transform.matrix();
    nvmen::Vec2 offset = render::anchor(entry.material, camera_);
    if (offset.x != 0 || offset.y != 0) matrix = Mat4::translation({offset.x, 0, offset.y}) * matrix;
    world_.setTransform(entry.instance, matrix);
    bool blended = entry.material.look.kind != render::LookKind::None && render::blendOf(entry.material.look.kind) != render::Blend::Opaque;
    world_.setVisible(entry.instance, visible && !blended && (castsShadow || entry.water) && entry.indices > 0);
}

void Mirror::addLight(const LocalLight &light) {
    if (lights_.size() < static_cast<std::size_t>(kMaxLocals)) lights_.push_back(light);
}

int Mirror::instanceOf(std::uint64_t key) const {
    auto found = entries_.find(key);
    return found == entries_.end() ? -1 : found->second.instance;
}

void Mirror::finish() {
    for (auto &[key, entry] : entries_)
        if (!entry.seen && entry.instance >= 0) world_.setVisible(entry.instance, false);
    Settings next = settings;
    next.width = world_.settings.width;
    next.height = world_.settings.height;
    next.environmentScale = environmentScale;
    world_.settings = next;
    world_.locals = lights_;
    if (started_) world_.advance();
    started_ = true;
    world_.commit();
}

}
