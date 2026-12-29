#include "world.hpp"

#include "shaders/layout.shade"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace nvmen::light {

namespace {

std::atomic<std::uint64_t> versions{1};

std::uint64_t nextVersion() { return versions.fetch_add(1) + 1; }

struct MeshEntry {
    Mesh mesh;
    Bvh bvh;
    std::vector<Bounds3> bounds;
    bool rebuild = true;
    bool refit = false;
    std::uint64_t version = nextVersion();
    std::uint64_t cachedVersion = 0;
    std::uint64_t cachedMaterials = 0;
    int mask = 0;
    std::vector<std::uint32_t> emissive;
    std::vector<float> openness;
};

struct InstanceEntry {
    int mesh = 0;
    Mat4 transform;
    Mat4 previous;
    bool visible = true;
    bool fresh = true;
    int mask = 0;
    bool primary = true;
};

Vec4 v4(Vec3 v, float w) { return {v.x, v.y, v.z, w}; }

void rows(std::vector<Vec4> &out, const Mat4 &m) {
    for (int r = 0; r < 3; ++r) out.push_back({m.at(r, 0), m.at(r, 1), m.at(r, 2), m.at(r, 3)});
}

std::uint32_t mix(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float luminance(Vec3 c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }

float packTint(Vec3 c) {
    auto channel = [](float v) { return static_cast<std::uint32_t>(std::lround(std::sqrt(std::clamp(v, 0.0f, 1.0f)) * 255.0f)); };
    std::uint32_t packed = (channel(c.x) << 16) | (channel(c.y) << 8) | channel(c.z);
    return static_cast<float>(packed == 0 ? 1u : packed);
}

constexpr float kWhiteTint = 16777215.0f;

}

struct World::State {
    std::vector<Material> materials;
    std::vector<MeshEntry> meshes;
    std::vector<InstanceEntry> instances;
    std::vector<MeshRange> ranges;
    Bvh top;
    Packed packed;
    bool topology = true;
    bool geometry = true;
    std::vector<Vec4> lastScene;
    std::uint64_t run = 0;
    std::uint32_t accumulated = 0;
    std::uint32_t frames = 0;
    std::uint64_t changes = 0;
    bool touched = true;
    Mat4 previousViewProjection;
    bool havePrevious = false;
    double buildMilliseconds = 0;
    std::uint64_t materialVersion = 1;
};

World::World() : state_(std::make_shared<State>()) {}

int World::addMaterial(const Material &material) {
    state_->materials.push_back(material);
    state_->touched = true;
    ++state_->materialVersion;
    return static_cast<int>(state_->materials.size()) - 1;
}

void World::setMaterial(int index, const Material &material) {
    state_->materials.at(index) = material;
    state_->touched = true;
    ++state_->materialVersion;
}

void World::replaceMesh(int mesh, const Mesh &replacement) {
    if (replacement.indices.size() % 3 != 0 || replacement.materials.size() != replacement.triangles() ||
        replacement.normals.size() != replacement.positions.size() || (!replacement.colours.empty() && replacement.colours.size() != replacement.positions.size()))
        throw std::invalid_argument("a mesh needs whole triangles, one material per triangle and one normal per position");
    auto &entry = state_->meshes.at(mesh);
    if (replacement.positions.size() != entry.mesh.positions.size()) entry.openness.clear();
    entry.mesh = replacement;
    entry.rebuild = true;
    entry.refit = false;
    entry.version = nextVersion();
    state_->topology = true;
    state_->geometry = true;
}

void World::setMask(int instance, int mask) {
    auto &entry = state_->instances.at(instance);
    if (entry.mask == mask) return;
    entry.mask = mask;
    state_->geometry = true;
}

void World::setPrimary(int instance, bool seen) {
    auto &entry = state_->instances.at(instance);
    if (entry.primary == seen) return;
    entry.primary = seen;
    state_->geometry = true;
}

int World::addMesh(const Mesh &mesh) {
    if (mesh.indices.size() % 3 != 0 || mesh.materials.size() != mesh.triangles() || mesh.normals.size() != mesh.positions.size() ||
        (!mesh.colours.empty() && mesh.colours.size() != mesh.positions.size()))
        throw std::invalid_argument("a mesh needs whole triangles, one material per triangle and one normal per position");
    MeshEntry entry;
    entry.mesh = mesh;
    state_->meshes.push_back(std::move(entry));
    state_->topology = true;
    return static_cast<int>(state_->meshes.size()) - 1;
}

int World::addInstance(int mesh, const Mat4 &transform) {
    InstanceEntry entry;
    entry.mesh = mesh;
    entry.transform = transform;
    entry.previous = transform;
    state_->instances.push_back(entry);
    state_->geometry = true;
    return static_cast<int>(state_->instances.size()) - 1;
}

void World::setTransform(int instance, const Mat4 &transform) {
    auto &entry = state_->instances.at(instance);
    if (entry.transform.m == transform.m) return;
    entry.transform = transform;
    state_->geometry = true;
}

void World::setVisible(int instance, bool visible) {
    auto &entry = state_->instances.at(instance);
    if (entry.visible == visible) return;
    entry.visible = visible;
    state_->geometry = true;
}

void World::updateMesh(int mesh, const std::vector<Vec3> &positions, const std::vector<Vec3> &normals, bool rebuild) {
    auto &entry = state_->meshes.at(mesh);
    if (positions.size() != entry.mesh.positions.size() || normals.size() != entry.mesh.normals.size())
        throw std::invalid_argument("an updated mesh keeps its vertex count");
    entry.mesh.positions = positions;
    entry.mesh.normals = normals;
    if (rebuild) {
        entry.rebuild = true;
        state_->topology = true;
    } else {
        entry.refit = true;
    }
    entry.version = nextVersion();
    state_->geometry = true;
}

Material World::material(int index) const { return state_->materials.at(index); }
const Mesh &World::mesh(int index) const { return state_->meshes.at(index).mesh; }
Mat4 World::transform(int instance) const { return state_->instances.at(instance).transform; }
int World::meshCount() const { return static_cast<int>(state_->meshes.size()); }
int World::instanceCount() const { return static_cast<int>(state_->instances.size()); }
int World::materialCount() const { return static_cast<int>(state_->materials.size()); }
const Packed &World::packed() const { return state_->packed; }
const Bvh &World::top() const { return state_->top; }
const Bvh &World::bottom(int mesh) const { return state_->meshes.at(mesh).bvh; }
MeshRange World::range(int mesh) const { return state_->ranges.at(mesh); }
std::uint64_t World::changes() const { return state_->changes; }
void World::touch() { state_->touched = true; }
double World::lastBuildMilliseconds() const { return state_->buildMilliseconds; }

std::uint64_t World::meshVersion(int mesh) const { return state_->meshes.at(mesh).version; }
int World::meshOfInstance(int instance) const { return state_->instances.at(instance).mesh; }

namespace {
Block blockOf(const std::vector<Vec4> &v) { return {v.empty() ? nullptr : &v[0].x, v.size()}; }
}

Block World::nodeBlock() const { return blockOf(state_->packed.nodes); }
Block World::triangleBlock() const { return blockOf(state_->packed.triangles); }
Block World::normalBlock() const { return blockOf(state_->packed.normals); }
Block World::instanceBlock() const { return blockOf(state_->packed.instances); }
Block World::materialBlock() const { return blockOf(state_->packed.materials); }
Block World::lightBlock() const { return blockOf(state_->packed.lights); }
Block World::localBlock() const { return blockOf(state_->packed.locals); }
Block World::opennessBlock() const { return blockOf(state_->packed.openness); }

void World::setOpenness(int mesh, const std::vector<float> &values) {
    auto &entry = state_->meshes.at(mesh);
    if (!values.empty() && values.size() != entry.mesh.positions.size()) throw std::invalid_argument("openness needs one value per position");
    entry.openness = values;
    entry.refit = true;
    state_->geometry = true;
}
Block World::frameBlock() const { return blockOf(state_->packed.frame); }
std::uint64_t World::geometryVersion() const { return state_->packed.geometryVersion; }
std::uint64_t World::topologyVersion() const { return state_->packed.topologyVersion; }
std::uint64_t World::surfaceVersion() const { return state_->packed.surfaceVersion; }
int World::topNodeCount() const { return static_cast<int>(state_->packed.topNodes); }
int World::packedInstanceCount() const { return static_cast<int>(state_->packed.instanceCount); }
std::uint32_t World::accumulated() const { return state_->accumulated; }

std::uint64_t World::triangles() const {
    std::uint64_t total = 0;
    for (const auto &entry : state_->instances)
        if (entry.visible) total += state_->meshes[entry.mesh].mesh.triangles();
    return total;
}

Mat4 World::viewProjection() const {
    float aspect = static_cast<float>(settings.width) / static_cast<float>(std::max(settings.height, 1));
    return Mat4::perspective(camera.verticalFov, aspect, camera.nearPlane, camera.farPlane, ClipDepth::ZeroToOne) *
           Mat4::lookAt(camera.position, camera.target, camera.up);
}

Mat4 World::previousViewProjection() const { return state_->havePrevious ? state_->previousViewProjection : viewProjection(); }

void World::commit() {
    State &s = *state_;
    auto started = std::chrono::steady_clock::now();
    for (auto &entry : s.meshes) {
        const Mesh &m = entry.mesh;
        if (entry.rebuild || entry.refit) {
            entry.bounds.resize(m.triangles());
            for (std::size_t t = 0; t < m.triangles(); ++t)
                entry.bounds[t] = triangleBounds(m.positions[m.indices[3 * t]], m.positions[m.indices[3 * t + 1]], m.positions[m.indices[3 * t + 2]]);
        }
        if (entry.rebuild) {
            entry.version = nextVersion();
            entry.bvh = Bvh::build(entry.bounds);
            entry.rebuild = false;
            entry.refit = false;
        }
    }
    Packed &p = s.packed;
    if (s.topology) {
        p.nodes.clear();
        p.triangles.clear();
        p.normals.clear();
        p.openness.clear();
        s.ranges.clear();
        for (auto &entry : s.meshes) {
            MeshRange range;
            range.rootNode = static_cast<std::uint32_t>(p.nodes.size() / NODE_TEXELS);
            range.firstTriangle = static_cast<std::uint32_t>(p.triangles.size() / TRIANGLE_TEXELS);
            range.triangleCount = static_cast<std::uint32_t>(entry.mesh.triangles());
            s.ranges.push_back(range);
            p.nodes.resize(p.nodes.size() + entry.bvh.nodes.size() * NODE_TEXELS);
            p.triangles.resize(p.triangles.size() + range.triangleCount * TRIANGLE_TEXELS);
            p.normals.resize(p.normals.size() + range.triangleCount * TRIANGLE_TEXELS);
            p.openness.resize(p.openness.size() + range.triangleCount);
            entry.refit = true;
        }
    }
    std::size_t blasNodes = 0;
    bool reshaped = s.topology;
    for (std::size_t i = 0; i < s.meshes.size(); ++i) {
        auto &entry = s.meshes[i];
        const MeshRange &range = s.ranges[i];
        blasNodes += entry.bvh.nodes.size();
        if (!entry.refit) continue;
        reshaped = true;
        if (!s.topology) entry.bvh.refit(entry.bounds);
        const Mesh &m = entry.mesh;
        bool tinted = !m.colours.empty();
        bool open = entry.openness.size() == m.positions.size();
        for (std::size_t k = 0; k < entry.bvh.order.size(); ++k) {
            std::uint32_t t = entry.bvh.order[k];
            std::size_t at = (range.firstTriangle + k) * TRIANGLE_TEXELS;
            p.openness[range.firstTriangle + k] = open ? Vec4{entry.openness[m.indices[3 * t]], entry.openness[m.indices[3 * t + 1]], entry.openness[m.indices[3 * t + 2]], 0}
                                                       : Vec4{1, 1, 1, 0};
            for (int c = 0; c < 3; ++c) {
                std::uint32_t vertex = m.indices[3 * t + c];
                p.triangles[at + c] = v4(m.positions[vertex], c == 0 ? static_cast<float>(m.materials[t]) : 0.0f);
                p.normals[at + c] = v4(m.normals[vertex], tinted ? packTint(m.colours[vertex]) : kWhiteTint);
            }
        }
        for (std::size_t n = 0; n < entry.bvh.nodes.size(); ++n) {
            Node node = entry.bvh.nodes[n];
            float first = node.leaf() ? static_cast<float>(range.firstTriangle + static_cast<std::uint32_t>(node.first))
                                      : static_cast<float>(range.rootNode + static_cast<std::uint32_t>(node.first));
            std::size_t at = (range.rootNode + n) * NODE_TEXELS;
            p.nodes[at] = v4(node.lower, first);
            p.nodes[at + 1] = v4(node.upper, static_cast<float>(node.count));
        }
        entry.refit = false;
    }
    if (s.topology) p.topologyVersion = nextVersion();
    if (reshaped) p.surfaceVersion = nextVersion();
    if (s.topology || s.geometry) p.geometryVersion = nextVersion();

    std::vector<int> visible;
    std::vector<Bounds3> instanceBounds;
    for (std::size_t i = 0; i < s.instances.size(); ++i) {
        const auto &entry = s.instances[i];
        if (!entry.visible || s.meshes[entry.mesh].bvh.empty()) continue;
        visible.push_back(static_cast<int>(i));
        instanceBounds.push_back(transformBounds(entry.transform, s.meshes[entry.mesh].bvh.nodes[0].bounds()));
    }
    BuildOptions topOptions;
    topOptions.leafSize = 1;
    topOptions.maxLeafSize = 1;
    topOptions.parallel = false;
    s.top = Bvh::build(instanceBounds, topOptions);
    p.nodes.resize(blasNodes * NODE_TEXELS);
    std::uint32_t topRoot = static_cast<std::uint32_t>(blasNodes);
    p.topNodes = static_cast<std::uint32_t>(s.top.nodes.size());
    for (const Node &node : s.top.nodes) {
        float first = node.leaf() ? static_cast<float>(node.first) : static_cast<float>(topRoot + static_cast<std::uint32_t>(node.first));
        p.nodes.push_back(v4(node.lower, first));
        p.nodes.push_back(v4(node.upper, static_cast<float>(node.count)));
    }
    p.instances.clear();
    p.lights.clear();
    std::vector<float> powers;
    bool dielectric = false;
    for (auto &entry : s.meshes) {
        if (entry.cachedVersion == entry.version && entry.cachedMaterials == s.materialVersion) continue;
        const Mesh &m = entry.mesh;
        entry.mask = 0;
        entry.emissive.clear();
        for (std::size_t t = 0; t < m.triangles(); ++t) {
            const Material &material = s.materials.at(m.materials[t]);
            entry.mask |= material.transmission > 0 ? MASK_CLEAR : MASK_SOLID;
            if (luminance(material.emission) > 0) entry.emissive.push_back(static_cast<std::uint32_t>(t));
        }
        entry.cachedVersion = entry.version;
        entry.cachedMaterials = s.materialVersion;
    }
    for (std::uint32_t k : s.top.order) {
        const auto &entry = s.instances[visible[k]];
        const MeshRange &range = s.ranges[entry.mesh];
        const MeshEntry &owner = s.meshes[entry.mesh];
        Mat4 inverse = entry.transform.inverse().value_or(Mat4{});
        rows(p.instances, entry.transform);
        rows(p.instances, inverse);
        rows(p.instances, entry.fresh ? entry.transform : entry.previous);
        p.instances.push_back({static_cast<float>(range.rootNode), static_cast<float>(range.firstTriangle), static_cast<float>(range.triangleCount),
                               static_cast<float>(visible[k])});
        std::size_t maskTexel = p.instances.size();
        p.instances.push_back({static_cast<float>(entry.mesh), 0, entry.primary ? 0.0f : 1.0f, 0});
        p.instances.push_back({});
        const Mesh &m = owner.mesh;
        int mask = entry.mask != 0 ? entry.mask : owner.mask;
        if ((mask & MASK_CLEAR) != 0) dielectric = true;
        for (std::uint32_t t : owner.emissive) {
            const Material &material = s.materials.at(m.materials[t]);
            Vec3 a = entry.transform.transformPoint(m.positions[m.indices[3 * t]]);
            Vec3 b = entry.transform.transformPoint(m.positions[m.indices[3 * t + 1]]);
            Vec3 c = entry.transform.transformPoint(m.positions[m.indices[3 * t + 2]]);
            float area = 0.5f * length(cross(b - a, c - a));
            if (area <= 0) continue;
            float power = luminance(material.emission) * area;
            powers.push_back(power);
            p.lights.push_back(v4(a, 0));
            p.lights.push_back(v4(b, area));
            p.lights.push_back(v4(c, power));
            p.lights.push_back(v4(material.emission, 0));
        }
        p.instances[maskTexel].y = static_cast<float>(mask);
    }
    double totalPower = 0;
    for (float power : powers) totalPower += power;
    double running = 0;
    for (std::size_t i = 0; i < powers.size(); ++i) {
        running += powers[i];
        p.lights[i * LIGHT_TEXELS].w = static_cast<float>(running / totalPower);
    }
    if (!powers.empty()) p.lights[(powers.size() - 1) * LIGHT_TEXELS].w = 1;
    p.lightCount = static_cast<std::uint32_t>(powers.size());
    p.instanceCount = static_cast<std::uint32_t>(s.top.order.size());
    p.triangleCount = static_cast<std::uint32_t>(p.triangles.size() / TRIANGLE_TEXELS);

    p.locals.clear();
    int localCount = std::min<int>(static_cast<int>(locals.size()), kMaxLocals);
    for (int i = 0; i < localCount; ++i) {
        const LocalLight &l = locals[static_cast<std::size_t>(i)];
        Vec3 axis = length(l.direction) > 1e-6f ? normalize(l.direction) : Vec3{0, -1, 0};
        Vec3 side = l.right - axis * dot(l.right, axis);
        side = length(side) > 1e-6f ? normalize(side) : normalize(cross(axis, std::fabs(axis.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}));
        p.locals.push_back(v4(l.position, static_cast<float>(static_cast<int>(l.kind))));
        p.locals.push_back(v4(axis, l.range));
        p.locals.push_back(v4(l.radiance, std::max(l.radius, 0.0f)));
        p.locals.push_back(v4(side, std::max(l.width, 1e-4f)));
        p.locals.push_back({std::max(l.height, 1e-4f), l.cosInner, l.cosOuter, (l.twoSided ? 1.0f : 0.0f) + (l.shadows ? 2.0f : 0.0f)});
    }
    p.localCount = static_cast<std::uint32_t>(localCount);

    p.materials.clear();
    for (const Material &m : s.materials) {
        p.materials.push_back(v4(m.colour, m.roughness));
        p.materials.push_back(v4(m.emission, m.metallic));
        p.materials.push_back({m.transmission, m.ior, m.caustics, m.specular});
    }

    std::vector<Vec4> scene(kFrameSize);
    float aspect = static_cast<float>(settings.width) / static_cast<float>(std::max(settings.height, 1));
    Vec3 forward = normalize(camera.target - camera.position);
    Vec3 right = normalize(cross(forward, camera.up));
    Vec3 up = cross(right, forward);
    scene[F_CAMERA_POSITION] = v4(camera.position, std::tan(camera.verticalFov * 0.5f));
    scene[F_CAMERA_FORWARD] = v4(forward, aspect);
    scene[F_CAMERA_RIGHT] = v4(right, static_cast<float>(settings.width));
    scene[F_CAMERA_UP] = v4(up, static_cast<float>(settings.height));
    float cosSun = std::cos(sun.angularRadius);
    float solid = 2 * kPi * (1 - cosSun);
    bool sunOn = sun.intensity > 0;
    scene[F_SUN_DIRECTION] = v4(normalize(sun.direction), cosSun);
    scene[F_SUN_RADIANCE] = v4(sun.colour * (sun.intensity / std::max(solid, 1e-9f)), sunOn ? 1.0f : 0.0f);
    scene[F_SKY_ZENITH] = v4(sky.zenith * sky.intensity, sky.clouds);
    scene[F_SKY_HORIZON] = v4(sky.horizon * sky.intensity, sky.glow);
    scene[F_SKY_GROUND] = v4(sky.ground * sky.intensity, sky.ambient);
    int pointCount = std::min<int>(static_cast<int>(points.size()), MAX_POINT_LIGHTS);
    scene[F_COUNTS] = {static_cast<float>(p.lightCount), static_cast<float>(totalPower), static_cast<float>(pointCount), dielectric ? 1.0f : 0.0f};
    scene[F_SAMPLING] = {0, static_cast<float>(settings.maxBounces), 0, static_cast<float>(std::max(settings.samplesPerFrame, 1))};
    scene[F_CONTROL] = {settings.exposure, static_cast<float>(settings.rouletteStart), static_cast<float>(static_cast<int>(settings.mode)),
                        static_cast<float>(topRoot)};
    for (int i = 0; i < pointCount; ++i) {
        scene[F_POINT_LIGHTS + 2 * i] = v4(points[i].position, points[i].radius);
        scene[F_POINT_LIGHTS + 2 * i + 1] = v4(points[i].colour * points[i].intensity, 0);
    }
    Mat4 vp = viewProjection();
    for (int r = 0; r < 4; ++r) scene[F_VIEW_PROJECTION + r] = {vp.at(r, 0), vp.at(r, 1), vp.at(r, 2), vp.at(r, 3)};
    scene[F_SIZES] = {static_cast<float>(p.triangleCount), static_cast<float>(p.instanceCount), static_cast<float>(p.nodes.size() / NODE_TEXELS),
                      static_cast<float>(p.topNodes)};
    scene[F_DENOISE] = {settings.denoise ? 1.0f : 0.0f, static_cast<float>(settings.denoiseUntil), settings.indirectLimit, 0};
    scene[F_TRACE] = {settings.shadows ? 1.0f : 0.0f, settings.occlusion ? 1.0f : 0.0f, settings.indirect ? 1.0f : 0.0f, settings.reflections ? 1.0f : 0.0f};
    scene[F_TRACE_SHAPE] = {std::max(settings.occlusionRadius, 1e-3f), settings.roughnessCutoff, std::max(settings.softness, 0.0f), settings.environmentScale};
    auto every = [](int n) { return n >= 4 ? 4.0f : (n >= 2 ? 2.0f : 1.0f); };
    scene[F_TRACE_EVERY] = {every(settings.indirectEvery), every(settings.reflectionEvery), every(settings.occlusionEvery), 0};
    if (sunOn && !s.top.empty()) {
        Bounds3 all = s.top.nodes[0].bounds();
        Vec3 extent = all.upper - all.lower;
        float half = std::clamp(0.5f * std::max(extent.x, extent.z), 4.0f, kSunMapReach);
        Vec3 z = normalize(sun.direction);
        Vec3 x = normalize(cross(std::fabs(z.y) < 0.99f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}, z));
        Vec3 y = cross(z, x);
        Vec3 centre = camera.position + forward * (half * 0.8f);
        float texel = 2 * half / static_cast<float>(kSunMapSize);
        float cx = std::floor(dot(x, centre) / texel) * texel, cy = std::floor(dot(y, centre) / texel) * texel;
        float depth = 0;
        for (int c = 0; c < 8; ++c) {
            Vec3 corner{(c & 1) ? all.upper.x : all.lower.x, (c & 2) ? all.upper.y : all.lower.y, (c & 4) ? all.upper.z : all.lower.z};
            depth = std::max(depth, std::fabs(dot(z, corner - centre)));
        }
        depth += 1;
        float cz = dot(z, centre);
        scene[F_SUN_SHADOW] = v4(x * (1 / half), -cx / half);
        scene[F_SUN_SHADOW + 1] = v4(y * (1 / half), -cy / half);
        scene[F_SUN_SHADOW + 2] = v4(z * (-0.5f / depth), (cz + depth) * (0.5f / depth));
        scene[F_SUN_SHADOW + 3] = {texel, static_cast<float>(kSunMapSize), 1, 0};
    }
    scene[F_LOCALS] = {static_cast<float>(localCount), settings.environment ? 1.0f : 0.0f, std::max(settings.environmentLevels, 1.0f), 0};
    float spacing = settings.probeSpacing;
    if (spacing <= 0) {
        float extent = 32;
        if (!s.top.empty()) {
            Bounds3 all = s.top.nodes[0].bounds();
            Vec3 size = all.upper - all.lower;
            extent = std::max(size.x, size.z);
        }
        spacing = std::exp2(std::round(std::log2(std::clamp(extent / static_cast<float>(kProbeColumns), 0.5f, 64.0f))));
    }
    Vec3 cell{std::floor(camera.position.x / spacing) - static_cast<float>(kProbeColumns / 2), std::floor(camera.position.y / spacing) - static_cast<float>(kProbeRows / 2),
              std::floor(camera.position.z / spacing) - static_cast<float>(kProbeLayers / 2)};
    scene[F_PROBE_ORIGIN] = v4(cell, spacing);
    scene[F_PROBE_GRID] = {static_cast<float>(kProbeColumns), static_cast<float>(kProbeRows), static_cast<float>(kProbeLayers), static_cast<float>(kProbeRays)};

