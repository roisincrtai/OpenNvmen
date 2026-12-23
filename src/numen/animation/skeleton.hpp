#pragma once

#include "math.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace numen::animation {

float quatDot(Quat a, Quat b);
Quat quatInverse(Quat q);
Quat quatNlerp(Quat a, Quat b, float t);
Quat quatSlerp(Quat a, Quat b, float t);
Quat quatFromTo(Vec3 from, Vec3 to);
Quat quatScale(Quat q, float weight);
float quatAngle(Quat a, Quat b);
Transform lerpTransform(const Transform &a, const Transform &b, float t);
Transform inverseTransform(const Transform &t);

struct Joint {
    std::string name;
    int parent = -1;
    Transform rest;
    Mat4 inverseBind;
};

using Pose = std::vector<Transform>;

struct Skeleton {
    std::vector<Joint> joints;

    std::size_t size() const { return joints.size(); }
    int find(std::string_view name) const;
    bool ordered() const;
    bool isAncestor(int ancestor, int joint) const;
    Pose restPose() const;
    void bindToRestPose();
};

void modelMatrices(const Skeleton &skeleton, const Pose &pose, std::vector<Mat4> &out);
void modelTransforms(const Skeleton &skeleton, const Pose &pose, std::vector<Transform> &out);

}
