#include "space.hpp"

#include "noise.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace numen::render {

namespace {

void put(float *&out, Vec3 v, float w) {
    *out++ = v.x;
    *out++ = v.y;
    *out++ = v.z;
    *out++ = w;
}

void put(float *&out, float x, float y, float z, float w) {
    *out++ = x;
    *out++ = y;
    *out++ = z;
    *out++ = w;
}

Vertex make(Vec3 position, Vec3 normal, Vec3 albedo, float roughness) {
    Vertex v;
    v.position = position;
    v.normal = normal;
    v.albedo = albedo;
    v.roughness = roughness;
    return v;
}

Vec3 orthogonal(Vec3 n) {
    return std::fabs(n.y) < 0.9f ? normalize(cross(n, Vec3{0, 1, 0})) : normalize(cross(n, Vec3{1, 0, 0}));
}

struct Solid {
    std::vector<Vec3> points;
    std::vector<std::uint32_t> faces;
};

Solid geodesic(int subdivisions) {
    const float t = (1 + std::sqrt(5.0f)) / 2;
    Solid s;
    for (Vec3 p : {Vec3{-1, t, 0}, Vec3{1, t, 0}, Vec3{-1, -t, 0}, Vec3{1, -t, 0}, Vec3{0, -1, t}, Vec3{0, 1, t}, Vec3{0, -1, -t},
                   Vec3{0, 1, -t}, Vec3{t, 0, -1}, Vec3{t, 0, 1}, Vec3{-t, 0, -1}, Vec3{-t, 0, 1}})
        s.points.push_back(normalize(p));
    s.faces = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
               3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (int level = 0; level < subdivisions; ++level) {
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> middle;
        auto mid = [&](std::uint32_t a, std::uint32_t b) {
            auto key = std::minmax(a, b);
            auto found = middle.find(key);
            if (found != middle.end()) return found->second;
            auto index = static_cast<std::uint32_t>(s.points.size());
            s.points.push_back(normalize(s.points[a] + s.points[b]));
            middle.emplace(key, index);
            return index;
        };
        std::vector<std::uint32_t> next;
        next.reserve(s.faces.size() * 4);
        for (std::size_t i = 0; i < s.faces.size(); i += 3) {
            std::uint32_t a = s.faces[i], b = s.faces[i + 1], c = s.faces[i + 2];
            std::uint32_t ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
            next.insert(next.end(), {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca});
        }
        s.faces = std::move(next);
    }
    return s;
}

void smoothNormals(MeshData &mesh) {
    std::size_t count = mesh.vertexCount();
    std::vector<Vec3> sums(count);
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
        std::uint32_t a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
        Vertex va = mesh.vertex(a), vb = mesh.vertex(b), vc = mesh.vertex(c);
        Vec3 n = cross(vb.position - va.position, vc.position - va.position);
        sums[a] += n;
        sums[b] += n;
        sums[c] += n;
    }
    for (std::size_t i = 0; i < count; ++i) {
        Vec3 n = normalize(sums[i]);
        float *f = mesh.vertices.data() + i * kVertexFloats;
        f[3] = n.x;
        f[4] = n.y;
        f[5] = n.z;
    }
}

void flatQuad(MeshData &mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 albedo, float roughness) {
    Vec3 n = normalize(cross(b - a, c - a));
    auto i = static_cast<std::uint32_t>(mesh.vertexCount());
    for (Vec3 p : {a, b, c, d}) mesh.add(make(p, n, albedo, roughness));
    mesh.triangle(i, i + 1, i + 2);
    mesh.triangle(i, i + 2, i + 3);
}

}

Vec3 lightDirection(const Space &space, const Sun &sun, Vec3 at) {
    if (space.enabled && space.light.point) return normalize(space.light.position - at);
    return sun.direction();
}

Vec3 lightRadiance(const Space &space) { return space.light.colour * space.light.intensity; }

