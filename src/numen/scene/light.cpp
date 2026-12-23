#include "scene/light.hpp"

#include <algorithm>

namespace numen::scene {

float Light::distanceAttenuation(float distance) const {
    if (kind == LightKind::Directional) return 1;
    float d = std::max(distance, 1e-4f);
    float inverseSquare = 1 / (d * d);
    if (!std::isfinite(range) || range <= 0) return inverseSquare;
    float ratio = d / range;
    float window = std::clamp(1 - ratio * ratio * ratio * ratio, 0.0f, 1.0f);
    return window * window * inverseSquare;
}

float Light::coneAttenuation(float cosineToAxis) const {
    if (kind != LightKind::Spot) return 1;
    float cosOuter = std::cos(outerConeAngle);
    float cosInner = std::cos(innerConeAngle);
    float scale = 1 / std::max(cosInner - cosOuter, 1e-4f);
    float t = std::clamp((cosineToAxis - cosOuter) * scale, 0.0f, 1.0f);
    return t * t;
}

float Light::area() const {
    if (kind != LightKind::Area) return 0;
    if (shape == AreaShape::Disc) return kPi * size.x * size.y * 0.25f;
    return size.x * size.y;
}

Vec3 lightDirection(const Mat4 &lightWorld) { return normalize(lightWorld.transformDirection({0, 0, -1})); }

Vec3 lightAt(const Light &light, const Mat4 &lightWorld, Vec3 point) {
    Vec3 radiance = light.colour * light.intensity;
    if (light.kind == LightKind::Directional) return radiance;
    Vec3 position{lightWorld.at(0, 3), lightWorld.at(1, 3), lightWorld.at(2, 3)};
    Vec3 toPoint = point - position;
    float d = length(toPoint);
    Vec3 axis = lightDirection(lightWorld);
    float cosine = d > 0 ? dot(toPoint / d, axis) : 1;
    float factor = light.distanceAttenuation(d);
    if (light.kind == LightKind::Spot) factor *= light.coneAttenuation(cosine);
    if (light.kind == LightKind::Area) {
        float facing = light.twoSided ? std::fabs(cosine) : std::max(cosine, 0.0f);
        factor *= light.area() * facing;
    }
    return radiance * factor;
}

}
