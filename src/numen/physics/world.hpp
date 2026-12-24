#pragma once

#include "physics/collide.hpp"
#include "physics/tree.hpp"

#include <optional>
#include <unordered_map>
#include <vector>

namespace numen {
class JobSystem;
}

namespace numen::physics {

enum class BodyType : std::uint8_t { Static, Kinematic, Dynamic };
enum class PositionCorrection : std::uint8_t { Baumgarte, SplitImpulse };

struct BodyId {
    std::uint32_t index = 0xffffffffu;
    std::uint32_t generation = 0;
    bool valid() const { return index != 0xffffffffu; }
    bool operator==(const BodyId &) const = default;
};

struct JointId {
    std::uint32_t index = 0xffffffffu;
    std::uint32_t generation = 0;
    bool valid() const { return index != 0xffffffffu; }
    bool operator==(const JointId &) const = default;
};

struct BodySettings {
    Shape shape = Shape::sphere(0.5f);
    BodyType type = BodyType::Dynamic;
    Vec3 position;
    Quat rotation;
    Vec3 linearVelocity;
    Vec3 angularVelocity;
    float density = 1000;
    float mass = 0;
    float friction = 0.5f;
    float restitution = 0;
    float linearDamping = 0;
    float angularDamping = 0.05f;
    float gravityScale = 1;
    std::uint32_t layer = 1;
    std::uint32_t mask = 0xffffffffu;
    bool trigger = false;
    bool continuous = false;
    bool allowSleep = true;
    bool awake = true;
    std::uint64_t user = 0;
};

struct WorldSettings {
    Vec3 gravity{0, -9.81f, 0};
    float timeStep = 1.0f / 60.0f;
    int maxSubSteps = 8;
    int substeps = 4;
    int velocityIterations = 2;
    int relaxIterations = 1;
    int positionIterations = 2;
    PositionCorrection correction = PositionCorrection::Baumgarte;
    float contactHertz = 30;
    float contactDampingRatio = 10;
    float baumgarte = 0.2f;
    float linearSlop = 0.005f;
    float speculativeDistance = 0.02f;
    float maxCorrectionSpeed = 3.0f;
    float restitutionThreshold = 1.0f;
    float matchTolerance = 0.02f;
    float fatMargin = 0.1f;
    bool warmStarting = true;
    bool sleeping = true;
    float timeToSleep = 0.5f;
    float sleepSpeed = 0.05f;
    bool continuous = true;
    JobSystem *jobs = nullptr;
};

struct DebugLine {
    Vec3 a, b;
    std::uint32_t colour = 0xffffffffu;
};

struct DebugDrawSettings {
    bool bodies = true;
    bool contacts = true;
    bool joints = true;
    bool bounds = false;
    float normalLength = 0.2f;
    float axisLength = 0.15f;
    int circleSegments = 16;
};

struct TriggerEvent {
    BodyId trigger;
    BodyId other;
    bool entered = true;
};

struct QueryFilter {
    std::uint32_t mask = 0xffffffffu;
    BodyId ignore;
    bool triggers = false;
};

struct RayResult {
    BodyId body;
    float distance = 0;
    Vec3 point;
    Vec3 normal;
    int feature = -1;
};

struct ShapeCastResult {
    BodyId body;
    float fraction = 0;
    Vec3 point;
    Vec3 normal;
};

struct StepStatistics {
    int bodies = 0;
    int awakeBodies = 0;
    int pairs = 0;
    int touching = 0;
    int contactPoints = 0;
    int islands = 0;
    int continuousHits = 0;
    double broadSeconds = 0;
    double narrowSeconds = 0;
    double solveSeconds = 0;
    double totalSeconds = 0;
};

struct BallJointSettings {
    BodyId a, b;
    Vec3 anchor;
    bool collideConnected = false;
};

struct HingeJointSettings {
    BodyId a, b;
    Vec3 anchor;
    Vec3 axis{0, 0, 1};
    bool limit = false;
    float lower = 0, upper = 0;
    bool motor = false;
    float motorSpeed = 0, maxMotorTorque = 0;
    bool collideConnected = false;
};

struct SliderJointSettings {
    BodyId a, b;
    Vec3 anchor;
    Vec3 axis{1, 0, 0};
    bool limit = false;
    float lower = 0, upper = 0;
    bool motor = false;
    float motorSpeed = 0, maxMotorForce = 0;
    bool collideConnected = false;
};

struct FixedJointSettings {
    BodyId a, b;
    Vec3 anchor;
    bool collideConnected = false;
};

struct DistanceJointSettings {
    BodyId a, b;
    Vec3 anchorA, anchorB;
    float minDistance = -1, maxDistance = -1, restLength = -1;
    float frequency = 0, dampingRatio = 0;
    bool collideConnected = true;
};

struct ConeTwistJointSettings {
    BodyId a, b;
    Vec3 anchor;
    Quat frame;
    float swingSpan1 = 0.785398f, swingSpan2 = 0.785398f;
    float twistLower = -0.785398f, twistUpper = 0.785398f;
    float frictionTorque = 0;
    bool collideConnected = false;
};

enum class Motion : std::uint8_t { Locked, Limited, Free };

struct AxisSettings {
    Motion motion = Motion::Locked;
    float lower = 0, upper = 0;
    bool drive = false;
    float target = 0, targetVelocity = 0;
    float frequency = 0, dampingRatio = 1;
    float maxEffort = INFINITY;
};

struct SixDofJointSettings {
    BodyId a, b;
    Vec3 anchor;
    Quat frame;
    std::array<AxisSettings, 3> linear;
    std::array<AxisSettings, 3> angular;
    bool collideConnected = false;
};

struct JointBreakEvent {
    JointId joint;
    BodyId a, b;
    Vec3 force;
    Vec3 torque;
};

struct BodyData;
struct JointData;

struct Pair {
    std::uint32_t a = 0, b = 0;
    bool trigger = false;
    bool inside = false;
    bool touching = false;
    int count = 0;
    float friction = 0, restitution = 0;
    struct Point {
        Vec3 localA, localB;
        Vec3 normal;
        float separation = 0;
        float normalImpulse = 0;
        float tangentImpulse1 = 0, tangentImpulse2 = 0;
    };
    std::array<Point, ContactSet::capacity> points;
};

class World {
public:
    explicit World(WorldSettings settings = {});
    ~World();
    World(const World &) = delete;
    World &operator=(const World &) = delete;

