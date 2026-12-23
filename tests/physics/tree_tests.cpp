#include "../check.hpp"
#include "physics/physics.hpp"

#include <cmath>
#include <random>
#include <set>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

Bounds3 randomBox(std::mt19937 &random) {
    std::uniform_real_distribution<float> where(-50, 50), size(0.1f, 2.0f);
    Vec3 c{where(random), where(random), where(random)};
    Vec3 h{size(random), size(random), size(random)};
    return {c - h, c + h};
}

void dynamicTree() {
    std::mt19937 random(11);
    DynamicTree tree;
    std::vector<int> proxies;
    std::vector<Bounds3> tight;
    const int count = 2000;
    for (int i = 0; i < count; ++i) {
        Bounds3 b = randomBox(random);
        tight.push_back(b);
        proxies.push_back(tree.create(expanded(b, 0.1f), std::uint32_t(i)));
    }
    check(tree.validate(), "the tree is consistent after inserting");
    check(tree.leafCount() == count, "every proxy is a leaf");
    check(tree.height() < 3 * int(std::log2(double(count))), "the tree stays shallow");

    auto compare = [&](const char *what) {
        bool same = true;
        for (int q = 0; q < 50; ++q) {
            Bounds3 region = expanded(randomBox(random), 3.0f);
            std::set<int> found, expected;
            tree.query(region, [&](int proxy) {
                found.insert(int(tree.user(proxy)));
                return true;
            });
            for (int i = 0; i < int(proxies.size()); ++i)
                if (proxies[std::size_t(i)] >= 0 && tree.bounds(proxies[std::size_t(i)]).overlaps(region)) expected.insert(i);
            if (found != expected) same = false;
        }
        check(same, what);
    };
    compare("queries match a brute-force search");

    int reinserted = 0;
    std::uniform_real_distribution<float> nudge(-0.3f, 0.3f);
    for (int round = 0; round < 20; ++round)
        for (int i = 0; i < count; ++i) {
            Vec3 d{nudge(random), nudge(random), nudge(random)};
            tight[std::size_t(i)] = {tight[std::size_t(i)].lower + d, tight[std::size_t(i)].upper + d};
            if (tree.move(proxies[std::size_t(i)], tight[std::size_t(i)], d, 0.1f)) ++reinserted;
        }
    check(tree.validate(), "the tree is consistent after many moves");
    bool enclosing = true;
    for (int i = 0; i < count; ++i)
        if (!encloses(tree.bounds(proxies[std::size_t(i)]), tight[std::size_t(i)])) enclosing = false;
    check(enclosing, "every fat box still holds its tight box");
    check(reinserted > 0 && reinserted < 20 * count, "small moves inside the fat margin do not reinsert");
    compare("queries match after moves");

    for (int i = 0; i < count; i += 2) {
        tree.destroy(proxies[std::size_t(i)]);
        proxies[std::size_t(i)] = -1;
    }
    check(tree.validate() && tree.leafCount() == count / 2, "the tree is consistent after removing half");
    compare("queries match after removals");
    for (int i = 0; i < count; i += 2) proxies[std::size_t(i)] = tree.create(expanded(tight[std::size_t(i)], 0.1f), std::uint32_t(i));
    check(tree.validate() && tree.nodeCount() == 2 * count - 1, "freed nodes are reused");
    check(tree.areaRatio() < 150, "the tree's area ratio stays modest");

    bool raysMatch = true;
    std::uniform_real_distribution<float> unit(-1, 1);
    for (int r = 0; r < 50; ++r) {
        Vec3 origin{unit(random) * 60, unit(random) * 60, unit(random) * 60};
        Vec3 dir = normalize(Vec3{unit(random), unit(random), unit(random)});
        std::set<int> found, expected;
        tree.rayCast(origin, dir, 200, [&](int proxy, float limit) {
            found.insert(int(tree.user(proxy)));
            return limit;
        });
        Vec3 inverse = reciprocal(dir);
        for (int i = 0; i < count; ++i)
            if (slabs(tree.bounds(proxies[std::size_t(i)]), origin, inverse, 200)) expected.insert(i);
        if (found != expected) raysMatch = false;
    }
    check(raysMatch, "ray traversal visits exactly the boxes the ray crosses");
}

void pairCache() {
    World world;
    for (int i = 0; i < 10; ++i) {
        BodySettings s;
        s.shape = Shape::sphere(0.5f);
        s.position = {float(i) * 1.05f, 0, 0};
        s.allowSleep = false;
        world.createBody(s);
    }
    world.settings().gravity = {};
    world.step();
    check(world.pairCount() == 9, "neighbouring spheres form cached pairs");
    std::size_t before = world.pairCount();
    world.step();
    check(world.pairCount() == before, "pairs persist while bodies stay put");
    BodySettings far;
    far.position = {100, 100, 100};
    world.createBody(far);
    world.step();
    check(world.pairCount() == before, "a far body adds no pair");
}

}

int main() {
    dynamicTree();
    pairCache();
    return numen::testing::finish("physics broad phase");
}
