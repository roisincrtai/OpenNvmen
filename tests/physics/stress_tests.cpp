#include "../check.hpp"
#include "physics/physics.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <random>
#include <string>
#include <vector>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

const double budgetMean = 0.050;
const double budgetWorst = 0.250;
const int count = 2000;

void wall(World &world, Vec3 half, Vec3 position) {
    BodySettings s;
    s.shape = Shape::box(half);
    s.type = BodyType::Static;
    s.position = position;
    world.createBody(s);
}

}

int main() {
    World world;
    wall(world, {6, 0.5f, 6}, {0, -0.5f, 0});
    wall(world, {0.5f, 8, 6}, {-6.5f, 8, 0});
    wall(world, {0.5f, 8, 6}, {6.5f, 8, 0});
    wall(world, {6, 8, 0.5f}, {0, 8, -6.5f});
    wall(world, {6, 8, 0.5f}, {0, 8, 6.5f});

    std::mt19937 random(7);
    std::uniform_real_distribution<float> unit(0, 1);
    std::vector<Vec3> points{{0.25f, 0, 0}, {-0.2f, 0.15f, 0.1f}, {0, 0.25f, -0.15f}, {0.1f, -0.2f, 0.2f}, {0.15f, 0.1f, -0.25f}, {-0.15f, -0.15f, -0.15f}};
    std::vector<BodyId> bodies;
    const int perLayer = 100;
    for (int i = 0; i < count; ++i) {
        BodySettings s;
        switch (i % 4) {
        case 0: s.shape = Shape::sphere(0.2f + 0.05f * unit(random)); break;
        case 1: s.shape = Shape::box({0.2f, 0.15f + 0.05f * unit(random), 0.2f}); break;
        case 2: s.shape = Shape::capsule(0.15f, 0.15f); break;
        default: s.shape = Shape::hull(points); break;
        }
        int layer = i / perLayer, slot = i % perLayer;
        s.position = {-4.5f + float(slot % 10) + 0.2f * unit(random), 1 + 0.8f * float(layer), -4.5f + float(slot / 10) + 0.2f * unit(random)};
        s.rotation = Quat::axisAngle({unit(random), unit(random), unit(random) + 0.1f}, 6 * unit(random));
        bodies.push_back(world.createBody(s));
    }

    const int steps = 600;
    std::vector<double> times, clocks;
    times.reserve(steps);
    clocks.reserve(steps);
    int peakPoints = 0, peakAwake = 0;
    for (int i = 0; i < steps; ++i) {
        std::clock_t before = std::clock();
        world.step();
        clocks.push_back(double(std::clock() - before) / CLOCKS_PER_SEC);
        times.push_back(world.statistics().totalSeconds);
        peakPoints = std::max(peakPoints, world.statistics().contactPoints);
        peakAwake = std::max(peakAwake, world.statistics().awakeBodies);
    }
    auto summary = [](std::vector<double> values) {
        std::sort(values.begin(), values.end());
        double total = 0;
        for (double v : values) total += v;
        return std::array<double, 4>{total / double(values.size()), values[values.size() / 2], values[std::size_t(double(values.size()) * 0.95)], values.back()};
    };
    std::array<double, 4> wall = summary(times), cpu = summary(clocks);
    double mean = cpu[0], worst = cpu[3];

    int escaped = 0, sunk = 0;
    float top = 0;
    for (BodyId b : bodies) {
        Vec3 p = world.position(b);
        if (std::fabs(p.x) > 6.05f || std::fabs(p.z) > 6.05f) ++escaped;
        if (p.y < 0.05f) ++sunk;
        top = std::max(top, p.y);
    }
    std::printf("stress: %d bodies, %d steps, peak contact points %d, peak awake %d, pile top %.2f m, awake at end %d\n", count, steps, peakPoints, peakAwake, top, world.statistics().awakeBodies);
    std::printf("stress: processor time per step mean %.2f ms, median %.2f ms, p95 %.2f ms, worst %.2f ms\n", cpu[0] * 1e3, cpu[1] * 1e3, cpu[2] * 1e3, cpu[3] * 1e3);
    std::printf("stress: wall time per step mean %.2f ms, median %.2f ms, p95 %.2f ms, worst %.2f ms\n", wall[0] * 1e3, wall[1] * 1e3, wall[2] * 1e3, wall[3] * 1e3);
    check(escaped == 0, "no body leaves the container: " + std::to_string(escaped));
    check(sunk == 0, "no body falls through the floor: " + std::to_string(sunk));
    check(top < 6, "the bodies have settled into a pile: top " + std::to_string(top));
    check(world.statistics().awakeBodies < count / 100, "and the settled pile has fallen asleep: " + std::to_string(world.statistics().awakeBodies) + " awake");
    check(mean < budgetMean, "the mean processor time per step stays within " + std::to_string(budgetMean * 1e3) + " ms: " + std::to_string(mean * 1e3));
    check(worst < budgetWorst, "the worst processor time per step stays within " + std::to_string(budgetWorst * 1e3) + " ms: " + std::to_string(worst * 1e3));
    return numen::testing::finish("physics stress");
}
