#pragma once

#include "physics/world.hpp"

namespace numen::physics {

struct CharacterSettings {
    float radius = 0.3f;
    float halfHeight = 0.6f;
    float maxSlope = 0.785398f;
    float stepHeight = 0.35f;
    float snapDistance = 0.2f;
    float skin = 0.01f;
    int iterations = 4;
    Vec3 up{0, 1, 0};
    QueryFilter filter;
};

class CharacterController {
public:
    CharacterController(const World &world, CharacterSettings settings, Vec3 position);

    const CharacterSettings &settings() const { return settings_; }
    const Shape &shape() const { return shape_; }
    Vec3 position() const { return position_; }
    Vec3 footPosition() const { return position_ - settings_.up * (settings_.halfHeight + settings_.radius); }
    void setPosition(Vec3 position) { position_ = position; }
    bool grounded() const { return grounded_; }
    Vec3 groundNormal() const { return groundNormal_; }
    BodyId ground() const { return ground_; }
    float verticalSpeed() const { return verticalSpeed_; }

    void move(Vec3 displacement);
    void update(float seconds, Vec3 walkVelocity);
    void jump(float speed);
    bool walkable(Vec3 normal) const;

private:
    struct Sweep {
        bool hit = false;
        float travel = 0;
        Vec3 normal;
        Vec3 point;
        BodyId body;
    };
    Pose poseAt(Vec3 position) const { return {position, orientation_}; }
    Vec3 slide(Vec3 start, Vec3 motion, bool &blocked) const;
    Sweep sweep(Vec3 start, Vec3 motion) const;
    bool supports(const Sweep &s) const;
    void depenetrate();
    void probeGround(bool snap);

    const World &world_;
    CharacterSettings settings_;
    Shape shape_;
    Quat orientation_;
    Vec3 position_;
    bool grounded_ = false;
    bool jumping_ = false;
    Vec3 groundNormal_{0, 1, 0};
    BodyId ground_;
    float verticalSpeed_ = 0;
};

}
