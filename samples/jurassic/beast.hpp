#pragma once

#include "mesh.hpp"
#include "texture.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace jurassic {

using nvmen::Vec2;
using nvmen::Vec3;

enum class Kind { Allosaurus, Brachiosaurus, Stegosaurus, Dryosaurus };

inline constexpr int kKinds = 4;

struct Bone {
    std::string name;
    int parent = -1;
    Vec3 head;
    Vec3 tail;
};

struct Leg {
    int upper = -1;
    int lower = -1;
    int foot = -1;
    int toes = -1;
    float side = 1;
    float phase = 0;
    bool front = false;
    Vec3 hip;
    Vec3 knee;
    Vec3 ankle;
    Vec3 ball;
};

struct Weights {
    std::array<std::uint16_t, 4> bones{};
    std::array<float, 4> amounts{};
};

struct Skinned {
    nvmen::render::MeshData mesh;
    std::vector<Weights> weights;
};

struct Beast {
    Kind kind = Kind::Allosaurus;
    std::vector<Bone> bones;
    std::vector<int> spine;
    std::vector<int> neck;
    std::vector<int> tail;
    int hips = 0;
    int head = -1;
    int jaw = -1;
    std::vector<Leg> legs;
    Skinned skin;
    Skinned hard;
    float length = 0;
    float hipHeight = 0;
    float stride = 0;
    float duty = 0.62f;
    float lift = 0.2f;
    float pace = 1.4f;
    float weight = 1;
};

Beast beast(Kind kind, std::uint32_t seed, float detail);

struct SkinRecipe {
    int size = 1024;
    float metres = 0.5f;
    int scales = 34;
    float relief = 0.004f;
    float gloss = 0.35f;
    std::uint32_t seed = 1;
};

nvmen::render::SurfaceMaps hide(const SkinRecipe &recipe);
nvmen::render::SurfaceMaps keratin(std::uint32_t seed);
nvmen::render::SurfaceMaps maps(const nvmen::render::HeightMap &height, const std::vector<float> &tone, const std::vector<float> &groove, float gloss, float metres);

}
