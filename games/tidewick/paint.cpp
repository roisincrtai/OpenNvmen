#include "paint.hpp"

#include <map>
#include <mutex>

namespace tidewick::paint {

std::uint32_t mash(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

float hash01(int x, int y, std::uint32_t seed) {
    std::uint32_t h = mash(std::uint32_t(x) * 0x8da6b343U ^ mash(std::uint32_t(y) * 0xd8163841U ^ seed * 0xcb1ab31fU));
    return float(h >> 8) / 16777216.0f;
}

float value(Vec2 p, std::uint32_t seed) {
    float fx = std::floor(p.x), fy = std::floor(p.y);
    int x = int(fx), y = int(fy);
    float u = p.x - fx, v = p.y - fy;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    float a = hash01(x, y, seed), b = hash01(x + 1, y, seed), c = hash01(x, y + 1, seed), d = hash01(x + 1, y + 1, seed);
    return mixf(mixf(a, b, u), mixf(c, d, u), v);
}

float fbm(Vec2 p, int octaves, std::uint32_t seed, float gain) {
    float sum = 0, amp = 0.5f, total = 0;
    for (int o = 0; o < octaves; ++o) {
        sum += value(p, seed + std::uint32_t(o) * 101u) * amp;
        total += amp;
        p = {p.x * 2.03f + 17.1f, p.y * 2.03f - 9.7f};
        amp *= gain;
    }
    return total > 0 ? sum / total : 0;
}

float ridge(Vec2 p, int octaves, std::uint32_t seed) {
    float sum = 0, amp = 0.5f, total = 0;
    for (int o = 0; o < octaves; ++o) {
        float n = 1 - std::fabs(value(p, seed + std::uint32_t(o) * 131u) * 2 - 1);
        sum += n * n * amp;
        total += amp;
        p = {p.x * 2.1f + 5.3f, p.y * 2.1f + 1.9f};
        amp *= 0.5f;
    }
    return total > 0 ? sum / total : 0;
}

float wrapped(Vec2 p, float period, int octaves, std::uint32_t seed) {
    float x = std::fmod(p.x, period);
    if (x < 0) x += period;
    float t = x / period;
    float a = fbm({x, p.y}, octaves, seed), b = fbm({x - period, p.y}, octaves, seed);
    return mixf(a, b, t);
}

Cells cells(Vec2 p, Vec2 spacing, float jitter, std::uint32_t seed, float rowShift) {
    Cells out;
    int row = int(std::floor(p.y / spacing.y));
    for (int dy = -1; dy <= 1; ++dy) {
        int r = row + dy;
        float shift = (r & 1) ? rowShift * spacing.x : 0;
        int column = int(std::floor((p.x - shift) / spacing.x));
        for (int dx = -1; dx <= 1; ++dx) {
            int c = column + dx;
            float jx = (hash01(c, r, seed) - 0.5f) * jitter, jy = (hash01(c, r, seed + 7) - 0.5f) * jitter;
            Vec2 centre{(float(c) + 0.5f + jx) * spacing.x + shift, (float(r) + 0.5f + jy) * spacing.y};
            Vec2 d = p - centre;
            float dist = std::sqrt(d.x * d.x / (spacing.x * spacing.x) + d.y * d.y / (spacing.y * spacing.y));
            if (dist < out.first) {
                out.second = out.first;
                out.first = dist;
                out.centre = centre;
                out.id = mash(std::uint32_t(c) * 73856093U ^ std::uint32_t(r) * 19349663U ^ seed);
            } else if (dist < out.second) {
                out.second = dist;
            }
        }
    }
    return out;
}

Rgba shadeWith(const Stuff &s, Vec3 n, Vec2 p, const Lighting &l, float occlusion) {
    n = numen::normalize(n);
    Vec3 key = numen::normalize(l.key);
    float grain = 1;
    if (s.grain > 0) grain = 1 + s.grain * (fbm(p * s.grainScale, 3, s.seed) - 0.5f) * 2.2f;
    Rgba base = scale(s.colour, grain * (1 - 0.32f * s.wet));
    float diffuse = std::max(0.0f, (numen::dot(n, key) + 0.25f) / 1.25f);
    float up = clamp01(n.y * 0.5f + 0.5f);
    Vec3 rimDir = numen::normalize(v3(l.rim.x, l.rim.y, 0));
    float edge = 1 - clamp01(n.z);
    float rim = edge * edge * std::max(0.0f, n.x * rimDir.x + n.y * rimDir.y);
    Vec3 half = numen::normalize(key + v3(0, 0, 1));
    float spec = std::pow(std::max(0.0f, numen::dot(n, half)), s.gloss) * s.shine;
    float wetSpec = s.wet > 0 ? std::pow(std::max(0.0f, numen::dot(n, half)), 60.0f) * s.wet * 0.9f : 0;
    float fres = std::pow(edge, 3.0f) * s.wet;
    Rgba out;
    float amb = occlusion * (0.75f + 0.5f * up);
    out.r = base.r * (l.ambient.r * amb + l.keyColour.r * diffuse * occlusion) + l.rimColour.r * rim * 0.55f + (spec + wetSpec) * l.keyColour.r + fres * l.sky.r * 0.35f;
    out.g = base.g * (l.ambient.g * amb + l.keyColour.g * diffuse * occlusion) + l.rimColour.g * rim * 0.55f + (spec + wetSpec) * l.keyColour.g + fres * l.sky.g * 0.35f;
    out.b = base.b * (l.ambient.b * amb + l.keyColour.b * diffuse * occlusion) + l.rimColour.b * rim * 0.55f + (spec + wetSpec) * l.keyColour.b + fres * l.sky.b * 0.35f;
    out.r += base.r * s.emissive;
    out.g += base.g * s.emissive;
    out.b += base.b * s.emissive;
    out.a = s.colour.a;
    out.r = std::min(out.r, 1.0f);
    out.g = std::min(out.g, 1.0f);
    out.b = std::min(out.b, 1.0f);
    return out;
}

Pixels::Pixels(int width, int height, float scale)
    : width_(std::max(width, 1)), height_(std::max(height, 1)), scale_(scale), pixels_(std::size_t(width_) * std::size_t(height_), Rgba{0, 0, 0, 0}),
      normals_(std::size_t(width_) * std::size_t(height_), Vec3{0, 0, 1}) {}

Pixels Pixels::mirrored() const {
    Pixels out(width_, height_, scale_);
    for (int y = 0; y < height_; ++y)
        for (int x = 0; x < width_; ++x) {
            std::size_t from = std::size_t(y) * std::size_t(width_) + std::size_t(width_ - 1 - x), to = std::size_t(y) * std::size_t(width_) + std::size_t(x);
            out.pixels_[to] = pixels_[from];
            Vec3 n = normals_[from];
            out.normals_[to] = Vec3{-n.x, n.y, n.z};
        }
    return out;
}

void Pixels::over(int x, int y, Rgba c) {
    Vec3 n = next_;
    next_ = Vec3{0, 0, 1};
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return;
    float a = clamp01(c.a);
    if (a <= 0) return;
    Rgba &d = at(x, y);
    Vec3 &dn = normals_[std::size_t(y) * std::size_t(width_) + std::size_t(x)];
    Vec3 blended = n * a + dn * (d.a * (1 - a));
    float bl = numen::length(blended);
    dn = bl > 1e-5f ? blended * (1 / bl) : n;
    float outA = a + d.a * (1 - a);
    if (outA <= 1e-6f) return;
    float k = d.a * (1 - a);
    d.r = (c.r * a + d.r * k) / outA;
    d.g = (c.g * a + d.g * k) / outA;
    d.b = (c.b * a + d.b * k) / outA;
    d.a = outA;
}

void Pixels::fill(const std::function<Rgba(Vec2)> &f) {
    for (int y = 0; y < height_; ++y)
        for (int x = 0; x < width_; ++x) over(x, y, f(point(x, y)));
}

void Pixels::region(Vec2 low, Vec2 high, const std::function<Rgba(Vec2)> &f) {
    int x0 = std::max(0, int(std::floor(low.x * scale_))), x1 = std::min(width_ - 1, int(std::ceil(high.x * scale_)));
    int y0 = std::max(0, int(std::floor(float(height_) - high.y * scale_))), y1 = std::min(height_ - 1, int(std::ceil(float(height_) - low.y * scale_)));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) over(x, y, f(point(x, y)));
}

void Pixels::darken(Vec2 low, Vec2 high, const std::function<float(Vec2)> &k) {
    int x0 = std::max(0, int(std::floor(low.x * scale_))), x1 = std::min(width_ - 1, int(std::ceil(high.x * scale_)));
    int y0 = std::max(0, int(std::floor(float(height_) - high.y * scale_))), y1 = std::min(height_ - 1, int(std::ceil(float(height_) - low.y * scale_)));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) {
            Rgba &d = at(x, y);
            if (d.a <= 0) continue;
            float m = k(point(x, y));
            d.r *= m;
            d.g *= m;
            d.b *= m;
        }
}

