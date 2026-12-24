#include "physics/world2d.hpp"

#include <algorithm>
#include <stdexcept>

namespace numen::physics2d {

namespace {

constexpr float kTolerance = 0.0005f;

Vec2 operator-(Vec2 v) { return {-v.x, -v.y}; }
Vec2 operator/(Vec2 v, float s) { return {v.x / s, v.y / s}; }
Vec2 &operator+=(Vec2 &a, Vec2 b) { return a = a + b; }
Vec2 &operator-=(Vec2 &a, Vec2 b) { return a = a - b; }
float cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
Vec2 cross(float w, Vec2 r) { return {-w * r.y, w * r.x}; }
Vec2 rightPerp(Vec2 v) { return {v.y, -v.x}; }
Vec2 leftPerp(Vec2 v) { return {-v.y, v.x}; }
float squared(Vec2 v) { return dot(v, v); }
Vec2 normalised(Vec2 v, Vec2 fallback = {0, 1}) {
    float l = length(v);
    return l > 1e-12f ? v / l : fallback;
}
Vec2 lerp(Vec2 a, Vec2 b, float t) { return a + (b - a) * t; }
Vec2 minimum(Vec2 a, Vec2 b) { return {std::min(a.x, b.x), std::min(a.y, b.y)}; }
Vec2 maximum(Vec2 a, Vec2 b) { return {std::max(a.x, b.x), std::max(a.y, b.y)}; }
float relativeAngle(Rotation a, Rotation b) { return std::atan2(a.c * b.s - a.s * b.c, a.c * b.c + a.s * b.s); }

struct Mat22 {
    Vec2 c0, c1;
    Vec2 solve(Vec2 b) const {
        float det = c0.x * c1.y - c1.x * c0.y;
        if (std::fabs(det) < 1e-20f) return {};
        float inv = 1.0f / det;
        return {inv * (c1.y * b.x - c1.x * b.y), inv * (c0.x * b.y - c0.y * b.x)};
    }
};

using Soft = detail::Softness;

Soft soften(float hertz, float ratio, float h) {
    if (hertz <= 0) return {0, 1, 0};
    float omega = 2 * kPi * hertz;
    float a1 = 2 * ratio + h * omega, a2 = h * omega * a1, a3 = 1 / (1 + a2);
    return {omega / a1, a2 * a3, a3};
}

struct Core {
    std::array<Vec2, Shape::maxVertices> v{};
    std::array<Vec2, Shape::maxVertices> n{};
    int count = 0;
    float radius = 0;
};

Core coreOf(const Shape &s, const Transform &t) {
    Core c;
    c.count = s.count();
    c.radius = s.radius();
    for (int i = 0; i < c.count; ++i) {
        c.v[std::size_t(i)] = t.apply(s.vertex(i));
        c.n[std::size_t(i)] = t.rotation.apply(s.normal(i));
    }
    return c;
}

int support(const Core &c, Vec2 d) {
    int best = 0;
    float most = dot(c.v[0], d);
    for (int i = 1; i < c.count; ++i) {
        float p = dot(c.v[std::size_t(i)], d);
        if (p > most) {
            most = p;
            best = i;
        }
    }
    return best;
}

struct SimplexVertex {
    Vec2 a, b, w;
    float u = 1;
    int ia = 0, ib = 0;
};

struct GjkResult {
    float distance = 0;
    Vec2 pointA, pointB;
    bool overlap = false;
};

GjkResult gjk(const Core &A, const Core &B) {
    SimplexVertex s[3];
    int count = 1;
    s[0].ia = 0;
    s[0].ib = 0;
    s[0].a = A.v[0];
    s[0].b = B.v[0];
    s[0].w = s[0].b - s[0].a;
    s[0].u = 1;
    int saveA[3], saveB[3];
    for (int iteration = 0; iteration < 32; ++iteration) {
        int saved = count;
        for (int i = 0; i < count; ++i) {
            saveA[i] = s[i].ia;
            saveB[i] = s[i].ib;
        }
        if (count == 2) {
            Vec2 w1 = s[0].w, w2 = s[1].w, e = w2 - w1;
            float d12_2 = -dot(w1, e), d12_1 = dot(w2, e);
            if (d12_2 <= 0) {
                s[0].u = 1;
                count = 1;
            } else if (d12_1 <= 0) {
                s[1].u = 1;
                s[0] = s[1];
                count = 1;
            } else {
                float inv = 1 / (d12_1 + d12_2);
                s[0].u = d12_1 * inv;
                s[1].u = d12_2 * inv;
            }
        } else if (count == 3) {
            Vec2 w1 = s[0].w, w2 = s[1].w, w3 = s[2].w;
            Vec2 e12 = w2 - w1, e13 = w3 - w1, e23 = w3 - w2;
            float d12_1 = dot(w2, e12), d12_2 = -dot(w1, e12);
            float d13_1 = dot(w3, e13), d13_2 = -dot(w1, e13);
            float d23_1 = dot(w3, e23), d23_2 = -dot(w2, e23);
            float n123 = cross(e12, e13);
            float d123_1 = n123 * cross(w2, w3), d123_2 = n123 * cross(w3, w1), d123_3 = n123 * cross(w1, w2);
            if (d12_2 <= 0 && d13_2 <= 0) {
                s[0].u = 1;
                count = 1;
            } else if (d12_1 > 0 && d12_2 > 0 && d123_3 <= 0) {
                float inv = 1 / (d12_1 + d12_2);
                s[0].u = d12_1 * inv;
                s[1].u = d12_2 * inv;
                count = 2;
            } else if (d13_1 > 0 && d13_2 > 0 && d123_2 <= 0) {
                float inv = 1 / (d13_1 + d13_2);
                s[0].u = d13_1 * inv;
                s[2].u = d13_2 * inv;
                s[1] = s[2];
                count = 2;
            } else if (d12_1 <= 0 && d23_2 <= 0) {
                s[1].u = 1;
                s[0] = s[1];
                count = 1;
            } else if (d13_1 <= 0 && d23_1 <= 0) {
                s[2].u = 1;
                s[0] = s[2];
                count = 1;
            } else if (d23_1 > 0 && d23_2 > 0 && d123_1 <= 0) {
                float inv = 1 / (d23_1 + d23_2);
                s[1].u = d23_1 * inv;
                s[2].u = d23_2 * inv;
                s[0] = s[2];
                count = 2;
            } else {
                GjkResult r;
                r.overlap = true;
                Vec2 pa = s[0].a * (d123_1 / (d123_1 + d123_2 + d123_3)) + s[1].a * (d123_2 / (d123_1 + d123_2 + d123_3)) + s[2].a * (d123_3 / (d123_1 + d123_2 + d123_3));
                r.pointA = pa;
                r.pointB = pa;
                return r;
            }
        }
        Vec2 closest;
        for (int i = 0; i < count; ++i) closest += s[i].w * s[i].u;
        if (squared(closest) < 1e-14f) {
            GjkResult r;
            r.overlap = true;
            for (int i = 0; i < count; ++i) r.pointA += s[i].a * s[i].u;
            r.pointB = r.pointA;
            return r;
        }
        Vec2 d = -closest;
        SimplexVertex next;
        next.ia = support(A, -d);
        next.ib = support(B, d);
        next.a = A.v[std::size_t(next.ia)];
        next.b = B.v[std::size_t(next.ib)];
        next.w = next.b - next.a;
        bool duplicate = false;
        for (int i = 0; i < saved; ++i)
            if (saveA[i] == next.ia && saveB[i] == next.ib) duplicate = true;
        if (duplicate || dot(next.w - closest, d) < 1e-7f * squared(closest)) break;
        s[count++] = next;
    }
    GjkResult r;
    for (int i = 0; i < count; ++i) {
        r.pointA += s[i].a * s[i].u;
        r.pointB += s[i].b * s[i].u;
    }
    r.distance = length(r.pointB - r.pointA);
    return r;
}

float maxSeparation(const Core &A, const Core &B, int &edge) {
    edge = 0;
    float best = -INFINITY;
    for (int i = 0; i < A.count; ++i) {
        Vec2 n = A.n[std::size_t(i)], v = A.v[std::size_t(i)];
        float least = INFINITY;
        for (int j = 0; j < B.count; ++j) least = std::min(least, dot(n, B.v[std::size_t(j)] - v));
        if (least > best) {
            best = least;
            edge = i;
        }
    }
    return best;
}

void segmentClosest(Vec2 p1, Vec2 q1, Vec2 p2, Vec2 q2, float &s, float &t) {
    Vec2 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = squared(d1), e = squared(d2), f = dot(d2, r);
    if (a <= 1e-12f && e <= 1e-12f) {
        s = t = 0;
        return;
    }
    if (a <= 1e-12f) {
        s = 0;
        t = std::clamp(f / e, 0.0f, 1.0f);
        return;
    }
    float c = dot(d1, r);
    if (e <= 1e-12f) {
        t = 0;
        s = std::clamp(-c / a, 0.0f, 1.0f);
        return;
    }
    float b = dot(d1, d2), denom = a * e - b * b;
    s = denom > 1e-12f ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
    t = (b * s + f) / e;
    if (t < 0) {
        t = 0;
        s = std::clamp(-c / a, 0.0f, 1.0f);
    } else if (t > 1) {
        t = 1;
        s = std::clamp((b - c) / a, 0.0f, 1.0f);
    }
}

Manifold roundCollide(const Core &A, const Core &B, float margin) {
    Manifold m;
    GjkResult g = gjk(A, B);
    float rs = A.radius + B.radius;
    if (!g.overlap) {
        float sep = g.distance - rs;
        if (sep > margin) return m;
        m.normal = normalised(g.pointB - g.pointA);
        Vec2 pa = g.pointA + m.normal * A.radius, pb = g.pointB - m.normal * B.radius;
        m.points[0] = {(pa + pb) * 0.5f, sep, 0};
        m.count = 1;
        return m;
    }
    const Core &poly = A.count == 1 ? B : A;
    const Core &point = A.count == 1 ? A : B;
    Vec2 c = point.v[0];
    int edge = 0;
    float best = -INFINITY;
    if (poly.count >= 2) {
        for (int i = 0; i < poly.count; ++i) {
            float s = dot(poly.n[std::size_t(i)], c - poly.v[std::size_t(i)]);
            if (s > best) {
                best = s;
                edge = i;
            }
        }
    } else {
        best = 0;
    }
    Vec2 n = poly.count >= 2 ? poly.n[std::size_t(edge)] : Vec2{0, 1};
    m.normal = &poly == &A ? n : -n;
    float sep = best - rs;
    m.points[0] = {c + n * (0.5f * (poly.radius - best - point.radius)), sep, 0};
    m.count = 1;
    return m;
}

Manifold polygonCollide(const Core &A, const Core &B, float margin, float slop) {
    Manifold m;
    int edgeA = 0, edgeB = 0;
    float sepA = maxSeparation(A, B, edgeA), sepB = maxSeparation(B, A, edgeB);
    float rs = A.radius + B.radius;
    if (sepA > rs + margin || sepB > rs + margin) return m;
    bool flip = sepB > sepA + 0.1f * slop;
    const Core &ref = flip ? B : A;
    const Core &inc = flip ? A : B;
    int i1 = flip ? edgeB : edgeA;
    int i2 = (i1 + 1) % ref.count;
    Vec2 n = ref.n[std::size_t(i1)];
    int k = 0;
    float least = INFINITY;
    for (int i = 0; i < inc.count; ++i) {
        float d = dot(n, inc.n[std::size_t(i)]);
        if (d < least) {
            least = d;
            k = i;
        }
    }
    int k2 = (k + 1) % inc.count;
    Vec2 v11 = ref.v[std::size_t(i1)], v12 = ref.v[std::size_t(i2)];
    Vec2 v21 = inc.v[std::size_t(k)], v22 = inc.v[std::size_t(k2)];
    float sepRef = flip ? sepB : sepA;
    if (sepRef > 0.1f * slop) {
        float s, t;
        segmentClosest(v11, v12, v21, v22, s, t);
        bool endA = s == 0 || s == 1, endB = t == 0 || t == 1;
        if (endA && endB) {
            Vec2 p1 = lerp(v11, v12, s), p2 = lerp(v21, v22, t);
            float d = length(p2 - p1);
            if (d > 1e-6f) {
                Vec2 normal = (p2 - p1) / d;
                float sep = d - rs;
                if (sep > margin) return m;
                Vec2 pa = p1 + normal * ref.radius, pb = p2 - normal * inc.radius;
                m.normal = flip ? -normal : normal;
                m.points[0] = {(pa + pb) * 0.5f, sep, std::uint32_t(i1 << 8 | (s == 0 ? 0 : 1) << 4 | (flip ? 1u : 0u))};
                m.count = 1;
                return m;
            }
        }
    }
    Vec2 tangent = normalised(v12 - v11, leftPerp(n));
    float lower = dot(tangent, v11), upper = dot(tangent, v12);
    Vec2 points[2] = {v21, v22};
    int ids[2] = {k, k2};
    float d1 = dot(tangent, v21), d2 = dot(tangent, v22);
    Vec2 clipped[2];
    int clippedIds[2];
    int count = 0;
    if (std::fabs(d1 - d2) < 1e-9f) {
        if (d1 >= lower - slop && d1 <= upper + slop) {
            clipped[0] = v21;
            clipped[1] = v22;
            clippedIds[0] = k;
            clippedIds[1] = k2;
            count = 2;
        }
    } else {
        float u0 = (lower - d1) / (d2 - d1), u1 = (upper - d1) / (d2 - d1);
        float low = std::max(0.0f, std::min(u0, u1)), high = std::min(1.0f, std::max(u0, u1));
        if (low <= high) {
            clipped[0] = lerp(points[0], points[1], low);
            clipped[1] = lerp(points[0], points[1], high);
            clippedIds[0] = low > 0 ? 8 + ids[0] : ids[0];
            clippedIds[1] = high < 1 ? 8 + ids[1] : ids[1];
            count = high - low < 1e-6f ? 1 : 2;
        }
    }
    for (int i = 0; i < count; ++i) {
        Vec2 q = clipped[i];
        float core = dot(q - v11, n);
        float sep = core - rs;
        if (sep > margin) continue;
        Vec2 point = q - n * (0.5f * (inc.radius + core - ref.radius));
        m.points[std::size_t(m.count++)] = {point, sep, std::uint32_t(i1 << 8 | clippedIds[i] << 1 | (flip ? 1 : 0))};
    }
    m.normal = flip ? -n : n;
    return m;
}

struct MassData {
    float mass = 0;
    Vec2 centre;
    float inertia = 0;
};

MassData massOf(const Shape &s, float density) {
    MassData d;
    float r = s.radius();
    if (s.type() == ShapeType::Circle) {
        d.mass = density * kPi * r * r;
        d.centre = s.vertex(0);
        d.inertia = d.mass * (0.5f * r * r + squared(d.centre));
        return d;
    }
    if (s.type() == ShapeType::Segment) {
        d.centre = (s.vertex(0) + s.vertex(1)) * 0.5f;
        return d;
    }
    if (s.type() == ShapeType::Capsule) {
        Vec2 a = s.vertex(0), b = s.vertex(1);
        float l = length(b - a);
        float boxMass = density * 2 * r * l, circleMass = density * kPi * r * r;
        d.mass = boxMass + circleMass;
        d.centre = (a + b) * 0.5f;
        float lc = 4 * r / (3 * kPi), h = 0.5f * l;
        float circleInertia = circleMass * (0.5f * r * r + h * h + 2 * h * lc);
        float boxInertia = boxMass * (4 * r * r + l * l) / 12;
        d.inertia = circleInertia + boxInertia + d.mass * squared(d.centre);
        return d;
    }
    int n = s.count();
    std::array<Vec2, Shape::maxVertices> v{};
    for (int i = 0; i < n; ++i) {
        Vec2 p = s.vertex(i);
        if (r > 0) {
            Vec2 n1 = s.normal((i + n - 1) % n), n2 = s.normal(i);
            p += (n1 + n2) * (r / (1 + dot(n1, n2)));
        }
        v[std::size_t(i)] = p;
    }
    Vec2 origin = v[0];
    float area = 0, inertia = 0;
    Vec2 centre;
    for (int i = 1; i + 1 < n; ++i) {
        Vec2 e1 = v[std::size_t(i)] - origin, e2 = v[std::size_t(i + 1)] - origin;
        float a = 0.5f * cross(e1, e2);
        area += a;
        centre += (e1 + e2) * (a / 3);
        float intx2 = e1.x * e1.x + e2.x * e1.x + e2.x * e2.x, inty2 = e1.y * e1.y + e2.y * e1.y + e2.y * e2.y;
        inertia += (0.25f / 3.0f * cross(e1, e2)) * (intx2 + inty2);
    }
    d.mass = density * area;
    centre = area > 0 ? centre / area : Vec2{};
    d.centre = origin + centre;
    float atCentroid = density * inertia - d.mass * squared(centre);
    d.inertia = atCentroid + d.mass * squared(d.centre);
    return d;
}

}

Shape Shape::circle(float radius, Vec2 centre) {
    if (!(radius > 0)) throw std::invalid_argument("a circle needs a positive radius");
    Shape s;
    s.type_ = ShapeType::Circle;
    s.count_ = 1;
    s.radius_ = radius;
    s.vertices_[0] = centre;
    return s;
}

Shape Shape::capsule(Vec2 a, Vec2 b, float radius) {
    if (!(radius > 0)) throw std::invalid_argument("a capsule needs a positive radius");
    if (squared(b - a) < 1e-10f) return circle(radius, (a + b) * 0.5f);
    Shape s;
    s.type_ = ShapeType::Capsule;
    s.count_ = 2;
    s.radius_ = radius;
    s.vertices_[0] = a;
    s.vertices_[1] = b;
    s.normals_[0] = normalised(rightPerp(b - a));
    s.normals_[1] = -s.normals_[0];
    return s;
}

Shape Shape::segment(Vec2 a, Vec2 b) {
    if (squared(b - a) < 1e-10f) throw std::invalid_argument("a segment needs two different ends");
    Shape s = capsule(a, b, 1);
    s.type_ = ShapeType::Segment;
    s.radius_ = 0;
    return s;
}

Shape Shape::box(Vec2 half, Vec2 centre, float angle, float radius) {
    Rotation q = Rotation::of(angle);
    std::vector<Vec2> p{{-half.x, -half.y}, {half.x, -half.y}, {half.x, half.y}, {-half.x, half.y}};
    for (Vec2 &v : p) v = q.apply(v) + centre;
    return polygon(p, radius);
}

Shape Shape::polygon(const std::vector<Vec2> &points, float radius) {
    if (points.size() < 3) throw std::invalid_argument("a polygon needs at least three points");
    std::vector<Vec2> p = points;
    std::sort(p.begin(), p.end(), [](Vec2 a, Vec2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    p.erase(std::unique(p.begin(), p.end(), [](Vec2 a, Vec2 b) { return squared(a - b) < 1e-10f; }), p.end());
    std::vector<Vec2> hull(2 * p.size());
    std::size_t k = 0;
    for (std::size_t i = 0; i < p.size(); ++i) {
        while (k >= 2 && cross(hull[k - 1] - hull[k - 2], p[i] - hull[k - 2]) <= 1e-9f) --k;
        hull[k++] = p[i];
    }
    for (std::size_t i = p.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross(hull[k - 1] - hull[k - 2], p[i - 1] - hull[k - 2]) <= 1e-9f) --k;
        hull[k++] = p[i - 1];
    }
    hull.resize(k > 0 ? k - 1 : 0);
    if (hull.size() < 3) throw std::invalid_argument("the polygon's points are in a line");
    if (hull.size() > std::size_t(maxVertices)) throw std::invalid_argument("a polygon has at most eight corners");
    Shape s;
    s.type_ = ShapeType::Polygon;
    s.count_ = int(hull.size());
    s.radius_ = std::max(radius, 0.0f);
    for (std::size_t i = 0; i < hull.size(); ++i) {
        s.vertices_[i] = hull[i];
        s.normals_[i] = normalised(rightPerp(hull[(i + 1) % hull.size()] - hull[i]));
    }
    return s;
}

float Shape::area() const {
    MassData d = massOf(*this, 1);
    return d.mass;
}

Vec2 Shape::centroid() const { return massOf(*this, 1).centre; }

float Shape::inertia(float density) const {
    MassData d = massOf(*this, density);
    return d.inertia - d.mass * squared(d.centre);
}

Aabb Shape::bounds(const Transform &t) const {
    Aabb b;
    for (int i = 0; i < count_; ++i) {
        Vec2 p = t.apply(vertices_[std::size_t(i)]);
        b.lower = minimum(b.lower, p);
        b.upper = maximum(b.upper, p);
    }
    b.lower -= Vec2{radius_, radius_};
    b.upper += Vec2{radius_, radius_};
    return b;
}

bool Shape::contains(const Transform &t, Vec2 point) const {
    Vec2 p = t.applyInverse(point);
    if (count_ >= 3) {
        bool inside = true;
        for (int i = 0; i < count_ && inside; ++i) inside = dot(normals_[std::size_t(i)], p - vertices_[std::size_t(i)]) <= 0;
        if (inside) return true;
    }
    float best = INFINITY;
    if (count_ == 1) best = squared(p - vertices_[0]);
    for (int i = 0; i < (count_ == 2 ? 1 : count_) && count_ >= 2; ++i) {
        Vec2 a = vertices_[std::size_t(i)], b = vertices_[std::size_t((i + 1) % count_)];
        float u = std::clamp(dot(p - a, b - a) / std::max(squared(b - a), 1e-12f), 0.0f, 1.0f);
        best = std::min(best, squared(p - lerp(a, b, u)));
    }
    return best <= radius_ * radius_;
}

Manifold collide(const Shape &a, const Transform &ta, const Shape &b, const Transform &tb, float margin) {
    Core A = coreOf(a, ta), B = coreOf(b, tb);
    if (A.count == 1 && B.count == 1) {
        Manifold m;
        Vec2 d = B.v[0] - A.v[0];
        float l = length(d);
        float sep = l - A.radius - B.radius;
        if (sep > margin) return m;
        m.normal = normalised(d);
        Vec2 pa = A.v[0] + m.normal * A.radius, pb = B.v[0] - m.normal * B.radius;
        m.points[0] = {(pa + pb) * 0.5f, sep, 0};
        m.count = 1;
        return m;
    }
    if (A.count == 1 || B.count == 1) return roundCollide(A, B, margin);
    return polygonCollide(A, B, margin, 0.005f);
}

Distance distance(const Shape &a, const Transform &ta, const Shape &b, const Transform &tb) {
    Core A = coreOf(a, ta), B = coreOf(b, tb);
    GjkResult g = gjk(A, B);
    Distance d;
    if (g.overlap || g.distance < 1e-9f) {
        Manifold m = collide(a, ta, b, tb, INFINITY);
        d.normal = m.normal;
        d.distance = m.count > 0 ? std::min(m.points[0].separation, m.count > 1 ? m.points[1].separation : INFINITY) : 0;
        d.pointA = d.pointB = m.count > 0 ? m.points[0].point : g.pointA;
        return d;
    }
    d.normal = (g.pointB - g.pointA) / g.distance;
    d.distance = g.distance - A.radius - B.radius;
    d.pointA = g.pointA + d.normal * A.radius;
    d.pointB = g.pointB - d.normal * B.radius;
    return d;
}

std::optional<CastHit> cast(const Shape &a, const Transform &ta, Vec2 translation, const Shape &b, const Transform &tb) {
    Core B = coreOf(b, tb);
    float t = 0;
    float target = kTolerance;
    for (int iteration = 0; iteration < 40; ++iteration) {
        Transform at{ta.position + translation * t, ta.rotation};
        Core A = coreOf(a, at);
        GjkResult g = gjk(A, B);
        if (g.overlap || g.distance < 1e-9f) {
            if (iteration == 0) {
                Manifold m = collide(a, ta, b, tb, INFINITY);
                return CastHit{0, m.count > 0 ? m.points[0].point : g.pointA, m.count > 0 ? -m.normal : -normalised(translation)};
            }
            return CastHit{t, g.pointA, -normalised(translation)};
        }
        Vec2 n = (g.pointB - g.pointA) / g.distance;
        float gap = g.distance - A.radius - B.radius;
        if (gap <= target) {
            if (iteration == 0 && gap <= 0) return CastHit{0, g.pointA + n * A.radius, -n};
            return CastHit{t, g.pointA + n * A.radius, -n};
        }
        float closing = dot(translation, n);
        if (closing <= 1e-12f) return std::nullopt;
        t += (gap - 0.5f * target) / closing;
        if (t >= 1) return std::nullopt;
    }
    return std::nullopt;
}




World::World(WorldSettings settings) : settings_(settings) {}

World::Body &World::data(BodyId id) {
    if (!valid(id)) throw std::invalid_argument("the body does not exist");
    return bodies_[id.index];
}
const World::Body &World::data(BodyId id) const {
    if (!valid(id)) throw std::invalid_argument("the body does not exist");
    return bodies_[id.index];
}
World::Joint &World::data(JointId id) {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    return joints_[id.index];
}
const World::Joint &World::data(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    return joints_[id.index];
}
bool World::valid(BodyId id) const { return id.index < bodies_.size() && bodies_[id.index].alive && bodies_[id.index].generation == id.generation; }
bool World::valid(JointId id) const { return id.index < joints_.size() && joints_[id.index].alive && joints_[id.index].generation == id.generation; }
BodyId World::idOf(std::uint32_t index) const { return {index, bodies_[index].generation}; }
JointId World::jointIdOf(std::uint32_t index) const { return {index, joints_[index].generation}; }

void World::updateMass(Body &b) {
    b.mass = b.invMass = b.inertia = b.invInertia = 0;
    b.localCentre = {};
    float total = 0, inertia = 0;
    Vec2 centre;
    for (const Shape &s : b.shapes) {
        MassData d = massOf(s, b.density);
        total += d.mass;
        centre += d.centre * d.mass;
        inertia += d.inertia;
    }
    b.extent = 0;
    if (b.type == BodyType::Dynamic && total > 0) {
        b.mass = total;
        b.invMass = 1 / total;
        b.localCentre = centre / total;
        b.inertia = inertia - total * squared(b.localCentre);
        if (b.fixedRotation || b.inertia <= 0) {
            b.inertia = 0;
            b.invInertia = 0;
        } else {
            b.invInertia = 1 / b.inertia;
        }
    } else if (b.type == BodyType::Dynamic) {
        b.mass = 1;
        b.invMass = 1;
    }
    for (const Shape &s : b.shapes)
        for (int i = 0; i < s.count(); ++i) b.extent = std::max(b.extent, length(s.vertex(i) - b.localCentre) + s.radius());
    b.centre = b.xf.apply(b.localCentre);
}

void World::synchronise(Body &b) {
    b.xf.rotation = Rotation::of(b.angle);
    b.xf.position = b.centre - b.xf.rotation.apply(b.localCentre);
}

BodyId World::createBody(const BodySettings &s) {
    if (s.shapes.empty()) throw std::invalid_argument("a body needs at least one shape");
    if (s.type == BodyType::Dynamic)
        for (const Shape &shape : s.shapes)
            if (!shape.solid()) throw std::invalid_argument("a segment can only be part of a static or kinematic body");
    std::uint32_t index;
    if (!freeBodies_.empty()) {
        index = freeBodies_.back();
        freeBodies_.pop_back();
    } else {
        index = std::uint32_t(bodies_.size());
        bodies_.emplace_back();
    }
    Body &b = bodies_[index];
    std::uint32_t generation = b.generation + 1;
    b = Body{};
    b.alive = true;
    b.generation = generation;
    b.type = s.type;
    b.shapes = s.shapes;
    b.angle = s.angle;
    b.xf = {s.position, Rotation::of(s.angle)};
    b.density = s.density;
    b.friction = s.friction;
    b.restitution = s.restitution;
    b.rolling = s.rollingResistance;
    b.linearDamping = s.linearDamping;
    b.angularDamping = s.angularDamping;
    b.gravityScale = s.gravityScale;
    b.fixedRotation = s.fixedRotation;
    b.bullet = s.bullet;
    b.sensor = s.sensor;
    b.allowSleep = s.allowSleep;
    b.awake = s.type == BodyType::Static ? false : s.awake;
    b.layer = s.layer;
    b.mask = s.mask;
    b.user = s.user;
    updateMass(b);
    if (b.type != BodyType::Static) {
        b.v = s.linearVelocity;
        b.w = b.type == BodyType::Dynamic && b.fixedRotation ? 0 : s.angularVelocity;
    }
    ++bodyCount_;
    return {index, generation};
}

void World::destroyBody(BodyId id) {
    data(id);
    for (std::uint32_t j = 0; j < joints_.size(); ++j)
        if (joints_[j].alive && (joints_[j].a == id.index || joints_[j].b == id.index)) destroyJoint(jointIdOf(j));
    for (const Pair &p : pairs_)
        if (p.a == id.index || p.b == id.index) {
            if (p.a != id.index) wake(p.a);
            if (p.b != id.index) wake(p.b);
        }
    std::erase_if(pairs_, [&](const Pair &p) { return p.a == id.index || p.b == id.index; });
    bodies_[id.index].alive = false;
    bodies_[id.index].shapes.clear();
    freeBodies_.push_back(id.index);
    --bodyCount_;
}

BodyType World::type(BodyId id) const { return data(id).type; }
Vec2 World::position(BodyId id) const { return data(id).xf.position; }
float World::angle(BodyId id) const { return data(id).angle; }
Transform World::transform(BodyId id) const { return data(id).xf; }
Vec2 World::centreOfMass(BodyId id) const { return data(id).centre; }
Vec2 World::linearVelocity(BodyId id) const { return data(id).v; }
float World::angularVelocity(BodyId id) const { return data(id).w; }
Vec2 World::velocityAt(BodyId id, Vec2 point) const {
    const Body &b = data(id);
    return b.v + cross(b.w, point - b.centre);
}
float World::mass(BodyId id) const { return data(id).type == BodyType::Dynamic ? data(id).mass : 0.0f; }
float World::inertia(BodyId id) const { return data(id).inertia; }
bool World::awake(BodyId id) const { return data(id).awake; }
const std::vector<Shape> &World::shapes(BodyId id) const { return data(id).shapes; }
float World::friction(BodyId id) const { return data(id).friction; }
std::uint64_t World::user(BodyId id) const { return data(id).user; }
Aabb World::bounds(BodyId id) const {
    const Body &b = data(id);
    Aabb r;
    for (const Shape &s : b.shapes) {
        Aabb a = s.bounds(b.xf);
        r.lower = minimum(r.lower, a.lower);
        r.upper = maximum(r.upper, a.upper);
    }
    return r;
}

void World::wake(std::uint32_t index) {
    Body &b = bodies_[index];
    if (!b.alive || b.type == BodyType::Static) return;
    b.awake = true;
    b.sleepTime = 0;
}

void World::setTransform(BodyId id, Vec2 position, float angle) {
    Body &b = data(id);
    b.angle = angle;
    b.xf = {position, Rotation::of(angle)};
    b.centre = b.xf.apply(b.localCentre);
    wake(id.index);
}
void World::setLinearVelocity(BodyId id, Vec2 v) {
    Body &b = data(id);
    if (b.type == BodyType::Static) return;
    b.v = v;
    if (squared(v) > 0) wake(id.index);
}
void World::setAngularVelocity(BodyId id, float w) {
    Body &b = data(id);
    if (b.type == BodyType::Static || (b.type == BodyType::Dynamic && b.fixedRotation)) return;
    b.w = w;
    if (w != 0) wake(id.index);
}
void World::setAwake(BodyId id, bool awake) {
    Body &b = data(id);
    if (awake)
        wake(id.index);
    else if (b.type != BodyType::Static) {
        b.awake = false;
        b.v = {};
        b.w = 0;
    }
}
void World::setGravityScale(BodyId id, float scale) { data(id).gravityScale = scale; }
void World::applyForce(BodyId id, Vec2 f) {
    Body &b = data(id);
    if (b.type != BodyType::Dynamic) return;
    b.force += f;
    wake(id.index);
}
void World::applyForceAt(BodyId id, Vec2 f, Vec2 point) {
    Body &b = data(id);
    if (b.type != BodyType::Dynamic) return;
    b.force += f;
    b.torque += cross(point - b.centre, f);
    wake(id.index);
}
void World::applyTorque(BodyId id, float t) {
    Body &b = data(id);
    if (b.type != BodyType::Dynamic) return;
    b.torque += t;
    wake(id.index);
}
void World::applyImpulse(BodyId id, Vec2 impulse) {
    Body &b = data(id);
    if (b.type != BodyType::Dynamic) return;
    b.v += impulse * b.invMass;
    wake(id.index);
}
void World::applyImpulseAt(BodyId id, Vec2 impulse, Vec2 point) {
    Body &b = data(id);
    if (b.type != BodyType::Dynamic) return;
    b.v += impulse * b.invMass;
    b.w += b.invInertia * cross(point - b.centre, impulse);
    wake(id.index);
}
void World::applyAngularImpulse(BodyId id, float impulse) {
    Body &b = data(id);
    if (b.type != BodyType::Dynamic) return;
    b.w += b.invInertia * impulse;
    wake(id.index);
}
void World::moveKinematic(BodyId id, Vec2 position, float angle, float seconds) {
    Body &b = data(id);
    if (b.type != BodyType::Kinematic || !(seconds > 0)) return;
    Vec2 centre = Transform{position, Rotation::of(angle)}.apply(b.localCentre);
    b.v = (centre - b.centre) / seconds;
    b.w = (angle - b.angle) / seconds;
    wake(id.index);
}

JointId World::addJoint(Joint j) {
    if (!valid(BodyId{j.a, bodies_[j.a].generation}) || !valid(BodyId{j.b, bodies_[j.b].generation})) throw std::invalid_argument("a joint needs two bodies");
    std::uint32_t index;
    if (!freeJoints_.empty()) {
        index = freeJoints_.back();
        freeJoints_.pop_back();
    } else {
        index = std::uint32_t(joints_.size());
        joints_.emplace_back();
    }
    std::uint32_t generation = joints_[index].generation + 1;
    j.alive = true;
    j.generation = generation;
    joints_[index] = j;
    wake(j.a);
    wake(j.b);
    if (!j.collideConnected) std::erase_if(pairs_, [&](const Pair &p) { return (p.a == j.a && p.b == j.b) || (p.a == j.b && p.b == j.a); });
    return {index, generation};
}

JointId World::createJoint(const RevoluteJointSettings &s) {
    const Body &a = data(s.a), &b = data(s.b);
    Joint j;
    j.type = JointType::Revolute;
    j.a = s.a.index;
    j.b = s.b.index;
    j.collideConnected = s.collideConnected;
    j.localA = a.xf.applyInverse(s.anchor);
    j.localB = b.xf.applyInverse(s.anchor);
    j.referenceAngle = b.angle - a.angle;
    j.limit = s.limit;
    j.lower = std::min(s.lower, s.upper);
    j.upper = std::max(s.lower, s.upper);
    j.motor = s.motor;
    j.motorSpeed = s.motorSpeed;
    j.maxMotor = s.maxMotorTorque;
    j.spring = s.spring;
    j.frequency = s.frequency;
    j.damping = s.dampingRatio;
    j.target = s.targetAngle;
    return addJoint(j);
}

JointId World::createJoint(const PrismaticJointSettings &s) {
    const Body &a = data(s.a), &b = data(s.b);
    Joint j;
    j.type = JointType::Prismatic;
    j.a = s.a.index;
    j.b = s.b.index;
    j.collideConnected = s.collideConnected;
    j.localA = a.xf.applyInverse(s.anchor);
    j.localB = b.xf.applyInverse(s.anchor);
    j.localAxis = a.xf.rotation.applyInverse(normalised(s.axis, {1, 0}));
    j.referenceAngle = b.angle - a.angle;
    j.limit = s.limit;
    j.lower = std::min(s.lower, s.upper);
    j.upper = std::max(s.lower, s.upper);
    j.motor = s.motor;
    j.motorSpeed = s.motorSpeed;
    j.maxMotor = s.maxMotorForce;
    j.spring = s.spring;
    j.frequency = s.frequency;
    j.damping = s.dampingRatio;
    j.target = s.targetTranslation;
    return addJoint(j);
}

JointId World::createJoint(const WeldJointSettings &s) {
    const Body &a = data(s.a), &b = data(s.b);
    Joint j;
    j.type = JointType::Weld;
    j.a = s.a.index;
    j.b = s.b.index;
    j.collideConnected = s.collideConnected;
    j.localA = a.xf.applyInverse(s.anchor);
    j.localB = b.xf.applyInverse(s.anchor);
    j.referenceAngle = b.angle - a.angle;
    j.linearFrequency = s.linearFrequency;
    j.angularFrequency = s.angularFrequency;
    j.damping = s.dampingRatio;
    return addJoint(j);
}

JointId World::createJoint(const DistanceJointSettings &s) {
    const Body &a = data(s.a), &b = data(s.b);
    Joint j;
    j.type = JointType::Distance;
    j.a = s.a.index;
    j.b = s.b.index;
    j.collideConnected = s.collideConnected;
    j.localA = a.xf.applyInverse(s.anchorA);
    j.localB = b.xf.applyInverse(s.anchorB);
    float current = length(s.anchorB - s.anchorA);
    j.length = s.length >= 0 ? s.length : current;
    j.minLength = std::max(0.0f, std::min(s.minLength, s.maxLength));
    j.maxLength = std::max(s.minLength, s.maxLength);
    j.limit = s.minLength > 0 || s.maxLength < INFINITY;
    j.spring = s.spring;
    j.frequency = s.frequency;
    j.damping = s.dampingRatio;
    return addJoint(j);
}

JointId World::createJoint(const MouseJointSettings &s) {
    const Body &body = data(s.body);
    Vec2 localB = body.xf.applyInverse(s.target);
    float bodyMass = body.mass;
    std::uint32_t ground = 0xffffffffu;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i)
        if (bodies_[i].alive && bodies_[i].type == BodyType::Static) {
            ground = i;
            break;
        }
    if (ground == 0xffffffffu) {
        BodySettings anchor;
        anchor.type = BodyType::Static;
        anchor.shapes = {Shape::circle(0.01f)};
        anchor.mask = 0;
        anchor.layer = 0;
        anchor.sensor = true;
        ground = createBody(anchor).index;
    }
    Joint j;
    j.type = JointType::Mouse;
    j.a = ground;
    j.b = s.body.index;
    j.collideConnected = true;
    j.localB = localB;
    j.mouseTarget = s.target;
    j.frequency = s.frequency;
    j.damping = s.dampingRatio;
    j.maxForce = s.maxForce > 0 ? s.maxForce : 1000 * bodyMass * 10;
    return addJoint(j);
}

void World::destroyJoint(JointId id) {
    Joint &j = data(id);
    wake(j.a);
    wake(j.b);
    j.alive = false;
    freeJoints_.push_back(id.index);
}

JointType World::jointType(JointId id) const { return data(id).type; }

float World::jointAngle(JointId id) const {
    const Joint &j = data(id);
    return bodies_[j.b].angle - bodies_[j.a].angle - j.referenceAngle;
}

float World::jointTranslation(JointId id) const {
    const Joint &j = data(id);
    const Body &a = bodies_[j.a], &b = bodies_[j.b];
    Vec2 d = b.xf.apply(j.localB) - a.xf.apply(j.localA);
    return dot(d, a.xf.rotation.apply(j.localAxis));
}

float World::jointLength(JointId id) const {
    const Joint &j = data(id);
    return length(bodies_[j.b].xf.apply(j.localB) - bodies_[j.a].xf.apply(j.localA));
}

Vec2 World::jointForce(JointId id) const {
    const Joint &j = data(id);
    if (!(j.lastH > 0)) return {};
    Vec2 axial = j.axis * (j.axialImpulse + j.springImpulse + j.motorImpulse + j.lowerImpulse - j.upperImpulse);
    if (j.type == JointType::Revolute) axial = {};
    return (j.linearImpulse + axial) / j.lastH;
}

float World::jointTorque(JointId id) const {
    const Joint &j = data(id);
    if (!(j.lastH > 0)) return 0;
    float extra = j.type == JointType::Revolute ? j.springImpulse + j.motorImpulse + j.lowerImpulse - j.upperImpulse : 0.0f;
    return (j.angularImpulse + extra) / j.lastH;
}

void World::setMotor(JointId id, bool enabled, float speed, float maxEffort) {
    Joint &j = data(id);
    j.motor = enabled;
    j.motorSpeed = speed;
    j.maxMotor = maxEffort;
    wake(j.a);
    wake(j.b);
}

void World::setLimits(JointId id, bool enabled, float lower, float upper) {
    Joint &j = data(id);
    j.limit = enabled;
    j.lower = std::min(lower, upper);
    j.upper = std::max(lower, upper);
    if (j.type == JointType::Distance) {
        j.minLength = j.lower;
        j.maxLength = j.upper;
    }
    wake(j.a);
    wake(j.b);
}

void World::setMouseTarget(JointId id, Vec2 target) {
    Joint &j = data(id);
    j.mouseTarget = target;
    wake(j.b);
}

void World::setBreakLimits(JointId id, float maxForce, float maxTorque) {
    Joint &j = data(id);
    j.breakForce = maxForce > 0 ? maxForce : INFINITY;
    j.breakTorque = maxTorque > 0 ? maxTorque : INFINITY;
    wake(j.a);
    wake(j.b);
}

bool World::shouldCollide(std::uint32_t ia, std::uint32_t ib) const {
    const Body &a = bodies_[ia], &b = bodies_[ib];
    if ((a.layer & b.mask) == 0 || (b.layer & a.mask) == 0) return false;
    if (a.type != BodyType::Dynamic && b.type != BodyType::Dynamic && !a.sensor && !b.sensor) return false;
    if (a.type == BodyType::Static && b.type == BodyType::Static) return false;
    for (const Joint &j : joints_)
        if (j.alive && !j.collideConnected && ((j.a == ia && j.b == ib) || (j.a == ib && j.b == ia))) return false;
    return true;
}

template <class Visit> void World::query(const Aabb &region, Visit &&visit) const {
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body &b = bodies_[i];
        if (!b.alive) continue;
        for (std::size_t s = 0; s < b.shapes.size(); ++s)
            if (b.shapes[s].bounds(b.xf).overlaps(region))
                if (!visit(i, int(s))) return;
    }
}

