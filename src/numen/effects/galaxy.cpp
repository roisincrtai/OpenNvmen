#include "galaxy.hpp"
#include "particles.hpp"
#include "volume.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

float orbitAngle(const Galaxy &g, float orbit) { return orbit * g.twist; }

float angularSpeed(const Galaxy &g, float orbit) { return g.speed / std::max(orbit, g.coreRadius * 0.5f) * 0.001f; }

Star star(const Galaxy &g, std::uint32_t id, float time) {
    std::uint32_t seed = g.seed & 0xFFFFFFu;
    float u1 = random(seed, id, 0, 60), u2 = random(seed, id, 0, 61), u3 = random(seed, id, 0, 62);
    float u4 = random(seed, id, 0, 63), u5 = random(seed, id, 0, 64), u6 = random(seed, id, 0, 65);
    Star s;
    bool bulge = u6 < g.bulgeShare;
    float t = time * g.timeScale;
    if (bulge) {
        float r = std::min(g.coreRadius * std::sqrt(u1) / std::max(1 - std::sqrt(u1) * 0.85f, 0.15f) * 0.5f, g.coreRadius * 1.8f);
        float cosTheta = 2 * u2 - 1, sinTheta = std::sqrt(std::max(1 - cosTheta * cosTheta, 0.0f));
        float phi = 2 * kPi * u3 + angularSpeed(g, r) * t;
        s.position = {r * sinTheta * std::cos(phi), r * cosTheta * 0.6f, r * sinTheta * std::sin(phi)};
        s.orbit = r;
        float warm = 0.7f + 0.3f * u4;
        s.colour = g.oldColour * warm;
        s.size = 0.6f + 1.2f * u5 * u5;
    } else {
        float a = -g.diskScale * std::log(std::max(u1 * u2, 1e-7f)) * 0.5f;
        a = std::min(a, g.radius * 1.1f);
        float b = a * (1 - g.eccentricity * std::clamp(a / (g.coreRadius * 2), 0.0f, 1.0f));
        float m = 2 * kPi * u3 + angularSpeed(g, a) * t;
        float tilt = orbitAngle(g, a);
        float x = a * std::cos(m), z = b * std::sin(m);
        float ct = std::cos(tilt), st = std::sin(tilt);
        float spreadY = g.thickness * (1 - 0.6f * std::clamp(a / g.radius, 0.0f, 1.0f));
        float gy = (u4 + u5 + random(seed, id, 0, 66) - 1.5f) * 2;
        s.position = {x * ct - z * st, gy * spreadY, x * st + z * ct};
        s.orbit = a;
        float arm = armDensity(g, s.position);
        float young = std::clamp(arm * 1.4f - 0.2f, 0.0f, 1.0f) * random(seed, id, 0, 67);
        s.colour = g.oldColour + (g.youngColour - g.oldColour) * young;
        s.size = 0.5f + 1.5f * young + 0.8f * u5 * u5 * u5;
    }
    s.colour = s.colour * g.brightness;
    return s;
}

float armDensity(const Galaxy &g, Vec3 p) {
    float r = std::sqrt(p.x * p.x + p.z * p.z);
    if (r < 1) return 0;
    float angle = std::atan2(p.z, p.x) - orbitAngle(g, r);
    float wave = 0.5f + 0.5f * std::cos(2 * angle);
    float crowd = std::pow(wave, 4.0f);
    float fade = std::exp(-r / (g.diskScale * 1.6f)) * std::clamp((r - g.coreRadius * 0.6f) / g.coreRadius, 0.0f, 1.0f);
    return std::clamp(crowd * fade * 1.6f, 0.0f, 1.0f);
}

float dust(const Galaxy &g, Vec3 p) {
    float r = std::sqrt(p.x * p.x + p.z * p.z);
    if (r < 1 || r > g.radius * 1.1f) return 0;
    float angle = std::atan2(p.z, p.x) - orbitAngle(g, r) + g.lag;
    float lane = 0.5f + 0.5f * std::cos(2 * angle);
    float narrow = std::pow(lane, 1 / std::max(g.dustWidth, 0.02f) * 2);
    float height = std::exp(-(p.y * p.y) / (2 * g.thickness * g.thickness * 0.25f));
    float clumps = 0.5f + 0.5f * fbm3(p * (1.0f / 900), 4);
    float fade = std::exp(-r / (g.diskScale * 1.8f)) * std::clamp((r - g.coreRadius * 0.4f) / g.coreRadius, 0.0f, 1.0f);
    return narrow * height * clumps * fade * g.dustDensity;
}

void pack(const Galaxy &g, float *out) {
    const float values[kGalaxyFloats] = {
        static_cast<float>(g.seed & 0xFFFFFFu), static_cast<float>(g.stars), g.radius, g.diskScale,
        g.coreRadius, g.bulgeShare, g.thickness, g.eccentricity,
        g.twist, g.speed, g.timeScale, g.dustDensity,
        g.dustWidth, g.lag, g.brightness, 0,
        g.youngColour.x, g.youngColour.y, g.youngColour.z, 0,
        g.oldColour.x, g.oldColour.y, g.oldColour.z, 0,
        g.nebulaColour.x, g.nebulaColour.y, g.nebulaColour.z, 0,
        0, 0, 0, 0,
    };
    std::copy(values, values + kGalaxyFloats, out);
}

}
