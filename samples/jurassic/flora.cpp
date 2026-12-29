#include "valley.hpp"

#include "jobs.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace jurassic {

namespace {

using nvmen::cross;
using nvmen::dot;
using nvmen::lerp;
using nvmen::length;
using nvmen::normalize;
using nvmen::render::MeshData;
using nvmen::render::Vertex;

constexpr float kBarkTile = 1.2f;

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

class Dice {
public:
    explicit Dice(std::uint32_t seed) : seed_(seed) {}
    float unit() { return nvmen::procedural::unit(nvmen::procedural::hash(static_cast<int>(++count_), 17, seed_)); }
    float range(float a, float b) { return a + (b - a) * unit(); }

private:
    std::uint32_t seed_;
    std::uint32_t count_ = 0;
};

Vertex point(Vec3 place, Vec3 normal, Vec3 colour, float roughness, float open = 1) {
    Vertex v;
    v.position = place;
    v.normal = normalize(normal);
    v.albedo = colour;
    v.roughness = roughness;
    v.occlusion = open;
    return v;
}

void leaf(MeshData &m, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal, Vec3 near, Vec3 far, float open) {
    const auto k = static_cast<std::uint32_t>(m.vertexCount());
    m.add(point(a, normal, near, 0.62f, open));
    m.add(point(b, normal, lerp(near, far, 0.5f), 0.58f, open));
    m.add(point(c, normal, far, 0.55f, open));
    m.add(point(d, normal, lerp(near, far, 0.5f), 0.58f, open));
    m.triangle(k, k + 1, k + 2);
    m.triangle(k, k + 2, k + 3);
}

void stem(MeshData &m, const std::vector<Vec3> &line, const std::vector<float> &radii, int round, Vec3 colour, Vec3 end, float rough, const nvmen::procedural::Noise *bark = nullptr) {
    const auto base = static_cast<std::uint32_t>(m.vertexCount());
    Vec3 side{1, 0, 0};
    float gone = 0;
    const float turns = std::max(1.0f, std::round(2 * nvmen::kPi * *std::max_element(radii.begin(), radii.end()) * 0.75f / kBarkTile));
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (i > 0) gone += length(line[i] - line[i - 1]);
        const Vec3 ahead = normalize(line[std::min(i + 1, line.size() - 1)] - line[i > 0 ? i - 1 : 0]);
        side = normalize(side - ahead * dot(side, ahead));
        const Vec3 up = cross(ahead, side);
        const float t = static_cast<float>(i) / static_cast<float>(line.size() - 1);
        for (int k = 0; k <= round; ++k) {
            const float a = 2 * nvmen::kPi * static_cast<float>(k % round) / static_cast<float>(round);
            const Vec3 out = side * std::cos(a) + up * std::sin(a);
            float rough1 = 0;
            if (bark) rough1 = bark->solidFbm({out.x * 2.4f, line[i].y * 1.6f, out.z * 2.4f}, {3, 1.2f, 2.1f, 0.5f});
            const Vec3 shade = lerp(colour, end, t) * (1 + 0.7f * rough1);
            Vertex v = point(line[i] + out * (radii[i] * (1 + 0.16f * rough1)), out, nvmen::max(shade, Vec3{0.008f, 0.007f, 0.006f}), rough);
            const Vec3 round1 = up * std::cos(a) - side * std::sin(a);
            v.uv = {turns * static_cast<float>(k) / static_cast<float>(round), gone / kBarkTile};
            v.tangent = {round1.x, round1.y, round1.z, dot(cross(v.normal, round1), ahead) < 0 ? -1.0f : 1.0f};
            m.add(v);
        }
    }
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        for (int k = 0; k < round; ++k) {
            const auto a = base + static_cast<std::uint32_t>(i) * static_cast<std::uint32_t>(round + 1) + static_cast<std::uint32_t>(k), b = a + static_cast<std::uint32_t>(round) + 1;
            m.triangle(a, a + 1, b + 1);
            m.triangle(a, b + 1, b);
        }
    }
}

struct Frond {
    Vec3 root;
    float turn = 0;
    float length = 1;
    float rise = 0.9f;
    float droop = 0.9f;
    float width = 0.18f;
    int pairs = 12;
    float slim = 0.42f;
    Vec3 near{0.03f, 0.06f, 0.015f};
    Vec3 far{0.075f, 0.125f, 0.03f};
};

