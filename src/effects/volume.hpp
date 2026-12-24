#pragma once

#include "math.hpp"

#include <cstdint>

namespace numen::effects {

inline constexpr int kVolumeFloats = 64;

float lattice(std::int32_t x, std::int32_t y, std::int32_t z);
float noise3(Vec3 p);
float fbm3(Vec3 p, int octaves);

enum class Form { Ellipsoid, Plume, Tower };

struct Volume {
    Form form = Form::Plume;
    Vec3 base;
    float radius = 100;
    float height = 400;
    float topRadius = 200;
    float curve = 0.7f;
    float anvil = 0;
    float density = 0.02f;
    float noiseScale = 1.0f / 120;
    float erosion = 0.6f;
    int octaves = 4;
    Vec3 drift;
    Vec3 lean;
    float billow = 2;
    float swirl = 0;
    Vec3 albedo{0.5f, 0.5f, 0.5f};
    float ambient = 1;
    Vec3 glow;
    float glowHeight = 200;
    Vec3 flash;
    float flashStrength = 0;
    Vec3 flashColour{0.75f, 0.8f, 1};
    float flashRadius = 400;
    float sunlight = 1;
    float forward = 0.4f;
    int steps = 48;
    int lightSteps = 3;
    float floor = -1e9f;
};

float radiusAt(const Volume &volume, float height);
float coverage(const Volume &volume, Vec3 p);
float density(const Volume &volume, Vec3 p, float time);
Bounds3 bounds(const Volume &volume);
bool enter(const Volume &volume, const Ray &ray, float &near, float &far);
float transmittance(const Volume &volume, const Ray &ray, float distance, float time, int steps);
void pack(const Volume &volume, float *out);

}
