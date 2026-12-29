#pragma once

#include "mesh.hpp"
#include "texture.hpp"

#include <cstdint>
#include <vector>

namespace starfarer {

inline constexpr int kNozzles = 7;
inline constexpr int kLamps = 10;
inline constexpr float kLength = 212;

struct Craft {
    nvmen::render::MeshData hull;
    nvmen::render::MeshData frame;
    nvmen::render::MeshData fittings;
    nvmen::render::MeshData nozzles;
    nvmen::render::MeshData ring;
    nvmen::render::MeshData glass;
};

Craft craft();
nvmen::Vec3 nozzleAt(int index);
float nozzleRadius(int index);
nvmen::Vec3 lampAt(int index);
nvmen::Vec3 lampColour(int index);

struct PlateRecipe {
    int size = 2048;
    float metres = 32;
    std::uint32_t seed = 1;
    nvmen::Vec3 paint{0.62f, 0.64f, 0.66f};
    nvmen::Vec3 second{0.34f, 0.36f, 0.39f};
    nvmen::Vec3 stripe{0.55f, 0.2f, 0.06f};
    float windows = 0.5f;
    float wear = 0.5f;
};

nvmen::render::SurfaceMaps plates(const PlateRecipe &recipe);

nvmen::render::MeshData asteroid(std::uint32_t seed, int subdivisions);
enum class Stone : int { Rock, Ice, Salt, Cobalt, Violet, Iron };
nvmen::render::SurfaceMaps regolith(int size, std::uint32_t seed, Stone kind);

}