void World::findPairs() {
    proxies_.clear();
    float dt = settings_.timeStep;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body &b = bodies_[i];
        if (!b.alive) continue;
        float reach = settings_.speculativeDistance + std::min((length(b.v) + std::fabs(b.w) * b.extent) * dt, 4 * settings_.speculativeDistance + 0.1f);
        for (std::size_t s = 0; s < b.shapes.size(); ++s) {
            Aabb box = b.shapes[s].bounds(b.xf);
            box.lower -= Vec2{reach, reach};
            box.upper += Vec2{reach, reach};
            proxies_.push_back({box, i, int(s)});
        }
    }
    std::vector<std::uint32_t> order(proxies_.size());
    for (std::uint32_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](std::uint32_t x, std::uint32_t y) {
        if (proxies_[x].fat.lower.x != proxies_[y].fat.lower.x) return proxies_[x].fat.lower.x < proxies_[y].fat.lower.x;
        return x < y;
    });
    std::vector<Pair> found;
    for (std::size_t m = 0; m < order.size(); ++m) {
        const Proxy &p = proxies_[order[m]];
        for (std::size_t k = m + 1; k < order.size(); ++k) {
            const Proxy &q = proxies_[order[k]];
            if (q.fat.lower.x > p.fat.upper.x) break;
            if (p.body == q.body || !p.fat.overlaps(q.fat)) continue;
            if (!shouldCollide(p.body, q.body)) continue;
            Pair pair;
            bool swap = p.body > q.body;
            pair.a = swap ? q.body : p.body;
            pair.b = swap ? p.body : q.body;
            pair.sa = swap ? q.shape : p.shape;
            pair.sb = swap ? p.shape : q.shape;
            found.push_back(pair);
        }
    }
    std::sort(found.begin(), found.end(), [](const Pair &x, const Pair &y) { return x.key() < y.key(); });
    std::vector<Pair> merged;
    merged.reserve(found.size());
    std::size_t old = 0;
    for (Pair &p : found) {
        while (old < pairs_.size() && pairs_[old].key() < p.key()) {
            const Pair &gone = pairs_[old];
            if (gone.sensor && gone.inside) sensorEvents_.push_back({bodies_[gone.a].sensor ? idOf(gone.a) : idOf(gone.b), bodies_[gone.a].sensor ? idOf(gone.b) : idOf(gone.a), false});
            ++old;
        }
        if (old < pairs_.size() && pairs_[old].key() == p.key())
            merged.push_back(pairs_[old++]);
        else
            merged.push_back(p);
    }
    for (; old < pairs_.size(); ++old) {
        const Pair &gone = pairs_[old];
        if (gone.sensor && gone.inside && bodies_[gone.a].alive && bodies_[gone.b].alive)
            sensorEvents_.push_back({bodies_[gone.a].sensor ? idOf(gone.a) : idOf(gone.b), bodies_[gone.a].sensor ? idOf(gone.b) : idOf(gone.a), false});
    }
    pairs_ = std::move(merged);
}