FlareSource flareSource(const Space &space, const Sun &sun, const Camera &camera, float aspect) {
    Vec3 world = space.light.point ? space.light.position : camera.position + sun.direction() * (camera.farPlane * 0.5f);
    Vec4 clip = camera.viewProjection(aspect, ClipDepth::ZeroToOne) * Vec4{world.x, world.y, world.z, 1};
    FlareSource source;
    if (clip.w <= 1e-6f) return source;
    source.ndc = {clip.x / clip.w, clip.y / clip.w};
    float outside = std::max(std::fabs(source.ndc.x), std::fabs(source.ndc.y));
    source.facing = std::clamp((1.6f - outside) / 0.6f, 0.0f, 1.0f);
    return source;
}

int bloomLevels(const Bloom &bloom, int width, int height) {
    int levels = 0;
    int most = std::clamp(bloom.levels, 1, kMaxBloomLevels);
    while (levels < most) {
        Extent e = bloomExtent(width, height, levels);
        if (e.width < 4 || e.height < 4) break;
        ++levels;
    }
    return levels;
}

Extent bloomExtent(int width, int height, int level) {
    return {std::max(width >> (level + 1), 1), std::max(height >> (level + 1), 1)};
}

float bloomResponse(const Bloom &bloom, float brightness) {
    float knee = std::max(bloom.knee, 1e-4f);
    float soft = std::clamp(brightness - bloom.threshold + knee, 0.0f, 2 * knee);
    soft = soft * soft / (4 * knee);
    return std::max(soft, brightness - bloom.threshold) / std::max(brightness, 1e-4f);
}

void packSpace(const Space &space, const Sun &sun, const Camera &camera, int width, int height, float *out) {
    float *start = out;
    float aspect = static_cast<float>(std::max(width, 1)) / static_cast<float>(std::max(height, 1));
    const Starfield &stars = space.stars;
    const Nebula &nebula = space.nebula;
    put(out, space.enabled ? 1.0f : 0.0f, stars.density, stars.brightness, stars.seed);
    put(out, normalize(stars.band), stars.bandStrength);
    put(out, nebula.inner, nebula.density);
    put(out, nebula.outer, nebula.scale);
    put(out, nebula.dust, nebula.seed);
    put(out, space.ambient, nebula.brightness);
    put(out, lightRadiance(space), space.light.point ? 1.0f : 0.0f);
    put(out, space.light.position, std::cos(space.light.discRadius));
    put(out, space.bloom.enabled ? 1.0f : 0.0f, space.bloom.threshold, std::max(space.bloom.knee, 1e-4f), space.bloom.strength);
    put(out, space.flare.strength, space.flare.streak, space.flare.ghosts, space.flare.threshold);
    FlareSource source = flareSource(space, sun, camera, aspect);
    put(out, source.ndc.x, source.ndc.y, source.facing, aspect);
    put(out, sun.direction(), space.light.discRadius > 0 ? space.light.discBrightness : 0.0f);
    while (out < start + kSpaceFloats) *out++ = 0;
}

MeshData icosphere(float radius, int subdivisions, Vec3 albedo, float roughness) {
    Solid s = geodesic(std::clamp(subdivisions, 0, 7));
    MeshData mesh;
    for (Vec3 n : s.points) mesh.add(make(n * radius, n, albedo, roughness));
    mesh.indices = s.faces;
    return mesh;
}

MeshData rock(float radius, int subdivisions, std::uint32_t seed, float bumpiness, Vec3 albedo, float roughness) {
    Solid s = geodesic(std::clamp(subdivisions, 0, 6));
    procedural::Noise noise(seed);
    procedural::Fractal broad{4, 0.9f, 2.1f, 0.5f};
    procedural::Fractal fine{3, 3.5f, 2.2f, 0.45f};
    Vec3 stretch{1 + 0.35f * procedural::unit(procedural::hash(seed)), 1 - 0.3f * procedural::unit(procedural::hash(seed + 7u)),
                 1 + 0.2f * procedural::unit(procedural::hash(seed + 13u))};
    MeshData mesh;
    for (Vec3 n : s.points) {
        float h = noise.solidFbm(n, broad) * 0.7f + (noise.solidRidged(n, fine) - 0.5f) * 0.3f;
        float crater = noise.cells(n * 2.2f, 5);
        float bowl = crater < 0.45f ? (crater / 0.45f) * (crater / 0.45f) - 1 : std::max(0.0f, 0.15f - (crater - 0.45f)) * 2;
        float r = radius * (1 + bumpiness * (h + bowl * 0.18f));
        mesh.add(make(n * r * stretch, n, albedo, roughness));
    }
    mesh.indices = s.faces;
    smoothNormals(mesh);
    return mesh;
}

