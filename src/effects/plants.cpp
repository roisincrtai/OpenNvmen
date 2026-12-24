#include "plants.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace numen::effects {

render::MeshData pine(const PineRecipe &r) {
    render::MeshData mesh;
    auto add = [&](Vec3 p, Vec3 n, Vec3 albedo, float roughness, float occlusion) {
        render::Vertex v;
        v.position = p;
        v.normal = normalize(n);
        v.albedo = albedo;
        v.roughness = roughness;
        v.occlusion = occlusion;
        mesh.add(v);
    };
    int segments = std::max(r.segments, 5);
    float trunkHeight = r.height * 0.25f;
    float trunk = r.radius * 0.09f;
    for (int s = 0; s <= segments; ++s) {
        float a = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
        Vec3 n{std::cos(a), 0, std::sin(a)};
        add(n * trunk, n, r.bark, 0.9f, 0.6f);
        add(n * (trunk * 0.6f) + Vec3{0, trunkHeight + r.height * 0.2f, 0}, n, r.bark, 0.9f, 0.5f);
    }
    for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) {
        mesh.triangle(s * 2, s * 2 + 1, s * 2 + 2);
        mesh.triangle(s * 2 + 1, s * 2 + 3, s * 2 + 2);
    }
    int tiers = std::max(r.tiers, 1);
    for (int t = 0; t < tiers; ++t) {
        float u = static_cast<float>(t) / static_cast<float>(tiers);
        float base = trunkHeight + (r.height - trunkHeight) * u * 0.92f;
        float tierHeight = (r.height - trunkHeight) * (1.6f / static_cast<float>(tiers)) * (1 - u * 0.25f);
        float spread = r.radius * (1 - u * 0.85f) * (0.9f + 0.2f * random(r.seed, static_cast<std::uint32_t>(t), 0, 50));
        float twist = 2 * kPi * random(r.seed, static_cast<std::uint32_t>(t), 0, 51);
        auto tip = static_cast<std::uint32_t>(mesh.vertexCount());
        float tipOcclusion = 0.9f;
        add({0, base + tierHeight, 0}, {0, 1, 0}, r.needles + (r.snowColour - r.needles) * (r.snow * 0.9f), 0.8f, tipOcclusion);
        auto ring = static_cast<std::uint32_t>(mesh.vertexCount());
        for (int s = 0; s <= segments; ++s) {
            float a = 2 * kPi * static_cast<float>(s % segments) / static_cast<float>(segments) + twist;
            float jag = 1 + r.ragged * (2 * random(r.seed, static_cast<std::uint32_t>(t * 97 + s % segments), 1, 52) - 1);
            float reach = spread * jag;
            float drop = r.droop * reach * (0.8f + 0.4f * random(r.seed, static_cast<std::uint32_t>(t * 97 + s % segments), 1, 53));
            Vec3 rim{std::cos(a) * reach, base - drop, std::sin(a) * reach};
            Vec3 slopeUp = normalize(Vec3{std::cos(a) * tierHeight, reach, std::sin(a) * tierHeight});
            float snowy = std::clamp(r.snow * (0.7f + 0.6f * random(r.seed, static_cast<std::uint32_t>(t * 97 + s % segments), 1, 54)), 0.0f, 1.0f);
            add(rim, slopeUp, r.needles + (r.snowColour - r.needles) * snowy, 0.85f, 0.55f + 0.3f * u);
        }
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) mesh.triangle(tip, ring + s + 1, ring + s);
        auto under = static_cast<std::uint32_t>(mesh.vertexCount());
        add({0, base + tierHeight * 0.15f, 0}, {0, -1, 0}, r.needles * 0.6f, 0.9f, 0.3f);
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) mesh.triangle(under, ring + s, ring + s + 1);
    }
    return mesh;
}

namespace {

struct Grower {
    const TreeRecipe &r;
    render::MeshData mesh;
    std::uint32_t drawn = 0;

    float chance() { return random(r.seed, drawn++, static_cast<std::uint32_t>(r.kind), 61); }
    float between(float a, float b) { return a + (b - a) * chance(); }

    std::uint32_t point(Vec3 p, Vec3 n, Vec3 colour, float open, float roughness = 0.9f) {
        render::Vertex v;
        v.position = p;
        v.normal = length(n) > 1e-5f ? normalize(n) : Vec3{0, 1, 0};
        v.albedo = colour;
        v.roughness = roughness;
        v.occlusion = std::clamp(open, 0.1f, 1.0f);
        mesh.add(v);
        return static_cast<std::uint32_t>(mesh.vertexCount() - 1);
    }

