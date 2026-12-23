#include "animation/ik.hpp"

#include <algorithm>
#include <cmath>

namespace numen::animation {

namespace {

Vec3 anyPerpendicular(Vec3 v) {
    Vec3 axis = std::fabs(v.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    return normalize(cross(v, axis));
}

Vec3 orthogonalPart(Vec3 v, Vec3 unit) { return v - unit * dot(v, unit); }

Quat parentRotation(const Skeleton &skeleton, const std::vector<Transform> &model, int joint) {
    int p = skeleton.joints[static_cast<std::size_t>(joint)].parent;
    return p >= 0 ? model[static_cast<std::size_t>(p)].rotation : Quat{};
}

bool validJoint(const Skeleton &skeleton, const Pose &pose, int j) {
    return j >= 0 && static_cast<std::size_t>(j) < skeleton.size() && static_cast<std::size_t>(j) < pose.size();
}

}

bool solveTwoBone(const Skeleton &skeleton, Pose &pose, int upper, int lower, int end, Vec3 target,
                  const TwoBoneSettings &settings) {
    if (!validJoint(skeleton, pose, upper) || !validJoint(skeleton, pose, lower) || !validJoint(skeleton, pose, end))
        return false;
    std::vector<Transform> model;
    modelTransforms(skeleton, pose, model);
    std::size_t ua = static_cast<std::size_t>(upper), lb = static_cast<std::size_t>(lower), ec = static_cast<std::size_t>(end);
    Vec3 a = model[ua].position, b = model[lb].position, c = model[ec].position;
    float lab = length(b - a), lbc = length(c - b);
    if (lab <= 0 || lbc <= 0) return false;
    Vec3 toTarget = target - a;
    float d = length(toTarget);
    float shortest = std::fabs(lab - lbc), longest = lab + lbc;
    bool reachable = d <= longest * (1 + 1e-5f) && d >= shortest * (1 - 1e-5f);
    float margin = longest * 1e-5f;
    float dc = std::clamp(d, shortest + margin, std::max(shortest + margin, longest - margin));
    Vec3 dir = d > 1e-6f ? toTarget / d : normalize(c - a);
    Vec3 hint = settings.usePole ? settings.pole - a : b - a;
    Vec3 bend = orthogonalPart(hint, dir);
    if (length(bend) < 1e-6f * lab) bend = orthogonalPart(b - a, dir);
    if (length(bend) < 1e-6f * lab) bend = orthogonalPart(c - b, dir);
    bend = length(bend) < 1e-9f ? anyPerpendicular(dir) : normalize(bend);
    float cosA = std::clamp((lab * lab + dc * dc - lbc * lbc) / (2 * lab * dc), -1.0f, 1.0f);
    float sinA = std::sqrt(std::max(0.0f, 1 - cosA * cosA));
    Vec3 b2 = a + dir * (lab * cosA) + bend * (lab * sinA);
    Vec3 c2 = a + dir * dc;
    Quat ra = quatFromTo(b - a, b2 - a);
    Quat upperModel = (ra * model[ua].rotation).normalized();
    Quat rb = quatFromTo(ra.rotate(c - b), c2 - b2);
    Quat lowerModel = (rb * ra * model[lb].rotation).normalized();
    Quat upperLocal = (quatInverse(parentRotation(skeleton, model, upper)) * upperModel).normalized();
    Quat lowerParent = skeleton.joints[lb].parent == upper ? upperModel
                                                            : (ra * parentRotation(skeleton, model, lower)).normalized();
    Quat lowerLocal = (quatInverse(lowerParent) * lowerModel).normalized();
    float w = std::clamp(settings.weight, 0.0f, 1.0f);
    pose[ua].rotation = quatSlerp(pose[ua].rotation, upperLocal, w);
    pose[lb].rotation = quatSlerp(pose[lb].rotation, lowerLocal, w);
    return reachable;
}

FabrikResult fabrik(std::vector<Vec3> &points, Vec3 target, const FabrikSettings &settings) {
    FabrikResult result;
    std::size_t n = points.size();
    if (n < 2) return result;
    std::vector<float> lengths(n - 1);
    float total = 0;
    for (std::size_t i = 0; i + 1 < n; ++i) {
        lengths[i] = length(points[i + 1] - points[i]);
        total += lengths[i];
    }
    Vec3 root = points[0];
    if (length(target - root) >= total) {
        for (std::size_t i = 0; i + 1 < n; ++i) points[i + 1] = points[i] + normalize(target - points[i]) * lengths[i];
        result.error = length(points[n - 1] - target);
        result.reached = result.error <= settings.tolerance;
        return result;
    }
    for (int iteration = 0; iteration < settings.maxIterations; ++iteration) {
        result.error = length(points[n - 1] - target);
        if (result.error <= settings.tolerance) {
            result.iterations = iteration;
            result.reached = true;
            return result;
        }
        points[n - 1] = target;
        for (std::size_t i = n - 1; i-- > 0;) {
            Vec3 dir = points[i] - points[i + 1];
            float l = length(dir);
            dir = l > 1e-9f ? dir / l : anyPerpendicular(target - root);
            points[i] = points[i + 1] + dir * lengths[i];
        }
        points[0] = root;
        for (std::size_t i = 0; i + 1 < n; ++i) {
            Vec3 dir = points[i + 1] - points[i];
            float l = length(dir);
            dir = l > 1e-9f ? dir / l : anyPerpendicular(target - root);
            points[i + 1] = points[i] + dir * lengths[i];
        }
    }
    result.iterations = settings.maxIterations;
    result.error = length(points[n - 1] - target);
    result.reached = result.error <= settings.tolerance;
    return result;
}

FabrikResult solveFabrik(const Skeleton &skeleton, Pose &pose, const std::vector<int> &chain, Vec3 target,
                         const FabrikSettings &settings) {
    for (int j : chain)
        if (!validJoint(skeleton, pose, j)) return {};
    for (std::size_t i = 1; i < chain.size(); ++i)
        if (!skeleton.isAncestor(chain[i - 1], chain[i])) return {};
    std::vector<Transform> model;
    modelTransforms(skeleton, pose, model);
    std::vector<Vec3> points;
    for (int j : chain) points.push_back(model[static_cast<std::size_t>(j)].position);
    FabrikResult result = fabrik(points, target, settings);
    for (std::size_t i = 0; i + 1 < chain.size(); ++i) {
        modelTransforms(skeleton, pose, model);
        std::size_t j = static_cast<std::size_t>(chain[i]);
        Vec3 current = model[static_cast<std::size_t>(chain[i + 1])].position - model[j].position;
        Vec3 wanted = points[i + 1] - points[i];
        Quat r = quatFromTo(current, wanted);
        Quat newModel = (r * model[j].rotation).normalized();
        pose[j].rotation = (quatInverse(parentRotation(skeleton, model, chain[i])) * newModel).normalized();
    }
    return result;
}

}
