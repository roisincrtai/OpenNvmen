#include "physics/gjk.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace numen::physics {

Convex Convex::of(const Shape &shape, const Pose &pose) {
    Convex c;
    c.pose = pose;
    switch (shape.type()) {
    case ShapeType::Sphere:
        c.kind = Kind::Point;
        c.radius = shape.radius();
        break;
    case ShapeType::Capsule:
        c.kind = Kind::Segment;
        c.corners[0] = {0, -shape.halfHeight(), 0};
        c.corners[1] = {0, shape.halfHeight(), 0};
        c.radius = shape.radius();
        break;
    case ShapeType::Box:
        c.kind = Kind::Box;
        c.halfExtents = shape.halfExtents();
        break;
    case ShapeType::Hull:
        c.kind = Kind::Hull;
        c.hull = shape.hullData();
        break;
    case ShapeType::Mesh:
    case ShapeType::Heightfield:
    case ShapeType::Compound: throw std::invalid_argument("a mesh, heightfield or compound is not convex");
    }
    return c;
}

Convex Convex::triangle(Vec3 a, Vec3 b, Vec3 c, const Pose &pose) {
    Convex t;
    t.kind = Kind::Triangle;
    t.corners[0] = a;
    t.corners[1] = b;
    t.corners[2] = c;
    t.pose = pose;
    return t;
}

Convex Convex::point(Vec3 p, float radius) {
    Convex c;
    c.kind = Kind::Point;
    c.pose.position = p;
    c.radius = radius;
    return c;
}

Vec3 Convex::localCoreSupport(Vec3 d) const {
    switch (kind) {
    case Kind::Point: return corners[0];
    case Kind::Segment: return dot(corners[0], d) >= dot(corners[1], d) ? corners[0] : corners[1];
    case Kind::Box:
        return {d.x >= 0 ? halfExtents.x : -halfExtents.x, d.y >= 0 ? halfExtents.y : -halfExtents.y, d.z >= 0 ? halfExtents.z : -halfExtents.z};
    case Kind::Hull: return hull->support(d);
    case Kind::Triangle: {
        float a = dot(corners[0], d), b = dot(corners[1], d), c = dot(corners[2], d);
        return a >= b && a >= c ? corners[0] : b >= c ? corners[1] : corners[2];
    }
    }
    return {};
}

Vec3 Convex::centre() const {
    switch (kind) {
    case Kind::Point: return pose.apply(corners[0]);
    case Kind::Segment: return pose.apply((corners[0] + corners[1]) * 0.5f);
    case Kind::Box: return pose.position;
    case Kind::Hull: return pose.apply(hull->centroid());
    case Kind::Triangle: return pose.apply((corners[0] + corners[1] + corners[2]) / 3.0f);
    }
    return pose.position;
}

namespace {

SimplexVertex supportVertex(const Convex &a, const Convex &b, Vec3 d, bool margins) {
    SimplexVertex v;
    v.a = margins ? a.support(d) : a.coreSupport(d);
    v.b = margins ? b.support(-d) : b.coreSupport(-d);
    v.w = v.a - v.b;
    return v;
}

void keep(Simplex &s, std::initializer_list<int> indices, std::initializer_list<float> weights) {
    SimplexVertex v[4];
    float w[4];
    int n = 0;
    auto wi = weights.begin();
    for (int i : indices) {
        v[n] = s.v[i];
        w[n] = *wi++;
        ++n;
    }
    for (int i = 0; i < n; ++i) {
        s.v[i] = v[i];
        s.weight[i] = w[i];
    }
    s.count = n;
}

void solveSegment(Simplex &s, int i0, int i1) {
    Vec3 a = s.v[i0].w, b = s.v[i1].w;
    Vec3 ab = b - a;
    float l = squared(ab);
    float t = l > 0 ? -dot(a, ab) / l : 0;
    if (t <= 0)
        keep(s, {i0}, {1});
    else if (t >= 1)
        keep(s, {i1}, {1});
    else
        keep(s, {i0, i1}, {1 - t, t});
}

void solveTriangle(Simplex &s, int i0, int i1, int i2) {
    Vec3 a = s.v[i0].w, b = s.v[i1].w, c = s.v[i2].w;
    Vec3 ab = b - a, ac = c - a, ap = -a;
    float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return keep(s, {i0}, {1});
    Vec3 bp = -b;
    float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return keep(s, {i1}, {1});
    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        float v = d1 / (d1 - d3);
        return keep(s, {i0, i1}, {1 - v, v});
    }
    Vec3 cp = -c;
    float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return keep(s, {i2}, {1});
    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        float w = d2 / (d2 - d6);
        return keep(s, {i0, i2}, {1 - w, w});
    }
    float va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return keep(s, {i1, i2}, {1 - w, w});
    }
    float sum = va + vb + vc;
    if (!(std::fabs(sum) > 0)) return solveSegment(s, i0, i1);
    float denom = 1.0f / sum;
    float v = vb * denom, w = vc * denom;
    keep(s, {i0, i1, i2}, {1 - v - w, v, w});
}

