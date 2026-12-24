#include "../check.hpp"
#include "physics/physics.hpp"

#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

constexpr float g = 9.81f;

BodyId anchor(World &world, Vec3 position = {}) {
    BodySettings s;
    s.shape = Shape::sphere(0.05f);
    s.type = BodyType::Static;
    s.position = position;
    s.mask = 0;
    return world.createBody(s);
}

BodyId body(World &world, Shape shape, Vec3 position, Vec3 velocity = {}, Vec3 spin = {}) {
    BodySettings s;
    s.shape = std::move(shape);
    s.position = position;
    s.linearVelocity = velocity;
    s.angularVelocity = spin;
    s.angularDamping = 0;
    s.allowSleep = false;
    s.mask = 0;
    return world.createBody(s);
}

void run(World &world, float seconds) {
    int steps = int(std::lround(seconds / world.settings().timeStep));
    for (int i = 0; i < steps; ++i) world.step();
}

float degrees(float radians) { return radians * 180 / kPi; }

float energy(const World &world, BodyId b) {
    Vec3 v = world.linearVelocity(b), w = world.angularVelocity(b);
    Mat3 inertia = rotateTensor(world.inertia(b), world.rotation(b));
    return 0.5f * world.mass(b) * squared(v) + 0.5f * dot(w, inertia * w) + world.mass(b) * g * world.centreOfMass(b).y;
}

struct Cone {
    World world;
    BodyId pivot, bob;
    JointId joint;
    Cone(Vec3 velocity, Vec3 spin, float span1, float span2, float twist, float friction = 0) {
        pivot = anchor(world, {0, 2, 0});
        bob = body(world, Shape::capsule(0.25f, 0.05f), {0, 1.5f, 0}, velocity, spin);
        ConeTwistJointSettings s;
        s.a = pivot;
        s.b = bob;
        s.anchor = {0, 2, 0};
        s.frame = Quat::axisAngle({0, 0, 1}, -kPi / 2);
        s.swingSpan1 = span1;
        s.swingSpan2 = span2;
        s.twistLower = -twist;
        s.twistUpper = twist;
        s.frictionTorque = friction;
        joint = world.createJoint(s);
    }
    float separation() const { return length(world.pose(bob).apply({0, 0.5f, 0}) - Vec3{0, 2, 0}); }
};

