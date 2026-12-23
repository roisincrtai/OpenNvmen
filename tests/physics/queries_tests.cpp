#include "../check.hpp"
#include "physics/physics.hpp"

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

BodyId still(World &world, Shape shape, Vec3 position, Quat rotation = {}, std::uint32_t layer = 1, bool trigger = false) {
    BodySettings s;
    s.shape = std::move(shape);
    s.type = BodyType::Static;
    s.position = position;
    s.rotation = rotation;
    s.layer = layer;
    s.trigger = trigger;
    return world.createBody(s);
}

bool hitIs(const std::optional<RayResult> &hit, BodyId body, float distance, Vec3 normal, float tolerance = 1e-4f) {
    return hit && hit->body == body && near(hit->distance, distance, tolerance) && near(hit->normal, normal, 1e-3f);
}

void rays() {
    World world;
    BodyId sphere = still(world, Shape::sphere(1), {0, 0, 0});
    auto hit = world.rayCast({-5, 0.5f, 0}, {1, 0, 0}, 100);
    check(hitIs(hit, sphere, 5 - std::sqrt(0.75f), {-std::sqrt(0.75f), 0.5f, 0}), "ray against a sphere off its centre line");
    check(near(hit->point, Vec3{-std::sqrt(0.75f), 0.5f, 0}, 1e-4f), "the hit point is on the sphere");
    hit = world.rayCast({0.2f, 0, 0}, {0, 1, 0}, 100);
    check(hit && hit->body == sphere && hit->distance == 0, "a ray that starts inside a solid hits at once");

    BodyId box = still(world, Shape::box({1, 2, 3}), {10, 0, 0}, Quat::axisAngle({0, 1, 0}, 0.5f));
    check(hitIs(world.rayCast({10, 10, 0}, {0, -2, 0}, 100), box, 8, {0, 1, 0}), "ray down onto a turned box's top");
    BodyId turned = still(world, Shape::box({1, 2, 3}), {10, 0, 40}, Quat::axisAngle({0, 1, 0}, kPi / 2));
    check(hitIs(world.rayCast({0, 0.5f, 40}, {1, 0, 0}, 100), turned, 7, {-1, 0, 0}), "ray along x into a box turned a quarter");

    BodyId capsule = still(world, Shape::capsule(1, 0.5f), {0, 0, 20});
    check(hitIs(world.rayCast({0, 5, 20}, {0, -1, 0}, 100), capsule, 3.5f, {0, 1, 0}), "ray onto a capsule's cap");
    check(hitIs(world.rayCast({-5, 0.3f, 20}, {1, 0, 0}, 100), capsule, 4.5f, {-1, 0, 0}), "ray into a capsule's side");
    check(hitIs(world.rayCast({-5, 1.3f, 20}, {1, 0, 0}, 100), capsule, 4.6f, {-0.8f, 0.6f, 0}), "ray into a capsule's rounded end");

    std::vector<Vec3> octahedron{{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    BodyId hull = still(world, Shape::hull(octahedron), {0, 0, -20});
    Vec3 diagonal = normalize(Vec3{1, 1, 1});
    check(hitIs(world.rayCast(Vec3{2, 2, -18}, -diagonal, 100), hull, (5.0f / 3.0f) * std::sqrt(3.0f), diagonal), "ray onto a hull face");

    std::vector<Vec3> ramp{{25, 0, -5}, {35, 0, -5}, {35, 10, 5}, {25, 10, 5}};
    std::vector<Triangle> rampTriangles{{0, 3, 2}, {0, 2, 1}};
    BodyId mesh = still(world, Shape::mesh(ramp, rampTriangles), {});
    check(hitIs(world.rayCast({30, 20, 0}, {0, -1, 0}, 100), mesh, 15, normalize(Vec3{0, 1, -1})), "ray onto a slanted mesh");
    check(world.rayCast({30, 20, 0}, {0, -1, 0}, 100)->feature >= 0, "a mesh hit names its triangle");

    std::vector<float> heights;
    for (int z = 0; z < 8; ++z)
        for (int x = 0; x < 12; ++x) heights.push_back(0.1f * float(x));
    BodyId field = still(world, Shape::heightfield(12, 8, heights, {1, 1, 1}), {40, 0, 0});
    check(hitIs(world.rayCast({43.5f, 10, 2.2f}, {0, -1, 0}, 100), field, 9.65f, normalize(Vec3{-0.1f, 1, 0})), "ray down onto a heightfield");
    check(hitIs(world.rayCast({40, 5, 2}, {1, -1, 0}, 100), field, 5.0f / 1.1f * std::sqrt(2.0f), normalize(Vec3{-0.1f, 1, 0}), 1e-3f),
          "a slanted ray crosses heightfield cells to its hit");
    check(!world.rayCast({40, 5, 2}, {0, 1, 0}, 100), "a ray pointing away misses");
    check(!world.rayCast({-5, 0.5f, 0}, {1, 0, 0}, 3), "a ray too short misses");
}

void filters() {
    World world;
    BodyId first = still(world, Shape::sphere(0.5f), {2, 0, 0}, {}, 2);
    BodyId second = still(world, Shape::sphere(0.5f), {5, 0, 0}, {}, 1);
    BodyId sensor = still(world, Shape::box({0.2f, 1, 1}), {1, 0, 0}, {}, 1, true);
    check(world.rayCast({0, 0, 0}, {1, 0, 0}, 100)->body == first, "the nearest body is hit");
    QueryFilter layerOne;
    layerOne.mask = 1;
    check(world.rayCast({0, 0, 0}, {1, 0, 0}, 100, layerOne)->body == second, "a mask skips other layers");
    QueryFilter ignoring;
    ignoring.ignore = first;
    check(world.rayCast({0, 0, 0}, {1, 0, 0}, 100, ignoring)->body == second, "an ignored body is skipped");
    QueryFilter withTriggers;
    withTriggers.triggers = true;
    check(world.rayCast({0, 0, 0}, {1, 0, 0}, 100, withTriggers)->body == sensor, "triggers are hit only when asked");
    auto all = world.rayCastAll({0, 0, 0}, {1, 0, 0}, 100, withTriggers);
    check(all.size() == 3 && all[0].body == sensor && all[1].body == first && all[2].body == second, "all hits come nearest first");
}

void sweepsAndOverlaps() {
    World world;
    BodyId box = still(world, Shape::box({1, 1, 1}), {0, 0, 0});
    BodyId ball = still(world, Shape::sphere(1), {0, 3.5f, 0});
    auto hit = world.shapeCast(Shape::sphere(0.5f), Pose{{-5, 0, 0}, {}}, {10, 0, 0});
    check(hit && hit->body == box && near(hit->fraction, 0.35f, 1e-3f) && near(hit->normal, Vec3{-1, 0, 0}, 1e-3f), "a swept sphere stops at the box face");
    hit = world.shapeCast(Shape::box({0.5f, 0.5f, 0.5f}), Pose{{0, 10, 0}, {}}, {0, -20, 0});
    check(hit && hit->body == ball && near(hit->fraction, (10 - 0.5f - 4.5f) / 20, 1e-3f), "a swept box stops on the first body below");
    QueryFilter skipBall;
    skipBall.ignore = ball;
    hit = world.shapeCast(Shape::box({0.5f, 0.5f, 0.5f}), Pose{{0, 10, 0}, {}}, {0, -20, 0}, skipBall);
    check(hit && hit->body == box && near(hit->fraction, (10 - 0.5f - 1) / 20, 1e-3f), "with the ball ignored the sweep reaches the box");
    auto touching = world.overlap(Shape::sphere(0.8f), Pose{{0, 1.75f, 0}, {}});
    check(touching.size() == 2, "a sphere between them overlaps both");
    touching = world.overlap(Shape::sphere(0.2f), Pose{{0, 2.2f, 0}, {}});
    check(touching.empty(), "a small sphere in the gap overlaps neither");
    touching = world.overlapBounds({{-0.5f, 4, -0.5f}, {0.5f, 5, 0.5f}});
    check(touching.size() == 1 && touching[0] == ball, "a bounds query finds the ball");
}

void triggersAndLayers() {
    World world;
    BodyId zone = still(world, Shape::box({2, 1, 2}), {0, 5, 0}, {}, 1, true);
    BodySettings falling;
    falling.shape = Shape::sphere(0.25f);
    falling.position = {0, 10, 0};
    BodyId ball = world.createBody(falling);
    int entered = 0, left = 0;
    for (int i = 0; i < 90; ++i) {
        world.step();
        for (const TriggerEvent &e : world.triggerEvents()) {
            if (e.trigger == zone && e.other == ball) (e.entered ? entered : left)++;
        }
    }
    check(entered == 1 && left == 1, "a body falling through a trigger enters once and leaves once");
    int k = 90 * world.settings().substeps;
    float h = world.settings().timeStep / float(world.settings().substeps);
    float expected = 10 - 9.81f * h * h * float(k * (k + 1)) / 2;
    check(near(world.position(ball).y, expected, 1e-3f), "a trigger does not slow what passes through it");

    World layered;
    BodySettings ground;
    ground.shape = Shape::box({10, 0.5f, 10});
    ground.type = BodyType::Static;
    ground.position = {0, -0.5f, 0};
    ground.layer = 2;
    layered.createBody(ground);
    BodySettings ghost;
    ghost.shape = Shape::sphere(0.5f);
    ghost.position = {0, 1, 0};
    ghost.mask = ~2u;
    BodyId passing = layered.createBody(ghost);
    ghost.position = {3, 1, 0};
    ghost.mask = ~0u;
    BodyId resting = layered.createBody(ghost);
    for (int i = 0; i < 120; ++i) layered.step();
    check(layered.position(passing).y < -5, "a body whose mask leaves out the ground falls through it");
    check(near(layered.position(resting).y, 0.5f, 0.02f), "a body whose mask includes the ground rests on it");
}

}

int main() {
    rays();
    filters();
    sweepsAndOverlaps();
    triggersAndLayers();
    return numen::testing::finish("physics queries");
}
