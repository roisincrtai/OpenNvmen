#pragma once

#include "math.hpp"
#include "mesh.hpp"
#include "terrain.hpp"

#include <cstdint>
#include <vector>

namespace numen::effects {

struct FlowRecipe {
    std::uint32_t seed = 1;
    Vec2 start;
    float step = 4;
    int steps = 600;
    float inertia = 0.75f;
    float meander = 0.25f;
    float stopBelow = -1e9f;
    float flat = 0.002f;
};

struct RibbonRecipe {
    float width = 20;
    float widthEnd = 40;
    int across = 6;
    float lift = 0.6f;
    float bulge = 1.5f;
    Vec3 albedo{0.05f, 0.04f, 0.035f};
    float roughness = 0.85f;
};

std::vector<Vec3> downhill(const procedural::Heightfield &field, const FlowRecipe &recipe);
float pathLength(const std::vector<Vec3> &path);
render::MeshData ribbon(const procedural::Heightfield &field, const std::vector<Vec3> &path, const RibbonRecipe &recipe);

}
