#pragma once

#include "math.hpp"
#include "mesh.hpp"
#include "terrain.hpp"

#include <cstdint>
#include <vector>

namespace saltmere {

using nvmen::Quat;
using nvmen::Vec2;
using nvmen::Vec3;

struct Boulder {
    Vec3 centre;
    float radius = 1;
    std::uint32_t seed = 1;
};

struct Pine {
    Vec3 root;
    float height = 8;
    float lean = 0;
    float turn = 0;
    std::uint32_t seed = 1;
};

struct Island {
    nvmen::procedural::Heightfield field;
    nvmen::procedural::Heightfield seabed;
    std::vector<Boulder> boulders;
    std::vector<Boulder> stacks;
    std::vector<Pine> pines;
    std::vector<Vec3> floats;
    std::vector<Vec2> shore;
    Vec3 summit;
    Vec3 landing;
    float landingHeading = 0;

    Island();
    float height(Vec2 xz) const;
    Vec3 normal(Vec2 xz) const;
    Vec2 nearestShore(Vec2 xz) const;
    float shoreDistance(Vec2 xz) const;
};

float shape(float x, float z);

std::vector<nvmen::render::MeshData> terrainMeshes(const Island &island);
std::vector<nvmen::render::MeshData> groundMeshes(const Island &island, int layer);
nvmen::render::MeshData tuftMesh(int variant, int variants);
std::vector<nvmen::Transform> tuftPlaces(const Island &island, int variant, int variants);
nvmen::render::MeshData pebbleShape(int variant);
std::vector<nvmen::Transform> pebblePlaces(const Island &island, int variant);
nvmen::render::MeshData seabedMesh(const Island &island);
nvmen::render::MeshData boulderMesh(const Island &island);
nvmen::render::MeshData stackMesh(const Island &island);
nvmen::render::MeshData pineMesh(const Island &island, int part, int parts);
nvmen::render::MeshData floatMesh();
nvmen::render::MeshData beaconMesh();
nvmen::render::MeshData firewoodMesh();

}
