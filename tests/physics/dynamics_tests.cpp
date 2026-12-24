#include "../check.hpp"
#include "physics/physics.hpp"

#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

BodyId add(World &world, Shape shape, Vec3 position, BodyType type = BodyType::Dynamic, Quat rotation = {}) {
    BodySettings s;
    s.shape = std::move(shape);
    s.type = type;
    s.position = position;
    s.rotation = rotation;
    return world.createBody(s);
}

BodyId ground(World &world) { return add(world, Shape::box({40, 0.5f, 40}), {0, -0.5f, 0}, BodyType::Static); }

void run(World &world, float seconds) {
    int steps = int(std::lround(seconds / world.settings().timeStep));
    for (int i = 0; i < steps; ++i) world.step();
}

void freeFall() {
    World world;
    BodyId ball = add(world, Shape::sphere(0.5f), {0, 100, 0});
    const int n = 60;
    for (int i = 0; i < n; ++i) world.step();
    float dt = world.settings().timeStep, g = 9.81f;
    int k = n * world.settings().substeps;
    float h = dt / float(world.settings().substeps);
    float discrete = 100 - g * h * h * float(k * (k + 1)) / 2;
    float t = float(n) * dt;
    check(near(world.position(ball).y, discrete, 1e-3f), "free fall follows the semi-implicit step exactly");
    check(std::fabs(world.position(ball).y - (100 - 0.5f * g * t * t)) <= 0.5f * g * h * t + 1e-3f, "free fall is within half a substep of the exact parabola");
    check(near(world.linearVelocity(ball).y, -g * t, 1e-3f), "free fall speed is g t");
}

void projectile() {
    World world;
    world.settings().timeStep = 1.0f / 240.0f;
    float speed = 10, angle = kPi / 4;
    BodySettings s;
    s.shape = Shape::sphere(0.05f);
    s.linearVelocity = {speed * std::cos(angle), speed * std::sin(angle), 0};
    BodyId ball = world.createBody(s);
    Vec3 previous = world.position(ball);
    float range = -1;
    for (int i = 0; i < 2000 && range < 0; ++i) {
        world.step();
        Vec3 p = world.position(ball);
        if (p.y < 0 && i > 0) range = previous.x + (p.x - previous.x) * (previous.y / (previous.y - p.y));
        previous = p;
    }
    float exact = speed * speed * std::sin(2 * angle) / 9.81f;
    check(std::fabs(range - exact) / exact < 0.01f, "projectile range is v squared over g within one percent");
}

void collisions() {
    World world;
    world.settings().gravity = {};
    BodySettings s;
    s.shape = Shape::sphere(0.5f);
    s.restitution = 1;
    s.angularDamping = 0;
    s.position = {-3, 0, 0};
    s.linearVelocity = {4, 0, 0};
    BodyId light = world.createBody(s);
    s.position = {3, 0, 0};
    s.linearVelocity = {-2, 0, 0};
    s.density = 3000;
    BodyId heavy = world.createBody(s);
    float m1 = world.mass(light), m2 = world.mass(heavy);
    float momentum = m1 * 4 - m2 * 2;
    float energy = 0.5f * m1 * 16 + 0.5f * m2 * 4;
    run(world, 2);
    float v1 = world.linearVelocity(light).x, v2 = world.linearVelocity(heavy).x;
    check(near(m1 * v1 + m2 * v2, momentum, std::fabs(momentum) * 1e-3f), "an elastic collision keeps momentum");
    check(std::fabs(0.5f * m1 * v1 * v1 + 0.5f * m2 * v2 * v2 - energy) / energy < 0.01f, "an elastic collision keeps kinetic energy within one percent");
    check(near(v1, -5, 0.05f) && near(v2, 1, 0.05f), "the velocities after an elastic collision match the analytic answer");

    World inelastic;
    inelastic.settings().gravity = {};
    s.restitution = 0;
    s.density = 1000;
    s.position = {-3, 0, 0};
    s.linearVelocity = {4, 0, 0};
    BodyId a = inelastic.createBody(s);
    s.position = {3, 0, 0};
    s.linearVelocity = {-4, 0, 0};
    BodyId b = inelastic.createBody(s);
    run(inelastic, 2);
    check(near(inelastic.linearVelocity(a).x, 0, 0.02f) && near(inelastic.linearVelocity(b).x, 0, 0.02f), "a perfectly inelastic head-on collision stops both");
    check(inelastic.position(b).x - inelastic.position(a).x > 0.97f, "and the spheres do not sink into each other");

    World bounce;
    ground(bounce);
    s.restitution = 1;
    s.position = {0, 2.5f, 0};
    s.linearVelocity = {};
    BodyId ball = bounce.createBody(s);
    float highest = 0;
    bool fell = false;
    for (int i = 0; i < 180; ++i) {
        bounce.step();
        float y = bounce.position(ball).y;
        if (bounce.linearVelocity(ball).y > 0) fell = true;
        if (fell) highest = std::max(highest, y);
    }
    check(fell && std::fabs(highest - 2.5f) < 0.1f, "an elastic ball bounces back to the height it fell from");
}