void coneTwist() {
    float span1 = 20 * kPi / 180, span2 = 50 * kPi / 180;
    {
        Cone c({4, 0, 0}, {}, span1, span2, 0.3f);
        float most = 0, gap = 0;
        for (int i = 0; i < 180; ++i) {
            c.world.step();
            most = std::max(most, c.world.coneSwingAngle(c.joint));
            gap = std::max(gap, c.separation());
        }
        check(most <= span2 + 2 * kPi / 180 && most >= span2 - 3 * kPi / 180, "a swing in the plane of the wide span stops at 50 degrees: " + std::to_string(degrees(most)));
        check(gap < 0.02f, "the cone-twist joint holds its anchor while hitting the limit: " + std::to_string(gap));
        check(c.separation() < 3e-3f, "and settles on it");
    }
    {
        Cone c({0, 0, 4}, {}, span1, span2, 0.3f);
        float most = 0;
        for (int i = 0; i < 180; ++i) {
            c.world.step();
            most = std::max(most, c.world.coneSwingAngle(c.joint));
        }
        check(most <= span1 + 2 * kPi / 180 && most >= span1 - 3 * kPi / 180, "a swing in the plane of the narrow span stops at 20 degrees: " + std::to_string(degrees(most)));
    }
    {
        Cone c({0, 0, 0}, {0, 8, 0}, span1, span2, 0.35f);
        float most = 0;
        for (int i = 0; i < 180; ++i) {
            c.world.step();
            most = std::max(most, std::fabs(c.world.coneTwistAngle(c.joint)));
        }
        check(most <= 0.35f + 2 * kPi / 180 && most > 0.3f, "a spin about the bone is held by the twist limit: " + std::to_string(degrees(most)));
    }
    {
        Cone loose({2, 0, 0}, {}, 3, 3, 3);
        float start = energy(loose.world, loose.bob), worst = 0;
        for (int i = 0; i < 180; ++i) {
            loose.world.step();
            worst = std::max(worst, std::fabs(energy(loose.world, loose.bob) - start) / start);
        }
        check(worst < 0.05f, "a cone-twist pendulum inside its limits keeps its energy: " + std::to_string(worst));
        Cone rough({2, 0, 0}, {}, 3, 3, 3, 2);
        float before = energy(rough.world, rough.bob) - rough.world.mass(rough.bob) * g * 1.5f;
        bool falling = true;
        float last = before;
        for (int i = 0; i < 180; ++i) {
            rough.world.step();
            float e = energy(rough.world, rough.bob) - rough.world.mass(rough.bob) * g * 1.5f;
            if (i % 10 == 9) {
                falling = falling && e <= last + 1e-3f * before;
                last = e;
            }
        }
        check(falling && last < 0.5f * before, "joint friction takes energy out of the swing and never adds it: " + std::to_string(last / before));
    }
    {
        Cone driven({}, {}, 1.5f, 1.5f, 1);
        driven.world.settings().gravity = {};
        Quat target = Quat::axisAngle({0, 0, 1}, 0.5f);
        driven.world.setConeTwistDrive(driven.joint, true, target, 2, 1, 100);
        run(driven.world, 6);
        check(std::fabs(driven.world.coneSwingAngle(driven.joint) - 0.5f) < 0.03f, "a drive turns the joint to its target swing: " + std::to_string(driven.world.coneSwingAngle(driven.joint)));
        check(std::fabs(driven.world.coneTwistAngle(driven.joint)) < 0.02f, "without twisting it");
        driven.world.setConeTwistDrive(driven.joint, false, {}, 0, 1, 0);
        Vec3 w = driven.world.angularVelocity(driven.bob);
        run(driven.world, 0.5f);
        check(length(driven.world.angularVelocity(driven.bob) - w) < 0.05f, "and the joint is free again when the drive is off");
    }
}

SixDofJointSettings sixDof(BodyId a, BodyId b, Vec3 at, Quat frame = {}) {
    SixDofJointSettings s;
    s.a = a;
    s.b = b;
    s.anchor = at;
    s.frame = frame;
    return s;
}

