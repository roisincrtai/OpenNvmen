#pragma once

#include "math.hpp"

#include <array>

namespace numen::scene {

Quat quatFromRotationMatrix(const Mat4 &m);
Transform decompose(const Mat4 &m);
Mat4 inverseOrIdentity(const Mat4 &m);
Vec3 translationOf(const Mat4 &m);
Mat4 composeMatrix(const Transform &t);
Mat4 multiplyAffine(const Mat4 &a, const Mat4 &b);

float distance(const Bounds3 &bounds, Vec3 point);

struct Sphere {
    Vec3 centre;
    float radius = -1;

    bool empty() const { return radius < 0; }
    bool contains(Vec3 p, float tolerance = 1e-4f) const { return length(p - centre) <= radius + tolerance; }
};

struct Plane {
    Vec3 normal;
    float offset = 0;

    float signedDistance(Vec3 p) const { return dot(normal, p) + offset; }
};

struct Frustum {
    enum Side { Left, Right, Bottom, Top, Near, Far };

    std::array<Plane, 6> planes;

    static Frustum fromMatrix(const Mat4 &viewProjection, ClipDepth depth);
    bool contains(Vec3 point) const;
    bool intersects(const Bounds3 &bounds) const;
    bool intersects(const Sphere &sphere) const;
};

}
