#pragma once

#include "physics/world.hpp"

namespace numen::physics {

struct BodyData {
    Shape shape = Shape::sphere(0.5f);
    BodyType type = BodyType::Dynamic;
    Pose pose;
    Pose previous;
    Vec3 centre;
    Vec3 localCentre;
    Bounds3 bounds;
    Vec3 linearVelocity, angularVelocity;
    Vec3 force, torque;
    float mass = 0, inverseMass = 0;
    Mat3 inertiaLocal = Mat3::zero();
    Mat3 inverseInertiaLocal = Mat3::zero();
    Mat3 inverseInertia = Mat3::zero();
    float friction = 0.5f, restitution = 0;
    float linearDamping = 0, angularDamping = 0, gravityScale = 1;
    float innerRadius = 0;
    float sleepRadius = 0;
    std::uint32_t layer = 1, mask = 0xffffffffu;
    bool trigger = false, continuous = false, allowSleep = true, awake = true, alive = false;
    float sleepTime = 0;
    int proxy = -1;
    std::uint32_t generation = 0;
    std::uint64_t user = 0;
    std::vector<std::uint32_t> joints;

    bool dynamic() const { return type == BodyType::Dynamic; }
    bool moving() const { return type == BodyType::Kinematic && (squared(linearVelocity) > 0 || squared(angularVelocity) > 0); }
    bool active() const { return (dynamic() && awake) || moving(); }
};

enum class JointType : std::uint8_t { Ball, Hinge, Slider, Fixed, Distance, ConeTwist, SixDof };

struct AxisRow {
    AxisSettings settings;
    float impulse = 0, lowerImpulse = 0, upperImpulse = 0, driveImpulse = 0;
    Vec3 direction, sA, sB;
    float mass = 0, position = 0;
    float gamma = 0, bias = 0, softMass = 0;
};

struct JointData {
    JointType type = JointType::Ball;
    std::uint32_t a = 0, b = 0;
    bool alive = false;
    bool collideConnected = false;
    std::uint32_t generation = 0;

    Vec3 localAnchorA, localAnchorB;
    Vec3 localAxisA, localAxisB;
    Vec3 localReferenceA, localReferenceB;
    Quat relative;
    bool limit = false;
    float lower = 0, upper = 0;
    bool motor = false;
    float motorSpeed = 0, maxMotor = 0;
    float minDistance = 0, maxDistance = 0, restLength = 0;
    float frequency = 0, dampingRatio = 0;

    Vec3 pointImpulse;
    Vec3 angularImpulse;
    float perpendicularImpulse[2] = {0, 0};
    float lowerImpulse = 0, upperImpulse = 0, motorImpulse = 0, axialImpulse = 0;

    Vec3 rA, rB, axis, d;
    Vec3 basis1, basis2;
    Mat3 pointMass = Mat3::zero();
    Mat3 angularMass = Mat3::zero();
    Mat3 couplingLinear = Mat3::zero(), couplingAngular = Mat3::zero();
    float axialMass = 0;
    float softGamma = 0, softBias = 0, softMass = 0, rate = 0;
    Vec3 pointBias, angularBias;
    float perpendicularBias[2] = {0, 0};
    float perpendicularMass[3] = {0, 0, 0};
    float position = 0;

    Quat frameA, frameB;
    float swingSpan1 = 0, swingSpan2 = 0, frictionTorque = 0;
    bool drive = false;
    Quat driveTarget;
    float driveFrequency = 0, driveDamping = 1, driveMaxTorque = 0;
    float swingImpulse = 0;
    Vec3 frictionImpulse, driveImpulse;
    Vec3 swingAxis;
    float swingMass = 0, swingError = 0;
    Vec3 driveBias;
    Mat3 driveGamma = Mat3::zero();
    Mat3 driveMass = Mat3::zero();
    std::array<AxisRow, 6> rows;
    bool linearBlock = false, angularBlock = false;
    float breakForce = INFINITY, breakTorque = INFINITY;
};

void prepareJoint(JointData &joint, BodyData &a, BodyData &b, float dt, const WorldSettings &settings);
void solveJoint(JointData &joint, BodyData &a, BodyData &b, float dt);
float hingeAngleOf(const JointData &joint, const BodyData &a, const BodyData &b);
float sliderPositionOf(const JointData &joint, const BodyData &a, const BodyData &b);
void coneAnglesOf(const JointData &joint, const BodyData &a, const BodyData &b, float &swing, float &twist);
float sixDofPositionOf(const JointData &joint, const BodyData &a, const BodyData &b, int axis);
void jointReaction(const JointData &joint, Vec3 &linear, Vec3 &angular);

}