    bool changed = s.topology || s.geometry || s.touched || scene != s.lastScene;
    if (changed) {
        ++s.run;
        ++s.changes;
        s.accumulated = 0;
        s.lastScene = scene;
    }
    Mat4 previous = previousViewProjection();
    for (int r = 0; r < 4; ++r) scene[F_PREVIOUS_VIEW_PROJECTION + r] = {previous.at(r, 0), previous.at(r, 1), previous.at(r, 2), previous.at(r, 3)};
    std::uint32_t seed = mix(settings.seed * 0x9e3779b9u + static_cast<std::uint32_t>(s.run) * 0x85ebca6bu + 0x165667b1u) & 0xffffffu;
    scene[F_SAMPLING].x = static_cast<float>(s.accumulated);
    scene[F_SAMPLING].z = static_cast<float>(seed);
    scene[F_PROGRESS] = {static_cast<float>(s.accumulated), 0, static_cast<float>(s.frames & 0xffffffu), static_cast<float>(s.run & 0xffffffu)};
    int interval = std::max(settings.probeInterval, 1);
    scene[F_PROBE_CONTROL] = {std::pow(0.97f, static_cast<float>(interval)), settings.indirect ? 1.0f : 0.0f, static_cast<float>(s.frames & 0xffffffu),
                              static_cast<float>(interval)};
    p.frame = scene;
    s.topology = false;
    s.geometry = false;
    s.touched = false;
    s.buildMilliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

void World::advance() {
    State &s = *state_;
    ++s.accumulated;
    ++s.frames;
    s.previousViewProjection = viewProjection();
    s.havePrevious = true;
    for (auto &entry : s.instances) {
        entry.previous = entry.transform;
        entry.fresh = false;
    }
}

Mesh quadMesh(Vec3 corner, Vec3 u, Vec3 v, std::uint32_t material) {
    Mesh m;
    Vec3 n = normalize(cross(u, v));
    m.positions = {corner, corner + u, corner + u + v, corner + v};
    m.normals = {n, n, n, n};
    m.indices = {0, 1, 2, 0, 2, 3};
    m.materials = {material, material};
    return m;
}

Mesh gridMesh(Vec3 corner, Vec3 u, Vec3 v, int columns, int rows, std::uint32_t material) {
    Mesh m;
    Vec3 n = normalize(cross(u, v));
    for (int j = 0; j <= rows; ++j)
        for (int i = 0; i <= columns; ++i) {
            m.positions.push_back(corner + u * (static_cast<float>(i) / static_cast<float>(columns)) + v * (static_cast<float>(j) / static_cast<float>(rows)));
            m.normals.push_back(n);
        }
    auto at = [&](int i, int j) { return static_cast<std::uint32_t>(j * (columns + 1) + i); };
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < columns; ++i) {
            m.indices.insert(m.indices.end(), {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i, j + 1)});
            m.materials.push_back(material);
            m.materials.push_back(material);
        }
    return m;
}