    void limb(const std::vector<Vec3> &path, float from, float to, int sides, Vec3 low, Vec3 high, float open) {
        std::uint32_t first = 0;
        const auto count = path.size();
        for (std::size_t k = 0; k < count; ++k) {
            const float u = static_cast<float>(k) / static_cast<float>(count - 1), radius = from + (to - from) * u;
            const Vec3 ahead = normalize(path[std::min(k + 1, count - 1)] - path[k > 0 ? k - 1 : 0]);
            const Vec3 side = normalize(cross(ahead, std::fabs(ahead.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0})), other = cross(side, ahead);
            for (int s = 0; s <= sides; ++s) {
                const float a = 2 * kPi * static_cast<float>(s % sides) / static_cast<float>(sides);
                const Vec3 n = side * std::cos(a) + other * std::sin(a);
                const std::uint32_t at = point(path[k] + n * radius, n, low + (high - low) * u, open);
                if (k == 0 && s == 0) first = at;
            }
        }
        const auto ring = static_cast<std::uint32_t>(sides + 1);
        for (std::uint32_t k = 0; k + 1 < static_cast<std::uint32_t>(count); ++k)
            for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(sides); ++s) {
                const std::uint32_t a = first + k * ring + s;
                mesh.triangle(a, a + ring, a + 1);
                mesh.triangle(a + 1, a + ring, a + ring + 1);
            }
    }

    void blade(Vec3 root, Vec3 tip, Vec3 across, float width, Vec3 outward, Vec3 inner, Vec3 outer, float openIn, float openOut, float widest = 0.4f) {
        const Vec3 middle = root + (tip - root) * widest, half = across * (width * 0.5f);
        const Vec3 up = outward + Vec3{0, 0.35f, 0};
        const std::uint32_t a = point(root, up, inner, openIn), b = point(middle - half, up - across * 0.5f, inner + (outer - inner) * 0.6f, (openIn + openOut) * 0.5f);
        const std::uint32_t c = point(tip, up, outer, openOut), d = point(middle + half, up + across * 0.5f, inner + (outer - inner) * 0.6f, (openIn + openOut) * 0.5f);
        mesh.triangle(a, b, c);
        mesh.triangle(a, c, d);
    }

    std::vector<Vec3> trunk(float height, float wander, int parts) {
        const float a = between(0, 2 * kPi), b = between(0, 2 * kPi), lean = between(0, wander);
        std::vector<Vec3> path;
        for (int k = 0; k <= parts; ++k) {
            const float u = static_cast<float>(k) / static_cast<float>(parts);
            path.push_back({lean * height * u * u * std::cos(a) + wander * height * 0.35f * std::sin(u * 5 + b) * u, height * u, lean * height * u * u * std::sin(a) + wander * height * 0.35f * std::cos(u * 4 + a) * u});
        }
        return path;
    }

    static Vec3 along(const std::vector<Vec3> &path, float u) {
        const float x = std::clamp(u, 0.0f, 1.0f) * static_cast<float>(path.size() - 1);
        const auto k = std::min(static_cast<std::size_t>(x), path.size() - 2);
        return path[k] + (path[k + 1] - path[k]) * (x - static_cast<float>(k));
    }

    Vec3 tone(float light) {
        const float shift = between(0.82f, 1.18f);
        const Vec3 c = r.leaves + (r.young - r.leaves) * std::clamp(light, 0.0f, 1.0f);
        return {c.x * shift, c.y * between(0.93f, 1.07f), c.z * shift};
    }

