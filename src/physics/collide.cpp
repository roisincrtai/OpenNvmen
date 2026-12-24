#include "physics/collide.hpp"

namespace numen::physics {

void closestOnSegments(Vec3 p1, Vec3 q1, Vec3 p2, Vec3 q2, Vec3 &c1, Vec3 &c2) {
    Vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r);
    float s = 0, t = 0;
    const float tiny = 1e-12f;
    if (a <= tiny && e <= tiny) {
        s = t = 0;
    } else if (a <= tiny) {
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        float c = dot(d1, r);
        if (e <= tiny) {
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            float b = dot(d1, d2);
            float denom = a * e - b * b;
            s = denom > tiny * a * e ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0) {
                t = 0;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1) {
                t = 1;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }
    c1 = p1 + d1 * s;
    c2 = p2 + d2 * t;
}

Vec3 closestOnTriangle(Vec3 p, Vec3 a, Vec3 b, Vec3 c) {
    Vec3 ab = b - a, ac = c - a, ap = p - a;
    float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) return a;
    Vec3 bp = p - b;
    float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) return b;
    float vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
    Vec3 cp = p - c;
    float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) return c;
    float vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
    float va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    float denom = 1.0f / (va + vb + vc);
    return a + ab * (vb * denom) + ac * (vc * denom);
}