namespace {

std::mutex normalLock;
std::map<const numen::render::Atlas *, std::vector<std::uint8_t>> normalStore;

std::vector<std::uint8_t> *normalsFor(const numen::render::Atlas &atlas) {
    std::lock_guard<std::mutex> hold(normalLock);
    auto &bytes = normalStore[&atlas];
    std::size_t size = std::size_t(atlas.width()) * std::size_t(atlas.height()) * 4;
    if (bytes.size() != size) {
        bytes.assign(size, 0);
        for (std::size_t i = 0; i < size; i += 4) {
            bytes[i] = 128;
            bytes[i + 1] = 128;
            bytes[i + 2] = 255;
        }
    }
    return &bytes;
}

std::uint8_t unit8(float v) { return std::uint8_t(std::lround(clamp01(v) * 255)); }

}

std::vector<std::uint8_t> takeNormals(const numen::render::Atlas &atlas) {
    std::lock_guard<std::mutex> hold(normalLock);
    auto found = normalStore.find(&atlas);
    if (found == normalStore.end()) return {};
    std::vector<std::uint8_t> out = std::move(found->second);
    normalStore.erase(found);
    return out;
}

void forgetNormals(const numen::render::Atlas &atlas) {
    std::lock_guard<std::mutex> hold(normalLock);
    normalStore.erase(&atlas);
}

