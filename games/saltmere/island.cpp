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

namespace {

struct Ground {
    int layer;
    Vec3 tint;
    float roughness;
    float occlusion;
};

float cavity(const Island &island, int column, int row) {
    const auto &f = island.field;
    float h = f.at(column, row);
    float sum = 0;
    int count = 0;
    for (int dr = -3; dr <= 3; dr += 3)
        for (int dc = -3; dc <= 3; dc += 3) {
            if (!dr && !dc) continue;
            int c = std::clamp(column + dc, 0, f.columns - 1), r = std::clamp(row + dr, 0, f.rows - 1);
            sum += f.at(c, r);
            ++count;
        }
    float rise = sum / float(count) - h;
    return std::clamp(1 - std::max(rise, 0.0f) * 0.12f, 0.55f, 1.0f);
}

Vec3 macro(Vec3 p) {
    const auto &nz = noise();
    float mid = nz.fbm(Vec2{p.x * 0.04f + 11, p.z * 0.04f - 5}, numen::procedural::Fractal{2, 1, 2.0f, 0.5f});
    float wide = nz.fbm(Vec2{p.x / 160 - 40, p.z / 160 + 23}, numen::procedural::Fractal{2, 1, 2.0f, 0.5f});
    float hue = nz.fbm(Vec2{p.x / 95 + 7, p.z / 95 + 61}, numen::procedural::Fractal{2, 1, 2.0f, 0.5f});
    float bright = 1 + 0.09f * mid + 0.13f * wide;
    return Vec3{bright * (1 + 0.05f * hue), bright, bright * (1 - 0.06f * hue)};
}

Ground classify(const Island &, Vec3 p, Vec3 n, float occlusion) {
    const auto &nz = noise();
    numen::procedural::Fractal patch{4, 1.0f / 9, 2.0f, 0.5f};
    numen::procedural::Fractal broad{3, 1.0f / 70, 2.0f, 0.5f};
    float wobble = nz.fbm(Vec2{p.x + 31, p.z - 17}, patch);
    float big = nz.fbm(Vec2{p.x - 300, p.z + 120}, broad);
    float slope = n.y + 0.06f * wobble;
    float outcrop = nz.ridged(Vec2{p.x * 1.3f + 77, p.z * 1.3f - 41}, numen::procedural::Fractal{4, 1.0f / 40, 2.0f, 0.5f});
    Ground g;
    g.occlusion = occlusion;
    float beach = 2.3f + 0.9f * wobble + 0.6f * big;
    if (p.y < beach && slope > 0.72f) {
        g.layer = 0;
        float wet = smooth(0.9f, 0.05f, p.y);
        float tone = 0.92f + 0.12f * big + 0.05f * wobble;
        g.tint = Vec3{1, 1, 1} * tone * (1 - 0.42f * wet);
        float lace = nz.ridged(Vec2{p.x * 2.6f, p.z * 2.6f}, numen::procedural::Fractal{3, 1, 2.1f, 0.55f});
        float foam = smooth(0.72f, 0.9f, lace) * smooth(0.0f, 0.15f, p.y) * smooth(0.65f, 0.35f, p.y);
        g.tint = g.tint * (1 - foam) + Vec3{1.45f, 1.45f, 1.42f} * foam;
        float drift = smooth(1.4f, 2.4f, p.y) * smooth(0.2f, 0.6f, nz.fbm(Vec2{p.x * 0.4f, p.z * 0.4f}, patch));
        g.tint = g.tint * (1 + 0.1f * drift);
        g.roughness = 0.95f - 0.5f * wet;
        return g;
    }
    bool rock = slope < 0.8f || (outcrop > 0.74f && p.y > 6) || (p.y < beach + 1.5f && slope < 0.86f);
    if (rock) {
        g.layer = 2;
        float tone = 0.9f + 0.18f * big + 0.08f * wobble;
        g.tint = Vec3{1, 1, 1} * tone;
        float moss = smooth(0.62f, 0.8f, n.y) * smooth(5, 14, p.y) * smooth(-0.2f, 0.4f, big + wobble * 0.5f);
        g.tint = g.tint * (1 - moss) + Vec3{0.55f, 0.72f, 0.38f} * tone * moss;
        float lichen = smooth(0.55f, 0.75f, nz.fbm(Vec2{p.x * 0.9f, p.z * 0.9f}, patch)) * smooth(3, 8, p.y);
        g.tint = g.tint * (1 - 0.3f * lichen) + Vec3{1.25f, 1.1f, 0.75f} * (0.3f * lichen);
        float splash = smooth(3.0f, 0.4f, p.y);
        g.tint = g.tint * (1 - 0.45f * splash);
        g.roughness = 0.85f - 0.3f * splash;
        return g;
    }
    g.layer = 1;
    float dry = smooth(-0.3f, 0.5f, big) * 0.6f + smooth(40, 90, p.y) * 0.3f + smooth(4, 2.5f, p.y) * 0.4f;
    float tone = 0.85f + 0.2f * wobble;
    g.tint = (Vec3{0.9f, 1.05f, 0.8f} * (1 - dry) + Vec3{1.55f, 1.25f, 0.8f} * dry) * tone;
    g.roughness = 0.92f;
    return g;
}

}

