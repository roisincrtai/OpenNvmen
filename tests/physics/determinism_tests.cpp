#include "../check.hpp"
#include "physics/physics.hpp"

#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

struct Run {
    std::vector<float> state;
    std::vector<int> events;
    int pairs = 0;
};

void record(std::vector<float> &out, Vec3 v) {
    out.push_back(v.x);
    out.push_back(v.y);
    out.push_back(v.z);
}

Run simulate(PositionCorrection correction, int steps) {
    World world;
    world.settings().correction = correction;
    BodySettings ground;
    ground.shape = Shape::box({20, 0.5f, 20});
    ground.type = BodyType::Static;
    ground.position = {0, -0.5f, 0};
    world.createBody(ground);
    std::vector<float> heights;
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x) heights.push_back(0.2f * std::sin(float(x)) * std::cos(float(z) * 0.7f));
    BodySettings field;
    field.shape = Shape::heightfield(16, 16, heights, {1, 1, 1});
    field.type = BodyType::Static;
    field.position = {-25, 0, -8};
    world.createBody(field);
    BodySettings zone;
    zone.shape = Shape::box({2, 1, 2});
    zone.type = BodyType::Static;
    zone.trigger = true;
    zone.position = {0, 1, 0};
    world.createBody(zone);

    std::mt19937 random(12345);
    std::uniform_real_distribution<float> spread(-3, 3), unit(0, 1);
    std::vector<Vec3> points{{0.4f, 0, 0}, {-0.3f, 0.2f, 0.1f}, {0, 0.4f, -0.2f}, {0.1f, -0.3f, 0.3f}, {0.2f, 0.1f, -0.4f}, {-0.2f, -0.2f, -0.2f}};
    std::vector<BodyId> bodies;
    for (int i = 0; i < 120; ++i) {
        BodySettings s;
        switch (i % 4) {
        case 0: s.shape = Shape::sphere(0.2f + 0.2f * unit(random)); break;
        case 1: s.shape = Shape::box({0.2f + 0.2f * unit(random), 0.2f + 0.2f * unit(random), 0.2f + 0.2f * unit(random)}); break;
        case 2: s.shape = Shape::capsule(0.2f + 0.2f * unit(random), 0.2f); break;
        default: s.shape = Shape::hull(points); break;
        }
        s.position = {spread(random), 1 + float(i) * 0.25f, spread(random)};
        s.rotation = Quat::axisAngle({unit(random), unit(random), unit(random) + 0.1f}, 6 * unit(random));
        s.linearVelocity = {spread(random), 0, spread(random)};
        s.angularVelocity = {spread(random), spread(random), spread(random)};
        s.restitution = 0.3f * unit(random);
        s.continuous = i % 10 == 0;
        bodies.push_back(world.createBody(s));
    }
    BodyId pivot = bodies[1], swinging = bodies[5];
    BallJointSettings ball;
    ball.a = pivot;
    ball.b = swinging;
    ball.anchor = (world.position(pivot) + world.position(swinging)) * 0.5f;
    world.createJoint(ball);

    Run run;
    for (int i = 0; i < steps; ++i) {
        world.step();
        for (const TriggerEvent &e : world.triggerEvents()) run.events.push_back(int(e.other.index) * 2 + (e.entered ? 1 : 0));
    }
    for (BodyId b : bodies) {
        Pose p = world.pose(b);
        record(run.state, p.position);
        run.state.push_back(p.rotation.x);
        run.state.push_back(p.rotation.y);
        run.state.push_back(p.rotation.z);
        run.state.push_back(p.rotation.w);
        record(run.state, world.linearVelocity(b));
        record(run.state, world.angularVelocity(b));
    }
    run.pairs = int(world.pairCount());
    return run;
}

bool identical(const Run &a, const Run &b) {
    return a.state.size() == b.state.size() && std::memcmp(a.state.data(), b.state.data(), a.state.size() * sizeof(float)) == 0 && a.events == b.events && a.pairs == b.pairs;
}

}

int main() {
    for (PositionCorrection correction : {PositionCorrection::Baumgarte, PositionCorrection::SplitImpulse}) {
        std::string name = correction == PositionCorrection::Baumgarte ? "soft Baumgarte" : "split impulse";
        Run first = simulate(correction, 600);
        Run second = simulate(correction, 600);
        Run third = simulate(correction, 600);
        check(identical(first, second) && identical(second, third), "three runs of a 120-body scene with " + name + " end bit for bit the same");
        check(!first.events.empty(), "the scene exercises triggers");
        Run shorter = simulate(correction, 599);
        check(!identical(first, shorter), "the comparison would notice a difference of one step");
    }
    return numen::testing::finish("physics determinism");
}
