#pragma once

#include "math.hpp"
#include "mesh.hpp"

#include <vector>

namespace farlight {

using numen::Quat;
using numen::Vec3;

struct Obstacle {
    Vec3 centre;
    float radius = 1;
};

constexpr float kRingRadius = 110;
constexpr float kRingTube = 11;
constexpr float kSpin = 0.2986f;

numen::render::MeshData interceptor();
numen::render::MeshData skiff();
numen::render::MeshData lancer();
numen::render::MeshData missile();
numen::render::MeshData chunk(std::uint32_t seed);
numen::render::MeshData stationFrame();
numen::render::MeshData stationRing();
numen::render::MeshData stationWindows();
numen::render::MeshData solarArrays();
numen::render::MeshData ice(std::vector<Obstacle> &rocks, std::uint32_t seed);
std::vector<Obstacle> stationObstacles();

}
