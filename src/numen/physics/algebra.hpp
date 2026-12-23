#pragma once

#include "math.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace numen::physics {

inline float squared(Vec3 v) { return dot(v, v); }
inline Vec3 absolute(Vec3 v) { return {std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)}; }
inline float component(Vec3 v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }
inline void setComponent(Vec3 &v, int axis, float value) {
    if (axis == 0)
        v.x = value;
    else if (axis == 1)
        v.y = value;
    else
        v.z = value;
}
inline Vec3 unitAxis(int axis) { return axis == 0 ? Vec3{1, 0, 0} : axis == 1 ? Vec3{0, 1, 0} : Vec3{0, 0, 1}; }
inline float largest(Vec3 v) { return std::max(v.x, std::max(v.y, v.z)); }
inline float smallest(Vec3 v) { return std::min(v.x, std::min(v.y, v.z)); }
inline Vec3 direction(Vec3 v, Vec3 fallback) {
    float l = squared(v);
    return l > 1e-24f ? v / std::sqrt(l) : fallback;
}
inline Vec3 perpendicular(Vec3 n) {
    return std::fabs(n.x) < 0.57735f ? normalize(cross(n, Vec3{1, 0, 0})) : normalize(cross(n, Vec3{0, 1, 0}));
}
inline void tangents(Vec3 n, Vec3 &t1, Vec3 &t2) {
    t1 = perpendicular(n);
    t2 = cross(n, t1);
}
inline Vec3 project(Vec3 v, Vec3 unitNormal) { return v - unitNormal * dot(v, unitNormal); }

struct Mat3 {
    Vec3 c0{1, 0, 0}, c1{0, 1, 0}, c2{0, 0, 1};

    static Mat3 zero() { return {Vec3{}, Vec3{}, Vec3{}}; }
    static Mat3 diagonal(Vec3 d) { return {Vec3{d.x, 0, 0}, Vec3{0, d.y, 0}, Vec3{0, 0, d.z}}; }
    static Mat3 rotation(Quat q) { return {q.rotate({1, 0, 0}), q.rotate({0, 1, 0}), q.rotate({0, 0, 1})}; }
    static Mat3 skew(Vec3 v) { return {Vec3{0, v.z, -v.y}, Vec3{-v.z, 0, v.x}, Vec3{v.y, -v.x, 0}}; }
    static Mat3 outer(Vec3 a, Vec3 b) { return {a * b.x, a * b.y, a * b.z}; }

    Vec3 row(int r) const { return {component(c0, r), component(c1, r), component(c2, r)}; }
    Vec3 column(int c) const { return c == 0 ? c0 : c == 1 ? c1 : c2; }
    float at(int r, int c) const { return component(column(c), r); }
    Mat3 transposed() const { return {row(0), row(1), row(2)}; }
    float trace() const { return c0.x + c1.y + c2.z; }
    float determinant() const { return dot(c0, cross(c1, c2)); }

    Mat3 inverse() const {
        Vec3 r0 = cross(c1, c2), r1 = cross(c2, c0), r2 = cross(c0, c1);
        float det = dot(c0, r0);
        if (std::fabs(det) < 1e-30f) return zero();
        float inv = 1.0f / det;
        return Mat3{r0 * inv, r1 * inv, r2 * inv}.transposed();
    }
    Mat3 symmetricInverse() const { return inverse(); }
};

inline Vec3 operator*(const Mat3 &m, Vec3 v) { return m.c0 * v.x + m.c1 * v.y + m.c2 * v.z; }
inline Mat3 operator*(const Mat3 &a, const Mat3 &b) { return {a * b.c0, a * b.c1, a * b.c2}; }
inline Mat3 operator+(const Mat3 &a, const Mat3 &b) { return {a.c0 + b.c0, a.c1 + b.c1, a.c2 + b.c2}; }
inline Mat3 operator-(const Mat3 &a, const Mat3 &b) { return {a.c0 - b.c0, a.c1 - b.c1, a.c2 - b.c2}; }
inline Mat3 operator*(const Mat3 &a, float s) { return {a.c0 * s, a.c1 * s, a.c2 * s}; }

inline Mat3 rotateTensor(const Mat3 &tensor, Quat q) {
    Mat3 r = Mat3::rotation(q);
    return r * tensor * r.transposed();
}

