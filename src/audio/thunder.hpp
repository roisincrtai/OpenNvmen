#pragma once

#include "audio/spatial.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace numen::audio {

struct ThunderRecipe {
    std::uint32_t seed = 1;
    float length = 3000;
    float distance = 1500;
    float height = 1800;
    float crackle = 1;
    float rumble = 1;
    bool air = true;
    float speedOfSound = kSpeedOfSound;
};

struct ThunderShape {
    float nearest = 0;
    float farthest = 0;
    float roll = 0;
    float length = 0;
    int claps = 0;
};

struct ThunderRoll {
    float step = 0.05f;
    float nearest = 0;
    std::vector<Vec3> directions;
    std::vector<float> spreads;
};

std::vector<Vec3> channel(const ThunderRecipe &recipe);
std::vector<Vec3> tortuous(std::span<const Vec3> path, float step, float jag, std::uint32_t seed);
ThunderShape shapeOf(std::span<const Vec3> path, Vec3 listener, float speedOfSound = kSpeedOfSound);
ThunderRoll rollOf(std::span<const Vec3> path, Vec3 listener, float step = 0.05f, float speedOfSound = kSpeedOfSound);
Vec3 rollDirection(const ThunderRoll &roll, float seconds);
float rollSpread(const ThunderRoll &roll, float seconds);
std::vector<float> thunder(const ThunderRecipe &recipe, int sampleRate);
std::vector<float> thunder(std::span<const Vec3> path, Vec3 listener, std::uint32_t seed, int sampleRate, float crackle = 1, float rumble = 1,
                           bool air = true, float speedOfSound = kSpeedOfSound);

}
