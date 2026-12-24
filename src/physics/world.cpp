#include "physics/bodies.hpp"

#include "core/jobs.hpp"

#include <chrono>
#include <stdexcept>

namespace numen::physics {

namespace {

std::uint64_t pairKey(std::uint32_t a, std::uint32_t b) { return (std::uint64_t(a) << 32) | b; }

using Clock = std::chrono::steady_clock;

double since(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

std::uint32_t findRoot(std::vector<std::uint32_t> &parent, std::uint32_t i) {
    while (parent[i] != i) {
        parent[i] = parent[parent[i]];
        i = parent[i];
    }
    return i;
}

void joinRoots(std::vector<std::uint32_t> &parent, std::uint32_t a, std::uint32_t b) {
    std::uint32_t ra = findRoot(parent, a), rb = findRoot(parent, b);
    if (ra == rb) return;
    if (ra < rb)
        parent[rb] = ra;
    else
        parent[ra] = rb;
}

}

World::World(WorldSettings settings) : settings_(settings) {}

World::~World() = default;

bool World::valid(BodyId id) const {
    return id.index < bodies_.size() && bodies_[id.index].alive && bodies_[id.index].generation == id.generation;
}

BodyData &World::data(BodyId id) {
    if (!valid(id)) throw std::invalid_argument("the body does not exist");
    return bodies_[id.index];
}

const BodyData &World::data(BodyId id) const {
    if (!valid(id)) throw std::invalid_argument("the body does not exist");
    return bodies_[id.index];
}

BodyId World::idOf(std::uint32_t index) const { return {index, bodies_[index].generation}; }

void World::updateMass(BodyData &b, float density, float mass) {
    b.mass = 0;
    b.inverseMass = 0;
    b.inertiaLocal = Mat3::zero();
    b.inverseInertiaLocal = Mat3::zero();
    b.localCentre = {};
    if (b.type != BodyType::Dynamic) return;
    MassProperties p = b.shape.massProperties(density > 0 ? density : 1.0f);
    if (mass > 0 && p.mass > 0) {
        p.inertia = p.inertia * (mass / p.mass);
        p.mass = mass;
    }
    if (!(p.mass > 0)) throw std::invalid_argument("a dynamic body needs a positive mass");
    b.mass = p.mass;
    b.inverseMass = 1.0f / p.mass;
    b.localCentre = p.centre;
    b.inertiaLocal = p.inertia;
    b.inverseInertiaLocal = p.inertia.inverse();
}

void World::synchronise(BodyData &b) {
    b.centre = b.pose.apply(b.localCentre);
    b.bounds = b.shape.bounds(b.pose);
    b.inverseInertia = b.dynamic() ? rotateTensor(b.inverseInertiaLocal, b.pose.rotation) : Mat3::zero();
}

BodyId World::createBody(const BodySettings &s) {
    if (s.type == BodyType::Dynamic && !s.shape.solid()) throw std::invalid_argument("a dynamic body needs a convex shape or a compound of convex shapes");
    std::uint32_t index;
    if (!freeBodies_.empty()) {
        index = freeBodies_.back();
        freeBodies_.pop_back();
    } else {
        index = std::uint32_t(bodies_.size());
        bodies_.emplace_back();
    }
    BodyData &b = bodies_[index];
    std::uint32_t generation = b.generation;
    b = BodyData{};
    b.generation = generation;
    b.shape = s.shape;
    b.type = s.type;
    b.pose = {s.position, s.rotation.normalized()};
    b.previous = b.pose;
    b.friction = s.friction;
    b.restitution = s.restitution;
    b.linearDamping = s.linearDamping;
    b.angularDamping = s.angularDamping;
    b.gravityScale = s.gravityScale;
    b.layer = s.layer;
    b.mask = s.mask;
    b.trigger = s.trigger;
    b.continuous = s.continuous;
    b.allowSleep = s.allowSleep;
    b.user = s.user;
    b.innerRadius = s.shape.innerRadius();
    updateMass(b, s.density, s.mass);
    Bounds3 local = s.shape.localBounds();
    Vec3 low = local.lower - b.localCentre, high = local.upper - b.localCentre;
    b.sleepRadius = length(Vec3{std::max(std::fabs(low.x), std::fabs(high.x)), std::max(std::fabs(low.y), std::fabs(high.y)), std::max(std::fabs(low.z), std::fabs(high.z))});
    if (s.type != BodyType::Static) {
        b.linearVelocity = s.linearVelocity;
        b.angularVelocity = s.angularVelocity;
    }
    b.awake = s.type == BodyType::Dynamic ? s.awake : s.type == BodyType::Kinematic;
    synchronise(b);
    b.proxy = tree_.create(expanded(b.shape.bounds(b.pose), settings_.fatMargin), index);
    moved_.push_back(b.proxy);
    b.alive = true;
    ++bodyCount_;
    return {index, b.generation};
}

void World::destroyBody(BodyId id) {
    BodyData &b = data(id);
    std::vector<std::uint32_t> attached = b.joints;
    for (std::uint32_t j : attached) destroyJoint({j, joints_[j].generation});
    for (std::size_t i = pairs_.size(); i-- > 0;) {
        if (pairs_[i].a == id.index || pairs_[i].b == id.index) {
            std::uint32_t other = pairs_[i].a == id.index ? pairs_[i].b : pairs_[i].a;
            if (pairs_[i].touching && !pairs_[i].trigger) wakeIndex(other);
            if (pairs_[i].trigger && pairs_[i].inside) {
                bool selfTrigger = bodies_[id.index].trigger;
                events_.push_back({selfTrigger ? id : idOf(other), selfTrigger ? idOf(other) : id, false});
            }
            destroyPair(i);
        }
    }
    std::erase(moved_, b.proxy);
    tree_.destroy(b.proxy);
    b.alive = false;
    b.proxy = -1;
    b.shape = Shape::sphere(0.5f);
    b.joints.clear();
    ++b.generation;
    freeBodies_.push_back(id.index);
    --bodyCount_;
}

void World::destroyPair(std::size_t index) {
    pairLookup_.erase(pairKey(pairs_[index].a, pairs_[index].b));
    if (index + 1 != pairs_.size()) {
        pairs_[index] = pairs_.back();
        pairLookup_[pairKey(pairs_[index].a, pairs_[index].b)] = std::uint32_t(index);
    }
    pairs_.pop_back();
}

BodyType World::type(BodyId id) const { return data(id).type; }
const Shape &World::shape(BodyId id) const { return data(id).shape; }
Pose World::pose(BodyId id) const { return data(id).pose; }
Pose World::previousPose(BodyId id) const { return data(id).previous; }
Vec3 World::centreOfMass(BodyId id) const { return data(id).centre; }
Vec3 World::linearVelocity(BodyId id) const { return data(id).linearVelocity; }
Vec3 World::angularVelocity(BodyId id) const { return data(id).angularVelocity; }
float World::mass(BodyId id) const { return data(id).mass; }
Mat3 World::inertia(BodyId id) const { return data(id).inertiaLocal; }
bool World::awake(BodyId id) const { return data(id).awake; }
bool World::trigger(BodyId id) const { return data(id).trigger; }
float World::friction(BodyId id) const { return data(id).friction; }
float World::restitution(BodyId id) const { return data(id).restitution; }
std::uint64_t World::user(BodyId id) const { return data(id).user; }
Bounds3 World::bounds(BodyId id) const {
    const BodyData &b = data(id);
    return b.shape.bounds(b.pose);
}

void World::wakeIndex(std::uint32_t index) {
    BodyData &b = bodies_[index];
    if (b.dynamic() && !b.awake) {
        b.awake = true;
        b.sleepTime = 0;
    }
}

void World::wake(BodyId id) {
    data(id);
    wakeIndex(id.index);
    bodies_[id.index].sleepTime = 0;
}

void World::sleep(BodyId id) {
    BodyData &b = data(id);
    if (!b.dynamic()) return;
    b.awake = false;
    b.linearVelocity = {};
    b.angularVelocity = {};
}

void World::setPose(BodyId id, Vec3 position, Quat rotation) {
    BodyData &b = data(id);
    b.pose = {position, rotation.normalized()};
    b.previous = b.pose;
    synchronise(b);
    if (tree_.move(b.proxy, b.shape.bounds(b.pose), {}, settings_.fatMargin)) moved_.push_back(b.proxy);
    wakeIndex(id.index);
}

void World::setLinearVelocity(BodyId id, Vec3 v) {
    BodyData &b = data(id);
    if (b.type == BodyType::Static) return;
    b.linearVelocity = v;
    if (squared(v) > 0) wakeIndex(id.index);
}

void World::setAngularVelocity(BodyId id, Vec3 w) {
    BodyData &b = data(id);
    if (b.type == BodyType::Static) return;
    b.angularVelocity = w;
    if (squared(w) > 0) wakeIndex(id.index);
}

void World::applyForce(BodyId id, Vec3 force) {
    BodyData &b = data(id);
    if (!b.dynamic()) return;
    b.force += force;
    wakeIndex(id.index);
}

void World::applyForceAt(BodyId id, Vec3 force, Vec3 point) {
    BodyData &b = data(id);
    if (!b.dynamic()) return;
    b.force += force;
    b.torque += cross(point - b.centre, force);
    wakeIndex(id.index);
}

void World::applyTorque(BodyId id, Vec3 torque) {
    BodyData &b = data(id);
    if (!b.dynamic()) return;
    b.torque += torque;
    wakeIndex(id.index);
}

void World::applyImpulse(BodyId id, Vec3 impulse) {
    BodyData &b = data(id);
    if (!b.dynamic()) return;
    b.linearVelocity += impulse * b.inverseMass;
    wakeIndex(id.index);
}

void World::applyImpulseAt(BodyId id, Vec3 impulse, Vec3 point) {
    BodyData &b = data(id);
    if (!b.dynamic()) return;
    b.linearVelocity += impulse * b.inverseMass;
    b.angularVelocity += b.inverseInertia * cross(point - b.centre, impulse);
    wakeIndex(id.index);
}

void World::moveKinematic(BodyId id, Vec3 position, Quat rotation, float seconds) {
    BodyData &b = data(id);
    if (b.type != BodyType::Kinematic || !(seconds > 0)) return;
    b.linearVelocity = (position - b.pose.position) / seconds;
    Quat d = (rotation.normalized() * b.pose.rotation.conjugate()).normalized();
    if (d.w < 0) d = {-d.x, -d.y, -d.z, -d.w};
    Vec3 v{d.x, d.y, d.z};
    float s = length(v);
    float angle = 2.0f * std::atan2(s, d.w);
    b.angularVelocity = s > 1e-9f ? v * (angle / (s * seconds)) : Vec3{};
}

void World::setFriction(BodyId id, float friction) {
    data(id).friction = friction;
    for (Pair &p : pairs_)
        if (p.a == id.index || p.b == id.index) p.friction = std::sqrt(bodies_[p.a].friction * bodies_[p.b].friction);
}

void World::setRestitution(BodyId id, float restitution) {
    data(id).restitution = restitution;
    for (Pair &p : pairs_)
        if (p.a == id.index || p.b == id.index) p.restitution = std::max(bodies_[p.a].restitution, bodies_[p.b].restitution);
}

void World::setLayer(BodyId id, std::uint32_t layer, std::uint32_t mask) {
    BodyData &b = data(id);
    b.layer = layer;
    b.mask = mask;
    for (std::size_t i = pairs_.size(); i-- > 0;)
        if ((pairs_[i].a == id.index || pairs_[i].b == id.index) && !shouldCollide(pairs_[i].a, pairs_[i].b)) destroyPair(i);
    moved_.push_back(b.proxy);
}

bool World::shouldCollide(std::uint32_t ia, std::uint32_t ib) const {
    if (ia == ib) return false;
    const BodyData &a = bodies_[ia], &b = bodies_[ib];
    if (!a.dynamic() && !b.dynamic()) {
        if (!a.trigger && !b.trigger) return false;
        if (a.type == BodyType::Static && b.type == BodyType::Static) return false;
    }
    if (a.trigger && b.trigger) return false;
    if ((a.layer & b.mask) == 0 || (b.layer & a.mask) == 0) return false;
    const BodyData &fewer = a.joints.size() <= b.joints.size() ? a : b;
    std::uint32_t other = &fewer == &a ? ib : ia;
    for (std::uint32_t j : fewer.joints) {
        const JointData &joint = joints_[j];
        if ((joint.a == other || joint.b == other) && !joint.collideConnected) return false;
    }
    return true;
}

bool World::accepts(const BodyData &b, std::uint32_t index, const QueryFilter &filter) const {
    if (!b.alive) return false;
    if ((b.layer & filter.mask) == 0) return false;
    if (b.trigger && !filter.triggers) return false;
    if (filter.ignore.valid() && filter.ignore == idOf(index)) return false;
    return true;
}

JointId World::addJoint(JointData &&joint) {
    if (joint.a == joint.b) throw std::invalid_argument("a joint needs two different bodies");
    std::uint32_t index;
    if (!freeJoints_.empty()) {
        index = freeJoints_.back();
        freeJoints_.pop_back();
    } else {
        index = std::uint32_t(joints_.size());
        joints_.emplace_back();
    }
    std::uint32_t generation = joints_[index].generation;
    joints_[index] = std::move(joint);
    joints_[index].generation = generation;
    joints_[index].alive = true;
    bodies_[joints_[index].a].joints.push_back(index);
    bodies_[joints_[index].b].joints.push_back(index);
    if (!joints_[index].collideConnected) {
        auto it = pairLookup_.find(pairKey(std::min(joints_[index].a, joints_[index].b), std::max(joints_[index].a, joints_[index].b)));
        if (it != pairLookup_.end()) destroyPair(it->second);
    }
    wakeIndex(joints_[index].a);
    wakeIndex(joints_[index].b);
    return {index, generation};
}

JointId World::createJoint(const BallJointSettings &s) {
    JointData j;
    j.type = JointType::Ball;
    j.a = s.a.index;
    j.b = s.b.index;
    const BodyData &a = data(s.a), &b = data(s.b);
    j.localAnchorA = a.pose.applyInverse(s.anchor);
    j.localAnchorB = b.pose.applyInverse(s.anchor);
    j.collideConnected = s.collideConnected;
    return addJoint(std::move(j));
}

JointId World::createJoint(const HingeJointSettings &s) {
    JointData j;
    j.type = JointType::Hinge;
    j.a = s.a.index;
    j.b = s.b.index;
    const BodyData &a = data(s.a), &b = data(s.b);
    Vec3 axis = normalize(s.axis);
    Vec3 reference = perpendicular(axis);
    j.localAnchorA = a.pose.applyInverse(s.anchor);
    j.localAnchorB = b.pose.applyInverse(s.anchor);
    j.localAxisA = a.pose.rotateInverse(axis);
    j.localAxisB = b.pose.rotateInverse(axis);
    j.localReferenceA = a.pose.rotateInverse(reference);
    j.localReferenceB = b.pose.rotateInverse(reference);
    j.limit = s.limit;
    j.lower = s.lower;
    j.upper = s.upper;
    j.motor = s.motor;
    j.motorSpeed = s.motorSpeed;
    j.maxMotor = s.maxMotorTorque;
    j.collideConnected = s.collideConnected;
    return addJoint(std::move(j));
}

JointId World::createJoint(const SliderJointSettings &s) {
    JointData j;
    j.type = JointType::Slider;
    j.a = s.a.index;
    j.b = s.b.index;
    const BodyData &a = data(s.a), &b = data(s.b);
    j.localAnchorA = a.pose.applyInverse(s.anchor);
    j.localAnchorB = b.pose.applyInverse(s.anchor);
    j.localAxisA = a.pose.rotateInverse(normalize(s.axis));
    j.relative = (a.pose.rotation.conjugate() * b.pose.rotation).normalized();
    j.limit = s.limit;
    j.lower = s.lower;
    j.upper = s.upper;
    j.motor = s.motor;
    j.motorSpeed = s.motorSpeed;
    j.maxMotor = s.maxMotorForce;
    j.collideConnected = s.collideConnected;
    return addJoint(std::move(j));
}

JointId World::createJoint(const FixedJointSettings &s) {
    JointData j;
    j.type = JointType::Fixed;
    j.a = s.a.index;
    j.b = s.b.index;
    const BodyData &a = data(s.a), &b = data(s.b);
    j.localAnchorA = a.pose.applyInverse(s.anchor);
    j.localAnchorB = b.pose.applyInverse(s.anchor);
    j.relative = (a.pose.rotation.conjugate() * b.pose.rotation).normalized();
    j.collideConnected = s.collideConnected;
    return addJoint(std::move(j));
}

JointId World::createJoint(const DistanceJointSettings &s) {
    JointData j;
    j.type = JointType::Distance;
    j.a = s.a.index;
    j.b = s.b.index;
    const BodyData &a = data(s.a), &b = data(s.b);
    j.localAnchorA = a.pose.applyInverse(s.anchorA);
    j.localAnchorB = b.pose.applyInverse(s.anchorB);
    float current = length(s.anchorB - s.anchorA);
    j.restLength = s.restLength >= 0 ? s.restLength : current;
    j.frequency = s.frequency;
    j.dampingRatio = s.dampingRatio;
    if (s.frequency > 0) {
        j.minDistance = std::max(s.minDistance, 0.0f);
        j.maxDistance = std::max(s.maxDistance, 0.0f);
    } else {
        j.minDistance = s.minDistance >= 0 ? s.minDistance : j.restLength;
        j.maxDistance = s.maxDistance >= 0 ? s.maxDistance : j.restLength;
        if (j.minDistance >= j.maxDistance) j.restLength = j.minDistance;
    }
    j.limit = true;
    j.collideConnected = s.collideConnected;
    return addJoint(std::move(j));
}

JointId World::createJoint(const ConeTwistJointSettings &s) {
    JointData j;
    j.type = JointType::ConeTwist;
    j.a = s.a.index;
    j.b = s.b.index;
    const BodyData &a = data(s.a), &b = data(s.b);
    Quat frame = s.frame.normalized();
    j.localAnchorA = a.pose.applyInverse(s.anchor);
    j.localAnchorB = b.pose.applyInverse(s.anchor);
    j.frameA = (a.pose.rotation.conjugate() * frame).normalized();
    j.frameB = (b.pose.rotation.conjugate() * frame).normalized();
    j.swingSpan1 = s.swingSpan1;
    j.swingSpan2 = s.swingSpan2;
    j.limit = true;
    j.lower = s.twistLower;
    j.upper = s.twistUpper;
    j.frictionTorque = s.frictionTorque;
    j.collideConnected = s.collideConnected;
    return addJoint(std::move(j));
}

JointId World::createJoint(const SixDofJointSettings &s) {
    JointData j;
    j.type = JointType::SixDof;
    j.a = s.a.index;
    j.b = s.b.index;
    const BodyData &a = data(s.a), &b = data(s.b);
    Quat frame = s.frame.normalized();
    j.localAnchorA = a.pose.applyInverse(s.anchor);
    j.localAnchorB = b.pose.applyInverse(s.anchor);
    j.frameA = (a.pose.rotation.conjugate() * frame).normalized();
    j.frameB = (b.pose.rotation.conjugate() * frame).normalized();
    for (int i = 0; i < 3; ++i) {
        j.rows[std::size_t(i)].settings = s.linear[std::size_t(i)];
        j.rows[std::size_t(i + 3)].settings = s.angular[std::size_t(i)];
    }
    j.limit = true;
    j.collideConnected = s.collideConnected;
    return addJoint(std::move(j));
}

void World::setBreakLimits(JointId id, float maxForce, float maxTorque) {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    JointData &j = joints_[id.index];
    j.breakForce = maxForce > 0 ? maxForce : INFINITY;
    j.breakTorque = maxTorque > 0 ? maxTorque : INFINITY;
    wakeIndex(j.a);
    wakeIndex(j.b);
}

void World::setConeTwistDrive(JointId id, bool enabled, Quat target, float frequency, float dampingRatio, float maxTorque) {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    JointData &j = joints_[id.index];
    if (j.type != JointType::ConeTwist) throw std::invalid_argument("the joint is not a cone-twist joint");
    j.drive = enabled;
    j.driveTarget = target.normalized();
    j.driveFrequency = frequency;
    j.driveDamping = dampingRatio;
    j.driveMaxTorque = maxTorque;
    wakeIndex(j.a);
    wakeIndex(j.b);
}

void World::setSixDofAxis(JointId id, int axis, const AxisSettings &settings) {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    JointData &j = joints_[id.index];
    if (j.type != JointType::SixDof) throw std::invalid_argument("the joint is not a six-degree-of-freedom joint");
    if (axis < 0 || axis > 5) throw std::invalid_argument("a six-degree-of-freedom joint has axes 0 to 5");
    j.rows[std::size_t(axis)].settings = settings;
    wakeIndex(j.a);
    wakeIndex(j.b);
}

float World::coneSwingAngle(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    const JointData &j = joints_[id.index];
    float swing = 0, twist = 0;
    coneAnglesOf(j, bodies_[j.a], bodies_[j.b], swing, twist);
    return swing;
}

float World::coneTwistAngle(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    const JointData &j = joints_[id.index];
    float swing = 0, twist = 0;
    coneAnglesOf(j, bodies_[j.a], bodies_[j.b], swing, twist);
    return twist;
}

float World::sixDofPosition(JointId id, int axis) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    if (axis < 0 || axis > 5) throw std::invalid_argument("a six-degree-of-freedom joint has axes 0 to 5");
    const JointData &j = joints_[id.index];
    return sixDofPositionOf(j, bodies_[j.a], bodies_[j.b], axis);
}

Vec3 World::jointForce(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    if (!(substep_ > 0)) return {};
    Vec3 linear, angular;
    jointReaction(joints_[id.index], linear, angular);
    return linear / substep_;
}

Vec3 World::jointTorque(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    if (!(substep_ > 0)) return {};
    Vec3 linear, angular;
    jointReaction(joints_[id.index], linear, angular);
    return angular / substep_;
}

BodyId World::jointBodyA(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    return idOf(joints_[id.index].a);
}

BodyId World::jointBodyB(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    return idOf(joints_[id.index].b);
}

bool World::valid(JointId id) const {
    return id.index < joints_.size() && joints_[id.index].alive && joints_[id.index].generation == id.generation;
}

void World::destroyJoint(JointId id) {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    JointData &j = joints_[id.index];
    std::erase(bodies_[j.a].joints, id.index);
    std::erase(bodies_[j.b].joints, id.index);
    wakeIndex(j.a);
    wakeIndex(j.b);
    if (!j.collideConnected) {
        moved_.push_back(bodies_[j.a].proxy);
    }
    j.alive = false;
    ++j.generation;
    freeJoints_.push_back(id.index);
}

float World::hingeAngle(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    const JointData &j = joints_[id.index];
    return hingeAngleOf(j, bodies_[j.a], bodies_[j.b]);
}

float World::sliderPosition(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    const JointData &j = joints_[id.index];
    return sliderPositionOf(j, bodies_[j.a], bodies_[j.b]);
}

float World::jointDistance(JointId id) const {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    const JointData &j = joints_[id.index];
    return length(bodies_[j.b].pose.apply(j.localAnchorB) - bodies_[j.a].pose.apply(j.localAnchorA));
}

void World::setMotor(JointId id, bool enabled, float speed, float maxEffort) {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    JointData &j = joints_[id.index];
    j.motor = enabled;
    j.motorSpeed = speed;
    j.maxMotor = maxEffort;
    wakeIndex(j.a);
    wakeIndex(j.b);
}

void World::setLimit(JointId id, bool enabled, float lower, float upper) {
    if (!valid(id)) throw std::invalid_argument("the joint does not exist");
    JointData &j = joints_[id.index];
    j.limit = enabled;
    j.lower = lower;
    j.upper = upper;
    wakeIndex(j.a);
    wakeIndex(j.b);
}

void World::updateBroadPhase() {
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        BodyData &b = bodies_[i];
        if (!b.alive || !b.active()) continue;
        if (tree_.move(b.proxy, b.bounds, b.linearVelocity * settings_.timeStep, settings_.fatMargin)) moved_.push_back(b.proxy);
    }
    for (int proxy : moved_) {
        std::uint32_t self = tree_.user(proxy);
        tree_.query(tree_.bounds(proxy), [&](int other) {
            std::uint32_t o = tree_.user(other);
            if (o == self || !shouldCollide(self, o)) return true;
            std::uint32_t a = std::min(self, o), b = std::max(self, o);
            std::uint64_t key = pairKey(a, b);
            if (pairLookup_.count(key)) return true;
            Pair p;
            p.a = a;
            p.b = b;
            p.trigger = bodies_[a].trigger || bodies_[b].trigger;
            p.friction = std::sqrt(bodies_[a].friction * bodies_[b].friction);
            p.restitution = std::max(bodies_[a].restitution, bodies_[b].restitution);
            pairLookup_[key] = std::uint32_t(pairs_.size());
            pairs_.push_back(p);
            return true;
        });
    }
    moved_.clear();
}

