#include "ships.hpp"

#include "noise.hpp"
#include "space.hpp"
#include "texture.hpp"

#include <algorithm>
#include <cmath>

namespace farlight {

namespace {

using numen::render::MeshData;

float unit(std::uint32_t bits) { return numen::procedural::unit(numen::procedural::hash(bits)); }
std::uint32_t mixed(std::uint32_t a, std::uint32_t b) { return numen::procedural::hash(a * 2654435761u + b); }

numen::Transform placed(Vec3 position, Quat rotation = {}, Vec3 scale = {1, 1, 1}) {
    numen::Transform t;
    t.position = position;
    t.rotation = rotation;
    t.scale = scale;
    return t;
}

Quat turned(Vec3 axis, float angle) { return Quat::axisAngle(normalize(axis), angle); }

Quat basis(Vec3 x, Vec3 y, Vec3 z) {
    float trace = x.x + y.y + z.z;
    Quat q;
    if (trace > 0) {
        float k = 0.5f / std::sqrt(trace + 1);
        q = Quat{(y.z - z.y) * k, (z.x - x.z) * k, (x.y - y.x) * k, 0.25f / k};
    } else if (x.x > y.y && x.x > z.z) {
        float k = 2 * std::sqrt(1 + x.x - y.y - z.z);
        q = Quat{0.25f * k, (y.x + x.y) / k, (z.x + x.z) / k, (y.z - z.y) / k};
    } else if (y.y > z.z) {
        float k = 2 * std::sqrt(1 + y.y - x.x - z.z);
        q = Quat{(y.x + x.y) / k, 0.25f * k, (z.y + y.z) / k, (z.x - x.z) / k};
    } else {
        float k = 2 * std::sqrt(1 + z.z - x.x - y.y);
        q = Quat{(z.x + x.z) / k, (z.y + y.z) / k, 0.25f * k, (x.y - y.x) / k};
    }
    return q.normalized();
}

struct Finish {
    Vec3 albedo;
    float roughness;
    float metalness;
    bool lamp = false;
};

const Finish kPaint{{0.56f, 0.57f, 0.58f}, 0.38f, 0};
const Finish kPanel{{0.16f, 0.17f, 0.19f}, 0.5f, 0};
const Finish kOrange{{0.7f, 0.2f, 0.03f}, 0.4f, 0};
const Finish kGlass{{0.01f, 0.012f, 0.016f}, 0.05f, 0};
const Finish kSteel{{0.55f, 0.55f, 0.56f}, 0.35f, 1};
const Finish kNozzle{{0.2f, 0.19f, 0.18f}, 0.45f, 1};
const Finish kFoil{{0.62f, 0.45f, 0.14f}, 0.32f, 1};
const Finish kWhite{{0.7f, 0.7f, 0.68f}, 0.55f, 0};
const Finish kGunmetal{{0.09f, 0.095f, 0.1f}, 0.42f, 1};
const Finish kHazard{{0.62f, 0.45f, 0.02f}, 0.5f, 0};
const Finish kCell{{0.015f, 0.022f, 0.06f}, 0.12f, 0};
const Finish kPort{{1.0f, 0.76f, 0.46f}, 0.2f, 0, true};
const Finish kCold{{0.75f, 0.88f, 1.0f}, 0.2f, 0, true};
const Finish kRed{{3.2f, 0.12f, 0.06f}, 0.2f, 0, true};
const Finish kGreen{{0.1f, 3.0f, 0.4f}, 0.2f, 0, true};
const Finish kFlood{{4.0f, 3.9f, 3.6f}, 0.2f, 0, true};
const Finish kEngine{{0.55f, 0.78f, 1.6f}, 0.2f, 0, true};
const Finish kNozzleDark{{0.03f, 0.03f, 0.035f}, 0.6f, 0};

MeshData finished(MeshData m, const Finish &f) {
    for (std::size_t i = 0; i < m.vertexCount(); ++i) {
        float *v = &m.vertices[i * numen::render::kVertexFloats];
        v[6] = f.albedo.x;
        v[7] = f.albedo.y;
        v[8] = f.albedo.z;
        v[9] = f.roughness;
        v[10] = f.metalness;
    }
    return m;
}

MeshData box(Vec3 size) { return numen::render::box(size, {1, 1, 1}, 0.5f); }
MeshData cylinderZ(float r, float length, int segments) { return numen::render::cylinder(r, length, segments, {1, 1, 1}, 0.5f); }


struct Section {
    float z, w, h, x, y, p;
};

MeshData loft(const std::vector<Section> &sections, int around) {
    MeshData out;
    const std::size_t rings = sections.size();
    const std::size_t cols = std::size_t(around) + 1;
    std::vector<Vec3> grid(rings * cols);
    for (std::size_t i = 0; i < rings; ++i) {
        const Section &c = sections[i];
        for (std::size_t j = 0; j < cols; ++j) {
            float t = float(j) / float(around) * 2 * numen::kPi;
            float ct = std::cos(t), st = std::sin(t);
            float ex = 2 / c.p;
            float x = c.w * (ct < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(ct), ex);
            float y = c.h * (st < 0 ? -1.0f : 1.0f) * std::pow(std::fabs(st), ex);
            grid[i * cols + j] = Vec3{c.x + x, c.y + y, c.z};
        }
    }
    std::vector<float> arc(rings * cols, 0.0f);
    for (std::size_t i = 0; i < rings; ++i)
        for (std::size_t j = 1; j < cols; ++j) arc[i * cols + j] = arc[i * cols + j - 1] + numen::length(grid[i * cols + j] - grid[i * cols + j - 1]);
    for (std::size_t i = 0; i < rings; ++i)
        for (std::size_t j = 0; j < cols; ++j) {
            std::size_t jp = j + 1 < cols ? j + 1 : 1, jm = j > 0 ? j - 1 : cols - 2;
            std::size_t ip = std::min(i + 1, rings - 1), im = i > 0 ? i - 1 : 0;
            Vec3 a = grid[i * cols + jp] - grid[i * cols + jm];
            Vec3 b = grid[ip * cols + j] - grid[im * cols + j];
            Vec3 n = cross(a, b);
            float l = numen::length(n);
            numen::render::Vertex v;
            v.position = grid[i * cols + j];
            v.normal = l > 1e-8f ? n / l : Vec3{0, 0, sections[i].z < sections[rings / 2].z ? -1.0f : 1.0f};
            v.uv = numen::Vec2{arc[i * cols + j], sections[i].z};
            Vec3 tangent = numen::length(a) > 1e-8f ? normalize(a) : Vec3{1, 0, 0};
            v.tangent = numen::Vec4{tangent.x, tangent.y, tangent.z, 1};
            out.add(v);
        }
    for (std::size_t i = 0; i + 1 < rings; ++i)
        for (std::size_t j = 0; j + 1 < cols; ++j) {
            std::uint32_t a = std::uint32_t(i * cols + j), b = a + 1, c = a + std::uint32_t(cols), d = c + 1;
            out.triangle(a, c, b);
            out.triangle(b, c, d);
        }
    for (int end = 0; end < 2; ++end) {
        std::size_t i = end == 0 ? 0 : rings - 1;
        if (sections[i].w < 0.06f) continue;
        Vec3 centre{sections[i].x, sections[i].y, sections[i].z};
        Vec3 n{0, 0, end == 0 ? -1.0f : 1.0f};
        std::uint32_t first = std::uint32_t(out.vertexCount());
        numen::render::Vertex v;
        v.normal = n;
        v.tangent = numen::Vec4{1, 0, 0, 1};
        v.position = centre;
        v.uv = numen::Vec2{0, 0};
        out.add(v);
        for (std::size_t j = 0; j < cols; ++j) {
            v.position = grid[i * cols + j];
            v.uv = numen::Vec2{v.position.x - centre.x, v.position.y - centre.y};
            out.add(v);
        }
        for (std::uint32_t j = 0; j + 1 < std::uint32_t(cols); ++j) {
            if (end == 0) out.triangle(first, first + 2 + j, first + 1 + j);
            else out.triangle(first, first + 1 + j, first + 2 + j);
        }
    }
    return out;
}

MeshData wing(float span, float root, float tip, float thick, float sweep, int around) {
    std::vector<Section> sections;
    const int steps = 6;
    for (int k = 0; k <= steps; ++k) {
        float u = float(k) / steps;
        float chord = root + (tip - root) * u;
        float t = thick * (1 - 0.6f * u);
        sections.push_back({span * u, chord * 0.5f, t * 0.5f, sweep * u, 0, 1.7f});
    }
    return loft(sections, around);
}

struct Kit {
    MeshData paint, metal, glass, lights;
    MeshData &part(int k) { return k == 0 ? paint : k == 1 ? metal : k == 2 ? glass : lights; }
};

void put(MeshData &out, MeshData part, const Finish &f, Vec3 at, Quat rotation = {}, Vec3 scale = {1, 1, 1}) {
    numen::render::append(out, finished(std::move(part), f), placed(at, rotation, scale));
}

void put(Kit &kit, MeshData part, const Finish &f, Vec3 at, Quat rotation = {}, Vec3 scale = {1, 1, 1}) {
    MeshData &out = f.lamp ? kit.lights : f.roughness < 0.1f && f.metalness < 0.5f && f.albedo.x < 0.05f ? kit.glass
                    : f.metalness > 0.5f ? kit.metal : kit.paint;
    put(out, std::move(part), f, at, rotation, scale);
}

void greebles(Kit &kit, Vec3 origin, Vec3 u, Vec3 v, float width, float height, float size, int count, std::uint32_t seed) {
    Vec3 n = normalize(cross(u, v));
    Quat frame = basis(normalize(u), n, normalize(cross(normalize(u), n)));
    const Finish *finishes[4] = {&kPanel, &kGunmetal, &kSteel, &kPaint};
    for (int k = 0; k < count; ++k) {
        std::uint32_t s = mixed(seed, std::uint32_t(k));
        float a = (unit(s) - 0.5f) * width, b = (unit(s + 1) - 0.5f) * height;
        Vec3 sz{size * (0.3f + unit(s + 2)), size * (0.15f + 0.5f * unit(s + 3)), size * (0.3f + 1.4f * unit(s + 4))};
        Vec3 at = origin + normalize(u) * a + normalize(v) * b + n * (sz.y * 0.5f);
        const Finish &f = *finishes[s % 4u];
        if (unit(s + 5) < 0.25f)
            put(kit, cylinderZ(sz.x * 0.35f, sz.z, 10), f, at, frame * turned({1, 0, 0}, numen::kPi * 0.5f));
        else
            put(kit, box(sz), f, at, frame);
    }
}



}

MeshData interceptor(int part) {
    Kit m;
    Quat back = turned({1, 0, 0}, numen::kPi * 0.5f);
    Quat ahead = turned({1, 0, 0}, -numen::kPi * 0.5f);
    std::vector<Section> body = {
        {-6.2f, 0.03f, 0.03f, 0, -0.05f, 2}, {-5.6f, 0.3f, 0.24f, 0, -0.03f, 2.1f}, {-4.6f, 0.62f, 0.46f, 0, 0.02f, 2.3f},
        {-3.4f, 0.9f, 0.66f, 0, 0.08f, 2.6f},  {-2.0f, 1.08f, 0.76f, 0, 0.1f, 2.9f},  {-0.4f, 1.16f, 0.78f, 0, 0.08f, 3.2f},
        {1.4f, 1.2f, 0.76f, 0, 0.04f, 3.4f},   {3.4f, 1.18f, 0.7f, 0, 0, 3.4f},      {4.8f, 1.08f, 0.62f, 0, 0, 3.2f},
        {5.3f, 0.98f, 0.55f, 0, 0, 3.0f}};
    put(m, loft(body, 32), kPaint, {0, 0, 0});
    std::vector<Section> canopy = {{-3.8f, 0.05f, 0.04f, 0, 0.62f, 2}, {-3.3f, 0.42f, 0.3f, 0, 0.66f, 2.2f}, {-2.4f, 0.6f, 0.44f, 0, 0.7f, 2.4f},
                                   {-1.5f, 0.58f, 0.42f, 0, 0.7f, 2.4f}, {-0.7f, 0.4f, 0.28f, 0, 0.66f, 2.2f}, {-0.2f, 0.05f, 0.04f, 0, 0.62f, 2}};
    put(m, loft(canopy, 24), kGlass, {0, 0, 0});
    put(m, box({0.07f, 0.05f, 3.4f}), kPanel, {0, 1.13f, -2.0f});
    for (float z : {-3.1f, -2.0f, -0.9f}) put(m, box({1.0f, 0.05f, 0.06f}), kPanel, {0, 1.08f - std::fabs(z + 2.0f) * 0.12f, z});
    for (float side : {-1.0f, 1.0f}) put(m, box({0.22f, 0.04f, 6.4f}), kOrange, {side * 0.72f, 0.79f, 1.4f}, turned({0, 0, 1}, side * -0.35f));
    greebles(m, {0, 0.8f, 2.6f}, {1, 0, 0}, {0, 0, 1}, 1.2f, 3.0f, 0.2f, 16, 501);
    greebles(m, {0, -0.74f, 0.6f}, {-1, 0, 0}, {0, 0, 1}, 1.4f, 7.0f, 0.22f, 18, 502);
    put(m, cylinderZ(0.03f, 1.1f, 6), kSteel, {0.35f, 1.3f, 3.4f}, turned({1, 0, 0}, 0.3f));
    put(m, numen::render::sphere(0.22f, 12, 8, {1, 1, 1}, 0.5f), kWhite, {-0.4f, 0.8f, 3.6f});
    for (float side : {-1.0f, 1.0f}) {
        Quat outward = turned({0, 1, 0}, side * numen::kPi * 0.5f);
        put(m, wing(4.4f, 3.2f, 1.1f, 0.3f, -side * 1.5f, 20), kPaint, {side * 0.9f, -0.15f, 2.0f}, outward);
        put(m, box({0.9f, 0.26f, 0.7f}), kOrange, {side * 4.9f, -0.15f, 3.55f});
        std::vector<Section> pod = {{-2.6f, 0.45f, 0.45f, 0, 0, 2}, {-2.3f, 0.6f, 0.6f, 0, 0, 2}, {0.8f, 0.64f, 0.64f, 0, 0, 2},
                                    {3.4f, 0.62f, 0.62f, 0, 0, 2}, {4.2f, 0.7f, 0.7f, 0, 0, 2}};
        put(m, loft(pod, 20), kPanel, {side * 1.55f, -0.2f, 2.6f});
        put(m, numen::render::torus(0.5f, 0.07f, 20, 6, {1, 1, 1}, 0.5f), kSteel, {side * 1.55f, -0.2f, -0.02f});
        put(m, cylinderZ(0.72f, 0.7f, 20), kNozzle, {side * 1.55f, -0.2f, 6.75f}, back);
        put(m, numen::render::cylinder(0.6f, 0.02f, 20, {1, 1, 1}, 0.5f), kNozzleDark, {side * 1.55f, -0.2f, 7.46f}, back);
        put(m, numen::render::cylinder(0.32f, 0.02f, 16, {1, 1, 1}, 0.5f), kEngine, {side * 1.55f, -0.2f, 7.48f}, back);
        put(m, box({0.14f, 1.7f, 1.7f}), kPaint, {side * 1.25f, 1.05f, 4.4f}, turned({0, 0, 1}, side * -0.3f) * turned({1, 0, 0}, -0.35f));
        put(m, cylinderZ(0.08f, 2.0f, 8), kSteel, {side * 0.62f, -0.45f, -3.9f}, ahead);
        for (float z : {-4.2f, 4.9f})
            for (float k : {-1.0f, 1.0f}) put(m, box({0.1f, 0.1f, 0.1f}), kNozzle, {side * 1.08f, k * 0.4f, z});
        put(m, numen::render::sphere(0.08f, 8, 6, {1, 1, 1}, 0.5f), side < 0 ? kRed : kGreen, {side * 5.33f, -0.15f, 3.7f});
    }
    put(m, numen::render::sphere(0.08f, 8, 6, {1, 1, 1}, 0.5f), kFlood, {0, 1.95f, 5.0f});
    return m.part(part);
}

MeshData skiff(int part) {
    Kit m;
    put(m, numen::render::sphere(1.6f, 22, 14, {1, 1, 1}, 0.5f), kGunmetal, {});
    put(m, numen::render::torus(1.62f, 0.12f, 32, 6, {1, 1, 1}, 0.5f), kHazard, {}, turned({1, 0, 0}, numen::kPi * 0.5f));
    put(m, numen::render::sphere(0.45f, 14, 10, {1, 1, 1}, 0.5f), kGlass, {0, 0, -1.45f});
    put(m, numen::render::torus(0.47f, 0.05f, 20, 6, {1, 1, 1}, 0.5f), kPanel, {0, 0, -1.47f});
    for (int k = 0; k < 10; ++k) {
        float a = float(k) / 10 * 2 * numen::kPi;
        Vec3 d{std::cos(a), std::sin(a), 0};
        put(m, box({0.14f, 0.14f, 0.05f}), kPort, d * 1.12f + Vec3{0, 0, -1.12f}, turned({0, 0, 1}, a));
    }
    for (int k = 0; k < 3; ++k) {
        float a = float(k) / 3 * 2 * numen::kPi + 0.5f;
        Vec3 d{std::cos(a), std::sin(a), 0};
        Quat q = turned({0, 0, 1}, a - numen::kPi * 0.5f);
        put(m, box({0.4f, 2.4f, 0.6f}), kGunmetal, d * 2.2f, q);
        put(m, box({0.42f, 0.08f, 0.62f}), kHazard, d * 2.6f, q);
        put(m, cylinderZ(0.42f, 1.4f, 12), kNozzle, d * 3.3f + Vec3{0, 0, 0.2f}, turned({1, 0, 0}, numen::kPi * 0.5f));
        put(m, numen::render::cylinder(0.34f, 0.02f, 12, {1, 1, 1}, 0.5f), kEngine, d * 3.3f + Vec3{0, 0, 0.91f}, turned({1, 0, 0}, numen::kPi * 0.5f));
        Vec3 u = normalize(cross(d, Vec3{0, 0, 1}));
        greebles(m, d * 1.45f + Vec3{0, 0, 0.5f}, u, Vec3{0, 0, 1}, 0.8f, 0.9f, 0.16f, 6, 600 + std::uint32_t(k));
    }
    put(m, cylinderZ(0.12f, 1.8f, 8), kSteel, {0, -0.9f, -1.2f}, turned({1, 0, 0}, -numen::kPi * 0.5f));
    put(m, cylinderZ(0.02f, 1.4f, 6), kSteel, {0.6f, 1.6f, 0.3f}, turned({0, 0, 1}, -0.3f));
    put(m, numen::render::sphere(0.07f, 8, 6, {1, 1, 1}, 0.5f), kRed, {0.8f, 2.25f, 0.3f});
    return m.part(part);
}

MeshData lancer(int part) {
    Kit m;
    Quat ahead = turned({1, 0, 0}, -numen::kPi * 0.5f);
    Quat back = turned({1, 0, 0}, numen::kPi * 0.5f);
    put(m, box({3.2f, 2.4f, 12}), kGunmetal, {});
    put(m, numen::render::cone(1.7f, 5, 16, {1, 1, 1}, 0.5f), kGunmetal, {0, 0, -6}, ahead);
    put(m, box({3.25f, 0.4f, 1.0f}), kHazard, {0, 0.2f, -3});
    put(m, box({3.25f, 0.4f, 1.0f}), kHazard, {0, 0.2f, 3});
    put(m, box({2.4f, 0.9f, 3.0f}), kPaint, {0, 1.6f, -2.6f});
    for (int k = 0; k < 6; ++k) put(m, box({0.28f, 0.16f, 0.05f}), kCold, {-0.9f + float(k) * 0.36f, 1.75f, -4.13f});
    for (float side : {-1.0f, 1.0f}) {
        for (int k = 0; k < 5; ++k) put(m, box({0.05f, 0.14f, 0.28f}), kCold, {side * 1.21f, 1.7f, -3.6f + float(k) * 0.4f});
        put(m, box({3.6f, 0.3f, 5.0f}), kGunmetal, {side * 3.2f, 0, 2.5f});
        put(m, cylinderZ(0.9f, 3.2f, 14), kNozzle, {side * 4.8f, 0, 3.4f}, back);
        put(m, numen::render::cylinder(0.75f, 0.02f, 14, {1, 1, 1}, 0.5f), kEngine, {side * 4.8f, 0, 5.01f}, back);
        put(m, cylinderZ(0.16f, 4.0f, 8), kSteel, {side * 1.1f, -1.3f, -6.5f}, ahead);
        for (int f = 0; f < 6; ++f) put(m, box({0.05f, 1.2f, 0.5f}), kSteel, {side * 1.65f, -0.2f, -1.5f + float(f) * 0.7f});
        greebles(m, {side * 1.6f, 0, 2.5f}, {0, 0, 1}, {0, side, 0}, 6.0f, 1.8f, 0.35f, 14, 700 + std::uint32_t(side + 1));
        put(m, numen::render::sphere(0.12f, 8, 6, {1, 1, 1}, 0.5f), side < 0 ? kRed : kGreen, {side * 5.0f, 0.2f, 0.2f});
    }
    greebles(m, {0, 1.2f, 3.0f}, {1, 0, 0}, {0, 0, 1}, 2.8f, 5.5f, 0.4f, 22, 703);
    greebles(m, {0, -1.2f, 0}, {-1, 0, 0}, {0, 0, 1}, 2.8f, 10.0f, 0.4f, 18, 704);
    put(m, numen::render::sphere(0.7f, 14, 10, {1, 1, 1}, 0.5f), kGlass, {0, 1.2f, -4});
    return m.part(part);
}

numen::render::SurfaceMaps hullMaps() {
    const int size = 512;
    const float metres = 4;
    const float texel = metres / float(size);
    numen::render::HeightMap height;
    height.width = size;
    height.height = size;
    height.texelMetres = texel;
    height.values.assign(std::size_t(size * size), 0.0f);
    std::vector<std::uint8_t> albedo(std::size_t(size * size * 4)), orm(std::size_t(size * size * 4));
    const int cells = 8;
    const int cell = size / cells;
    numen::procedural::Noise noise(41);
    auto srgb = [](float c) {
        c = std::clamp(c, 0.0f, 1.0f);
        float e = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f;
        return std::uint8_t(std::lround(e * 255));
    };
    auto linear = [](float c) { return std::uint8_t(std::lround(std::clamp(c, 0.0f, 1.0f) * 255)); };
    auto fade = [](float a, float b, float x) {
        float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3 - 2 * t);
    };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            int bx = (x / (cell * 2)) % (cells / 2), by = (y / (cell * 2)) % (cells / 2);
            std::uint32_t split = mixed(std::uint32_t(bx * 31 + by), 17) % 4u;
            int w = cell * 2, h = cell * 2;
            int lx = x - bx * cell * 2, ly = y - by * cell * 2;
            int px = 0, py = 0;
            if (split == 1) {
                h = cell;
                py = ly / cell;
                ly %= cell;
            } else if (split == 2) {
                w = cell;
                px = lx / cell;
                lx %= cell;
            } else if (split == 3) {
                w = cell;
                h = cell;
                px = lx / cell;
                py = ly / cell;
                lx %= cell;
                ly %= cell;
            }
            std::uint32_t id = mixed(std::uint32_t(bx * 131 + by * 17 + px * 5 + py), 23);
            int sideX = std::min(lx, w - 1 - lx), sideY = std::min(ly, h - 1 - ly);
            float edge = float(std::min(sideX, sideY));
            float seam = 1 - std::clamp((edge - 0.5f) / 1.5f, 0.0f, 1.0f);
            float hgt = -0.0025f * seam;
            if (unit(id + 3) < 0.6f && edge > 3 && edge < 7) {
                int along = sideX < sideY ? ly : lx;
                float r = std::fabs(float(along % 12) - 6);
                float d = std::sqrt(r * r + (edge - 5) * (edge - 5));
                hgt += 0.0005f * std::max(0.0f, 1 - d / 1.8f);
            }
            bool hatch = unit(id + 7) < 0.08f;
            if (hatch && edge > 10 && edge < 11.5f) hgt -= 0.0008f;
            float u = float(x) / float(size), v = float(y) / float(size);
            float grime = 0.5f + 0.5f * noise.value(numen::Vec2{u * 24, v * 5}, 2);
            float fleck = 0.5f + 0.5f * noise.value(numen::Vec2{u * 160, v * 160}, 3);
            hgt += 0.00006f * (fleck - 0.5f);
            height.values[std::size_t(y * size + x)] = hgt;
            float tone = 0.8f + 0.2f * unit(id) - 0.15f * grime * fade(12.0f, 0.0f, edge) - 0.3f * seam;
            if (hatch) tone *= 0.92f;
            float c = tone * (0.97f + 0.03f * fleck);
            float rough = 0.3f + 0.2f * unit(id + 1) + 0.12f * grime + 0.3f * seam;
            std::size_t k = std::size_t(y * size + x) * 4;
            albedo[k] = srgb(c * 0.99f);
            albedo[k + 1] = srgb(c);
            albedo[k + 2] = srgb(c * 1.01f);
            albedo[k + 3] = 255;
            orm[k] = linear(1 - 0.55f * seam);
            orm[k + 1] = linear(rough);
            orm[k + 2] = 0;
            orm[k + 3] = 255;
        }
    numen::render::SurfaceMaps maps;
    maps.normal = numen::render::normalsFromHeight(height, 2.0f);
    maps.albedo = numen::render::makeTexture(size, size, numen::render::Encoding::Srgb, albedo);
    maps.orm = numen::render::makeTexture(size, size, numen::render::Encoding::Linear, orm);
    maps.metresPerTile = metres;
    return maps;
}

