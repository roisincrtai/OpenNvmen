#pragma once

#include "look.hpp"
#include "math.hpp"
#include "terrain.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace numen::render {

inline constexpr int kVertexFloats = 14;
inline constexpr int kSurfaceFloats = 6;

enum class VertexLayout : std::uint8_t { Base = 1, Surface = 2 };

inline constexpr std::uint32_t kMapAlbedo = 1;
inline constexpr std::uint32_t kMapNormal = 2;
inline constexpr std::uint32_t kMapOrm = 4;
inline constexpr std::uint32_t kMapEmissive = 8;

struct Vertex {
    Vec3 position;
    Vec3 normal{0, 1, 0};
    Vec3 albedo{0.5f, 0.5f, 0.5f};
    float roughness = 0.8f;
    float metalness = 0;
    float sunlight = 1;
    float occlusion = 1;
    float depth = 0;
    Vec2 uv;
    Vec4 tangent;
};

struct MeshData {
    std::vector<float> vertices;
    std::vector<float> surface;
    std::vector<std::uint32_t> indices;
    Bounds3 bounds;

    std::size_t vertexCount() const { return vertices.size() / kVertexFloats; }
    bool hasSurface() const { return !surface.empty() && surface.size() == vertexCount() * kSurfaceFloats; }
    VertexLayout layout() const { return hasSurface() ? VertexLayout::Surface : VertexLayout::Base; }
    std::size_t indexCount() const { return indices.size(); }
    std::size_t triangleCount() const { return indices.size() / 3; }
    void add(const Vertex &vertex);
    void triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c);
    Vertex vertex(std::size_t index) const;
};

void copyVertices(const MeshData &mesh, float *out);
void copySurface(const MeshData &mesh, float *out);
void copyIndices(const MeshData &mesh, std::uint32_t *out);
void computeTangents(MeshData &mesh);

enum class Projection { Box, Planar, Cylindrical, Spherical };

void projectSurface(MeshData &mesh, Projection projection, float tilesPerMetre);

enum class Shading { Surface, Terrain, Water };

struct TerrainPalette {
    Vec3 grass{0.11f, 0.17f, 0.05f};
    Vec3 meadow{0.24f, 0.25f, 0.10f};
    Vec3 rock{0.26f, 0.23f, 0.20f};
    Vec3 snow{0.86f, 0.89f, 0.94f};
    Vec3 sand{0.46f, 0.40f, 0.30f};
    float snowLine = 900;
    float snowBlend = 140;
    float snowSlope = 0.62f;
    float rockSlope = 0.78f;
    float rockBlend = 0.06f;
    float sandHeight = 3;
    float waterLevel = -1e6f;
    float detail = 1;
    float detailScale = 0.08f;
    Vec4 layerTiles{0.5f, 0.67f, 0.5f, 0.33f};
    float layerFade = 12000;
    float macro = 0;
    float macroScale = 150;
};

struct SurfaceLook {
    Vec2 uvScale{1, 1};
    Vec2 uvOffset;
    Vec3 tint{1, 1, 1};
    float normalScale = 1;
    float occlusionStrength = 1;
    float roughness = 1;
    float metalness = 1;
    Vec3 emissive{1, 1, 1};
    float emissiveIntensity = 0;
    float triplanarScale = 1;
    float triplanarSharpness = 4;
    float clearCoat = 0;
    float clearCoatRoughness = 0.04f;
    bool clearCoatMask = false;
};

struct Material {
    Shading shading = Shading::Surface;
    bool followsCamera = false;
    float snap = 8;
    float detail = 0;
    float detailScale = 0.1f;
    TerrainPalette palette;
    Look look;
    SurfaceLook surface;
};

void append(MeshData &mesh, const MeshData &part, const Transform &transform);
MeshData box(Vec3 size, Vec3 albedo, float roughness);
MeshData sphere(float radius, int segments, int rings, Vec3 albedo, float roughness);
MeshData cylinder(float radius, float height, int segments, Vec3 albedo, float roughness);
MeshData cone(float radius, float height, int segments, Vec3 albedo, float roughness);
MeshData plane(Vec2 centre, Vec2 size, int columns, int rows, Vec3 albedo, float roughness);
MeshData terrain(const procedural::Heightfield &field, Vec3 towardSun);
std::vector<MeshData> terrainTiles(const procedural::Heightfield &field, Vec3 towardSun, int tiles);
std::vector<MeshData> terrainTiles(const procedural::Heightfield &field, Vec3 towardSun, int tiles, int step, float skirt);
MeshData water(const procedural::Heightfield *floor, float level, Vec2 centre, Vec2 size, int columns, int rows, Vec3 towardSun);
MeshData ocean(float spacing, float radius, int segments, float growth);

}