MeshData annulus(float inner, float outer, int segments, Vec3 albedo) {
    MeshData mesh;
    segments = std::max(segments, 8);
    for (int s = 0; s <= segments; ++s) {
        float a = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
        Vec3 d{std::cos(a), 0, std::sin(a)};
        mesh.add(make(d * inner, {0, 1, 0}, albedo, 0.9f));
        mesh.add(make(d * outer, {0, 1, 0}, albedo, 0.9f));
    }
    for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) {
        std::uint32_t i = s * 2;
        mesh.triangle(i, i + 1, i + 2);
        mesh.triangle(i + 1, i + 3, i + 2);
    }
    return mesh;
}

MeshData torus(float major, float minor, int segments, int sides, Vec3 albedo, float roughness) {
    MeshData mesh;
    segments = std::max(segments, 3);
    sides = std::max(sides, 3);
    for (int s = 0; s <= segments; ++s) {
        float a = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
        Vec3 centre{std::cos(a) * major, 0, std::sin(a) * major};
        Vec3 out{std::cos(a), 0, std::sin(a)};
        for (int k = 0; k <= sides; ++k) {
            float b = 2 * kPi * static_cast<float>(k) / static_cast<float>(sides);
            Vec3 n = out * std::cos(b) + Vec3{0, std::sin(b), 0};
            mesh.add(make(centre + n * minor, n, albedo, roughness));
        }
    }
    auto w = static_cast<std::uint32_t>(sides + 1);
    for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s)
        for (std::uint32_t k = 0; k < static_cast<std::uint32_t>(sides); ++k) {
            std::uint32_t i = s * w + k;
            mesh.triangle(i, i + 1, i + w);
            mesh.triangle(i + 1, i + w + 1, i + w);
        }
    return mesh;
}

MeshData gear(float outer, float inner, float thickness, int teeth, Vec3 albedo, float roughness) {
    MeshData mesh;
    teeth = std::max(teeth, 3);
    float root = outer * 0.84f;
    std::vector<std::pair<float, float>> profile;
    for (int t = 0; t < teeth; ++t) {
        float a = 2 * kPi * static_cast<float>(t) / static_cast<float>(teeth);
        float step = 2 * kPi / static_cast<float>(teeth);
        profile.push_back({a, root});
        profile.push_back({a + step * 0.18f, outer});
        profile.push_back({a + step * 0.45f, outer});
        profile.push_back({a + step * 0.63f, root});
    }
    float h = thickness * 0.5f;
    auto point = [](float angle, float r, float y) { return Vec3{std::cos(angle) * r, y, std::sin(angle) * r}; };
    std::size_t n = profile.size();
    for (std::size_t i = 0; i < n; ++i) {
        auto [a0, r0] = profile[i];
        auto [a1, r1] = profile[(i + 1) % n];
        if (i + 1 == n) a1 += 2 * kPi;
        flatQuad(mesh, point(a0, inner, h), point(a1, inner, h), point(a1, r1, h), point(a0, r0, h), albedo, roughness);
        flatQuad(mesh, point(a0, r0, -h), point(a1, r1, -h), point(a1, inner, -h), point(a0, inner, -h), albedo, roughness);
        flatQuad(mesh, point(a0, r0, h), point(a1, r1, h), point(a1, r1, -h), point(a0, r0, -h), albedo, roughness);
        flatQuad(mesh, point(a0, inner, -h), point(a1, inner, -h), point(a1, inner, h), point(a0, inner, h), albedo, roughness);
    }
    return mesh;
}