MeshData missile() {
    MeshData m;
    put(m, cylinderZ(0.17f, 2.6f, 12), kWhite, {0, 0, 1.3f}, turned({1, 0, 0}, -numen::kPi * 0.5f));
    put(m, numen::render::cone(0.17f, 0.5f, 12, {1, 1, 1}, 0.5f), kOrange, {0, 0, -1.3f}, turned({1, 0, 0}, -numen::kPi * 0.5f));
    for (int k = 0; k < 4; ++k) {
        float a = float(k) * numen::kPi * 0.5f;
        put(m, box({0.03f, 0.5f, 0.5f}), kPanel, Vec3{std::cos(a), std::sin(a), 0} * 0.3f + Vec3{0, 0, 1.1f}, turned({0, 0, 1}, a - numen::kPi * 0.5f));
    }
    return m;
}

MeshData chunk(std::uint32_t seed) {
    MeshData m = numen::render::rock(1, 1, seed, 0.6f, {1, 1, 1}, 0.5f);
    return finished(std::move(m), unit(seed) < 0.5f ? kGunmetal : kPanel);
}

MeshData stationFrame(int part) {
    Kit m;
    Quat alongZ = turned({1, 0, 0}, numen::kPi * 0.5f);
    put(m, cylinderZ(9, 270, 32), kWhite, {0, 0, -135}, alongZ);
    for (float z : {-110.0f, -60.0f, 60.0f, 100.0f}) put(m, cylinderZ(9.4f, 8, 32), kFoil, {0, 0, z - 4}, alongZ);
    put(m, numen::render::sphere(24, 32, 20, {1, 1, 1}, 0.5f), kWhite, {});
    put(m, numen::render::torus(24.3f, 1.2f, 48, 8, {1, 1, 1}, 0.5f), kSteel, {}, alongZ);
    put(m, cylinderZ(6.5f, 22, 24), kFoil, {0, 0, 135}, alongZ);
    put(m, numen::render::torus(7.5f, 1.1f, 32, 8, {1, 1, 1}, 0.5f), kSteel, {0, 0, 157}, alongZ);
    for (int k = 0; k < 6; ++k) {
        float a = float(k) / 6 * 2 * numen::kPi;
        Vec3 d{std::cos(a), std::sin(a), 0};
        put(m, box({7, 7, 16}), k % 2 ? kFoil : kWhite, d * 14 + Vec3{0, 0, 80}, turned({0, 0, 1}, a));
        put(m, cylinderZ(3.2f, 10, 16), kWhite, d * 9 + Vec3{0, 0, -30}, turned({0, 0, 1}, a - numen::kPi * 0.5f));
        put(m, cylinderZ(0.6f, 240, 8), kSteel, d * 9.3f + Vec3{0, 0, -125}, alongZ);
        Vec3 u = normalize(cross(Vec3{0, 0, 1}, d));
        greebles(m, d * 9.0f + Vec3{0, 0, 20}, u, Vec3{0, 0, 1}, 4.5f, 70, 1.6f, 26, 800 + std::uint32_t(k));
        greebles(m, d * 9.0f + Vec3{0, 0, -85}, u, Vec3{0, 0, 1}, 4.5f, 40, 1.6f, 16, 810 + std::uint32_t(k));
        for (int w = 0; w < 9; ++w) {
            float b = a + 0.25f + float(w % 3) * 0.12f;
            Vec3 e{std::cos(b), std::sin(b), 0};
            put(m, box({0.9f, 0.6f, 0.15f}), kPort, e * 24.05f * std::cos(0.12f * float(w / 3)) + Vec3{0, 0, 24.05f * std::sin(0.12f * float(w / 3))},
                basis(normalize(cross(Vec3{0, 0, 1}, e)), Vec3{0, 0, 1}, e));
        }
        put(m, box({1.0f, 0.5f, 0.5f}), kFlood, d * 7.2f + Vec3{0, 0, 146});
    }
    for (float side : {-1.0f, 1.0f}) {
        put(m, box({1.2f, 70, 26}), kWhite, {0, side * 45, -30});
        put(m, box({1.0f, 4, 30}), kSteel, {0, side * 10, -30});
        for (int r = 0; r < 6; ++r) put(m, box({1.3f, 0.4f, 25}), kSteel, {0, side * (16 + float(r) * 11), -30});
        put(m, numen::render::sphere(0.6f, 8, 6, {1, 1, 1}, 0.5f), side < 0 ? kRed : kGreen, {0, side * 80.5f, -30});
        put(m, numen::render::sphere(0.6f, 8, 6, {1, 1, 1}, 0.5f), side < 0 ? kRed : kGreen, {side * 186, 0, -90});
    }
    put(m, cylinderZ(0.3f, 18, 6), kSteel, {0, 24, 0}, turned({0, 0, 1}, 0));
    put(m, numen::render::cone(5, 2.5f, 20, {1, 1, 1}, 0.5f), kWhite, {0, 0, -142}, turned({1, 0, 0}, numen::kPi * 0.5f));
    put(m, numen::render::sphere(0.5f, 8, 6, {1, 1, 1}, 0.5f), kFlood, {0, 0, -145});
    return m.part(part);
}

