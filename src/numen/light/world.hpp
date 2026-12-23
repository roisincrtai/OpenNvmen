#pragma once

#include "bvh.hpp"
#include "geometry.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace numen::light {

struct Material {
    Vec3 colour{0.8f, 0.8f, 0.8f};
    float roughness = 0.5f;
    float metallic = 0;
    Vec3 emission{};
    float transmission = 0;
    float ior = 1.5f;
    float caustics = 0;
    float specular = 0.5f;
};

struct Mesh {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<std::uint32_t> indices;
    std::vector<std::uint32_t> materials;

    std::size_t triangles() const { return indices.size() / 3; }
};

struct Sun {
    Vec3 direction{0.3f, 0.8f, 0.2f};
    Vec3 colour{1.0f, 0.95f, 0.85f};
    float intensity = 0;
    float angularRadius = 0.02f;
};

struct Sky {
    Vec3 zenith{0.25f, 0.45f, 0.9f};
    Vec3 horizon{0.75f, 0.85f, 1.0f};
    Vec3 ground{0.3f, 0.28f, 0.25f};
    float intensity = 1;
    float clouds = 0;
    float glow = 0;
    float ambient = 0.25f;
};

struct PointLight {
    Vec3 position;
    Vec3 colour{1, 1, 1};
    float intensity = 0;
    float radius = 0;
};

struct Camera {
    Vec3 position{0, 1, 5};
    Vec3 target{0, 1, 0};
    Vec3 up{0, 1, 0};
    float verticalFov = 0.8f;
};

enum class Mode { Raster = 0, Hybrid = 1, Path = 2 };

struct Settings {
    Mode mode = Mode::Path;
    int width = 320;
    int height = 240;
    int samplesPerFrame = 1;
    int maxBounces = 8;
    int rouletteStart = 3;
    float exposure = 1;
    std::uint32_t seed = 0;
    int denoiseUntil = 64;
    bool denoise = true;
    float indirectLimit = 0;
};

struct Packed {
    std::vector<Vec4> nodes;
    std::vector<Vec4> triangles;
    std::vector<Vec4> normals;
    std::vector<Vec4> instances;
    std::vector<Vec4> materials;
    std::vector<Vec4> lights;
    std::vector<Vec4> frame;
    std::vector<float> rasterVertices;
    std::uint32_t topNodes = 0;
    std::uint32_t triangleCount = 0;
    std::uint32_t instanceCount = 0;
    std::uint32_t lightCount = 0;
    std::uint64_t geometryVersion = 0;
    std::uint64_t topologyVersion = 0;
};

constexpr int kFrameSize = 48;
constexpr int kMaxPointLights = 4;
constexpr int kNodeTexels = 2;
constexpr int kTriangleTexels = 3;
constexpr int kInstanceTexels = 12;
constexpr int kMaterialTexels = 3;
constexpr int kLightTexels = 4;
constexpr int kRasterFloatsPerVertex = 8;

struct MeshRange {
    std::uint32_t rootNode = 0;
    std::uint32_t firstTriangle = 0;
    std::uint32_t triangleCount = 0;
};

struct Block {
    const float *data = nullptr;
    std::size_t count = 0;
};

class World {
public:
    World();

    int addMaterial(const Material &material);
    int addMesh(const Mesh &mesh);
    int addInstance(int mesh, const Mat4 &transform);
    void setTransform(int instance, const Mat4 &transform);
    void setVisible(int instance, bool visible);
    void updateMesh(int mesh, const std::vector<Vec3> &positions, const std::vector<Vec3> &normals, bool rebuild = false);
    void setMaterial(int index, const Material &material);

    Material material(int index) const;
    const Mesh &mesh(int index) const;
    Mat4 transform(int instance) const;
    int meshCount() const;
    int instanceCount() const;
    int materialCount() const;

    Sun sun;
    Sky sky;
    std::vector<PointLight> points;
    Camera camera;
    Settings settings;

    void commit();
    void advance();
    const Packed &packed() const;
    const Bvh &top() const;
    const Bvh &bottom(int mesh) const;
    MeshRange range(int mesh) const;
    std::uint64_t changes() const;
    void touch();

    Mat4 viewProjection() const;
    Mat4 previousViewProjection() const;

    std::uint64_t triangles() const;
    std::uint64_t meshVersion(int mesh) const;
    int meshOfInstance(int instance) const;

    Block nodeBlock() const;
    Block triangleBlock() const;
    Block normalBlock() const;
    Block instanceBlock() const;
    Block materialBlock() const;
    Block lightBlock() const;
    Block frameBlock() const;
    std::uint64_t geometryVersion() const;
    std::uint64_t topologyVersion() const;
    int packedInstanceCount() const;
    std::uint32_t accumulated() const;
    double lastBuildMilliseconds() const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

Mesh boxMesh(Vec3 lower, Vec3 upper, std::uint32_t material, bool inward = false);
Mesh quadMesh(Vec3 corner, Vec3 u, Vec3 v, std::uint32_t material);
Mesh sphereMesh(Vec3 centre, float radius, int segments, int rings, std::uint32_t material);
Mesh gridMesh(Vec3 corner, Vec3 u, Vec3 v, int columns, int rows, std::uint32_t material);
void append(Mesh &into, const Mesh &from);
void computeNormals(Mesh &mesh);

}
