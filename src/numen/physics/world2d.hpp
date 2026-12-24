#pragma once

#include "core/math.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace numen::physics2d {

namespace detail {
struct Softness {
    float biasRate = 0, massScale = 1, impulseScale = 0;
};
}

struct Rotation {
    float c = 1, s = 0;
    static Rotation of(float angle) { return {std::cos(angle), std::sin(angle)}; }
    float angle() const { return std::atan2(s, c); }
    Vec2 apply(Vec2 v) const { return {c * v.x - s * v.y, s * v.x + c * v.y}; }
    Vec2 applyInverse(Vec2 v) const { return {c * v.x + s * v.y, -s * v.x + c * v.y}; }
};

struct Transform {
    Vec2 position;
    Rotation rotation;
    Vec2 apply(Vec2 v) const { return rotation.apply(v) + position; }
    Vec2 applyInverse(Vec2 v) const { return rotation.applyInverse(v - position); }
};

struct Aabb {
    Vec2 lower{INFINITY, INFINITY};
    Vec2 upper{-INFINITY, -INFINITY};
    bool overlaps(const Aabb &o) const { return lower.x <= o.upper.x && upper.x >= o.lower.x && lower.y <= o.upper.y && upper.y >= o.lower.y; }
    bool contains(Vec2 p) const { return p.x >= lower.x && p.x <= upper.x && p.y >= lower.y && p.y <= upper.y; }
};

enum class ShapeType : std::uint8_t { Circle, Capsule, Polygon, Segment };

class Shape {
public:
    static constexpr int maxVertices = 8;

    static Shape circle(float radius, Vec2 centre = {});
    static Shape capsule(Vec2 a, Vec2 b, float radius);
    static Shape box(Vec2 halfExtents, Vec2 centre = {}, float angle = 0, float radius = 0);
    static Shape polygon(const std::vector<Vec2> &points, float radius = 0);
    static Shape segment(Vec2 a, Vec2 b);

    ShapeType type() const { return type_; }
    int count() const { return count_; }
    Vec2 vertex(int i) const { return vertices_[std::size_t(i)]; }
    Vec2 normal(int i) const { return normals_[std::size_t(i)]; }
    float radius() const { return radius_; }
    bool solid() const { return type_ != ShapeType::Segment; }

    float area() const;
    Vec2 centroid() const;
    float inertia(float density) const;
    Aabb bounds(const Transform &transform) const;
    bool contains(const Transform &transform, Vec2 point) const;

private:
    ShapeType type_ = ShapeType::Circle;
    int count_ = 1;
    float radius_ = 0.5f;
    std::array<Vec2, maxVertices> vertices_{};
    std::array<Vec2, maxVertices> normals_{};
};

struct ContactPoint {
    Vec2 point;
    float separation = 0;
    std::uint32_t id = 0;
};

struct Manifold {
    Vec2 normal;
    std::array<ContactPoint, 2> points{};
    int count = 0;
};

Manifold collide(const Shape &a, const Transform &ta, const Shape &b, const Transform &tb, float margin);

struct Distance {
    float distance = 0;
    Vec2 pointA, pointB;
    Vec2 normal;
};

Distance distance(const Shape &a, const Transform &ta, const Shape &b, const Transform &tb);

struct CastHit {
    float fraction = 0;
    Vec2 point;
    Vec2 normal;
};

std::optional<CastHit> cast(const Shape &a, const Transform &ta, Vec2 translation, const Shape &b, const Transform &tb);

enum class BodyType : std::uint8_t { Static, Kinematic, Dynamic };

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
    BodyType type = BodyType::Dynamic;
    std::vector<Shape> shapes{Shape::circle(0.5f)};
    Vec2 position;
    float angle = 0;
    Vec2 linearVelocity;
    float angularVelocity = 0;
    float density = 1;
    float friction = 0.6f;
    float restitution = 0;
    float rollingResistance = 0;
    float linearDamping = 0;
    float angularDamping = 0;
    float gravityScale = 1;
    bool fixedRotation = false;
    bool bullet = false;
    bool sensor = false;
    bool allowSleep = true;
    bool awake = true;
    std::uint32_t layer = 1;
    std::uint32_t mask = 0xffffffffu;
    std::uint64_t user = 0;
};