MeshData stationRing(int part) {
    Kit m;
    Quat inPlane = turned({1, 0, 0}, numen::kPi * 0.5f);
    put(m, numen::render::torus(kRingRadius, kRingTube, 160, 24, {1, 1, 1}, 0.5f), kWhite, {}, inPlane);
    for (int k = 0; k < 24; ++k) {
        float a = float(k) / 24 * 2 * numen::kPi;
        Vec3 d{std::cos(a), std::sin(a), 0};
        put(m, numen::render::torus(kRingTube + 0.4f, 0.7f, 32, 6, {1, 1, 1}, 0.5f), kSteel, d * kRingRadius, turned({0, 0, 1}, a));
        Vec3 out = d * (kRingRadius + kRingTube);
        Vec3 u{0, 0, 1};
        greebles(m, out, u, normalize(cross(Vec3{0, 0, 1}, d)), 8, 22, 1.4f, 9, 900 + std::uint32_t(k));
    }
    for (int k = 0; k < 4; ++k) {
        float a = float(k) / 4 * 2 * numen::kPi + 0.3f;
        Vec3 d{std::cos(a), std::sin(a), 0};
        put(m, cylinderZ(2.6f, kRingRadius - 26, 16), kWhite, d * 22, turned({0, 0, 1}, a - numen::kPi * 0.5f));
        put(m, box({8, 8, 10}), kFoil, d * 66, turned({0, 0, 1}, a));
    }
    return m.part(part);
}

