#include "light.hpp"

#include <algorithm>
#include <cmath>

namespace numen::render {

namespace {

constexpr Vec3 kRayleigh{0.0399f, 0.0937f, 0.2290f};
constexpr Vec3 kAerosol{0.0165f, 0.0217f, 0.0290f};

float smooth(float edge0, float edge1, float x) {
    float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

Vec3 exp3(Vec3 v) { return {std::exp(v.x), std::exp(v.y), std::exp(v.z)}; }
Vec3 mix(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

}

Vec3 Sun::direction() const {
    float c = std::cos(elevation);
    return {c * std::sin(azimuth), std::sin(elevation), c * std::cos(azimuth)};
}

float airMass(float elevation) {
    float degrees = std::max(elevation, -0.04f) * 180 / kPi;
    float s = std::sin(std::max(elevation, -0.04f));
    float mass = 1 / (std::max(s, 0.0f) + 0.50572f * std::pow(std::max(degrees + 6.07995f, 0.5f), -1.6364f));
    return std::min(mass, 40.0f);
}

Vec3 transmittance(float elevation, float turbidity) {
    Vec3 tau = kRayleigh + kAerosol * turbidity;
    return exp3(tau * -airMass(elevation));
}

Daylight daylightFor(const Sun &sun, const Atmosphere &atmosphere) {
    Daylight out;
    float e = sun.elevation;
    Vec3 tau = kRayleigh + kAerosol * atmosphere.turbidity;
    Vec3 sunLight = transmittance(e, atmosphere.turbidity);
    float above = smooth(-0.035f, 0.02f, e);
    out.sunRadiance = sunLight * (atmosphere.sunIntensity * above);
    float day = smooth(-0.2f, 0.25f, std::sin(e));
    float light = atmosphere.sunIntensity * atmosphere.brightness * (0.04f + 0.96f * day);
    Vec3 high = transmittance(std::max(e, 0.0f) * 0.5f + 0.35f, atmosphere.turbidity);
    Vec3 deep{std::pow(kRayleigh.x, 1.2f), std::pow(kRayleigh.y, 1.2f), std::pow(kRayleigh.z, 1.2f)};
    out.zenith = (deep * 0.62f + kAerosol * (atmosphere.turbidity * 0.06f)) * high * light;
    Vec3 low = transmittance(std::max(e, -0.02f) * 0.6f + 0.06f, atmosphere.turbidity);
    float peak = std::max(low.x, std::max(low.y, low.z));
    float warm = 0.1f + 0.65f * (1 - smooth(0.0f, 0.3f, e));
    Vec3 tint = mix(Vec3{1, 1, 1}, low / (peak > 0 ? peak : 1), warm);
    Vec3 haze = Vec3{1, 1, 1} - exp3(tau * -8.0f);
    out.horizon = haze * tint * light * 0.1f;
    out.ground = out.horizon * 0.42f;
    for (Vec3 *light : {&out.sunRadiance, &out.zenith, &out.horizon, &out.ground}) *light = *light * atmosphere.tint;
    return out;
}

Vec3 skyRadiance(const Environment &environment, Vec3 direction, bool disc) {
    Daylight d = daylightFor(environment.sun, environment.atmosphere);
    const Atmosphere &a = environment.atmosphere;
    Vec3 s = environment.sun.direction();
    Vec3 v = normalize(direction);
    float up = std::max(v.y, 0.0f);
    float t = std::pow(1 - up, a.horizonSharpness);
    Vec3 base = mix(d.zenith, d.horizon, t);
    float mu = dot(v, s);
    base = base * (0.86f + 0.14f * (1 + mu * mu));
    float g = a.glowFocus;
    float hg = (1 - g * g) / (4 * kPi * std::pow(std::max(1 + g * g - 2 * g * mu, 1e-4f), 1.5f));
    Vec3 glow = d.sunRadiance * (hg * a.glow * (0.35f + 0.65f * t));
    Vec3 sky = base + glow;
    sky = mix(sky, d.ground, smooth(0.0f, 0.12f, -v.y));
    if (disc) {
        float edge = std::cos(a.discRadius);
        float inside = smooth(edge - (1 - edge) * 0.4f, edge + (1 - edge) * 0.4f, mu);
        sky += d.sunRadiance * (a.discBrightness * inside * smooth(-0.01f, 0.01f, v.y));
    }
    return sky;
}

float fogTransmittance(const Fog &fog, Vec3 eye, Vec3 point) {
    Vec3 d = point - eye;
    float distance = length(d);
    float fy = d.y * fog.falloff;
    float shape = std::fabs(fy) > 1e-4f ? (1 - std::exp(-fy)) / fy : 1 - fy * 0.5f;
    float depth = fog.density * std::exp(-fog.falloff * (eye.y - fog.baseHeight)) * distance * shape;
    return std::exp(-depth);
}

Vec3 toneMap(Vec3 c) {
    Vec3 v{0.59719f * c.x + 0.35458f * c.y + 0.04823f * c.z, 0.07600f * c.x + 0.90834f * c.y + 0.01566f * c.z,
           0.02840f * c.x + 0.13383f * c.y + 0.83777f * c.z};
    auto fit = [](float x) { return (x * (x + 0.0245786f) - 0.000090537f) / (x * (0.983729f * x + 0.4329510f) + 0.238081f); };
    v = {fit(v.x), fit(v.y), fit(v.z)};
    Vec3 out{1.60475f * v.x - 0.53108f * v.y - 0.07367f * v.z, -0.10208f * v.x + 1.10813f * v.y - 0.00605f * v.z,
             -0.00327f * v.x - 0.07276f * v.y + 1.07602f * v.z};
    return {std::clamp(out.x, 0.0f, 1.0f), std::clamp(out.y, 0.0f, 1.0f), std::clamp(out.z, 0.0f, 1.0f)};
}

float encodeSrgb(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f;
}

Vec3 encodeSrgb(Vec3 c) { return {encodeSrgb(c.x), encodeSrgb(c.y), encodeSrgb(c.z)}; }

}