void frond(MeshData &m, const Frond &f, Dice &dice) {
    const Vec3 out{std::sin(f.turn), 0, std::cos(f.turn)}, side{std::cos(f.turn), 0, -std::sin(f.turn)};
    const auto at = [&](float t) { return f.root + out * (f.length * (t - 0.18f * t * t)) + Vec3{0, f.length * (f.rise * t - f.droop * t * t), 0}; };
    const float twist = dice.range(-0.25f, 0.25f);
    Vec3 last = at(0);
    constexpr int kRib = 5;
    for (int k = 1; k <= kRib; ++k) {
        const Vec3 now = at(static_cast<float>(k) / kRib);
        const float w = 0.012f * f.length * (1.1f - static_cast<float>(k) / kRib);
        leaf(m, last - side * w, now - side * w, now + side * w, last + side * w, {0, 1, 0}, f.near * 1.3f, f.near * 1.5f, 0.8f);
        last = now;
    }
    for (int k = 0; k < f.pairs; ++k) {
        const float t = (static_cast<float>(k) + 0.9f) / (static_cast<float>(f.pairs) + 0.6f);
        const Vec3 base = at(t), ahead = normalize(at(std::min(t + 0.04f, 1.0f)) - at(t - 0.04f));
        const float w = f.length * f.width * std::pow(std::sin(nvmen::kPi * std::pow(0.1f + 0.9f * t, 0.75f)), 0.8f) * dice.range(0.86f, 1.12f) + 0.01f * f.length;
        const float half = f.slim * f.length / static_cast<float>(f.pairs);
        for (float s : {-1.0f, 1.0f}) {
            const Vec3 across = normalize(side * s + ahead * 0.42f + Vec3{0, twist * s - 0.12f, 0});
            const Vec3 tip = base + across * w + Vec3{0, -0.16f * w, 0}, middle = base + across * (w * 0.42f) + Vec3{0, 0.03f * w, 0};
            const Vec3 face = normalize(cross(across, ahead) * (-s) + Vec3{0, 0.9f, 0} + out * 0.25f);
            const float tone = dice.range(0.78f, 1.22f);
            leaf(m, base - ahead * (half * 0.35f), middle - ahead * half, tip, middle + ahead * half, face, f.near * tone, f.far * tone, 0.55f + 0.45f * t);
        }
    }
}

MeshData fern(std::uint32_t seed, int level) {
    MeshData m;
    Dice dice(seed);
    const int fronds = level == 0 ? 10 : level == 1 ? 8 : 6, pairs = level == 0 ? 13 : level == 1 ? 5 : 2;
    const float dry = dice.unit() * 0.5f;
    for (int k = 0; k < fronds; ++k) {
        Frond f;
        f.turn = 2 * nvmen::kPi * (static_cast<float>(k) + dice.range(-0.3f, 0.3f)) / static_cast<float>(fronds);
        f.length = dice.range(0.55f, 0.95f);
        f.rise = dice.range(0.75f, 1.35f);
        f.droop = f.rise * dice.range(0.68f, 0.95f);
        f.width = 0.2f;
        f.pairs = pairs;
        f.slim = level == 0 ? 0.46f : 0.62f;
        f.near = lerp(Vec3{0.022f, 0.045f, 0.012f}, Vec3{0.06f, 0.055f, 0.02f}, dry * 0.4f);
        f.far = lerp(Vec3{0.075f, 0.13f, 0.03f}, Vec3{0.17f, 0.13f, 0.045f}, dry);
        frond(m, f, dice);
    }
    return m;
}

MeshData treeFern(std::uint32_t seed, int level, MeshData &wood) {
    MeshData m;
    Dice dice(seed);
    const nvmen::procedural::Noise bark(seed);
    const float tall = dice.range(3.2f, 5.4f), bend = dice.range(-0.5f, 0.5f);
    std::vector<Vec3> line;
    std::vector<float> radii;
    const int parts = level == 0 ? 14 : 5;
    for (int k = 0; k <= parts; ++k) {
        const float t = static_cast<float>(k) / static_cast<float>(parts);
        line.push_back({bend * t * t, tall * t - 0.2f, 0.4f * bend * std::sin(t * 2)});
        radii.push_back(0.17f + 0.13f * std::pow(1 - t, 3.0f) + (k % 2 == 0 ? 0.018f : 0));
    }
    stem(level == 0 ? wood : m, line, radii, level == 0 ? 11 : 6, {0.05f, 0.034f, 0.022f}, {0.075f, 0.05f, 0.028f}, 0.95f, &bark);
    const int fronds = level == 0 ? 19 : level == 1 ? 14 : 10;
    for (int k = 0; k < fronds; ++k) {
        Frond f;
        const bool old = k % 5 == 4;
        f.root = line.back() + Vec3{0, -0.06f, 0};
        f.turn = 2.39996f * static_cast<float>(k) + dice.range(-0.15f, 0.15f);
        f.length = dice.range(2.1f, 2.9f);
        f.rise = old ? 0.12f : dice.range(0.55f, 1.05f);
        f.droop = old ? 1.0f : f.rise * dice.range(0.8f, 1.15f);
        f.width = 0.19f;
        f.pairs = level == 0 ? 24 : level == 1 ? 8 : 3;
        f.slim = level == 0 ? 0.4f : 0.6f;
        f.near = old ? Vec3{0.075f, 0.055f, 0.025f} : Vec3{0.022f, 0.046f, 0.012f};
        f.far = old ? Vec3{0.17f, 0.115f, 0.045f} : Vec3{0.075f, 0.14f, 0.034f};
        frond(m, f, dice);
    }
    return m;
}