namespace {

constexpr int polygonCapacity = 160;

struct Polygon {
    std::array<Vec3, polygonCapacity> p;
    int n = 0;
    Vec3 normal;
};

void reduceToEdge(Polygon &poly, Vec3 d) {
    int k = 0;
    for (int i = 1; i < poly.n; ++i)
        if (dot(poly.p[std::size_t(i)], d) > dot(poly.p[std::size_t(k)], d)) k = i;
    int prev = (k + poly.n - 1) % poly.n, next = (k + 1) % poly.n;
    int other = dot(poly.p[std::size_t(prev)], d) > dot(poly.p[std::size_t(next)], d) ? prev : next;
    Vec3 a = poly.p[std::size_t(k)], b = poly.p[std::size_t(other)];
    poly.p[0] = a;
    poly.p[1] = b;
    poly.n = 2;
    poly.normal = d;
}

void supportFeature(const Convex &c, Vec3 d, Polygon &out) {
    out.n = 0;
    switch (c.kind) {
    case Convex::Kind::Point:
        out.p[0] = c.centre() + d * c.radius;
        out.n = 1;
        out.normal = d;
        return;
    case Convex::Kind::Segment: {
        Vec3 e0 = c.pose.apply(c.corners[0]), e1 = c.pose.apply(c.corners[1]);
        Vec3 axis = e1 - e0;
        float l = length(axis);
        out.normal = d;
        if (l > 1e-6f && std::fabs(dot(axis / l, d)) < 0.98f) {
            out.p[0] = e0 + d * c.radius;
            out.p[1] = e1 + d * c.radius;
            out.n = 2;
        } else {
            out.p[0] = (dot(e0, d) >= dot(e1, d) ? e0 : e1) + d * c.radius;
            out.n = 1;
        }
        return;
    }
    case Convex::Kind::Box: {
        Vec3 ld = c.pose.rotateInverse(d);
        Vec3 a = absolute(ld);
        int i = a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2;
        float s = component(ld, i) >= 0 ? 1.0f : -1.0f;
        int u = (i + 1) % 3, v = (i + 2) % 3;
        Vec3 h = c.halfExtents;
        Vec3 centre = unitAxis(i) * (s * component(h, i));
        Vec3 eu = unitAxis(u) * component(h, u), ev = unitAxis(v) * component(h, v);
        Vec3 local[4] = {centre + eu + ev, centre - eu + ev, centre - eu - ev, centre + eu - ev};
        for (int k = 0; k < 4; ++k) out.p[std::size_t(k)] = c.pose.apply(local[s > 0 ? k : 3 - k]);
        out.n = 4;
        out.normal = c.pose.rotate(unitAxis(i) * s);
        break;
    }
    case Convex::Kind::Hull: {
        Vec3 ld = c.pose.rotateInverse(d);
        const HullFace &f = c.hull->faces()[std::size_t(c.hull->supportingFace(ld))];
        int count = std::min(f.count, polygonCapacity / 2);
        for (int k = 0; k < count; ++k)
            out.p[std::size_t(k)] = c.pose.apply(c.hull->vertices()[std::size_t(c.hull->faceVertices()[std::size_t(f.first + k)])]);
        out.n = count;
        out.normal = c.pose.rotate(f.normal);
        break;
    }
    case Convex::Kind::Triangle: {
        Vec3 a = c.pose.apply(c.corners[0]), b = c.pose.apply(c.corners[1]), t = c.pose.apply(c.corners[2]);
        Vec3 n = direction(cross(b - a, t - a), d);
        if (dot(n, d) >= 0) {
            out.p[0] = a;
            out.p[1] = b;
            out.p[2] = t;
            out.normal = n;
        } else {
            out.p[0] = a;
            out.p[1] = t;
            out.p[2] = b;
            out.normal = -n;
        }
        out.n = 3;
        break;
    }
    }
    if (dot(out.normal, d) < 0.7f) reduceToEdge(out, d);
}

int clipAgainst(const Vec3 *in, int count, Vec3 *out, Vec3 origin, Vec3 normal) {
    int n = 0;
    if (count == 1) {
        if (dot(in[0] - origin, normal) <= 0) out[n++] = in[0];
        return n;
    }
    if (count == 2) {
        float da = dot(in[0] - origin, normal), db = dot(in[1] - origin, normal);
        if (da <= 0 && db <= 0) {
            out[0] = in[0];
            out[1] = in[1];
            return 2;
        }
        if (da > 0 && db > 0) return 0;
        Vec3 cut = in[0] + (in[1] - in[0]) * (da / (da - db));
        out[0] = da <= 0 ? in[0] : cut;
        out[1] = da <= 0 ? cut : in[1];
        return 2;
    }
    for (int i = 0; i < count; ++i) {
        Vec3 a = in[i], b = in[(i + 1) % count];
        float da = dot(a - origin, normal), db = dot(b - origin, normal);
        if (da <= 0 && n < polygonCapacity) out[n++] = a;
        if ((da <= 0) != (db <= 0) && n < polygonCapacity) out[n++] = a + (b - a) * (da / (da - db));
    }
    return n;
}

int clipToPolygon(const Polygon &reference, const Polygon &incident, Polygon &result) {
    Polygon buffer;
    const Vec3 *source = incident.p.data();
    int count = incident.n;
    Vec3 *targets[2] = {result.p.data(), buffer.p.data()};
    int which = 0;
    std::array<Vec3, polygonCapacity> first;
    for (int i = 0; i < count; ++i) first[std::size_t(i)] = source[i];
    source = first.data();
    for (int i = 0; i < reference.n && count > 0; ++i) {
        Vec3 a = reference.p[std::size_t(i)], b = reference.p[std::size_t((i + 1) % reference.n)];
        Vec3 side = cross(b - a, reference.normal);
        if (squared(side) < 1e-20f) continue;
        Vec3 *target = targets[which];
        count = clipAgainst(source, count, target, a, side);
        source = target;
        which ^= 1;
    }
    if (source != result.p.data())
        for (int i = 0; i < count; ++i) result.p[std::size_t(i)] = source[i];
    result.n = count;
    return count;
}

void clipFeatures(const Convex &a, const Convex &b, Vec3 n, float margin, std::vector<ContactPair> &out) {
    Polygon fa, fb;
    supportFeature(a, n, fa);
    supportFeature(b, -n, fb);
    float alignA = dot(fa.normal, n), alignB = dot(fb.normal, -n);
    bool refA = fa.n >= 3 && fb.n >= 2 && (fb.n < 3 || alignA >= alignB);
    bool refB = !refA && fb.n >= 3 && fa.n >= 2;
    std::size_t before = out.size();
    if (refA || refB) {
        const Polygon &reference = refA ? fa : fb;
        const Polygon &incident = refA ? fb : fa;
        Polygon clipped;
        clipToPolygon(reference, incident, clipped);
        float denom = refA ? dot(n, fa.normal) : dot(-n, fb.normal);
        if (denom < 1e-3f) return;
        for (int i = 0; i < clipped.n; ++i) {
            Vec3 q = clipped.p[std::size_t(i)];
            float t = dot(q - reference.p[0], reference.normal) / denom;
            if (t > margin) continue;
            if (refA)
                out.push_back({q - n * t, q, n, t, 0});
            else
                out.push_back({q, q + n * t, n, t, 0});
        }
    } else if (fa.n == 2 && fb.n == 2) {
        Vec3 da = fa.p[1] - fa.p[0], db = fb.p[1] - fb.p[0];
        float la = length(da), lb = length(db);
        if (la < 1e-6f || lb < 1e-6f) return;
        if (std::fabs(dot(da / la, db / lb)) < 0.99f) return;
        Vec3 segment[2] = {fb.p[0], fb.p[1]}, clipped[2], clipped2[2];
        int count = clipAgainst(segment, 2, clipped, fa.p[0], -da);
        if (count == 0) return;
        count = clipAgainst(clipped, 2, clipped2, fa.p[1], da);
        if (count == 0) return;
        for (int i = 0; i < 2; ++i) {
            Vec3 q = clipped2[i];
            float s = std::clamp(dot(q - fa.p[0], da) / (la * la), 0.0f, 1.0f);
            Vec3 p = fa.p[0] + da * s;
            float sep = dot(q - p, n);
            if (sep <= margin) out.push_back({p, q, n, sep, 0});
        }
    }
    if (out.size() - before > 4) {
        std::vector<ContactPair> mine(out.begin() + std::ptrdiff_t(before), out.end());
        reduce(mine, 4);
        out.resize(before);
        out.insert(out.end(), mine.begin(), mine.end());
    }
}

void single(Vec3 pa, Vec3 pb, Vec3 n, float sep, float margin, std::vector<ContactPair> &out) {
    if (sep <= margin) out.push_back({pa, pb, n, sep, 0});
}

void sphereSphere(Vec3 ca, float ra, Vec3 cb, float rb, float margin, Vec3 fallback, std::vector<ContactPair> &out) {
    Vec3 d = cb - ca;
    float dist = length(d);
    float sep = dist - ra - rb;
    if (sep > margin) return;
    Vec3 n = dist > 1e-6f ? d / dist : fallback;
    out.push_back({ca + n * ra, cb - n * rb, n, sep, 0});
}

bool sphereBox(const Convex &sphere, const Convex &box, float margin, bool flip, std::vector<ContactPair> &out) {
    Vec3 cs = sphere.centre();
    Vec3 local = box.pose.applyInverse(cs);
    Vec3 h = box.halfExtents;
    Vec3 q{std::clamp(local.x, -h.x, h.x), std::clamp(local.y, -h.y, h.y), std::clamp(local.z, -h.z, h.z)};
    float r = sphere.radius;
    Vec3 n, pointSphere, pointBox;
    float sep;
    Vec3 delta = local - q;
    float dist2 = squared(delta);
    if (dist2 > 1e-12f) {
        float dist = std::sqrt(dist2);
        sep = dist - r;
        if (sep > margin) return true;
        Vec3 outward = box.pose.rotate(delta / dist);
        n = -outward;
        pointBox = box.pose.apply(q);
        pointSphere = cs + n * r;
    } else {
        Vec3 gap = h - absolute(local);
        int axis = gap.x <= gap.y && gap.x <= gap.z ? 0 : gap.y <= gap.z ? 1 : 2;
        float s = component(local, axis) >= 0 ? 1.0f : -1.0f;
        Vec3 onFace = local;
        setComponent(onFace, axis, s * component(h, axis));
        Vec3 outward = box.pose.rotate(unitAxis(axis) * s);
        n = -outward;
        sep = -(component(gap, axis) + r);
        pointBox = box.pose.apply(onFace);
        pointSphere = cs + n * r;
    }
    if (flip)
        out.push_back({pointBox, pointSphere, -n, sep, 0});
    else
        out.push_back({pointSphere, pointBox, n, sep, 0});
    return true;
}

void boxBox(const Convex &a, const Convex &b, float margin, std::vector<ContactPair> &out) {
    Mat3 ra = Mat3::rotation(a.pose.rotation), rb = Mat3::rotation(b.pose.rotation);
    Vec3 ax[3] = {ra.c0, ra.c1, ra.c2}, bx[3] = {rb.c0, rb.c1, rb.c2};
    Vec3 ha = a.halfExtents, hb = b.halfExtents;
    Vec3 t = b.pose.position - a.pose.position;
    auto separation = [&](Vec3 axis) {
        float projA = ha.x * std::fabs(dot(ax[0], axis)) + ha.y * std::fabs(dot(ax[1], axis)) + ha.z * std::fabs(dot(ax[2], axis));
        float projB = hb.x * std::fabs(dot(bx[0], axis)) + hb.y * std::fabs(dot(bx[1], axis)) + hb.z * std::fabs(dot(bx[2], axis));
        return std::fabs(dot(t, axis)) - projA - projB;
    };
    float bestFace = -INFINITY;
    Vec3 faceAxis;
    for (int i = 0; i < 3; ++i) {
        float s = separation(ax[i]);
        if (s > margin) return;
        if (s > bestFace) {
            bestFace = s;
            faceAxis = ax[i];
        }
    }
    for (int i = 0; i < 3; ++i) {
        float s = separation(bx[i]);
        if (s > margin) return;
        if (s > bestFace * 0.98f + 0.001f) {
            bestFace = s;
            faceAxis = bx[i];
        }
    }
    float bestEdge = -INFINITY;
    Vec3 edgeAxis;
    int edgeA = 0, edgeB = 0;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            Vec3 c = cross(ax[i], bx[j]);
            float l = length(c);
            if (l < 1e-4f) continue;
            c = c / l;
            float s = separation(c);
            if (s > margin) return;
            if (s > bestEdge) {
                bestEdge = s;
                edgeAxis = c;
                edgeA = i;
                edgeB = j;
            }
        }
    if (bestEdge > bestFace * 0.95f + 0.01f) {
        Vec3 n = dot(edgeAxis, t) >= 0 ? edgeAxis : -edgeAxis;
        Vec3 pa = a.pose.position, pb = b.pose.position;
        for (int k = 0; k < 3; ++k) {
            if (k != edgeA) pa += ax[k] * (component(ha, k) * (dot(ax[k], n) >= 0 ? 1.0f : -1.0f));
            if (k != edgeB) pb += bx[k] * (component(hb, k) * (dot(bx[k], -n) >= 0 ? 1.0f : -1.0f));
        }
        Vec3 ea = ax[edgeA] * component(ha, edgeA), eb = bx[edgeB] * component(hb, edgeB);
        Vec3 ca, cb;
        closestOnSegments(pa - ea, pa + ea, pb - eb, pb + eb, ca, cb);
        float sep = dot(cb - ca, n);
        single(ca, cb, n, sep, margin, out);
        return;
    }
    Vec3 n = dot(faceAxis, t) >= 0 ? faceAxis : -faceAxis;
    std::size_t before = out.size();
    clipFeatures(a, b, n, margin, out);
    if (out.size() == before) {
        Vec3 pa = a.support(n), pb = b.support(-n);
        single(pa, pb, n, dot(pb - pa, n), margin, out);
    }
}