    void frond(Vec3 root, float azimuth, float rise, float reach, float droop, float breadth, float height) {
        const Vec3 out{std::cos(azimuth), 0, std::sin(azimuth)};
        const float tilt = r.detail > 0.6f ? between(-0.25f, 0.25f) : (chance() < 0.5f ? -0.75f : 0.75f);
        const Vec3 across = normalize(Vec3{-out.z, tilt, out.x});
        const auto place = [&](float u) { return root + out * (reach * u) + Vec3{0, reach * (rise * u - droop * u * u + 0.12f * u * u * u), 0}; };
        const Vec3 inner = tone(0) * 0.6f, outer = tone(0.35f + 0.65f * height);
        const float deep = 0.22f + 0.25f * height;
        const Vec3 tip = place(1);
        blade(root, tip, across, reach * breadth * (r.detail > 0.6f ? 0.34f : r.detail > 0.25f ? 0.55f : 1.0f), out, inner, outer, deep, 0.95f, 0.55f);
        const int twigs = r.detail > 0.6f ? 3 : r.detail > 0.25f ? 1 : 0;
        for (int k = 0; k < twigs; ++k)
            for (int side = -1; side <= 1; side += 2) {
                const float u = twigs == 1 ? 0.4f : 0.24f + 0.23f * static_cast<float>(k) + between(-0.05f, 0.05f), length = reach * breadth * (0.78f - 0.5f * u) * between(0.75f, 1.2f);
                const Vec3 from = place(u), aim = normalize(out * between(0.7f, 1.0f) + across * (static_cast<float>(side) * between(0.6f, 0.95f)));
                const Vec3 to = from + aim * length + Vec3{0, -length * between(0.12f, 0.42f), 0};
                blade(from, to, normalize(cross(aim, Vec3{0, 1, 0})), length * between(0.3f, 0.46f), normalize(out + aim), inner, tone(0.3f + 0.7f * height), deep + 0.15f, 0.9f, 0.45f);
            }
    }

    void conifer() {
        const bool fir = r.kind == TreeKind::Fir, larch = r.kind == TreeKind::Larch;
        const auto path = trunk(r.height, 0.018f, r.detail > 0.6f ? 7 : 3);
        limb(path, r.height * 0.0095f + 0.04f, 0.012f, r.detail > 0.6f ? 7 : r.detail > 0.25f ? 5 : 3, r.bark * 0.8f, r.bark, 0.55f);
        const float foot = (fir ? 0.03f : larch ? 0.12f : 0.03f) + between(0.0f, 0.1f), full = fir ? 0.72f : 0.95f;
        const int count = r.detail > 0.6f ? 156 : r.detail > 0.25f ? 88 : 34;
        const float heavy = between(0, 2 * kPi), lop = between(0.05f, 0.24f), golden = 2.39996f, turn = between(0, 6);
        for (int k = 0; k < count; ++k) {
            const float x = (static_cast<float>(k) + between(0.0f, 0.9f)) / static_cast<float>(count), u = foot + (0.975f - foot) * std::pow(x, 0.9f), top = (u - foot) / (1 - foot);
            if (chance() < (larch ? 0.16f : 0.07f)) continue;
            const float azimuth = turn + golden * static_cast<float>(k) + between(-0.4f, 0.4f);
            float reach = r.spread * std::pow(1 - top, full) * (0.72f + 0.28f * smooth(top * 7)) + 0.12f * r.spread * (1 - top) + 0.018f * r.height;
            reach *= between(0.7f, 1.16f) * (1 + lop * std::cos(azimuth - heavy));
            const float rise = fir ? 0.1f + 0.5f * top : -0.1f + 0.85f * top * top, droop = fir ? 0.1f : larch ? 0.2f : 0.34f * (1 - top) + 0.1f;
            frond(along(path, u), azimuth, rise + between(-0.08f, 0.08f), reach, droop, (r.detail > 0.6f ? 0.8f : 1.1f) * (larch ? 0.8f : 1.0f), top);
        }
        const Vec3 peak = path.back();
        for (int k = 0; k < 3; ++k) {
            const float a = heavy + 2.1f * static_cast<float>(k);
            blade(along(path, 0.93f), peak + Vec3{0, r.height * 0.015f, 0}, {std::cos(a), 0, std::sin(a)}, r.height * 0.016f, {std::cos(a), 0.4f, std::sin(a)}, tone(0.5f), tone(1), 0.7f, 1);
        }
    }