void sixDofJoints() {
    {
        World world;
        BodyId wall = anchor(world);
        BodyId beam = body(world, Shape::box({0.5f, 0.1f, 0.1f}), {0.6f, 0, 0});
        JointId j = world.createJoint(sixDof(wall, beam, {0.1f, 0, 0}));
        run(world, 2);
        check(std::fabs(world.position(beam).y) < 0.01f, "a six-axis joint locked on every axis holds a cantilever: " + std::to_string(world.position(beam).y));
        check(degrees(2 * std::acos(std::min(1.0f, std::fabs(world.rotation(beam).w)))) < 1, "without letting it turn");
        float m = world.mass(beam);
        check(std::fabs(world.jointForce(j).y - m * g) < 0.03f * m * g, "the joint carries the beam's weight: " + std::to_string(world.jointForce(j).y / (m * g)));
        check(std::fabs(world.jointTorque(j).z - 0.5f * m * g) < 0.03f * m * g, "and its moment: " + std::to_string(world.jointTorque(j).z / (0.5f * m * g)));
    }
    {
        World world;
        float arm = 1, radius = 0.1f, amplitude = 5 * kPi / 180;
        BodyId pivot = anchor(world);
        BodyId bob = body(world, Shape::sphere(radius), {arm * std::sin(amplitude), -arm * std::cos(amplitude), 0});
        SixDofJointSettings s = sixDof(pivot, bob, {});
        s.angular[2].motion = Motion::Free;
        JointId j = world.createJoint(s);
        float m = world.mass(bob);
        float inertia = 0.4f * m * radius * radius + m * arm * arm;
        float expected = 2 * kPi * std::sqrt(inertia / (m * g * arm)) * (1 + amplitude * amplitude / 16);
        std::vector<float> crossings;
        float previousX = world.position(bob).x, t = 0, dt = world.settings().timeStep;
        for (int i = 0; i < 1200; ++i) {
            world.step();
            t += dt;
            float x = world.position(bob).x;
            if ((previousX > 0) != (x > 0)) crossings.push_back(t - dt * x / (x - previousX));
            previousX = x;
        }
        float period = crossings.size() >= 3 ? 2 * (crossings.back() - crossings.front()) / float(crossings.size() - 1) : 0;
        check(std::fabs(period - expected) / expected < 0.015f, "a six-axis joint free about one axis swings as a pendulum: " + std::to_string(period) + " against " + std::to_string(expected));
        check(std::fabs(world.position(bob).z) < 2e-3f, "in its plane");
        check(std::fabs(world.sixDofPosition(j, 0)) < 2e-3f && std::fabs(world.sixDofPosition(j, 1)) < 2e-3f, "with its anchor held");
    }
    {
        World world;
        BodyId base = anchor(world);
        BodyId carriage = body(world, Shape::box({0.1f, 0.1f, 0.1f}), {});
        SixDofJointSettings s = sixDof(base, carriage, {}, Quat::axisAngle({0, 0, 1}, -kPi / 6));
        s.linear[0].motion = Motion::Limited;
        s.linear[0].lower = -0.5f;
        s.linear[0].upper = 0.5f;
        JointId j = world.createJoint(s);
        run(world, 3);
        check(std::fabs(world.sixDofPosition(j, 0) - 0.5f) < 0.01f, "a carriage on a sloping six-axis rail slides down to its stop: " + std::to_string(world.sixDofPosition(j, 0)));
        check(std::fabs(world.sixDofPosition(j, 1)) < 5e-3f && std::fabs(world.sixDofPosition(j, 2)) < 5e-3f, "and stays on the rail");
        check(std::fabs(world.sixDofPosition(j, 3)) + std::fabs(world.sixDofPosition(j, 4)) + std::fabs(world.sixDofPosition(j, 5)) < 0.02f, "without turning");
    }
    {
        World world;
        world.settings().gravity = {};
        BodyId base = anchor(world);
        BodyId mass = body(world, Shape::sphere(0.1f), {}, {0, 1, 0});
        SixDofJointSettings s = sixDof(base, mass, {});
        s.linear[1].motion = Motion::Free;
        s.linear[1].drive = true;
        s.linear[1].frequency = 1;
        s.linear[1].dampingRatio = 0;
        JointId j = world.createJoint(s);
        std::vector<float> crossings;
        float previous = 0, t = 0, dt = world.settings().timeStep;
        for (int i = 0; i < 300; ++i) {
            world.step();
            t += dt;
            float y = world.sixDofPosition(j, 1);
            if (i > 0 && (previous > 0) != (y > 0)) crossings.push_back(t - dt * y / (y - previous));
            previous = y;
        }
        float period = crossings.size() >= 3 ? 2 * (crossings.back() - crossings.front()) / float(crossings.size() - 1) : 0;
        check(std::fabs(period - 1) < 0.03f, "a spring drive of 1 Hz oscillates once a second: " + std::to_string(period));
        world.setSixDofAxis(j, 1, AxisSettings{Motion::Free, 0, 0, true, 0, 2, 0, 1, 1000});
        run(world, 1);
        check(std::fabs(world.linearVelocity(mass).y - 2) < 0.01f, "a velocity drive moves the body at its speed: " + std::to_string(world.linearVelocity(mass).y));
        world.setSixDofAxis(j, 5, AxisSettings{Motion::Free, 0, 0, true, 0, 3, 0, 1, 1000});
        run(world, 1);
        check(std::fabs(world.angularVelocity(mass).z - 3) < 0.01f, "an angular velocity drive spins it: " + std::to_string(world.angularVelocity(mass).z));
        world.setSixDofAxis(j, 1, AxisSettings{Motion::Free, 0, 0, true, 0, 2, 0, 1, 0.01f});
        world.setLinearVelocity(mass, {});
        run(world, 1);
        check(world.linearVelocity(mass).y < 0.01f / world.mass(mass) + 1e-3f, "a drive pushes no harder than its maximum");
    }
}