MeshData cycad(std::uint32_t seed, int level, MeshData &wood) {
    MeshData m;
    Dice dice(seed);
    const nvmen::procedural::Noise bark(seed + 5);
    const float tall = dice.range(0.5f, 1.3f);
    std::vector<Vec3> line;
    std::vector<float> radii;
    for (int k = 0; k <= 8; ++k) {
        const float t = static_cast<float>(k) / 8;
        line.push_back({0, tall * t - 0.12f, 0});
        radii.push_back(0.24f + 0.07f * std::sin(t * nvmen::kPi) + (k % 2 == 0 ? 0.03f : 0));
    }
    stem(level == 0 ? wood : m, line, radii, level == 0 ? 13 : 7, {0.06f, 0.045f, 0.03f}, {0.085f, 0.06f, 0.035f}, 0.95f, &bark);
    const int fronds = level == 0 ? 24 : level == 1 ? 16 : 10;
    for (int k = 0; k < fronds; ++k) {
        Frond f;
        f.root = line.back() + Vec3{0, -0.04f, 0};
        f.turn = 2.39996f * static_cast<float>(k);
        f.length = dice.range(1.1f, 1.6f);
        f.rise = dice.range(0.35f, 1.6f);
        f.droop = f.rise * 0.55f;
        f.width = 0.14f;
        f.pairs = level == 0 ? 20 : level == 1 ? 7 : 3;
        f.slim = level == 0 ? 0.26f : 0.5f;
        f.near = {0.02f, 0.042f, 0.018f};
        f.far = {0.055f, 0.1f, 0.036f};
        frond(m, f, dice);
    }
    return m;
}

MeshData horsetail(std::uint32_t seed, int level) {
    MeshData m;
    Dice dice(seed);
    const int stalks = level == 0 ? 9 : level == 1 ? 6 : 4;
    for (int s = 0; s < stalks; ++s) {
        const float a = dice.range(0, 2 * nvmen::kPi), r = dice.range(0, 0.42f), tall = dice.range(0.8f, 1.9f), tilt = dice.range(-0.12f, 0.12f);
        const Vec3 root{std::sin(a) * r, -0.05f, std::cos(a) * r}, top = root + Vec3{tilt * tall, tall, tilt * tall * 0.6f};
        stem(m, {root, lerp(root, top, 0.5f), top}, {0.014f, 0.011f, 0.003f}, level == 0 ? 6 : 3, {0.05f, 0.075f, 0.03f}, {0.09f, 0.14f, 0.045f}, 0.6f);
        if (level == 2) continue;
        const int rings = level == 0 ? 11 : 5, needles = level == 0 ? 8 : 5;
        for (int k = 2; k < rings; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(rings), reach = 0.17f * (1.1f - t) + 0.03f;
            const Vec3 at = lerp(root, top, t);
            for (int n = 0; n < needles; ++n) {
                const float turn = 2 * nvmen::kPi * (static_cast<float>(n) + 0.5f * static_cast<float>(k % 2)) / static_cast<float>(needles);
                const Vec3 out{std::sin(turn), 0.55f, std::cos(turn)}, side{std::cos(turn), 0, -std::sin(turn)};
                const Vec3 tip = at + out * reach;
                leaf(m, at, lerp(at, tip, 0.4f) - side * 0.006f, tip, lerp(at, tip, 0.4f) + side * 0.006f, out + Vec3{0, 0.6f, 0}, {0.045f, 0.08f, 0.028f}, {0.1f, 0.16f, 0.05f}, 0.9f);
            }
        }
    }
    return m;
}

