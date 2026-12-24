#pragma once

#include "asset/gltf.hpp"
#include "math.hpp"
#include "scene/spatial.hpp"

#include <cstdint>
#include <vector>

namespace numen::asset {

Bounds3 computeBounds(const std::vector<Vec3> &positions);
scene::Sphere computeBoundingSphere(const std::vector<Vec3> &positions);
void computeBounds(Primitive &primitive);

void unweld(Primitive &primitive);
void computeFlatNormals(Primitive &primitive);
std::vector<Vec3> computeSmoothNormals(const std::vector<Vec3> &positions, const std::vector<std::uint32_t> &indices);
std::vector<Vec4> computeTangents(const std::vector<Vec3> &positions, const std::vector<Vec3> &normals,
                                  const std::vector<Vec2> &uvs, const std::vector<std::uint32_t> &indices);

std::vector<std::uint32_t> triangulate(PrimitiveMode mode, const std::vector<std::uint32_t> &indices);

std::size_t weldVertices(Primitive &primitive);
void optimizeVertexFetch(Primitive &primitive);
std::vector<std::uint32_t> optimizeVertexCache(const std::vector<std::uint32_t> &indices, std::size_t vertexCount);
float averageCacheMissRatio(const std::vector<std::uint32_t> &indices, std::size_t vertexCount, std::size_t cacheSize = 16);
void optimize(Primitive &primitive);

struct SimplifyResult {
    std::vector<std::uint32_t> indices;
    float error = 0;
};

SimplifyResult simplify(const std::vector<Vec3> &positions, const std::vector<std::uint32_t> &indices,
                        std::size_t targetIndexCount, float maxError = 1e30f);

struct Lod {
    std::vector<std::uint32_t> indices;
    float error = 0;
};

std::vector<Lod> generateLods(const Primitive &primitive, const std::vector<float> &ratios, float maxError = 1e30f);

}
