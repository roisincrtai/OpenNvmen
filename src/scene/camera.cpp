#include "scene/camera.hpp"

namespace numen::scene {

Mat4 Camera::projectionMatrix(ClipDepth depth) const {
    float n = nearPlane, f = farPlane;
    if (projection == Projection::Orthographic) {
        float halfHeight = orthographicHeight * 0.5f;
        float halfWidth = halfHeight * aspect;
        Mat4 r;
        r.at(0, 0) = 1 / halfWidth;
        r.at(1, 1) = 1 / halfHeight;
        if (depth == ClipDepth::ZeroToOne) {
            r.at(2, 2) = 1 / (n - f);
            r.at(2, 3) = n / (n - f);
        } else {
            r.at(2, 2) = 2 / (n - f);
            r.at(2, 3) = (f + n) / (n - f);
        }
        return r;
    }
    if (std::isfinite(f)) return Mat4::perspective(verticalFov, aspect, n, f, depth);
    Mat4 r;
    float focal = 1.0f / std::tan(verticalFov * 0.5f);
    r.at(0, 0) = focal / aspect;
    r.at(1, 1) = focal;
    r.at(2, 2) = -1;
    r.at(2, 3) = depth == ClipDepth::ZeroToOne ? -n : -2 * n;
    r.at(3, 2) = -1;
    r.at(3, 3) = 0;
    return r;
}

Frustum Camera::frustum(const Mat4 &cameraWorld, ClipDepth depth) const {
    return Frustum::fromMatrix(projectionMatrix(depth) * viewMatrix(cameraWorld), depth);
}

Mat4 viewMatrix(const Mat4 &cameraWorld) { return inverseOrIdentity(cameraWorld); }

Ray viewRay(const Camera &camera, const Mat4 &cameraWorld, float x, float y) {
    Vec3 origin, direction;
    if (camera.projection == Projection::Orthographic) {
        float halfHeight = camera.orthographicHeight * 0.5f;
        origin = {x * halfHeight * camera.aspect, y * halfHeight, 0};
        direction = {0, 0, -1};
    } else {
        float t = std::tan(camera.verticalFov * 0.5f);
        direction = normalize(Vec3{x * t * camera.aspect, y * t, -1});
    }
    return {cameraWorld.transformPoint(origin), normalize(cameraWorld.transformDirection(direction))};
}

}