MeshData stationWindows() {
    MeshData m;
    for (int k = 0; k < 96; ++k) {
        if (unit(std::uint32_t(k + 900)) < 0.25f) continue;
        float a = (float(k) + 0.5f) / 96 * 2 * numen::kPi;
        Vec3 d{std::cos(a), std::sin(a), 0};
        for (float side : {-1.0f, 1.0f}) {
            Vec3 at = d * kRingRadius + Vec3{0, 0, side * (kRingTube + 0.05f)};
            float warm = 0.7f + 0.3f * unit(std::uint32_t(k * 3 + int(side + 1)));
            put(m, box({2.6f, 1.4f, 0.1f}), Finish{{1.0f * warm, 0.72f * warm, 0.42f * warm}, 0.2f, 0}, at, turned({0, 0, 1}, a + numen::kPi * 0.5f));
        }
    }
    return m;
}

MeshData solarArrays() {
    MeshData m;
    for (float side : {-1.0f, 1.0f}) {
        put(m, box({170, 1.2f, 1.2f}), kSteel, {side * 95, 0, -90});
        for (int s = 0; s < 4; ++s) {
            float x = side * (24 + float(s) * 40 + 19);
            put(m, box({38, 0.3f, 34}), kCell, {x, 0, -90});
            put(m, box({38.4f, 0.32f, 0.6f}), kSteel, {x, 0, -90 + 17});
            put(m, box({38.4f, 0.32f, 0.6f}), kSteel, {x, 0, -90 - 17});
            for (int c = 1; c < 6; ++c) put(m, box({0.25f, 0.33f, 34}), kSteel, {x - 19 + float(c) * 38.0f / 6, 0, -90});
        }
    }
    return m;
}