    static float smooth(float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3 - 2 * x);
    }

    void clump(Vec3 centre, Vec3 middle, float radius, int leaves, float size, float flat) {
        for (int k = 0; k < leaves; ++k) {
            const float a = between(0, 2 * kPi), y = between(-0.75f, 1), c = std::sqrt(std::max(1 - y * y, 0.0f)), depth = std::cbrt(between(0.35f, 1));
            const Vec3 way{std::cos(a) * c, y, std::sin(a) * c}, at = centre + Vec3{way.x * radius, way.y * radius * flat, way.z * radius} * depth;
            Vec3 aim = normalize(way + Vec3{between(-0.8f, 0.8f), between(-0.9f, 0.4f), between(-0.8f, 0.8f)});
            Vec3 across = cross(aim, way);
            across = length(across) > 0.05f ? normalize(across) : normalize(cross(aim, Vec3{0.3f, 1, 0.2f}));
            const float span = size * between(0.65f, 1.35f), light = 0.5f + 0.5f * way.y;
            const Vec3 outward = normalize(way * 0.7f + normalize(at - middle));
            blade(at - aim * (span * 0.5f), at + aim * (span * 0.5f), across, span * between(0.5f, 0.85f), outward, tone(light * 0.5f), tone(light), 0.3f + 0.4f * light * depth, 0.55f + 0.45f * light, between(0.35f, 0.6f));
        }
    }

    void crowned() {
        const bool pine = r.kind == TreeKind::ScotsPine, birch = r.kind == TreeKind::Birch, shrub = r.kind == TreeKind::Shrub;
        const int sides = r.detail > 0.6f ? 7 : r.detail > 0.25f ? 5 : 3;
        const float stem = r.height * (pine ? 0.96f : birch ? 0.94f : 0.8f), foot = shrub ? 0.0f : pine ? between(0.5f, 0.66f) : birch ? between(0.2f, 0.34f) : between(0.16f, 0.28f);
        const auto path = trunk(stem, pine ? 0.06f : shrub ? 0.12f : 0.045f, r.detail > 0.6f ? 7 : 3);
        const Vec3 high = pine ? Vec3{0.24f, 0.115f, 0.05f} : r.bark * 0.75f;
        if (!shrub) limb(path, r.height * (birch ? 0.0075f : 0.012f) + 0.05f, 0.03f, sides, r.bark, high, 0.6f);
        const Vec3 middle = along(path, 1) * 0.35f + Vec3{0, r.height * (foot + 1) * 0.45f, 0};
        const int limbs = pine ? 13 : shrub ? 7 : birch ? 19 : 22;
        const int per = pine ? (r.detail > 0.6f ? 52 : r.detail > 0.25f ? 20 : 6) : (r.detail > 0.6f ? 72 : r.detail > 0.25f ? 26 : 7);
        const float grain = (r.detail > 0.6f ? 1.0f : r.detail > 0.25f ? 1.6f : 2.9f) * (shrub ? 0.36f : pine ? 0.5f : birch ? 0.44f : 0.58f) * (0.6f + r.height * 0.024f);
        const float turn = between(0, 6);
        for (int k = 0; k < limbs; ++k) {
            const float x = (static_cast<float>(k) + between(0.1f, 0.9f)) / static_cast<float>(limbs), u = foot + (1 - foot) * x, a = turn + 2.39996f * static_cast<float>(k) + between(-0.5f, 0.5f);
            const float bulge = pine ? 0.55f + 0.45f * std::sin(kPi * std::min(x + 0.18f, 1.0f)) : std::pow(std::max(std::sin(kPi * (0.12f + 0.86f * x)), 0.0f), birch ? 0.8f : 0.55f);
            const float reach = r.spread * bulge * between(0.55f, 1.0f), rise = pine ? between(0.0f, 0.35f) : birch ? between(0.35f, 0.8f) : between(0.2f, 0.6f);
            const Vec3 root = along(path, (u * r.height / stem) * (pine ? 0.99f : 0.9f)), out{std::cos(a), 0, std::sin(a)};
            const Vec3 end = root + out * (reach * 0.72f) + Vec3{0, reach * rise * 0.7f, 0};
            if (r.detail > 0.25f && !shrub) limb({root, root + (end - root) * 0.55f + Vec3{0, reach * 0.06f, 0}, end}, r.height * 0.0045f + 0.02f, 0.015f, 3, high, high * 0.8f, 0.4f);
            const float radius = r.spread * (pine ? between(0.24f, 0.4f) : shrub ? between(0.42f, 0.6f) : between(0.3f, 0.48f));
            clump(end + (birch ? Vec3{0, -radius * 0.25f, 0} : Vec3{}), middle, radius, per, grain, pine ? 0.5f : birch ? 1.15f : 0.8f);
        }
    }

    void dead() {
        const auto path = trunk(r.height, 0.04f, r.detail > 0.6f ? 7 : 3);
        limb(path, r.height * 0.016f + 0.06f, 0.05f, r.detail > 0.6f ? 7 : 4, r.bark, r.bark * 1.15f, 0.75f);
        const int count = r.detail > 0.6f ? 26 : r.detail > 0.25f ? 14 : 6;
        for (int k = 0; k < count; ++k) {
            const float u = between(0.2f, 0.97f), a = 2.39996f * static_cast<float>(k), reach = r.spread * (1.05f - u) * between(0.3f, 1.0f);
            const Vec3 root = along(path, u), out{std::cos(a), 0, std::sin(a)};
            limb({root, root + out * (reach * 0.6f) + Vec3{0, reach * between(-0.1f, 0.2f), 0}, root + out * reach + Vec3{0, reach * between(-0.35f, 0.25f), 0}}, 0.05f, 0.012f, 3, r.bark, r.bark, 0.8f);
        }
    }
};

}

