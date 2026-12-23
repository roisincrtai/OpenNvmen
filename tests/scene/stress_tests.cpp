#include "../check.hpp"
#include "scene/scene.hpp"

#include <chrono>
#include <cstdio>
#include <string>

using namespace numen;
using namespace numen::scene;
using numen::testing::check;

namespace {

struct Velocity {
    Vec3 value;
};

struct Budget {
    const char *what;
    double milliseconds;
};

double since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void report(const Budget &budget, double measured) {
    std::printf("  %-44s %9.2f ms  (budget %7.1f ms)\n", budget.what, measured, budget.milliseconds);
    check(measured <= budget.milliseconds, std::string(budget.what) + " within its budget");
}

}

int main() {
    constexpr int kRoots = 1000, kChildren = 9, kGrandchildren = 10;
    constexpr std::size_t kTotal = kRoots * (1 + kChildren + kChildren * kGrandchildren);
    std::printf("scene stress: %zu entities\n", kTotal);

    Scene s;
    std::vector<Entity> roots;
    auto start = std::chrono::steady_clock::now();
    for (int r = 0; r < kRoots; ++r) {
        Entity root = s.create("root", kNoEntity, {{static_cast<float>(r), 0, 0}, {}, {1, 1, 1}});
        roots.push_back(root);
        for (int c = 0; c < kChildren; ++c) {
            Entity child = s.create("child", root, {{0, 1, 0}, Quat::axisAngle({0, 1, 0}, 0.1f * c), {1, 1, 1}});
            if (c % 2 == 0) s.registry.add<Velocity>(child, Vec3{0, 0, 1});
            for (int g = 0; g < kGrandchildren; ++g) {
                Entity leaf = s.create("leaf", child, {{1, 0, 0}, {}, {0.5f, 0.5f, 0.5f}});
                if (g % 2 == 0) s.registry.add<Velocity>(leaf, Vec3{0, 0, 1});
            }
        }
    }
    report({"create 100k entities in a three-level tree", 2500}, since(start));
    check(s.size() == kTotal, "every entity was made");

    start = std::chrono::steady_clock::now();
    s.updateTransforms();
    report({"first transform update of 100k", 600}, since(start));
    check(s.lastUpdateCount() == kTotal, "the first update computes all");
    check(near(s.worldPosition(s.firstChild(s.firstChild(roots[7]))), Vec3{8, 1, 0}), "a leaf lands where expected");

    start = std::chrono::steady_clock::now();
    double sum = 0;
    std::size_t visited = 0;
    s.registry.each<Transform, WorldMatrix>([&](Entity, Transform &t, WorldMatrix &w) {
        sum += t.position.x + w.matrix.at(0, 3);
        ++visited;
    });
    report({"query 100k entities over two components", 250}, since(start));
    check(visited == kTotal && sum > 0, "the query visits every entity");

    start = std::chrono::steady_clock::now();
    std::size_t moved = 0;
    s.registry.each<Transform, Velocity, Node>([&](Entity e, Transform &t, Velocity &v, Node &) {
        t.position += v.value * 0.016f;
        s.markDirty(e);
        ++moved;
    });
    report({"move 50k entities by velocity and mark them", 400}, since(start));
    check(moved == kRoots * (kChildren / 2 + 1) + kRoots * kChildren * (kGrandchildren / 2), "half of them move");

    start = std::chrono::steady_clock::now();
    s.updateTransforms();
    report({"update after half the tree moved", 600}, since(start));
    check(s.lastUpdateCount() == kRoots * (5 * 11 + 4 * 5), "moved children and their leaves are recomputed once");

    start = std::chrono::steady_clock::now();
    for (int r = 0; r < kRoots; r += 100) s.setPosition(roots[static_cast<std::size_t>(r)], {static_cast<float>(r), 5, 0});
    s.updateTransforms();
    report({"move 10 roots and update their 1000 nodes", 20}, since(start));
    check(s.lastUpdateCount() == 10 * 100, "only the moved subtrees are recomputed");

    start = std::chrono::steady_clock::now();
    for (Entity root : roots) s.setRotation(root, Quat::axisAngle({0, 0, 1}, 0.01f));
    s.updateTransforms();
    report({"rotate every root and update all 100k", 600}, since(start));
    check(s.lastUpdateCount() == kTotal, "rotating every root recomputes all");

    start = std::chrono::steady_clock::now();
    for (std::size_t r = 0; r < roots.size(); r += 2) s.destroy(roots[r]);
    report({"destroy 500 subtrees, 50k entities", 1200}, since(start));
    check(s.size() == kTotal / 2, "half are left");

    start = std::chrono::steady_clock::now();
    std::string text = s.save();
    double saveTime = since(start);
    report({"save 50k entities to text", 3000}, saveTime);
    Scene copy;
    start = std::chrono::steady_clock::now();
    bool loaded = copy.load(text);
    report({"load 50k entities from text", 5000}, since(start));
    check(loaded && copy.size() == s.size(), "the saved half loads again");
    std::printf("  scene text is %zu bytes\n", text.size());

    Scene chain;
    Entity tip = kNoEntity;
    start = std::chrono::steady_clock::now();
    for (int i = 0; i < 20000; ++i) tip = chain.create("link", tip, {{0, 1, 0}, {}, {1, 1, 1}});
    chain.updateTransforms();
    report({"a chain 20000 deep, built and updated", 1000}, since(start));
    check(near(chain.worldPosition(tip).y, 20000, 1e-1f), "the deepest link sits at the end of the chain");

    return numen::testing::finish("scene stress");
}