void World::updateContacts() {
    float dt = settings_.timeStep;
    for (Pair &p : pairs_) {
        Body &a = bodies_[p.a], &b = bodies_[p.b];
        const Shape &sa = a.shapes[std::size_t(p.sa)], &sb = b.shapes[std::size_t(p.sb)];
        p.sensor = a.sensor || b.sensor;
        if (p.sensor) {
            Manifold m = collide(sa, a.xf, sb, b.xf, 0);
            bool inside = m.count > 0 && std::min(m.points[0].separation, m.count > 1 ? m.points[1].separation : INFINITY) < 0;
            if (inside != p.inside) sensorEvents_.push_back({a.sensor ? idOf(p.a) : idOf(p.b), a.sensor ? idOf(p.b) : idOf(p.a), inside});
            p.inside = inside;
            p.count = 0;
            p.touching = false;
            continue;
        }
        if (!a.awake && !b.awake) continue;
        float closing = length(a.v - b.v) + std::fabs(a.w) * a.extent + std::fabs(b.w) * b.extent;
        float margin = settings_.speculativeDistance + std::min(closing * dt, 4 * settings_.speculativeDistance + 0.1f);
        Manifold m = collide(sa, a.xf, sb, b.xf, margin);
        bool was = p.touching;
        std::array<Pair::Point, 2> previous = p.points;
        int previousCount = p.count;
        p.count = m.count;
        p.normal = m.normal;
        p.friction = std::sqrt(a.friction * b.friction);
        p.restitution = std::max(a.restitution, b.restitution);
        p.rolling = std::max(a.rolling, b.rolling);
        float least = INFINITY;
        for (int k = 0; k < m.count; ++k) {
            const ContactPoint &c = m.points[std::size_t(k)];
            Pair::Point np;
            np.point = c.point;
            np.anchorA = c.point - a.centre;
            np.anchorB = c.point - b.centre;
            np.separation = c.separation;
            np.baseSeparation = c.separation - dot(np.anchorB - np.anchorA, m.normal);
            np.id = c.id;
            for (int o = 0; o < previousCount; ++o)
                if (previous[std::size_t(o)].id == c.id) {
                    np.normalImpulse = previous[std::size_t(o)].normalImpulse;
                    np.tangentImpulse = previous[std::size_t(o)].tangentImpulse;
                }
            p.points[std::size_t(k)] = np;
            least = std::min(least, c.separation);
        }
        p.touching = m.count > 0 && least < settings_.linearSlop;
        if (p.touching && !was) {
            Vec2 at = m.points[0].point;
            float approach = -dot((b.v + cross(b.w, at - b.centre)) - (a.v + cross(a.w, at - a.centre)), m.normal);
            begins_.push_back({idOf(p.a), idOf(p.b), at, m.normal, approach});
        }
        if (p.count > 0) {
            if (a.awake && !b.awake && b.type != BodyType::Static) wake(p.b);
            if (b.awake && !a.awake && a.type != BodyType::Static) wake(p.a);
        }
    }
    for (const Joint &j : joints_) {
        if (!j.alive) continue;
        if (bodies_[j.a].awake && !bodies_[j.b].awake) wake(j.b);
        if (bodies_[j.b].awake && !bodies_[j.a].awake) wake(j.a);
    }
}