float World::pairMargin(const BodyData &a, const BodyData &b) const {
    auto reach = [](const BodyData &body) {
        Bounds3 local = body.shape.localBounds();
        Vec3 middle = (local.upper + local.lower) * 0.5f;
        float offset = length(middle - body.localCentre);
        if (body.shape.type() == ShapeType::Sphere) return offset;
        if (body.shape.type() == ShapeType::Capsule) return body.shape.halfHeight() + offset;
        return 0.5f * length(local.upper - local.lower) + offset;
    };
    float closing = length(a.linearVelocity - b.linearVelocity) + length(a.angularVelocity) * reach(a) + length(b.angularVelocity) * reach(b);
    return std::max(settings_.speculativeDistance, std::min(closing * settings_.timeStep, settings_.fatMargin));
}

void World::updatePairs() {
    float tolerance = settings_.matchTolerance * settings_.matchTolerance;
    std::vector<ContactSet> sets;
    std::vector<std::uint8_t> ready;
    if (settings_.jobs && pairs_.size() > 32) {
        sets.resize(pairs_.size());
        ready.assign(pairs_.size(), 0);
        settings_.jobs->parallelForEach(0, pairs_.size(), [&](std::size_t i) {
            const Pair &p = pairs_[i];
            const BodyData &a = bodies_[p.a], &b = bodies_[p.b];
            if (p.trigger || (!a.active() && !b.active()) || !tree_.bounds(a.proxy).overlaps(tree_.bounds(b.proxy))) return;
            float margin = pairMargin(a, b);
            if (!expanded(a.bounds, margin).overlaps(b.bounds)) return;
            sets[i] = collide(a.shape, a.pose, b.shape, b.pose, margin);
            ready[i] = 1;
        });
    }
    for (std::size_t i = 0; i < pairs_.size();) {
        Pair &p = pairs_[i];
        BodyData &a = bodies_[p.a], &b = bodies_[p.b];
        if (!tree_.bounds(a.proxy).overlaps(tree_.bounds(b.proxy))) {
            if (p.trigger && p.inside) events_.push_back({a.trigger ? idOf(p.a) : idOf(p.b), a.trigger ? idOf(p.b) : idOf(p.a), false});
            if (!ready.empty()) {
                sets[i] = sets.back();
                ready[i] = ready.back();
                sets.pop_back();
                ready.pop_back();
            }
            destroyPair(i);
            continue;
        }
        if (!a.active() && !b.active()) {
            ++i;
            continue;
        }
        float margin = pairMargin(a, b);
        if (!expanded(a.bounds, margin).overlaps(b.bounds)) {
            if (p.trigger && p.inside) {
                events_.push_back({a.trigger ? idOf(p.a) : idOf(p.b), a.trigger ? idOf(p.b) : idOf(p.a), false});
                p.inside = false;
            }
            p.count = 0;
            p.touching = false;
            ++i;
            continue;
        }
        if (p.trigger) {
            bool inside = overlaps(a.shape, a.pose, b.shape, b.pose);
            if (inside != p.inside) events_.push_back({a.trigger ? idOf(p.a) : idOf(p.b), a.trigger ? idOf(p.b) : idOf(p.a), inside});
            p.inside = inside;
            ++i;
            continue;
        }
        ContactSet set = !ready.empty() && ready[i] ? sets[i] : collide(a.shape, a.pose, b.shape, b.pose, margin);
        std::array<Pair::Point, ContactSet::capacity> old = p.points;
        int oldCount = p.count;
        bool used[ContactSet::capacity] = {false, false, false, false};
        p.count = set.count;
        for (int k = 0; k < set.count; ++k) {
            const ContactPair &c = set.points[std::size_t(k)];
            Pair::Point np;
            np.localA = a.pose.applyInverse(c.pointA);
            np.localB = b.pose.applyInverse(c.pointB);
            np.normal = c.normal;
            np.separation = c.separation;
            for (int m = 0; m < oldCount; ++m) {
                if (used[m]) continue;
                if (squared(old[std::size_t(m)].localA - np.localA) < tolerance && squared(old[std::size_t(m)].localB - np.localB) < tolerance) {
                    np.normalImpulse = old[std::size_t(m)].normalImpulse;
                    np.tangentImpulse1 = old[std::size_t(m)].tangentImpulse1;
                    np.tangentImpulse2 = old[std::size_t(m)].tangentImpulse2;
                    used[m] = true;
                    break;
                }
            }
            p.points[std::size_t(k)] = np;
        }
        p.touching = set.count > 0;
        ++i;
    }
    for (const Pair &p : pairs_) {
        if (!p.touching || p.trigger) continue;
        if (bodies_[p.a].active()) wakeIndex(p.b);
        if (bodies_[p.b].active()) wakeIndex(p.a);
    }
    for (const JointData &j : joints_) {
        if (!j.alive) continue;
        if (bodies_[j.a].active()) wakeIndex(j.b);
        if (bodies_[j.b].active()) wakeIndex(j.a);
    }
}

