#pragma once

#include "math.hpp"
#include "raster.hpp"
#include "sprites.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace tidewick::paint {

using numen::Vec2;
using numen::Vec3;
using Rgba = numen::procedural::Rgba;

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth(float e0, float e1, float x) {
    float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3 - 2 * t);
}
inline Rgba rgb(float r, float g, float b, float a = 1) { return {r, g, b, a}; }
inline Rgba hex(std::uint32_t h, float a = 1) {
    return {float((h >> 16) & 255) / 255.0f, float((h >> 8) & 255) / 255.0f, float(h & 255) / 255.0f, a};
}
using numen::procedural::mix;
inline Rgba scale(Rgba c, float k) { return {c.r * k, c.g * k, c.b * k, c.a}; }
inline Rgba tint(Rgba c, Rgba k) { return {c.r * k.r, c.g * k.g, c.b * k.b, c.a}; }
inline Rgba add(Rgba a, Rgba b) { return {a.r + b.r, a.g + b.g, a.b + b.b, a.a}; }
inline Rgba fade(Rgba c, float a) { return {c.r, c.g, c.b, c.a * a}; }
inline Vec2 v2(float x, float y) { return {x, y}; }
inline Vec3 v3(float x, float y, float z) { return {x, y, z}; }
inline Vec2 rotate(Vec2 p, float a) {
    float c = std::cos(a), s = std::sin(a);
    return {p.x * c - p.y * s, p.x * s + p.y * c};
}
inline Vec2 lerp2(Vec2 a, Vec2 b, float t) { return {mixf(a.x, b.x, t), mixf(a.y, b.y, t)}; }

std::uint32_t mash(std::uint32_t x);
float hash01(int x, int y, std::uint32_t seed);
float value(Vec2 p, std::uint32_t seed);
float fbm(Vec2 p, int octaves, std::uint32_t seed, float gain = 0.5f);
float ridge(Vec2 p, int octaves, std::uint32_t seed);
float wrapped(Vec2 p, float period, int octaves, std::uint32_t seed);

struct Cells {
    float first = 1e9f;
    float second = 1e9f;
    Vec2 centre;
    std::uint32_t id = 0;
};
Cells cells(Vec2 p, Vec2 spacing, float jitter, std::uint32_t seed, float rowShift = 0);

struct Dice {
    std::uint32_t state;
    explicit Dice(std::uint32_t seed) : state(seed ? seed : 1u) {}
    float unit() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(state >> 8) / 16777216.0f;
    }
    float range(float a, float b) { return a + (b - a) * unit(); }
    int below(int n) { return std::min(n - 1, int(unit() * float(n))); }
};

struct Stuff {
    Rgba colour{0.5f, 0.5f, 0.5f, 1};
    float shine = 0.1f;
    float gloss = 12;
    float grain = 0.06f;
    float grainScale = 40;
    float wet = 0;
    float emissive = 0;
    std::uint32_t seed = 1;
};

struct Lighting {
    Vec3 key = {-0.35f, 0.62f, 0.7f};
    Rgba keyColour{1.0f, 0.9f, 0.76f, 1};
    Vec3 rim = {0.75f, 0.45f, -0.45f};
    Rgba rimColour{0.42f, 0.52f, 0.7f, 1};
    Rgba ambient{0.36f, 0.39f, 0.46f, 1};
    Rgba sky{0.5f, 0.58f, 0.72f, 1};
};

Rgba shadeWith(const Stuff &s, Vec3 n, Vec2 p, const Lighting &l, float occlusion = 1);

class Pixels {
public:
    Pixels(int width, int height, float scale);
    int width() const { return width_; }
    int height() const { return height_; }
    float scale() const { return scale_; }
    float unitsWide() const { return float(width_) / scale_; }
    float unitsHigh() const { return float(height_) / scale_; }
    Rgba &at(int x, int y) { return pixels_[std::size_t(y) * std::size_t(width_) + std::size_t(x)]; }
    const Rgba &at(int x, int y) const { return pixels_[std::size_t(y) * std::size_t(width_) + std::size_t(x)]; }
    Vec2 point(int x, int y) const { return {(float(x) + 0.5f) / scale_, (float(height_ - y) - 0.5f) / scale_}; }
    void over(int x, int y, Rgba c);
    void normalNext(Vec3 n) { next_ = n; }
    Pixels mirrored() const;
    Vec3 normalAt(int x, int y) const { return normals_[std::size_t(y) * std::size_t(width_) + std::size_t(x)]; }
    void fill(const std::function<Rgba(Vec2)> &f);
    void region(Vec2 low, Vec2 high, const std::function<Rgba(Vec2)> &f);
    void darken(Vec2 low, Vec2 high, const std::function<float(Vec2)> &k);
    void commit(numen::render::Atlas &atlas, int frame) const;
    Rgba sample(Vec2 p) const;
    void blur(int radius);

private:
    int width_;
    int height_;
    float scale_;
    std::vector<Rgba> pixels_;
    std::vector<Vec3> normals_;
    Vec3 next_{0, 0, 1};
};

std::vector<std::uint8_t> takeNormals(const numen::render::Atlas &atlas);
void forgetNormals(const numen::render::Atlas &atlas);

struct Shape {
    enum Kind { Limb, Blob, Poly } kind = Limb;
    Vec2 a, b;
    float ra = 0.1f, rb = 0.1f;
    Vec2 radii{0.1f, 0.1f};
    float angle = 0;
    std::vector<Vec2> points;
    float bevel = 0.04f;
    float flatness = 0;
};

Shape limb(Vec2 a, Vec2 b, float ra, float rb);
Shape blob(Vec2 centre, Vec2 radii, float angle = 0);
Shape poly(std::vector<Vec2> points, float bevel = 0.04f);
Shape rectShape(Vec2 low, Vec2 high, float bevel = 0.03f);
float distance(const Shape &s, Vec2 p, Vec3 *normal);
void bounds(const Shape &s, Vec2 &low, Vec2 &high);

void draw(Pixels &px, const Shape &shape, const Stuff &stuff, const Lighting &light, float shadow = 0.05f, float shadowStrength = 0.45f);
void draw(Pixels &px, const Shape &shape, const std::function<Rgba(Vec2, Vec3)> &shader, float shadow = 0.05f, float shadowStrength = 0.45f);
void glow(Pixels &px, Vec2 centre, float radius, Rgba colour, float falloff = 2);

}