MeshData tube(const std::vector<Vec3> &points, float radius, int sides, Vec3 albedo, float roughness) {
    MeshData mesh;
    if (points.size() < 2) return mesh;
    sides = std::max(sides, 3);
    std::size_t n = points.size();
    Vec3 previous = normalize(points[1] - points[0]);
    Vec3 normal = orthogonal(previous);
    for (std::size_t i = 0; i < n; ++i) {
        Vec3 along = i + 1 < n ? normalize(points[i + 1] - points[i == 0 ? 0 : i - 1]) : normalize(points[i] - points[i - 1]);
        normal = normalize(normal - along * dot(normal, along));
        if (length(normal) < 1e-4f) normal = orthogonal(along);
        Vec3 binormal = cross(along, normal);
        float u = static_cast<float>(i) / static_cast<float>(n - 1);
        float taper = 0.35f + 0.65f * std::sin(kPi * std::clamp(u, 0.0f, 1.0f));
        for (int k = 0; k <= sides; ++k) {
            float b = 2 * kPi * static_cast<float>(k) / static_cast<float>(sides);
            Vec3 d = normal * std::cos(b) + binormal * std::sin(b);
            Vertex v = make(points[i] + d * (radius * taper), d, albedo, roughness);
            v.depth = u;
            mesh.add(v);
        }
        previous = along;
    }
    auto w = static_cast<std::uint32_t>(sides + 1);
    for (std::uint32_t i = 0; i + 1 < static_cast<std::uint32_t>(n); ++i)
        for (std::uint32_t k = 0; k < static_cast<std::uint32_t>(sides); ++k) {
            std::uint32_t a = i * w + k;
            mesh.triangle(a, a + w, a + 1);
            mesh.triangle(a + 1, a + w, a + w + 1);
        }
    return mesh;
}

MeshData arc(Vec3 from, Vec3 to, Vec3 lift, int steps, float radius, int sides, Vec3 albedo) {
    std::vector<Vec3> points;
    steps = std::max(steps, 2);
    Vec3 control = (from + to) * 0.5f + lift;
    for (int i = 0; i <= steps; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(steps);
        float s = 1 - t;
        points.push_back(from * (s * s) + control * (2 * s * t) + to * (t * t));
    }
    return tube(points, radius, sides, albedo, 1);
}

MeshData cap(float radius, Vec3 pole, float angle, int rings, int segments, Vec3 albedo, float roughness) {
    MeshData mesh;
    rings = std::max(rings, 1);
    segments = std::max(segments, 3);
    Vec3 up = normalize(pole);
    Vec3 east = orthogonal(up);
    Vec3 north = cross(up, east);
    mesh.add(make(up * radius, up, albedo, roughness));
    for (int r = 1; r <= rings; ++r) {
        float theta = angle * static_cast<float>(r) / static_cast<float>(rings);
        for (int s = 0; s <= segments; ++s) {
            float phi = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
            Vec3 n = up * std::cos(theta) + (east * std::cos(phi) + north * std::sin(phi)) * std::sin(theta);
            mesh.add(make(n * radius, n, albedo, roughness));
        }
    }
    auto w = static_cast<std::uint32_t>(segments + 1);
    for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) mesh.triangle(0, 1 + s + 1, 1 + s);
    for (std::uint32_t r = 0; r + 1 < static_cast<std::uint32_t>(rings); ++r)
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) {
            std::uint32_t a = 1 + r * w + s;
            mesh.triangle(a, a + 1, a + w);
            mesh.triangle(a + 1, a + w + 1, a + w);
        }
    return mesh;
}

void addBillboard(MeshData &mesh, Vec3 centre, float size, Vec3 colour, float phase) {
    auto i = static_cast<std::uint32_t>(mesh.vertexCount());
    for (Vec2 c : {Vec2{-1, -1}, Vec2{1, -1}, Vec2{1, 1}, Vec2{-1, 1}}) {
        Vertex v;
        v.position = centre;
        v.normal = {c.x, c.y, size};
        v.albedo = colour;
        v.roughness = phase;
        mesh.add(v);
    }
    mesh.bounds.include(centre - Vec3{size, size, size});
    mesh.bounds.include(centre + Vec3{size, size, size});
    mesh.triangle(i, i + 1, i + 2);
    mesh.triangle(i, i + 2, i + 3);
}

MeshData billboard(float size, Vec3 colour) {
    MeshData mesh;
    addBillboard(mesh, {}, size, colour, 0);
    return mesh;
}

