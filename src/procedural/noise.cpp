#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace numen::procedural {

namespace {

constexpr float kRoot2 = 1.41421356f;

Vec2 turn(Vec2 p) { return {0.8f * p.x - 0.6f * p.y, 0.6f * p.x + 0.8f * p.y}; }

Vec3 turn(Vec3 p) {
    return {0.00f * p.x + 0.80f * p.y + 0.60f * p.z, -0.80f * p.x + 0.36f * p.y - 0.48f * p.z, -0.60f * p.x - 0.48f * p.y + 0.64f * p.z};
}

Vec3 corner(std::uint32_t bits) {
    static constexpr float kEdges[12][3] = {{1, 1, 0}, {-1, 1, 0}, {1, -1, 0}, {-1, -1, 0}, {1, 0, 1}, {-1, 0, 1},
                                            {1, 0, -1}, {-1, 0, -1}, {0, 1, 1}, {0, -1, 1}, {0, 1, -1}, {0, -1, -1}};
    const float *e = kEdges[bits % 12u];
    return {e[0], e[1], e[2]};
}

float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }
float fadeSlope(float t) { return 30 * t * t * (t * (t - 2) + 1); }

}

std::uint32_t hash(std::uint32_t value) {
    std::uint32_t state = value * 747796405u + 2891336453u;
    std::uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

std::uint32_t hash(std::int32_t x, std::int32_t y, std::uint32_t seed) {
    return hash(static_cast<std::uint32_t>(x) * 1597334677u ^ hash(static_cast<std::uint32_t>(y) * 3812015801u ^ hash(seed)));
}

std::uint32_t hash(std::int32_t x, std::int32_t y, std::int32_t z, std::uint32_t seed) {
    return hash(static_cast<std::uint32_t>(z) * 2654435761u ^ hash(x, y, seed));
}

float unit(std::uint32_t bits) { return static_cast<float>(bits >> 8) * (1.0f / 16777216.0f); }

Noise::Noise(std::uint32_t seed) : seed_(seed) {
    for (std::size_t i = 0; i < slopes_.size(); ++i) {
        float angle = (static_cast<float>(i) + 0.5f) * (2 * kPi / static_cast<float>(slopes_.size()));
        slopes_[i] = {std::cos(angle), std::sin(angle)};
    }
}

Vec2 Noise::slope(std::int32_t x, std::int32_t y, std::uint32_t layer) const {
    return slopes_[hash(x, y, seed_ * 7919u + layer) & 255u];
}

float Noise::value(Vec2 p, std::uint32_t layer) const {
    float fx = std::floor(p.x), fy = std::floor(p.y);
    auto x = static_cast<std::int32_t>(fx), y = static_cast<std::int32_t>(fy);
    float u = fade(p.x - fx), v = fade(p.y - fy);
    std::uint32_t s = seed_ * 7919u + layer + 0x9e3779b9u;
    float a = unit(hash(x, y, s)), b = unit(hash(x + 1, y, s));
    float c = unit(hash(x, y + 1, s)), d = unit(hash(x + 1, y + 1, s));
    float top = a + (b - a) * u, bottom = c + (d - c) * u;
    return (top + (bottom - top) * v) * 2 - 1;
}

NoiseSample Noise::gradient(Vec2 p, std::uint32_t layer) const {
    float fx = std::floor(p.x), fy = std::floor(p.y);
    auto x = static_cast<std::int32_t>(fx), y = static_cast<std::int32_t>(fy);
    Vec2 f{p.x - fx, p.y - fy};
    Vec2 ga = slope(x, y, layer), gb = slope(x + 1, y, layer);
    Vec2 gc = slope(x, y + 1, layer), gd = slope(x + 1, y + 1, layer);
    float va = dot(ga, f), vb = dot(gb, f - Vec2{1, 0});
    float vc = dot(gc, f - Vec2{0, 1}), vd = dot(gd, f - Vec2{1, 1});
    float ux = fade(f.x), uy = fade(f.y), dux = fadeSlope(f.x), duy = fadeSlope(f.y);
    float k = va - vb - vc + vd;
    NoiseSample out;
    out.value = (va + ux * (vb - va) + uy * (vc - va) + ux * uy * k) * kRoot2;
    Vec2 blend = ga + (gb - ga) * ux + (gc - ga) * uy + (ga - gb - gc + gd) * (ux * uy);
    out.derivative = (blend + Vec2{dux * (vb - va + uy * k), duy * (vc - va + ux * k)}) * kRoot2;
    return out;
}

float Noise::fbm(Vec2 p, const Fractal &fractal) const {
    float sum = 0, amplitude = 1, total = 0;
    Vec2 q = p * fractal.frequency;
    for (int i = 0; i < fractal.octaves; ++i) {
        sum += amplitude * gradient(q, static_cast<std::uint32_t>(i)).value;
        total += amplitude;
        amplitude *= fractal.gain;
        q = turn(q) * fractal.lacunarity;
    }
    return total > 0 ? sum / total : 0;
}

float Noise::ridged(Vec2 p, const Fractal &fractal) const {
    float sum = 0, amplitude = 1, total = 0, weight = 1;
    Vec2 q = p * fractal.frequency;
    for (int i = 0; i < fractal.octaves; ++i) {
        float n = gradient(q, static_cast<std::uint32_t>(i)).value;
        float ridge = 1 - std::fabs(n);
        ridge = ridge < 0 ? 0 : ridge;
        ridge *= ridge;
        float signal = ridge * weight;
        weight = signal * 2 > 1 ? 1 : signal * 2;
        sum += signal * amplitude;
        total += amplitude;
        amplitude *= fractal.gain;
        q = turn(q) * fractal.lacunarity;
    }
    return total > 0 ? sum / total : 0;
}

float Noise::eroded(Vec2 p, const Fractal &fractal) const {
    float sum = 0, amplitude = 1, total = 0, scale = 1;
    Vec2 slopeSum;
    Vec2 q = p * fractal.frequency;
    for (int i = 0; i < fractal.octaves; ++i) {
        NoiseSample n = gradient(q, static_cast<std::uint32_t>(i));
        Vec2 d = n.derivative * scale;
        Vec2 r = turn(d);
        slopeSum = slopeSum + r;
        sum += amplitude * n.value / (1 + dot(slopeSum, slopeSum));
        total += amplitude;
        amplitude *= fractal.gain;
        scale *= fractal.lacunarity;
        q = turn(q) * fractal.lacunarity;
    }
    return total > 0 ? sum / total : 0;
}

Vec2 Noise::warp(Vec2 p, const Fractal &fractal, float strength) const {
    Fractal f = fractal;
    float wx = fbm(p + Vec2{17.3f, 41.9f} * (1 / (f.frequency > 0 ? f.frequency : 1)), f);
    float wy = fbm(p + Vec2{-63.1f, 8.7f} * (1 / (f.frequency > 0 ? f.frequency : 1)), f);
    return p + Vec2{wx, wy} * strength;
}

float Noise::solidValue(Vec3 p, std::uint32_t layer) const {
    float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    auto x = static_cast<std::int32_t>(fx), y = static_cast<std::int32_t>(fy), z = static_cast<std::int32_t>(fz);
    float u = fade(p.x - fx), v = fade(p.y - fy), w = fade(p.z - fz);
    std::uint32_t s = seed_ * 7919u + layer + 0x85ebca6bu;
    float c[8];
    for (int i = 0; i < 8; ++i) c[i] = unit(hash(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2), s));
    float a = c[0] + (c[1] - c[0]) * u, b = c[2] + (c[3] - c[2]) * u;
    float d = c[4] + (c[5] - c[4]) * u, e = c[6] + (c[7] - c[6]) * u;
    float front = a + (b - a) * v, back = d + (e - d) * v;
    return (front + (back - front) * w) * 2 - 1;
}

