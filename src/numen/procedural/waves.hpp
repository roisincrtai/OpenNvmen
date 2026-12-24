#pragma once

#include "math.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace numen::procedural {

constexpr float kGravity = 9.81f;

struct Wave {
    Vec2 direction{1, 0};
    float wavelength = 10;
    float amplitude = 0.1f;
    float steepness = 0.5f;
    float phase = 0;

    float number() const;
    float angularFrequency() const;
    float speed() const;
    float period() const;
};

struct WaveSample {
    Vec3 displacement;
    Vec3 normal{0, 1, 0};
    float jacobian = 1;
};

WaveSample gerstner(const std::vector<Wave> &waves, Vec2 xz, float time, std::size_t count);
WaveSample gerstner(const std::vector<Wave> &waves, Vec2 xz, float time);
float choppiness(const std::vector<Wave> &waves);
void limitChoppiness(std::vector<Wave> &waves, float most);

struct Sea {
    std::uint32_t seed = 1;
    float windAngle = 0;
    float windSpeed = 10;
    int count = 24;
    float shortest = 0.5f;
    float longest = 0;
    float spread = 0.9f;
    float choppiness = 0.85f;
    float roughness = 1;
    float fetch = 0;
};

float peakWavelength(float windSpeed);
float significantHeight(float windSpeed);
float peakWavelength(float windSpeed, float fetch);
float significantHeight(float windSpeed, float fetch);
std::vector<Wave> windWaves(const Sea &sea);

}
