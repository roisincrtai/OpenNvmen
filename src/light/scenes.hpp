#pragma once

#include "world.hpp"

namespace numen::light {

struct CornellOptions {
    bool glass = false;
    bool metal = false;
};

void buildCornell(World &world, const CornellOptions &options = {});

struct Opening {
    float centre = 0;
    float halfWidth = 0.5f;
    float spring = 2;
};

void addQuad(Mesh &m, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 n, std::uint32_t material);
Mesh transformedMesh(Mesh m, const Mat4 &x, bool smooth = true);
Mesh torusMesh(float major, float minor, int around, int tube, std::uint32_t material);
Mesh cylinderMesh(Vec3 base, float bottomRadius, float topRadius, float height, int segments, std::uint32_t material, bool caps = true);
Mesh flutedColumn(Vec3 base, float radius, float height, int flutes, std::uint32_t material);
Mesh archedWall(Vec3 origin, Vec3 along, Vec3 out, float length, float bottom, float top, float thickness, const std::vector<Opening> &openings,
                std::uint32_t material);
Mesh bowlMesh(Vec3 centre, float radius, float depth, int segments, std::uint32_t material);

struct Palace {
    int water = -1;
    int columns = 120;
    int rows = 96;
    std::vector<int> embers;
    std::vector<int> emberMaterials;
    std::vector<int> flames;
    int flameMaterial = -1;
};

Palace buildPalace(World &world);

struct Pharaoh {
    int water = -1;
    std::vector<int> pools;
    int columns = 40;
    int rows = 160;
    std::vector<int> crowns;
    std::vector<Vec3> crownSpots;
    std::vector<int> walkers;
    std::vector<Vec3> walkerStarts;
    std::vector<int> flames;
    std::vector<Vec3> flameSpots;
    std::vector<int> motes;
    std::vector<Vec3> moteHomes;
    std::vector<int> pennants;
    std::vector<Vec3> pennantSpots;
};

Pharaoh buildPharaoh(World &world);
void animatePharaoh(World &world, const Pharaoh &scene, double seconds, bool cameraWalk = true);
void animatePalace(World &world, const Palace &scene, double seconds, bool cameraWalk = true);

}