void snapToTriangle(const Convex &a, const Convex &tri, Vec3 &n, float &sep, Vec3 &pa, Vec3 &pb) {
    Vec3 c0 = tri.pose.apply(tri.corners[0]), c1 = tri.pose.apply(tri.corners[1]), c2 = tri.pose.apply(tri.corners[2]);
    Vec3 face = direction(cross(c1 - c0, c2 - c0), n);
    if (dot(face, a.centre() - c0) < 0) face = -face;
    if (dot(n, -face) <= 0.8f || dot(n, -face) >= 0.99999f) return;
    n = -face;
    pa = a.support(n);
    sep = dot(pa - c0, face);
    pb = pa - face * sep;
}

void generic(const Convex &a, const Convex &b, float margin, std::vector<ContactPair> &out) {
    Distance d = gjk(a, b, false);
    Vec3 n, pa, pb;
    float sep;
    if (!d.overlap && d.distance > 1e-4f) {
        sep = d.distance - a.radius - b.radius;
        if (sep > margin) return;
        n = (d.pointB - d.pointA) / d.distance;
        pa = d.pointA + n * a.radius;
        pb = d.pointB - n * b.radius;
    } else {
        auto p = epa(a, b);
        if (!p) return;
        n = p->normal;
        sep = -p->depth;
        pa = p->pointA;
        pb = p->pointB;
    }
    if (b.kind == Convex::Kind::Triangle) snapToTriangle(a, b, n, sep, pa, pb);
    if (sep > margin) return;
    std::size_t before = out.size();
    if (a.kind != Convex::Kind::Point && b.kind != Convex::Kind::Point) clipFeatures(a, b, n, margin, out);
    if (out.size() == before) out.push_back({pa, pb, n, sep, 0});
}

