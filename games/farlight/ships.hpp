#pragma once

#include "math.hpp"
#include "mesh.hpp"
#include "texture.hpp"

#include <vector>

namespace farlight {

using nvmen::Quat;
using nvmen::Vec3;

struct Obstacle {
    Vec3 centre;
    float radius = 1;
};

constexpr float kRingRadius = 110;
constexpr float kRingTube = 11;
constexpr float kSpin = 0.2986f;

nvmen::render::MeshData interceptor(int part);
nvmen::render::MeshData skiff(int part);
nvmen::render::MeshData lancer(int part);
nvmen::render::MeshData missile();
nvmen::render::SurfaceMaps hullMaps();
nvmen::render::MeshData chunk(std::uint32_t seed);
nvmen::render::MeshData stationFrame(int part);
nvmen::render::MeshData stationRing(int part);
nvmen::render::MeshData stationWindows();
nvmen::render::MeshData solarArrays();
nvmen::render::MeshData ice(std::vector<Obstacle> &rocks, std::uint32_t seed);
std::vector<Obstacle> stationObstacles();

}
