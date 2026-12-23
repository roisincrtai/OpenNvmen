#pragma once

#include "animation/skeleton.hpp"
#include "physics/world.hpp"

#include <string>
#include <vector>

namespace numen::physics {

struct RagdollBone {
    std::string joint;
    std::string end;
    float radius = 0.06f;
    float length = 0;
    float mass = 0;
    float swingSpan1 = 0.785398f, swingSpan2 = 0.785398f;
    float twistLower = -0.523599f, twistUpper = 0.523599f;
};

struct RagdollSettings {
    std::vector<RagdollBone> bones;
    Transform root;
    float density = 985;
    float friction = 0.7f;
    float restitution = 0;
    float linearDamping = 0.02f;
    float angularDamping = 0.2f;
    float jointFriction = 0.4f;
    std::uint32_t layer = 0x8000u;
    std::uint32_t mask = ~0x8000u;
    bool continuous = false;
};

class Ragdoll {
public:
    Ragdoll(World &world, const animation::Skeleton &skeleton, const animation::Pose &pose, const RagdollSettings &settings = {});
    Ragdoll(const Ragdoll &) = delete;
    Ragdoll &operator=(const Ragdoll &) = delete;
    Ragdoll(Ragdoll &&) = default;

    std::size_t size() const { return bones_.size(); }
    BodyId body(std::size_t bone) const { return bones_[bone].body; }
    JointId joint(std::size_t bone) const { return bones_[bone].joint; }
    int skeletonJoint(std::size_t bone) const { return bones_[bone].skeletonJoint; }
    int parent(std::size_t bone) const { return bones_[bone].parent; }
    int boneOf(int skeletonJoint) const;
    std::vector<BodyId> bodies() const;
    std::vector<JointId> joints() const;

    void read(animation::Pose &local) const;
    void modelTransforms(std::vector<Transform> &world) const;
    void drive(const animation::Pose &target, float frequency, float dampingRatio, float maxTorque);
    void relax();
    void setVelocity(Vec3 linear, Vec3 angular = {});
    void applyImpulse(std::size_t bone, Vec3 impulse, Vec3 point);
    void setBreakLimits(float maxForce, float maxTorque);
    float mass() const;
    Vec3 centreOfMass() const;
    Vec3 linearMomentum() const;
    float kineticEnergy() const;
    void destroy();

private:
    struct Bone {
        int skeletonJoint = -1;
        int parent = -1;
        BodyId body;
        JointId joint;
        Pose offset;
        Quat frameA, frameB;
    };

    std::vector<Pose> model(const animation::Pose &local) const;

    World *world_;
    std::vector<int> parents_;
    std::vector<int> order_;
    std::vector<Transform> local_;
    std::vector<int> boneOfJoint_;
    std::vector<Bone> bones_;
    Transform root_;
};

}