void segmentSegment(const Convex &a, const Convex &b, float margin, std::vector<ContactPair> &out) {
    Vec3 a0 = a.pose.apply(a.corners[0]), a1 = a.pose.apply(a.corners[1]);
    Vec3 b0 = b.pose.apply(b.corners[0]), b1 = b.pose.apply(b.corners[1]);
    Vec3 ca, cb;
    closestOnSegments(a0, a1, b0, b1, ca, cb);
    float dist = length(cb - ca);
    if (dist < 1e-5f) return generic(a, b, margin, out);
    float sep = dist - a.radius - b.radius;
    if (sep > margin) return;
    Vec3 n = (cb - ca) / dist;
    std::size_t before = out.size();
    clipFeatures(a, b, n, margin, out);
    if (out.size() == before) out.push_back({ca + n * a.radius, cb - n * b.radius, n, sep, 0});
}

}

void collideConvex(const Convex &a, const Convex &b, float margin, std::vector<ContactPair> &out) {
    using K = Convex::Kind;
    if (a.kind == K::Point && b.kind == K::Point) return sphereSphere(a.centre(), a.radius, b.centre(), b.radius, margin, {0, 1, 0}, out);
    if (a.kind == K::Point && b.kind == K::Segment) {
        Vec3 c = a.centre(), q, unused;
        closestOnSegments(c, c, b.pose.apply(b.corners[0]), b.pose.apply(b.corners[1]), unused, q);
        return sphereSphere(c, a.radius, q, b.radius, margin, b.pose.rotate({1, 0, 0}), out);
    }
    if (a.kind == K::Segment && b.kind == K::Point) {
        Vec3 c = b.centre(), q, unused;
        closestOnSegments(c, c, a.pose.apply(a.corners[0]), a.pose.apply(a.corners[1]), unused, q);
        return sphereSphere(q, a.radius, c, b.radius, margin, a.pose.rotate({1, 0, 0}), out);
    }
    if (a.kind == K::Segment && b.kind == K::Segment) return segmentSegment(a, b, margin, out);
    if (a.kind == K::Point && b.kind == K::Box) {
        sphereBox(a, b, margin, false, out);
        return;
    }
    if (a.kind == K::Box && b.kind == K::Point) {
        sphereBox(b, a, margin, true, out);
        return;
    }
    if (a.kind == K::Box && b.kind == K::Box) return boxBox(a, b, margin, out);
    if (a.kind == K::Point && b.kind == K::Triangle) {
        Vec3 c = a.centre();
        Vec3 t0 = b.pose.apply(b.corners[0]), t1 = b.pose.apply(b.corners[1]), t2 = b.pose.apply(b.corners[2]);
        Vec3 q = closestOnTriangle(c, t0, t1, t2);
        Vec3 d = q - c;
        float dist = length(d);
        Vec3 face = direction(cross(t1 - t0, t2 - t0), Vec3{0, 1, 0});
        if (dot(face, c - t0) < 0) face = -face;
        Vec3 n = dist > 1e-6f ? d / dist : -face;
        float sep = dist - a.radius;
        Vec3 pa = c + n * a.radius, pb = q;
        snapToTriangle(a, b, n, sep, pa, pb);
        if (sep <= margin) out.push_back({pa, pb, n, sep, 0});
        return;
    }
    generic(a, b, margin, out);
}

