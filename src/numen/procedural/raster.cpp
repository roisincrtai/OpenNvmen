#include "raster.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace numen::procedural {

namespace {

float saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }

float segmentDistance(Vec2 p, Vec2 a, Vec2 b, float *along = nullptr) {
    Vec2 ab = b - a;
    float span = dot(ab, ab);
    float t = span > 0 ? saturate(dot(p - a, ab) / span) : 0;
    if (along) *along = t;
    return length(p - (a + ab * t));
}

}

Rgba mix(Rgba a, Rgba b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

Rgba shade(Rgba c, float factor) { return {c.r * factor, c.g * factor, c.b * factor, c.a}; }

Rgba withAlpha(Rgba c, float alpha) { return {c.r, c.g, c.b, alpha}; }

Paint Paint::linear(Rgba from, Rgba to, Vec2 start, Vec2 end) {
    Paint p;
    p.from = from;
    p.to = to;
    p.start = start;
    p.end = end;
    p.gradient = true;
    return p;
}

Rgba Paint::at(Vec2 p) const {
    if (!gradient) return from;
    Vec2 d = end - start;
    float span = dot(d, d);
    float t = span > 0 ? saturate(dot(p - start, d) / span) : 0;
    return mix(from, to, t);
}

Image::Image(int width, int height, Rgba fill)
    : width_(std::max(width, 0)), height_(std::max(height, 0)), pixels_(static_cast<std::size_t>(width_) * height_ * 4) {
    this->fill(fill);
}

Rgba Image::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return {0, 0, 0, 0};
    const float *p = &pixels_[(static_cast<std::size_t>(y) * width_ + x) * 4];
    return {p[0], p[1], p[2], p[3]};
}

void Image::set(int x, int y, Rgba c) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    float *p = &pixels_[(static_cast<std::size_t>(y) * width_ + x) * 4];
    p[0] = c.r;
    p[1] = c.g;
    p[2] = c.b;
    p[3] = c.a;
}

void Image::blend(int x, int y, Rgba c, float coverage) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    float a = saturate(c.a * coverage);
    if (a <= 0) return;
    float *p = &pixels_[(static_cast<std::size_t>(y) * width_ + x) * 4];
    float out = a + p[3] * (1 - a);
    if (out <= 0) return;
    for (int i = 0; i < 3; ++i) {
        float s = i == 0 ? c.r : (i == 1 ? c.g : c.b);
        p[i] = (s * a + p[i] * p[3] * (1 - a)) / out;
    }
    p[3] = out;
}

void Image::fill(Rgba c) {
    for (std::size_t i = 0; i + 3 < pixels_.size(); i += 4) {
        pixels_[i] = c.r;
        pixels_[i + 1] = c.g;
        pixels_[i + 2] = c.b;
        pixels_[i + 3] = c.a;
    }
}

void Image::copy(const Image &from, int x, int y) {
    for (int j = 0; j < from.height(); ++j)
        for (int i = 0; i < from.width(); ++i) set(x + i, y + j, from.at(i, j));
}

std::vector<std::uint8_t> Image::premultiplied() const {
    std::vector<std::uint8_t> out(pixels_.size());
    for (std::size_t i = 0; i + 3 < pixels_.size(); i += 4) {
        float a = saturate(pixels_[i + 3]);
        for (int k = 0; k < 3; ++k) out[i + k] = static_cast<std::uint8_t>(std::lround(saturate(pixels_[i + k]) * a * 255));
        out[i + 3] = static_cast<std::uint8_t>(std::lround(a * 255));
    }
    return out;
}

std::uint64_t Image::checksum() const {
    std::uint64_t h = 1469598103934665603ull;
    for (std::uint8_t b : premultiplied()) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return h;
}

Painter::Painter(Image &image, int left, int top, int width, int height, float scale)
    : image_(image), left_(left), top_(top), width_(width), height_(height), scale_(scale) {}