void World::continuous(float) {
    int hits = 0;
    std::vector<float> impact(bodies_.size(), 1.0f);
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        BodyData &b = bodies_[i];
        if (!b.alive || !b.dynamic() || !b.awake || b.trigger) continue;
        Vec3 start = b.previous.apply(b.localCentre);
        Vec3 translation = b.centre - start;
        float distance2 = squared(translation);
        bool needed = b.continuous ? distance2 > settings_.linearSlop * settings_.linearSlop
                                   : settings_.continuous && distance2 > 0.25f * b.innerRadius * b.innerRadius;
        if (!needed) continue;
        Pose castPose{start - b.pose.rotation.rotate(b.localCentre), b.pose.rotation};
        Bounds3 region = swept(b.shape.bounds(castPose), translation);
        float best = 1;
        tree_.query(region, [&](int proxy) {
            std::uint32_t o = tree_.user(proxy);
            if (o == i) return true;
            const BodyData &other = bodies_[o];
            if (other.trigger || !shouldCollide(i, o)) return true;
            auto known = pairLookup_.find(pairKey(std::min(i, o), std::max(i, o)));
            if (known != pairLookup_.end() && pairs_[known->second].touching) return true;
            auto hit = castShape(b.shape, castPose, translation, other.shape, other.pose);
            if (hit && !hit->initialOverlap && hit->fraction < best) best = hit->fraction;
            return true;
        });
        if (best < 1) {
            float back = settings_.linearSlop / std::sqrt(distance2);
            impact[i] = std::max(best - back, 0.0f);
            ++hits;
        }
    }
    statistics_.continuousHits = hits;
    if (hits == 0) return;
    std::vector<std::uint32_t> parent(bodies_.size());
    for (std::uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    for (const JointData &j : joints_) {
        if (!j.alive || !bodies_[j.a].dynamic() || !bodies_[j.b].dynamic()) continue;
        joinRoots(parent, j.a, j.b);
    }
    std::vector<float> group(bodies_.size(), 1.0f);
    for (std::uint32_t i = 0; i < bodies_.size(); ++i)
        if (impact[i] < 1) {
            std::uint32_t root = findRoot(parent, i);
            group[root] = std::min(group[root], impact[i]);
        }
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        BodyData &b = bodies_[i];
        if (!b.alive || !b.dynamic() || !b.awake || b.trigger) continue;
        float t = group[findRoot(parent, i)];
        if (!(t < 1)) continue;
        Vec3 start = b.previous.apply(b.localCentre);
        b.centre = start + (b.centre - start) * t;
        b.pose.position = b.centre - b.pose.rotation.rotate(b.localCentre);
        synchronise(b);
    }
}

