#include "camera.hpp"

#include <algorithm>
#include <cmath>

namespace numen::render {

Vec3 Camera::forward() const { return normalize(target - position); }
Vec3 Camera::right() const { return normalize(cross(forward(), up)); }
Vec3 Camera::trueUp() const { return cross(right(), forward()); }
Mat4 Camera::view() const { return Mat4::lookAt(position, target, up); }
Mat4 Camera::projection(float aspect, ClipDepth depth) const {
    return Mat4::perspective(verticalFov, aspect, nearPlane, farPlane, depth);
}
Mat4 Camera::viewProjection(float aspect, ClipDepth depth) const { return projection(aspect, depth) * view(); }

Ray Camera::ray(Vec2 ndc, float aspect) const {
    float t = std::tan(verticalFov * 0.5f);
    Vec3 d = forward() + right() * (ndc.x * t * aspect) + trueUp() * (ndc.y * t);
    return {position, normalize(d)};
}

Mat4 orthographic(float halfWidth, float halfHeight, float nearPlane, float farPlane, ClipDepth depth) {
    Mat4 r;
    r.at(0, 0) = 1 / halfWidth;
    r.at(1, 1) = 1 / halfHeight;
    if (depth == ClipDepth::ZeroToOne) {
        r.at(2, 2) = 1 / (nearPlane - farPlane);
        r.at(2, 3) = nearPlane / (nearPlane - farPlane);
    } else {
        r.at(2, 2) = 2 / (nearPlane - farPlane);
        r.at(2, 3) = (farPlane + nearPlane) / (nearPlane - farPlane);
    }
    return r;
}

Mat4 mirror(float height) {
    Mat4 r;
    r.at(1, 1) = -1;
    r.at(1, 3) = 2 * height;
    return r;
}

Vec3 mirror(Vec3 point, float height) { return {point.x, 2 * height - point.y, point.z}; }

void CameraPath::add(Vec3 position, Vec3 target, float verticalFov) { keys.push_back({position, target, verticalFov}); }

namespace {

Vec3 spline(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float t) {
    float t2 = t * t, t3 = t2 * t;
    return (b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * t2 + (b * 3 - a - c * 3 + d) * t3) * 0.5f;
}

}

Camera CameraPath::sample(float time, const Camera &base) const {
    Camera out = base;
    if (keys.empty()) return out;
    if (keys.size() == 1) {
        out.position = keys[0].position;
        out.target = keys[0].target;
        out.verticalFov = keys[0].verticalFov;
        return out;
    }
    auto n = static_cast<long>(keys.size());
    long spans = loop ? n : n - 1;
    float length = duration > 0 ? duration : 1;
    float u = time / length;
    u = loop ? u - std::floor(u) : std::clamp(u, 0.0f, 1.0f);
    float position = u * static_cast<float>(spans);
    long i = std::min(static_cast<long>(position), spans - 1);
    float t = position - static_cast<float>(i);
    auto key = [&](long j) -> const CameraKey & {
        if (loop) return keys[static_cast<std::size_t>(((j % n) + n) % n)];
        return keys[static_cast<std::size_t>(std::clamp(j, 0L, n - 1))];
    };
    const CameraKey &a = key(i - 1), &b = key(i), &c = key(i + 1), &d = key(i + 2);
    out.position = spline(a.position, b.position, c.position, d.position, t);
    out.target = spline(a.target, b.target, c.target, d.target, t);
    out.verticalFov = b.verticalFov + (c.verticalFov - b.verticalFov) * t;
    return out;
}

}