template <class Distance>
void Painter::cover(Vec2 low, Vec2 high, const Paint &paint, Distance distance) {
    int x0 = std::max(0, static_cast<int>(std::floor(low.x * scale_)) - 1);
    int y0 = std::max(0, static_cast<int>(std::floor(low.y * scale_)) - 1);
    int x1 = std::min(width_ - 1, static_cast<int>(std::ceil(high.x * scale_)) + 1);
    int y1 = std::min(height_ - 1, static_cast<int>(std::ceil(high.y * scale_)) + 1);
    float pixel = 1.0f / scale_;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            Vec2 p{(static_cast<float>(x) + 0.5f) * pixel, (static_cast<float>(y) + 0.5f) * pixel};
            float d = distance(p);
            float coverage = saturate(0.5f - d / pixel);
            if (coverage > 0) image_.blend(left_ + x, top_ + y, paint.at(p), coverage);
        }
    }
}

void Painter::circle(Vec2 c, float r, const Paint &paint) {
    cover(c - Vec2{r, r}, c + Vec2{r, r}, paint, [&](Vec2 p) { return length(p - c) - r; });
}

void Painter::ring(Vec2 c, float r, float thickness, const Paint &paint) {
    float o = r + thickness * 0.5f;
    cover(c - Vec2{o, o}, c + Vec2{o, o}, paint, [&](Vec2 p) { return std::fabs(length(p - c) - r) - thickness * 0.5f; });
}

void Painter::ellipse(Vec2 c, Vec2 radii, float angle, const Paint &paint) {
    float cs = std::cos(angle), sn = std::sin(angle);
    float reach = std::max(radii.x, radii.y);
    float small = std::max(std::min(radii.x, radii.y), 1e-4f);
    cover(c - Vec2{reach, reach}, c + Vec2{reach, reach}, paint, [&](Vec2 p) {
        Vec2 d = p - c;
        Vec2 q{d.x * cs + d.y * sn, -d.x * sn + d.y * cs};
        float k = length(Vec2{q.x / std::max(radii.x, 1e-4f), q.y / std::max(radii.y, 1e-4f)});
        return (k - 1) * small;
    });
}

void Painter::capsule(Vec2 a, Vec2 b, float r, const Paint &paint) { taper(a, b, r, r, paint); }

void Painter::taper(Vec2 a, Vec2 b, float ra, float rb, const Paint &paint) {
    float reach = std::max(ra, rb);
    Vec2 low{std::min(a.x, b.x) - reach, std::min(a.y, b.y) - reach};
    Vec2 high{std::max(a.x, b.x) + reach, std::max(a.y, b.y) + reach};
    cover(low, high, paint, [&](Vec2 p) {
        float t = 0;
        float d = segmentDistance(p, a, b, &t);
        return d - (ra + (rb - ra) * t);
    });
}

void Painter::rect(Vec2 low, Vec2 high, float corner, const Paint &paint) {
    Vec2 centre = (low + high) * 0.5f;
    Vec2 half = (high - low) * 0.5f;
    float k = std::min({corner, half.x, half.y});
    cover(low, high, paint, [&](Vec2 p) {
        Vec2 d{std::fabs(p.x - centre.x) - half.x + k, std::fabs(p.y - centre.y) - half.y + k};
        Vec2 outside{std::max(d.x, 0.0f), std::max(d.y, 0.0f)};
        return length(outside) + std::min(std::max(d.x, d.y), 0.0f) - k;
    });
}

void Painter::polygon(const std::vector<Vec2> &points, const Paint &paint) {
    if (points.size() < 3) return;
    Vec2 low = points[0], high = points[0];
    for (Vec2 p : points) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    }
    cover(low, high, paint, [&](Vec2 p) {
        float best = std::numeric_limits<float>::max();
        bool inside = false;
        for (std::size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
            Vec2 a = points[j], b = points[i];
            best = std::min(best, segmentDistance(p, a, b));
            if ((b.y > p.y) != (a.y > p.y) && p.x < (a.x - b.x) * (p.y - b.y) / (a.y - b.y) + b.x) inside = !inside;
        }
        return inside ? -best : best;
    });
}

