#pragma once

#include "math.hpp"
#include "mesh.hpp"
#include "terrain.hpp"

#include <cstdint>
#include <vector>

namespace dustline {

using nvmen::Quat;
using nvmen::Vec2;
using nvmen::Vec3;

struct RoadSample {
    Vec3 position;
    Vec3 tangent{0, 0, 1};
    Vec3 side{1, 0, 0};
    float distance = 0;
    float curvature = 0;
    float speed = 30;
};

enum class PropKind { Bale, Drum, Pallet, Post, Rail };

struct PropPlace {
    PropKind kind = PropKind::Bale;
    Vec3 position;
    Quat rotation;
    int post = -1;
    int postB = -1;
};

struct Tree {
    Vec3 root;
    float height = 10;
    float turn = 0;
    std::uint32_t seed = 1;
};

struct Rock {
    Vec3 centre;
    float radius = 1;
    std::uint32_t seed = 1;
    bool solid = false;
};

struct Nearest {
    int index = 0;
    float lateral = 0;
    float distance = 1e9f;
    float along = 0;
};

struct Course {
    nvmen::procedural::Heightfield field;
    std::vector<RoadSample> road;
    float length = 0;
    float width = 7.5f;
    std::vector<float> gates;
    std::vector<PropPlace> props;
    std::vector<Tree> trees;
    std::vector<Rock> rocks;

    Course();
    float height(Vec2 xz) const;
    Vec3 normal(Vec2 xz) const;
    Nearest nearest(Vec3 p, int hint, int window) const;
    Nearest nearest(Vec3 p) const;
    const RoadSample &at(float distance) const;
    int indexAt(float distance) const;

private:
    std::vector<std::vector<int>> buckets_;
    int bucketColumns_ = 0;
    float bucketSize_ = 12;
    Vec2 bucketOrigin_;
    void buildRoad();
    void carve();
    void place();
    void bucket();
};

std::vector<nvmen::render::MeshData> terrainMeshes(const Course &course);
nvmen::render::MeshData roadMesh(const Course &course);
nvmen::render::MeshData gateMesh(const Course &course, int gate);
nvmen::render::MeshData treeMesh(const Course &course, int part, int parts);
nvmen::render::MeshData rockMesh(const Course &course);
nvmen::render::MeshData propMesh(PropKind kind);
Vec3 propHalfExtents(PropKind kind);
float propMass(PropKind kind);

}
