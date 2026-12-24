#include "ships.hpp"

#include "noise.hpp"
#include "space.hpp"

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

struct Finish {
    Vec3 albedo;
    float roughness;
    float metalness;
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

void put(MeshData &out, MeshData part, const Finish &f, Vec3 at, Quat rotation = {}, Vec3 scale = {1, 1, 1}) {
    numen::render::append(out, finished(std::move(part), f), placed(at, rotation, scale));
}

MeshData box(Vec3 size) { return numen::render::box(size, {1, 1, 1}, 0.5f); }
MeshData cylinderZ(float r, float length, int segments) { return numen::render::cylinder(r, length, segments, {1, 1, 1}, 0.5f); }

}

MeshData interceptor() {
    MeshData m;
    Quat back = turned({1, 0, 0}, numen::kPi * 0.5f);
    Quat ahead = turned({1, 0, 0}, -numen::kPi * 0.5f);
    put(m, box({2.3f, 1.5f, 8.6f}), kPaint, {0, 0, 0.6f});
    put(m, box({2.32f, 0.3f, 8.0f}), kPanel, {0, -0.62f, 0.8f});
    put(m, numen::render::cone(1.15f, 4.4f, 18, {1, 1, 1}, 0.5f), kPaint, {0, 0, -3.65f}, ahead);
    put(m, numen::render::sphere(1, 20, 12, {1, 1, 1}, 0.5f), kGlass, {0, 0.78f, -2.2f}, {}, {0.75f, 0.55f, 1.9f});
    put(m, box({0.25f, 0.06f, 7.0f}), kOrange, {0.9f, 0.76f, 0.4f});
    put(m, box({0.25f, 0.06f, 7.0f}), kOrange, {-0.9f, 0.76f, 0.4f});
    for (float side : {-1.0f, 1.0f}) {
        Quat sweep = turned({0, 1, 0}, side * 0.42f);
        put(m, box({4.6f, 0.22f, 2.6f}), kPaint, {side * 3.2f, -0.1f, 2.0f}, sweep);
        put(m, box({1.2f, 0.24f, 0.9f}), kOrange, {side * 5.1f, -0.08f, 3.0f}, sweep);
        put(m, cylinderZ(0.62f, 4.8f, 16), kPanel, {side * 1.55f, -0.2f, 1.6f}, back);
        put(m, cylinderZ(0.7f, 0.9f, 16), kNozzle, {side * 1.55f, -0.2f, 6.4f}, back);
        put(m, numen::render::cylinder(0.55f, 0.02f, 16, {1, 1, 1}, 0.5f), Finish{{0.02f, 0.02f, 0.02f}, 0.9f, 0}, {side * 1.55f, -0.2f, 7.31f}, back);
        put(m, box({0.18f, 1.9f, 1.6f}), kPaint, {side * 1.4f, 1.15f, 4.6f}, turned({0, 0, 1}, side * -0.25f));
        put(m, cylinderZ(0.09f, 2.0f, 8), kSteel, {side * 0.7f, -0.5f, -4.0f}, ahead);
    }
    return m;
}

MeshData skiff() {
    MeshData m;
    put(m, numen::render::sphere(1.6f, 22, 14, {1, 1, 1}, 0.5f), kGunmetal, {});
    put(m, numen::render::torus(1.62f, 0.12f, 32, 6, {1, 1, 1}, 0.5f), kHazard, {}, turned({1, 0, 0}, numen::kPi * 0.5f));
    put(m, numen::render::sphere(0.45f, 14, 10, {1, 1, 1}, 0.5f), kGlass, {0, 0, -1.45f});
    for (int k = 0; k < 3; ++k) {
        float a = float(k) / 3 * 2 * numen::kPi + 0.5f;
        Vec3 d{std::cos(a), std::sin(a), 0};
        Quat q = turned({0, 0, 1}, a - numen::kPi * 0.5f);
        put(m, box({0.4f, 2.4f, 0.6f}), kGunmetal, d * 2.2f, q);
        put(m, cylinderZ(0.42f, 1.4f, 12), kNozzle, d * 3.3f + Vec3{0, 0, 0.2f}, turned({1, 0, 0}, numen::kPi * 0.5f));
    }
    put(m, cylinderZ(0.12f, 1.8f, 8), kSteel, {0, -0.9f, -1.2f}, turned({1, 0, 0}, -numen::kPi * 0.5f));
    return m;
}

MeshData lancer() {
    MeshData m;
    Quat ahead = turned({1, 0, 0}, -numen::kPi * 0.5f);
    Quat back = turned({1, 0, 0}, numen::kPi * 0.5f);
    put(m, box({3.2f, 2.4f, 12}), kGunmetal, {});
    put(m, numen::render::cone(1.7f, 5, 16, {1, 1, 1}, 0.5f), kGunmetal, {0, 0, -6}, ahead);
    put(m, box({3.25f, 0.4f, 1.0f}), kHazard, {0, 0.2f, -3});
    put(m, box({3.25f, 0.4f, 1.0f}), kHazard, {0, 0.2f, 3});
    for (float side : {-1.0f, 1.0f}) {
        put(m, box({3.6f, 0.3f, 5.0f}), kGunmetal, {side * 3.2f, 0, 2.5f});
        put(m, cylinderZ(0.9f, 3.2f, 14), kNozzle, {side * 4.8f, 0, 3.4f}, back);
        put(m, cylinderZ(0.16f, 4.0f, 8), kSteel, {side * 1.1f, -1.3f, -6.5f}, ahead);
    }
    put(m, numen::render::sphere(0.7f, 14, 10, {1, 1, 1}, 0.5f), kGlass, {0, 1.2f, -4});
    return m;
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

MeshData stationFrame() {
    MeshData m;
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
    }
    for (float side : {-1.0f, 1.0f}) {
        put(m, box({1.2f, 70, 26}), kWhite, {0, side * 45, -30});
        put(m, box({1.0f, 4, 30}), kSteel, {0, side * 10, -30});
    }
    return m;
}

MeshData stationRing() {
    MeshData m;
    Quat inPlane = turned({1, 0, 0}, numen::kPi * 0.5f);
    put(m, numen::render::torus(kRingRadius, kRingTube, 160, 24, {1, 1, 1}, 0.5f), kWhite, {}, inPlane);
    for (int k = 0; k < 24; ++k) {
        float a = float(k) / 24 * 2 * numen::kPi;
        Vec3 d{std::cos(a), std::sin(a), 0};
        put(m, numen::render::torus(kRingTube + 0.4f, 0.7f, 32, 6, {1, 1, 1}, 0.5f), kSteel, d * kRingRadius, turned({0, 0, 1}, a));
    }
    for (int k = 0; k < 4; ++k) {
        float a = float(k) / 4 * 2 * numen::kPi + 0.3f;
        Vec3 d{std::cos(a), std::sin(a), 0};
        put(m, cylinderZ(2.6f, kRingRadius - 26, 16), kWhite, d * 22, turned({0, 0, 1}, a - numen::kPi * 0.5f));
        put(m, box({8, 8, 10}), kFoil, d * 66, turned({0, 0, 1}, a));
    }
    return m;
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
