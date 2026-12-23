#pragma once

#include "math.hpp"

#include <cmath>

namespace numen::scene {

enum class LightKind { Directional, Point, Spot, Area };
enum class AreaShape { Rectangle, Disc };

struct Light {
    LightKind kind = LightKind::Point;
    Vec3 colour{1, 1, 1};
    float intensity = 1;
    float range = INFINITY;
    float innerConeAngle = 0;
    float outerConeAngle = kPi / 4;
    AreaShape shape = AreaShape::Rectangle;
    Vec2 size{1, 1};
    bool twoSided = false;
    bool castsShadows = true;

    float distanceAttenuation(float distance) const;
    float coneAttenuation(float cosineToAxis) const;
    float area() const;
    bool operator==(const Light &) const = default;
};

Vec3 lightDirection(const Mat4 &lightWorld);
Vec3 lightAt(const Light &light, const Mat4 &lightWorld, Vec3 point);

}
