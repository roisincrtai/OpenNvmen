#include "../check.hpp"
#include "physics/physics.hpp"
#include "physics/soft.hpp"

#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

constexpr float g = 9.81f;
constexpr float dt = 1.0f / 60.0f;

BodyId addFloor(World &world, float top = 0) {
    BodySettings floor;
    floor.shape = Shape::box({20, 0.5f, 20});
    floor.type = BodyType::Static;
    floor.position = {0, top - 0.5f, 0};
    floor.friction = 0.8f;
    return world.createBody(floor);
}

void run(World &world, SoftWorld &soft, float seconds) {
    for (int i = 0; i < int(seconds / dt + 0.5f); ++i) {
        world.step();
        soft.step(dt);
    }
}

float potential(const SoftWorld &soft, SoftId id) {
    float e = 0;
    auto x = soft.positions(id);
    for (std::size_t i = 0; i < x.size(); ++i) e += soft.particleMass(id, int(i)) * g * x[i].y;
    return e;
}

float lowest(const SoftWorld &soft, SoftId id) { return soft.bounds(id).lower.y; }

void ropes(float stretch) {
    std::string kind = stretch > 0 ? "an elastic rope" : "an inextensible rope";
    World world;
    SoftWorld soft(&world);
    RopeSettings r;
    r.start = {0, 2, 0};
    r.end = {1, 2, 0};
    r.segments = 20;
    r.damping = 0.5f;
    r.stretchCompliance = stretch;
    SoftId rope = soft.addRope(r);
    check(soft.particleCount(rope) == 21, "a rope of twenty segments has twenty-one particles");
    check(std::fabs(soft.mass(rope) - r.mass) < 1e-5f, "and the mass it was given");
    float start = potential(soft, rope);
    float worstEnergy = 0, worstStretch = 0;
    for (int i = 0; i < 180; ++i) {
        world.step();
        soft.step(dt);
        worstEnergy = std::max(worstEnergy, soft.kineticEnergy(rope) + potential(soft, rope) - start);
        worstStretch = std::max(worstStretch, soft.maxStretch(rope));
    }
    check(worstEnergy < 0.01f * r.mass * g, kind + " swinging never gains energy: " + std::to_string(worstEnergy));
    check(worstStretch < 0.02f, "and stretches less than two per cent: " + std::to_string(worstStretch));
    check(soft.positions(rope)[0] == r.start, "its pinned end stays put");
    run(world, soft, 8);
    auto x = soft.positions(rope);
    check(std::fabs(x[20].x) < 0.05f && std::fabs(x[20].y - 1) < 0.03f, kind + " comes to hang straight down its own length: " + std::to_string(x[20].x) + ", " + std::to_string(x[20].y));
    float rest = stretch > 0 ? 5e-3f * r.mass * g * 0.5f : 1e-3f;
    check(soft.kineticEnergy(rope) < rest, "and rests: " + std::to_string(soft.kineticEnergy(rope)) + " J");
}

void hanging() {
    World world;
    SoftWorld soft(&world);
    ClothSettings c;
    c.columns = c.rows = 21;
    c.origin = {-0.5f, 2, 0};
    c.across = {1, 0, 0};
    c.along = {0, 0, 1};
    c.pinned = {0, 20};
    SoftId cloth = soft.addCloth(c);
    check(soft.particleCount(cloth) == 441, "a 21 by 21 cloth has 441 particles");
    check(std::fabs(soft.mass(cloth) - c.density) < 1e-4f, "and weighs its density times its area");
    check(soft.triangles(cloth).size() == 800, "two triangles to each of its 400 squares");
    float start = potential(soft, cloth);
    float worstEnergy = 0;
    for (int i = 0; i < 300; ++i) {
        world.step();
        soft.step(dt);
        worstEnergy = std::max(worstEnergy, soft.kineticEnergy(cloth) + potential(soft, cloth) - start);
    }
    check(worstEnergy < 0.01f * soft.mass(cloth) * g, "a cloth hanging from two corners never gains energy");
    check(soft.maxStretch(cloth) < 0.03f, "its threads stretch less than three per cent: " + std::to_string(soft.maxStretch(cloth)));
    Vec3 centre = soft.centreOfMass(cloth);
    check(centre.y < 1.75f && centre.y > 1.2f, "it hangs below the corners and no further than its size: " + std::to_string(centre.y));
    check(std::fabs(centre.x) < 0.02f, "symmetrically between them");
    check(soft.positions(cloth)[0] == c.origin && soft.positions(cloth)[20] == c.origin + c.across, "the pins hold");
    run(world, soft, 8);
    check(soft.kineticEnergy(cloth) < 1e-3f, "the inextensible cloth comes to rest: " + std::to_string(soft.kineticEnergy(cloth)) + " J");
}

