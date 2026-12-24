#pragma once

#include "math.hpp"
#include "mesh.hpp"

#include <cstdint>
#include <vector>

namespace numen::effects {

struct Segment {
    Vec3 a;
    Vec3 b;
    float width = 1;
    float brightness = 1;
    int level = 0;
};

struct BoltRecipe {
    std::uint32_t seed = 1;
    Vec3 start;
    Vec3 end;
    int detail = 7;
    float jag = 0.16f;
    float branching = 0.35f;
    float branchLength = 0.45f;
    int levels = 2;
    float width = 4;
};

struct Bolt {
    std::vector<Segment> segments;
    Bounds3 bounds;
    float length = 0;
};

struct Strike {
    int index = -1;
    float since = 0;
    float brightness = 0;
    std::uint32_t seed = 0;
};

Bolt bolt(const BoltRecipe &recipe);
render::MeshData boltMesh(const Bolt &bolt, Vec3 colour);
Strike strike(std::uint32_t seed, float time, float interval, float jitter);
float flicker(float since, std::uint32_t seed);

}
