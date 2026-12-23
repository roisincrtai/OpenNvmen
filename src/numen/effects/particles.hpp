#pragma once

#include "math.hpp"

#include <cstdint>

namespace numen::effects {

inline constexpr int kEmitterFloats = 64;

enum class Blend { Additive, Alpha };
enum class Shape { Point, Sphere, Disc, Box, Line };

struct Emitter {
    std::uint32_t seed = 1;
    int count = 1000;
    float lifetime = 2;
    float lifetimeSpread = 0.3f;
    float start = 0;
    float startSpread = 0;
    float stop = 1e9f;
    bool once = false;
    Shape shape = Shape::Point;
    Vec3 origin;
    Vec3 extent{1, 1, 1};
    Vec3 direction{0, 1, 0};
    float spread = 0.3f;
    bool rim = false;
    Vec3 originVelocity;
    Vec3 originGravity;
    float speed = 10;
    float speedSpread = 0.3f;
    Vec3 gravity{0, -9.81f, 0};
    float drag = 0;
    Vec3 wind;
    float turbulence = 0;
    float turbulenceRate = 1;
    float sizeStart = 1;
    float sizeEnd = 1;
    float sizeSpread = 0.3f;
    Vec4 colourStart{1, 1, 1, 1};
    Vec4 colourEnd{1, 1, 1, 0};
    float brightness = 1;
    float fadeIn = 0.1f;
    float stretch = 0;
    float flicker = 0;
    float floor = -1e9f;
    bool lit = false;
    Vec3 wrap;
    Vec3 centre;
    Blend blend = Blend::Additive;
};

struct Particle {
    bool alive = false;
    Vec3 position;
    Vec3 velocity;
    float age = 0;
    float size = 0;
    Vec4 colour;
};

std::uint32_t mix(std::uint32_t value);
float random(std::uint32_t seed, std::uint32_t slot, std::uint32_t cycle, std::uint32_t channel);

Vec3 travel(Vec3 velocity, Vec3 acceleration, Vec3 wind, float drag, float seconds);
Vec3 speedAfter(Vec3 velocity, Vec3 acceleration, Vec3 wind, float drag, float seconds);

Vec3 wrapped(const Emitter &emitter, Vec3 position);
Particle particle(const Emitter &emitter, int slot, float time);
int alive(const Emitter &emitter, float time);
Bounds3 reach(const Emitter &emitter);
float rate(const Emitter &emitter);
void pack(const Emitter &emitter, float *out);

}