struct Pose {
    Vec3 position;
    Quat rotation;

    Vec3 apply(Vec3 p) const { return position + rotation.rotate(p); }
    Vec3 applyInverse(Vec3 p) const { return rotation.conjugate().rotate(p - position); }
    Vec3 rotate(Vec3 d) const { return rotation.rotate(d); }
    Vec3 rotateInverse(Vec3 d) const { return rotation.conjugate().rotate(d); }
    Pose inverse() const {
        Quat c = rotation.conjugate();
        return {c.rotate(-position), c};
    }
    Pose operator*(const Pose &child) const { return {apply(child.position), (rotation * child.rotation).normalized()}; }
};

inline Pose relativePose(const Pose &from, const Pose &to) { return from.inverse() * to; }

inline Quat integrateRotation(Quat q, Vec3 omega, float dt) {
    Quat spin{omega.x, omega.y, omega.z, 0};
    Quat d = spin * q;
    float h = 0.5f * dt;
    return Quat{q.x + d.x * h, q.y + d.y * h, q.z + d.z * h, q.w + d.w * h}.normalized();
}

inline float quatDot(Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

inline Vec3 rotationError(Quat q) {
    if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
    return Vec3{q.x, q.y, q.z} * 2.0f;
}

inline Bounds3 boundsOf(Vec3 a, Vec3 b) {
    Bounds3 r;
    r.include(a);
    r.include(b);
    return r;
}
inline Bounds3 expanded(const Bounds3 &b, float margin) {
    return {b.lower - Vec3{margin, margin, margin}, b.upper + Vec3{margin, margin, margin}};
}
inline Bounds3 expanded(const Bounds3 &b, Vec3 margin) { return {b.lower - margin, b.upper + margin}; }
inline Bounds3 swept(const Bounds3 &b, Vec3 translation) {
    Bounds3 r = b;
    r.include(Bounds3{b.lower + translation, b.upper + translation});
    return r;
}
inline bool encloses(const Bounds3 &outer, const Bounds3 &inner) {
    return outer.lower.x <= inner.lower.x && outer.lower.y <= inner.lower.y && outer.lower.z <= inner.lower.z &&
           outer.upper.x >= inner.upper.x && outer.upper.y >= inner.upper.y && outer.upper.z >= inner.upper.z;
}
inline float surfaceArea(const Bounds3 &b) {
    Vec3 e = b.upper - b.lower;
    return 2.0f * (e.x * e.y + e.y * e.z + e.z * e.x);
}
inline Bounds3 joined(const Bounds3 &a, const Bounds3 &b) {
    Bounds3 r = a;
    r.include(b);
    return r;
}
inline Bounds3 transformedBounds(const Bounds3 &local, const Pose &pose) {
    Vec3 centre = pose.apply(local.centre());
    Vec3 half = local.extent() * 0.5f;
    Mat3 r = Mat3::rotation(pose.rotation);
    Vec3 e{std::fabs(r.c0.x) * half.x + std::fabs(r.c1.x) * half.y + std::fabs(r.c2.x) * half.z,
           std::fabs(r.c0.y) * half.x + std::fabs(r.c1.y) * half.y + std::fabs(r.c2.y) * half.z,
           std::fabs(r.c0.z) * half.x + std::fabs(r.c1.z) * half.y + std::fabs(r.c2.z) * half.z};
    return {centre - e, centre + e};
}

inline std::optional<float> slabs(const Bounds3 &b, Vec3 origin, Vec3 inverseDirection, float maxT) {
    float t0 = 0, t1 = maxT;
    for (int axis = 0; axis < 3; ++axis) {
        float o = component(origin, axis), inv = component(inverseDirection, axis);
        float a = (component(b.lower, axis) - o) * inv;
        float c = (component(b.upper, axis) - o) * inv;
        if (std::isnan(a)) a = -INFINITY;
        if (std::isnan(c)) c = INFINITY;
        if (a > c) std::swap(a, c);
        t0 = std::max(t0, a);
        t1 = std::min(t1, c);
        if (t0 > t1) return std::nullopt;
    }
    return t0;
}

inline Vec3 reciprocal(Vec3 d) {
    auto inv = [](float v) { return v != 0 ? 1.0f / v : (std::signbit(v) ? -INFINITY : INFINITY); };
    return {inv(d.x), inv(d.y), inv(d.z)};
}

}