void World::updateSleep(float dt) {
    const WorldSettings &s = settings_;
    std::vector<std::uint32_t> parent(bodies_.size());
    for (std::uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    for (BodyData &b : bodies_) {
        if (!b.alive || !b.dynamic() || !b.awake) continue;
        float reach = b.sleepRadius;
        float limit = s.sleepSpeed * s.sleepSpeed;
        if (!b.allowSleep || squared(b.linearVelocity) > limit || squared(b.angularVelocity) * reach * reach > limit)
            b.sleepTime = 0;
        else
            b.sleepTime += dt;
    }
    for (const Pair &p : pairs_) {
        if (!p.touching || p.trigger) continue;
        BodyData &a = bodies_[p.a], &b = bodies_[p.b];
        if (a.moving() && b.dynamic()) b.sleepTime = 0;
        if (b.moving() && a.dynamic()) a.sleepTime = 0;
        if (a.dynamic() && a.awake && b.dynamic() && b.awake) joinRoots(parent, p.a, p.b);
    }
    for (const JointData &j : joints_) {
        if (!j.alive) continue;
        BodyData &a = bodies_[j.a], &b = bodies_[j.b];
        if (a.moving() && b.dynamic()) b.sleepTime = 0;
        if (b.moving() && a.dynamic()) a.sleepTime = 0;
        if (a.dynamic() && a.awake && b.dynamic() && b.awake) joinRoots(parent, j.a, j.b);
    }
    std::vector<float> least(bodies_.size(), INFINITY);
    int islands = 0;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        const BodyData &b = bodies_[i];
        if (!b.alive || !b.dynamic() || !b.awake) continue;
        std::uint32_t root = findRoot(parent, i);
        if (root == i) ++islands;
        least[root] = std::min(least[root], b.sleepTime);
    }
    statistics_.islands = islands;
    if (!s.sleeping) return;
    for (std::uint32_t i = 0; i < bodies_.size(); ++i) {
        BodyData &b = bodies_[i];
        if (!b.alive || !b.dynamic() || !b.awake) continue;
        if (least[findRoot(parent, i)] >= s.timeToSleep) {
            b.awake = false;
            b.linearVelocity = {};
            b.angularVelocity = {};
        }
    }
}