bool tower(PositionCorrection correction, int count, float seconds, std::string &report) {
    World world;
    world.settings().correction = correction;
    ground(world);
    std::vector<BodyId> boxes;
    for (int i = 0; i < count; ++i) boxes.push_back(add(world, Shape::box({0.5f, 0.5f, 0.5f}), {0, 0.5f + float(i), 0}));
    run(world, seconds);
    Vec3 top = world.position(boxes.back());
    bool upright = true;
    for (BodyId b : boxes) upright = upright && std::fabs(world.rotation(b).w) > 0.999f;
    float drift = std::sqrt(top.x * top.x + top.z * top.z);
    float sink = float(count) - 0.5f - top.y;
    report = "drift " + std::to_string(drift) + " sink " + std::to_string(sink);
    return upright && drift < 0.05f && sink < 0.01f * float(count) && sink > -0.01f;
}

void stacking() {
    std::string report;
    check(tower(PositionCorrection::SplitImpulse, 10, 10, report), "a tower of ten boxes stands for ten seconds with split impulses: " + report);
    check(tower(PositionCorrection::Baumgarte, 10, 10, report), "a tower of ten boxes stands for ten seconds with Baumgarte correction: " + report);

    World world;
    ground(world);
    std::vector<BodyId> pyramid;
    for (int row = 0; row < 6; ++row)
        for (int i = 0; i < 6 - row; ++i)
            pyramid.push_back(add(world, Shape::box({0.5f, 0.5f, 0.5f}), {float(i) * 1.02f + float(row) * 0.51f, 0.5f + float(row), 0}));
    run(world, 6);
    bool still = true;
    for (std::size_t i = 0; i < pyramid.size(); ++i) still = still && world.linearVelocity(pyramid[i]).y > -0.05f && world.position(pyramid[i]).y > 0.4f;
    check(still && world.position(pyramid.back()).y > 5.4f, "a pyramid of boxes holds its shape");
}

void sleeping() {
    World world;
    ground(world);
    BodyId box = add(world, Shape::box({0.5f, 0.5f, 0.5f}), {0, 1.5f, 0});
    run(world, 3);
    check(!world.awake(box), "a box at rest on the ground falls asleep");
    check(world.statistics().awakeBodies == 0, "no body is counted awake");
    Vec3 rest = world.position(box);
    run(world, 1);
    check(world.position(box) == rest, "a sleeping body does not move");
    world.applyImpulse(box, {0, 2000, 0});
    check(world.awake(box), "an impulse wakes a body");
    run(world, 0.1f);
    check(world.position(box).y > rest.y + 0.1f, "and it moves again");

    World stack;
    ground(stack);
    std::vector<BodyId> boxes;
    for (int i = 0; i < 3; ++i) boxes.push_back(add(stack, Shape::box({0.5f, 0.5f, 0.5f}), {0, 0.5f + float(i), 0}));
    run(stack, 4);
    bool asleep = true;
    for (BodyId b : boxes) asleep = asleep && !stack.awake(b);
    check(asleep, "a stack falls asleep as one island");
    BodyId ball = add(stack, Shape::sphere(0.3f), {0, 5, 0});
    for (int i = 0; i < 40 && stack.awake(ball); ++i) stack.step();
    bool woke = true;
    for (BodyId b : boxes) woke = woke && stack.awake(b);
    check(woke, "a ball landing on the sleeping stack wakes the whole island");
    run(stack, 6);
    asleep = !stack.awake(ball);
    for (BodyId b : boxes) asleep = asleep && !stack.awake(b);
    check(asleep, "the island sleeps again once everything settles");
}

