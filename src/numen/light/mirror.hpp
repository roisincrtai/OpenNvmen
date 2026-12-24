#pragma once

#include "camera.hpp"
#include "light.hpp"
#include "mesh.hpp"
#include "texture.hpp"
#include "world.hpp"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace numen::light {

Vec3 terrainColour(const render::TerrainPalette &palette, Vec3 position, Vec3 normal, float &roughness);
Vec3 sampleColour(const render::TextureData &texture, float u, float v);

class Mirror {
public:
    Mirror();

    Settings settings;
    float environmentScale = 1;

    void begin(const render::Camera &camera, const render::Environment &environment, int width, int height);
    bool wants(std::uint64_t key, std::int64_t revision, const render::Material &material) const;
    void build(std::uint64_t key, std::int64_t revision, const render::MeshData &data, const render::Material &material, const render::TextureData *albedo,
               const render::TextureData *orm, const render::TextureData *emissive);
    void place(std::uint64_t key, const Transform &transform, bool visible, bool castsShadow);
    void addLight(const LocalLight &light);
    void end();

    const World &world() const { return world_; }
    World &edit() { return world_; }
    int meshes() const { return static_cast<int>(entries_.size()); }
    int instanceOf(std::uint64_t key) const;

private:
    struct Entry {
        int mesh = -1;
        int instance = -1;
        std::int64_t revision = -1;
        render::Material material;
        std::size_t vertices = 0;
        std::size_t indices = 0;
        bool seen = false;
        bool water = false;
    };

    int materialFor(bool water, float roughness, float metalness, Vec3 emission);

    World world_;
    render::Camera camera_;
    std::unordered_map<std::uint64_t, Entry> entries_;
    std::unordered_map<std::uint64_t, int> materials_;
    std::vector<LocalLight> lights_;
    bool started_ = false;
};

}