void World::step() {
    auto start = Clock::now();
    float dt = settings_.timeStep;
    events_.clear();
    breaks_.clear();
    breaking_.clear();
    statistics_ = {};
    updateBroadPhase();
    statistics_.broadSeconds = since(start);
    auto narrow = Clock::now();
    updatePairs();
    statistics_.narrowSeconds = since(narrow);
    auto solving = Clock::now();
    solve(dt);
    for (std::uint32_t index : breaking_) {
        JointData &j = joints_[index];
        if (!j.alive) continue;
        Vec3 linear, angular;
        jointReaction(j, linear, angular);
        JointId id{index, j.generation};
        breaks_.push_back({id, idOf(j.a), idOf(j.b), linear / substep_, angular / substep_});
        destroyJoint(id);
    }
    continuous(dt);
    updateSleep(dt);
    statistics_.solveSeconds = since(solving);
    statistics_.bodies = bodyCount_;
    for (const BodyData &b : bodies_)
        if (b.alive && b.dynamic() && b.awake) ++statistics_.awakeBodies;
    statistics_.pairs = int(pairs_.size());
    for (const Pair &p : pairs_)
        if (p.touching && !p.trigger) {
            ++statistics_.touching;
            statistics_.contactPoints += p.count;
        }
    statistics_.totalSeconds = since(start);
    ++steps_;
}