void append(Mesh &into, const Mesh &from) {
    std::uint32_t base = static_cast<std::uint32_t>(into.positions.size());
    into.positions.insert(into.positions.end(), from.positions.begin(), from.positions.end());
    into.normals.insert(into.normals.end(), from.normals.begin(), from.normals.end());
    for (std::uint32_t i : from.indices) into.indices.push_back(base + i);
    into.materials.insert(into.materials.end(), from.materials.begin(), from.materials.end());
}

Mesh boxMesh(Vec3 lower, Vec3 upper, std::uint32_t material, bool inward) {
    Mesh m;
    Vec3 e = upper - lower;
    Vec3 x{e.x, 0, 0}, y{0, e.y, 0}, z{0, 0, e.z};
    struct Face {
        Vec3 corner, u, v;
    };
    Face faces[6] = {{lower, z, y}, {lower + x, y, z}, {lower, x, z}, {lower + y, z, x}, {lower, y, x}, {lower + z, x, y}};
    for (const Face &f : faces) append(m, inward ? quadMesh(f.corner, f.v, f.u, material) : quadMesh(f.corner, f.u, f.v, material));
    return m;
}

Mesh sphereMesh(Vec3 centre, float radius, int segments, int rings, std::uint32_t material) {
    Mesh m;
    for (int j = 0; j <= rings; ++j) {
        float theta = kPi * static_cast<float>(j) / static_cast<float>(rings);
        for (int i = 0; i <= segments; ++i) {
            float phi = 2 * kPi * static_cast<float>(i) / static_cast<float>(segments);
            Vec3 n{std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi)};
            m.positions.push_back(centre + n * radius);
            m.normals.push_back(n);
        }
    }
    auto at = [&](int i, int j) { return static_cast<std::uint32_t>(j * (segments + 1) + i); };
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < segments; ++i) {
            if (j != 0) {
                m.indices.insert(m.indices.end(), {at(i, j), at(i + 1, j), at(i + 1, j + 1)});
                m.materials.push_back(material);
            }
            if (j != rings - 1) {
                m.indices.insert(m.indices.end(), {at(i, j), at(i + 1, j + 1), at(i, j + 1)});
                m.materials.push_back(material);
            }
        }
    return m;
}

void computeNormals(Mesh &mesh) {
    mesh.normals.assign(mesh.positions.size(), Vec3{});
    for (std::size_t t = 0; t < mesh.triangles(); ++t) {
        std::uint32_t a = mesh.indices[3 * t], b = mesh.indices[3 * t + 1], c = mesh.indices[3 * t + 2];
        Vec3 n = cross(mesh.positions[b] - mesh.positions[a], mesh.positions[c] - mesh.positions[a]);
        mesh.normals[a] += n;
        mesh.normals[b] += n;
        mesh.normals[c] += n;
    }
    for (auto &n : mesh.normals) n = normalize(n);
}

}
