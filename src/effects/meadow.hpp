#pragma once

#include "math.hpp"
#include "mesh.hpp"

#include <cstdint>

namespace numen::effects {

inline constexpr int kMeadowFloats = 32;

struct Meadow {
    std::uint32_t seed = 1;
    float amplitude = 7;
    float scale = 1.0f / 220;
    float bladeHeight = 0.55f;
    float bladeWidth = 0.035f;
    float spacing = 0.11f;
    float radius = 70;
    Vec2 wind{7, 2.5f};
    float gust = 1;
    float gustScale = 1.0f / 45;
    float stiffness = 0.6f;
    Vec3 root{0.03f, 0.06f, 0.015f};
    Vec3 tip{0.16f, 0.24f, 0.06f};
    Vec3 dry{0.32f, 0.27f, 0.12f};
    float dryness = 0.3f;
};

struct Blade {
    Vec3 root;
    float height = 0;
    float facing = 0;
    Vec3 bend;
    Vec3 colour;
};

float meadowHeight(const Meadow &meadow, Vec2 xz);
Vec3 meadowNormal(const Meadow &meadow, Vec2 xz);
float gustAt(const Meadow &meadow, Vec2 xz, float time);
Blade blade(const Meadow &meadow, int column, int row, float time);
render::MeshData meadowGround(const Meadow &meadow, Vec2 centre, float size, int cells, Vec3 albedo);
void pack(const Meadow &meadow, float *out);

}
