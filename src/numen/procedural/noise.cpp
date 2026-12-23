#include "noise.hpp"

#include <cmath>

namespace numen::procedural {

namespace {

constexpr float kRoot2 = 1.41421356f;

Vec2 turn(Vec2 p) { return {0.8f * p.x - 0.6f * p.y, 0.6f * p.x + 0.8f * p.y}; }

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

}
