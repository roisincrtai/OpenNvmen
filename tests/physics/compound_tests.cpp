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

bool sameTensor(const Mat3 &a, const Mat3 &b, float tolerance) {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            if (std::fabs(a.at(r, c) - b.at(r, c)) > tolerance) return false;
    return true;
}

Shape dumbbell(float radius, float half) {
    return Shape::compound({{Shape::sphere(radius), {{-half, 0, 0}, {}}},
                            {Shape::sphere(radius), {{half, 0, 0}, {}}},
                            {Shape::capsule(half, radius * 0.3f), {{}, Quat::axisAngle({0, 0, 1}, kPi / 2)}}});
}

Shape table() {
    std::vector<CompoundChild> parts{{Shape::box({0.6f, 0.04f, 0.4f}), {{0, 0.74f, 0}, {}}}};
    for (float x : {-0.55f, 0.55f})
        for (float z : {-0.35f, 0.35f}) parts.push_back({Shape::box({0.03f, 0.35f, 0.03f}), {{x, 0.35f, z}, {}}});
    return Shape::compound(std::move(parts));
}

void massProperties() {
    Shape whole = Shape::box({1, 0.5f, 0.5f});
    Shape halves = Shape::compound({{Shape::box({0.5f, 0.5f, 0.5f}), {{-0.5f, 0, 0}, {}}}, {Shape::box({0.5f, 0.5f, 0.5f}), {{0.5f, 0, 0}, {}}}});
    MassProperties a = whole.massProperties(1000), b = halves.massProperties(1000);
    check(near(a.mass, b.mass, 1e-2f), "two half boxes weigh what the whole box weighs");
    check(near(b.centre, Vec3{}, 1e-5f), "the compound's centre of mass is between its halves");
    check(sameTensor(a.inertia, b.inertia, 1e-1f), "the parallel-axis theorem gives two half boxes the inertia of the whole box");

    Shape turned = Shape::compound({{Shape::box({1, 0.2f, 0.3f}), {{}, Quat::axisAngle({0, 0, 1}, kPi / 2)}}});
    MassProperties t = turned.massProperties(500), u = Shape::box({0.2f, 1, 0.3f}).massProperties(500);
    check(sameTensor(t.inertia, u.inertia, 1e-2f), "a child turned a quarter turn has the inertia of the turned box");

    Shape offset = Shape::compound({{Shape::sphere(0.5f), {{2, 0, 0}, {}}}});
    MassProperties o = offset.massProperties(1000), s = Shape::sphere(0.5f).massProperties(1000);
    check(near(o.centre, Vec3{2, 0, 0}, 1e-5f), "an offset child moves the centre of mass");
    check(sameTensor(o.inertia, s.inertia, 1e-3f), "the inertia is taken about the centre of mass");

    MassProperties l = Shape::compound({{Shape::box({1, 0.1f, 0.1f}), {{1, 0, 0}, {}}}, {Shape::box({0.1f, 1, 0.1f}), {{0, 1, 0}, {}}}}).massProperties(1000);
    float m = 8 * 1 * 0.1f * 0.1f * 1000;
    float iz = 2 * (m / 3 * (1 + 0.01f) + m * 0.5f);
    check(near(l.centre, Vec3{0.5f, 0.5f, 0}, 1e-4f), "an L of two bars has its centre on the diagonal");
    check(std::fabs(l.inertia.at(2, 2) - iz) / iz < 1e-3f, "the L's inertia about Z matches the hand calculation: " + std::to_string(l.inertia.at(2, 2)) + " against " + std::to_string(iz));
    check(near(l.inertia.at(0, 1), 0.5f * m, 1e-2f * m), "the L's product of inertia matches the hand calculation");

    bool threw = false;
    try {
        Shape::compound({{Shape::compound({{Shape::sphere(1), {}}}), {}}});
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    check(threw, "a compound cannot hold a compound");
    threw = false;
    World world;
    try {
        add(world, Shape::compound({{Shape::mesh({{0, 0, 0}, {1, 0, 0}, {0, 0, 1}}, {{0, 1, 2}}), {}}}), {});
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    check(threw, "a dynamic body cannot have a mesh in its compound");
    BodyId fixed = add(world, Shape::compound({{Shape::mesh({{0, 0, 0}, {1, 0, 0}, {0, 0, 1}}, {{0, 1, 2}}), {}}, {Shape::box({1, 1, 1}), {{5, 0, 0}, {}}}}), {}, BodyType::Static);
    check(world.valid(fixed), "a static body can mix a mesh and a box");
}

void rays() {
    Shape s = dumbbell(0.5f, 2);
    Pose pose{{0, 1, 0}, Quat::axisAngle({0, 1, 0}, kPi / 2)};
    auto hit = s.rayCast(pose, {0, 1, 10}, {0, 0, -1}, 100);
    check(hit && near(hit->distance, 7.5f, 1e-4f), "a ray along the turned dumbbell hits the near sphere first");
    check(hit && hit->feature == 0, "and names the child it hit");
    auto bar = s.rayCast(pose, {5, 1, 0.5f}, {-1, 0, 0}, 100);
    check(bar && near(bar->distance, 5 - 0.15f, 1e-3f), "a ray across the bar hits the thin capsule");
    check(!s.rayCast(pose, {5, 2, 0.5f}, {-1, 0, 0}, 100), "a ray above the bar misses");
    World world;
    BodyId body = add(world, s, pose.position, BodyType::Static, pose.rotation);
    auto r = world.rayCast({0, 1, -10}, {0, 0, 1}, 100);
    check(r && r->body == body && near(r->distance, 7.5f, 1e-4f), "the world's ray cast finds the compound");
    check(world.overlap(Shape::sphere(0.2f), {{0, 1, 2.6f}, {}}).size() == 1, "an overlap query touches one child");
    check(world.overlap(Shape::sphere(0.2f), {{0, 3, 1}, {}}).empty(), "and misses in the gap");
}

void resting() {
    World world;
    ground(world);
    BodyId bell = add(world, dumbbell(0.2f, 0.5f), {0, 1, 0}, BodyType::Dynamic, Quat::axisAngle({0, 0, 1}, 0.3f));
    run(world, 4);
    Vec3 p = world.position(bell);
    check(near(p.y, 0.2f, 0.01f), "a dumbbell comes to rest on both spheres: " + std::to_string(p.y));
    Vec3 axis = world.rotation(bell).rotate({1, 0, 0});
    check(std::fabs(axis.y) < 0.02f, "and lies level");
    check(!world.awake(bell), "and falls asleep");

    World furniture;
    ground(furniture);
    BodyId t = add(furniture, table(), {0, 0.3f, 0}, BodyType::Dynamic, Quat::axisAngle({1, 0, 0}, 0.05f));
    run(furniture, 5);
    Vec3 up = furniture.rotation(t).rotate({0, 1, 0});
    check(up.y > std::cos(1.0f * kPi / 180), "a four-legged table stands level on its legs");
    Vec3 centre = furniture.position(t) + furniture.rotation(t).rotate(table().massProperties(1).centre);
    check(near(furniture.centreOfMass(t), centre, 1e-4f), "the body's centre of mass is the compound's centre");
    check(near(furniture.position(t).y, 0, 0.01f), "the legs touch the floor: " + std::to_string(furniture.position(t).y));
    check(!furniture.awake(t), "the table sleeps");
    BodyId second = add(furniture, table(), {0.05f, 1.0f, 0});
    run(furniture, 5);
    check(near(furniture.position(second).y, 0.78f, 0.015f) && furniture.rotation(second).rotate({0, 1, 0}).y > 0.999f,
          "a table stands on a table: " + std::to_string(furniture.position(second).y));
    check(near(furniture.position(t).y, 0, 0.015f), "and the one below holds it");

    World pair;
    ground(pair);
    Shape halves = Shape::compound({{Shape::box({0.25f, 0.25f, 0.5f}), {{-0.25f, 0, 0}, {}}}, {Shape::box({0.25f, 0.25f, 0.5f}), {{0.25f, 0, 0}, {}}}});
    BodyId split = add(pair, halves, {-2, 1, 0}, BodyType::Dynamic, Quat::axisAngle({0, 0, 1}, 0.4f));
    BodyId whole = add(pair, Shape::box({0.5f, 0.25f, 0.5f}), {2, 1, 0}, BodyType::Dynamic, Quat::axisAngle({0, 0, 1}, 0.4f));
    run(pair, 4);
    check(near(pair.position(split).y, pair.position(whole).y, 0.01f) && near(pair.position(split).y, 0.25f, 0.01f), "a box made of two halves rests like the whole box");
    check(std::fabs(pair.rotation(split).rotate({0, 1, 0}).y) > 0.999f, "and lies flat");
}

void meshes() {
    World world;
    std::vector<Vec3> vertices;
    std::vector<Triangle> triangles;
    for (int z = 0; z <= 10; ++z)
        for (int x = 0; x <= 10; ++x) vertices.push_back({float(x) - 5, 0, float(z) - 5});
    for (int z = 0; z < 10; ++z)
        for (int x = 0; x < 10; ++x) {
            std::uint32_t i = std::uint32_t(z * 11 + x);
            triangles.push_back({i, i + 11, i + 1});
            triangles.push_back({i + 1, i + 11, i + 12});
        }
    add(world, Shape::mesh(vertices, triangles), {}, BodyType::Static);
    BodyId t = add(world, table(), {0, 0.2f, 0});
    run(world, 4);
    check(near(world.position(t).y, 0, 0.01f) && world.rotation(t).rotate({0, 1, 0}).y > 0.999f, "a compound stands on a triangle mesh");

    auto cast = castShape(dumbbell(0.2f, 0.5f), {{0, 3, 0}, {}}, {0, -5, 0}, Shape::box({5, 0.5f, 5}), {{0, -0.5f, 0}, {}});
    check(cast && near(cast->fraction * 5, 2.8f, 1e-2f), "a dumbbell cast down stops when its spheres touch");
    auto into = castShape(Shape::sphere(0.1f), {{0, 3, 0}, {}}, {0, -5, 0}, table(), {{}, {}});
    check(into && near(into->fraction * 5, 3 - 0.78f - 0.1f, 1e-2f), "a sphere cast onto a table stops on its top");
}

void collisions() {
    World world;
    world.settings().gravity = {};
    BodySettings s;
    s.shape = dumbbell(0.25f, 0.5f);
    s.linearVelocity = {2, 0, 0};
    s.position = {-3, 0, 0};
    s.restitution = 1;
    s.angularDamping = 0;
    BodyId bell = world.createBody(s);
    BodySettings b;
    b.shape = Shape::sphere(0.25f);
    b.position = {1, 0, 0};
    b.restitution = 1;
    b.angularDamping = 0;
    BodyId ball = world.createBody(b);
    float m1 = world.mass(bell), m2 = world.mass(ball);
    Vec3 before = world.linearVelocity(bell) * m1;
    run(world, 3);
    Vec3 after = world.linearVelocity(bell) * m1 + world.linearVelocity(ball) * m2;
    check(near(after, before, 1e-2f * length(before)), "a compound hitting a ball keeps the total momentum");
    float e0 = 0.5f * m1 * 4;
    float e1 = 0.5f * m1 * squared(world.linearVelocity(bell)) + 0.5f * m2 * squared(world.linearVelocity(ball));
    check(std::fabs(e1 - e0) / e0 < 0.05f, "and an elastic hit keeps the energy: " + std::to_string(e1 / e0));
    check(world.linearVelocity(ball).x > 0, "the ball is knocked forward");

    World spin;
    spin.settings().gravity = {};
    BodySettings r;
    r.shape = dumbbell(0.25f, 0.5f);
    r.angularVelocity = {0, 3, 0};
    r.angularDamping = 0;
    r.allowSleep = false;
    BodyId spinner = spin.createBody(r);
    run(spin, 2);
    check(near(spin.angularVelocity(spinner), Vec3{0, 3, 0}, 1e-4f), "a dumbbell spinning about a principal axis keeps its spin");
    check(near(spin.centreOfMass(spinner), Vec3{}, 1e-4f), "about its centre of mass");
}

}

int main() {
    massProperties();
    rays();
    resting();
    meshes();
    collisions();
    return numen::testing::finish("physics compound");
}
