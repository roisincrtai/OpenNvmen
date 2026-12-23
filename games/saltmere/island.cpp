#include "island.hpp"

#include "noise.hpp"
#include "plants.hpp"
#include "space.hpp"

#include <algorithm>
#include <cmath>

namespace saltmere {

namespace {

const numen::procedural::Noise &noise() {
    static const numen::procedural::Noise n(7331);
    return n;
}

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float unit(std::uint32_t bits) { return numen::procedural::unit(numen::procedural::hash(bits)); }

std::uint32_t mixed(std::uint32_t a, std::uint32_t b) { return numen::procedural::hash(a * 2654435761u + b); }

numen::Transform placed(Vec3 position, Quat rotation = {}, Vec3 scale = {1, 1, 1}) {
    numen::Transform t;
    t.position = position;
    t.rotation = rotation;
    t.scale = scale;
    return t;
}

constexpr float kSpan = 960;
constexpr int kColumns = 321;

}

float shape(float x, float z) {
    const auto &n = noise();
    float angle = std::atan2(z, x);
    Vec2 around{std::cos(angle) * 2.2f, std::sin(angle) * 2.2f};
    numen::procedural::Fractal coastal{4, 1.0f, 2.0f, 0.5f};
    float coast = 350 + 55 * n.fbm(around, coastal) + 25 * std::sin(angle * 3 + 0.7f);
    Vec2 peak{25, -55};
    float dx = x - peak.x, dz = z - peak.y;
    float r = std::sqrt(x * x + z * z);
    float rp = std::sqrt(dx * dx + dz * dz);
    float u = r / coast;
    float up = std::min(rp / (coast * 0.92f), u);
    float dome = up < 1 ? 112 * std::pow(1 - up * up, 1.35f) : 0;
    numen::procedural::Fractal hills{6, 1.0f / 140, 2.05f, 0.5f};
    Vec2 warped = n.warp(Vec2{x, z}, numen::procedural::Fractal{3, 1.0f / 300, 2, 0.5f}, 40);
    float rolling = n.fbm(warped, hills) * 10 * smooth(0.98f, 0.7f, u);
    numen::procedural::Fractal ribs{5, 1.0f / 90, 2.1f, 0.5f};
    float ridges = n.ridged(Vec2{x + 400, z - 200}, ribs) * 7 * smooth(0.9f, 0.55f, u) * smooth(0.0f, 0.35f, u);
    numen::procedural::Fractal grit{4, 1.0f / 18, 2.0f, 0.5f};
    float rough = n.fbm(Vec2{x - 90, z + 30}, grit) * 0.6f * smooth(1.02f, 0.9f, u);
    float land = dome + rolling + ridges + rough;
    float shelf = 1.2f * smooth(1.04f, 0.97f, u);
    float seabed = std::max(-std::max(u - 1, 0.0f) * coast * 0.09f, -32.0f);
    float ripples = n.fbm(Vec2{x * 0.5f, z * 0.5f}, grit) * 1.5f * smooth(1.0f, 1.1f, u);
    return land + shelf + seabed + ripples - 0.3f;
}

Island::Island() : field(kColumns, kColumns, kSpan / float(kColumns - 1), Vec2{-kSpan / 2, -kSpan / 2}) {
    for (int row = 0; row < field.rows; ++row)
        for (int column = 0; column < field.columns; ++column) {
            Vec3 p = field.position(column, row);
            field.set(column, row, shape(p.x, p.z));
        }
    seabed = numen::procedural::Heightfield(97, 97, 3600.0f / 96, Vec2{-1800, -1800});
    for (int row = 0; row < seabed.rows; ++row)
        for (int column = 0; column < seabed.columns; ++column) {
            Vec3 p = seabed.position(column, row);
            float r = std::sqrt(p.x * p.x + p.z * p.z);
            float h = r < 470 ? shape(p.x, p.z) - 1.5f : -32 - (r - 470) * 0.02f;
            seabed.set(column, row, std::min(h - 0.5f, -1.0f));
        }

    summit = field.position(0, 0);
    for (int row = 0; row < field.rows; ++row)
        for (int column = 0; column < field.columns; ++column) {
            Vec3 p = field.position(column, row);
            if (p.y > summit.y) summit = p;
        }

    for (int k = 0; k < 720; ++k) {
        float a = float(k) / 720 * 2 * numen::kPi;
        Vec2 d{std::cos(a), std::sin(a)};
        float last = 1e9f;
        for (float r = 200; r < 470; r += 0.5f) {
            float h = height(d * r);
            if (h < 0.05f && last >= 0.05f) {
                shore.push_back(d * r);
                break;
            }
            last = h;
        }
    }

    const int count = 10;
    for (int k = 0; k < count; ++k) {
        float a = (float(k) + 0.25f + 0.5f * unit(mixed(11, std::uint32_t(k)))) / count * 2 * numen::kPi;
        Vec2 d{std::cos(a), std::sin(a)};
        float wanted = 1.1f + 1.4f * unit(mixed(12, std::uint32_t(k)));
        Vec2 at = d * 200;
        for (float r = 200; r < 470; r += 0.25f) {
            if (height(d * r) < wanted) {
                at = d * r;
                break;
            }
        }
        floats.push_back(Vec3{at.x, height(at) + 0.13f, at.y});
    }

    {
        Vec2 d{0.3f, 0.954f};
        Vec2 at = d * 200;
        for (float r = 200; r < 470; r += 0.25f) {
            if (height(d * r) < 2.2f) {
                at = d * r;
                break;
            }
        }
        landing = Vec3{at.x, height(at), at.y};
        landingHeading = std::atan2(-d.x, -d.y);
    }

    std::uint32_t seed = 101;
    while (boulders.size() < 90 && seed < 20000) {
        ++seed;
        float x = (unit(mixed(seed, 1)) - 0.5f) * 820, z = (unit(mixed(seed, 2)) - 0.5f) * 820;
        float h = height(Vec2{x, z});
        if (h < 7 || h > summit.y - 6) continue;
        Vec3 nrm = normal(Vec2{x, z});
        if (nrm.y < 0.8f && unit(mixed(seed, 3)) < 0.5f) continue;
        bool clear = true;
        for (const Vec3 &f : floats)
            if (std::hypot(f.x - x, f.z - z) < 12) clear = false;
        if (std::hypot(summit.x - x, summit.z - z) < 14) clear = false;
        if (!clear) continue;
        float radius = 0.5f + 1.9f * std::pow(unit(mixed(seed, 4)), 2.0f);
        boulders.push_back({Vec3{x, h + radius * 0.35f, z}, radius, mixed(seed, 5)});
    }
    for (int k = 0; k < 26; ++k) {
        const Vec2 &s = shore[std::size_t(mixed(77, std::uint32_t(k)) % shore.size())];
        float l = length(s);
        Vec2 out = s * (1 / l);
        float reach = 6 + 40 * unit(mixed(78, std::uint32_t(k)));
        Vec2 at = s + out * reach;
        float radius = 1.5f + 4.5f * unit(mixed(79, std::uint32_t(k)));
        bool clear = true;
        for (const Vec3 &f : floats)
            if (std::hypot(f.x - at.x, f.z - at.y) < 18) clear = false;
        if (std::hypot(landing.x - at.x, landing.z - at.y) < 25) clear = false;
        if (!clear) continue;
        stacks.push_back({Vec3{at.x, height(at) + radius * 0.25f, at.y}, radius, mixed(80, std::uint32_t(k))});
    }
    seed = 5000;
    while (pines.size() < 70 && seed < 40000) {
        ++seed;
        float x = (unit(mixed(seed, 1)) - 0.5f) * 760, z = (unit(mixed(seed, 2)) - 0.5f) * 760;
        float h = height(Vec2{x, z});
        if (h < 14 || h > 78) continue;
        float cluster = noise().fbm(Vec2{x / 90, z / 90}, numen::procedural::Fractal{3, 1, 2, 0.5f});
        if (cluster < 0.05f) continue;
        Vec3 nrm = normal(Vec2{x, z});
        if (nrm.y < 0.86f) continue;
        bool clear = std::hypot(summit.x - x, summit.z - z) > 20;
        for (const Boulder &b : boulders)
            if (std::hypot(b.centre.x - x, b.centre.z - z) < b.radius + 2) clear = false;
        if (!clear) continue;
        Pine p;
        p.root = Vec3{x, h - 0.2f, z};
        p.height = 6 + 6 * unit(mixed(seed, 3)) * smooth(80, 20, h);
        p.lean = 0.05f + 0.08f * unit(mixed(seed, 4));
        p.turn = unit(mixed(seed, 5)) * 2 * numen::kPi;
        p.seed = mixed(seed, 6);
        pines.push_back(p);
    }
}

float Island::height(Vec2 xz) const {
    if (field.covers(xz)) return field.sample(xz);
    return shape(xz.x, xz.y);
}

Vec3 Island::normal(Vec2 xz) const {
    if (field.covers(xz)) return field.normalAt(xz);
    return Vec3{0, 1, 0};
}

Vec2 Island::nearestShore(Vec2 xz) const {
    Vec2 best = shore.empty() ? Vec2{} : shore[0];
    float bestDistance = 1e30f;
    for (const Vec2 &s : shore) {
        float d = dot(s - xz, s - xz);
        if (d < bestDistance) {
            bestDistance = d;
            best = s;
        }
    }
    return best;
}

float Island::shoreDistance(Vec2 xz) const { return length(nearestShore(xz) - xz); }

std::vector<numen::render::MeshData> terrainMeshes(const Island &island) {
    return numen::render::terrainTiles(island.field, Vec3{0, 1, 0}, 8);
}

numen::render::MeshData seabedMesh(const Island &island) { return numen::render::terrain(island.seabed, Vec3{0, 1, 0}); }

numen::render::MeshData boulderMesh(const Island &island) {
    numen::render::MeshData out;
    for (const Boulder &b : island.boulders) {
        float tone = 0.8f + 0.4f * unit(b.seed);
        Vec3 albedo = Vec3{0.17f, 0.16f, 0.145f} * tone;
        numen::render::MeshData piece = numen::render::rock(1, 3, b.seed, 0.32f, albedo, 0.82f);
        Quat turn = Quat::axisAngle(Vec3{unit(b.seed + 1) - 0.5f, 1, unit(b.seed + 2) - 0.5f}, unit(b.seed + 3) * 6.28f);
        Vec3 scale{b.radius * (1.1f + 0.3f * unit(b.seed + 4)), b.radius * (0.7f + 0.25f * unit(b.seed + 5)), b.radius};
        numen::render::append(out, piece, placed(b.centre, turn, scale));
    }
    return out;
}

numen::render::MeshData stackMesh(const Island &island) {
    numen::render::MeshData out;
    for (const Boulder &b : island.stacks) {
        Vec3 albedo = Vec3{0.12f, 0.115f, 0.11f} * (0.8f + 0.4f * unit(b.seed));
        numen::render::MeshData piece = numen::render::rock(1, 3, b.seed, 0.4f, albedo, 0.7f);
        Quat turn = Quat::axisAngle(Vec3{0, 1, 0}, unit(b.seed + 3) * 6.28f);
        Vec3 scale{b.radius * 1.2f, b.radius * (0.8f + 0.9f * unit(b.seed + 5)), b.radius};
        numen::render::append(out, piece, placed(b.centre, turn, scale));
    }
    return out;
}

numen::render::MeshData pineMesh(const Island &island, int part, int parts) {
    numen::render::MeshData out;
    for (std::size_t k = 0; k < island.pines.size(); ++k) {
        if (int(k % std::size_t(parts)) != part) continue;
        const Pine &p = island.pines[k];
        numen::effects::PineRecipe recipe;
        recipe.seed = p.seed;
        recipe.height = p.height;
        recipe.radius = p.height * 0.26f;
        recipe.tiers = 6;
        recipe.segments = 12;
        recipe.droop = 0.25f;
        recipe.ragged = 0.4f;
        recipe.snow = 0;
        recipe.needles = Vec3{0.03f, 0.055f, 0.03f} * (0.8f + 0.4f * unit(p.seed + 9));
        recipe.bark = Vec3{0.1f, 0.07f, 0.05f};
        numen::render::MeshData tree = numen::effects::pine(recipe);
        Quat lean = Quat::axisAngle(Vec3{std::cos(p.turn), 0, std::sin(p.turn)}, p.lean);
        numen::render::append(out, tree, placed(p.root, lean * Quat::axisAngle(Vec3{0, 1, 0}, p.turn)));
    }
    return out;
}

numen::render::MeshData floatMesh() {
    numen::render::MeshData out;
    numen::render::MeshData glass = numen::render::sphere(0.15f, 28, 18, Vec3{0.025f, 0.11f, 0.065f}, 0.03f);
    numen::render::append(out, glass, numen::Transform{});
    Vec3 rope{0.24f, 0.18f, 0.11f};
    for (float y : {-0.09f, 0.0f, 0.09f}) {
        float r = std::sqrt(0.15f * 0.15f - y * y) + 0.004f;
        numen::render::append(out, numen::render::torus(r, 0.0055f, 40, 6, rope, 0.95f), placed(Vec3{0, y, 0}));
    }
    for (int k = 0; k < 4; ++k) {
        float a = float(k) * numen::kPi / 4;
        numen::render::append(out, numen::render::torus(0.154f, 0.0055f, 40, 6, rope, 0.95f),
                              placed(Vec3{}, Quat::axisAngle(Vec3{0, 1, 0}, a) * Quat::axisAngle(Vec3{1, 0, 0}, numen::kPi / 2)));
    }
    numen::render::append(out, numen::render::torus(0.03f, 0.008f, 16, 6, rope, 0.95f), placed(Vec3{0, 0.16f, 0}));
    return out;
}

numen::render::MeshData beaconMesh() {
    numen::render::MeshData out;
    for (int k = 0; k < 14; ++k) {
        float a = float(k) / 14 * 2 * numen::kPi;
        std::uint32_t s = mixed(900, std::uint32_t(k));
        float radius = 0.28f + 0.12f * unit(s);
        numen::render::MeshData stone = numen::render::rock(1, 2, s, 0.3f, Vec3{0.2f, 0.19f, 0.17f} * (0.8f + 0.3f * unit(s + 1)), 0.85f);
        numen::render::append(out, stone, placed(Vec3{std::cos(a) * 1.5f, radius * 0.5f, std::sin(a) * 1.5f},
                                                 Quat::axisAngle(Vec3{0, 1, 0}, a), Vec3{radius * 1.3f, radius, radius}));
    }
    return out;
}

numen::render::MeshData firewoodMesh() {
    numen::render::MeshData out;
    Vec3 wood{0.16f, 0.11f, 0.07f};
    for (int k = 0; k < 9; ++k) {
        float a = float(k) / 9 * 2 * numen::kPi;
        std::uint32_t s = mixed(950, std::uint32_t(k));
        float length = 1.5f + 0.3f * unit(s);
        Quat tilt = Quat::axisAngle(Vec3{0, 1, 0}, -(a + numen::kPi / 2)) * Quat::axisAngle(Vec3{1, 0, 0}, 0.42f);
        numen::render::MeshData log = numen::render::cylinder(0.05f + 0.025f * unit(s + 1), length, 8, wood * (0.8f + 0.4f * unit(s + 2)), 0.9f);
        numen::render::append(out, log, placed(Vec3{std::cos(a) * 0.62f, 0, std::sin(a) * 0.62f}, tilt));
    }
    return out;
}

}
