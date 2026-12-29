#pragma once

#include "math.hpp"
#include "noise.hpp"

#include <cstdint>
#include <vector>

namespace nvmen::procedural {

struct Heightfield {
    int columns = 0;
    int rows = 0;
    float spacing = 1;
    Vec2 origin;
    std::vector<float> heights;

    Heightfield() = default;
    Heightfield(int columns, int rows, float spacing, Vec2 origin);

    float at(int column, int row) const;
    void set(int column, int row, float height);
    float sample(Vec2 xz) const;
    Vec3 position(int column, int row) const;
    Vec3 normal(int column, int row) const;
    Vec3 normalAt(Vec2 xz) const;
    Vec2 size() const;
    bool covers(Vec2 xz) const;
    Bounds3 bounds() const;
};

struct Basin {
    Vec2 centre;
    float radius = 0;
    float floor = 0;
    float rim = 0.35f;
    float shape = 2;
};

struct TerrainRecipe {
    std::uint32_t seed = 1;
    int resolution = 257;
    float size = 4000;
    Vec2 centre;
    float baseHeight = 0;
    float hillHeight = 120;
    float hillScale = 1600;
    float mountainHeight = 900;
    float mountainScale = 2600;
    float ridgeShare = 0.55f;
    float mountainCover = 0.6f;
    int octaves = 9;
    float warp = 350;
    float warpScale = 3200;
    float peakSharpness = 1.4f;
    std::vector<Basin> basins;
};

Heightfield generate(const TerrainRecipe &recipe);
float sunVisibility(const Heightfield &field, Vec3 point, Vec3 towardSun, float softness = 0.06f);
float sunVisibility(const Heightfield &field, Vec3 point, Vec3 towardSun, float softness, float top);
std::vector<float> sunVisibility(const Heightfield &field, Vec3 towardSun, float softness = 0.06f);
std::vector<float> occlusion(const Heightfield &field, float radius);

}