void World::prepareJoint(Joint &j, float h) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    j.rA = a.xf.rotation.apply(j.localA - a.localCentre);
    j.rB = b.xf.rotation.apply(j.localB - b.localCentre);
    j.deltaCentre = b.centre - a.centre;
    j.deltaAngle = relativeAngle(a.xf.rotation, b.xf.rotation) - j.referenceAngle;
    j.deltaAngle = std::remainder(j.deltaAngle, 2 * kPi);
    j.axis = a.xf.rotation.apply(j.localAxis);
    float mA = a.invMass, mB = b.invMass, iA = a.invInertia, iB = b.invInertia;
    j.linearSoft = soften(settings_.jointHertz, settings_.jointDampingRatio, h);
    j.angularSoft = j.linearSoft;
    if (j.type == JointType::Weld) {
        if (j.linearFrequency > 0) j.linearSoft = soften(j.linearFrequency, j.damping, h);
        if (j.angularFrequency > 0) j.angularSoft = soften(j.angularFrequency, j.damping, h);
    }
    j.springSoft = soften(j.frequency, j.damping, h);
    if (j.type == JointType::Revolute) {
        float k = iA + iB;
        j.axialMass = k > 0 ? 1 / k : 0;
    } else if (j.type == JointType::Prismatic) {
        Vec2 d = j.deltaCentre + j.rB - j.rA;
        float a1 = cross(d + j.rA, j.axis), a2 = cross(j.rB, j.axis);
        float k = mA + mB + iA * a1 * a1 + iB * a2 * a2;
        j.axialMass = k > 0 ? 1 / k : 0;
    } else if (j.type == JointType::Distance) {
        Vec2 d = j.deltaCentre + j.rB - j.rA;
        j.axis = normalised(d, {1, 0});
        float crA = cross(j.rA, j.axis), crB = cross(j.rB, j.axis);
        float k = mA + mB + iA * crA * crA + iB * crB * crB;
        j.axialMass = k > 0 ? 1 / k : 0;
        if (!j.limit) {
            j.lowerImpulse = 0;
            j.upperImpulse = 0;
        }
    } else if (j.type == JointType::Mouse) {
        j.rA = j.mouseTarget;
    }
    if (!j.motor) j.motorImpulse = 0;
    if (!j.spring) j.springImpulse = 0;
    if (!j.limit && j.type != JointType::Distance) {
        j.lowerImpulse = 0;
        j.upperImpulse = 0;
    }
    j.lastH = h;
}

