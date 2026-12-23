#include "volume.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

namespace {

float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }

float smoothstep(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float maxRadius(const Volume &v) {
    float most = 0;
    for (int i = 0; i <= 64; ++i) most = std::max(most, radiusAt(v, v.height * static_cast<float>(i) / 64));
    return most;
}

}

float lattice(std::int32_t x, std::int32_t y, std::int32_t z) {
    std::uint32_t h = mix(static_cast<std::uint32_t>(x) * 73856093u ^ mix(static_cast<std::uint32_t>(y) * 19349663u ^ mix(static_cast<std::uint32_t>(z) * 83492791u)));
    return static_cast<float>(h >> 8) * (1.0f / 16777216.0f);
}

float noise3(Vec3 p) {
    float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    auto x = static_cast<std::int32_t>(fx), y = static_cast<std::int32_t>(fy), z = static_cast<std::int32_t>(fz);
    float u = fade(p.x - fx), v = fade(p.y - fy), w = fade(p.z - fz);
    float a = lattice(x, y, z), b = lattice(x + 1, y, z), c = lattice(x, y + 1, z), d = lattice(x + 1, y + 1, z);
    float e = lattice(x, y, z + 1), f = lattice(x + 1, y, z + 1), g = lattice(x, y + 1, z + 1), h = lattice(x + 1, y + 1, z + 1);
    float near = (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
    float far = (e + (f - e) * u) + ((g + (h - g) * u) - (e + (f - e) * u)) * v;
    return (near + (far - near) * w) * 2 - 1;
}

float fbm3(Vec3 p, int octaves) {
    float sum = 0, amplitude = 0.5f, total = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += noise3(p) * amplitude;
        total += amplitude;
        p = Vec3{p.x * 2.03f + 17.1f, p.y * 2.03f - 9.3f, p.z * 2.03f + 5.7f};
        amplitude *= 0.5f;
    }
    return total > 0 ? sum / total : 0;
}

float radiusAt(const Volume &v, float height) {
    if (v.height <= 0) return 0;
    float t = std::clamp(height / v.height, 0.0f, 1.0f);
    switch (v.form) {
    case Form::Ellipsoid: {
        float k = 2 * t - 1;
        return v.radius * std::sqrt(std::max(1 - k * k, 0.0f));
    }
    case Form::Plume: {
        float r = v.radius + (v.topRadius - v.radius) * std::pow(t, v.curve);
        return r * std::sqrt(std::clamp((1 - t) / 0.18f, 0.0f, 1.0f));
    }
    case Form::Tower: {
        float r = v.radius * (1 + 0.15f * std::sin(t * kPi)) + v.anvil * v.topRadius * smoothstep(0.68f, 0.94f, t);
        return r * std::sqrt(std::clamp((1 - t) / 0.06f, 0.0f, 1.0f));
    }
    }
    return 0;
}

float coverage(const Volume &v, Vec3 p) {
    Vec3 local = p - v.base;
    if (local.y < 0 || local.y > v.height || p.y < v.floor) return 0;
    float r = radiusAt(v, local.y);
    if (r <= 1e-3f) return 0;
    float dx = local.x - v.lean.x * local.y, dz = local.z - v.lean.z * local.y;
    float d = std::sqrt(dx * dx + dz * dz) / r;
    float bottom = std::clamp(local.y / std::max(v.height * 0.04f, 1e-3f), 0.0f, 1.0f);
    return smoothstep(1.0f, 0.65f, d) * bottom;
}

float density(const Volume &v, Vec3 p, float time) {
    float c = coverage(v, p);
    if (c <= 0) return 0;
    Vec3 local = p - v.base;
    Vec3 q = (local - v.drift * time) * v.noiseScale;
    q.y -= v.billow * time * v.noiseScale;
    if (v.swirl != 0) {
        float angle = v.swirl * local.y / std::max(v.height, 1.0f);
        float cs = std::cos(angle), sn = std::sin(angle);
        q = Vec3{q.x * cs - q.z * sn, q.y, q.x * sn + q.z * cs};
    }
    float n = 0.5f + 0.5f * fbm3(q, v.octaves);
    float d = std::clamp((c - v.erosion * (1 - n)) / std::max(1 - 0.5f * v.erosion, 0.05f), 0.0f, 1.0f);
    return d * (0.4f + 0.6f * n) * v.density;
}

Bounds3 bounds(const Volume &v) {
    float r = maxRadius(v);
    Bounds3 b;
    b.include(v.base + Vec3{-r, 0, -r});
    b.include(v.base + Vec3{r, 0, r});
    Vec3 top = v.base + Vec3{v.lean.x * v.height, v.height, v.lean.z * v.height};
    b.include(top + Vec3{-r, 0, -r});
    b.include(top + Vec3{r, 0, r});
    return b;
}

bool enter(const Volume &v, const Ray &ray, float &near, float &far) {
    Bounds3 b = bounds(v);
    near = 0;
    far = INFINITY;
    const float origin[3] = {ray.origin.x, ray.origin.y, ray.origin.z};
    const float direction[3] = {ray.direction.x, ray.direction.y, ray.direction.z};
    const float lower[3] = {b.lower.x, b.lower.y, b.lower.z};
    const float upper[3] = {b.upper.x, b.upper.y, b.upper.z};
    for (int axis = 0; axis < 3; ++axis) {
        if (std::fabs(direction[axis]) < 1e-8f) {
            if (origin[axis] < lower[axis] || origin[axis] > upper[axis]) return false;
            continue;
        }
        float t1 = (lower[axis] - origin[axis]) / direction[axis];
        float t2 = (upper[axis] - origin[axis]) / direction[axis];
        near = std::max(near, std::min(t1, t2));
        far = std::min(far, std::max(t1, t2));
    }
    return far > near;
}

float transmittance(const Volume &v, const Ray &ray, float distance, float time, int steps) {
    float near = 0, far = 0;
    if (!enter(v, ray, near, far)) return 1;
    far = std::min(far, distance);
    if (far <= near || steps <= 0) return 1;
    float step = (far - near) / static_cast<float>(steps);
    float depth = 0;
    for (int i = 0; i < steps; ++i) depth += density(v, ray.at(near + (static_cast<float>(i) + 0.5f) * step), time) * step;
    return std::exp(-depth);
}

void pack(const Volume &v, float *out) {
    Bounds3 b = bounds(v);
    const float values[kVolumeFloats] = {
        v.base.x, v.base.y, v.base.z, static_cast<float>(v.form),
        v.radius, v.height, v.topRadius, v.curve,
        v.anvil, v.density, v.noiseScale, v.erosion,
        v.drift.x, v.drift.y, v.drift.z, v.billow,
        v.albedo.x, v.albedo.y, v.albedo.z, v.ambient,
        v.glow.x, v.glow.y, v.glow.z, v.glowHeight,
        v.flash.x, v.flash.y, v.flash.z, v.flashStrength,
        v.flashColour.x, v.flashColour.y, v.flashColour.z, v.flashRadius,
        v.sunlight, v.forward, static_cast<float>(v.steps), static_cast<float>(v.lightSteps),
        static_cast<float>(v.octaves), v.swirl, v.floor, maxRadius(v),
        b.lower.x, b.lower.y, b.lower.z, 0,
        b.upper.x, b.upper.y, b.upper.z, 0,
        v.lean.x, v.lean.y, v.lean.z, 0,
    };
    std::fill(out, out + kVolumeFloats, 0.0f);
    std::copy(values, values + 52, out);
}

}