int World::update(float elapsed) {
    accumulator_ += elapsed;
    int steps = 0;
    while (accumulator_ >= settings_.timeStep && steps < settings_.maxSubSteps) {
        step();
        accumulator_ -= settings_.timeStep;
        ++steps;
    }
    if (accumulator_ >= settings_.timeStep) accumulator_ = 0;
    return steps;
}

std::optional<RayResult> World::rayCast(Vec3 origin, Vec3 dir, float maxDistance, const QueryFilter &filter) const {
    float l = length(dir);
    if (!(l > 0)) return std::nullopt;
    Vec3 d = dir / l;
    std::optional<RayResult> best;
    tree_.rayCast(origin, d, maxDistance, [&](int proxy, float limit) {
        std::uint32_t i = tree_.user(proxy);
        const BodyData &b = bodies_[i];
        if (!accepts(b, i, filter)) return limit;
        auto hit = b.shape.rayCast(b.pose, origin, d, limit);
        if (hit && (!best || hit->distance < best->distance || (hit->distance == best->distance && i < best->body.index))) {
            best = RayResult{idOf(i), hit->distance, hit->point, hit->normal, hit->feature};
            return hit->distance;
        }
        return limit;
    });
    return best;
}

std::vector<RayResult> World::rayCastAll(Vec3 origin, Vec3 dir, float maxDistance, const QueryFilter &filter) const {
    std::vector<RayResult> hits;
    float l = length(dir);
    if (!(l > 0)) return hits;
    Vec3 d = dir / l;
    tree_.rayCast(origin, d, maxDistance, [&](int proxy, float limit) {
        std::uint32_t i = tree_.user(proxy);
        const BodyData &b = bodies_[i];
        if (!accepts(b, i, filter)) return limit;
        if (auto hit = b.shape.rayCast(b.pose, origin, d, maxDistance)) hits.push_back({idOf(i), hit->distance, hit->point, hit->normal, hit->feature});
        return limit;
    });
    std::sort(hits.begin(), hits.end(), [](const RayResult &x, const RayResult &y) {
        return x.distance < y.distance || (x.distance == y.distance && x.body.index < y.body.index);
    });
    return hits;
}