void reduce(std::vector<ContactPair> &points, int limit) {
    if (int(points.size()) <= limit) return;
    Vec3 normal;
    for (const ContactPair &p : points) normal += p.normal;
    normal = direction(normal, points[0].normal);
    std::size_t deepest = 0;
    for (std::size_t i = 1; i < points.size(); ++i)
        if (points[i].separation < points[deepest].separation) deepest = i;
    std::vector<ContactPair> chosen{points[deepest]};
    auto where = [](const ContactPair &p) { return p.pointB; };
    std::size_t far = deepest;
    float best = -1;
    for (std::size_t i = 0; i < points.size(); ++i) {
        float d = squared(where(points[i]) - where(chosen[0]));
        if (d > best) {
            best = d;
            far = i;
        }
    }
    chosen.push_back(points[far]);
    if (limit >= 3) {
        std::size_t third = deepest;
        best = -1;
        for (std::size_t i = 0; i < points.size(); ++i) {
            float area = std::fabs(dot(cross(where(chosen[1]) - where(chosen[0]), where(points[i]) - where(chosen[0])), normal));
            if (area > best) {
                best = area;
                third = i;
            }
        }
        chosen.push_back(points[third]);
        if (dot(cross(where(chosen[1]) - where(chosen[0]), where(chosen[2]) - where(chosen[0])), normal) < 0) std::swap(chosen[1], chosen[2]);
    }
    if (limit >= 4) {
        auto signedArea = [&](Vec3 a, Vec3 b, Vec3 c) { return dot(cross(b - a, c - a), normal); };
        std::size_t fourth = points.size();
        float most = 0;
        for (std::size_t i = 0; i < points.size(); ++i) {
            Vec3 p = where(points[i]);
            float s = std::min(signedArea(where(chosen[0]), where(chosen[1]), p),
                               std::min(signedArea(where(chosen[1]), where(chosen[2]), p), signedArea(where(chosen[2]), where(chosen[0]), p)));
            if (s < most) {
                most = s;
                fourth = i;
            }
        }
        if (fourth < points.size()) chosen.push_back(points[fourth]);
    }
    points = chosen;
}

