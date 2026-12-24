#include "waves.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace numen::procedural {

float Wave::number() const { return 2 * kPi / wavelength; }
float Wave::angularFrequency() const { return std::sqrt(kGravity * number()); }
float Wave::speed() const { return angularFrequency() / number(); }
float Wave::period() const { return 2 * kPi / angularFrequency(); }

WaveSample gerstner(const std::vector<Wave> &waves, Vec2 xz, float time, std::size_t count) {
    WaveSample out;
    float ax = 0, az = 0;
    float jxx = 1, jzz = 1, jxz = 0;
    count = std::min(count, waves.size());
    for (std::size_t i = 0; i < count; ++i) {
        const Wave &w = waves[i];
        float k = w.number();
        Vec2 d = w.direction;
        float theta = k * dot(d, xz) - w.angularFrequency() * time + w.phase;
        float c = std::cos(theta), s = std::sin(theta);
        float a = w.amplitude, q = w.steepness;
        out.displacement += Vec3{q * a * d.x * c, a * s, q * a * d.y * c};
        float ka = k * a;
        ax += d.x * ka * c;
        az += d.y * ka * c;
        jxx -= q * ka * s * d.x * d.x;
        jzz -= q * ka * s * d.y * d.y;
        jxz -= q * ka * s * d.x * d.y;
    }
    out.normal = normalize(Vec3{az * jxz - jzz * ax, jxx * jzz - jxz * jxz, ax * jxz - az * jxx});
    out.jacobian = jxx * jzz - jxz * jxz;
    return out;
}

WaveSample gerstner(const std::vector<Wave> &waves, Vec2 xz, float time) { return gerstner(waves, xz, time, waves.size()); }

float choppiness(const std::vector<Wave> &waves) {
    float sum = 0;
    for (const Wave &w : waves) sum += w.steepness * w.number() * w.amplitude;
    return sum;
}

void limitChoppiness(std::vector<Wave> &waves, float most) {
    float sum = choppiness(waves);
    if (sum <= most || sum <= 0) return;
    float scale = most / sum;
    for (Wave &w : waves) w.steepness *= scale;
}

float peakWavelength(float windSpeed) {
    float omega = 0.877f * kGravity / std::max(windSpeed, 0.1f);
    return 2 * kPi * kGravity / (omega * omega);
}

float significantHeight(float windSpeed) { return 0.21f * windSpeed * windSpeed / kGravity; }

float peakWavelength(float windSpeed, float fetch) {
    float full = peakWavelength(windSpeed);
    if (fetch <= 0) return full;
    float u = std::max(windSpeed, 0.1f);
    float omega = 22 * std::cbrt(kGravity * kGravity / (u * fetch));
    return std::min(full, 2 * kPi * kGravity / (omega * omega));
}

float significantHeight(float windSpeed, float fetch) {
    float full = significantHeight(windSpeed);
    if (fetch <= 0) return full;
    return std::min(full, 0.0016f * std::max(windSpeed, 0.0f) * std::sqrt(fetch / kGravity));
}

std::vector<Wave> windWaves(const Sea &sea) {
    std::vector<Wave> waves;
    int count = std::max(sea.count, 1);
    float peak = peakWavelength(sea.windSpeed, sea.fetch);
    float longest = sea.longest > 0 ? sea.longest : peak * 1.6f;
    float shortest = std::min(sea.shortest, longest);
    float crest = significantHeight(sea.windSpeed, sea.fetch) * 0.35f;
    float tail = 0.045f * sea.roughness;
    for (int i = 0; i < count; ++i) {
        float t = count > 1 ? static_cast<float>(i) / static_cast<float>(count - 1) : 0;
        float wavelength = longest * std::pow(shortest / longest, t);
        wavelength *= 1 + (unit(hash(sea.seed * 977u + static_cast<std::uint32_t>(i) * 3u)) - 0.5f) * 0.16f;
        float ratio = peak / wavelength;
        float shape = std::pow(ratio, 5.0f) * std::exp(-1.25f * (std::pow(ratio, 4.0f) - 1));
        float k = 2 * kPi / wavelength;
        float amplitude = crest * shape;
        if (wavelength < peak) amplitude = std::max(amplitude, tail / k);
        amplitude = std::min(amplitude, 0.12f / k);
        float side = (i % 2 == 0 ? 1.0f : -1.0f) * (0.3f + 0.7f * unit(hash(sea.seed * 131u + static_cast<std::uint32_t>(i) * 7u + 1u)));
        float angle = sea.windAngle + side * sea.spread * (0.5f + 0.5f * t);
        Wave w;
        w.direction = {std::cos(angle), std::sin(angle)};
        w.wavelength = wavelength;
        w.amplitude = amplitude;
        w.steepness = 1;
        w.phase = unit(hash(sea.seed * 389u + static_cast<std::uint32_t>(i) * 11u + 2u)) * 2 * kPi;
        waves.push_back(w);
    }
    limitChoppiness(waves, sea.choppiness);
    return waves;
}

}