void World::warmJoint(Joint &j) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    Vec2 rA = Rotation::of(a.dq).apply(j.rA), rB = Rotation::of(b.dq).apply(j.rB);
    Vec2 linear = j.linearImpulse;
    float angular = j.angularImpulse;
    if (j.type == JointType::Revolute) angular += j.springImpulse + j.motorImpulse + j.lowerImpulse - j.upperImpulse;
    if (j.type == JointType::Prismatic || j.type == JointType::Distance) {
        Vec2 axis = j.type == JointType::Prismatic ? Rotation::of(a.dq).apply(j.axis) : j.axis;
        linear += axis * (j.axialImpulse + j.springImpulse + j.motorImpulse + j.lowerImpulse - j.upperImpulse);
    }
    if (j.type == JointType::Mouse) {
        b.v += linear * b.invMass;
        b.w += b.invInertia * (cross(rB, linear) + angular);
        return;
    }
    Vec2 armA = rA;
    if (j.type == JointType::Prismatic) armA = rA + (j.deltaCentre + b.dp - a.dp) + rB - rA;
    a.v -= linear * a.invMass;
    a.w -= a.invInertia * (cross(armA, linear) + angular);
    b.v += linear * b.invMass;
    b.w += b.invInertia * (cross(rB, linear) + angular);
}

void World::solveJoint(Joint &j, float h, bool useBias) {
    Body &a = bodies_[j.a], &b = bodies_[j.b];
    float mA = a.invMass, mB = b.invMass, iA = a.invInertia, iB = b.invInertia;
    Rotation qA = Rotation::of(a.dq), qB = Rotation::of(b.dq);
    Vec2 rA = qA.apply(j.rA), rB = qB.apply(j.rB);
    Vec2 separation = j.deltaCentre + (b.dp - a.dp) + rB - rA;
    float angle = j.deltaAngle + b.dq - a.dq;
    auto applyLinear = [&](Vec2 impulse, Vec2 armA, Vec2 armB) {
        a.v -= impulse * mA;
        a.w -= iA * cross(armA, impulse);
        b.v += impulse * mB;
        b.w += iB * cross(armB, impulse);
    };
    auto applyAngular = [&](float impulse) {
        a.w -= iA * impulse;
        b.w += iB * impulse;
    };
    auto pointSolve = [&](const Soft &soft) {
        Vec2 dv = (b.v + cross(b.w, rB)) - (a.v + cross(a.w, rA));
        Vec2 bias;
        float massScale = 1, impulseScale = 0;
        if (useBias) {
            bias = separation * soft.biasRate;
            massScale = soft.massScale;
            impulseScale = soft.impulseScale;
        }
        Mat22 k{{mA + mB + rA.y * rA.y * iA + rB.y * rB.y * iB, -rA.y * rA.x * iA - rB.y * rB.x * iB},
                {-rA.y * rA.x * iA - rB.y * rB.x * iB, mA + mB + rA.x * rA.x * iA + rB.x * rB.x * iB}};
        Vec2 b0 = k.solve(dv + bias);
        Vec2 impulse = {-massScale * b0.x - impulseScale * j.linearImpulse.x, -massScale * b0.y - impulseScale * j.linearImpulse.y};
        j.linearImpulse += impulse;
        applyLinear(impulse, rA, rB);
    };
    auto angularSolve = [&](const Soft &soft) {
        float k = iA + iB;
        if (k <= 0) return;
        float bias = 0, massScale = 1, impulseScale = 0;
        if (useBias) {
            bias = angle * soft.biasRate;
            massScale = soft.massScale;
            impulseScale = soft.impulseScale;
        }
        float impulse = -massScale * (b.w - a.w + bias) / k - impulseScale * j.angularImpulse;
        j.angularImpulse += impulse;
        applyAngular(impulse);
    };
    auto limitBias = [&](float c, float &massScale, float &impulseScale) {
        massScale = 1;
        impulseScale = 0;
        if (c > 0) return c / h;
        if (useBias) {
            massScale = j.linearSoft.massScale;
            impulseScale = j.linearSoft.impulseScale;
            return c * j.linearSoft.biasRate;
        }
        return 0.0f;
    };

    switch (j.type) {
    case JointType::Revolute: {
        float k = j.axialMass;
        if (j.spring && j.frequency > 0 && k > 0) {
            float c = angle - j.target;
            float impulse = -j.springSoft.massScale * k * (b.w - a.w + c * j.springSoft.biasRate) - j.springSoft.impulseScale * j.springImpulse;
            j.springImpulse += impulse;
            applyAngular(impulse);
        }
        if (j.motor && k > 0) {
            float old = j.motorImpulse;
            j.motorImpulse = std::clamp(old - k * (b.w - a.w - j.motorSpeed), -j.maxMotor * h, j.maxMotor * h);
            applyAngular(j.motorImpulse - old);
        }
        if (j.limit && k > 0) {
            float ms, is;
            float bias = limitBias(angle - j.lower, ms, is);
            float impulse = -ms * k * (b.w - a.w + bias) - is * j.lowerImpulse;
            float total = std::max(j.lowerImpulse + impulse, 0.0f);
            applyAngular(total - j.lowerImpulse);
            j.lowerImpulse = total;
            bias = limitBias(j.upper - angle, ms, is);
            impulse = -ms * k * (a.w - b.w + bias) - is * j.upperImpulse;
            total = std::max(j.upperImpulse + impulse, 0.0f);
            applyAngular(j.upperImpulse - total);
            j.upperImpulse = total;
        }
        pointSolve(j.linearSoft);
        break;
    }
    case JointType::Prismatic: {
        Vec2 axis = qA.apply(j.axis);
        float translation = dot(axis, separation);
        Vec2 armA = rA + separation;
        float a1 = cross(armA, axis), a2 = cross(rB, axis);
        float k = mA + mB + iA * a1 * a1 + iB * a2 * a2;
        float axialMass = k > 0 ? 1 / k : 0;
        auto axialVelocity = [&] { return dot(axis, b.v - a.v) + a2 * b.w - a1 * a.w; };
        auto applyAxial = [&](float impulse) {
            Vec2 p = axis * impulse;
            a.v -= p * mA;
            a.w -= iA * impulse * a1;
            b.v += p * mB;
            b.w += iB * impulse * a2;
        };
        if (j.spring && j.frequency > 0) {
            float c = translation - j.target;
            float impulse = -j.springSoft.massScale * axialMass * (axialVelocity() + c * j.springSoft.biasRate) - j.springSoft.impulseScale * j.springImpulse;
            j.springImpulse += impulse;
            applyAxial(impulse);
        }
        if (j.motor) {
            float old = j.motorImpulse;
            j.motorImpulse = std::clamp(old - axialMass * (axialVelocity() - j.motorSpeed), -j.maxMotor * h, j.maxMotor * h);
            applyAxial(j.motorImpulse - old);
        }
        if (j.limit) {
            float ms, is;
            float bias = limitBias(translation - j.lower, ms, is);
            float impulse = -ms * axialMass * (axialVelocity() + bias) - is * j.lowerImpulse;
            float total = std::max(j.lowerImpulse + impulse, 0.0f);
            applyAxial(total - j.lowerImpulse);
            j.lowerImpulse = total;
            bias = limitBias(j.upper - translation, ms, is);
            impulse = -ms * axialMass * (-axialVelocity() + bias) - is * j.upperImpulse;
            total = std::max(j.upperImpulse + impulse, 0.0f);
            applyAxial(j.upperImpulse - total);
            j.upperImpulse = total;
        }
        {
            Vec2 perp = leftPerp(axis);
            float s1 = cross(armA, perp), s2 = cross(rB, perp);
            float kp = mA + mB + iA * s1 * s1 + iB * s2 * s2;
            float ka = iA + iB;
            float kpa = iA * s1 + iB * s2;
            Mat22 K{{kp, kpa}, {kpa, ka > 0 ? ka : 1}};
            Vec2 cdot{dot(perp, b.v - a.v) + s2 * b.w - s1 * a.w, b.w - a.w};
            Vec2 bias;
            float massScale = 1, impulseScale = 0;
            if (useBias) {
                bias = Vec2{dot(perp, separation), angle} * j.linearSoft.biasRate;
                massScale = j.linearSoft.massScale;
                impulseScale = j.linearSoft.impulseScale;
            }
            Vec2 solved = K.solve(cdot + bias);
            Vec2 old{dot(j.linearImpulse, perp), j.angularImpulse};
            Vec2 impulse{-massScale * solved.x - impulseScale * old.x, -massScale * solved.y - impulseScale * old.y};
            if (ka <= 0) impulse.y = 0;
            j.linearImpulse += perp * impulse.x;
            j.angularImpulse += impulse.y;
            Vec2 p = perp * impulse.x;
            a.v -= p * mA;
            a.w -= iA * (impulse.x * s1 + impulse.y);
            b.v += p * mB;
            b.w += iB * (impulse.x * s2 + impulse.y);
        }
        break;
    }
    case JointType::Weld:
        angularSolve(j.angularSoft);
        pointSolve(j.linearSoft);
        break;
    case JointType::Distance: {
        Vec2 axis = normalised(separation, j.axis);
        float current = length(separation);
        float crA = cross(rA, axis), crB = cross(rB, axis);
        float k = mA + mB + iA * crA * crA + iB * crB * crB;
        float axialMass = k > 0 ? 1 / k : 0;
        auto velocity = [&] { return dot(axis, (b.v + cross(b.w, rB)) - (a.v + cross(a.w, rA))); };
        auto apply = [&](float impulse) { applyLinear(axis * impulse, rA, rB); };
        bool rigid = !j.spring || j.frequency <= 0;
        if (rigid && j.minLength < j.maxLength) {
            float c = current - j.length;
            float bias = 0, massScale = 1, impulseScale = 0;
            if (useBias) {
                bias = c * j.linearSoft.biasRate;
                massScale = j.linearSoft.massScale;
                impulseScale = j.linearSoft.impulseScale;
            }
            float impulse = -massScale * axialMass * (velocity() + bias) - impulseScale * j.axialImpulse;
            j.axialImpulse += impulse;
            apply(impulse);
        } else if (!rigid) {
            float c = current - j.length;
            float impulse = -j.springSoft.massScale * axialMass * (velocity() + c * j.springSoft.biasRate) - j.springSoft.impulseScale * j.springImpulse;
            j.springImpulse += impulse;
            apply(impulse);
        }
        if (j.limit) {
            float ms, is;
            float bias = limitBias(current - j.minLength, ms, is);
            float impulse = -ms * axialMass * (velocity() + bias) - is * j.lowerImpulse;
            float total = std::max(j.lowerImpulse + impulse, 0.0f);
            apply(total - j.lowerImpulse);
            j.lowerImpulse = total;
            bias = limitBias(j.maxLength - current, ms, is);
            impulse = -ms * axialMass * (-velocity() + bias) - is * j.upperImpulse;
            total = std::max(j.upperImpulse + impulse, 0.0f);
            apply(j.upperImpulse - total);
            j.upperImpulse = total;
        }
        j.axis = axis;
        break;
    }
    case JointType::Mouse: {
        Vec2 target = j.mouseTarget;
        Vec2 c = (b.centre0 + b.dp + rB) - target;
        Soft soft = soften(j.frequency, j.damping, h);
        Mat22 k{{mB + rB.y * rB.y * iB, -rB.y * rB.x * iB}, {-rB.y * rB.x * iB, mB + rB.x * rB.x * iB}};
        Vec2 dv = b.v + cross(b.w, rB);
        Vec2 solved = k.solve(dv + c * soft.biasRate);
        Vec2 old = j.linearImpulse;
        Vec2 impulse{-soft.massScale * solved.x - soft.impulseScale * old.x, -soft.massScale * solved.y - soft.impulseScale * old.y};
        Vec2 total = old + impulse;
        float most = j.maxForce * h;
        if (squared(total) > most * most) total = total * (most / length(total));
        impulse = total - old;
        j.linearImpulse = total;
        b.v += impulse * mB;
        b.w += iB * cross(rB, impulse);
        break;
    }
    }
}