std::optional<ShapeCastResult> World::shapeCast(const Shape &shape, const Pose &pose, Vec3 translation, const QueryFilter &filter) const {
    Bounds3 region = swept(shape.bounds(pose), translation);
    std::optional<ShapeCastResult> best;
    tree_.query(region, [&](int proxy) {
        std::uint32_t i = tree_.user(proxy);
        const BodyData &b = bodies_[i];
        if (!accepts(b, i, filter)) return true;
        auto hit = castShape(shape, pose, translation, b.shape, b.pose);
        if (!hit || hit->initialOverlap) return true;
        if (!best || hit->fraction < best->fraction || (hit->fraction == best->fraction && i < best->body.index))
            best = ShapeCastResult{idOf(i), hit->fraction, hit->point, hit->normal};
        return true;
    });
    return best;
}

std::vector<BodyId> World::overlap(const Shape &shape, const Pose &pose, const QueryFilter &filter) const {
    std::vector<BodyId> found;
    tree_.query(shape.bounds(pose), [&](int proxy) {
        std::uint32_t i = tree_.user(proxy);
        const BodyData &b = bodies_[i];
        if (!accepts(b, i, filter)) return true;
        if (!b.shape.bounds(b.pose).overlaps(shape.bounds(pose))) return true;
        if (overlaps(shape, pose, b.shape, b.pose)) found.push_back(idOf(i));
        return true;
    });
    std::sort(found.begin(), found.end(), [](BodyId x, BodyId y) { return x.index < y.index; });
    return found;
}

