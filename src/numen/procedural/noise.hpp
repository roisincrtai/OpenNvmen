#pragma once

#include "math.hpp"

#include <array>
#include <cstdint>

namespace numen::procedural {

std::uint32_t hash(std::uint32_t value);
std::uint32_t hash(std::int32_t x, std::int32_t y, std::uint32_t seed);
std::uint32_t hash(std::int32_t x, std::int32_t y, std::int32_t z, std::uint32_t seed);
float unit(std::uint32_t bits);

struct Fractal {
    int octaves = 6;
    float frequency = 1;
    float lacunarity = 2;
    float gain = 0.5f;
};

struct NoiseSample {
    float value = 0;
    Vec2 derivative;
};

class Noise {
public:
    explicit Noise(std::uint32_t seed = 0);

    std::uint32_t seed() const { return seed_; }
    float value(Vec2 p, std::uint32_t layer = 0) const;
    NoiseSample gradient(Vec2 p, std::uint32_t layer = 0) const;
    float fbm(Vec2 p, const Fractal &fractal) const;
    float ridged(Vec2 p, const Fractal &fractal) const;
    float eroded(Vec2 p, const Fractal &fractal) const;
    Vec2 warp(Vec2 p, const Fractal &fractal, float strength) const;
    float solidValue(Vec3 p, std::uint32_t layer = 0) const;
    float solid(Vec3 p, std::uint32_t layer = 0) const;
    float solidFbm(Vec3 p, const Fractal &fractal) const;
    float solidRidged(Vec3 p, const Fractal &fractal) const;
    float cells(Vec3 p, std::uint32_t layer = 0) const;

private:
    Vec2 slope(std::int32_t x, std::int32_t y, std::uint32_t layer) const;

    std::uint32_t seed_;
    std::array<Vec2, 256> slopes_;
};

}
