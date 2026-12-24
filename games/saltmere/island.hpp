#pragma once

#include "math.hpp"
#include "mesh.hpp"
#include "terrain.hpp"

#include <cstdint>
#include <vector>

namespace saltmere {

using numen::Quat;
using numen::Vec2;
using numen::Vec3;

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
    numen::procedural::Heightfield field;
    numen::procedural::Heightfield seabed;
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

std::vector<numen::render::MeshData> terrainMeshes(const Island &island);
std::vector<numen::render::MeshData> groundMeshes(const Island &island, int layer);
numen::render::MeshData tuftMesh(int variant, int variants);
std::vector<numen::Transform> tuftPlaces(const Island &island, int variant, int variants);
numen::render::MeshData pebbleShape(int variant);
std::vector<numen::Transform> pebblePlaces(const Island &island, int variant);
numen::render::MeshData seabedMesh(const Island &island);
numen::render::MeshData boulderMesh(const Island &island);
numen::render::MeshData stackMesh(const Island &island);
numen::render::MeshData pineMesh(const Island &island, int part, int parts);
numen::render::MeshData floatMesh();
numen::render::MeshData beaconMesh();
numen::render::MeshData firewoodMesh();

}
