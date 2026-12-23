#include "animation/skeleton.hpp"

#include <algorithm>
#include <cmath>

namespace numen::animation {

float quatDot(Quat a, Quat b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

Quat quatInverse(Quat q) {
    float n = quatDot(q, q);
    if (n <= 0) return {};
    return {-q.x / n, -q.y / n, -q.z / n, q.w / n};
}

Quat quatNlerp(Quat a, Quat b, float t) {
    if (quatDot(a, b) < 0) b = {-b.x, -b.y, -b.z, -b.w};
    return Quat{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t}.normalized();
}

Quat quatSlerp(Quat a, Quat b, float t) { return slerp(a, b, t).normalized(); }

Quat quatFromTo(Vec3 from, Vec3 to) {
    Vec3 u = normalize(from), v = normalize(to);
    float d = dot(u, v);
    if (d >= 1 - 1e-7f) return {};
    if (d <= -1 + 1e-7f) {
        Vec3 axis = cross(Vec3{1, 0, 0}, u);
        if (length(axis) < 1e-4f) axis = cross(Vec3{0, 1, 0}, u);
        return Quat::axisAngle(axis, kPi);
    }
    Vec3 c = cross(u, v);
    return Quat{c.x, c.y, c.z, 1 + d}.normalized();
}

Quat quatScale(Quat q, float weight) { return quatSlerp(Quat{}, q, weight); }

float quatAngle(Quat a, Quat b) {
    float d = std::min(1.0f, std::fabs(quatDot(a.normalized(), b.normalized())));
    return 2 * std::acos(d);
}

Transform lerpTransform(const Transform &a, const Transform &b, float t) {
    return {lerp(a.position, b.position, t), quatSlerp(a.rotation, b.rotation, t), lerp(a.scale, b.scale, t)};
}

Transform inverseTransform(const Transform &t) {
    Quat r = quatInverse(t.rotation);
    Vec3 s{t.scale.x != 0 ? 1 / t.scale.x : 0, t.scale.y != 0 ? 1 / t.scale.y : 0, t.scale.z != 0 ? 1 / t.scale.z : 0};
    return {s * r.rotate(-t.position), r, s};
}

int Skeleton::find(std::string_view name) const {
    for (std::size_t i = 0; i < joints.size(); ++i)
        if (joints[i].name == name) return static_cast<int>(i);
    return -1;
}

bool Skeleton::ordered() const {
    for (std::size_t i = 0; i < joints.size(); ++i)
        if (joints[i].parent >= static_cast<int>(i) || joints[i].parent < -1) return false;
    return true;
}

bool Skeleton::isAncestor(int ancestor, int joint) const {
    if (joint < 0 || joint >= static_cast<int>(joints.size())) return false;
    for (int p = joints[static_cast<std::size_t>(joint)].parent; p >= 0; p = joints[static_cast<std::size_t>(p)].parent)
        if (p == ancestor) return true;
    return false;
}

Pose Skeleton::restPose() const {
    Pose pose(joints.size());
    for (std::size_t i = 0; i < joints.size(); ++i) pose[i] = joints[i].rest;
    return pose;
}

void Skeleton::bindToRestPose() {
    std::vector<Mat4> model;
    modelMatrices(*this, restPose(), model);
    for (std::size_t i = 0; i < joints.size(); ++i) {
        auto inverse = model[i].inverse();
        joints[i].inverseBind = inverse ? *inverse : Mat4::identity();
    }
}

namespace {

Mat4 compose(const Transform &t) {
    const Quat &q = t.rotation;
    float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    Mat4 r;
    r.m = {(1 - 2 * (yy + zz)) * t.scale.x, 2 * (xy + wz) * t.scale.x, 2 * (xz - wy) * t.scale.x, 0,
           2 * (xy - wz) * t.scale.y, (1 - 2 * (xx + zz)) * t.scale.y, 2 * (yz + wx) * t.scale.y, 0,
           2 * (xz + wy) * t.scale.z, 2 * (yz - wx) * t.scale.z, (1 - 2 * (xx + yy)) * t.scale.z, 0,
           t.position.x, t.position.y, t.position.z, 1};
    return r;
}

}

void modelMatrices(const Skeleton &skeleton, const Pose &pose, std::vector<Mat4> &out) {
    out.resize(skeleton.joints.size());
    for (std::size_t i = 0; i < skeleton.joints.size(); ++i) {
        Mat4 local = compose(i < pose.size() ? pose[i] : skeleton.joints[i].rest);
        int p = skeleton.joints[i].parent;
        out[i] = p >= 0 ? out[static_cast<std::size_t>(p)] * local : local;
    }
}

void modelTransforms(const Skeleton &skeleton, const Pose &pose, std::vector<Transform> &out) {
    out.resize(skeleton.joints.size());
    for (std::size_t i = 0; i < skeleton.joints.size(); ++i) {
        const Transform &local = i < pose.size() ? pose[i] : skeleton.joints[i].rest;
        int p = skeleton.joints[i].parent;
        out[i] = p >= 0 ? out[static_cast<std::size_t>(p)] * local : local;
    }
}

}
