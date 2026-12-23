#pragma once

#include <array>
#include <cmath>
#include <optional>
#include <utility>

namespace numen {

constexpr float kPi = 3.14159265358979323846f;

struct Vec2 {
    float x = 0, y = 0;
    constexpr Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2 operator*(float s) const { return {x * s, y * s}; }
    constexpr bool operator==(const Vec2 &) const = default;
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
    constexpr Vec3 operator+(Vec3 o) const { return {x + o.x, y + o.y, z + o.z}; }
    constexpr Vec3 operator-(Vec3 o) const { return {x - o.x, y - o.y, z - o.z}; }
    constexpr Vec3 operator-() const { return {-x, -y, -z}; }
    constexpr Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    constexpr Vec3 operator*(Vec3 o) const { return {x * o.x, y * o.y, z * o.z}; }
    constexpr Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    constexpr Vec3 &operator+=(Vec3 o) { return *this = *this + o; }
    constexpr bool operator==(const Vec3 &) const = default;
};

struct Vec4 {
    float x = 0, y = 0, z = 0, w = 0;
    constexpr Vec4 operator+(Vec4 o) const { return {x + o.x, y + o.y, z + o.z, w + o.w}; }
    constexpr Vec4 operator*(float s) const { return {x * s, y * s, z * s, w * s}; }
    constexpr Vec3 xyz() const { return {x, y, z}; }
    constexpr bool operator==(const Vec4 &) const = default;
};

constexpr float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
constexpr float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr float dot(Vec4 a, Vec4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
constexpr Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec2 v) { return std::sqrt(dot(v, v)); }
inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(Vec3 v) {
    float l = length(v);
    return l > 0 ? v / l : Vec3{};
}
constexpr Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
constexpr Vec3 min(Vec3 a, Vec3 b) { return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z}; }
constexpr Vec3 max(Vec3 a, Vec3 b) { return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z}; }

inline bool near(float a, float b, float tolerance = 1e-5f) { return std::fabs(a - b) <= tolerance; }
inline bool near(Vec3 a, Vec3 b, float tolerance = 1e-5f) {
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance);
}

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;

    static Quat axisAngle(Vec3 axis, float radians) {
        Vec3 a = normalize(axis);
        float s = std::sin(radians * 0.5f);
        return {a.x * s, a.y * s, a.z * s, std::cos(radians * 0.5f)};
    }
    constexpr Quat operator*(Quat o) const {
        return {w * o.x + x * o.w + y * o.z - z * o.y,
                w * o.y - x * o.z + y * o.w + z * o.x,
                w * o.z + x * o.y - y * o.x + z * o.w,
                w * o.w - x * o.x - y * o.y - z * o.z};
    }
    constexpr Quat conjugate() const { return {-x, -y, -z, w}; }
    constexpr Vec3 rotate(Vec3 v) const {
        Vec3 q{x, y, z};
        Vec3 t = cross(q, v) * 2.0f;
        return v + t * w + cross(q, t);
    }
    Quat normalized() const {
        float l = std::sqrt(x * x + y * y + z * z + w * w);
        return l > 0 ? Quat{x / l, y / l, z / l, w / l} : Quat{};
    }
};

inline Quat slerp(Quat a, Quat b, float t) {
    float c = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (c < 0) {
        b = {-b.x, -b.y, -b.z, -b.w};
        c = -c;
    }
    if (c > 0.9995f) {
        return Quat{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t}.normalized();
    }
    float angle = std::acos(c);
    float s = std::sin(angle);
    float wa = std::sin((1 - t) * angle) / s;
    float wb = std::sin(t * angle) / s;
    return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb};
}

enum class ClipDepth { ZeroToOne, MinusOneToOne };

struct Mat4 {
    std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    constexpr float &at(int row, int column) { return m[column * 4 + row]; }
    constexpr float at(int row, int column) const { return m[column * 4 + row]; }