void World::solve(float dt) {
    const WorldSettings &s = settings_;
    int substeps = std::max(1, s.substeps);
    float h = dt / float(substeps);
    float hertz = std::min(s.contactHertz, 0.25f * float(substeps) / dt);
    Soft contactSoft = soften(hertz, s.contactDampingRatio, h), staticSoft = soften(2 * hertz, s.contactDampingRatio, h);

    std::vector<std::uint32_t> awake;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        Body &b = bodies_[i];
        if (!b.alive || b.type == BodyType::Static) continue;
        b.dp = {};
        b.dq = 0;
        b.centre0 = b.centre;
        b.rotation0 = b.xf.rotation;
        if (b.awake) awake.push_back(i);
    }
    std::vector<Pair *> contacts;
    for (Pair &p : pairs_) {
        if (p.sensor || p.count == 0) continue;
        Body &a = bodies_[p.a], &b = bodies_[p.b];
        if (!a.awake && !b.awake) continue;
        contacts.push_back(&p);
        float mA = a.invMass, mB = b.invMass, iA = a.invInertia, iB = b.invInertia;
        Vec2 t = rightPerp(p.normal);
        for (int k = 0; k < p.count; ++k) {
            Pair::Point &c = p.points[std::size_t(k)];
            float rnA = cross(c.anchorA, p.normal), rnB = cross(c.anchorB, p.normal);
            float kn = mA + mB + iA * rnA * rnA + iB * rnB * rnB;
            c.normalMass = kn > 0 ? 1 / kn : 0;
            float rtA = cross(c.anchorA, t), rtB = cross(c.anchorB, t);
            float kt = mA + mB + iA * rtA * rtA + iB * rtB * rtB;
            c.tangentMass = kt > 0 ? 1 / kt : 0;
            c.relativeVelocity = dot(p.normal, (b.v + cross(b.w, c.anchorB)) - (a.v + cross(a.w, c.anchorA)));
            c.maxNormalImpulse = 0;
        }
        float kr = iA + iB;
        p.rollingMass = kr > 0 ? 1 / kr : 0;
    }
    std::vector<Joint *> joints;
    for (Joint &j : joints_)
        if (j.alive && (bodies_[j.a].awake || bodies_[j.b].awake)) joints.push_back(&j);

    for (Joint *j : joints) prepareJoint(*j, h);

    for (int step = 0; step < substeps; ++step) {
        for (std::uint32_t i : awake) {
            Body &b = bodies_[i];
            if (b.type != BodyType::Dynamic) continue;
            b.v = (b.v + (b.force * b.invMass + s.gravity * b.gravityScale) * h) * (1 / (1 + h * b.linearDamping));
            b.w = (b.w + h * b.invInertia * b.torque) * (1 / (1 + h * b.angularDamping));
        }
        for (Joint *j : joints) warmJoint(*j);
        for (Pair *p : contacts) {
            Body &a = bodies_[p->a], &b = bodies_[p->b];
            Vec2 t = rightPerp(p->normal);
            Rotation qA = Rotation::of(a.dq), qB = Rotation::of(b.dq);
            for (int k = 0; k < p->count; ++k) {
                const Pair::Point &c = p->points[std::size_t(k)];
                Vec2 rA = qA.apply(c.anchorA), rB = qB.apply(c.anchorB);
                Vec2 impulse = p->normal * c.normalImpulse + t * c.tangentImpulse;
                a.v -= impulse * a.invMass;
                a.w -= a.invInertia * (cross(rA, impulse) + p->rollingImpulse);
                b.v += impulse * b.invMass;
                b.w += b.invInertia * (cross(rB, impulse) + p->rollingImpulse);
            }
        }
        auto solveContacts = [&](bool useBias) {
            for (Pair *p : contacts) {
                Body &a = bodies_[p->a], &b = bodies_[p->b];
                bool fixed = a.type != BodyType::Dynamic || b.type != BodyType::Dynamic;
                const Soft &soft = fixed ? staticSoft : contactSoft;
                Rotation qA = Rotation::of(a.dq), qB = Rotation::of(b.dq);
                Vec2 n = p->normal, t = rightPerp(n);
                float mA = a.invMass, mB = b.invMass, iA = a.invInertia, iB = b.invInertia;
                float totalNormal = 0;
                for (int k = 0; k < p->count; ++k) {
                    Pair::Point &c = p->points[std::size_t(k)];
                    Vec2 rA = qA.apply(c.anchorA), rB = qB.apply(c.anchorB);
                    Vec2 d = (b.dp - a.dp) + (rB - rA);
                    float sep = dot(d, n) + c.baseSeparation;
                    float bias = 0, massScale = 1, impulseScale = 0;
                    if (sep > 0)
                        bias = sep / h;
                    else if (useBias) {
                        bias = std::max(soft.biasRate * sep, -s.maxContactPush);
                        massScale = soft.massScale;
                        impulseScale = soft.impulseScale;
                    }
                    Vec2 dv = (b.v + cross(b.w, rB)) - (a.v + cross(a.w, rA));
                    float vn = dot(dv, n);
                    float impulse = -c.normalMass * massScale * (vn + bias) - impulseScale * c.normalImpulse;
                    float total = std::max(c.normalImpulse + impulse, 0.0f);
                    impulse = total - c.normalImpulse;
                    c.normalImpulse = total;
                    c.maxNormalImpulse = std::max(c.maxNormalImpulse, impulse);
                    totalNormal += total;
                    Vec2 P = n * impulse;
                    a.v -= P * mA;
                    a.w -= iA * cross(rA, P);
                    b.v += P * mB;
                    b.w += iB * cross(rB, P);
                }
                for (int k = 0; k < p->count; ++k) {
                    Pair::Point &c = p->points[std::size_t(k)];
                    Vec2 rA = qA.apply(c.anchorA), rB = qB.apply(c.anchorB);
                    Vec2 dv = (b.v + cross(b.w, rB)) - (a.v + cross(a.w, rA));
                    float vt = dot(dv, t);
                    float most = p->friction * c.normalImpulse;
                    float total = std::clamp(c.tangentImpulse - c.tangentMass * vt, -most, most);
                    float impulse = total - c.tangentImpulse;
                    c.tangentImpulse = total;
                    Vec2 P = t * impulse;
                    a.v -= P * mA;
                    a.w -= iA * cross(rA, P);
                    b.v += P * mB;
                    b.w += iB * cross(rB, P);
                }
                if (p->rolling > 0 && p->rollingMass > 0) {
                    float most = p->rolling * totalNormal;
                    float total = std::clamp(p->rollingImpulse - p->rollingMass * (b.w - a.w), -most, most);
                    float impulse = total - p->rollingImpulse;
                    p->rollingImpulse = total;
                    a.w -= iA * impulse;
                    b.w += iB * impulse;
                }
            }
        };
        for (Joint *j : joints) solveJoint(*j, h, true);
        solveContacts(true);
        for (std::uint32_t i : awake) {
            Body &b = bodies_[i];
            float speed = length(b.v);
            if (speed > s.maxLinearSpeed) b.v = b.v * (s.maxLinearSpeed / speed);
            b.dp += b.v * h;
            b.dq += b.w * h;
            b.centre = b.centre0 + b.dp;
            b.angle += b.w * h;
            synchronise(b);
        }
        for (Joint *j : joints) solveJoint(*j, h, false);
        solveContacts(false);
    }

    for (Pair *p : contacts) {
        if (p->restitution <= 0) continue;
        Body &a = bodies_[p->a], &b = bodies_[p->b];
        Rotation qA = Rotation::of(a.dq), qB = Rotation::of(b.dq);
        for (int k = 0; k < p->count; ++k) {
            Pair::Point &c = p->points[std::size_t(k)];
            if (c.relativeVelocity > -s.restitutionThreshold || c.maxNormalImpulse <= 0) continue;
            Vec2 rA = qA.apply(c.anchorA), rB = qB.apply(c.anchorB);
            Vec2 dv = (b.v + cross(b.w, rB)) - (a.v + cross(a.w, rA));
            float vn = dot(dv, p->normal);
            float impulse = -c.normalMass * (vn + p->restitution * c.relativeVelocity);
            float total = std::max(c.normalImpulse + impulse, 0.0f);
            impulse = total - c.normalImpulse;
            c.normalImpulse = total;
            Vec2 P = p->normal * impulse;
            a.v -= P * a.invMass;
            a.w -= a.invInertia * cross(rA, P);
            b.v += P * b.invMass;
            b.w += b.invInertia * cross(rB, P);
        }
    }

    for (Joint *j : joints) {
        float force = length(jointForce(jointIdOf(std::uint32_t(j - joints_.data()))));
        float torque = std::fabs(jointTorque(jointIdOf(std::uint32_t(j - joints_.data()))));
        if (force > j->breakForce || torque > j->breakTorque) broken_.push_back(jointIdOf(std::uint32_t(j - joints_.data())));
    }

    for (std::uint32_t i : awake) {
        Body &b = bodies_[i];
        b.force = {};
        b.torque = 0;
    }
}

