#pragma once

#include "math.hpp"

namespace nvmen::light {

using nvmen::Bounds3;
using nvmen::Mat4;
using nvmen::Quat;
using nvmen::Ray;
using nvmen::Vec3;
using nvmen::Vec4;

inline float component(Vec3 v, int axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

inline Bounds3 triangleBounds(Vec3 a, Vec3 b, Vec3 c) {
    Bounds3 bounds;
    bounds.include(a);
    bounds.include(b);
    bounds.include(c);
    return bounds;
}

inline Bounds3 transformBounds(const Mat4 &matrix, const Bounds3 &bounds) {
    Bounds3 out;
    if (bounds.empty()) return out;
    for (int corner = 0; corner < 8; ++corner) {
        Vec3 p{corner & 1 ? bounds.upper.x : bounds.lower.x, corner & 2 ? bounds.upper.y : bounds.lower.y,
               corner & 4 ? bounds.upper.z : bounds.lower.z};
        out.include(matrix.transformPoint(p));
    }
    return out;
}

}