Vec3 closest(const Simplex &s) {
    Vec3 p;
    for (int i = 0; i < s.count; ++i) p += s.v[i].w * s.weight[i];
    return p;
}

bool solveTetrahedron(Simplex &s) {
    static const int faces[4][4] = {{0, 1, 2, 3}, {0, 3, 1, 2}, {0, 2, 3, 1}, {1, 3, 2, 0}};
    Simplex best;
    float bestDistance = INFINITY;
    bool outside = false;
    for (const auto &f : faces) {
        Vec3 a = s.v[f[0]].w, b = s.v[f[1]].w, c = s.v[f[2]].w, d = s.v[f[3]].w;
        Vec3 n = cross(b - a, c - a);
        float signOrigin = dot(n, -a);
        float signOther = dot(n, d - a);
        float scale = std::sqrt(squared(n)) * std::sqrt(std::max({squared(b - a), squared(c - a), squared(d - a)}));
        if (std::fabs(signOther) <= 1e-4f * scale || signOrigin * signOther < 0) {
            outside = true;
            Simplex trial = s;
            solveTriangle(trial, f[0], f[1], f[2]);
            float distance = squared(closest(trial));
            if (distance < bestDistance) {
                bestDistance = distance;
                best = trial;
            }
        }
    }
    if (!outside) {
        Vec3 a = s.v[0].w, b = s.v[1].w, c = s.v[2].w, d = s.v[3].w;
        float total = dot(b - a, cross(c - a, d - a));
        if (std::fabs(total) > 0) {
            float w1 = dot(-a, cross(c - a, d - a)) / total;
            float w2 = dot(b - a, cross(-a, d - a)) / total;
            float w3 = dot(b - a, cross(c - a, -a)) / total;
            s.weight[0] = 1 - w1 - w2 - w3;
            s.weight[1] = w1;
            s.weight[2] = w2;
            s.weight[3] = w3;
        }
        return true;
    }
    s = best;
    return false;
}

}

Distance gjk(const Convex &a, const Convex &b, bool margins) {
    Distance result;
    Simplex &s = result.simplex;
    Vec3 v = a.centre() - b.centre();
    if (squared(v) < 1e-20f) v = {1, 0, 0};
    SimplexVertex first = supportVertex(a, b, -v, margins);
    s.v[0] = first;
    s.weight[0] = 1;
    s.count = 1;
    v = first.w;
    for (int iteration = 0; iteration < 64; ++iteration) {
        result.iterations = iteration + 1;
        float vv = squared(v);
        if (vv < 1e-18f) {
            result.overlap = true;
            break;
        }
        SimplexVertex p = supportVertex(a, b, -v, margins);
        if (vv - dot(v, p.w) <= std::max(1e-6f * vv, 1e-12f)) break;
        bool duplicate = false;
        for (int i = 0; i < s.count; ++i)
            if (squared(s.v[i].w - p.w) < 1e-14f) duplicate = true;
        if (duplicate) break;
        Simplex saved = s;
        s.v[s.count] = p;
        s.weight[s.count] = 0;
        ++s.count;
        if (s.count == 2)
            solveSegment(s, 0, 1);
        else if (s.count == 3)
            solveTriangle(s, 0, 1, 2);
        else if (solveTetrahedron(s)) {
            result.overlap = true;
            break;
        }
        Vec3 next = closest(s);
        if (squared(next) >= vv) {
            s = saved;
            break;
        }
        v = next;
    }
    if (result.overlap) {
        result.distance = 0;
        Vec3 pa, pb;
        for (int i = 0; i < s.count; ++i) {
            pa += s.v[i].a * s.weight[i];
            pb += s.v[i].b * s.weight[i];
        }
        result.pointA = pa;
        result.pointB = pb;
        return result;
    }
    Vec3 pa, pb;
    for (int i = 0; i < s.count; ++i) {
        pa += s.v[i].a * s.weight[i];
        pb += s.v[i].b * s.weight[i];
    }
    result.pointA = pa;
    result.pointB = pb;
    result.distance = length(pa - pb);
    return result;
}