MeshData conifer(std::uint32_t seed, int level, bool young, MeshData &wood) {
    MeshData m;
    Dice dice(seed);
    const nvmen::procedural::Noise bark(seed + 9);
    const float tall = young ? dice.range(7, 12) : dice.range(27, 39), girth = young ? 0.14f : dice.range(0.55f, 0.8f), bare = young ? 0.12f : dice.range(0.45f, 0.6f);
    std::vector<Vec3> line;
    std::vector<float> radii;
    const int parts = level == 0 ? 26 : level == 1 ? 9 : 4;
    const float bend = dice.range(-0.8f, 0.8f) * (young ? 0.3f : 1);
    const auto trunk = [&](float t) { return Vec3{bend * std::sin(t * 2.2f), tall * t - 0.4f, bend * 0.6f * (1 - std::cos(t * 2.6f))}; };
    for (int k = 0; k <= parts; ++k) {
        const float t = static_cast<float>(k) / static_cast<float>(parts);
        line.push_back(trunk(t));
        radii.push_back(girth * (0.94f - 0.86f * t) + girth * 0.9f * std::exp(-t * tall / (young ? 0.3f : 1.1f)));
    }
    stem(level == 0 ? wood : m, line, radii, level == 0 ? 15 : level == 1 ? 8 : 5, {0.085f, 0.06f, 0.044f}, {0.11f, 0.075f, 0.05f}, 0.95f, &bark);
    const float gap = young ? 0.55f : 1.15f;
    const int whorls = std::max(3, static_cast<int>(tall * (1 - bare) / (gap * (level == 0 ? 1.0f : level == 1 ? 1.5f : 2.6f))));
    for (int w = 0; w < whorls; ++w) {
        const float s = static_cast<float>(w) / static_cast<float>(whorls - 1), t = bare + (0.985f - bare) * s;
        const float reach = (young ? 0.24f * tall * std::pow(1 - s, 0.8f) + 0.3f : (0.115f + 0.09f * std::sin(nvmen::kPi * std::min(0.25f + 0.62f * s, 1.0f))) * tall * std::pow(1 - 0.72f * s * s, 1.0f));
        const int arms = level == 0 ? 7 : level == 1 ? 6 : 5;
        const float turn = dice.range(0, 6);
        for (int a = 0; a < arms; ++a) {
            if (!young && s < 0.25f && dice.unit() < 0.3f) continue;
            const float angle = turn + 2 * nvmen::kPi * (static_cast<float>(a) + dice.range(-0.2f, 0.2f)) / static_cast<float>(arms), far = reach * dice.range(0.75f, 1.12f);
            const Vec3 out{std::sin(angle), 0, std::cos(angle)}, side{std::cos(angle), 0, -std::sin(angle)}, root = trunk(t);
            const float sag = young ? 0.08f : 0.24f * (1 - s) - 0.12f;
            const auto along = [&](float q) { return root + out * (far * q) + Vec3{0, far * (-sag * std::sin(q * nvmen::kPi * 0.75f) + 0.34f * q * q * q), 0}; };
            std::vector<Vec3> limb;
            std::vector<float> thick;
            const int bits = level == 0 ? 5 : 2;
            for (int k = 0; k <= bits; ++k) {
                const float q = static_cast<float>(k) / static_cast<float>(bits);
                limb.push_back(along(q));
                thick.push_back(girth * 0.17f * (1 - 0.8f * q) + 0.008f);
            }
            if (level < 2) stem(level == 0 ? wood : m, limb, thick, level == 0 ? 5 : 3, {0.075f, 0.054f, 0.04f}, {0.06f, 0.055f, 0.03f}, 0.95f);
            const int tufts = level == 0 ? 15 : level == 1 ? 6 : 3;
            for (int k = 0; k < tufts; ++k) {
                const float q = (young ? 0.15f : 0.34f) + (young ? 0.85f : 0.66f) * (static_cast<float>(k) + dice.unit()) / static_cast<float>(tufts);
                const float size = (young ? 0.34f : 0.95f) * (level == 0 ? 1.0f : level == 1 ? 1.75f : 2.7f) * dice.range(0.7f, 1.15f) * (0.65f + 0.35f * std::sin(q * nvmen::kPi));
                const float s1 = k % 2 == 0 ? 1.0f : -1.0f;
                const Vec3 from = along(std::min(q, 1.0f)), to = from + normalize(out * dice.range(0.5f, 1.0f) + side * (s1 * dice.range(0.2f, 1.0f)) + Vec3{0, dice.range(0.05f, 0.75f), 0}) * size;
                const Vec3 axis = normalize(to - from);
                const float tone = dice.range(0.75f, 1.25f) * (0.72f + 0.28f * q);
                const Vec3 near = Vec3{0.018f, 0.036f, 0.014f} * tone, light = Vec3{0.052f, 0.086f, 0.028f} * tone;
                const int blades = level == 0 ? 5 : 2;
                for (int e = 0; e < blades; ++e) {
                    const float spin = nvmen::kPi * static_cast<float>(e) / static_cast<float>(blades) + dice.unit();
                    const Vec3 u = normalize(cross(axis, std::fabs(axis.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0})), v = cross(axis, u), wide = (u * std::cos(spin) + v * std::sin(spin)) * (size * (level == 0 ? 0.11f : 0.2f));
                    const Vec3 tip = level == 0 ? to + wide * dice.range(-2.2f, 2.2f) : to;
                    leaf(m, from, lerp(from, tip, 0.45f) - wide, tip, lerp(from, tip, 0.45f) + wide, out * 0.45f + Vec3{0, 1, 0} + wide * 0.6f, near, light, 0.45f + 0.55f * q);
                }
            }
        }
    }
    return m;
}