void World::continuous() {
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        Body &b = bodies_[i];
        if (!b.alive || b.type != BodyType::Dynamic || !b.awake || b.sensor) continue;
        Vec2 translation = b.centre - b.centre0;
        float moved = length(translation);
        if (!(b.bullet ? moved > settings_.linearSlop : settings_.continuous && moved > 0.25f * b.extent)) continue;
        float best = 1;
        Transform start{b.centre0 - b.xf.rotation.apply(b.localCentre), b.xf.rotation};
        Aabb region;
        for (const Shape &s : b.shapes) {
            Aabb a = s.bounds(start), z = s.bounds(b.xf);
            region.lower = minimum(region.lower, minimum(a.lower, z.lower));
            region.upper = maximum(region.upper, maximum(a.upper, z.upper));
        }
        query(region, [&](std::uint32_t o, int shape) {
            if (o == i) return true;
            const Body &other = bodies_[o];
            if (other.sensor || (other.type == BodyType::Dynamic && !b.bullet)) return true;
            if (!shouldCollide(i, o)) return true;
            for (const Shape &s : b.shapes) {
                auto hit = cast(s, start, translation, other.shapes[std::size_t(shape)], other.xf);
                if (hit && hit->fraction > 0 && hit->fraction < best) best = hit->fraction;
            }
            return true;
        });
        if (best < 1) {
            float back = settings_.linearSlop / moved;
            float t = std::max(best - back, 0.0f);
            b.centre = b.centre0 + translation * t;
            synchronise(b);
        }
    }
}

void World::updateSleep(float dt) {
    std::vector<std::uint32_t> parent(bodies_.size());
    for (std::uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    auto find = [&](std::uint32_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    auto unite = [&](std::uint32_t x, std::uint32_t y) {
        x = find(x);
        y = find(y);
        if (x != y) parent[std::max(x, y)] = std::min(x, y);
    };
    for (const Pair &p : pairs_)
        if (p.touching && bodies_[p.a].type == BodyType::Dynamic && bodies_[p.b].type == BodyType::Dynamic) unite(p.a, p.b);
    for (const Joint &j : joints_)
        if (j.alive && bodies_[j.a].type == BodyType::Dynamic && bodies_[j.b].type == BodyType::Dynamic) unite(j.a, j.b);
    for (Body &b : bodies_) {
        if (!b.alive || b.type != BodyType::Dynamic || !b.awake) continue;
        float speed = std::max(length(b.v), std::fabs(b.w) * b.extent);
        if (!b.allowSleep || !settings_.allowSleep || speed > settings_.sleepSpeed)
            b.sleepTime = 0;
        else
            b.sleepTime += dt;
    }
    for (const Pair &p : pairs_) {
        if (!p.touching) continue;
        const Body &a = bodies_[p.a], &b = bodies_[p.b];
        if (a.type == BodyType::Kinematic && (squared(a.v) > 0 || a.w != 0)) bodies_[p.b].sleepTime = 0;
        if (b.type == BodyType::Kinematic && (squared(b.v) > 0 || b.w != 0)) bodies_[p.a].sleepTime = 0;
    }
    for (const Joint &j : joints_) {
        if (!j.alive) continue;
        if (bodies_[j.a].type == BodyType::Kinematic) bodies_[j.b].sleepTime = 0;
        if (bodies_[j.b].type == BodyType::Kinematic) bodies_[j.a].sleepTime = 0;
        if (j.type == JointType::Mouse) bodies_[j.b].sleepTime = 0;
    }
    std::vector<float> least(bodies_.size(), INFINITY);
    std::vector<std::uint8_t> anyAwake(bodies_.size(), 0);
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const Body &b = bodies_[i];
        if (!b.alive || b.type != BodyType::Dynamic) continue;
        std::uint32_t r = find(i);
        if (b.awake) {
            anyAwake[r] = 1;
            least[r] = std::min(least[r], b.sleepTime);
        }
    }
    int islands = 0, awakeCount = 0;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        Body &b = bodies_[i];
        if (!b.alive || b.type != BodyType::Dynamic) continue;
        std::uint32_t r = find(i);
        if (r == i) ++islands;
        if (!anyAwake[r]) continue;
        if (!b.awake) wake(i);
        if (least[r] >= settings_.sleepTime) {
            b.awake = false;
            b.v = {};
            b.w = 0;
        }
        if (b.awake) ++awakeCount;
    }
    statistics_.islands = islands;
    statistics_.awake = awakeCount;
}

void World::step() { step(settings_.timeStep); }

void World::step(float dt) {
    begins_.clear();
    sensorEvents_.clear();
    broken_.clear();
    if (!(dt > 0)) return;
    float saved = settings_.timeStep;
    settings_.timeStep = dt;
    findPairs();
    updateContacts();
    solve(dt);
    continuous();
    for (JointId id : broken_)
        if (valid(id)) destroyJoint(id);
    updateSleep(dt);
    settings_.timeStep = saved;
    statistics_.bodies = bodyCount_;
    statistics_.pairs = int(pairs_.size());
    int contacts = 0;
    for (const Pair &p : pairs_) contacts += p.touching ? p.count : 0;
    statistics_.contacts = contacts;
    int joints = 0;
    for (const Joint &j : joints_) joints += j.alive ? 1 : 0;
    statistics_.joints = joints;
}

void World::advance(float seconds) {
    accumulator_ += std::max(seconds, 0.0f);
    int steps = 0;
    while (accumulator_ >= settings_.timeStep && steps < 8) {
        step(settings_.timeStep);
        accumulator_ -= settings_.timeStep;
        ++steps;
    }
    if (steps == 8) accumulator_ = std::min(accumulator_, settings_.timeStep);
}

std::optional<RayHit> World::rayCast(Vec2 origin, Vec2 translation, const QueryFilter &filter) const {
    std::vector<RayHit> all = rayCastAll(origin, translation, filter);
    if (all.empty()) return std::nullopt;
    return all.front();
}

std::vector<RayHit> World::rayCastAll(Vec2 origin, Vec2 translation, const QueryFilter &filter) const {
    std::vector<RayHit> hits;
    Aabb region{minimum(origin, origin + translation), maximum(origin, origin + translation)};
    Shape point = Shape::circle(1e-4f);
    query(region, [&](std::uint32_t i, int s) {
        const Body &b = bodies_[i];
        if ((b.layer & filter.mask) == 0 || idOf(i) == filter.ignore || (b.sensor && !filter.sensors)) return true;
        const Shape &shape = b.shapes[std::size_t(s)];
        if (shape.contains(b.xf, origin)) {
            hits.push_back({idOf(i), s, origin, -normalised(translation), 0});
            return true;
        }
        auto hit = cast(point, {origin, {}}, translation, shape, b.xf);
        if (hit) hits.push_back({idOf(i), s, hit->point, hit->normal, hit->fraction});
        return true;
    });
    std::sort(hits.begin(), hits.end(), [](const RayHit &x, const RayHit &y) {
        if (x.fraction != y.fraction) return x.fraction < y.fraction;
        return x.body.index < y.body.index;
    });
    return hits;
}

std::optional<ShapeHit> World::shapeCast(const Shape &shape, Vec2 position, float angle, Vec2 translation, const QueryFilter &filter) const {
    Transform start{position, Rotation::of(angle)};
    Aabb a = shape.bounds(start), z = shape.bounds({position + translation, start.rotation});
    Aabb region{minimum(a.lower, z.lower), maximum(a.upper, z.upper)};
    std::optional<ShapeHit> best;
    query(region, [&](std::uint32_t i, int s) {
        const Body &b = bodies_[i];
        if ((b.layer & filter.mask) == 0 || idOf(i) == filter.ignore || (b.sensor && !filter.sensors)) return true;
        auto hit = cast(shape, start, translation, b.shapes[std::size_t(s)], b.xf);
        if (hit && (!best || hit->fraction < best->fraction)) best = ShapeHit{idOf(i), s, hit->point, hit->normal, hit->fraction};
        return true;
    });
    return best;
}

std::vector<BodyId> World::overlapPoint(Vec2 point, const QueryFilter &filter) const {
    std::vector<BodyId> out;
    query(Aabb{point, point}, [&](std::uint32_t i, int s) {
        const Body &b = bodies_[i];
        if ((b.layer & filter.mask) == 0 || idOf(i) == filter.ignore || (b.sensor && !filter.sensors)) return true;
        if (b.shapes[std::size_t(s)].contains(b.xf, point) && (out.empty() || !(out.back() == idOf(i)))) out.push_back(idOf(i));
        return true;
    });
    return out;
}

std::vector<BodyId> World::overlapBounds(const Aabb &bounds, const QueryFilter &filter) const {
    std::vector<BodyId> out;
    query(bounds, [&](std::uint32_t i, int) {
        const Body &b = bodies_[i];
        if ((b.layer & filter.mask) == 0 || idOf(i) == filter.ignore || (b.sensor && !filter.sensors)) return true;
        if (out.empty() || !(out.back() == idOf(i))) out.push_back(idOf(i));
        return true;
    });
    return out;
}

