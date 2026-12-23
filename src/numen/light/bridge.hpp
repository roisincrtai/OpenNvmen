#pragma once

#include "world.hpp"

#include <cstddef>
#include <vector>

namespace numen::light {

std::vector<float> referenceFrames(World &world, int frames);
std::vector<float> traceBatch(const World &world, const float *rays, std::size_t count);
World cornellWorld(bool glass, int width, int height);
World scatterWorld(std::uint32_t seed);
double referenceMilliseconds();
std::uint64_t referenceRays();

Block nodesOf(const World &world);
Block trianglesOf(const World &world);
Block normalsOf(const World &world);
Block instancesOf(const World &world);
Block materialsOf(const World &world);
Block lightsOf(const World &world);
Block frameOf(const World &world);

}
