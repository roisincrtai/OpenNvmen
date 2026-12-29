#pragma once

#include "scenes.hpp"
#include "world.hpp"

#include <cstddef>
#include <vector>

namespace nvmen::light {

std::vector<float> referenceFrames(World &world, int frames);
std::vector<float> traceBatch(const World &world, const float *rays, std::size_t count);
World cornellWorld(bool glass, int width, int height);
World scatterWorld(std::uint32_t seed);
World palaceWorld(int width, int height, double seconds);
World pharaohWorld(int width, int height, double seconds);

enum class Showcase { Palace, Pharaoh };

struct Show {
    World world;
    Showcase kind = Showcase::Palace;
    Palace palace;
    Pharaoh pharaoh;
};

Show makeShow(Showcase kind);
void animateShow(Show &show, double seconds);
double referenceMilliseconds();
std::uint64_t referenceRays();

Block nodesOf(const World &world);
int nodeFloats();
Block trianglesOf(const World &world);
Block normalsOf(const World &world);
Block instancesOf(const World &world);
Block materialsOf(const World &world);
Block lightsOf(const World &world);
Block frameOf(const World &world);
Block localsOf(const World &world);
Block opennessOf(const World &world);

}