void friction() {
    float theta = kPi / 6;
    Quat tilt = Quat::axisAngle({0, 0, 1}, theta);
    Vec3 normal = tilt.rotate({0, 1, 0});
    Vec3 downhill = tilt.rotate({-1, 0, 0});
    auto slide = [&](float mu) {
        World world;
        BodySettings ramp;
        ramp.shape = Shape::box({20, 0.5f, 3});
        ramp.type = BodyType::Static;
        ramp.rotation = tilt;
        ramp.friction = mu;
        world.createBody(ramp);
        BodySettings box;
        box.shape = Shape::box({0.5f, 0.5f, 0.5f});
        box.rotation = tilt;
        box.position = normal * 1.0f;
        box.friction = mu;
        box.allowSleep = false;
        BodyId id = world.createBody(box);
        run(world, 1);
        return dot(world.linearVelocity(id), downhill);
    };
    check(std::fabs(slide(0.8f)) < 0.02f, "a box on a slope steeper than its friction allows does not slide");
    float expected = 9.81f * (std::sin(theta) - 0.2f * std::cos(theta));
    float speed = slide(0.2f);
    check(std::fabs(speed - expected) / expected < 0.05f, "a box slides down a slope with acceleration g (sin - mu cos): " + std::to_string(speed));
}

void continuousCollision() {
    auto shoot = [](bool flag, bool automatic) {
        World world;
        world.settings().gravity = {};
        world.settings().continuous = automatic;
        add(world, Shape::box({0.05f, 2, 2}), {10, 0, 0}, BodyType::Static);
        BodySettings s;
        s.shape = Shape::sphere(0.05f);
        s.linearVelocity = {300, 0, 0};
        s.continuous = flag;
        BodyId bullet = world.createBody(s);
        run(world, 0.5f);
        return world.position(bullet).x;
    };
    check(shoot(true, false) < 9.95f, "a bullet marked continuous stops at a thin wall");
    check(shoot(false, true) < 9.95f, "automatic continuous collision also stops it");
    check(shoot(false, false) > 20, "without continuous collision the bullet passes through");

    {
        World world;
        add(world, Shape::box({20, 0.5f, 20}), {0, -0.5f, 0}, BodyType::Static);
        add(world, Shape::box({0.02f, 1, 2}), {3, 1, 0}, BodyType::Static);
        BodySettings s;
        s.shape = Shape::sphere(0.1f);
        s.position = {0, 0.1f, 0};
        s.linearVelocity = {40, 0, 0};
        s.angularVelocity = {0, 0, -400};
        BodyId ball = world.createBody(s);
        float farthest = 0;
        for (int i = 0; i < 60; ++i) {
            world.step();
            farthest = std::max(farthest, world.position(ball).x);
        }
        check(farthest < 3 - 0.02f - 0.1f + 0.01f, "a fast ball rolling on the floor stops at a thin wall, though it touches the floor all the way: " + std::to_string(farthest));
    }

    World world;
    world.settings().gravity = {};
    std::vector<float> flat(std::size_t(4 * 4), 0.0f);
    add(world, Shape::heightfield(4, 4, flat, {10, 1, 10}), {-15, 0, -15}, BodyType::Static);
    BodySettings s;
    s.shape = Shape::box({0.1f, 0.1f, 0.1f});
    s.position = {0, 30, 0};
    s.linearVelocity = {0, -400, 0};
    BodyId fast = world.createBody(s);
    run(world, 0.5f);
    check(world.position(fast).y > 0, "a fast box stops on a heightfield");
}