MeshData sprites(int count, std::uint32_t seed, float size, Vec3 colour) {
    MeshData mesh;
    count = std::max(count, 1);
    for (int p = 0; p < count; ++p) {
        auto h = procedural::hash(static_cast<std::uint32_t>(p) * 7919u + seed * 104729u);
        float u = procedural::unit(h), w = procedural::unit(procedural::hash(h + 1u));
        float z = 2 * u - 1, a = 2 * kPi * w, s = std::sqrt(std::max(1 - z * z, 0.0f));
        Vec3 direction{s * std::cos(a), z, s * std::sin(a)};
        float speed = 0.25f + 0.75f * std::sqrt(procedural::unit(procedural::hash(h + 2u)));
        float grow = 0.5f + procedural::unit(procedural::hash(h + 3u));
        Vec3 random{procedural::unit(procedural::hash(h + 4u)), procedural::unit(procedural::hash(h + 5u)), procedural::unit(procedural::hash(h + 6u))};
        float delay = procedural::unit(procedural::hash(h + 7u));
        float type = procedural::unit(procedural::hash(h + 8u));
        auto i = static_cast<std::uint32_t>(mesh.vertexCount());
        for (Vec2 c : {Vec2{-1, -1}, Vec2{1, -1}, Vec2{1, 1}, Vec2{-1, 1}}) {
            Vertex v;
            v.position = direction * speed;
            v.normal = {c.x, c.y, size * grow};
            v.albedo = colour * (0.75f + 0.5f * random.x);
            v.roughness = delay;
            v.metalness = type;
            v.sunlight = random.y;
            v.occlusion = random.z;
            v.depth = static_cast<float>(p) / static_cast<float>(count);
            mesh.add(v);
        }
        mesh.triangle(i, i + 1, i + 2);
        mesh.triangle(i, i + 2, i + 3);
    }
    mesh.bounds = Bounds3{};
    return mesh;
}

void addStreak(MeshData &mesh, Vec3 from, Vec3 to, float width, Vec3 colour, float strength) {
    Vec3 d = to - from;
    float l = length(d);
    Vec3 direction = l > 1e-6f ? d / l : Vec3{0, 0, 1};
    auto i = static_cast<std::uint32_t>(mesh.vertexCount());
    const Vec3 ends[4] = {from, from, to, to};
    const float sides[4] = {-1, 1, 1, -1};
    const float along[4] = {0, 0, 1, 1};
    for (int k = 0; k < 4; ++k) {
        Vertex v;
        v.position = ends[k];
        v.normal = direction;
        v.albedo = colour;
        v.roughness = sides[k];
        v.metalness = width;
        v.sunlight = strength;
        v.occlusion = along[k];
        mesh.add(v);
    }
    mesh.bounds.include(from - Vec3{width, width, width});
    mesh.bounds.include(to + Vec3{width, width, width});
    mesh.triangle(i, i + 1, i + 2);
    mesh.triangle(i, i + 2, i + 3);
}

void addRibbon(MeshData &mesh, const std::vector<Vec3> &points, float width, Vec3 colour, float strength) {
    std::size_t n = points.size();
    if (n < 2) return;
    auto base = static_cast<std::uint32_t>(mesh.vertexCount());
    for (std::size_t i = 0; i < n; ++i) {
        Vec3 d = points[std::min(i + 1, n - 1)] - points[i == 0 ? 0 : i - 1];
        float l = length(d);
        Vec3 direction = l > 1e-6f ? d / l : Vec3{0, 0, 1};
        float u = static_cast<float>(i) / static_cast<float>(n - 1);
        for (float side : {-1.0f, 1.0f}) {
            Vertex v;
            v.position = points[i];
            v.normal = direction;
            v.albedo = colour;
            v.roughness = side;
            v.metalness = width * (0.25f + 0.75f * u);
            v.sunlight = strength * u * u;
            v.occlusion = u;
            mesh.add(v);
        }
        mesh.bounds.include(points[i] - Vec3{width, width, width});
        mesh.bounds.include(points[i] + Vec3{width, width, width});
    }
    for (std::uint32_t i = 0; i + 1 < static_cast<std::uint32_t>(n); ++i) {
        std::uint32_t a = base + i * 2;
        mesh.triangle(a, a + 1, a + 3);
        mesh.triangle(a, a + 3, a + 2);
    }
}

void clearMesh(MeshData &mesh) {
    mesh.vertices.clear();
    mesh.indices.clear();
    mesh.bounds = Bounds3{};
}

}