void Pixels::commit(numen::render::Atlas &atlas, int frame) const {
    if (frame < 0 || frame >= atlas.frames()) return;
    const numen::render::AtlasFrame &f = atlas.frame(frame);
    numen::procedural::Image &image = atlas.image();
    int w = std::min(f.width, width_), h = std::min(f.height, height_);
    std::vector<std::uint8_t> &normals = *normalsFor(atlas);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Vec3 n = normalAt(x, y);
            std::size_t k = (std::size_t(f.y + y) * std::size_t(atlas.width()) + std::size_t(f.x + x)) * 4;
            if (k + 3 >= normals.size()) continue;
            normals[k] = unit8(n.x * 0.5f + 0.5f);
            normals[k + 1] = unit8(n.y * 0.5f + 0.5f);
            normals[k + 2] = unit8(n.z * 0.5f + 0.5f);
            normals[k + 3] = unit8(at(x, y).a);
        }
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            Rgba c = at(x, y);
            c.r = clamp01(c.r);
            c.g = clamp01(c.g);
            c.b = clamp01(c.b);
            c.a = clamp01(c.a);
            image.set(f.x + x, f.y + y, c);
        }
}

Rgba Pixels::sample(Vec2 p) const {
    float fx = p.x * scale_ - 0.5f, fy = float(height_) - p.y * scale_ - 0.5f;
    int x = int(std::floor(fx)), y = int(std::floor(fy));
    float u = fx - float(x), v = fy - float(y);
    auto get = [&](int xx, int yy) { return at(std::clamp(xx, 0, width_ - 1), std::clamp(yy, 0, height_ - 1)); };
    return mix(mix(get(x, y), get(x + 1, y), u), mix(get(x, y + 1), get(x + 1, y + 1), u), v);
}

