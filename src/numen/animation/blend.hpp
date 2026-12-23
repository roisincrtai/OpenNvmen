#pragma once

#include "animation/skeleton.hpp"
#include "math.hpp"

#include <vector>

namespace numen::animation {

struct BoneMask {
    std::vector<float> weights;

    static BoneMask uniform(std::size_t joints, float weight);
    static BoneMask branch(const Skeleton &skeleton, int joint, float inside = 1, float outside = 0);
    float at(std::size_t joint) const { return joint < weights.size() ? weights[joint] : 0; }
};

void blendPoses(const Pose &a, const Pose &b, float t, Pose &out, const BoneMask *mask = nullptr);
void blendPoses(const std::vector<const Pose *> &poses, const std::vector<float> &weights, Pose &out);
void makeAdditive(const Pose &pose, const Pose &reference, Pose &delta);
void applyAdditive(Pose &base, const Pose &delta, float weight, const BoneMask *mask = nullptr);

struct MotionWeight {
    std::size_t motion = 0;
    float weight = 0;
};

class BlendSpace1D {
public:
    void add(float position, std::size_t motion);
    void weights(float x, std::vector<MotionWeight> &out) const;
    std::size_t size() const { return points.size(); }

private:
    struct Point {
        float position;
        std::size_t motion;
    };
    std::vector<Point> points;
};

class BlendSpace2D {
public:
    void add(Vec2 position, std::size_t motion);
    void weights(Vec2 p, std::vector<MotionWeight> &out) const;
    std::size_t size() const { return points.size(); }

private:
    struct Point {
        Vec2 position;
        std::size_t motion;
    };
    std::vector<Point> points;
};

}