    const WorldSettings &settings() const { return settings_; }
    WorldSettings &settings() { return settings_; }

    BodyId createBody(const BodySettings &settings);
    void destroyBody(BodyId id);
    bool valid(BodyId id) const;
    int bodyCount() const { return bodyCount_; }

    BodyType type(BodyId id) const;
    const Shape &shape(BodyId id) const;
    Pose pose(BodyId id) const;
    Pose previousPose(BodyId id) const;
    Vec3 position(BodyId id) const { return pose(id).position; }
    Quat rotation(BodyId id) const { return pose(id).rotation; }
    Vec3 centreOfMass(BodyId id) const;
    Vec3 linearVelocity(BodyId id) const;
    Vec3 angularVelocity(BodyId id) const;
    float mass(BodyId id) const;
    Mat3 inertia(BodyId id) const;
    bool awake(BodyId id) const;
    bool trigger(BodyId id) const;
    float friction(BodyId id) const;
    float restitution(BodyId id) const;
    std::uint64_t user(BodyId id) const;
    Bounds3 bounds(BodyId id) const;

    void setPose(BodyId id, Vec3 position, Quat rotation);
    void setLinearVelocity(BodyId id, Vec3 velocity);
    void setAngularVelocity(BodyId id, Vec3 velocity);
    void applyForce(BodyId id, Vec3 force);
    void applyForceAt(BodyId id, Vec3 force, Vec3 point);
    void applyTorque(BodyId id, Vec3 torque);
    void applyImpulse(BodyId id, Vec3 impulse);
    void applyImpulseAt(BodyId id, Vec3 impulse, Vec3 point);
    void moveKinematic(BodyId id, Vec3 position, Quat rotation, float seconds);
    void wake(BodyId id);
    void sleep(BodyId id);
    void setFriction(BodyId id, float friction);
    void setRestitution(BodyId id, float restitution);
    void setLayer(BodyId id, std::uint32_t layer, std::uint32_t mask);