std::vector<BodyId> World::overlapShape(const Shape &shape, Vec2 position, float angle, const QueryFilter &filter) const {
    std::vector<BodyId> out;
    Transform t{position, Rotation::of(angle)};
    query(shape.bounds(t), [&](std::uint32_t i, int s) {
        const Body &b = bodies_[i];
        if ((b.layer & filter.mask) == 0 || idOf(i) == filter.ignore || (b.sensor && !filter.sensors)) return true;
        Manifold m = collide(shape, t, b.shapes[std::size_t(s)], b.xf, 0);
        bool inside = m.count > 0 && std::min(m.points[0].separation, m.count > 1 ? m.points[1].separation : INFINITY) < 0;
        if (inside && (out.empty() || !(out.back() == idOf(i)))) out.push_back(idOf(i));
        return true;
    });
    return out;
}

int World::contactCount(BodyId id) const {
    data(id);
    int n = 0;
    for (const Pair &p : pairs_)
        if (p.touching && (p.a == id.index || p.b == id.index)) n += p.count;
    return n;
}

std::vector<BodyId> World::touching(BodyId id) const {
    data(id);
    std::vector<BodyId> out;
    for (const Pair &p : pairs_)
        if (p.touching && (p.a == id.index || p.b == id.index)) {
            BodyId other = idOf(p.a == id.index ? p.b : p.a);
            if (std::find(out.begin(), out.end(), other) == out.end()) out.push_back(other);
        }
    return out;
}

float World::kineticEnergy() const {
    float e = 0;
    for (const Body &b : bodies_)
        if (b.alive && b.type == BodyType::Dynamic) e += 0.5f * b.mass * squared(b.v) + 0.5f * b.inertia * b.w * b.w;
    return e;
}

Vec2 World::linearMomentum() const {
    Vec2 p;
    for (const Body &b : bodies_)
        if (b.alive && b.type == BodyType::Dynamic) p += b.v * b.mass;
    return p;
}

float World::angularMomentum(Vec2 about) const {
    float l = 0;
    for (const Body &b : bodies_)
        if (b.alive && b.type == BodyType::Dynamic) l += b.inertia * b.w + b.mass * cross(b.centre - about, b.v);
    return l;
}

void World::debugLines(std::vector<DebugLine> &out) const {
    for (const Body &b : bodies_) {
        if (!b.alive) continue;
        std::uint32_t colour = b.type == BodyType::Static ? 0x808080ffu : b.type == BodyType::Kinematic ? 0x6090e0ffu : b.sensor ? 0xe0c040ffu : b.awake ? 0x60d070ffu : 0x406048ffu;
        for (const Shape &s : b.shapes) {
            float r = s.radius();
            if (s.type() == ShapeType::Circle) {
                Vec2 c = b.xf.apply(s.vertex(0));
                const int segments = 24;
                for (int i = 0; i < segments; ++i) {
                    float a0 = 2 * kPi * float(i) / segments, a1 = 2 * kPi * float(i + 1) / segments;
                    out.push_back({c + Vec2{std::cos(a0), std::sin(a0)} * r, c + Vec2{std::cos(a1), std::sin(a1)} * r, colour});
                }
                out.push_back({c, c + b.xf.rotation.apply({r, 0}), colour});
                continue;
            }
            int n = s.count();
            for (int i = 0; i < (n == 2 ? 2 : n); ++i) {
                int k = (i + 1) % n;
                Vec2 offset = b.xf.rotation.apply(s.normal(i)) * r;
                out.push_back({b.xf.apply(s.vertex(i)) + offset, b.xf.apply(s.vertex(k)) + offset, colour});
            }
            if (r > 0)
                for (int i = 0; i < n; ++i) {
                    Vec2 c = b.xf.apply(s.vertex(i));
                    Vec2 n1 = b.xf.rotation.apply(s.normal((i + n - 1) % n)), n2 = b.xf.rotation.apply(s.normal(i));
                    float a0 = std::atan2(n1.y, n1.x), a1 = std::atan2(n2.y, n2.x);
                    if (a1 < a0) a1 += 2 * kPi;
                    const int segments = 6;
                    for (int k = 0; k < segments; ++k) {
                        float t0 = a0 + (a1 - a0) * float(k) / segments, t1 = a0 + (a1 - a0) * float(k + 1) / segments;
                        out.push_back({c + Vec2{std::cos(t0), std::sin(t0)} * r, c + Vec2{std::cos(t1), std::sin(t1)} * r, colour});
                    }
                }
        }
    }
    for (const Pair &p : pairs_) {
        if (!p.touching) continue;
        for (int k = 0; k < p.count; ++k) {
            Vec2 at = p.points[std::size_t(k)].point;
            out.push_back({at, at + p.normal * 0.2f, 0xe04040ffu});
            if (p.points[std::size_t(k)].normalImpulse > 0) out.push_back({at, at + p.normal * std::min(0.5f, p.points[std::size_t(k)].normalImpulse * 0.05f), 0xffa020ffu});
        }
    }
    for (const Joint &j : joints_) {
        if (!j.alive) continue;
        const Body &a = bodies_[j.a], &b = bodies_[j.b];
        Vec2 pa = j.type == JointType::Mouse ? j.mouseTarget : a.xf.apply(j.localA), pb = b.xf.apply(j.localB);
        out.push_back({a.centre, pa, 0xe0e040ffu});
        out.push_back({pa, pb, 0xe0e040ffu});
        out.push_back({pb, b.centre, 0xe0e040ffu});
    }
}

namespace {

std::optional<Vec2> footing(const World &world, const QueryFilter &filter, Vec2 point, Vec2 normal, float cosSlope) {
    if (normal.y >= cosSlope) return normal;
    if (normal.y <= 0) return std::nullopt;
    float side = normal.x > 0 ? -1.0f : 1.0f;
    auto ray = world.rayCast(point + Vec2{side * 0.02f, 0.05f}, {0, -0.1f}, filter);
    if (ray && ray->normal.y >= cosSlope) return ray->normal;
    return std::nullopt;
}

}

Character::Character(World &world, Vec2 position, CharacterSettings settings) : world_(world), settings_(settings), position_(position) { probe(); }

void Character::setPosition(Vec2 position) {
    position_ = position;
    probe();
}

bool Character::slide(Vec2 &position, Vec2 translation, Vec2 &velocity, bool vertical) {
    QueryFilter filter;
    filter.mask = settings_.mask;
    bool blocked = false;
    float cosSlope = std::cos(settings_.maxSlope);
    for (int iteration = 0; iteration < 4 && squared(translation) > 1e-12f; ++iteration) {
        auto hit = world_.shapeCast(settings_.shape, position, 0, translation, filter);
        if (!hit) {
            position += translation;
            break;
        }
        float travel = length(translation);
        float allowed = std::max(0.0f, hit->fraction * travel - settings_.skin);
        position += translation * (travel > 0 ? allowed / travel : 0.0f);
        Vec2 n = hit->normal;
        if (world_.type(hit->body) == BodyType::Dynamic) {
            float into = -dot(velocity - world_.velocityAt(hit->body, hit->point), n);
            if (into > 0) world_.applyImpulseAt(hit->body, -n * (settings_.pushImpulse * into), hit->point);
        }
        if (n.y >= cosSlope) {
            grounded_ = true;
            groundNormal_ = n;
            ground_ = hit->body;
        } else if (n.y < -0.5f) {
            ceiling_ = true;
        } else if (n.y > 0 && !vertical) {
            steep_ = true;
            n = normalised(Vec2{n.x, 0}, n);
        }
        Vec2 rest = translation * (1 - hit->fraction);
        rest -= n * dot(rest, n);
        if (vertical && n.y >= cosSlope) rest = {};
        float vn = dot(velocity, n);
        if (vn < 0) velocity -= n * vn;
        translation = rest;
        blocked = true;
    }
    return blocked;
}

void Character::probe() {
    QueryFilter filter;
    filter.mask = settings_.mask;
    grounded_ = false;
    ground_ = {};
    groundVelocity_ = {};
    groundNormal_ = {0, 1};
    auto hit = world_.shapeCast(settings_.shape, position_, 0, {0, -(settings_.skin * 2 + 0.002f)}, filter);
    std::optional<Vec2> foot = hit ? footing(world_, filter, hit->point, hit->normal, std::cos(settings_.maxSlope)) : std::nullopt;
    if (foot) {
        grounded_ = true;
        groundNormal_ = *foot;
        ground_ = hit->body;
        groundVelocity_ = world_.velocityAt(hit->body, hit->point);
    }
}

void Character::move(Vec2 velocity, float dt) {
    if (!(dt > 0)) return;
    QueryFilter filter;
    filter.mask = settings_.mask;
    for (BodyId id : world_.overlapShape(settings_.shape, position_, 0, filter)) {
        for (const Shape &s : world_.shapes(id)) {
            Manifold m = collide(settings_.shape, {position_, {}}, s, world_.transform(id), 0);
            for (int k = 0; k < m.count; ++k)
                if (m.points[std::size_t(k)].separation < 0) {
                    position_ -= m.normal * (m.points[std::size_t(k)].separation - settings_.skin * 0.5f);
                    break;
                }
        }
    }
    bool wasGrounded = grounded_;
    Vec2 carry = wasGrounded ? groundVelocity_ : Vec2{};
    steep_ = false;
    ceiling_ = false;
    grounded_ = false;
    Vec2 v = velocity;
    Vec2 horizontal{(v.x + carry.x) * dt, 0};
    Vec2 vertical{0, (v.y + carry.y) * dt};
    if (wasGrounded && v.y <= 0) {
        Vec2 along = normalised(Vec2{groundNormal_.y, -groundNormal_.x}, {1, 0});
        horizontal = along * (horizontal.x / std::max(along.x, 0.1f));
        vertical = {0, carry.y * dt};
    }
    Vec2 before = position_;
    Vec2 trial = position_;
    Vec2 trialVelocity = v;
    bool blocked = slide(trial, horizontal, trialVelocity, false);
    if (blocked && wasGrounded && settings_.stepHeight > 0 && std::fabs(horizontal.x) > 1e-6f && length(trial - before) < 0.9f * length(horizontal)) {
        Vec2 up = before, upVelocity = v;
        bool savedGround = grounded_, savedSteep = steep_;
        slide(up, {0, settings_.stepHeight}, upVelocity, true);
        slide(up, {horizontal.x, 0}, upVelocity, false);
        float climbed = up.y - before.y;
        auto down = world_.shapeCast(settings_.shape, up, 0, {0, -(climbed + settings_.skin * 2)}, filter);
        if (down && footing(world_, filter, down->point, down->normal, std::cos(settings_.maxSlope)) && std::fabs(up.x - before.x) > std::fabs(trial.x - before.x) + 1e-4f) {
            float travel = climbed + settings_.skin * 2;
            up.y -= std::max(0.0f, down->fraction * travel - settings_.skin);
            trial = up;
            trialVelocity = upVelocity;
            steep_ = false;
        } else {
            grounded_ = savedGround;
            steep_ = savedSteep;
        }
    }
    position_ = trial;
    v.x = trialVelocity.x;
    if (!(wasGrounded && v.y <= 0)) v.y = trialVelocity.y;
    slide(position_, vertical, v, true);
    if (wasGrounded && velocity.y <= 0 && !grounded_) {
        auto down = world_.shapeCast(settings_.shape, position_, 0, {0, -settings_.snapDistance}, filter);
        if (down && down->normal.y >= std::cos(settings_.maxSlope)) position_.y -= std::max(0.0f, down->fraction * settings_.snapDistance - settings_.skin);
    }
    probe();
    if (grounded_ && v.y < 0) v.y = 0;
    velocity_ = v;
}

}