void wind() {
    World world;
    SoftWorld soft(&world);
    ClothSettings c;
    c.columns = c.rows = 15;
    c.origin = {0, 2, -0.5f};
    c.across = {0, 0, 1};
    c.along = {0, -1, 0};
    for (int i = 0; i < 15; ++i) c.pinned.push_back(i);
    SoftId cloth = soft.addCloth(c);
    soft.setWind({6, 0, 0});
    run(world, soft, 4);
    Vec3 centre = soft.centreOfMass(cloth);
    check(centre.x > 0.1f, "a curtain in a breeze blows downwind: " + std::to_string(centre.x));
    check(centre.y > 1.5f - 0.05f, "and lifts from hanging straight down");
}

void draping() {
    World world;
    SoftWorld soft(&world);
    addFloor(world, -0.5f);
    BodySettings ball;
    ball.shape = Shape::sphere(0.5f);
    ball.type = BodyType::Static;
    world.createBody(ball);
    ClothSettings c;
    c.columns = c.rows = 25;
    c.origin = {-0.8f, 0.7f, -0.8f};
    c.across = {1.6f, 0, 0};
    c.along = {0, 0, 1.6f};
    c.thickness = 0.01f;
    SoftId cloth = soft.addCloth(c);
    run(world, soft, 3);
    float closest = 1e9f;
    for (Vec3 p : soft.positions(cloth)) closest = std::min(closest, length(p));
    check(closest > 0.5f - 0.005f, "a cloth dropped on a ball drapes over it without going in: " + std::to_string(closest));
    check(lowest(soft, cloth) > -0.5f - 0.005f, "and its hem does not go through the floor");
    check(soft.positions(cloth)[12 * 25 + 12].y > 0.49f, "the middle rests on top of the ball");
    check(soft.maxStretch(cloth) < 0.05f, "stretched less than five per cent");
}

void folding() {
    World world;
    SoftWorld soft(&world);
    addFloor(world);
    ClothSettings c;
    c.columns = c.rows = 21;
    c.origin = {-0.5f, 1.05f, 0};
    c.across = {1, 0, 0};
    c.along = {0, -1, 0.05f};
    c.thickness = 0.02f;
    c.selfCollision = true;
    SoftId cloth = soft.addCloth(c);
    run(world, soft, 3);
    auto x = soft.positions(cloth);
    float closest = 1e9f;
    for (int a = 0; a < 441; ++a)
        for (int b = a + 1; b < 441; ++b) {
            if (std::abs(a / 21 - b / 21) <= 1 && std::abs(a % 21 - b % 21) <= 1) continue;
            closest = std::min(closest, length(x[std::size_t(b)] - x[std::size_t(a)]));
        }
    check(closest > 0.5f * c.thickness, "a curtain that falls in a heap keeps its folds apart: " + std::to_string(closest));
    check(lowest(soft, cloth) > -0.005f, "on top of the floor");
    check(soft.bounds(cloth).upper.y < 0.5f, "in a heap rather than standing");
}

void jelly() {
    World world;
    SoftWorld soft(&world);
    addFloor(world);
    VolumeSettings v = VolumeSettings::block({0, 0.6f, 0}, {0.2f, 0.2f, 0.2f}, 4, 4, 4);
    check(v.vertices.size() == 125 && v.tetrahedra.size() == 384, "a 4 by 4 by 4 block has 125 corners and 384 tetrahedra");
    SoftId block = soft.addVolume(v);
    check(std::fabs(soft.restVolume(block) - 0.064f) < 1e-5f, "which fill its volume");
    check(std::fabs(soft.mass(block) - 64) < 1e-3f, "and weigh its density times it");
    check(soft.triangles(block).size() == 192, "its surface is 192 triangles");
    float worst = 0;
    for (int i = 0; i < 240; ++i) {
        world.step();
        soft.step(dt);
        worst = std::max(worst, std::fabs(soft.volume(block) / soft.restVolume(block) - 1));
    }
    check(worst < 0.03f, "a jelly dropped on the floor keeps its volume within three per cent: " + std::to_string(worst));
    check(lowest(soft, block) > -0.005f, "and rests on the floor");
    check(soft.kineticEnergy(block) / soft.mass(block) < 0.005f, "still");
    float top = soft.bounds(block).upper.y;
    check(top < 0.41f && top > 0.3f, "sagging a little under its weight: " + std::to_string(top));
}