    JointId createJoint(const BallJointSettings &settings);
    JointId createJoint(const HingeJointSettings &settings);
    JointId createJoint(const SliderJointSettings &settings);
    JointId createJoint(const FixedJointSettings &settings);
    JointId createJoint(const DistanceJointSettings &settings);
    JointId createJoint(const ConeTwistJointSettings &settings);
    JointId createJoint(const SixDofJointSettings &settings);
    void destroyJoint(JointId id);
    bool valid(JointId id) const;
    float hingeAngle(JointId id) const;
    float sliderPosition(JointId id) const;
    float jointDistance(JointId id) const;
    void setMotor(JointId id, bool enabled, float speed, float maxEffort);
    void setLimit(JointId id, bool enabled, float lower, float upper);
    void setBreakLimits(JointId id, float maxForce, float maxTorque);
    void setConeTwistDrive(JointId id, bool enabled, Quat target, float frequency, float dampingRatio, float maxTorque);
    void setSixDofAxis(JointId id, int axis, const AxisSettings &settings);
    float coneSwingAngle(JointId id) const;
    float coneTwistAngle(JointId id) const;
    float sixDofPosition(JointId id, int axis) const;
    Vec3 jointForce(JointId id) const;
    Vec3 jointTorque(JointId id) const;
    BodyId jointBodyA(JointId id) const;
    BodyId jointBodyB(JointId id) const;
    const std::vector<JointBreakEvent> &jointBreakEvents() const { return breaks_; }
    void debugLines(std::vector<DebugLine> &out, const DebugDrawSettings &settings = {}) const;

    void step();
    int update(float elapsedSeconds);
    float interpolation() const { return accumulator_ / settings_.timeStep; }
    const std::vector<TriggerEvent> &triggerEvents() const { return events_; }
    const StepStatistics &statistics() const { return statistics_; }
    std::uint64_t stepCount() const { return steps_; }
    std::size_t pairCount() const { return pairs_.size(); }
    const DynamicTree &tree() const { return tree_; }

    std::optional<RayResult> rayCast(Vec3 origin, Vec3 direction, float maxDistance, const QueryFilter &filter = {}) const;
    std::vector<RayResult> rayCastAll(Vec3 origin, Vec3 direction, float maxDistance, const QueryFilter &filter = {}) const;
    std::optional<ShapeCastResult> shapeCast(const Shape &shape, const Pose &pose, Vec3 translation, const QueryFilter &filter = {}) const;
    std::vector<BodyId> overlap(const Shape &shape, const Pose &pose, const QueryFilter &filter = {}) const;
    std::vector<BodyId> overlapBounds(const Bounds3 &bounds, const QueryFilter &filter = {}) const;
    ContactSet contact(const Shape &shape, const Pose &pose, BodyId body, float margin) const;

    struct ContactView {
        BodyId a, b;
        int count = 0;
        std::array<ContactPair, ContactSet::capacity> points;
        std::array<float, ContactSet::capacity> normalImpulse{};
    };
    std::vector<ContactView> contacts() const;

private:
    BodyData &data(BodyId id);
    const BodyData &data(BodyId id) const;
    BodyId idOf(std::uint32_t index) const;
    bool accepts(const BodyData &body, std::uint32_t index, const QueryFilter &filter) const;
    bool shouldCollide(std::uint32_t a, std::uint32_t b) const;
    JointId addJoint(JointData &&joint);
    void wakeIndex(std::uint32_t index);
    void updateMass(BodyData &body, float density, float mass);
    void synchronise(BodyData &body);
    void updateBroadPhase();
    void updatePairs();
    float pairMargin(const BodyData &a, const BodyData &b) const;
    void destroyPair(std::size_t index);
    void solve(float dt);
    void solveIsland(float dt, const std::vector<std::uint32_t> &bodies, const std::vector<std::uint32_t> &pairs, const std::vector<std::uint32_t> &joints, std::vector<std::uint32_t> &slot, std::vector<std::uint32_t> &breaking);
    void continuous(float dt);
    void updateSleep(float dt);

    WorldSettings settings_;
    std::vector<BodyData> bodies_;
    std::vector<std::uint32_t> freeBodies_;
    std::vector<JointData> joints_;
    std::vector<std::uint32_t> freeJoints_;
    std::vector<Pair> pairs_;
    std::unordered_map<std::uint64_t, std::uint32_t> pairLookup_;
    std::vector<int> moved_;
    std::vector<TriggerEvent> events_;
    std::vector<JointBreakEvent> breaks_;
    std::vector<std::uint32_t> breaking_;
    float substep_ = 0;
    DynamicTree tree_;
    StepStatistics statistics_;
    float accumulator_ = 0;
    std::uint64_t steps_ = 0;
    int bodyCount_ = 0;
};

}