namespace {

struct EpaFace {
    int v[3];
    Vec3 normal;
    float distance = 0;
    bool alive = true;
};

std::uint64_t edge(int a, int b) { return (std::uint64_t(std::uint32_t(a)) << 32) | std::uint32_t(b); }

bool makeFace(const std::vector<SimplexVertex> &points, int a, int b, int c, EpaFace &face) {
    Vec3 n = cross(points[std::size_t(b)].w - points[std::size_t(a)].w, points[std::size_t(c)].w - points[std::size_t(a)].w);
    float l = length(n);
    if (!(l > 1e-12f)) return false;
    face.v[0] = a;
    face.v[1] = b;
    face.v[2] = c;
    face.normal = n / l;
    face.distance = dot(face.normal, points[std::size_t(a)].w);
    face.alive = true;
    return true;
}

}

std::optional<Penetration> epa(const Convex &a, const Convex &b) {
    Distance d = gjk(a, b, true);
    if (!d.overlap && d.distance > 1e-5f) return std::nullopt;
    std::vector<SimplexVertex> points;
    for (int i = 0; i < d.simplex.count; ++i) points.push_back(d.simplex.v[i]);
    static const Vec3 searches[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    if (points.size() == 1) {
        for (Vec3 s : searches) {
            SimplexVertex p = supportVertex(a, b, s, true);
            if (squared(p.w - points[0].w) > 1e-10f) {
                points.push_back(p);
                break;
            }
        }
    }
    if (points.size() == 2) {
        Vec3 axis = normalize(points[1].w - points[0].w);
        Vec3 t1, t2;
        tangents(axis, t1, t2);
        float bestOff = 0;
        SimplexVertex best{};
        for (int k = 0; k < 6; ++k) {
            float angle = float(k) * kPi / 3.0f;
            Vec3 dir = t1 * std::cos(angle) + t2 * std::sin(angle);
            SimplexVertex p = supportVertex(a, b, dir, true);
            Vec3 rel = p.w - points[0].w;
            float off = squared(rel - axis * dot(rel, axis));
            if (off > bestOff) {
                bestOff = off;
                best = p;
            }
        }
        if (bestOff > 1e-10f) points.push_back(best);
    }
    if (points.size() == 3) {
        Vec3 n = normalize(cross(points[1].w - points[0].w, points[2].w - points[0].w));
        SimplexVertex p = supportVertex(a, b, n, true);
        if (std::fabs(dot(p.w - points[0].w, n)) < 1e-6f) p = supportVertex(a, b, -n, true);
        if (std::fabs(dot(p.w - points[0].w, n)) >= 1e-6f) points.push_back(p);
    }
    if (points.size() < 4) {
        Penetration touching;
        touching.normal = direction(b.centre() - a.centre(), Vec3{0, 1, 0});
        touching.depth = 0;
        touching.pointA = d.pointA;
        touching.pointB = d.pointB;
        return touching;
    }
    points.resize(4);
    if (dot(cross(points[1].w - points[0].w, points[2].w - points[0].w), points[3].w - points[0].w) > 0) std::swap(points[1], points[2]);
    std::vector<EpaFace> faces;
    std::unordered_map<std::uint64_t, int> edges;
    auto add = [&](int i, int j, int k) {
        EpaFace f;
        if (!makeFace(points, i, j, k, f)) return false;
        int index = int(faces.size());
        faces.push_back(f);
        edges[edge(i, j)] = index;
        edges[edge(j, k)] = index;
        edges[edge(k, i)] = index;
        return true;
    };
    if (!add(0, 1, 2) || !add(0, 3, 1) || !add(1, 3, 2) || !add(2, 3, 0)) {
        Penetration touching;
        touching.normal = direction(b.centre() - a.centre(), Vec3{0, 1, 0});
        touching.pointA = d.pointA;
        touching.pointB = d.pointB;
        return touching;
    }
    int bestFace = 0;
    int iteration = 0;
    for (; iteration < 96; ++iteration) {
        bestFace = -1;
        float bestDistance = INFINITY;
        for (int i = 0; i < int(faces.size()); ++i)
            if (faces[std::size_t(i)].alive && faces[std::size_t(i)].distance < bestDistance) {
                bestDistance = faces[std::size_t(i)].distance;
                bestFace = i;
            }
        if (bestFace < 0) break;
        EpaFace current = faces[std::size_t(bestFace)];
        SimplexVertex p = supportVertex(a, b, current.normal, true);
        float reach = dot(p.w, current.normal);
        if (reach - current.distance <= std::max(1e-4f * std::fabs(current.distance), 1e-5f)) break;
        if (faces.size() > 512) break;
        int newIndex = int(points.size());
        points.push_back(p);
        std::vector<int> visible;
        for (int i = 0; i < int(faces.size()); ++i) {
            EpaFace &f = faces[std::size_t(i)];
            if (f.alive && dot(f.normal, p.w - points[std::size_t(f.v[0])].w) > 1e-7f) visible.push_back(i);
        }
        if (visible.empty()) break;
        for (int i : visible) faces[std::size_t(i)].alive = false;
        std::vector<std::pair<int, int>> horizon;
        for (int i : visible) {
            const EpaFace &f = faces[std::size_t(i)];
            for (int e = 0; e < 3; ++e) {
                int u = f.v[e], w = f.v[(e + 1) % 3];
                auto it = edges.find(edge(w, u));
                if (it == edges.end() || faces[std::size_t(it->second)].alive) horizon.push_back({u, w});
            }
        }
        for (int i : visible) {
            const EpaFace &f = faces[std::size_t(i)];
            for (int e = 0; e < 3; ++e) {
                auto it = edges.find(edge(f.v[e], f.v[(e + 1) % 3]));
                if (it != edges.end() && it->second == i) edges.erase(it);
            }
        }
        bool failed = false;
        for (auto [u, w] : horizon)
            if (!add(u, w, newIndex)) failed = true;
        if (failed) {
            faces[std::size_t(bestFace)].alive = true;
            break;
        }
    }
    if (bestFace < 0) return std::nullopt;
    const EpaFace &f = faces[std::size_t(bestFace)];
    Vec3 p0 = points[std::size_t(f.v[0])].w, p1 = points[std::size_t(f.v[1])].w, p2 = points[std::size_t(f.v[2])].w;
    Vec3 projected = f.normal * f.distance;
    Vec3 e0 = p1 - p0, e1 = p2 - p0, e2 = projected - p0;
    float d00 = dot(e0, e0), d01 = dot(e0, e1), d11 = dot(e1, e1), d20 = dot(e2, e0), d21 = dot(e2, e1);
    float denom = d00 * d11 - d01 * d01;
    float v = 0, w = 0;
    if (std::fabs(denom) > 1e-20f) {
        v = (d11 * d20 - d01 * d21) / denom;
        w = (d00 * d21 - d01 * d20) / denom;
    }
    float u = 1 - v - w;
    Penetration result;
    result.normal = f.normal;
    result.depth = std::max(f.distance, 0.0f);
    result.pointA = points[std::size_t(f.v[0])].a * u + points[std::size_t(f.v[1])].a * v + points[std::size_t(f.v[2])].a * w;
    result.pointB = points[std::size_t(f.v[0])].b * u + points[std::size_t(f.v[1])].b * v + points[std::size_t(f.v[2])].b * w;
    result.iterations = iteration;
    return result;
}

std::optional<Cast> cast(const Convex &a, Vec3 translation, const Convex &b, float tolerance) {
    Convex moving = a;
    float t = 0;
    float margins = a.radius + b.radius;
    Vec3 normal;
    for (int iteration = 0; iteration < 48; ++iteration) {
        moving.pose.position = a.pose.position + translation * t;
        Distance d = gjk(moving, b, false);
        float gap = d.distance - margins;
        if (d.overlap || d.distance < 1e-6f) {
            if (iteration == 0) return Cast{0, -direction(translation, Vec3{0, 1, 0}), moving.centre(), true};
            break;
        }
        normal = (d.pointB - d.pointA) / d.distance;
        float closing = dot(translation, normal);
        if (gap <= tolerance) {
            if (iteration == 0 && gap < -tolerance) return Cast{0, -normal, d.pointB - normal * b.radius, true};
            if (iteration == 0 && closing <= 1e-9f) return std::nullopt;
            return Cast{t, -normal, d.pointB - normal * b.radius, false};
        }
        if (closing <= 1e-9f) return std::nullopt;
        t += gap / closing;
        if (t > 1) return std::nullopt;
    }
    moving.pose.position = a.pose.position + translation * t;
    Distance d = gjk(moving, b, false);
    if (d.distance > 1e-6f) normal = (d.pointB - d.pointA) / d.distance;
    return Cast{t, -normal, d.pointB - normal * b.radius, false};
}

}
