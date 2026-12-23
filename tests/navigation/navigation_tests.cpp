#include "../check.hpp"
#include "steering.hpp"

#include <cmath>
#include <string>

using namespace numen;
using namespace numen::navigation;
using numen::testing::check;

namespace {

Agent at(Vec3 position, Vec3 velocity, float speed = 10, float force = 20) {
    Agent a;
    a.position = position;
    a.velocity = velocity;
    a.maxSpeed = speed;
    a.maxForce = force;
    return a;
}

void basics() {
    check(near(truncate({3, 4, 0}, 2), Vec3{1.2f, 1.6f, 0}, 1e-5f), "truncate shortens a long vector to its limit");
    check(near(truncate({0.3f, 0, 0}, 2), Vec3{0.3f, 0, 0}), "truncate keeps a short vector");
    Agent a = at({0, 0, 0}, {0, 0, 0});
    check(near(seek(a, {10, 0, 0}), Vec3{10, 0, 0}, 1e-4f), "seek asks for full speed toward the target");
    check(near(flee(a, {10, 0, 0}), Vec3{-10, 0, 0}, 1e-4f), "flee asks for full speed away from the threat");
    Agent moving = at({0, 0, 0}, {10, 0, 0});
    check(near(seek(moving, {10, 0, 0}), Vec3{}, 1e-4f), "an agent already at full speed toward its target needs no force");
    Vec3 slow = arrive(moving, {5, 0, 0}, 20);
    check(slow.x < 0, "arrive slows an agent inside its slowing distance");
    check(near(arrive(at({0, 0, 0}, {}), {100, 0, 0}, 20), Vec3{10, 0, 0}, 1e-4f), "arrive asks for full speed far from the target");
    check(near(a.heading(), Vec3{0, 0, -1}), "an agent at rest heads down -z");
}

void orientations() {
    Quat still = orientation({0, 0, -1}, {0, 1, 0});
    check(near(still.rotate({0, 0, -1}), Vec3{0, 0, -1}, 1e-5f), "facing down -z needs no turn");
    Vec3 cases[][2] = {{{1, 0, 0}, {0, 1, 0}}, {{0, 0, 1}, {0, 1, 0}}, {{0.3f, -0.8f, 0.5f}, {0, 1, 0}}, {{0, 1, 0}, {0, 1, 0}}, {{-1, 0.2f, 0.1f}, {0, 0, 1}}, {{0, -1, 0}, {1, 0, 0}}};
    for (auto &c : cases) {
        Quat q = orientation(c[0], c[1]);
        Frame f = frame(c[0], c[1]);
        check(near(q.rotate({0, 0, -1}), f.forward, 1e-4f), "orientation turns -z onto the forward direction");
        check(near(q.rotate({0, 1, 0}), f.up, 1e-4f), "orientation turns +y onto the upright direction");
        check(near(q.rotate({1, 0, 0}), f.right, 1e-4f), "orientation turns +x onto the right side");
        check(std::fabs(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1) < 1e-4f, "orientation is a unit rotation");
    }
}

void chase() {
    Agent hunter = at({0, 0, 0}, {0, 0, 0}, 20, 40);
    Agent quarry = at({100, 0, 0}, {0, 0, 10}, 10, 20);
    Vec3 p = pursue(hunter, quarry, 5);
    check(p.z > 0 && p.x > 0, "pursuit leads a moving quarry");
    float start = length(hunter.position - quarry.position), closest = start;
    for (int i = 0; i < 600; ++i) {
        integrate(hunter, pursue(hunter, quarry, 3), 1.0f / 60);
        integrate(quarry, Vec3{}, 1.0f / 60);
        closest = std::min(closest, length(hunter.position - quarry.position));
    }
    check(closest < 2, "a faster pursuer catches its quarry: closest " + std::to_string(closest));
    Agent prey = at({0, 0, 0}, {0, 0, 0}, 15, 40);
    Agent threat = at({-20, 0, 0}, {10, 0, 0}, 10, 20);
    float before = length(prey.position - threat.position);
    for (int i = 0; i < 300; ++i) {
        integrate(prey, evade(prey, threat, 2), 1.0f / 60);
        integrate(threat, seek(threat, prey.position), 1.0f / 60);
    }
    check(length(prey.position - threat.position) > before, "a faster evader opens the gap from a chaser");
    Agent still = at({0, 0, 0}, {});
    check(threatened(still, at({-10, 0, 0}, {1, 0, 0}), 50, 0.3f), "an agent ahead of another's nose is threatened");
    check(!threatened(still, at({-10, 0, 0}, {-1, 0, 0}), 50, 0.3f), "an agent behind another's tail is not threatened");
    check(inSights(at({0, 0, 0}, {1, 0, 0}), {30, 1, 0}, 50, 0.1f) && !inSights(at({0, 0, 0}, {1, 0, 0}), {0, 30, 0}, 50, 0.1f),
          "a target is in sights only inside the cone");
}

void flocks() {
    Agent a = at({0, 0, 0}, {});
    Vec3 push = separate(a, {1, 0, 0}, 4);
    check(push.x < 0 && near(push.y, 0) && near(push.z, 0), "separation pushes away from a close neighbour");
    check(near(separate(a, {10, 0, 0}, 4), Vec3{}), "separation ignores a distant neighbour");
    check(near(contain(a, {0, 0, 0}, 100, 10), Vec3{}), "containment leaves an agent well inside alone");
    Vec3 back = contain(at({99, 0, 0}, {}), {0, 0, 0}, 100, 10);
    check(back.x < 0, "containment steers an agent near the edge back in");
    Vec3 dodge = avoid(at({0, 0, 0}, {0, 0, -10}), {0.5f, 0, -20}, 5, 30);
    check(dodge.x < 0, "obstacle avoidance steers away from a sphere ahead");
    check(near(avoid(at({0, 0, 0}, {0, 0, -10}), {0, 0, 20}, 5, 30), Vec3{}), "obstacle avoidance ignores what is behind");
}

void formations() {
    Frame f = frame({0, 0, -1}, {0, 1, 0});
    check(near(f.right, Vec3{1, 0, 0}) && near(f.up, Vec3{0, 1, 0}), "a frame looking down -z has x right and y up");
    Frame g = frame({0, 1, 0}, {0, 1, 0});
    check(near(length(g.right), 1, 1e-4f) && std::fabs(dot(g.right, g.forward)) < 1e-4f, "a frame looking straight up still has a basis");
    Agent leader = at({0, 0, 0}, {10, 0, 0});
    Vec3 s = slot(leader, {0, 1, 0}, {5, 0, 8});
    check(near(s, Vec3{-8, 0, 5}, 1e-4f), "a formation slot sits behind and beside its leader");
    Agent wing = at({-30, 5, 20}, {0, 0, 0}, 14, 30);
    for (int i = 0; i < 900; ++i) {
        integrate(wing, hold(wing, leader, {0, 1, 0}, {5, 0, 8}, 15), 1.0f / 60);
        integrate(leader, Vec3{}, 1.0f / 60);
    }
    float gap = length(wing.position - slot(leader, {0, 1, 0}, {5, 0, 8}));
    check(gap < 4, "a wingman flies into its slot and keeps it: " + std::to_string(gap));
    check(length(wing.velocity - leader.velocity) < 1.5f, "a wingman matches its leader's speed");
}

void gunnery() {
    Vec3 aim = intercept({0, 0, 0}, {}, {100, 0, 0}, {0, 10, 0}, 100);
    float t = length(aim) / 100;
    check(near(aim.x, 100, 1e-3f) && near(aim.y, 10 * t, 0.05f), "intercept leads a crossing target so bolt and target meet");
    check(near(intercept({0, 0, 0}, {}, {50, 0, 0}, {}, 100), Vec3{50, 0, 0}), "a still target needs no lead");
    check(near(intercept({0, 0, 0}, {}, {50, 0, 0}, {200, 0, 0}, 100), Vec3{50, 0, 0}), "a target that outruns the bolt gets the plain aim");
}

void motion() {
    Agent a = at({0, 0, 0}, {}, 5, 2);
    integrate(a, {100, 0, 0}, 1);
    check(near(a.velocity, Vec3{2, 0, 0}, 1e-4f), "integration limits the force");
    for (int i = 0; i < 10; ++i) integrate(a, {100, 0, 0}, 1);
    check(near(a.speed(), 5, 1e-4f), "integration limits the speed");
    Vec3 up = {0, 1, 0};
    for (int i = 0; i < 60; ++i) up = bank(up, {0, 0, -10}, {20, 0, 0}, 1, 1.0f / 60);
    check(up.x > 0.3f && std::fabs(dot(up, Vec3{0, 0, -1})) < 1e-4f, "a turning ship banks into the turn and its up stays square to its heading");
    Agent w1 = at({0, 0, 0}, {0, 0, -5}), w2 = at({0, 0, 0}, {0, 0, -5});
    Vec3 f1 = wander(w1, 7, 3.2f, 4, 0.5f), f2 = wander(w2, 7, 3.2f, 4, 0.5f), f3 = wander(w1, 8, 3.2f, 4, 0.5f);
    check(near(f1, f2) && !near(f1, f3), "wandering depends only on its seed and time");
    Vec3 a1 = wander(w1, 7, 3.2f, 4, 0.5f), a2 = wander(w1, 7, 3.21f, 4, 0.5f);
    check(length(a1 - a2) < 0.5f, "wandering changes smoothly");
}

void determinism() {
    auto fly = [] {
        Agent a = at({0, 0, 0}, {0, 0, -5}, 12, 25), b = at({40, 10, -60}, {3, 0, 0}, 10, 20);
        for (int i = 0; i < 1200; ++i) {
            Vec3 fa = pursue(a, b, 2) + separate(a, b.position, 6) + contain(a, {}, 200, 40);
            Vec3 fb = evade(b, a, 2) + wander(b, 3, static_cast<float>(i) / 60, 5, 0.4f) + contain(b, {}, 200, 40);
            integrate(a, fa, 1.0f / 60);
            integrate(b, fb, 1.0f / 60);
        }
        return a.position + b.position * 3;
    };
    Vec3 first = fly(), second = fly();
    check(first == second, "the same steering run gives the same result bit for bit");
    check(length(first) < 2000, "steering keeps agents inside their bounds");
}

}

int main() {
    basics();
    orientations();
    chase();
    flocks();
    formations();
    gunnery();
    motion();
    determinism();
    return numen::testing::finish("navigation");
}