void breaking() {
    World world;
    BodyId top = anchor(world, {0, 1.1f, 0});
    BodyId box = body(world, Shape::box({0.1f, 0.1f, 0.1f}), {0, 1, 0});
    BallJointSettings s;
    s.a = top;
    s.b = box;
    s.anchor = {0, 1.1f, 0};
    JointId j = world.createJoint(s);
    float m = world.mass(box);
    world.setBreakLimits(j, 2 * m * g, 0);
    run(world, 1);
    check(world.valid(j), "a joint stronger than its load holds");
    check(std::fabs(world.jointForce(j).y - m * g) < 0.02f * m * g && length(Vec3{world.jointForce(j).x, 0, world.jointForce(j).z}) < 0.01f * m * g,
          "the joint force is the weight it carries: " + std::to_string(world.jointForce(j).y / (m * g)));
    check(world.jointBreakEvents().empty(), "and nothing breaks");
    world.setBreakLimits(j, 0.5f * m * g, 0);
    world.step();
    check(!world.valid(j), "a joint weaker than its load breaks");
    check(world.jointBreakEvents().size() == 1 && world.jointBreakEvents()[0].joint == j && world.jointBreakEvents()[0].b == box, "and the break is reported once");
    check(!world.jointBreakEvents().empty() && world.jointBreakEvents()[0].force.y > 0.5f * m * g, "with the force that broke it");
    world.step();
    check(world.jointBreakEvents().empty(), "the report lasts one step");
    float v0 = world.linearVelocity(box).y;
    run(world, 0.5f);
    check(near(world.linearVelocity(box).y - v0, -g * 0.5f, 0.02f), "the freed body falls");

    World chain;
    BodyId wall = anchor(chain);
    BodyId beam = body(chain, Shape::box({0.5f, 0.1f, 0.1f}), {0.6f, 0, 0});
    FixedJointSettings f;
    f.a = wall;
    f.b = beam;
    f.anchor = {0.1f, 0, 0};
    JointId weld = chain.createJoint(f);
    float mb = chain.mass(beam);
    chain.setBreakLimits(weld, 0, 0.75f * mb * g);
    float peak = 0;
    int brokeAt = -1;
    for (int i = 0; i < 60 && brokeAt < 0; ++i) {
        chain.step();
        if (chain.valid(weld)) peak = std::max(peak, length(chain.jointTorque(weld)) / (0.5f * mb * g));
        if (!chain.jointBreakEvents().empty()) {
            brokeAt = i;
            peak = length(chain.jointBreakEvents()[0].torque) / (0.5f * mb * g);
        }
    }
    check(chain.valid(weld), "a weld holds a beam whose moment is below its strength: peak " + std::to_string(peak) + " of the static moment, broke at step " + std::to_string(brokeAt));
    chain.applyForceAt(beam, {0, -mb * g, 0}, {1.1f, 0, 0});
    chain.step();
    check(!chain.valid(weld) && chain.jointBreakEvents().size() == 1, "and snaps under a load at its tip");
}

}

int main() {
    coneTwist();
    sixDofJoints();
    breaking();
    return numen::testing::finish("physics constraints");
}
