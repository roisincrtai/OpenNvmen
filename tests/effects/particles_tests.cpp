#include "../check.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace numen;
using namespace numen::effects;
using numen::testing::check;

namespace {

const float kStep = 1.0f / 60.0f;

System still(int capacity) {
    System s;
    s.capacity = capacity;
    s.rate = 0;
    s.source.speed = 0;
    s.source.speedSpread = 0;
    s.source.gravity = {};
    s.source.lifetime = 100;
    s.source.lifetimeSpread = 0;
    return s;
}

void run(Simulation &sim, float seconds) {
    int steps = static_cast<int>(std::lround(seconds / kStep));
    for (int i = 0; i < steps; ++i) sim.step(kStep);
}

std::vector<Item> living(const Simulation &sim, int system) {
    std::vector<Item> out;
    for (const Item &item : sim.items(system))
        if (item.a.w >= 0) out.push_back(item);
    return out;
}

void spawning() {
    System s;
    s.capacity = 8000;
    s.rate = 1000;
    s.source.lifetime = 2;
    s.source.lifetimeSpread = 0;
    s.source.gravity = {};
    Simulation sim({s});
    run(sim, 1);
    check(std::abs(sim.alive(0) - 1000) <= 1, "a steady system spawns its rate each second: " + std::to_string(sim.alive(0)));
    run(sim, 3);
    check(std::abs(sim.alive(0) - 2000) <= 2, "a steady system holds its rate times the lifetime: " + std::to_string(sim.alive(0)));

    System slow = s;
    slow.rate = 30;
    Simulation half({slow});
    run(half, 1);
    check(half.alive(0) == 30, "fractions of a particle carry over between frames");

    System ring = s;
    ring.capacity = 500;
    Simulation full({ring});
    run(full, 3);
    check(full.alive(0) == 500, "a full ring keeps exactly its capacity, recycling the oldest slots");

    System burst = still(1000);
    Simulation once({burst});
    once.burst(0, 300);
    once.step(kStep);
    check(once.alive(0) == 300, "a burst spawns its count in one frame");
    once.burst(0, 5000);
    once.step(kStep);
    check(once.alive(0) == 1000, "a burst larger than the system fills it and no more");

    Schedule schedule;
    Spawn a = advance(schedule, s, 0.1f), b = advance(schedule, s, 0.1f);
    check(a.first == 0 && a.count == 100 && b.first == 100 && b.count == 100 && b.seedBase == 100, "each frame's spawn window follows the last one");
    check(schedule.step == 2, "the schedule counts frames");

    System child = still(10);
    child.sub.trigger = Trigger::Death;
    child.rate = 1000;
    check(spawnRate(child) == 0, "a sub-emitter spawns only on its parent's events");
}

void dying() {
    System s = still(200);
    s.source.lifetime = 1;
    Simulation sim({s});
    sim.burst(0, 100);
    sim.step(kStep);
    run(sim, 0.9f);
    check(sim.alive(0) == 100, "particles live for their lifetime");
    run(sim, 0.2f);
    check(sim.alive(0) == 0, "particles die after their lifetime");
    bool marked = true;
    for (int i = 0; i < 100; ++i) marked = marked && sim.items(0)[static_cast<std::size_t>(i)].d.x > 0;
    check(marked, "a death records the frame it happened in");
}

void motion() {
    System s = still(10);
    s.source.gravity = {0, -9.81f, 0};
    Simulation sim({s});
    sim.burst(0, 1);
    run(sim, 2);
    Item p = living(sim, 0).front();
    float expected = -0.5f * 9.81f * 4;
    check(std::fabs(p.a.y - expected) < 0.02f * std::fabs(expected), "a particle falls under gravity: " + std::to_string(p.a.y));
    check(std::fabs(p.b.y + 9.81f * 2) < 0.15f, "its speed grows by gravity times time");

    System drag = s;
    drag.source.drag = 2;
    drag.source.wind = {3, 0, 0};
    Simulation windy({drag});
    windy.burst(0, 1);
    run(windy, 6);
    Item w = living(windy, 0).front();
    check(near(w.b.xyz(), Vec3{3, -9.81f / 2, 0}, 0.15f), "drag brings a particle to the wind plus its terminal fall");

    System turning = still(10);
    turning.spin = 2;
    turning.spinSpread = 0;
    Simulation spun({turning});
    spun.burst(0, 1);
    run(spun, 1);
    Item r = living(spun, 0).front();
    check(std::fabs(std::fabs(r.c.x) - 2 * (1 - kStep)) < 0.05f, "a particle turns at its spin rate");
}

void fields() {
    System orbit = still(10);
    ForceField sun;
    sun.kind = FieldKind::Attractor;
    sun.strength = 100;
    sun.falloff = 2;
    sun.scale = 0;
    orbit.addField(sun);
    orbit.source.origin = {10, 0, 0};
    orbit.source.direction = {0, 0, 1};
    orbit.source.spread = 0;
    orbit.source.speed = std::sqrt(100.0f / 10);
    orbit.source.speedSpread = 0;
    Simulation sim({orbit});
    sim.burst(0, 1);
    float lowest = 1e9f, highest = 0;
    for (int i = 0; i < 1200; ++i) {
        sim.step(kStep / 2);
        float r = length(living(sim, 0).front().a.xyz());
        lowest = std::min(lowest, r), highest = std::max(highest, r);
    }
    check(lowest > 9.7f && highest < 10.3f, "an inverse-square attractor holds a circular orbit: " + std::to_string(lowest) + " to " + std::to_string(highest));

    ForceField swirl;
    swirl.kind = FieldKind::Vortex;
    swirl.strength = 3;
    swirl.scale = 0;
    swirl.rate = 1;
    Vec3 a = fieldAcceleration(swirl, {2, 0, 0}, {}, 0);
    check(near(a, Vec3{0, 1, -3}, 1e-4f), "a vortex pushes around its axis and lifts along it");

    ForceField gust;
    gust.kind = FieldKind::Wind;
    gust.position = {0, 0, 0};
    gust.extent = {5, 5, 5};
    gust.axis = {1, 0, 0};
    gust.strength = 8;
    gust.scale = 1;
    check(near(fieldAcceleration(gust, {1, 1, 1}, {}, 0), Vec3{8, 0, 0}, 1e-4f), "a wind volume pulls particles toward its wind");
    check(near(fieldAcceleration(gust, {6, 0, 0}, {}, 0), Vec3{}, 0), "a wind volume does nothing outside its box");

    ForceField brake;
    brake.kind = FieldKind::Drag;
    brake.strength = 2;
    brake.radius = 3;
    check(near(fieldAcceleration(brake, {0, 0, 0}, {1, 2, 0}, 0), Vec3{-2, -4, 0}, 1e-4f), "a drag field slows particles inside it");
    check(near(fieldAcceleration(brake, {0, 4, 0}, {1, 2, 0}, 0), Vec3{}, 0), "a drag field ends at its radius");

    float worst = 0, typical = 0;
    for (int i = 0; i < 200; ++i) {
        Vec3 p{std::sin(i * 1.7f) * 9, std::cos(i * 0.9f) * 7, std::sin(i * 0.37f) * 5};
        float e = 0.05f;
        float div = (curlNoise(p + Vec3{e, 0, 0}).x - curlNoise(p - Vec3{e, 0, 0}).x + curlNoise(p + Vec3{0, e, 0}).y -
                     curlNoise(p - Vec3{0, e, 0}).y + curlNoise(p + Vec3{0, 0, e}).z - curlNoise(p - Vec3{0, 0, e}).z) /
                    (2 * e);
        worst = std::max(worst, std::fabs(div));
        typical += length(curlNoise(p)) / 200;
    }
    check(typical > 0.3f && worst < 0.05f * typical, "curl noise turbulence is free of divergence: " + std::to_string(worst) + " against " + std::to_string(typical));
}

void looks() {
    System s;
    s.addColour(0, {1, 1, 0.5f, 1});
    s.addColour(0.5f, {1, 0.4f, 0.1f, 0.8f});
    s.addColour(1, {0.1f, 0.1f, 0.1f, 0});
    check(near(colourAt(s, 0.25f).y, 0.7f, 1e-4f) && near(colourAt(s, 0.75f).x, 0.55f, 1e-4f) && colourAt(s, 1).w == 0, "colour follows its keys over life");
    s.addSize(0, 0.1f);
    s.addSize(0.2f, 1);
    s.addSize(1, 3);
    check(near(sizeAt(s, 0.1f), 0.55f, 1e-4f) && near(sizeAt(s, 0.6f), 2, 1e-4f), "size follows its keys over life");
    System plain;
    plain.source.sizeStart = 1;
    plain.source.sizeEnd = 3;
    check(near(sizeAt(plain, 0.5f), 2, 1e-5f), "without keys the emitter's start and end sizes apply");

    float rows[kSystemRows * 4];
    Schedule schedule;
    Spawn spawn{7, 30, 99};
    ForceField f;
    f.kind = FieldKind::Noise;
    f.extent = {4, 5, 6};
    s.addField(f);
    Collider wall;
    wall.kind = ColliderKind::Box;
    wall.extent = {1, 2, 3};
    s.addCollider(wall);
    packSystem(s, schedule, spawn, 0.02f, rows);
    check(rows[16 * 4 + 1] == 7 && rows[16 * 4 + 2] == 30 && rows[16 * 4 + 3] == 0.02f && rows[18 * 4 + 3] == 99, "the spawn window packs into its row");
    check(rows[19 * 4 + 1] == 0.5f && rows[19 * 4 + 3] == 2 && rows[23 * 4 + 3] == 0, "colour keys pack with unused keys repeating the last");
    check(rows[32 * 4 + 3] == 2 && rows[35 * 4 + 2] == 6 && rows[28 * 4 + 2] == 1, "fields pack four rows each");
    check(rows[56 * 4 + 3] == 2 && rows[57 * 4 + 2] == 3 && rows[28 * 4 + 3] == 1, "colliders pack two rows each");
}

void children() {
    System parent = still(20);
    parent.source.lifetime = 0.5f;
    System child = still(100);
    child.sub.trigger = Trigger::Death;
    child.sub.parent = 0;
    child.sub.perParent = 5;
    child.source.lifetime = 1;
    child.source.speed = 2;
    Simulation sim({parent, child});
    sim.burst(0, 20);
    sim.step(kStep);
    run(sim, 0.4f);
    check(sim.alive(1) == 0, "children wait for their parent's death");
    run(sim, 0.2f);
    check(sim.alive(0) == 0 && sim.alive(1) == 100, "each parent that dies spawns its children: " + std::to_string(sim.alive(1)));

    System faller = still(10);
    faller.source.gravity = {0, -9.81f, 0};
    faller.source.origin = {0, 1, 0};
    Collider ground;
    faller.addCollider(ground);
    System sparks = still(40);
    sparks.sub.trigger = Trigger::Collision;
    sparks.sub.parent = 0;
    sparks.sub.perParent = 4;
    sparks.source.lifetime = 0.05f;
    Simulation hit({faller, sparks});
    hit.burst(0, 10);
    int most = 0;
    for (int i = 0; i < 40; ++i) {
        hit.step(kStep);
        most = std::max(most, hit.alive(1));
    }
    check(most == 40, "a collision spawns sparks from each particle that hits");
    bool near0 = true;
    for (const Item &item : living(hit, 1)) near0 = near0 && std::fabs(item.a.y) < 0.2f;
    check(near0, "sparks start where their parent hit");
}

void collisions() {
    System s = still(10);
    s.source.gravity = {0, -9.81f, 0};
    s.source.origin = {0, 1, 0};
    s.response.bounce = 0.5f;
    s.response.friction = 0;
    Collider floor;
    s.addCollider(floor);
    Simulation sim({s});
    sim.burst(0, 1);
    float lowest = 1e9f, apex = 0;
    bool rising = false;
    for (int i = 0; i < 240; ++i) {
        sim.step(kStep / 4);
        Item p = living(sim, 0).front();
        lowest = std::min(lowest, p.a.y);
        if (p.b.y > 0) rising = true;
        if (rising && p.b.y <= 0 && apex == 0) apex = p.a.y;
    }
    check(lowest >= -1e-4f, "a particle never passes through a plane");
    check(apex > 0.2f && apex < 0.3f, "a bounce of one half returns a quarter of the drop height: " + std::to_string(apex));

    System slide = still(10);
    slide.source.speed = 4;
    slide.source.spread = 0;
    slide.source.direction = {1, 0, 0};
    slide.source.gravity = {0, -9.81f, 0};
    slide.response.friction = 0.05f;
    slide.response.bounce = 0;
    slide.addCollider(floor);
    Simulation rub({slide});
    rub.burst(0, 1);
    run(rub, 1);
    check(living(rub, 0).front().b.x < 1, "friction slows a particle sliding on a surface");

    System glue = s;
    glue.response.stick = 1;
    Simulation stuck({glue});
    stuck.burst(0, 1);
    run(stuck, 2);
    Item g = living(stuck, 0).front();
    check(std::fabs(g.a.y) < 1e-3f && length(g.b.xyz()) == 0 && g.d.z == 1, "a sticky surface holds what touches it");

    System fatal = s;
    fatal.response.kill = true;
    Simulation gone({fatal});
    gone.burst(0, 1);
    run(gone, 2);
    check(gone.alive(0) == 0, "a killing surface ends particles that touch it");

    System boxed = still(500);
    boxed.source.shape = Shape::Sphere;
    boxed.source.extent = {0.5f, 0.5f, 0.5f};
    boxed.source.speed = 10;
    boxed.source.spread = 3.2f;
    boxed.response.bounce = 0.9f;
    Collider cage;
    cage.kind = ColliderKind::InsideBox;
    cage.extent = {2, 2, 2};
    boxed.addCollider(cage);
    Collider ball;
    ball.kind = ColliderKind::Sphere;
    ball.position = {1, 0, 0};
    ball.radius = 0.5f;
    boxed.addCollider(ball);
    Simulation box({boxed});
    box.burst(0, 500);
    bool kept = true, outside = true;
    for (int i = 0; i < 300; ++i) {
        box.step(kStep);
        for (const Item &item : living(box, 0)) {
            Vec3 p = item.a.xyz();
            kept = kept && std::fabs(p.x) <= 2.001f && std::fabs(p.y) <= 2.001f && std::fabs(p.z) <= 2.001f;
            outside = outside && length(p - ball.position) >= 0.5f - 1e-3f;
        }
    }
    check(kept, "a containing box keeps every particle inside");
    check(outside, "a sphere keeps every particle out");
}

void distances() {
    std::vector<Solid> solids;
    Solid ring;
    ring.kind = SolidKind::Torus;
    ring.size = {1.5f, 0, 0};
    ring.radius = 0.4f;
    solids.push_back(ring);
    DistanceGrid grid = bake(solids, {-2.5f, -2.5f, -2.5f}, {2.5f, 2.5f, 2.5f}, 51, 0);
    check(std::fabs(grid.sample({1.5f, 0, 0}) + 0.4f) < 0.03f, "a baked distance grid is negative inside");
    check(std::fabs(grid.sample({0, 0, 0}) - 1.1f) < 0.03f, "a baked distance grid measures the gap to the surface");
    Vec3 g = normalize(grid.gradient({1.5f, 0.3f, 0}));
    check(g.y > 0.9f, "a distance grid's gradient points out of the solid");
    check(grid.sample({10, 0, 0}) > 7, "a distance grid grows outside its box");

    System rain = still(400);
    rain.source.shape = Shape::Disc;
    rain.source.extent = {2.2f, 0, 0};
    rain.source.origin = {0, 2, 0};
    rain.source.gravity = {0, -9.81f, 0};
    rain.grid = grid;
    rain.response.bounce = 0.3f;
    Simulation sim({rain});
    sim.burst(0, 400);
    bool clear = true;
    for (int i = 0; i < 90; ++i) {
        sim.step(kStep);
        for (const Item &item : living(sim, 0)) clear = clear && distance(ring, item.a.xyz()) > -0.08f;
    }
    check(clear, "particles bounce off a distance grid instead of passing into it");

    System dust = still(10);
    dust.source.origin = {0, 0, -3};
    dust.source.speed = 3;
    dust.source.spread = 0;
    dust.source.direction = {0, 0, -1};
    dust.depthCollision = true;
    dust.depthThickness = 1;
    dust.response.bounce = 0.5f;
    Simulation seen({dust});
    seen.eye = {0, 0, 0};
    Collider wall;
    wall.position = {0, 0, -4};
    wall.normal = {0, 0, 1};
    seen.scene.push_back(wall);
    seen.burst(0, 1);
    run(seen, 1);
    Item d = living(seen, 0).front();
    check(d.a.z > -4.001f && d.b.z > 0, "a particle bounces off what the camera sees");
}

void sorting() {
    std::vector<Vec4> keys(1024);
    for (int i = 0; i < 1024; ++i) keys[static_cast<std::size_t>(i)] = {static_cast<float>(mix(static_cast<std::uint32_t>(i)) % 97), static_cast<float>(i), 0, 0};
    std::vector<Vec4> expected = keys;
    std::sort(expected.begin(), expected.end(), keyLess);
    std::vector<Vec4> sorted = bitonic(keys);
    bool same = true;
    for (std::size_t i = 0; i < keys.size(); ++i) same = same && sorted[i] == expected[i];
    check(same, "the bitonic network sorts keys and breaks ties by index");
    check(sortPasses(1024) == 55 && sortPasses(2) == 1, "a bitonic sort of n keys takes log n (log n + 1) / 2 passes");

    System smoke = still(256);
    smoke.source.shape = Shape::Box;
    smoke.source.extent = {5, 5, 5};
    smoke.sorted = true;
    Simulation sim({smoke});
    sim.eye = {0, 0, 20};
    sim.burst(0, 200);
    sim.step(kStep);
    std::vector<int> order = sim.drawOrder(0);
    bool far = order.size() == 200;
    for (std::size_t i = 1; i < order.size(); ++i) {
        Vec3 a = sim.items(0)[static_cast<std::size_t>(order[i - 1])].a.xyz() - sim.eye;
        Vec3 b = sim.items(0)[static_cast<std::size_t>(order[i])].a.xyz() - sim.eye;
        far = far && dot(a, a) >= dot(b, b);
    }
    check(far, "alpha particles are drawn from the farthest to the nearest");
}

void shadows() {
    System smoke = still(2000);
    smoke.source.shape = Shape::Sphere;
    smoke.source.extent = {3, 3, 3};
    smoke.source.sizeStart = smoke.source.sizeEnd = 0.5f;
    smoke.shadow = 0.05f;
    Simulation sim({smoke});
    sim.sun = {0, 1, 0};
    sim.burst(0, 2000);
    sim.step(kStep);
    float top = 0, bottom = 0;
    int ntop = 0, nbottom = 0;
    for (const Item &item : living(sim, 0)) {
        if (item.a.y > 2) top += item.d.w, ++ntop;
        if (item.a.y < -2) bottom += item.d.w, ++nbottom;
    }
    check(ntop > 0 && nbottom > 0 && bottom / static_cast<float>(nbottom) > 3 * top / static_cast<float>(ntop), "smoke deep under the sunlit side lies in its own shadow");
}

void fluid() {
    System water;
    water.capacity = 1500;
    water.rate = 0;
    water.interaction = Interaction::Fluid;
    water.fluid.radius = 0.1f;
    water.fluid.iterations = 4;
    water.source.shape = Shape::Box;
    water.source.extent = {0.24f, 0.4f, 0.24f};
    water.source.origin = {0, 0.5f, 0};
    water.source.speed = 0;
    water.source.speedSpread = 0;
    water.source.lifetime = 1000;
    water.source.lifetimeSpread = 0;
    water.radius = 0.01f;
    water.response.bounce = 0;
    water.response.friction = 0.1f;
    Collider tank;
    tank.kind = ColliderKind::InsideBox;
    tank.position = {0, 0.5f, 0};
    tank.extent = {0.25f, 0.5f, 0.25f};
    water.addCollider(tank);
    Simulation sim({water});
    sim.burst(0, 1500);
    bool inside = true;
    for (int i = 0; i < 360; ++i) {
        sim.step(kStep);
        for (const Item &item : living(sim, 0)) {
            Vec3 p = item.a.xyz();
            inside = inside && std::fabs(p.x) <= 0.251f && p.y >= -1e-3f && p.y <= 1.001f && std::fabs(p.z) <= 0.251f;
        }
    }
    check(sim.alive(0) == 1500 && inside, "fluid stays inside its tank");
    float energy = 0, top = 0;
    for (const Item &item : living(sim, 0)) {
        energy += 0.5f * dot(item.b.xyz(), item.b.xyz()) / 1500;
        top = std::max(top, item.a.y);
    }
    float mean = 0;
    int counted = 0;
    for (const Item &item : living(sim, 0)) {
        Vec3 p = item.a.xyz();
        if (std::fabs(p.x) < 0.15f && std::fabs(p.z) < 0.15f && p.y > 0.15f && p.y < top - 0.15f) mean += item.d.z, ++counted;
    }
    mean /= static_cast<float>(std::max(counted, 1));
    check(counted > 100 && mean > 0.75f * water.fluid.density && mean < 1.25f * water.fluid.density,
          "settled fluid keeps near its rest density: " + std::to_string(mean) + " over " + std::to_string(counted));
    check(energy < 0.05f, "fluid comes to rest: " + std::to_string(energy));
    check(top < 0.95f, "fluid settles under gravity: " + std::to_string(top));
}

void gravity() {
    System pair = still(2);
    pair.interaction = Interaction::Gravity;
    pair.gravity.constant = 1;
    pair.gravity.mass = 1;
    pair.gravity.softening = 0;
    pair.source.gravity = {};
    Simulation sim({pair});
    std::vector<Item> &items = sim.items(0);
    float speed = std::sqrt(1.0f / (4 * 1));
    items[0].a = {1, 0, 0, 0};
    items[0].b = {0, speed, 0, 1000};
    items[1].a = {-1, 0, 0, 0};
    items[1].b = {0, -speed, 0, 1000};
    auto energy = [&]() {
        const std::vector<Item> &q = sim.items(0);
        float k = 0.5f * (dot(q[0].b.xyz(), q[0].b.xyz()) + dot(q[1].b.xyz(), q[1].b.xyz()));
        return k - 1 / length(q[0].a.xyz() - q[1].a.xyz());
    };
    float start = energy();
    float drift = 0;
    Vec3 momentum;
    for (int i = 0; i < 3000; ++i) {
        sim.step(0.005f);
        drift = std::max(drift, std::fabs(energy() - start));
        const std::vector<Item> &q = sim.items(0);
        momentum = q[0].b.xyz() + q[1].b.xyz();
    }
    check(drift < 0.01f * std::fabs(start), "gravity between particles conserves energy: " + std::to_string(drift));
    check(length(momentum) < 1e-4f, "gravity between particles conserves momentum");
    float r = length(sim.items(0)[0].a.xyz() - sim.items(0)[1].a.xyz());
    check(std::fabs(r - 2) < 0.05f, "a bound pair keeps its circular orbit: " + std::to_string(r));

    System cloud = still(64);
    cloud.interaction = Interaction::Gravity;
    cloud.gravity.softening = 0.1f;
    cloud.gravity.constant = 0.01f;
    cloud.source.shape = Shape::Sphere;
    cloud.source.extent = {2, 2, 2};
    cloud.source.gravity = {};
    Simulation many({cloud});
    many.burst(0, 64);
    many.step(0.001f);
    Vec3 total;
    for (int i = 0; i < 200; ++i) many.step(0.01f);
    for (const Item &item : many.items(0)) total += item.b.xyz();
    check(length(total) < 1e-3f, "a collapsing cloud keeps zero total momentum");
}

void flocking() {
    System birds = still(300);
    birds.interaction = Interaction::Flock;
    birds.source.shape = Shape::Box;
    birds.source.extent = {6, 6, 6};
    birds.source.speed = 4;
    birds.source.spread = 3.2f;
    birds.source.gravity = {};
    birds.flock.radius = 3;
    birds.flock.homeRadius = 15;
    Simulation sim({birds});
    sim.burst(0, 300);
    auto order = [&]() {
        std::vector<Item> all = living(sim, 0);
        float total = 0;
        int counted = 0;
        for (const Item &me : all) {
            Vec3 heading;
            for (const Item &other : all) {
                Vec3 d = other.a.xyz() - me.a.xyz();
                if (&other != &me && dot(d, d) < 9) heading += normalize(other.b.xyz());
            }
            if (length(heading) > 1e-6f) total += dot(normalize(me.b.xyz()), normalize(heading)), ++counted;
        }
        return total / static_cast<float>(std::max(counted, 1));
    };
    sim.step(kStep);
    float before = order();
    run(sim, 20);
    float after = order();
    check(after > 0.7f && after > before + 0.3f, "boids line up with their neighbours: " + std::to_string(before) + " to " + std::to_string(after));
    bool bounded = true, apart = true;
    std::vector<Item> all = living(sim, 0);
    for (std::size_t i = 0; i < all.size(); ++i) {
        float speed = length(all[i].b.xyz());
        bounded = bounded && speed <= birds.flock.maxSpeed + 1e-3f && speed >= birds.flock.minSpeed - 1e-3f;
        for (std::size_t j = i + 1; j < all.size(); ++j) apart = apart && length(all[i].a.xyz() - all[j].a.xyz()) > 0.05f;
    }
    check(bounded, "boids keep their speed between the limits");
    check(apart, "boids keep apart");
    float far = 0;
    for (const Item &item : all) far = std::max(far, length(item.a.xyz() - birds.flock.home));
    check(far < 30, "a flock stays near its home");
}

}

int main() {
    spawning();
    dying();
    motion();
    fields();
    looks();
    children();
    collisions();
    distances();
    sorting();
    shadows();
    fluid();
    gravity();
    flocking();
    return numen::testing::finish("numen.effects.particles");
}
