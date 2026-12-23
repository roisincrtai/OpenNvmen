#pragma once

#include "math.hpp"

#include <cstdint>

namespace numen::effects {

inline constexpr int kGalaxyFloats = 32;

struct Galaxy {
    std::uint32_t seed = 1;
    int stars = 1000000;
    float radius = 15000;
    float diskScale = 3500;
    float coreRadius = 1200;
    float bulgeShare = 0.18f;
    float thickness = 260;
    float eccentricity = 0.32f;
    float twist = 1.0f / 2400;
    float speed = 220;
    float timeScale = 1;
    float dustDensity = 1;
    float dustWidth = 0.28f;
    float lag = 0.35f;
    float brightness = 1;
    Vec3 youngColour{0.55f, 0.7f, 1.0f};
    Vec3 oldColour{1.0f, 0.78f, 0.5f};
    Vec3 nebulaColour{1.0f, 0.25f, 0.4f};
};

struct Star {
    Vec3 position;
    Vec3 colour;
    float size = 1;
    float orbit = 0;
};

Star star(const Galaxy &galaxy, std::uint32_t id, float time);
float orbitAngle(const Galaxy &galaxy, float orbit);
float angularSpeed(const Galaxy &galaxy, float orbit);
float armDensity(const Galaxy &galaxy, Vec3 p);
float dust(const Galaxy &galaxy, Vec3 p);
void pack(const Galaxy &galaxy, float *out);

}
