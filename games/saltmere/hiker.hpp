#pragma once

#include "animation/skeleton.hpp"
#include "animation/state_machine.hpp"
#include "math.hpp"
#include "mesh.hpp"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace saltmere {

using numen::Quat;
using numen::Vec2;
using numen::Vec3;

enum Joint {
    Pelvis, Spine, Chest, Neck, Head,
    ShoulderL, ElbowL, WristL, ShoulderR, ElbowR, WristR,
    HipL, KneeL, AnkleL, ToeL, HipR, KneeR, AnkleR, ToeR,
    JointCount
};

struct FootIk {
    float left = 0;
    float right = 0;
    float pelvis = 0;
    float leftError = 0;
    float rightError = 0;
    bool active = false;
};

class Hiker {
public:
    Hiker();

    void animate(float dt, float speed, bool grounded, float climb);
    void pose(const numen::Transform &place, const std::function<float(Vec2)> &ground, const std::function<Vec3(Vec2)> &normal,
              bool grounded, float dt);
    const numen::render::MeshData &mesh(int group) const { return meshes_[std::size_t(group)]; }
    std::vector<std::string> takeSteps();
    std::string state() const;
    const FootIk &ik() const { return ik_; }
    Vec3 joint(int index) const { return world_[std::size_t(index)].position; }
    float blend() const { return machine_.fade(); }

private:
    struct Skin {
        Vec3 position;
        Vec3 normal;
        Vec3 albedo;
        float roughness = 0.8f;
        Vec2 uv;
        Vec3 tangent{1, 0, 0};
        std::array<int, 3> joints{0, 0, 0};
        std::array<float, 3> weights{1, 0, 0};
    };

    void buildSkeleton();
    void buildClips();
    void buildSkin();
    void skin(const numen::Transform &place);

    numen::animation::Skeleton skeleton_;
    numen::animation::StateMachine machine_;
    numen::animation::Pose pose_;
    std::vector<numen::Transform> model_;
    std::vector<numen::Transform> world_;
    std::vector<Skin> skin_;
    std::vector<std::uint32_t> indices_;
    std::array<numen::render::MeshData, 3> meshes_;
    struct Group {
        std::uint32_t first;
        int group;
    };
    std::vector<Group> groups_;
    std::vector<int> group_;
    std::vector<std::uint32_t> local_;
    std::vector<std::string> steps_;
    FootIk ik_;
    float pelvisOffset_ = 0;
    std::array<float, 2> footOffset_{0, 0};
    bool grounded_ = true;
};

}