namespace {

ContactSet collideCompound(const Shape &a, const Pose &poseA, const Shape &b, const Pose &poseB, float margin) {
    ContactSet set;
    bool first = a.type() == ShapeType::Compound;
    const Shape &whole = first ? a : b;
    const Pose &wholePose = first ? poseA : poseB;
    const Shape &other = first ? b : a;
    const Pose &otherPose = first ? poseB : poseA;
    const Compound &compound = *whole.compoundData();
    Bounds3 region = expanded(transformedBounds(other.bounds(otherPose), wholePose.inverse()), margin);
    std::vector<ContactPair> points;
    compound.overlapping(region, [&](int child) {
        const CompoundChild &c = compound.children()[std::size_t(child)];
        Pose pose = wholePose * c.pose;
        ContactSet part = first ? collide(c.shape, pose, other, otherPose, margin) : collide(other, otherPose, c.shape, pose, margin);
        for (int i = 0; i < part.count; ++i) {
            ContactPair p = part.points[std::size_t(i)];
            p.feature = (std::uint32_t(child) << 24) | (p.feature & 0xffffffu);
            points.push_back(p);
        }
    });
    reduce(points, ContactSet::capacity);
    for (const ContactPair &p : points) set.points[std::size_t(set.count++)] = p;
    return set;
}

std::optional<Cast> castCompound(const Shape &moving, const Pose &start, Vec3 translation, const Shape &target, const Pose &targetPose) {
    std::optional<Cast> best;
    auto consider = [&](std::optional<Cast> hit) {
        if (!hit) return;
        if (!best || hit->fraction < best->fraction || (hit->fraction == best->fraction && !hit->initialOverlap && best->initialOverlap)) best = hit;
    };
    if (moving.type() == ShapeType::Compound) {
        for (const CompoundChild &c : moving.compoundData()->children()) consider(castShape(c.shape, start * c.pose, translation, target, targetPose));
        return best;
    }
    const Compound &compound = *target.compoundData();
    Bounds3 region = transformedBounds(swept(moving.bounds(start), translation), targetPose.inverse());
    compound.overlapping(region, [&](int child) {
        const CompoundChild &c = compound.children()[std::size_t(child)];
        consider(castShape(moving, start, translation, c.shape, targetPose * c.pose));
    });
    return best;
}

}

