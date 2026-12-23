#pragma once

#include "animation/skeleton.hpp"
#include "math.hpp"

#include <vector>

namespace numen::animation {

struct TwoBoneSettings {
    bool usePole = false;
    Vec3 pole;
    float weight = 1;
};

bool solveTwoBone(const Skeleton &skeleton, Pose &pose, int upper, int lower, int end, Vec3 target,
                  const TwoBoneSettings &settings = {});

struct FabrikSettings {
    int maxIterations = 32;
    float tolerance = 1e-4f;
};

struct FabrikResult {
    int iterations = 0;
    float error = 0;
    bool reached = false;
};

FabrikResult fabrik(std::vector<Vec3> &points, Vec3 target, const FabrikSettings &settings = {});
FabrikResult solveFabrik(const Skeleton &skeleton, Pose &pose, const std::vector<int> &chain, Vec3 target,
                         const FabrikSettings &settings = {});

}