std::vector<numen::render::MeshData> groundMeshes(const Island &island, int layer) {
    const auto &f = island.field;
    const int tiles = 8;
    int cellsX = f.columns - 1, cellsZ = f.rows - 1;
    std::vector<Ground> grounds(std::size_t(f.columns * f.rows));
    std::vector<Vec3> normals(grounds.size());
    for (int r = 0; r < f.rows; ++r)
        for (int c = 0; c < f.columns; ++c) {
            std::size_t i = std::size_t(r * f.columns + c);
            normals[i] = f.normal(c, r);
            grounds[i] = classify(island, f.position(c, r), normals[i], cavity(island, c, r));
        }
    std::vector<numen::render::MeshData> out;
    for (int tz = 0; tz < tiles; ++tz)
        for (int tx = 0; tx < tiles; ++tx) {
            int c0 = tx * cellsX / tiles, c1 = (tx + 1) * cellsX / tiles;
            int r0 = tz * cellsZ / tiles, r1 = (tz + 1) * cellsZ / tiles;
            numen::render::MeshData m;
            std::vector<std::int64_t> index(std::size_t((c1 - c0 + 1) * (r1 - r0 + 1)), -1);
            auto vertex = [&](int c, int r) {
                std::size_t local = std::size_t((r - r0) * (c1 - c0 + 1) + (c - c0));
                if (index[local] >= 0) return std::uint32_t(index[local]);
                std::size_t i = std::size_t(r * f.columns + c);
                const Ground &g = grounds[i];
                numen::render::Vertex v;
                v.position = f.position(c, r);
                v.normal = normals[i];
                v.albedo = g.tint * macro(v.position);
                v.roughness = g.roughness;
                v.occlusion = g.occlusion;
                m.add(v);
                index[local] = std::int64_t(m.vertexCount() - 1);
                return std::uint32_t(index[local]);
            };
            for (int r = r0; r < r1; ++r)
                for (int c = c0; c < c1; ++c) {
                    Vec3 centre = (f.position(c, r) + f.position(c + 1, r + 1)) * 0.5f;
                    if (centre.y < -6) continue;
                    Vec3 n = normalize(normals[std::size_t(r * f.columns + c)] + normals[std::size_t((r + 1) * f.columns + c + 1)]);
                    if (layer >= 0 && classify(island, centre, n, 1).layer != layer) continue;
                    std::uint32_t a = vertex(c, r), b = vertex(c + 1, r), d = vertex(c, r + 1), e = vertex(c + 1, r + 1);
                    m.triangle(a, d, b);
                    m.triangle(b, d, e);
                }
            if (m.vertexCount() > 0) out.push_back(std::move(m));
        }
    return out;
}