void Painter::polyline(const std::vector<Vec2> &points, float r, const Paint &paint) {
    for (std::size_t i = 1; i < points.size(); ++i) capsule(points[i - 1], points[i], r, paint);
    if (points.size() == 1) circle(points[0], r, paint);
}

void Painter::glow(Vec2 c, float r, Rgba colour, float falloff) {
    int x0 = std::max(0, static_cast<int>(std::floor((c.x - r) * scale_)));
    int y0 = std::max(0, static_cast<int>(std::floor((c.y - r) * scale_)));
    int x1 = std::min(width_ - 1, static_cast<int>(std::ceil((c.x + r) * scale_)));
    int y1 = std::min(height_ - 1, static_cast<int>(std::ceil((c.y + r) * scale_)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            Vec2 p{(static_cast<float>(x) + 0.5f) / scale_, (static_cast<float>(y) + 0.5f) / scale_};
            float t = saturate(1 - length(p - c) / r);
            if (t > 0) image_.blend(left_ + x, top_ + y, colour, std::pow(t, falloff));
        }
    }
}

void Painter::speckle(Vec2 low, Vec2 high, float density, float radius, Rgba colour, std::uint32_t seed) {
    Vec2 size = high - low;
    int count = static_cast<int>(size.x * size.y * density);
    for (int i = 0; i < count; ++i) {
        float u = unit(hash(static_cast<std::uint32_t>(i) * 3u + seed));
        float v = unit(hash(static_cast<std::uint32_t>(i) * 3u + 1u + seed));
        float w = unit(hash(static_cast<std::uint32_t>(i) * 3u + 2u + seed));
        circle({low.x + size.x * u, low.y + size.y * v}, radius * (0.5f + w), withAlpha(colour, colour.a * (0.4f + 0.6f * w)));
    }
}

Vec2 Drawing::map(Vec2 p) const {
    float x = mirrorX ? -p.x : p.x;
    return {origin.x + x * stretch.x, flipY ? origin.y - p.y * stretch.y : origin.y + p.y * stretch.y};
}

float Drawing::scaled(float r) const { return r * std::sqrt(std::fabs(stretch.x * stretch.y)); }

Paint Drawing::gradient(Rgba from, Rgba to, Vec2 start, Vec2 end) const { return Paint::linear(from, to, map(start), map(end)); }

void Drawing::circle(Vec2 c, float r, Paint p) {
    if (stretch.x != stretch.y) {
        ellipse(c, {r, r}, 0, p);
        return;
    }
    Shape s;
    s.kind = ShapeKind::Circle;
    s.a = map(c);
    s.r = scaled(r);
    s.paint = p;
    shapes_.push_back(s);
}

void Drawing::ring(Vec2 c, float r, float t, Paint p) {
    Shape s;
    s.kind = ShapeKind::Ring;
    s.a = map(c);
    s.r = scaled(r);
    s.r2 = scaled(t);
    s.paint = p;
    shapes_.push_back(s);
}

void Drawing::ellipse(Vec2 c, Vec2 radii, float angle, Paint p) {
    Shape s;
    s.kind = ShapeKind::Ellipse;
    s.a = map(c);
    float turn = (flipY ? -angle : angle) * (mirrorX ? -1.0f : 1.0f);
    s.b = {radii.x * std::fabs(stretch.x), radii.y * std::fabs(stretch.y)};
    s.angle = turn;
    s.paint = p;
    shapes_.push_back(s);
}

void Drawing::capsule(Vec2 a, Vec2 b, float r, Paint p) { taper(a, b, r, r, p); }