float Noise::solid(Vec3 p, std::uint32_t layer) const {
    float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    auto x = static_cast<std::int32_t>(fx), y = static_cast<std::int32_t>(fy), z = static_cast<std::int32_t>(fz);
    Vec3 f{p.x - fx, p.y - fy, p.z - fz};
    std::uint32_t s = seed_ * 7919u + layer;
    float c[8];
    for (int i = 0; i < 8; ++i) {
        Vec3 o{static_cast<float>(i & 1), static_cast<float>((i >> 1) & 1), static_cast<float>(i >> 2)};
        c[i] = dot(corner(hash(x + (i & 1), y + ((i >> 1) & 1), z + (i >> 2), s)), f - o);
    }
    float u = fade(f.x), v = fade(f.y), w = fade(f.z);
    float a = c[0] + (c[1] - c[0]) * u, b = c[2] + (c[3] - c[2]) * u;
    float d = c[4] + (c[5] - c[4]) * u, e = c[6] + (c[7] - c[6]) * u;
    float front = a + (b - a) * v, back = d + (e - d) * v;
    float n = front + (back - front) * w;
    return n < -1 ? -1 : n > 1 ? 1 : n;
}

float Noise::solidFbm(Vec3 p, const Fractal &fractal) const {
    float sum = 0, amplitude = 1, total = 0;
    Vec3 q = p * fractal.frequency;
    for (int i = 0; i < fractal.octaves; ++i) {
        sum += amplitude * solid(q, static_cast<std::uint32_t>(i));
        total += amplitude;
        amplitude *= fractal.gain;
        q = turn(q) * fractal.lacunarity;
    }
    return total > 0 ? sum / total : 0;
}

float Noise::solidRidged(Vec3 p, const Fractal &fractal) const {
    float sum = 0, amplitude = 1, total = 0, weight = 1;
    Vec3 q = p * fractal.frequency;
    for (int i = 0; i < fractal.octaves; ++i) {
        float ridge = 1 - std::fabs(solid(q, static_cast<std::uint32_t>(i)));
        ridge *= ridge;
        float signal = ridge * weight;
        weight = signal * 2 > 1 ? 1 : signal * 2;
        sum += signal * amplitude;
        total += amplitude;
        amplitude *= fractal.gain;
        q = turn(q) * fractal.lacunarity;
    }
    return total > 0 ? sum / total : 0;
}

float Noise::cells(Vec3 p, std::uint32_t layer) const {
    float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    auto x = static_cast<std::int32_t>(fx), y = static_cast<std::int32_t>(fy), z = static_cast<std::int32_t>(fz);
    std::uint32_t s = seed_ * 7919u + layer + 0x27d4eb2fu;
    float best = 1e9f;
    for (int k = -1; k <= 1; ++k)
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i) {
                std::uint32_t h = hash(x + i, y + j, z + k, s);
                Vec3 site{fx + static_cast<float>(i) + unit(h), fy + static_cast<float>(j) + unit(hash(h)),
                          fz + static_cast<float>(k) + unit(hash(h ^ 0x9e3779b9u))};
                Vec3 d = p - site;
                best = std::min(best, dot(d, d));
            }
    return std::sqrt(best);
}

}
