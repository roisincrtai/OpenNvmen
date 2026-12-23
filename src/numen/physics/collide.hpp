#pragma once

#include "physics/gjk.hpp"

#include <array>
#include <vector>

namespace numen::physics {

struct ContactPair {
    Vec3 pointA;
    Vec3 pointB;
    Vec3 normal;
    float separation = 0;
    std::uint32_t feature = 0;
};

struct ContactSet {
    static constexpr int capacity = 4;
    std::array<ContactPair, capacity> points;
    int count = 0;
};

ContactSet collide(const Shape &a, const Pose &poseA, const Shape &b, const Pose &poseB, float margin);
bool overlaps(const Shape &a, const Pose &poseA, const Shape &b, const Pose &poseB);
void collideConvex(const Convex &a, const Convex &b, float margin, std::vector<ContactPair> &out);
void reduce(std::vector<ContactPair> &points, int limit);
void closestOnSegments(Vec3 p1, Vec3 q1, Vec3 p2, Vec3 q2, Vec3 &c1, Vec3 &c2);
Vec3 closestOnTriangle(Vec3 p, Vec3 a, Vec3 b, Vec3 c);
std::optional<Cast> castShape(const Shape &moving, const Pose &start, Vec3 translation, const Shape &target, const Pose &targetPose);

}
