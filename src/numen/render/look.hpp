#pragma once

#include "math.hpp"

#include <cstdint>

namespace numen::render {

inline constexpr int kLookFloats = 32;

enum class LookKind : std::uint8_t {
    None,
    Emissive,
    Star,
    GasGiant,
    Rocky,
    Planet,
    Machine,
    Corona,
    Glow,
    Plasma,
    Atmosphere,
    Ring,
    Particles,
    Streak,
    Shield,
};

enum class Blend : std::uint8_t { Opaque, Alpha, Additive };

struct Look {
    LookKind kind = LookKind::None;
    Vec3 primary{1, 1, 1};
    Vec3 secondary{0.5f, 0.5f, 0.5f};
    Vec3 accent{1, 0.6f, 0.2f};
    Vec3 glow{1, 0.8f, 0.5f};
    Vec3 haze{0.4f, 0.5f, 0.6f};
    Vec3 point;
    float emission = 0;
    float scale = 1;
    float seed = 0;
    float density = 0.5f;
    float hazeDensity = 0;
    float radius = 1;
    float speed = 1;
    float pulse = 0;
    float start = -1000;
    float life = 1;
    float reach = 1;
    float detail = 1;
};

Blend blendOf(LookKind kind);
bool billboarded(LookKind kind);
void packLook(const Look &look, float *out);

}