MeshData boulder(std::uint32_t seed, int level) {
    const nvmen::procedural::Noise noise(seed);
    const int rings = level == 0 ? 28 : level == 1 ? 14 : 7, round = rings * 2;
    MeshData m;
    const auto at = [&](Vec3 n) {
        const float flat = noise.solidFbm(n * 0.9f, {5, 1.1f, 2.1f, 0.5f}), crack = noise.solidRidged(n, {4, 1.8f, 2.2f, 0.5f});
        return Vec3{n.x * 1.15f, n.y * 0.72f + 0.12f, n.z * 0.95f} * (0.55f * (1 + 0.55f * flat - 0.1f * crack));
    };
    for (int j = 0; j <= rings; ++j) {
        for (int i = 0; i <= round; ++i) {
            const float a = nvmen::kPi * static_cast<float>(j) / static_cast<float>(rings), b = 2 * nvmen::kPi * static_cast<float>(i % round) / static_cast<float>(round);
            const Vec3 n{std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b)}, u = normalize(cross(n, std::fabs(n.y) > 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0})), v = cross(n, u);
            const float e = 0.03f;
            Vec3 normal = cross(at(normalize(n + v * e)) - at(normalize(n - v * e)), at(normalize(n + u * e)) - at(normalize(n - u * e)));
            if (dot(normal, n) < 0) normal = normal * -1.0f;
            normal = normalize(normal);
            const float moss = std::clamp((normal.y - 0.35f) * 2 + noise.solid(n * 4) * 1.2f, 0.0f, 1.0f), tone = 1 + 0.5f * noise.solidFbm(n * 5, {4, 1, 2.1f, 0.55f});
            m.add(point(at(n), normal, lerp(Vec3{0.13f, 0.115f, 0.1f}, Vec3{0.045f, 0.065f, 0.02f}, moss) * tone, 0.9f, 0.5f + 0.5f * std::clamp(n.y + 0.7f, 0.0f, 1.0f)));
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < round; ++i) {
            const auto a = static_cast<std::uint32_t>(j * (round + 1) + i), b = a + static_cast<std::uint32_t>(round) + 1;
            m.triangle(a, a + 1, b + 1);
            m.triangle(a, b + 1, b);
        }
    return m;
}

MeshData fallen(std::uint32_t seed, int level, MeshData &wood) {
    MeshData m;
    Dice dice(seed);
    const nvmen::procedural::Noise bark(seed + 2);
    std::vector<Vec3> line;
    std::vector<float> radii;
    const int parts = level == 0 ? 22 : 7;
    for (int k = 0; k <= parts; ++k) {
        const float t = static_cast<float>(k) / static_cast<float>(parts);
        line.push_back({0.3f * std::sin(t * 3), 0.24f, 9 * (t - 0.5f)});
        radii.push_back((0.36f - 0.16f * t) * (k == 0 || k == parts ? 0.3f : 1));
    }
    stem(level == 0 ? wood : m, line, radii, level == 0 ? 15 : 7, {0.07f, 0.058f, 0.038f}, {0.055f, 0.06f, 0.028f}, 0.96f, &bark);
    for (int k = 0; k < 6; ++k) {
        const float t = dice.range(0.2f, 0.95f), a = dice.range(-0.4f, 3.5f);
        const Vec3 root{0.3f * std::sin(t * 3), 0.3f, 9 * (t - 0.5f)};
        stem(level == 0 ? wood : m, {root, root + Vec3{std::cos(a) * 0.5f, std::sin(a) * 0.5f, 0.15f}, root + Vec3{std::cos(a) * 0.9f, std::sin(a) * 1.0f, 0.4f}}, {0.07f, 0.05f, 0.012f}, 5, {0.06f, 0.05f, 0.035f}, {0.08f, 0.066f, 0.045f}, 0.95f);
    }
    return m;
}