std::vector<BodyId> World::overlapBounds(const Bounds3 &region, const QueryFilter &filter) const {
    std::vector<BodyId> found;
    tree_.query(region, [&](int proxy) {
        std::uint32_t i = tree_.user(proxy);
        const BodyData &b = bodies_[i];
        if (accepts(b, i, filter) && b.shape.bounds(b.pose).overlaps(region)) found.push_back(idOf(i));
        return true;
    });
    std::sort(found.begin(), found.end(), [](BodyId x, BodyId y) { return x.index < y.index; });
    return found;
}

ContactSet World::contact(const Shape &shape, const Pose &pose, BodyId body, float margin) const {
    const BodyData &b = data(body);
    return collide(shape, pose, b.shape, b.pose, margin);
}

std::vector<World::ContactView> World::contacts() const {
    std::vector<ContactView> views;
    for (const Pair &p : pairs_) {
        if (!p.touching || p.trigger) continue;
        ContactView v;
        v.a = idOf(p.a);
        v.b = idOf(p.b);
        v.count = p.count;
        const BodyData &a = bodies_[p.a], &b = bodies_[p.b];
        for (int k = 0; k < p.count; ++k) {
            const Pair::Point &c = p.points[std::size_t(k)];
            v.points[std::size_t(k)] = {a.pose.apply(c.localA), b.pose.apply(c.localB), c.normal, c.separation, 0};
            v.normalImpulse[std::size_t(k)] = c.normalImpulse;
        }
        views.push_back(v);
    }
    return views;
}

}