struct WorldSettings {
    Vec2 gravity{0, -10};
    float timeStep = 1.0f / 60.0f;
    int substeps = 4;
    float contactHertz = 30;
    float contactDampingRatio = 10;
    float jointHertz = 60;
    float jointDampingRatio = 2;
    float maxContactPush = 3;
    float restitutionThreshold = 1;
    float linearSlop = 0.005f;
    float speculativeDistance = 0.02f;
    float maxLinearSpeed = 400;
    float sleepTime = 0.5f;
    float sleepSpeed = 0.05f;
    bool allowSleep = true;
    bool continuous = true;
};

struct RevoluteJointSettings {
    BodyId a, b;
    Vec2 anchor;
    bool limit = false;
    float lower = 0, upper = 0;
    bool motor = false;
    float motorSpeed = 0, maxMotorTorque = 0;
    bool spring = false;
    float frequency = 0, dampingRatio = 0;
    float targetAngle = 0;
    bool collideConnected = false;
};

struct PrismaticJointSettings {
    BodyId a, b;
    Vec2 anchor;
    Vec2 axis{1, 0};
    bool limit = false;
    float lower = 0, upper = 0;
    bool motor = false;
    float motorSpeed = 0, maxMotorForce = 0;
    bool spring = false;
    float frequency = 0, dampingRatio = 0;
    float targetTranslation = 0;
    bool collideConnected = false;
};

struct WeldJointSettings {
    BodyId a, b;
    Vec2 anchor;
    float linearFrequency = 0, angularFrequency = 0;
    float dampingRatio = 1;
    bool collideConnected = false;
};

struct DistanceJointSettings {
    BodyId a, b;
    Vec2 anchorA, anchorB;
    float length = -1;
    float minLength = 0, maxLength = INFINITY;
    bool spring = false;
    float frequency = 0, dampingRatio = 0;
    bool collideConnected = true;
};

struct MouseJointSettings {
    BodyId body;
    Vec2 target;
    float frequency = 5, dampingRatio = 0.7f;
    float maxForce = 0;
};

enum class JointType : std::uint8_t { Revolute, Prismatic, Weld, Distance, Mouse };

struct ContactEvent {
    BodyId a, b;
    Vec2 point, normal;
    float approachSpeed = 0;
};

struct SensorEvent {
    BodyId sensor, visitor;
    bool begin = true;
};

struct RayHit {
    BodyId body;
    int shape = 0;
    Vec2 point, normal;
    float fraction = 0;
};

struct ShapeHit {
    BodyId body;
    int shape = 0;
    Vec2 point, normal;
    float fraction = 0;
};

struct QueryFilter {
    std::uint32_t mask = 0xffffffffu;
    BodyId ignore;
    bool sensors = false;
};

struct DebugLine {
    Vec2 a, b;
    std::uint32_t colour = 0xffffffffu;
};

struct Statistics {
    int bodies = 0, awake = 0, pairs = 0, contacts = 0, joints = 0, islands = 0;
};

class World {
public:
    explicit World(WorldSettings settings = {});

    WorldSettings &settings() { return settings_; }
    const WorldSettings &settings() const { return settings_; }

    BodyId createBody(const BodySettings &settings);
    void destroyBody(BodyId id);
    bool valid(BodyId id) const;
    int bodyCount() const { return bodyCount_; }

    BodyType type(BodyId id) const;
    Vec2 position(BodyId id) const;
    float angle(BodyId id) const;
    Transform transform(BodyId id) const;
    Vec2 centreOfMass(BodyId id) const;
    Vec2 linearVelocity(BodyId id) const;
    float angularVelocity(BodyId id) const;
    Vec2 velocityAt(BodyId id, Vec2 point) const;
    float mass(BodyId id) const;
    float inertia(BodyId id) const;
    bool awake(BodyId id) const;
    const std::vector<Shape> &shapes(BodyId id) const;
    float friction(BodyId id) const;
    std::uint64_t user(BodyId id) const;
    Aabb bounds(BodyId id) const;

    void setTransform(BodyId id, Vec2 position, float angle);
    void setLinearVelocity(BodyId id, Vec2 velocity);
    void setAngularVelocity(BodyId id, float velocity);
    void setAwake(BodyId id, bool awake);
    void setGravityScale(BodyId id, float scale);
    void applyForce(BodyId id, Vec2 force);
    void applyForceAt(BodyId id, Vec2 force, Vec2 point);
    void applyTorque(BodyId id, float torque);
    void applyImpulse(BodyId id, Vec2 impulse);
    void applyImpulseAt(BodyId id, Vec2 impulse, Vec2 point);
    void applyAngularImpulse(BodyId id, float impulse);
    void moveKinematic(BodyId id, Vec2 position, float angle, float seconds);

