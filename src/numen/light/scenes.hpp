#pragma once

#include "world.hpp"

namespace numen::light {

struct CornellOptions {
    bool glass = false;
    bool metal = false;
};

void buildCornell(World &world, const CornellOptions &options = {});

Mesh cylinderMesh(Vec3 base, float bottomRadius, float topRadius, float height, int segments, std::uint32_t material, bool caps = true);
Mesh torusMesh(float major, float minor, int around, int tube, std::uint32_t material);

struct Lighthouse {
    int water = -1;
    int waterInstance = -1;
    int glass = -1;
    int lamp = -1;
    int chain = -1;
    int columns = 4;
    int width = 96;
    int depth = 72;
};

Lighthouse buildLighthouse(World &world);
void animateLighthouse(World &world, const Lighthouse &scene, double seconds);

}
