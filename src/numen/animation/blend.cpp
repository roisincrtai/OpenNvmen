#include "animation/blend.hpp"

#include <algorithm>

namespace numen::animation {

BoneMask BoneMask::uniform(std::size_t joints, float weight) { return {std::vector<float>(joints, weight)}; }

BoneMask BoneMask::branch(const Skeleton &skeleton, int joint, float inside, float outside) {
    BoneMask mask{std::vector<float>(skeleton.size(), outside)};
    for (std::size_t i = 0; i < skeleton.size(); ++i) {
        int j = static_cast<int>(i);
        if (j == joint || skeleton.isAncestor(joint, j)) mask.weights[i] = inside;
    }
    return mask;
}

void blendPoses(const Pose &a, const Pose &b, float t, Pose &out, const BoneMask *mask) {
    std::size_t n = std::min(a.size(), b.size());
    out.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        float w = mask ? t * mask->at(i) : t;
        out[i] = w <= 0 ? a[i] : w >= 1 ? b[i] : lerpTransform(a[i], b[i], w);
    }
}

void blendPoses(const std::vector<const Pose *> &poses, const std::vector<float> &weights, Pose &out) {
    std::size_t count = std::min(poses.size(), weights.size());
    float total = 0;
    std::size_t n = 0;
    bool first = true;
    for (std::size_t k = 0; k < count; ++k) {
        if (weights[k] <= 0) continue;
        total += weights[k];
        n = first ? poses[k]->size() : std::min(n, poses[k]->size());
        first = false;
    }
    if (total <= 0) {
        if (count > 0) out = *poses[0];
        return;
    }
    Pose result(n);
    for (std::size_t i = 0; i < n; ++i) {
        Vec3 position, scale;
        Quat sum{0, 0, 0, 0};
        Quat reference{};
        bool haveReference = false;
        for (std::size_t k = 0; k < count; ++k) {
            if (weights[k] <= 0) continue;
            float w = weights[k] / total;
            const Transform &t = (*poses[k])[i];
            position += t.position * w;
            scale += t.scale * w;
            Quat q = t.rotation;
            if (!haveReference) {
                reference = q;
                haveReference = true;
            } else if (quatDot(reference, q) < 0) {
                q = {-q.x, -q.y, -q.z, -q.w};
            }
            sum = {sum.x + q.x * w, sum.y + q.y * w, sum.z + q.z * w, sum.w + q.w * w};
        }
        result[i] = {position, sum.normalized(), scale};
    }
    out = std::move(result);
}

void makeAdditive(const Pose &pose, const Pose &reference, Pose &delta) {
    std::size_t n = std::min(pose.size(), reference.size());
    delta.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        const Transform &p = pose[i], &r = reference[i];
        Vec3 s{r.scale.x != 0 ? p.scale.x / r.scale.x : 1, r.scale.y != 0 ? p.scale.y / r.scale.y : 1,
               r.scale.z != 0 ? p.scale.z / r.scale.z : 1};
        delta[i] = {p.position - r.position, (quatInverse(r.rotation) * p.rotation).normalized(), s};
    }
}

void applyAdditive(Pose &base, const Pose &delta, float weight, const BoneMask *mask) {
    std::size_t n = std::min(base.size(), delta.size());
    for (std::size_t i = 0; i < n; ++i) {
        float w = mask ? weight * mask->at(i) : weight;
        if (w == 0) continue;
        Transform &b = base[i];
        const Transform &d = delta[i];
        b.position += d.position * w;
        b.rotation = (b.rotation * quatScale(d.rotation, w)).normalized();
        b.scale = b.scale * lerp(Vec3{1, 1, 1}, d.scale, w);
    }
}

void BlendSpace1D::add(float position, std::size_t motion) {
    Point p{position, motion};
    auto it = std::upper_bound(points.begin(), points.end(), position,
                               [](float x, const Point &q) { return x < q.position; });
    points.insert(it, p);
}

void BlendSpace1D::weights(float x, std::vector<MotionWeight> &out) const {
    out.clear();
    if (points.empty()) return;
    if (points.size() == 1 || x <= points.front().position) {
        out.push_back({points.front().motion, 1});
        return;
    }
    if (x >= points.back().position) {
        out.push_back({points.back().motion, 1});
        return;
    }
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const Point &a = points[i], &b = points[i + 1];
        if (x >= a.position && x <= b.position) {
            float span = b.position - a.position;
            float t = span > 0 ? (x - a.position) / span : 0;
            if (t < 1) out.push_back({a.motion, 1 - t});
            if (t > 0) out.push_back({b.motion, t});
            return;
        }
    }
}

void BlendSpace2D::add(Vec2 position, std::size_t motion) { points.push_back({position, motion}); }

void BlendSpace2D::weights(Vec2 p, std::vector<MotionWeight> &out) const {
    out.clear();
    if (points.empty()) return;
    if (points.size() == 1) {
        out.push_back({points.front().motion, 1});
        return;
    }
    std::vector<float> w(points.size(), 0);
    float total = 0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        float smallest = 1;
        Vec2 pi = points[i].position;
        for (std::size_t j = 0; j < points.size(); ++j) {
            if (i == j) continue;
            Vec2 edge = points[j].position - pi;
            float edgeLength = dot(edge, edge);
            if (edgeLength <= 0) continue;
            float h = std::clamp(1 - dot(p - pi, edge) / edgeLength, 0.0f, 1.0f);
            smallest = std::min(smallest, h);
        }
        w[i] = smallest;
        total += smallest;
    }
    if (total <= 0) {
        std::size_t nearest = 0;
        for (std::size_t i = 1; i < points.size(); ++i)
            if (length(points[i].position - p) < length(points[nearest].position - p)) nearest = i;
        out.push_back({points[nearest].motion, 1});
        return;
    }
    for (std::size_t i = 0; i < points.size(); ++i)
        if (w[i] > 0) out.push_back({points[i].motion, w[i] / total});
}

}