TreeRecipe treeRecipe(TreeKind kind, std::uint32_t seed, bool autumn) {
    TreeRecipe r;
    r.kind = kind;
    r.seed = seed;
    const auto between = [&](std::uint32_t k, float a, float b) { return a + (b - a) * random(seed, k, static_cast<std::uint32_t>(kind), 62); };
    const float hue = between(3, 0, 1);
    switch (kind) {
    case TreeKind::Spruce:
        r.height = between(1, 19, 29);
        r.spread = r.height * between(2, 0.13f, 0.19f);
        r.leaves = {0.02f + 0.012f * hue, 0.042f + 0.012f * hue, 0.022f};
        r.young = {0.05f + 0.03f * hue, 0.09f + 0.015f * hue, 0.035f};
        break;
    case TreeKind::Fir:
        r.height = between(1, 16, 26);
        r.spread = r.height * between(2, 0.17f, 0.23f);
        r.leaves = {0.02f, 0.044f, 0.024f + 0.006f * hue};
        r.young = {0.052f, 0.092f, 0.042f + 0.008f * hue};
        break;
    case TreeKind::ScotsPine:
        r.height = between(1, 16, 24);
        r.spread = r.height * between(2, 0.19f, 0.27f);
        r.leaves = {0.032f, 0.058f, 0.034f};
        r.young = {0.08f, 0.12f, 0.06f};
        r.bark = {0.11f, 0.075f, 0.055f};
        break;
    case TreeKind::Birch:
        r.height = between(1, 11, 18);
        r.spread = r.height * between(2, 0.19f, 0.26f);
        r.leaves = autumn ? Vec3{0.34f, 0.19f, 0.025f} : Vec3{0.06f, 0.1f, 0.025f};
        r.young = autumn ? Vec3{0.62f, 0.4f, 0.05f} : Vec3{0.15f, 0.21f, 0.055f};
        r.bark = {0.46f, 0.44f, 0.4f};
        break;
    case TreeKind::Beech:
        r.height = between(1, 13, 21);
        r.spread = r.height * between(2, 0.3f, 0.4f);
        r.leaves = autumn ? Vec3{0.24f + 0.1f * hue, 0.075f, 0.014f} : Vec3{0.038f, 0.075f, 0.02f};
        r.young = autumn ? Vec3{0.5f + 0.1f * hue, 0.18f + 0.08f * hue, 0.025f} : Vec3{0.1f, 0.165f, 0.042f};
        r.bark = {0.15f, 0.135f, 0.115f};
        break;
    case TreeKind::Larch:
        r.height = between(1, 16, 26);
        r.spread = r.height * between(2, 0.16f, 0.21f);
        r.leaves = autumn ? Vec3{0.34f, 0.17f, 0.025f} : Vec3{0.055f, 0.095f, 0.032f};
        r.young = autumn ? Vec3{0.64f, 0.38f, 0.06f} : Vec3{0.12f, 0.19f, 0.06f};
        break;
    case TreeKind::Shrub:
        r.height = between(1, 1.3f, 3.2f);
        r.spread = r.height * between(2, 0.55f, 0.85f);
        r.leaves = autumn ? Vec3{0.24f, 0.08f, 0.02f} : Vec3{0.045f, 0.075f, 0.022f};
        r.young = autumn ? Vec3{0.44f, 0.2f, 0.035f} : Vec3{0.11f, 0.155f, 0.045f};
        break;
    case TreeKind::Snag:
        r.height = between(1, 9, 19);
        r.spread = r.height * 0.13f;
        r.bark = {0.24f, 0.22f, 0.2f};
        break;
    }
    return r;
}

render::MeshData tree(const TreeRecipe &r) {
    Grower g{r, {}};
    switch (r.kind) {
    case TreeKind::Spruce:
    case TreeKind::Fir:
    case TreeKind::Larch: g.conifer(); break;
    case TreeKind::Snag: g.dead(); break;
    default: g.crowned(); break;
    }
    return std::move(g.mesh);
}

}