MeshData ice(std::vector<Obstacle> &rocks, std::uint32_t seed) {
    MeshData m;
    rocks.clear();
    std::uint32_t s = seed;
    while (rocks.size() < 70) {
        ++s;
        float r = 380 + 1500 * unit(mixed(s, 1));
        float a = unit(mixed(s, 2)) * 2 * numen::kPi;
        float y = (unit(mixed(s, 3)) - 0.5f) * 260;
        Vec3 c{std::cos(a) * r, y, std::sin(a) * r - 200};
        float radius = 4 + 34 * std::pow(unit(mixed(s, 4)), 3.0f);
        bool clear = true;
        for (const Obstacle &o : rocks)
            if (numen::length(o.centre - c) < o.radius + radius + 20) clear = false;
        if (!clear) continue;
        rocks.push_back({c, radius});
        float tone = 0.75f + 0.2f * unit(mixed(s, 5));
        Vec3 albedo = unit(mixed(s, 6)) < 0.6f ? Vec3{0.62f, 0.66f, 0.7f} * tone : Vec3{0.3f, 0.28f, 0.26f} * tone;
        MeshData piece = numen::render::rock(radius, 3, mixed(s, 7), 0.42f, albedo, unit(mixed(s, 6)) < 0.6f ? 0.35f : 0.85f);
        Quat spin = turned({unit(mixed(s, 8)) - 0.5f, 1, unit(mixed(s, 9)) - 0.5f}, unit(mixed(s, 10)) * 6.28f);
        numen::render::append(m, piece, placed(c, spin, {1.0f, 0.8f + 0.3f * unit(mixed(s, 11)), 1.1f}));
    }
    return m;
}

std::vector<Obstacle> stationObstacles() {
    std::vector<Obstacle> out;
    out.push_back({{0, 0, 0}, 30});
    for (float z = -130; z <= 160; z += 20) out.push_back({{0, 0, z}, 12});
    for (int k = 0; k < 28; ++k) {
        float a = float(k) / 28 * 2 * numen::kPi;
        out.push_back({Vec3{std::cos(a), std::sin(a), 0} * kRingRadius, kRingTube + 2});
    }
    for (float side : {-1.0f, 1.0f})
        for (int s = 0; s < 5; ++s) out.push_back({{side * (24 + float(s) * 38), 0, -90}, 20});
    for (float side : {-1.0f, 1.0f}) out.push_back({{0, side * 45, -30}, 24});
    return out;
}

}
