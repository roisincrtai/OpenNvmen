#pragma once

#include "physics/shapes.hpp"

namespace numen::physics {

struct Convex {
    enum class Kind : std::uint8_t { Point, Segment, Box, Hull, Triangle };

    Kind kind = Kind::Point;
    Vec3 corners[3];
    Vec3 halfExtents;
    const ConvexHull *hull = nullptr;
    float radius = 0;
    Pose pose;

    static Convex of(const Shape &shape, const Pose &pose);
    static Convex triangle(Vec3 a, Vec3 b, Vec3 c, const Pose &pose);
    static Convex point(Vec3 p, float radius);

    Vec3 localCoreSupport(Vec3 d) const;
    Vec3 coreSupport(Vec3 d) const { return pose.apply(localCoreSupport(pose.rotateInverse(d))); }
    Vec3 support(Vec3 d) const {
        Vec3 core = coreSupport(d);
        return radius > 0 ? core + direction(d, Vec3{1, 0, 0}) * radius : core;
    }
    Vec3 centre() const;
    bool polyhedral() const { return kind == Kind::Box || kind == Kind::Hull || kind == Kind::Triangle; }
};

struct SimplexVertex {
    Vec3 a, b, w;
};

struct Simplex {
    SimplexVertex v[4];
    float weight[4] = {1, 0, 0, 0};
    int count = 0;
};

struct Distance {
    float distance = 0;
    Vec3 pointA, pointB;
    bool overlap = false;
    int iterations = 0;
    Simplex simplex;
};

struct Penetration {
    Vec3 normal;
    float depth = 0;
    Vec3 pointA, pointB;
    int iterations = 0;
};

struct Cast {
    float fraction = 0;
    Vec3 normal;
    Vec3 point;
    bool initialOverlap = false;
};

Distance gjk(const Convex &a, const Convex &b, bool withMargins = false);
std::optional<Penetration> epa(const Convex &a, const Convex &b);
std::optional<Cast> cast(const Convex &a, Vec3 translation, const Convex &b, float tolerance = 1e-4f);

}
