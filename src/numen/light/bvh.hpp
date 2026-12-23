#pragma once

#include "geometry.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace numen::light {

struct Node {
    Vec3 lower;
    std::int32_t first = 0;
    Vec3 upper;
    std::int32_t count = 0;

    bool leaf() const { return count > 0; }
    Bounds3 bounds() const { return {lower, upper}; }
};

static_assert(sizeof(Node) == 32);

enum class Split { Binned, Sweep, Median };

struct BuildOptions {
    Split split = Split::Binned;
    int bins = 16;
    int leafSize = 4;
    int maxLeafSize = 16;
    float traversalCost = 1.0f;
    float intersectionCost = 1.0f;
    bool parallel = true;
};

float surfaceArea(const Bounds3 &bounds);

class Bvh {
public:
    std::vector<Node> nodes;
    std::vector<std::uint32_t> order;

    static Bvh build(std::span<const Bounds3> bounds, const BuildOptions &options = {});

    void refit(std::span<const Bounds3> bounds);
    float cost(float traversalCost = 1.0f, float intersectionCost = 1.0f) const;
    int depth() const;
    bool valid(std::span<const Bounds3> bounds, bool tight) const;
    bool empty() const { return nodes.empty(); }
};

}
