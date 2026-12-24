#pragma once

#include "math.hpp"
#include "mesh.hpp"

#include <cstdint>

namespace numen::effects {

struct PineRecipe {
    std::uint32_t seed = 1;
    float height = 14;
    float radius = 3.2f;
    int tiers = 7;
    int segments = 14;
    float droop = 0.35f;
    float ragged = 0.25f;
    float snow = 0.6f;
    Vec3 needles{0.025f, 0.05f, 0.03f};
    Vec3 bark{0.09f, 0.06f, 0.04f};
    Vec3 snowColour{0.82f, 0.86f, 0.92f};
};

render::MeshData pine(const PineRecipe &recipe);

enum class TreeKind { Spruce, Fir, ScotsPine, Birch, Beech, Larch, Shrub, Snag };

struct TreeRecipe {
    TreeKind kind = TreeKind::Spruce;
    std::uint32_t seed = 1;
    float height = 20;
    float spread = 4;
    float detail = 1;
    Vec3 leaves{0.03f, 0.06f, 0.025f};
    Vec3 young{0.07f, 0.11f, 0.035f};
    Vec3 bark{0.1f, 0.07f, 0.05f};
};

TreeRecipe treeRecipe(TreeKind kind, std::uint32_t seed, bool autumn = false);
render::MeshData tree(const TreeRecipe &recipe);

}