    static constexpr Mat4 identity() { return {}; }
    static constexpr Mat4 translation(Vec3 t) {
        Mat4 r;
        r.at(0, 3) = t.x;
        r.at(1, 3) = t.y;
        r.at(2, 3) = t.z;
        return r;
    }
    static constexpr Mat4 scale(Vec3 s) {
        Mat4 r;
        r.at(0, 0) = s.x;
        r.at(1, 1) = s.y;
        r.at(2, 2) = s.z;
        return r;
    }
    static constexpr Mat4 rotation(Quat q) {
        Mat4 r;
        float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
        float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
        float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
        r.at(0, 0) = 1 - 2 * (yy + zz);
        r.at(0, 1) = 2 * (xy - wz);
        r.at(0, 2) = 2 * (xz + wy);
        r.at(1, 0) = 2 * (xy + wz);
        r.at(1, 1) = 1 - 2 * (xx + zz);
        r.at(1, 2) = 2 * (yz - wx);
        r.at(2, 0) = 2 * (xz - wy);
        r.at(2, 1) = 2 * (yz + wx);
        r.at(2, 2) = 1 - 2 * (xx + yy);
        return r;
    }
    static Mat4 perspective(float verticalRadians, float aspect, float nearPlane, float farPlane, ClipDepth depth) {
        Mat4 r;
        float f = 1.0f / std::tan(verticalRadians * 0.5f);
        r.at(0, 0) = f / aspect;
        r.at(1, 1) = f;
        r.at(3, 2) = -1;
        r.at(3, 3) = 0;
        if (depth == ClipDepth::ZeroToOne) {
            r.at(2, 2) = farPlane / (nearPlane - farPlane);
            r.at(2, 3) = nearPlane * farPlane / (nearPlane - farPlane);
        } else {
            r.at(2, 2) = (farPlane + nearPlane) / (nearPlane - farPlane);
            r.at(2, 3) = 2 * nearPlane * farPlane / (nearPlane - farPlane);
        }
        return r;
    }
    static Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) {
        Vec3 f = normalize(target - eye);
        Vec3 s = normalize(cross(f, up));
        Vec3 u = cross(s, f);
        Mat4 r;
        r.at(0, 0) = s.x;
        r.at(0, 1) = s.y;
        r.at(0, 2) = s.z;
        r.at(1, 0) = u.x;
        r.at(1, 1) = u.y;
        r.at(1, 2) = u.z;
        r.at(2, 0) = -f.x;
        r.at(2, 1) = -f.y;
        r.at(2, 2) = -f.z;
        r.at(0, 3) = -dot(s, eye);
        r.at(1, 3) = -dot(u, eye);
        r.at(2, 3) = dot(f, eye);
        return r;
    }

    constexpr Mat4 operator*(const Mat4 &o) const {
        Mat4 r;
        for (int row = 0; row < 4; ++row) {
            for (int column = 0; column < 4; ++column) {
                float sum = 0;
                for (int k = 0; k < 4; ++k) sum += at(row, k) * o.at(k, column);
                r.at(row, column) = sum;
            }
        }
        return r;
    }
    constexpr Vec4 operator*(Vec4 v) const {
        return {at(0, 0) * v.x + at(0, 1) * v.y + at(0, 2) * v.z + at(0, 3) * v.w,
                at(1, 0) * v.x + at(1, 1) * v.y + at(1, 2) * v.z + at(1, 3) * v.w,
                at(2, 0) * v.x + at(2, 1) * v.y + at(2, 2) * v.z + at(2, 3) * v.w,
                at(3, 0) * v.x + at(3, 1) * v.y + at(3, 2) * v.z + at(3, 3) * v.w};
    }
    constexpr Vec3 transformPoint(Vec3 p) const {
        Vec4 r = *this * Vec4{p.x, p.y, p.z, 1};
        return r.w != 0 ? Vec3{r.x / r.w, r.y / r.w, r.z / r.w} : r.xyz();
    }
    constexpr Vec3 transformDirection(Vec3 d) const { return (*this * Vec4{d.x, d.y, d.z, 0}).xyz(); }
    constexpr Mat4 transposed() const {
        Mat4 r;
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 4; ++column) r.at(row, column) = at(column, row);
        return r;
    }

    std::optional<Mat4> inverse() const {
        const auto &a = m;
        std::array<float, 16> inv{};
        inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
        inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
        inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
        inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
        inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
        inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
        inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
        inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
        inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
        inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
        inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
        inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
        inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
        inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
        inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
        inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
        float det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
        if (std::fabs(det) < 1e-12f) return std::nullopt;
        Mat4 r;
        for (int i = 0; i < 16; ++i) r.m[i] = inv[i] / det;
        return r;
    }
};

struct Transform {
    Vec3 position;
    Quat rotation;
    Vec3 scale{1, 1, 1};

    constexpr Mat4 matrix() const { return Mat4::translation(position) * Mat4::rotation(rotation) * Mat4::scale(scale); }
    constexpr Transform operator*(const Transform &child) const {
        return {position + rotation.rotate(scale * child.position), rotation * child.rotation, scale * child.scale};
    }
};

struct Ray {
    Vec3 origin;
    Vec3 direction;
    constexpr Vec3 at(float t) const { return origin + direction * t; }
};

struct Bounds3 {
    Vec3 lower{INFINITY, INFINITY, INFINITY};
    Vec3 upper{-INFINITY, -INFINITY, -INFINITY};

    constexpr bool empty() const { return lower.x > upper.x || lower.y > upper.y || lower.z > upper.z; }
    constexpr void include(Vec3 p) {
        lower = min(lower, p);
        upper = max(upper, p);
    }
    constexpr void include(const Bounds3 &b) {
        lower = min(lower, b.lower);
        upper = max(upper, b.upper);
    }
    constexpr Vec3 centre() const { return (lower + upper) * 0.5f; }
    constexpr Vec3 extent() const { return upper - lower; }
    constexpr bool contains(Vec3 p) const {
        return p.x >= lower.x && p.x <= upper.x && p.y >= lower.y && p.y <= upper.y && p.z >= lower.z && p.z <= upper.z;
    }
    constexpr bool overlaps(const Bounds3 &b) const {
        return lower.x <= b.upper.x && upper.x >= b.lower.x && lower.y <= b.upper.y && upper.y >= b.lower.y &&
               lower.z <= b.upper.z && upper.z >= b.lower.z;
    }
    std::optional<float> hit(const Ray &ray, float nearest = 0, float farthest = INFINITY) const {
        const float origin[3] = {ray.origin.x, ray.origin.y, ray.origin.z};
        const float direction[3] = {ray.direction.x, ray.direction.y, ray.direction.z};
        const float low[3] = {lower.x, lower.y, lower.z};
        const float high[3] = {upper.x, upper.y, upper.z};
        for (int axis = 0; axis < 3; ++axis) {
            float inverse = 1.0f / direction[axis];
            float t0 = (low[axis] - origin[axis]) * inverse;
            float t1 = (high[axis] - origin[axis]) * inverse;
            if (inverse < 0) std::swap(t0, t1);
            nearest = t0 > nearest ? t0 : nearest;
            farthest = t1 < farthest ? t1 : farthest;
            if (farthest < nearest) return std::nullopt;
        }
        return nearest;
    }
};

}