void Drawing::taper(Vec2 a, Vec2 b, float ra, float rb, Paint p) {
    Shape s;
    s.kind = ShapeKind::Taper;
    s.a = map(a);
    s.b = map(b);
    s.r = scaled(ra);
    s.r2 = scaled(rb);
    s.paint = p;
    shapes_.push_back(s);
}

void Drawing::rect(Vec2 low, Vec2 high, float corner, Paint p) {
    Vec2 m0 = map(low), m1 = map(high);
    Shape s;
    s.kind = ShapeKind::Rect;
    s.a = {std::min(m0.x, m1.x), std::min(m0.y, m1.y)};
    s.b = {std::max(m0.x, m1.x), std::max(m0.y, m1.y)};
    s.r = scaled(corner);
    s.paint = p;
    shapes_.push_back(s);
}

void Drawing::glow(Vec2 c, float r, Rgba colour, float falloff) {
    Shape s;
    s.kind = ShapeKind::Glow;
    s.a = map(c);
    s.r = scaled(r);
    s.r2 = falloff;
    s.paint = Paint(colour);
    shapes_.push_back(s);
}

void Drawing::speckle(Vec2 low, Vec2 high, float density, float radius, Rgba colour, std::uint32_t seed) {
    Vec2 m0 = map(low), m1 = map(high);
    Shape s;
    s.kind = ShapeKind::Speckle;
    s.a = {std::min(m0.x, m1.x), std::min(m0.y, m1.y)};
    s.b = {std::max(m0.x, m1.x), std::max(m0.y, m1.y)};
    s.r = scaled(radius);
    s.r2 = density / std::max(std::fabs(stretch.x * stretch.y), 1e-6f);
    s.seed = seed;
    s.paint = Paint(colour);
    shapes_.push_back(s);
}

void Drawing::point(Vec2 p) { pending_.push_back(map(p)); }

void Drawing::fill(Paint p) {
    Shape s;
    s.kind = ShapeKind::Polygon;
    s.points = std::move(pending_);
    s.paint = p;
    pending_.clear();
    if (s.points.size() >= 3) shapes_.push_back(std::move(s));
}

void Drawing::stroke(float r, Paint p) {
    Shape s;
    s.kind = ShapeKind::Polyline;
    s.points = std::move(pending_);
    s.r = scaled(r);
    s.paint = p;
    pending_.clear();
    if (!s.points.empty()) shapes_.push_back(std::move(s));
}

void Drawing::text(const char *letters, Vec2 at, float height, float weight, Paint p) {
    float unit = height / 6.0f;
    float x = at.x;
    for (const char *c = letters; *c; ++c) {
        if (*c != ' ') {
            for (const Stroke &s : glyph(*c)) {
                for (Vec2 q : s.points) point({x + q.x * unit, at.y + (6 - q.y) * unit});
                stroke(weight, p);
            }
        }
        x += unit * 5.5f;
    }
}

void Drawing::clear() {
    shapes_.clear();
    pending_.clear();
}

void paint(Painter &painter, const Drawing &drawing) {
    for (const Shape &s : drawing.shapes()) {
        switch (s.kind) {
        case ShapeKind::Circle: painter.circle(s.a, s.r, s.paint); break;
        case ShapeKind::Ring: painter.ring(s.a, s.r, s.r2, s.paint); break;
        case ShapeKind::Ellipse: painter.ellipse(s.a, s.b, s.angle, s.paint); break;
        case ShapeKind::Taper: painter.taper(s.a, s.b, s.r, s.r2, s.paint); break;
        case ShapeKind::Rect: painter.rect(s.a, s.b, s.r, s.paint); break;
        case ShapeKind::Polygon: painter.polygon(s.points, s.paint); break;
        case ShapeKind::Polyline: painter.polyline(s.points, s.r, s.paint); break;
        case ShapeKind::Glow: painter.glow(s.a, s.r, s.paint.from, s.r2); break;
        case ShapeKind::Speckle: painter.speckle(s.a, s.b, s.r2, s.r, s.paint.from, s.seed); break;
        }
    }
}

