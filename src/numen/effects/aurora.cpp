#include "aurora.hpp"
#include "volume.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

namespace {

float smoothstep(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

struct Frame {
    Vec2 along;
    Vec2 across;
};

Frame frameOf(const Aurora &a) { return {{std::cos(a.heading), std::sin(a.heading)}, {-std::sin(a.heading), std::cos(a.heading)}}; }

float slopeOf(const Aurora &a, int i, float along, float time) {
    float k = static_cast<float>(i);
    return a.sway * a.waviness * std::cos(along * a.waviness + time * a.drift + k * 1.7f) +
           a.fold * a.foldScale * std::cos(along * a.foldScale - time * a.drift * 3.1f + k * 2.3f);
}

Vec3 colourAt(const Aurora &a, float h) {
    Vec3 c = a.low * std::exp(-h * 4) + a.high * (smoothstep(0.25f, 0.9f, h) * 0.6f) + a.fringe * (std::exp(-h / 0.015f) * 0.6f);
    return c * (smoothstep(0.0f, 0.035f, h) * std::exp(-h * a.decay));
}

float strength(const Aurora &a, int i, float along, float time) {
    float k = static_cast<float>(i);
    float rays = 0.5f + 0.5f * noise3({along * a.rayScale, time * a.raySpeed, k * 3.7f});
    rays = 0.25f + 0.75f * rays * rays * rays;
    float activity = 0.55f + 0.45f * std::sin(along * 0.00007f + time * 0.03f + k);
    float pulse = 1 + a.pulse * std::sin(time * 0.7f + along * 0.0004f + k * 0.9f);
    float ends = smoothstep(a.reach, a.reach * 0.6f, std::fabs(along));
    return rays * activity * pulse * ends * a.brightness;
}

}

float curtainAcross(const Aurora &a, int i, float along, float time) {
    float k = static_cast<float>(i);
    float base = (k - static_cast<float>(a.curtains - 1) * 0.5f) * a.spacing;
    return base + a.sway * std::sin(along * a.waviness + time * a.drift + k * 1.7f) +
           a.fold * std::sin(along * a.foldScale - time * a.drift * 3.1f + k * 2.3f) +
           a.fold * 0.5f * noise3({along * a.foldScale * 0.5f, time * a.drift * 2, k * 5.1f});
}

float sheetDistance(const Aurora &a, int i, Vec3 p, float time) {
    Frame f = frameOf(a);
    Vec2 q{p.x - a.centre.x, p.z - a.centre.y};
    float along = dot(q, f.along), across = dot(q, f.across);
    float slope = slopeOf(a, i, along, time);
    return std::fabs(across - curtainAcross(a, i, along, time)) / std::sqrt(1 + slope * slope);
}

Vec3 emission(const Aurora &a, Vec3 p, float time) {
    float h = (p.y - a.bottom) / std::max(a.top - a.bottom, 1.0f);
    if (h < 0 || h > 1) return {};
    Frame f = frameOf(a);
    Vec2 q{p.x - a.centre.x, p.z - a.centre.y};
    float along = dot(q, f.along);
    Vec3 total;
    for (int i = 0; i < std::min(a.curtains, kMaxCurtains); ++i) {
        float d = sheetDistance(a, i, p, time) / std::max(a.width, 1.0f);
        float sheet = std::exp(-d * d);
        if (sheet < 1e-4f) continue;
        total += colourAt(a, h) * (sheet * strength(a, i, along, time));
    }
    return total;
}

Vec3 radiance(const Aurora &a, const Ray &ray, float time) {
    if (ray.direction.y <= 0.002f) return {};
    float t0 = std::max((a.bottom - ray.origin.y) / ray.direction.y, 0.0f);
    float t1 = (a.top - ray.origin.y) / ray.direction.y;
    if (t1 <= t0) return {};
    float flat = std::sqrt(ray.direction.x * ray.direction.x + ray.direction.z * ray.direction.z);
    if (flat > 1e-4f) t1 = std::min(t1, t0 + 2.5f * a.reach / flat);
    Frame f = frameOf(a);
    Vec3 total;
    int steps = std::max(a.steps, 2);
    for (int i = 0; i < std::min(a.curtains, kMaxCurtains); ++i) {
        float previousT = t0, previous = 0;
        for (int s = 0; s <= steps; ++s) {
            float t = t0 + (t1 - t0) * static_cast<float>(s) / static_cast<float>(steps);
            Vec3 p = ray.at(t);
            Vec2 q{p.x - a.centre.x, p.z - a.centre.y};
            float along = dot(q, f.along);
            float side = dot(q, f.across) - curtainAcross(a, i, along, time);
            if (s > 0 && (side > 0) != (previous > 0)) {
                float cut = previousT + (t - previousT) * previous / (previous - side);
                Vec3 at = ray.at(cut);
                Vec2 qa{at.x - a.centre.x, at.z - a.centre.y};
                float alongAt = dot(qa, f.along);
                float slope = slopeOf(a, i, alongAt, time);
                Vec2 normal2 = f.across - f.along * slope;
                float scale = 1 / std::sqrt(dot(normal2, normal2));
                float facing = std::fabs(ray.direction.x * normal2.x + ray.direction.z * normal2.y) * scale;
                float h = (at.y - a.bottom) / std::max(a.top - a.bottom, 1.0f);
                total += colourAt(a, h) * (strength(a, i, alongAt, time) / std::max(facing, 0.08f));
            }
            previousT = t;
            previous = side;
        }
    }
    return total;
}

void pack(const Aurora &a, float *out) {
    const float values[kAuroraFloats] = {
        a.centre.x, a.centre.y, a.heading, static_cast<float>(std::min(a.curtains, kMaxCurtains)),
        a.bottom, a.top, a.reach, a.spacing,
        a.width, a.sway, a.waviness, a.fold,
        a.foldScale, a.drift, a.rayScale, a.raySpeed,
        a.decay, a.brightness, a.pulse, static_cast<float>(a.steps),
        a.low.x, a.low.y, a.low.z, 0,
        a.high.x, a.high.y, a.high.z, 0,
        a.fringe.x, a.fringe.y, a.fringe.z, static_cast<float>(a.seed & 0xFFFFFFu),
    };
    std::fill(out, out + kAuroraFloats, 0.0f);
    std::copy(values, values + 32, out);
}

}