ContactSet collide(const Shape &a, const Pose &poseA, const Shape &b, const Pose &poseB, float margin) {
    if (a.type() == ShapeType::Compound || b.type() == ShapeType::Compound) return collideCompound(a, poseA, b, poseB, margin);
    ContactSet set;
    if (!a.convex() && !b.convex()) return set;
    if (!a.convex()) {
        ContactSet flipped = collide(b, poseB, a, poseA, margin);
        for (int i = 0; i < flipped.count; ++i) {
            ContactPair &p = flipped.points[std::size_t(i)];
            std::swap(p.pointA, p.pointB);
            p.normal = -p.normal;
        }
        return flipped;
    }
    thread_local std::vector<ContactPair> points;
    points.clear();
    Convex ca = Convex::of(a, poseA);
    if (b.convex()) {
        collideConvex(ca, Convex::of(b, poseB), margin, points);
    } else {
        Bounds3 region = expanded(transformedBounds(a.bounds(poseA), poseB.inverse()), margin);
        auto visit = [&](int triangle, const std::array<Vec3, 3> &c) {
            std::size_t before = points.size();
            collideConvex(ca, Convex::triangle(c[0], c[1], c[2], poseB), margin, points);
            for (std::size_t i = before; i < points.size(); ++i) points[i].feature = std::uint32_t(triangle);
        };
        if (b.type() == ShapeType::Mesh) {
            const TriangleMesh &mesh = *b.meshData();
            mesh.overlapping(region, [&](int t) { visit(t, mesh.corners(t)); });
        } else {
            const Heightfield &field = *b.heightfieldData();
            field.overlapping(region, [&](int t) { visit(t, field.corners(t)); });
        }
        std::vector<ContactPair> unique;
        for (const ContactPair &p : points) {
            bool duplicate = false;
            for (const ContactPair &q : unique)
                if (squared(p.pointB - q.pointB) < 1e-6f && dot(p.normal, q.normal) > 0.999f) duplicate = true;
            if (!duplicate) unique.push_back(p);
        }
        points.swap(unique);
    }
    reduce(points, ContactSet::capacity);
    for (const ContactPair &p : points) set.points[std::size_t(set.count++)] = p;
    return set;
}

bool overlaps(const Shape &a, const Pose &poseA, const Shape &b, const Pose &poseB) {
    ContactSet set = collide(a, poseA, b, poseB, 0);
    for (int i = 0; i < set.count; ++i)
        if (set.points[std::size_t(i)].separation <= 0) return true;
    return false;
}

std::optional<Cast> castShape(const Shape &moving, const Pose &start, Vec3 translation, const Shape &target, const Pose &targetPose) {
    if (moving.type() == ShapeType::Compound || target.type() == ShapeType::Compound) return castCompound(moving, start, translation, target, targetPose);
    if (!moving.convex()) return std::nullopt;
    Convex mover = Convex::of(moving, start);
    if (target.convex()) return cast(mover, translation, Convex::of(target, targetPose));
    Bounds3 region = transformedBounds(swept(moving.bounds(start), translation), targetPose.inverse());
    std::optional<Cast> best;
    auto visit = [&](const std::array<Vec3, 3> &c) {
        auto hit = cast(mover, translation, Convex::triangle(c[0], c[1], c[2], targetPose));
        if (!hit) return;
        if (!best || hit->fraction < best->fraction || (hit->fraction == best->fraction && !hit->initialOverlap && best->initialOverlap)) best = hit;
    };
    if (target.type() == ShapeType::Mesh) {
        const TriangleMesh &mesh = *target.meshData();
        mesh.overlapping(region, [&](int t) { visit(mesh.corners(t)); });
    } else {
        const Heightfield &field = *target.heightfieldData();
        field.overlapping(region, [&](int t) { visit(field.corners(t)); });
    }
    return best;
}

}
