#pragma once

#include "math.hpp"

#include <cstdint>
#include <vector>

namespace numen::effects {

inline constexpr int kEncounterFloats = 64;

struct Body {
    Vec3 position;
    Vec3 velocity;
    float mass = 1;
    float core = 600;
    float haloMass = 4;
    float haloRadius = 9000;
    Vec3 spin{0, 1, 0};
    float diskRadius = 9000;
    float diskScale = 3000;
    float thickness = 180;
};

struct Encounter {
    Body first;
    Body second;
    float gravity = 2.6e9f;
    float friction = 0.18f;
    float softening = 400;
    float duration = 200;
    float step = 1.0f / 60;
    float period = 190;
    int stars = 300000;
    float gasShare = 0.25f;
    std::uint32_t seed = 1;
};

struct Cores {
    Vec3 first;
    Vec3 second;
    Vec3 firstVelocity;
    Vec3 secondVelocity;
};

struct Orbit {
    float step = 1.0f / 60;
    std::vector<Cores> samples;
    Cores at(float time) const;
};

struct StarState {
    Vec3 position;
    Vec3 velocity;
    int galaxy = 0;
    bool gas = false;
};

float enclosedMass(const Body &body, float radius);
Vec3 pull(const Body &body, Vec3 centre, Vec3 point, float gravity, float softening);
Orbit trace(const Encounter &encounter);
Vec3 acceleration(const Encounter &encounter, const Cores &cores, Vec3 point);
StarState initial(const Encounter &encounter, std::uint32_t id);
void advance(const Encounter &encounter, const Orbit &orbit, StarState &star, float from, int steps);
float separation(const Orbit &orbit, float time);
float burst(const Encounter &encounter, const Cores &cores, const StarState &star);
void pack(const Encounter &encounter, const Cores &cores, float time, float *out);

inline constexpr int kEncounterRows = 1040;
inline constexpr int kEncounterSamples = (kEncounterRows - 16) / 4;

struct StepBlock {
    std::vector<float> rows;
    int first = 0;
    int last = 0;
};

int stepsBetween(const Encounter &encounter, float from, float to);
int stepsPerBlock(const Encounter &encounter, float spacing);
StepBlock stepBlock(const Encounter &encounter, const Orbit &orbit, int first, int last, float spacing, float time);
Vec3 corePosition(const StepBlock &block, int which, float time);

}
