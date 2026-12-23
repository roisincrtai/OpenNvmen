#pragma once

#include "camera.hpp"
#include "math.hpp"
#include "scene/light.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace numen::render {

inline constexpr int kLightFloats = 20;
inline constexpr int kMaxLights = 1024;
inline constexpr int kMaxLightsPerCluster = 96;
inline constexpr int kShadowTileFloats = 20;

enum class LightShape : std::uint8_t { Point = 1, Spot = 2, Rectangle = 3, Disc = 4 };

struct ClusterSettings {
    int columns = 16;
    int rows = 9;
    int slices = 24;
    float reach = 0;
};

struct LocalShadowSettings {
    bool enabled = true;
    int atlasSize = 2048;
    int tileSize = 512;
    float bias = 0.0015f;
    float normalOffset = 1.5f;
    float nearPlane = 0.05f;
};

struct ShadowTile {
    int light = -1;
    int face = 0;
    Mat4 matrix;
    Vec4 rect;
    Vec3 eye;
    float farPlane = 1;
};

float effectiveRange(const scene::Light &light);
Vec3 blackbody(float kelvin);
Mat4 faceView(Vec3 eye, int face);
Mat4 faceViewProjection(Vec3 eye, int face, float nearPlane, float farPlane, ClipDepth depth);
int cubeFace(Vec3 direction);

class LightList {
public:
    void clear();
    int add(const scene::Light &light, Vec3 position, Vec3 direction, Vec3 right);
    int count() const { return static_cast<int>(lights_.size()); }
    const scene::Light &light(int index) const { return lights_[static_cast<std::size_t>(index)].light; }
    Vec3 position(int index) const { return lights_[static_cast<std::size_t>(index)].position; }

    void build(const Camera &camera, float aspect, const ClusterSettings &clusters, const LocalShadowSettings &shadows, ClipDepth depth);

    const float *lightData() const { return data_.data(); }
    std::size_t lightFloats() const { return data_.size(); }
    const std::uint32_t *clusterData() const { return ranges_.data(); }
    std::size_t clusterCount() const { return ranges_.size() / 2; }
    const std::uint32_t *indexData() const { return indices_.data(); }
    std::size_t indexCount() const { return indices_.size(); }
    int columns() const { return columns_; }
    int rows() const { return rows_; }
    int slices() const { return slices_; }
    float nearDepth() const { return near_; }
    float farDepth() const { return far_; }
    int clusterAt(Vec3 viewPoint, float tanHalfX, float tanHalfY) const;
    std::vector<int> lightsIn(int cluster) const;

    int shadowTileCount() const { return static_cast<int>(tiles_.size()); }
    const ShadowTile &shadowTile(int index) const { return tiles_[static_cast<std::size_t>(index)]; }
    const float *shadowData() const { return shadowData_.data(); }
    std::size_t shadowFloats() const { return shadowData_.size(); }
    int shadowAtlasSize() const { return atlas_; }

private:
    struct Placed {
        scene::Light light;
        Vec3 position;
        Vec3 direction;
        Vec3 right;
        float range = 1;
        int shadow = -1;
    };

    std::vector<Placed> lights_;
    std::vector<float> data_;
    std::vector<std::uint32_t> ranges_;
    std::vector<std::uint32_t> indices_;
    std::vector<ShadowTile> tiles_;
    std::vector<float> shadowData_;
    int columns_ = 1;
    int rows_ = 1;
    int slices_ = 1;
    int atlas_ = 0;
    float near_ = 0.1f;
    float far_ = 100;
};

inline const float *lightDataOf(const LightList &list) { return list.lightData(); }
inline const std::uint32_t *clusterDataOf(const LightList &list) { return list.clusterData(); }
inline const std::uint32_t *indexDataOf(const LightList &list) { return list.indexData(); }
inline const float *shadowDataOf(const LightList &list) { return list.shadowData(); }
inline ShadowTile shadowTileOf(const LightList &list, int index) { return list.shadowTile(index); }

}
