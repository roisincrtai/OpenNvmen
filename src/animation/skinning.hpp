#pragma once

#include "animation/skeleton.hpp"
#include "math.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace numen::animation {

using JointIndices = std::array<std::uint16_t, 4>;

void skinningPalette(const Skeleton &skeleton, const std::vector<Mat4> &model, std::vector<Mat4> &palette);
void skinningPalette(const Skeleton &skeleton, const Pose &pose, std::vector<Mat4> &palette);
void normalPalette(const std::vector<Mat4> &palette, std::vector<Mat4> &normals);
void packPalette(const std::vector<Mat4> &palette, std::vector<float> &rows);

Vec3 skinPosition(const std::vector<Mat4> &palette, Vec3 position, const JointIndices &joints, Vec4 weights);
Vec3 skinNormal(const std::vector<Mat4> &normals, Vec3 normal, const JointIndices &joints, Vec4 weights);
void skinPositions(const std::vector<Mat4> &palette, const std::vector<Vec3> &positions,
                   const std::vector<JointIndices> &joints, const std::vector<Vec4> &weights, std::vector<Vec3> &out);

void normalizeWeights(std::vector<Vec4> &weights);

struct MorphTarget {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
};

void applyMorphTargets(const std::vector<Vec3> &base, const std::vector<MorphTarget> &targets,
                       const std::vector<float> &weights, bool normals, std::vector<Vec3> &out);
void blendMorphWeights(const std::vector<float> &a, const std::vector<float> &b, float t, std::vector<float> &out);

}
