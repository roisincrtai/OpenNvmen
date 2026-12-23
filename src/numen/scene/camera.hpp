#pragma once

#include "math.hpp"
#include "scene/spatial.hpp"

#include <cmath>

namespace numen::scene {

enum class Projection { Perspective, Orthographic };

struct Camera {
    Projection projection = Projection::Perspective;
    float verticalFov = 1.0f;
    float orthographicHeight = 10.0f;
    float nearPlane = 0.1f;
    float farPlane = 1000.0f;
    float aspect = 16.0f / 9.0f;

    Mat4 projectionMatrix(ClipDepth depth) const;
    Frustum frustum(const Mat4 &cameraWorld, ClipDepth depth) const;
    bool operator==(const Camera &) const = default;
};

Mat4 viewMatrix(const Mat4 &cameraWorld);
Ray viewRay(const Camera &camera, const Mat4 &cameraWorld, float x, float y);

}
