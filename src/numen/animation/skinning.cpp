#include "animation/skinning.hpp"

#include <algorithm>

namespace numen::animation {

void skinningPalette(const Skeleton &skeleton, const std::vector<Mat4> &model, std::vector<Mat4> &palette) {
    std::size_t n = std::min(skeleton.size(), model.size());
    palette.resize(n);
    for (std::size_t i = 0; i < n; ++i) palette[i] = model[i] * skeleton.joints[i].inverseBind;
}

void skinningPalette(const Skeleton &skeleton, const Pose &pose, std::vector<Mat4> &palette) {
    std::vector<Mat4> model;
    modelMatrices(skeleton, pose, model);
    skinningPalette(skeleton, model, palette);
}

void normalPalette(const std::vector<Mat4> &palette, std::vector<Mat4> &normals) {
    normals.resize(palette.size());
    for (std::size_t i = 0; i < palette.size(); ++i) {
        Mat4 linear = palette[i];
        linear.at(0, 3) = linear.at(1, 3) = linear.at(2, 3) = 0;
        auto inverse = linear.inverse();
        normals[i] = inverse ? inverse->transposed() : Mat4::identity();
    }
}

void packPalette(const std::vector<Mat4> &palette, std::vector<float> &rows) {
    rows.resize(palette.size() * 12);
    for (std::size_t i = 0; i < palette.size(); ++i)
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c) rows[i * 12 + static_cast<std::size_t>(r * 4 + c)] = palette[i].at(r, c);
}

Vec3 skinPosition(const std::vector<Mat4> &palette, Vec3 position, const JointIndices &joints, Vec4 weights) {
    const float w[4] = {weights.x, weights.y, weights.z, weights.w};
    Vec3 result;
    for (int k = 0; k < 4; ++k) {
        if (w[k] == 0 || joints[static_cast<std::size_t>(k)] >= palette.size()) continue;
        result += palette[joints[static_cast<std::size_t>(k)]].transformPoint(position) * w[k];
    }
    return result;
}

Vec3 skinNormal(const std::vector<Mat4> &normals, Vec3 normal, const JointIndices &joints, Vec4 weights) {
    const float w[4] = {weights.x, weights.y, weights.z, weights.w};
    Vec3 result;
    for (int k = 0; k < 4; ++k) {
        if (w[k] == 0 || joints[static_cast<std::size_t>(k)] >= normals.size()) continue;
        result += normals[joints[static_cast<std::size_t>(k)]].transformDirection(normal) * w[k];
    }
    return normalize(result);
}

void skinPositions(const std::vector<Mat4> &palette, const std::vector<Vec3> &positions,
                   const std::vector<JointIndices> &joints, const std::vector<Vec4> &weights, std::vector<Vec3> &out) {
    std::size_t n = std::min({positions.size(), joints.size(), weights.size()});
    out.resize(n);
    for (std::size_t i = 0; i < n; ++i) out[i] = skinPosition(palette, positions[i], joints[i], weights[i]);
}

void normalizeWeights(std::vector<Vec4> &weights) {
    for (Vec4 &w : weights) {
        float sum = w.x + w.y + w.z + w.w;
        if (sum > 0) w = w * (1 / sum);
        else w = {1, 0, 0, 0};
    }
}

void applyMorphTargets(const std::vector<Vec3> &base, const std::vector<MorphTarget> &targets,
                       const std::vector<float> &weights, bool normals, std::vector<Vec3> &out) {
    out = base;
    std::size_t count = std::min(targets.size(), weights.size());
    for (std::size_t t = 0; t < count; ++t) {
        if (weights[t] == 0) continue;
        const std::vector<Vec3> &delta = normals ? targets[t].normals : targets[t].positions;
        std::size_t n = std::min(delta.size(), out.size());
        for (std::size_t i = 0; i < n; ++i) out[i] += delta[i] * weights[t];
    }
    if (normals)
        for (Vec3 &v : out) v = normalize(v);
}

void blendMorphWeights(const std::vector<float> &a, const std::vector<float> &b, float t, std::vector<float> &out) {
    std::size_t n = std::max(a.size(), b.size());
    std::vector<float> result(n);
    for (std::size_t i = 0; i < n; ++i) {
        float x = i < a.size() ? a[i] : 0, y = i < b.size() ? b[i] : 0;
        result[i] = x + (y - x) * t;
    }
    out = std::move(result);
}

}
