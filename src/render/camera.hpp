#pragma once

#include "math.hpp"

#include <vector>

namespace numen::render {

struct Camera {
    Vec3 position{0, 2, 10};
    Vec3 target{0, 0, 0};
    Vec3 up{0, 1, 0};
    float verticalFov = 0.9f;
    float nearPlane = 0.5f;
    float farPlane = 20000;

    Vec3 forward() const;
    Vec3 right() const;
    Vec3 trueUp() const;
    Mat4 view() const;
    Mat4 projection(float aspect, ClipDepth depth) const;
    Mat4 viewProjection(float aspect, ClipDepth depth) const;
    Ray ray(Vec2 ndc, float aspect) const;
};

Mat4 orthographic(float halfWidth, float halfHeight, float nearPlane, float farPlane, ClipDepth depth);
Mat4 mirror(float height);
Vec3 mirror(Vec3 point, float height);

struct CameraKey {
    Vec3 position;
    Vec3 target;
    float verticalFov = 0.9f;
};

struct CameraPath {
    std::vector<CameraKey> keys;
    float duration = 60;
    bool loop = true;

    void add(Vec3 position, Vec3 target, float verticalFov);
    bool empty() const { return keys.empty(); }
    Camera sample(float time, const Camera &base) const;
};

}