MeshData grown(Plant kind, std::uint32_t seed, int level, MeshData &wood) {
    switch (kind) {
    case Plant::Conifer: return conifer(seed, level, false, wood);
    case Plant::Sapling: return conifer(seed, level, true, wood);
    case Plant::TreeFern: return treeFern(seed, level, wood);
    case Plant::Cycad: return cycad(seed, level, wood);
    case Plant::Fern: return fern(seed, level);
    case Plant::Horsetail: return horsetail(seed, level);
    case Plant::Boulder: return boulder(seed, level);
    case Plant::Log: return fallen(seed, level, wood);
    }
    return {};
}

}

MeshData plant(Plant kind, std::uint32_t seed, int level) {
    MeshData wood;
    return grown(kind, seed, level, wood);
}

MeshData wood(Plant kind, std::uint32_t seed) {
    MeshData out;
    grown(kind, seed, 0, out);
    return out;
}

nvmen::render::SurfaceMaps bark(std::uint32_t seed) {
    constexpr int kSize = 1024, kAcross = 9, kAlong = 3;
    const auto cells = static_cast<std::size_t>(kSize) * kSize;
    nvmen::render::HeightMap height;
    height.width = height.height = kSize;
    height.texelMetres = kBarkTile / kSize;
    height.values.assign(cells, 0);
    std::vector<float> tone(cells), groove(cells);
    const auto unit = [&](int x, int y, std::uint32_t salt) { return nvmen::procedural::unit(nvmen::procedural::hash(((x % kAcross) + kAcross) % kAcross, ((y % kAlong) + kAlong) % kAlong, seed + salt)); };
    nvmen::JobSystem::engine().parallelFor(0, kSize, 16, [&](std::size_t first, std::size_t last) {
        for (std::size_t row = first; row < last; ++row) {
            for (int x = 0; x < kSize; ++x) {
                const float u = static_cast<float>(x) / kSize, v = static_cast<float>(row) / kSize;
                const float px = u * kAcross + 0.75f * nvmen::render::periodicFbm(u * 5, v * 7, 5, 7, 5, seed + 21), py = v * kAlong + 0.5f * nvmen::render::periodicFbm(u * 9, v * 4, 9, 4, 4, seed + 23);
                const int cx = static_cast<int>(std::floor(px)), cy = static_cast<int>(std::floor(py));
                float nearest = 9, second = 9, own = 0;
                for (int j = -2; j <= 2; ++j) {
                    for (int i = -2; i <= 2; ++i) {
                        const float dx = static_cast<float>(cx + i) + 0.5f + 0.7f * (unit(cx + i, cy + j, 1) - 0.5f) - px, dy = static_cast<float>(cy + j) + 0.5f + 0.9f * (unit(cx + i, cy + j, 2) - 0.5f) - py;
                        const float d = std::sqrt(dx * dx + dy * dy);
                        if (d < nearest) {
                            second = nearest;
                            nearest = d;
                            own = unit(cx + i, cy + j, 7);
                        } else if (d < second) {
                            second = d;
                        }
                    }
                }
                const std::size_t k = row * kSize + static_cast<std::size_t>(x);
                const float plate = smooth(0.0f, 0.34f, second - nearest), flake = nvmen::render::periodicFbm(u * 26, v * 9, 26, 9, 5, seed + 29), grain = nvmen::render::periodicFbm(u * 120, v * 40, 120, 40, 3, seed + 31);
                height.values[k] = 0.017f * plate * (0.7f + 0.5f * own) + 0.0065f * flake + 0.0016f * grain;
                tone[k] = 0.86f + 0.34f * own + 0.42f * flake + 0.2f * grain;
                groove[k] = 0.12f + 0.88f * plate;
            }
        }
    });
    return maps(height, tone, groove, 0.08f, kBarkTile);
}

}
