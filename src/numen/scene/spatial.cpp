#include "scene/spatial.hpp"

#include <algorithm>
#include <cmath>

namespace numen::scene {

Quat quatFromRotationMatrix(const Mat4 &m) {
    float m00 = m.at(0, 0), m01 = m.at(0, 1), m02 = m.at(0, 2);
    float m10 = m.at(1, 0), m11 = m.at(1, 1), m12 = m.at(1, 2);
    float m20 = m.at(2, 0), m21 = m.at(2, 1), m22 = m.at(2, 2);
    float trace = m00 + m11 + m22;
    Quat q;
    if (trace > 0) {
        float s = std::sqrt(trace + 1) * 2;
        q = {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s};
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1 + m00 - m11 - m22) * 2;
        q = {0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    } else if (m11 > m22) {
        float s = std::sqrt(1 + m11 - m00 - m22) * 2;
        q = {(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s};
    } else {
        float s = std::sqrt(1 + m22 - m00 - m11) * 2;
        q = {(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s};
    }
    q = q.normalized();
    if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
    return q;
}

Transform decompose(const Mat4 &m) {
    Transform t;
    t.position = translationOf(m);
    Vec3 c0{m.at(0, 0), m.at(1, 0), m.at(2, 0)};
    Vec3 c1{m.at(0, 1), m.at(1, 1), m.at(2, 1)};
    Vec3 c2{m.at(0, 2), m.at(1, 2), m.at(2, 2)};
    float sx = length(c0), sy = length(c1), sz = length(c2);
    if (dot(cross(c0, c1), c2) < 0) sx = -sx;
    t.scale = {sx, sy, sz};
    Mat4 r;
    auto put = [&](int column, Vec3 c, float s) {
        Vec3 n = s != 0 ? c / s : Vec3{column == 0 ? 1.0f : 0.0f, column == 1 ? 1.0f : 0.0f, column == 2 ? 1.0f : 0.0f};
        r.at(0, column) = n.x;
        r.at(1, column) = n.y;
        r.at(2, column) = n.z;
    };
    put(0, c0, sx);
    put(1, c1, sy);
    put(2, c2, sz);
    t.rotation = quatFromRotationMatrix(r);
    return t;
}

Mat4 inverseOrIdentity(const Mat4 &m) {
    auto inverse = m.inverse();
    return inverse ? *inverse : Mat4::identity();
}

Vec3 translationOf(const Mat4 &m) { return {m.at(0, 3), m.at(1, 3), m.at(2, 3)}; }

float distance(const Bounds3 &bounds, Vec3 point) {
    if (bounds.empty()) return INFINITY;
    Vec3 nearest{std::clamp(point.x, bounds.lower.x, bounds.upper.x), std::clamp(point.y, bounds.lower.y, bounds.upper.y),
                 std::clamp(point.z, bounds.lower.z, bounds.upper.z)};
    return length(point - nearest);
}

Frustum Frustum::fromMatrix(const Mat4 &vp, ClipDepth depth) {
    auto row = [&](int r) { return Vec4{vp.at(r, 0), vp.at(r, 1), vp.at(r, 2), vp.at(r, 3)}; };
    Vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
    auto minus = [](Vec4 a, Vec4 b) { return Vec4{a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; };
    std::array<Vec4, 6> raw{r3 + r0, minus(r3, r0), r3 + r1, minus(r3, r1),
                            depth == ClipDepth::ZeroToOne ? r2 : r3 + r2, minus(r3, r2)};
    Frustum f;
    for (std::size_t i = 0; i < 6; ++i) {
        Vec3 n = raw[i].xyz();
        float l = length(n);
        if (l < 1e-12f) {
            f.planes[i] = {{0, 0, 0}, 1};
        } else {
            f.planes[i] = {n / l, raw[i].w / l};
        }
    }
    return f;
}

bool Frustum::contains(Vec3 point) const {
    for (const Plane &p : planes)
        if (p.signedDistance(point) < 0) return false;
    return true;
}

bool Frustum::intersects(const Bounds3 &b) const {
    if (b.empty()) return false;
    for (const Plane &p : planes) {
        Vec3 farthest{p.normal.x >= 0 ? b.upper.x : b.lower.x, p.normal.y >= 0 ? b.upper.y : b.lower.y,
                      p.normal.z >= 0 ? b.upper.z : b.lower.z};
        if (p.signedDistance(farthest) < 0) return false;
    }
    return true;
}

bool Frustum::intersects(const Sphere &s) const {
    if (s.empty()) return false;
    for (const Plane &p : planes)
        if (p.signedDistance(s.centre) < -s.radius) return false;
    return true;
}

Mat4 composeMatrix(const Transform &t) {
    const Quat &q = t.rotation;
    float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    Mat4 r;
    auto &m = r.m;
    m[0] = (1 - 2 * (yy + zz)) * t.scale.x;
    m[1] = 2 * (xy + wz) * t.scale.x;
    m[2] = 2 * (xz - wy) * t.scale.x;
    m[3] = 0;
    m[4] = 2 * (xy - wz) * t.scale.y;
    m[5] = (1 - 2 * (xx + zz)) * t.scale.y;
    m[6] = 2 * (yz + wx) * t.scale.y;
    m[7] = 0;
    m[8] = 2 * (xz + wy) * t.scale.z;
    m[9] = 2 * (yz - wx) * t.scale.z;
    m[10] = (1 - 2 * (xx + yy)) * t.scale.z;
    m[11] = 0;
    m[12] = t.position.x;
    m[13] = t.position.y;
    m[14] = t.position.z;
    m[15] = 1;
    return r;
}

Mat4 multiplyAffine(const Mat4 &a, const Mat4 &b) {
    const auto &x = a.m;
    const auto &y = b.m;
    Mat4 r;
    auto &m = r.m;
    for (int c = 0; c < 4; ++c) {
        float b0 = y[c * 4], b1 = y[c * 4 + 1], b2 = y[c * 4 + 2], b3 = y[c * 4 + 3];
        m[c * 4] = x[0] * b0 + x[4] * b1 + x[8] * b2 + x[12] * b3;
        m[c * 4 + 1] = x[1] * b0 + x[5] * b1 + x[9] * b2 + x[13] * b3;
        m[c * 4 + 2] = x[2] * b0 + x[6] * b1 + x[10] * b2 + x[14] * b3;
        m[c * 4 + 3] = b3;
    }
    return r;
}

}