numen::render::MeshData tuftMesh(int variant, int variants) {
    numen::render::MeshData out;
    float dry = float(variant) / float(std::max(variants - 1, 1));
    std::uint32_t seed = 71000 + std::uint32_t(variant) * 97;
    const int blades = 7;
    for (int b = 0; b < blades; ++b) {
        std::uint32_t bs = mixed(seed, std::uint32_t(10 + b));
        float a = unit(bs) * 2 * numen::kPi;
        float spread = 0.1f * std::sqrt(unit(bs + 1));
        Vec3 root{std::cos(a) * spread, -0.02f, std::sin(a) * spread};
        float height = 0.38f * (0.55f + 0.6f * unit(bs + 2));
        float face = unit(bs + 3) * 2 * numen::kPi;
        Vec3 side{std::cos(face), 0, std::sin(face)};
        float lean = 0.15f + 0.45f * unit(bs + 4);
        Vec3 bend = Vec3{-side.z, 0, side.x} * (lean * height);
        float width = 0.012f + 0.01f * unit(bs + 5);
        float shade = 0.75f + 0.5f * unit(bs + 6);
        float straw = std::clamp(dry * (0.4f + 0.9f * unit(bs + 7)), 0.0f, 1.0f);
        Vec3 base = (Vec3{0.05f, 0.085f, 0.025f} * (1 - straw) + Vec3{0.2f, 0.16f, 0.075f} * straw) * shade;
        Vec3 tipColour = (Vec3{0.11f, 0.16f, 0.05f} * (1 - straw) + Vec3{0.33f, 0.27f, 0.13f} * straw) * shade;
        Vec3 mid = root + Vec3{0, height * 0.55f, 0} + bend * 0.3f;
        Vec3 tip = root + Vec3{0, height, 0} + bend;
        numen::render::Vertex v;
        v.normal = normalize(Vec3{0, 0.8f, 0} + bend * 0.6f);
        v.roughness = 0.7f;
        auto put = [&](Vec3 p, Vec3 colour, float occlusion) {
            v.position = p;
            v.albedo = colour;
            v.occlusion = occlusion;
            out.add(v);
            return std::uint32_t(out.vertexCount() - 1);
        };
        std::uint32_t r0 = put(root - side * width, base, 0.45f);
        std::uint32_t r1 = put(root + side * width, base, 0.45f);
        std::uint32_t m0 = put(mid - side * (width * 0.7f), (base + tipColour) * 0.5f, 0.8f);
        std::uint32_t m1 = put(mid + side * (width * 0.7f), (base + tipColour) * 0.5f, 0.8f);
        std::uint32_t t = put(tip, tipColour, 1.0f);
        out.triangle(r0, m0, r1);
        out.triangle(r1, m0, m1);
        out.triangle(m0, t, m1);
    }
    return out;
}

std::vector<numen::Transform> tuftPlaces(const Island &island, int variant, int variants) {
    std::vector<numen::Transform> out;
    const auto &nz = noise();
    Vec2 centre{island.landing.x, island.landing.z};
    std::uint32_t seed = 70000;
    const float spacing = 0.8f, reach = 230;
    for (float z = -reach; z <= reach; z += spacing)
        for (float x = -reach; x <= reach; x += spacing) {
            ++seed;
            Vec2 at = centre + Vec2{x + (unit(mixed(seed, 1)) - 0.5f) * spacing, z + (unit(mixed(seed, 2)) - 0.5f) * spacing};
            float d = length(at - centre);
            if (d > reach) continue;
            float dry = smooth(-0.2f, 0.6f, nz.fbm(at * 0.013f, numen::procedural::Fractal{2, 1, 2, 0.5f}));
            int pick = std::clamp(int((dry + (unit(mixed(seed, 5)) - 0.5f) * 0.3f) * float(variants)), 0, variants - 1);
            if (pick != variant) continue;
            float clump = nz.fbm(at * 0.11f, numen::procedural::Fractal{3, 1, 2, 0.5f});
            float keep = smooth(reach, 60, d) * 0.6f + 0.4f;
            if (unit(mixed(seed, 3)) > keep * smooth(-0.35f, 0.25f, clump)) continue;
            float h = island.height(at);
            Vec3 n = island.normal(at);
            if (classify(island, Vec3{at.x, h, at.y}, n, 1).layer != 1) continue;
            float tall = (0.6f + 0.8f * unit(mixed(seed, 4))) * (0.6f + 0.4f * smooth(-0.3f, 0.4f, clump));
            float wide = 0.8f + 0.5f * unit(mixed(seed, 6));
            Quat turn = Quat::axisAngle(Vec3{0, 1, 0}, unit(mixed(seed, 7)) * 6.28f);
            out.push_back(placed(Vec3{at.x, h, at.y}, turn, Vec3{wide, tall, wide}));
        }
    return out;
}

numen::render::MeshData pebbleShape(int variant) {
    numen::render::MeshData piece = numen::render::rock(1, 1, std::uint32_t(400 + variant % 6), 0.35f, Vec3{1, 1, 1}, 0.8f);
    bool wet = variant >= 6;
    std::uint32_t s = 91000 + std::uint32_t(variant);
    float tone = 0.6f + 0.4f * unit(mixed(s, 5));
    float warm = unit(mixed(s, 6));
    Vec3 albedo = Vec3{0.3f, 0.29f, 0.27f} * tone * (1 - warm * 0.3f) + Vec3{0.36f, 0.3f, 0.22f} * (tone * warm * 0.3f);
    if (wet) albedo = albedo * 0.6f;
    float lowest = 1e9f;
    for (std::size_t i = 0; i < piece.vertexCount(); ++i) lowest = std::min(lowest, piece.vertices[i * numen::render::kVertexFloats + 1]);
    piece.bounds = numen::Bounds3{};
    for (std::size_t i = 0; i < piece.vertexCount(); ++i) {
        float *v = &piece.vertices[i * numen::render::kVertexFloats];
        v[1] -= lowest * 0.7f;
        v[6] = albedo.x;
        v[7] = albedo.y;
        v[8] = albedo.z;
        v[9] = wet ? 0.3f : 0.8f;
        piece.bounds.include(Vec3{v[0], v[1], v[2]});
    }
    return piece;
}

