#pragma once

#include "animation/clip.hpp"
#include "math.hpp"
#include "scene/camera.hpp"
#include "scene/light.hpp"
#include "scene/spatial.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace numen::asset {

struct TextureRef {
    int texture = -1;
    int texCoord = 0;
    float scale = 1;

    bool valid() const { return texture >= 0; }
};

enum class AlphaMode { Opaque, Mask, Blend };

struct Material {
    std::string name;
    Vec4 baseColorFactor{1, 1, 1, 1};
    TextureRef baseColorTexture;
    float metallicFactor = 1;
    float roughnessFactor = 1;
    TextureRef metallicRoughnessTexture;
    TextureRef normalTexture;
    TextureRef occlusionTexture;
    TextureRef emissiveTexture;
    Vec3 emissiveFactor{0, 0, 0};
    float emissiveStrength = 1;
    AlphaMode alphaMode = AlphaMode::Opaque;
    float alphaCutoff = 0.5f;
    bool doubleSided = false;
    bool unlit = false;
};

struct Image {
    std::string name;
    std::string uri;
    std::string mimeType;
    int bufferView = -1;
    std::vector<std::uint8_t> bytes;
};

struct Sampler {
    int magFilter = -1;
    int minFilter = -1;
    int wrapS = 10497;
    int wrapT = 10497;
};

struct Texture {
    std::string name;
    int source = -1;
    int sampler = -1;
};

struct MorphTargetData {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<Vec3> tangents;
};

enum class PrimitiveMode { Points = 0, Lines = 1, LineLoop = 2, LineStrip = 3, Triangles = 4, TriangleStrip = 5, TriangleFan = 6 };

struct Primitive {
    PrimitiveMode mode = PrimitiveMode::Triangles;
    std::vector<Vec3> positions;
    std::vector<Vec3> normals;
    std::vector<Vec4> tangents;
    std::vector<Vec2> uv0;
    std::vector<Vec2> uv1;
    std::vector<Vec4> colours;
    std::vector<std::array<std::uint16_t, 4>> joints;
    std::vector<Vec4> weights;
    std::vector<std::uint32_t> indices;
    std::vector<MorphTargetData> targets;
    int material = -1;
    Bounds3 bounds;
    scene::Sphere sphere;
    bool generatedNormals = false;
    bool generatedTangents = false;

    std::size_t vertexCount() const { return positions.size(); }
    std::size_t triangleCount() const { return mode == PrimitiveMode::Triangles ? indices.size() / 3 : 0; }
};

struct Mesh {
    std::string name;
    std::vector<Primitive> primitives;
    std::vector<float> weights;
    std::vector<std::string> targetNames;
};

struct Skin {
    std::string name;
    std::vector<int> joints;
    std::vector<Mat4> inverseBind;
    int skeleton = -1;
};

struct CameraData {
    std::string name;
    scene::Camera camera;
    bool aspectGiven = false;
};

struct LightData {
    std::string name;
    scene::Light light;
};

struct Node {
    std::string name;
    int parent = -1;
    std::vector<int> children;
    Transform transform;
    bool fromMatrix = false;
    int mesh = -1;
    int skin = -1;
    int camera = -1;
    int light = -1;
    std::vector<float> weights;
};

enum class AnimationPath { Translation, Rotation, Scale, Weights };

struct AnimationSampler {
    std::vector<float> input;
    std::vector<float> output;
    animation::Interpolation interpolation = animation::Interpolation::Linear;
    int components = 0;
};

struct AnimationChannel {
    int node = -1;
    AnimationPath path = AnimationPath::Translation;
    int sampler = -1;
};

struct Animation {
    std::string name;
    std::vector<AnimationChannel> channels;
    std::vector<AnimationSampler> samplers;
    float duration() const;
};

struct SceneData {
    std::string name;
    std::vector<int> nodes;
};

struct Document {
    std::string version;
    std::string generator;
    std::vector<std::string> extensionsUsed;
    std::vector<std::vector<std::uint8_t>> buffers;
    std::vector<Mesh> meshes;
    std::vector<Material> materials;
    std::vector<Texture> textures;
    std::vector<Image> images;
    std::vector<Sampler> samplers;
    std::vector<Skin> skins;
    std::vector<Animation> animations;
    std::vector<Node> nodes;
    std::vector<CameraData> cameras;
    std::vector<LightData> lights;
    std::vector<SceneData> scenes;
    int defaultScene = -1;
    std::vector<std::string> warnings;

    int findNode(std::string_view name) const;
    std::vector<int> rootNodes(int scene = -1) const;
};

struct LoadOptions {
    bool generateNormals = true;
    bool generateTangents = true;
    bool loadExternalImages = false;
};

std::optional<Document> loadGltf(const std::filesystem::path &path, std::string *error = nullptr,
                                 const LoadOptions &options = {});
std::optional<Document> parseGltf(std::string_view json, const std::filesystem::path &baseDirectory,
                                  std::string *error = nullptr, const LoadOptions &options = {},
                                  const std::vector<std::uint8_t> *glbBinary = nullptr);
std::optional<Document> parseGlb(const std::vector<std::uint8_t> &bytes, const std::filesystem::path &baseDirectory,
                                 std::string *error = nullptr, const LoadOptions &options = {});
bool isGlb(const std::vector<std::uint8_t> &bytes);

}