    JointId createJoint(const RevoluteJointSettings &settings);
    JointId createJoint(const PrismaticJointSettings &settings);
    JointId createJoint(const WeldJointSettings &settings);
    JointId createJoint(const DistanceJointSettings &settings);
    JointId createJoint(const MouseJointSettings &settings);
    void destroyJoint(JointId id);
    bool valid(JointId id) const;
    JointType jointType(JointId id) const;
    float jointAngle(JointId id) const;
    float jointTranslation(JointId id) const;
    float jointLength(JointId id) const;
    Vec2 jointForce(JointId id) const;
    float jointTorque(JointId id) const;
    void setMotor(JointId id, bool enabled, float speed, float maxEffort);
    void setLimits(JointId id, bool enabled, float lower, float upper);
    void setMouseTarget(JointId id, Vec2 target);
    void setBreakLimits(JointId id, float maxForce, float maxTorque);
    const std::vector<JointId> &brokenJoints() const { return broken_; }

    void step();
    void step(float seconds);
    void advance(float seconds);
    float interpolation() const { return accumulator_ / settings_.timeStep; }

    std::optional<RayHit> rayCast(Vec2 origin, Vec2 translation, const QueryFilter &filter = {}) const;
    std::vector<RayHit> rayCastAll(Vec2 origin, Vec2 translation, const QueryFilter &filter = {}) const;
    std::optional<ShapeHit> shapeCast(const Shape &shape, Vec2 position, float angle, Vec2 translation, const QueryFilter &filter = {}) const;
    std::vector<BodyId> overlapPoint(Vec2 point, const QueryFilter &filter = {}) const;
    std::vector<BodyId> overlapBounds(const Aabb &bounds, const QueryFilter &filter = {}) const;
    std::vector<BodyId> overlapShape(const Shape &shape, Vec2 position, float angle, const QueryFilter &filter = {}) const;

    const std::vector<ContactEvent> &contactBegins() const { return begins_; }
    const std::vector<SensorEvent> &sensorEvents() const { return sensorEvents_; }
    int contactCount(BodyId id) const;
    std::vector<BodyId> touching(BodyId id) const;

    float kineticEnergy() const;
    Vec2 linearMomentum() const;
    float angularMomentum(Vec2 about = {}) const;
    const Statistics &statistics() const { return statistics_; }
    void debugLines(std::vector<DebugLine> &out) const;

private:
    struct Body {
        bool alive = false;
        std::uint32_t generation = 0;
        BodyType type = BodyType::Dynamic;
        std::vector<Shape> shapes;
        Transform xf;
        float angle = 0;
        Vec2 localCentre, centre, centre0;
        Rotation rotation0;
        Vec2 v;
        float w = 0;
        Vec2 force;
        float torque = 0;
        float mass = 0, invMass = 0, inertia = 0, invInertia = 0;
        float density = 1, friction = 0.6f, restitution = 0, rolling = 0;
        float linearDamping = 0, angularDamping = 0, gravityScale = 1;
        float extent = 0;
        bool fixedRotation = false, bullet = false, sensor = false, allowSleep = true, awake = true;
        float sleepTime = 0;
        std::uint32_t layer = 1, mask = 0xffffffffu;
        std::uint64_t user = 0;
        Vec2 dp;
        float dq = 0;
        bool moving() const { return type != BodyType::Static; }
    };
    struct Joint {
        bool alive = false;
        std::uint32_t generation = 0;
        JointType type = JointType::Revolute;
        std::uint32_t a = 0, b = 0;
        bool collideConnected = false;
        Vec2 localA, localB, localAxis{1, 0};
        float referenceAngle = 0;
        bool limit = false, motor = false, spring = false;
        float lower = 0, upper = 0, motorSpeed = 0, maxMotor = 0;
        float frequency = 0, damping = 0, target = 0;
        float length = 1, minLength = 0, maxLength = INFINITY;
        float linearFrequency = 0, angularFrequency = 0;
        Vec2 mouseTarget;
        float maxForce = 0;
        float breakForce = INFINITY, breakTorque = INFINITY;
        Vec2 rA, rB, deltaCentre, axis;
        float deltaAngle = 0;
        Vec2 linearImpulse;
        float angularImpulse = 0, springImpulse = 0, motorImpulse = 0, lowerImpulse = 0, upperImpulse = 0, axialImpulse = 0;
        float axialMass = 0;
        detail::Softness springSoft, linearSoft, angularSoft;
        float lastH = 0;
    };
    struct Pair {
        std::uint32_t a = 0, b = 0;
        int sa = 0, sb = 0;
        struct Point {
            Vec2 anchorA, anchorB;
            float baseSeparation = 0;
            float normalImpulse = 0, tangentImpulse = 0, maxNormalImpulse = 0;
            float normalMass = 0, tangentMass = 0;
            float relativeVelocity = 0;
            float separation = 0;
            std::uint32_t id = 0;
            Vec2 point;
        };
        std::array<Point, 2> points{};
        int count = 0;
        Vec2 normal;
        float friction = 0, restitution = 0, rolling = 0, rollingImpulse = 0, rollingMass = 0;
        bool touching = false, sensor = false, inside = false;
        std::uint64_t key() const { return std::uint64_t(a) << 40 | std::uint64_t(sa) << 32 | std::uint64_t(b) << 8 | std::uint64_t(sb); }
    };
    struct Proxy {
        Aabb fat;
        std::uint32_t body = 0;
        int shape = 0;
    };