void momentum() {
    SoftWorldSettings s;
    s.gravity = {};
    SoftWorld soft(nullptr, s);
    VolumeSettings v = VolumeSettings::block({}, {0.2f, 0.2f, 0.2f}, 2, 2, 2);
    v.damping = 0;
    SoftId block = soft.addVolume(v);
    Vec3 centre = soft.centreOfMass(block);
    soft.pin(block, 0, v.vertices[0] - Vec3{0.1f, 0.05f, 0});
    soft.unpin(block, 0);
    Vec3 shifted = soft.centreOfMass(block);
    for (int i = 0; i < 60; ++i) soft.step(dt);
    check(length(soft.linearMomentum(block)) < 1e-3f * soft.mass(block), "a dented block springs back with no net momentum: " + std::to_string(length(soft.linearMomentum(block)) / soft.mass(block)) + " m/s");
    check(length(soft.centreOfMass(block) - shifted) < 1e-3f, "and its centre of mass stays put");
    check(soft.kineticEnergy(block) > 0, "it is set moving");
    check(length(soft.centreOfMass(block) - centre) < 0.02f, "about where it was");
    soft.setVelocity(block, {1, 0, 0});
    for (int i = 0; i < 60; ++i) soft.step(dt);
    check(std::fabs(soft.linearMomentum(block).x - soft.mass(block)) < 1e-2f * soft.mass(block), "a thrown block keeps its momentum");
}

void trampoline() {
    World world;
    SoftWorld soft(&world);
    ClothSettings c;
    c.columns = c.rows = 21;
    c.origin = {-1, 0, -1};
    c.across = {2, 0, 0};
    c.along = {0, 0, 2};
    c.density = 0.5f;
    c.damping = 0.5f;
    c.stretchCompliance = 1e-3f;
    c.shearCompliance = 1e-3f;
    for (int r = 0; r < 21; ++r)
        for (int k = 0; k < 21; ++k)
            if (r == 0 || r == 20 || k == 0 || k == 20) c.pinned.push_back(r * 21 + k);
    SoftId cloth = soft.addCloth(c);
    BodySettings b;
    b.shape = Shape::sphere(0.2f);
    b.mass = 0.5f;
    b.position = {0, 0.6f, 0};
    b.allowSleep = false;
    BodyId ball = world.createBody(b);
    float deepest = 1e9f;
    for (int i = 0; i < 300; ++i) {
        world.step();
        soft.step(dt);
        deepest = std::min(deepest, world.pose(ball).position.y);
    }
    check(deepest > -0.5f, "a ball dropped on a trampoline is caught: " + std::to_string(deepest));
    float y = world.pose(ball).position.y;
    check(y < 0.2f, "it sinks into the sheet: " + std::to_string(y));
    check(length(world.linearVelocity(ball)) < 0.1f, "and comes to rest on it: " + std::to_string(length(world.linearVelocity(ball))) + " m/s");
    check(soft.centreOfMass(cloth).y < -0.01f, "the sheet sags under it");
    check(std::fabs(world.pose(ball).position.x) < 0.05f && std::fabs(world.pose(ball).position.z) < 0.05f, "in the middle");
}

void hanging_box() {
    World world;
    SoftWorld soft(&world);
    RopeSettings r;
    r.start = {0, 2, 0};
    r.end = {0, 1, 0};
    r.segments = 10;
    r.mass = 0.1f;
    SoftId rope = soft.addRope(r);
    BodySettings b;
    b.shape = Shape::box({0.1f, 0.1f, 0.1f});
    b.mass = 1;
    b.position = {0, 0.9f, 0};
    b.allowSleep = false;
    BodyId box = world.createBody(b);
    soft.attach(rope, 10, box);
    run(world, soft, 5);
    float y = world.pose(box).position.y;
    check(std::fabs(y - 0.9f) < 0.1f, "a box on a rope hangs at the rope's length: " + std::to_string(y));
    check(length(world.linearVelocity(box)) < 0.05f, "still");
    check(length(soft.positions(rope)[10] - world.pose(box).apply({0, 0.1f, 0})) < 0.01f, "with the rope fixed to its lid");
    world.applyImpulse(box, {1, 0, 0});
    float highest = -1e9f;
    for (int i = 0; i < 120; ++i) {
        world.step();
        soft.step(dt);
        highest = std::max(highest, world.pose(box).position.y);
    }
    check(highest > y + 0.02f && highest < y + 0.06f, "pushed at 1 m/s, it swings up about v squared over 2g: " + std::to_string(highest - y));
    soft.detach(rope, 10);
    run(world, soft, 0.5f);
    check(world.pose(box).position.y < 0, "let go, it falls");
}

void determinism() {
    auto once = [] {
        World world;
        SoftWorld soft(&world);
        addFloor(world);
        ClothSettings c;
        c.columns = c.rows = 12;
        c.origin = {-0.5f, 0.6f, -0.5f};
        SoftId cloth = soft.addCloth(c);
        run(world, soft, 1);
        auto x = soft.positions(cloth);
        return std::vector<Vec3>(x.begin(), x.end());
    };
    check(once() == once(), "two identical cloth drops are bit for bit the same");
}

}

int main() {
    ropes(0);
    ropes(1e-4f);
    hanging();
    wind();
    draping();
    folding();
    jelly();
    momentum();
    trampoline();
    hanging_box();
    determinism();
    return numen::testing::finish("physics soft");
}