std::vector<Stroke> glyph(char letter) {
    auto s = [](std::initializer_list<Vec2> p) { return Stroke{std::vector<Vec2>(p)}; };
    switch (letter) {
    case '0': return {s({{1.2f, 0}, {2.8f, 0}, {3.6f, 1.2f}, {3.6f, 4.8f}, {2.8f, 6}, {1.2f, 6}, {0.4f, 4.8f}, {0.4f, 1.2f}, {1.2f, 0}})};
    case '1': return {s({{1, 1}, {2, 0}, {2, 6}}), s({{1, 6}, {3, 6}})};
    case '2': return {s({{0, 1}, {1, 0}, {3, 0}, {4, 1}, {4, 2}, {0, 6}, {4, 6}})};
    case '3': return {s({{0, 0}, {4, 0}, {2, 2.5f}, {4, 3.5f}, {4, 5}, {3, 6}, {0, 6}})};
    case '4': return {s({{3, 6}, {3, 0}, {0, 4}, {4, 4}})};
    case '5': return {s({{4, 0}, {0, 0}, {0, 2.5f}, {3, 2.5f}, {4, 3.5f}, {4, 5}, {3, 6}, {0, 6}})};
    case '6': return {s({{4, 0}, {1, 0}, {0, 1}, {0, 5}, {1, 6}, {3, 6}, {4, 5}, {4, 3.5f}, {3, 2.5f}, {0, 2.5f}})};
    case '7': return {s({{0, 0}, {4, 0}, {1.5f, 6}})};
    case '8': return {s({{1, 0}, {3, 0}, {4, 1}, {4, 2}, {3, 3}, {1, 3}, {0, 4}, {0, 5}, {1, 6}, {3, 6}, {4, 5}, {4, 4}, {3, 3}}),
                      s({{1, 3}, {0, 2}, {0, 1}, {1, 0}})};
    case '9': return {s({{4, 3.5f}, {1, 3.5f}, {0, 2.5f}, {0, 1}, {1, 0}, {3, 0}, {4, 1}, {4, 5}, {3, 6}, {0, 6}})};
    case 'A': return {s({{0, 6}, {0, 1}, {1, 0}, {3, 0}, {4, 1}, {4, 6}}), s({{0, 3.5f}, {4, 3.5f}})};
    case 'B': return {s({{0, 0}, {3, 0}, {4, 1}, {4, 2}, {3, 3}, {0, 3}}), s({{0, 0}, {0, 6}, {3, 6}, {4, 5}, {4, 4}, {3, 3}})};
    case 'C': return {s({{4, 0}, {1, 0}, {0, 1}, {0, 5}, {1, 6}, {4, 6}})};
    case 'D': return {s({{0, 0}, {3, 0}, {4, 1}, {4, 5}, {3, 6}, {0, 6}, {0, 0}})};
    case 'E': return {s({{4, 0}, {0, 0}, {0, 6}, {4, 6}}), s({{0, 3}, {3, 3}})};
    case 'F': return {s({{4, 0}, {0, 0}, {0, 6}}), s({{0, 3}, {3, 3}})};
    case 'G': return {s({{4, 1}, {3, 0}, {1, 0}, {0, 1}, {0, 5}, {1, 6}, {4, 6}, {4, 3.5f}, {2, 3.5f}})};
    case 'H': return {s({{0, 0}, {0, 6}}), s({{4, 0}, {4, 6}}), s({{0, 3}, {4, 3}})};
    case 'I': return {s({{1, 0}, {3, 0}}), s({{2, 0}, {2, 6}}), s({{1, 6}, {3, 6}})};
    case 'J': return {s({{4, 0}, {4, 5}, {3, 6}, {1, 6}, {0, 5}})};
    case 'K': return {s({{0, 0}, {0, 6}}), s({{4, 0}, {0, 3.5f}}), s({{1.3f, 2.6f}, {4, 6}})};
    case 'L': return {s({{0, 0}, {0, 6}, {4, 6}})};
    case 'M': return {s({{0, 6}, {0, 0}, {2, 3}, {4, 0}, {4, 6}})};
    case 'N': return {s({{0, 6}, {0, 0}, {4, 6}, {4, 0}})};
    case 'O': return {s({{1, 0}, {3, 0}, {4, 1}, {4, 5}, {3, 6}, {1, 6}, {0, 5}, {0, 1}, {1, 0}})};
    case 'P': return {s({{0, 6}, {0, 0}, {3, 0}, {4, 1}, {4, 2.5f}, {3, 3.5f}, {0, 3.5f}})};
    case 'Q': return {s({{1, 0}, {3, 0}, {4, 1}, {4, 5}, {3, 6}, {1, 6}, {0, 5}, {0, 1}, {1, 0}}), s({{2.5f, 4.5f}, {4.2f, 6.2f}})};
    case 'R': return {s({{0, 6}, {0, 0}, {3, 0}, {4, 1}, {4, 2.5f}, {3, 3.5f}, {0, 3.5f}}), s({{2, 3.5f}, {4, 6}})};
    case 'S': return {s({{4, 0}, {1, 0}, {0, 1}, {0, 2}, {1, 3}, {3, 3}, {4, 4}, {4, 5}, {3, 6}, {0, 6}})};
    case 'T': return {s({{0, 0}, {4, 0}}), s({{2, 0}, {2, 6}})};
    case 'U': return {s({{0, 0}, {0, 5}, {1, 6}, {3, 6}, {4, 5}, {4, 0}})};
    case 'V': return {s({{0, 0}, {2, 6}, {4, 0}})};
    case 'W': return {s({{0, 0}, {1, 6}, {2, 3}, {3, 6}, {4, 0}})};
    case 'X': return {s({{0, 0}, {4, 6}}), s({{4, 0}, {0, 6}})};
    case 'Y': return {s({{0, 0}, {2, 3}, {4, 0}}), s({{2, 3}, {2, 6}})};
    case 'Z': return {s({{0, 0}, {4, 0}, {0, 6}, {4, 6}})};
    case 'x': return {s({{0.8f, 2}, {3.2f, 5.6f}}), s({{3.2f, 2}, {0.8f, 5.6f}})};
    case '-': return {s({{0.5f, 3}, {3.5f, 3}})};
    case ':': return {s({{2, 1.8f}, {2, 1.9f}}), s({{2, 4.6f}, {2, 4.7f}})};
    case '/': return {s({{4, 0}, {0, 6}})};
    case '!': return {s({{2, 0}, {2, 4}}), s({{2, 5.8f}, {2, 5.9f}})};
    default: return {};
    }
}

std::vector<Stroke> inventedGlyph(std::uint32_t seed) {
    std::vector<Stroke> strokes;
    int count = 2 + static_cast<int>(hash(seed) % 3u);
    auto node = [&](std::uint32_t k) {
        std::uint32_t h = hash(seed * 977u + k);
        return Vec2{static_cast<float>(h % 3u) * 2, static_cast<float>((h / 3u) % 4u) * 2};
    };
    std::uint32_t k = 1;
    for (int i = 0; i < count; ++i) {
        Stroke stroke;
        int length = 2 + static_cast<int>(hash(seed + 31u * static_cast<std::uint32_t>(i)) % 3u);
        Vec2 at = node(k++);
        stroke.points.push_back(at);
        for (int j = 1; j < length; ++j) {
            Vec2 next = node(k++);
            if (next == at) next = Vec2{4 - at.x, at.y};
            stroke.points.push_back(next);
            at = next;
        }
        strokes.push_back(stroke);
    }
    if (hash(seed ^ 0x5bd1e995u) % 2u == 0) strokes.push_back(Stroke{{{1, 6}, {3, 6}}});
    return strokes;
}

}