    Body &data(BodyId id);
    const Body &data(BodyId id) const;
    Joint &data(JointId id);
    const Joint &data(JointId id) const;
    BodyId idOf(std::uint32_t index) const;
    JointId jointIdOf(std::uint32_t index) const;
    void updateMass(Body &b);
    void synchronise(Body &b);
    void wake(std::uint32_t index);
    bool shouldCollide(std::uint32_t a, std::uint32_t b) const;
    void findPairs();
    void updateContacts();
    void solve(float dt);
    void prepareJoint(Joint &j, float h);
    void warmJoint(Joint &j);
    void solveJoint(Joint &j, float h, bool bias);
    void continuous();
    void updateSleep(float dt);
    JointId addJoint(Joint joint);
    template <class Visit> void query(const Aabb &region, Visit &&visit) const;

    WorldSettings settings_;
    std::vector<Body> bodies_;
    std::vector<std::uint32_t> freeBodies_;
    std::vector<Joint> joints_;
    std::vector<std::uint32_t> freeJoints_;
    std::vector<Proxy> proxies_;
    std::vector<Pair> pairs_;
    std::vector<ContactEvent> begins_;
    std::vector<SensorEvent> sensorEvents_;
    std::vector<JointId> broken_;
    Statistics statistics_;
    float accumulator_ = 0;
    int bodyCount_ = 0;
};

struct CharacterSettings {
    Shape shape = Shape::capsule({0, 0.3f}, {0, 1.5f}, 0.3f);
    float maxSlope = 0.872665f;
    float skin = 0.01f;
    float snapDistance = 0.15f;
    float stepHeight = 0.25f;
    float pushImpulse = 0.5f;
    std::uint32_t mask = 0xffffffffu;
};

class Character {
public:
    Character(World &world, Vec2 position, CharacterSettings settings = {});

    Vec2 position() const { return position_; }
    Vec2 velocity() const { return velocity_; }
    bool grounded() const { return grounded_; }
    Vec2 groundNormal() const { return groundNormal_; }
    BodyId ground() const { return ground_; }
    Vec2 groundVelocity() const { return groundVelocity_; }
    bool onSteepSlope() const { return steep_; }
    bool hitCeiling() const { return ceiling_; }
    void setPosition(Vec2 position);
    const CharacterSettings &settings() const { return settings_; }

    void move(Vec2 velocity, float seconds);

private:
    bool slide(Vec2 &position, Vec2 translation, Vec2 &velocity, bool vertical);
    void probe();

    World &world_;
    CharacterSettings settings_;
    Vec2 position_;
    Vec2 velocity_;
    bool grounded_ = false, steep_ = false, ceiling_ = false;
    Vec2 groundNormal_{0, 1};
    BodyId ground_;
    Vec2 groundVelocity_;
};

}
