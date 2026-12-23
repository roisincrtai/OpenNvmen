#pragma once

#include "math.hpp"

#include <cstdint>
#include <vector>

namespace numen::procedural {

struct Rgba {
    float r = 0, g = 0, b = 0, a = 1;
};

Rgba mix(Rgba a, Rgba b, float t);
Rgba shade(Rgba c, float factor);
Rgba withAlpha(Rgba c, float alpha);

struct Paint {
    Rgba from;
    Rgba to;
    Vec2 start;
    Vec2 end;
    bool gradient = false;

    Paint() = default;
    Paint(Rgba colour) : from(colour), to(colour) {}
    static Paint linear(Rgba from, Rgba to, Vec2 start, Vec2 end);
    Rgba at(Vec2 p) const;
};

class Image {
public:
    Image() = default;
    Image(int width, int height, Rgba fill = {0, 0, 0, 0});

    int width() const { return width_; }
    int height() const { return height_; }
    Rgba at(int x, int y) const;
    void set(int x, int y, Rgba colour);
    void blend(int x, int y, Rgba colour, float coverage);
    void fill(Rgba colour);
    void copy(const Image &from, int x, int y);
    std::vector<std::uint8_t> premultiplied() const;
    std::uint64_t checksum() const;

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<float> pixels_;
};

class Painter {
public:
    Painter(Image &image, int left, int top, int width, int height, float scale);

    void circle(Vec2 centre, float radius, const Paint &paint);
    void ring(Vec2 centre, float radius, float thickness, const Paint &paint);
    void ellipse(Vec2 centre, Vec2 radii, float angle, const Paint &paint);
    void capsule(Vec2 a, Vec2 b, float radius, const Paint &paint);
    void taper(Vec2 a, Vec2 b, float radiusA, float radiusB, const Paint &paint);
    void rect(Vec2 low, Vec2 high, float corner, const Paint &paint);
    void polygon(const std::vector<Vec2> &points, const Paint &paint);
    void polyline(const std::vector<Vec2> &points, float radius, const Paint &paint);
    void glow(Vec2 centre, float radius, Rgba colour, float falloff);
    void speckle(Vec2 low, Vec2 high, float density, float radius, Rgba colour, std::uint32_t seed);

    float scale() const { return scale_; }

private:
    template <class Distance>
    void cover(Vec2 low, Vec2 high, const Paint &paint, Distance distance);

    Image &image_;
    int left_;
    int top_;
    int width_;
    int height_;
    float scale_;
};

enum class ShapeKind { Circle, Ring, Ellipse, Taper, Rect, Polygon, Polyline, Glow, Speckle };

struct Shape {
    ShapeKind kind = ShapeKind::Circle;
    Vec2 a;
    Vec2 b;
    float r = 0;
    float r2 = 0;
    float angle = 0;
    std::uint32_t seed = 0;
    Paint paint;
    std::vector<Vec2> points;
};

class Drawing {
public:
    Vec2 origin;
    Vec2 stretch{1, 1};
    bool flipY = true;
    bool mirrorX = false;

    void circle(Vec2 centre, float radius, Paint paint);
    void ring(Vec2 centre, float radius, float thickness, Paint paint);
    void ellipse(Vec2 centre, Vec2 radii, float angle, Paint paint);
    void capsule(Vec2 a, Vec2 b, float radius, Paint paint);
    void taper(Vec2 a, Vec2 b, float radiusA, float radiusB, Paint paint);
    void rect(Vec2 low, Vec2 high, float corner, Paint paint);
    void glow(Vec2 centre, float radius, Rgba colour, float falloff);
    void speckle(Vec2 low, Vec2 high, float density, float radius, Rgba colour, std::uint32_t seed);
    void point(Vec2 p);
    void fill(Paint paint);
    void stroke(float radius, Paint paint);
    void text(const char *letters, Vec2 at, float height, float weight, Paint paint);
    Paint gradient(Rgba from, Rgba to, Vec2 start, Vec2 end) const;
    void clear();
    std::size_t size() const { return shapes_.size(); }
    const std::vector<Shape> &shapes() const { return shapes_; }

private:
    Vec2 map(Vec2 p) const;
    float scaled(float r) const;
    std::vector<Vec2> pending_;
    std::vector<Shape> shapes_;
};

void paint(Painter &painter, const Drawing &drawing);

struct Stroke {
    std::vector<Vec2> points;
};

std::vector<Stroke> glyph(char letter);
std::vector<Stroke> inventedGlyph(std::uint32_t seed);

}