std::vector<numen::Transform> pebblePlaces(const Island &island, int variant) {
    std::vector<numen::Transform> out;
    Vec2 centre{island.landing.x, island.landing.z};
    std::uint32_t seed = 90000;
    int count = 0;
    while (count < 9000 && seed < 900000) {
        ++seed;
        float a = unit(mixed(seed, 1)) * 2 * numen::kPi;
        float d = 240 * std::sqrt(unit(mixed(seed, 2)));
        Vec2 at = centre + Vec2{std::cos(a), std::sin(a)} * d;
        float h = island.height(at);
        if (h < -0.4f || h > 6) continue;
        Vec3 n = island.normal(at);
        int layer = classify(island, Vec3{at.x, h, at.y}, n, 1).layer;
        if (layer == 1 && unit(mixed(seed, 3)) > 0.15f) continue;
        ++count;
        int shape = int(mixed(seed, 7) % 6u) + (h < 0.8f ? 6 : 0);
        if (shape != variant) continue;
        float size = 0.025f + 0.14f * std::pow(unit(mixed(seed, 4)), 2.5f);
        Quat turn = Quat::axisAngle(normalize(Vec3{(unit(mixed(seed, 8)) - 0.5f) * 0.4f, 1, (unit(mixed(seed, 9)) - 0.5f) * 0.4f}),
                                    unit(mixed(seed, 10)) * 6.28f);
        Vec3 scale{size * (1 + 0.5f * unit(mixed(seed, 11))), size * (0.45f + 0.3f * unit(mixed(seed, 12))), size};
        out.push_back(placed(Vec3{at.x, h - scale.y * 0.15f, at.y}, turn, scale));
    }
    return out;
}

namespace {

numen::render::MeshData weathered(std::uint32_t seed, int subdivisions, bool layered, Vec3 albedo, float roughness) {
    numen::render::MeshData m = numen::render::icosphere(1, subdivisions, albedo, roughness);
    const auto &nz = noise();
    Vec3 offset{unit(seed) * 50, unit(seed + 1) * 50, unit(seed + 2) * 50};
    numen::procedural::Fractal lumps{4, 1.3f, 2.0f, 0.5f};
    numen::procedural::Fractal grain{3, 6.0f, 2.1f, 0.5f};
    Vec3 cleave = normalize(Vec3{unit(seed + 3) - 0.5f, unit(seed + 4) - 0.5f, unit(seed + 5) - 0.5f});
    std::size_t count = m.vertexCount();
    std::vector<float> crackDepth(count);
    for (std::size_t i = 0; i < count; ++i) {
        float *v = &m.vertices[i * numen::render::kVertexFloats];
        Vec3 d = normalize(Vec3{v[0], v[1], v[2]});
        Vec3 q = d + offset;
        float r = 1 + 0.28f * nz.solidFbm(q, lumps) + 0.05f * nz.solidFbm(q * 1.7f, grain);
        float facet = std::fabs(dot(d, cleave));
        r -= 0.12f * smooth(0.75f, 0.95f, facet) * (facet - 0.75f);
        float c1 = std::fabs(nz.solid(q * 3.1f, 7));
        float c2 = std::fabs(nz.solid(q * 7.3f + Vec3{9, 3, 1}, 8));
        float crack = (1 - smooth(0.0f, 0.06f, c1)) * 0.07f + (1 - smooth(0.0f, 0.04f, c2)) * 0.025f;
        if (layered) {
            float band = std::fabs(std::sin((d.y + 0.05f * nz.solid(q * 2, 9)) * 22));
            crack += (1 - smooth(0.0f, 0.18f, band)) * 0.035f;
            r += 0.03f * std::floor((d.y + 1) * 6) / 6;
        }
        r -= crack;
        crackDepth[i] = crack;
        v[0] = d.x * r;
        v[1] = d.y * r;
        v[2] = d.z * r;
    }
    std::vector<Vec3> normals(count, Vec3{});
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        std::uint32_t ia = m.indices[t], ib = m.indices[t + 1], ic = m.indices[t + 2];
        auto pos = [&](std::uint32_t k) {
            const float *v = &m.vertices[k * numen::render::kVertexFloats];
            return Vec3{v[0], v[1], v[2]};
        };
        Vec3 face = cross(pos(ib) - pos(ia), pos(ic) - pos(ia));
        normals[ia] += face;
        normals[ib] += face;
        normals[ic] += face;
    }
    for (std::size_t i = 0; i < count; ++i) {
        float *v = &m.vertices[i * numen::render::kVertexFloats];
        Vec3 n = normalize(normals[i]);
        Vec3 radial = normalize(Vec3{v[0], v[1], v[2]});
        if (dot(n, radial) < 0) n = n * -1.0f;
        v[3] = n.x;
        v[4] = n.y;
        v[5] = n.z;
        float dark = 1 - std::min(1.0f, crackDepth[i] * 9);
        v[6] *= 0.55f + 0.45f * dark;
        v[7] *= 0.55f + 0.45f * dark;
        v[8] *= 0.55f + 0.45f * dark;
        v[12] = 0.5f + 0.5f * dark;
    }
    return m;
}