void shapesAtRest() {
    World world;
    ground(world);
    std::vector<Vec3> wedge{{-1, 0, -0.5f}, {1, 0, -0.5f}, {-1, 0, 0.5f}, {1, 0, 0.5f}, {-1, 0.6f, -0.5f}, {-1, 0.6f, 0.5f}};
    BodyId hull = add(world, Shape::hull(wedge), {0, 1, 0});
    BodyId lying = add(world, Shape::capsule(0.5f, 0.25f), {5, 1, 0}, BodyType::Dynamic, Quat::axisAngle({0, 0, 1}, kPi / 2));
    BodyId ball = add(world, Shape::sphere(0.4f), {-5, 1, 0});
    run(world, 3);
    Pose p = world.pose(hull);
    float lowest = INFINITY;
    for (Vec3 v : world.shape(hull).hullData()->vertices()) lowest = std::min(lowest, p.apply(v).y);
    check(std::fabs(lowest) < 0.02f, "a dynamic hull comes to rest on the ground");
    check(near(world.position(lying).y, 0.25f, 0.02f), "a lying capsule rests at its radius");
    check(near(world.position(ball).y, 0.4f, 0.02f), "a sphere rests at its radius");

    World terrain;
    std::vector<float> heights(std::size_t(20 * 20), 0.0f);
    add(terrain, Shape::heightfield(20, 20, heights, {1, 1, 1}), {-10, 0, -10}, BodyType::Static);
    std::vector<Vec3> verts{{20, 0, -5}, {30, 0, -5}, {30, 0, 5}, {20, 0, 5}};
    std::vector<Triangle> tris{{0, 3, 2}, {0, 2, 1}};
    add(terrain, Shape::mesh(verts, tris), {}, BodyType::Static);
    BodyId onField = add(terrain, Shape::box({0.5f, 0.5f, 0.5f}), {0.3f, 1, 0.2f}, BodyType::Dynamic, Quat::axisAngle({0, 1, 0}, 0.3f));
    BodyId onMesh = add(terrain, Shape::box({0.5f, 0.5f, 0.5f}), {25, 1, 0}, BodyType::Dynamic, Quat::axisAngle({0, 1, 0}, 0.7f));
    BodyId rolling = add(terrain, Shape::sphere(0.5f), {3, 1, 3});
    run(terrain, 3);
    check(near(terrain.position(onField).y, 0.5f, 0.02f) && std::fabs(terrain.rotation(onField).x) < 0.01f, "a box rests flat on a heightfield");
    check(near(terrain.position(onMesh).y, 0.5f, 0.02f), "a box rests flat on a triangle mesh");
    check(near(terrain.position(rolling).y, 0.5f, 0.02f), "a sphere rests on a heightfield");
}

void kinematics() {
    World world;
    ground(world);
    BodySettings pusher;
    pusher.shape = Shape::box({0.5f, 0.5f, 0.5f});
    pusher.type = BodyType::Kinematic;
    pusher.position = {-2, 0.5f, 0};
    pusher.linearVelocity = {2, 0, 0};
    BodyId plow = world.createBody(pusher);
    BodyId box = add(world, Shape::box({0.5f, 0.5f, 0.5f}), {0, 0.5f, 0});
    run(world, 2);
    check(near(world.position(plow).x, 2, 1e-3f), "a kinematic body moves at its set speed");
    check(world.position(box).x > 2.9f, "a kinematic body pushes a dynamic one ahead of it");
    world.moveKinematic(plow, {2, 3, 0}, Quat::axisAngle({0, 1, 0}, 0.5f), 0.5f);
    run(world, 0.5f);
    check(near(world.position(plow).y, 3, 1e-3f) && near(world.rotation(plow).y, std::sin(0.25f), 1e-3f), "moving a kinematic body to a target pose");

    World spinning;
    spinning.settings().gravity = {};
    BodySettings s;
    s.shape = Shape::box({1, 0.1f, 0.1f});
    s.angularVelocity = {0, 3, 0};
    s.angularDamping = 0;
    BodyId rod = spinning.createBody(s);
    run(spinning, 1);
    check(near(spinning.angularVelocity(rod).y, 3, 1e-4f), "a free body keeps spinning about a principal axis");
    BodyId target = add(spinning, Shape::sphere(0.5f), {5, 0, 0});
    spinning.applyImpulseAt(target, {0, 0, 100}, {5, 0.5f, 0});
    check(spinning.angularVelocity(target).x > 0 && near(spinning.linearVelocity(target).z, 100 / spinning.mass(target), 1e-4f), "an off-centre impulse spins and moves a body");
    spinning.destroyBody(target);
    check(!spinning.valid(target) && spinning.bodyCount() == 1, "a destroyed body is gone");
    BodyId reused = add(spinning, Shape::sphere(0.5f), {5, 0, 0});
    check(reused.index == target.index && reused.generation != target.generation && !spinning.valid(target), "a reused slot gets a new generation");
}

}

int main() {
    freeFall();
    projectile();
    collisions();
    stacking();
    sleeping();
    friction();
    continuousCollision();
    shapesAtRest();
    kinematics();
    return numen::testing::finish("physics dynamics");
}