void Pixels::blur(int radius) {
    if (radius <= 0) return;
    std::vector<Rgba> tmp(pixels_.size());
    auto pass = [&](bool horizontal, const std::vector<Rgba> &from, std::vector<Rgba> &to) {
        int n = horizontal ? width_ : height_, m = horizontal ? height_ : width_;
        for (int j = 0; j < m; ++j) {
            for (int i = 0; i < n; ++i) {
                float r = 0, g = 0, b = 0, a = 0;
                int count = 0;
                for (int k = -radius; k <= radius; ++k) {
                    int q = std::clamp(i + k, 0, n - 1);
                    const Rgba &c = horizontal ? from[std::size_t(j) * std::size_t(width_) + std::size_t(q)] : from[std::size_t(q) * std::size_t(width_) + std::size_t(j)];
                    r += c.r * c.a;
                    g += c.g * c.a;
                    b += c.b * c.a;
                    a += c.a;
                    ++count;
                }
                Rgba &o = horizontal ? to[std::size_t(j) * std::size_t(width_) + std::size_t(i)] : to[std::size_t(i) * std::size_t(width_) + std::size_t(j)];
                o.a = a / float(count);
                o.r = a > 0 ? r / a : 0;
                o.g = a > 0 ? g / a : 0;
                o.b = a > 0 ? b / a : 0;
            }
        }
    };
    pass(true, pixels_, tmp);
    pass(false, tmp, pixels_);
}

Shape limb(Vec2 a, Vec2 b, float ra, float rb) {
    Shape s;
    s.kind = Shape::Limb;
    s.a = a;
    s.b = b;
    s.ra = ra;
    s.rb = rb;
    return s;
}

Shape blob(Vec2 centre, Vec2 radii, float angle) {
    Shape s;
    s.kind = Shape::Blob;
    s.a = centre;
    s.radii = radii;
    s.angle = angle;
    return s;
}

Shape poly(std::vector<Vec2> points, float bevel) {
    Shape s;
    s.kind = Shape::Poly;
    s.points = std::move(points);
    s.bevel = bevel;
    return s;
}

Shape rectShape(Vec2 low, Vec2 high, float bevel) { return poly({low, {high.x, low.y}, high, {low.x, high.y}}, bevel); }

float distance(const Shape &s, Vec2 p, Vec3 *normal) {
    switch (s.kind) {
    case Shape::Limb: {
        Vec2 ab = s.b - s.a;
        float l2 = std::max(numen::dot(ab, ab), 1e-9f);
        float t = clamp01(numen::dot(p - s.a, ab) / l2);
        float r = mixf(s.ra, s.rb, t);
        Vec2 c = s.a + ab * t;
        Vec2 d = p - c;
        float len = numen::length(d);
        if (normal) {
            Vec2 q = d * (1.0f / std::max(r, 1e-6f));
            float l = std::min(numen::length(q), 1.0f);
            if (numen::length(q) > 1) q = q * (1.0f / numen::length(q));
            *normal = v3(q.x, q.y, std::sqrt(std::max(0.0f, 1 - l * l)) + s.flatness);
        }
        return len - r;
    }
    case Shape::Blob: {
        Vec2 q = rotate(p - s.a, -s.angle);
        float rx = std::max(s.radii.x, 1e-6f), ry = std::max(s.radii.y, 1e-6f);
        Vec2 u{q.x / rx, q.y / ry};
        float L = numen::length(u);
        Vec2 g{q.x / (rx * rx), q.y / (ry * ry)};
        float gl = numen::length(g);
        float d = L > 1e-6f && gl > 1e-9f ? (L - 1) * L / gl : -std::min(rx, ry);
        if (normal) {
            Vec2 w = L > 1 ? u * (1.0f / L) : u;
            float l = std::min(L, 1.0f);
            Vec2 back = rotate(w, s.angle);
            *normal = v3(back.x, back.y, std::sqrt(std::max(0.0f, 1 - l * l)) + s.flatness);
        }
        return d;
    }
    case Shape::Poly: {
        const auto &pts = s.points;
        std::size_t n = pts.size();
        if (n < 3) return 1e9f;
        float best = 1e9f;
        Vec2 closest = pts[0];
        bool inside = false;
        for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
            Vec2 a = pts[j], b = pts[i];
            Vec2 e = b - a;
            float t = clamp01(numen::dot(p - a, e) / std::max(numen::dot(e, e), 1e-9f));
            Vec2 c = a + e * t;
            float d = numen::length(p - c);
            if (d < best) {
                best = d;
                closest = c;
            }
            if (((a.y > p.y) != (b.y > p.y)) && (p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x)) inside = !inside;
        }
        float sd = inside ? -best : best;
        if (normal) {
            Vec2 dir = closest - p;
            float l = numen::length(dir);
            dir = l > 1e-6f ? dir * (1.0f / l) : v2(0, 0);
            if (!inside) dir = dir * -1.0f;
            float t = clamp01(-sd / std::max(s.bevel, 1e-5f));
            float tilt = (1 - t) * 0.85f;
            *normal = numen::normalize(v3(dir.x * tilt, dir.y * tilt, 0.45f + t + s.flatness));
        }
        return sd;
    }
    }
    return 1e9f;
}