void weather(numen::render::MeshData &m, std::size_t from, float lichen, float seaLevel) {
    const auto &nz = noise();
    for (std::size_t i = from; i < m.vertexCount(); ++i) {
        float *v = &m.vertices[i * numen::render::kVertexFloats];
        Vec3 p{v[0], v[1], v[2]};
        float up = v[4];
        float spots = smooth(0.35f, 0.6f, nz.solidFbm(p * 1.9f, numen::procedural::Fractal{3, 1, 2, 0.5f}));
        float l = spots * smooth(0.2f, 0.7f, up) * lichen;
        Vec3 colour{v[6], v[7], v[8]};
        Vec3 crust = (unit(std::uint32_t(std::fabs(p.x) * 3 + std::fabs(p.z))) < 0.5f) ? Vec3{0.42f, 0.38f, 0.22f} : Vec3{0.34f, 0.34f, 0.3f};
        colour = colour * (1 - l) + crust * l;
        float wet = smooth(seaLevel + 1.6f, seaLevel + 0.2f, p.y);
        float algae = smooth(seaLevel + 0.9f, seaLevel + 0.1f, p.y);
        colour = colour * (1 - 0.5f * wet);
        colour = colour * (1 - algae * 0.6f) + Vec3{0.03f, 0.045f, 0.02f} * (algae * 0.6f);
        v[6] = colour.x;
        v[7] = colour.y;
        v[8] = colour.z;
        v[9] = v[9] * (1 - 0.6f * wet);
    }
}

}

numen::render::MeshData boulderMesh(const Island &island) {
    numen::render::MeshData out;
    for (const Boulder &b : island.boulders) {
        float tone = 0.85f + 0.35f * unit(b.seed);
        Vec3 albedo = Vec3{0.3f, 0.29f, 0.27f} * tone;
        numen::render::MeshData piece = weathered(b.seed, b.radius > 1.1f ? 4 : 3, false, albedo, 0.82f);
        Quat turn = Quat::axisAngle(normalize(Vec3{unit(b.seed + 1) - 0.5f, 1, unit(b.seed + 2) - 0.5f}), unit(b.seed + 3) * 6.28f);
        Vec3 scale{b.radius * (1.1f + 0.3f * unit(b.seed + 4)), b.radius * (0.7f + 0.25f * unit(b.seed + 5)), b.radius};
        std::size_t from = out.vertexCount();
        numen::render::append(out, piece, placed(b.centre, turn, scale));
        weather(out, from, 0.8f, 0);
    }
    return out;
}

numen::render::MeshData stackMesh(const Island &island) {
    numen::render::MeshData out;
    for (const Boulder &b : island.stacks) {
        Vec3 albedo = Vec3{0.24f, 0.23f, 0.215f} * (0.85f + 0.3f * unit(b.seed));
        numen::render::MeshData piece = weathered(b.seed, 4, true, albedo, 0.75f);
        Quat turn = Quat::axisAngle(Vec3{0, 1, 0}, unit(b.seed + 3) * 6.28f);
        Vec3 scale{b.radius * 1.2f, b.radius * (0.8f + 0.9f * unit(b.seed + 5)), b.radius};
        std::size_t from = out.vertexCount();
        numen::render::append(out, piece, placed(b.centre, turn, scale));
        weather(out, from, 0.5f, 0);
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
