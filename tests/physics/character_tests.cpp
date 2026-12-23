#include "../check.hpp"
#include "physics/physics.hpp"

#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

const float dt = 1.0f / 60.0f;

BodyId still(World &world, Shape shape, Vec3 position, Quat rotation = {}) {
    BodySettings s;
    s.shape = std::move(shape);
    s.type = BodyType::Static;
    s.position = position;
    s.rotation = rotation;
    return world.createBody(s);
}

void floor(World &world) { still(world, Shape::box({30, 0.5f, 30}), {0, -0.5f, 0}); }

void walk(CharacterController &c, Vec3 velocity, float seconds) {
    int steps = int(std::lround(seconds / dt));
    for (int i = 0; i < steps; ++i) c.update(dt, velocity);
}

BodyId ramp(World &world, float degrees) {
    float theta = degrees * kPi / 180;
    Quat q = Quat::axisAngle({0, 0, 1}, theta);
    Vec3 along{std::cos(theta), std::sin(theta), 0}, normal{-std::sin(theta), std::cos(theta), 0};
    return still(world, Shape::box({5, 0.5f, 3}), Vec3{2, 0, 0} + along * 5 - normal * 0.5f, q);
}

void standingAndFalling() {
    World world;
    floor(world);
    CharacterController c(world, {}, {0, 3, 0});
    walk(c, {}, 2);
    check(c.grounded(), "a falling character lands and is grounded");
    check(near(c.footPosition().y, 0, 0.02f), "it stands on the floor: " + std::to_string(c.footPosition().y));
    walk(c, {}, 1);
    check(c.grounded() && near(c.footPosition().y, 0, 0.02f), "standing still it stays put");
    c.jump(5);
    float highest = 0;
    for (int i = 0; i < 120; ++i) {
        c.update(dt, {});
        highest = std::max(highest, c.footPosition().y);
    }
    check(std::fabs(highest - 25.0f / (2 * 9.81f)) < 0.1f, "a jump rises to v squared over 2g: " + std::to_string(highest));
    check(c.grounded(), "and lands again");
}

void steps() {
    World world;
    floor(world);
    still(world, Shape::box({1, 0.15f, 3}), {3, 0.15f, 0});
    CharacterController c(world, {}, {0, 1, 0});
    walk(c, {}, 0.5f);
    walk(c, {2, 0, 0}, 1.6f);
    check(c.position().x > 2.6f, "a character walks over a step lower than its step height: " + std::to_string(c.position().x));
    check(c.grounded() && near(c.footPosition().y, 0.3f, 0.03f), "and stands on top of it: " + std::to_string(c.footPosition().y));

    World high;
    floor(high);
    still(high, Shape::box({1, 0.25f, 3}), {3, 0.25f, 0});
    CharacterController d(high, {}, {0, 1, 0});
    walk(d, {}, 0.5f);
    walk(d, {2, 0, 0}, 2);
    check(d.position().x < 2 - 0.3f + 0.02f && d.footPosition().y < 0.05f, "a step higher than the step height blocks it");
}

void slopes() {
    World steep;
    floor(steep);
    ramp(steep, 60);
    CharacterController c(steep, {}, {0, 1, 0});
    walk(c, {}, 0.5f);
    walk(c, {2, 0, 0}, 3);
    check(c.footPosition().y < 0.12f && c.position().x < 2.1f, "a character stops at a slope steeper than it may climb: x " + std::to_string(c.position().x) + " y " + std::to_string(c.footPosition().y));

    World gentle;
    floor(gentle);
    ramp(gentle, 25);
    CharacterController d(gentle, {}, {0, 1, 0});
    walk(d, {}, 0.5f);
    walk(d, {2, 0, 0}, 3);
    check(d.footPosition().y > 1.2f && d.grounded(), "it walks up a gentle slope: y " + std::to_string(d.footPosition().y));
    float expected = std::tan(25 * kPi / 180) * (d.position().x - 2);
    check(std::fabs(d.footPosition().y - expected) < 0.1f, "keeping its feet on the slope");
    walk(d, {-2, 0, 0}, 0.75f);
    check(d.grounded(), "walking back down it stays on the ground");
    expected = std::tan(25 * kPi / 180) * (d.position().x - 2);
    check(std::fabs(d.footPosition().y - expected) < 0.1f, "snapped to the slope: " + std::to_string(d.footPosition().y) + " against " + std::to_string(expected));
}

void walls() {
    World world;
    floor(world);
    still(world, Shape::box({0.5f, 2, 10}), {2.5f, 2, 0});
    CharacterController c(world, {}, {0, 1, 0});
    walk(c, {}, 0.5f);
    walk(c, {2, 0, 2}, 2);
    check(c.position().x < 2 - 0.3f + 0.02f && c.position().x > 1.6f, "a wall stops motion into it");
    check(c.position().z > 3.5f, "and the character slides along it");
}

void terrain() {
    World world;
    std::vector<float> heights;
    const int n = 40;
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) heights.push_back(0.3f * std::sin(float(x) * 0.5f) * std::cos(float(z) * 0.5f));
    BodyId field = still(world, Shape::heightfield(n, n, heights, {1, 1, 1}), {-20, 0, -20});
    const Heightfield &data = *world.shape(field).heightfieldData();
    CharacterController c(world, {}, {0, 2, 0});
    walk(c, {}, 1);
    bool always = true;
    float worst = 0;
    for (int i = 0; i < 180; ++i) {
        c.update(dt, {3, 0, 1});
        always = always && c.grounded();
        Vec3 foot = c.footPosition();
        auto h = data.heightAt(foot.x + 20, foot.z + 20);
        if (h) worst = std::max(worst, std::fabs(foot.y - *h));
    }
    check(always, "a character walking over rolling terrain stays grounded every frame");
    check(worst < 0.06f, "and its feet follow the ground: " + std::to_string(worst));

    World meshWorld;
    std::vector<Vec3> verts{{-10, 0, -10}, {10, 0, -10}, {10, 0, 10}, {-10, 0, 10}};
    std::vector<Triangle> tris{{0, 3, 2}, {0, 2, 1}};
    still(meshWorld, Shape::mesh(verts, tris), {});
    CharacterController m(meshWorld, {}, {-5, 1, -5});
    walk(m, {}, 0.5f);
    walk(m, {3, 0, 3}, 2);
    check(m.grounded() && near(m.footPosition().y, 0, 0.02f) && m.position().x > 0.9f, "a character walks across a triangle mesh");
}

}

int main() {
    standingAndFalling();
    steps();
    slopes();
    walls();
    terrain();
    return numen::testing::finish("physics character");
}