void bounds(const Shape &s, Vec2 &low, Vec2 &high) {
    switch (s.kind) {
    case Shape::Limb: {
        float r = std::max(s.ra, s.rb);
        low = {std::min(s.a.x, s.b.x) - r, std::min(s.a.y, s.b.y) - r};
        high = {std::max(s.a.x, s.b.x) + r, std::max(s.a.y, s.b.y) + r};
        break;
    }
    case Shape::Blob: {
        float r = std::max(s.radii.x, s.radii.y);
        low = {s.a.x - r, s.a.y - r};
        high = {s.a.x + r, s.a.y + r};
        break;
    }
    case Shape::Poly: {
        low = {1e9f, 1e9f};
        high = {-1e9f, -1e9f};
        for (Vec2 q : s.points) {
            low = {std::min(low.x, q.x), std::min(low.y, q.y)};
            high = {std::max(high.x, q.x), std::max(high.y, q.y)};
        }
        break;
    }
    }
}

void draw(Pixels &px, const Shape &shape, const std::function<Rgba(Vec2, Vec3)> &shader, float shadow, float shadowStrength) {
    Vec2 low, high;
    bounds(shape, low, high);
    float pad = shadow + 2 / px.scale();
    const Vec2 offset{-0.015f, 0.025f};
    if (shadow > 0 && shadowStrength > 0) {
        px.darken(low - v2(pad, pad), high + v2(pad, pad), [&](Vec2 p) {
            float d = distance(shape, p + offset, nullptr);
            if (d <= 0) return 1 - shadowStrength;
            if (d >= shadow) return 1.0f;
            float k = 1 - d / shadow;
            return 1 - shadowStrength * k * k;
        });
    }
    float inv = px.scale();
    px.region(low - v2(2 / inv, 2 / inv), high + v2(2 / inv, 2 / inv), [&](Vec2 p) {
        Vec3 n;
        float d = distance(shape, p, &n);
        float cover = clamp01(0.5f - d * inv);
        if (cover <= 0) return Rgba{0, 0, 0, 0};
        Rgba c = shader(p, n);
        c.a *= cover;
        px.normalNext(n);
        return c;
    });
}

void draw(Pixels &px, const Shape &shape, const Stuff &stuff, const Lighting &light, float shadow, float shadowStrength) {
    draw(px, shape, [&](Vec2 p, Vec3 n) { return shadeWith(stuff, n, p, light); }, shadow, shadowStrength);
}

void glow(Pixels &px, Vec2 centre, float radius, Rgba colour, float falloff) {
    px.region(centre - v2(radius, radius), centre + v2(radius, radius), [&](Vec2 p) {
        float d = numen::length(p - centre) / radius;
        if (d >= 1) return Rgba{0, 0, 0, 0};
        return fade(colour, colour.a * std::pow(1 - d, falloff) / std::max(colour.a, 1e-6f));
    });
}

}
