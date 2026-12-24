#pragma once

#include "math.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace numen::render {

enum class Encoding : std::uint8_t { Srgb, Linear, Normal };

struct TextureData {
    int width = 0;
    int height = 0;
    Encoding encoding = Encoding::Srgb;
    std::vector<std::vector<std::uint8_t>> levels;

    bool empty() const { return width <= 0 || height <= 0 || levels.empty(); }
    int levelCount() const { return static_cast<int>(levels.size()); }
    int levelWidth(int level) const;
    int levelHeight(int level) const;
    const std::uint8_t *levelBytes(int level) const;
    std::size_t levelSize(int level) const;
    Vec4 texel(int level, int x, int y) const;
    Vec4 average(int level) const;
};

int mipCount(int width, int height);
float decodeSrgb(float encoded);
TextureData makeTexture(int width, int height, Encoding encoding, const std::vector<std::uint8_t> &rgba);
TextureData textureFromBytes(int width, int height, Encoding encoding, const std::uint8_t *rgba);
void buildMips(TextureData &texture);
TextureData solidTexture(Vec4 value, Encoding encoding);

struct HeightMap {
    int width = 0;
    int height = 0;
    float texelMetres = 0.001f;
    std::vector<float> values;

    float at(int x, int y) const;
};

TextureData normalsFromHeight(const HeightMap &height, float strength);
std::vector<float> cavity(const HeightMap &height, int radius, float depth);

enum class SurfaceKind { Bricks, Planks, Tiles, Cobbles, Concrete, Rock, Metal, Rust, Sand, Marble, Plaster, Asphalt, Grass, Earth, Snow, Ripstop, Fleece };

struct SurfaceRecipe {
    SurfaceKind kind = SurfaceKind::Bricks;
    int size = 512;
    std::uint32_t seed = 1;
    Vec3 base{0.5f, 0.5f, 0.5f};
    Vec3 second{0.5f, 0.5f, 0.5f};
    float wear = 0.4f;
    float roughness = 0.8f;
};

struct SurfaceMaps {
    TextureData albedo;
    TextureData normal;
    TextureData orm;
    TextureData emissive;
    float metresPerTile = 1;
};

SurfaceRecipe surfaceRecipe(SurfaceKind kind, std::uint32_t seed);
SurfaceMaps computeSurface(const SurfaceRecipe &recipe);
float tilesPerMetre(const SurfaceMaps &maps);
SurfaceMaps terrainAtlas(const SurfaceMaps &rock, const SurfaceMaps &ground, const SurfaceMaps &shore, const SurfaceMaps &snow,
                         Vec3 rockColour, Vec3 groundColour, Vec3 shoreColour, Vec3 snowColour);

float periodicNoise(float x, float y, int periodX, int periodY, std::uint32_t seed);
float periodicFbm(float x, float y, int periodX, int periodY, int octaves, std::uint32_t seed);

inline const std::uint8_t *levelBytesOf(const TextureData &texture, int level) { return texture.levelBytes(level); }

}
