#include "../check.hpp"
#include "physics/platformer.hpp"

#include <cmath>
#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

const float dt = 1.0f / 120.0f;

TileGrid level() {
    TileGrid grid(80, 20, 1);
    for (int c = 0; c < 80; ++c) grid.set(c, 0, Cell::Solid);
    return grid;
}

PlatformerController hero(Vec2 at) {
    PlatformerController p;
    p.place(at);
    return p;
}

void run(PlatformerController &p, const TileGrid &grid, PlatformerInput input, float seconds, const std::vector<Solid2> &solids = {}) {
    int steps = static_cast<int>(std::lround(seconds / dt));
    for (int i = 0; i < steps; ++i) p.step(input, dt, grid, solids);
}

float apex(PlatformerController &p, const TileGrid &grid, PlatformerInput press, float hold) {
    float top = p.body.position.y;
    float t = 0;
    PlatformerInput release = press;
    release.jump = false;
    for (int i = 0; i < 240; ++i) {
        p.step(t < hold ? press : release, dt, grid, {});
        top = std::max(top, p.body.position.y);
        t += dt;
    }
    return top;
}

void standing() {
    TileGrid grid = level();
    PlatformerController p = hero({5.5f, 3});
    run(p, grid, {}, 1);
    check(p.grounded && std::fabs(p.body.position.y - 1) < 1e-3f, "the hero falls and stands on the ground");
    check(p.motion == Motion::Idle, std::string("a hero standing still is idle: ") + motionName(p.motion));
}

void running() {
    TileGrid grid = level();
    PlatformerController p = hero({5.5f, 1});
    run(p, grid, {}, 0.2f);
    PlatformerInput right;
    right.move = 1;
    p.step(right, dt, grid, {});
    float early = p.body.velocity.x;
    check(early > 0 && early < p.tuning.walkSpeed, "the hero speeds up rather than starting at full speed");
    run(p, grid, right, 1);
    check(std::fabs(p.body.velocity.x - p.tuning.walkSpeed) < 1e-3f && p.motion == Motion::Run, "walking reaches the walking speed");
    PlatformerInput dash = right;
    dash.run = true;
    run(p, grid, dash, 0.3f);
    float partway = p.body.velocity.x;
    run(p, grid, dash, 1.5f);
    check(partway > p.tuning.walkSpeed && partway < p.body.velocity.x, "running accelerates past walking speed over time");
    check(std::fabs(p.body.velocity.x - p.tuning.runSpeed) < 1e-3f, "running reaches the running speed");
    run(p, grid, {}, 0.5f);
    check(std::fabs(p.body.velocity.x) < 1e-3f, "letting go brings the hero to a stop");
    PlatformerInput left;
    left.move = -1;
    p.step(left, dt, grid, {});
    check(!p.facingRight, "the hero faces the way it moves");
}

void jumping() {
    TileGrid grid = level();
    PlatformerInput press;
    press.jump = true;
    PlatformerController tall = hero({5.5f, 1});
    run(tall, grid, {}, 0.1f);
    float high = apex(tall, grid, press, 1.0f);
    PlatformerController shortJump = hero({5.5f, 1});
    run(shortJump, grid, {}, 0.1f);
    float low = apex(shortJump, grid, press, 0.05f);
    check(high > 3 && high < 5, "a held jump rises between two and four tiles: " + std::to_string(high));
    check(low < high - 1, "releasing the button early makes a lower jump: " + std::to_string(low) + " against " + std::to_string(high));
    check(tall.grounded && shortJump.grounded, "the hero lands after a jump");
    check(tall.jumps == 1, "one press makes one jump");
    PlatformerController p = hero({5.5f, 1});
    run(p, grid, {}, 0.1f);
    run(p, grid, press, 1.0f);
    check(p.jumps == 1, "holding the button does not jump again on landing");
}

void coyote() {
    TileGrid grid(40, 20, 1);
    for (int c = 0; c < 10; ++c) grid.set(c, 4, Cell::Solid);
    PlatformerController p = hero({8.5f, 5});
    run(p, grid, {}, 0.1f);
    PlatformerInput right;
    right.move = 1;
    while (p.grounded) p.step(right, dt, grid, {});
    run(p, grid, right, 0.05f);
    check(!p.grounded, "the hero has walked off the ledge");
    PlatformerInput jump = right;
    jump.jump = true;
    p.step(jump, dt, grid, {});
    check(p.body.velocity.y > 10 && p.jumps == 1, "a jump just after leaving a ledge still works");
    PlatformerController late = hero({8.5f, 5});
    run(late, grid, {}, 0.1f);
    while (late.grounded) late.step(right, dt, grid, {});
    run(late, grid, right, 0.2f);
    late.step(jump, dt, grid, {});
    check(late.jumps == 0, "a jump long after leaving a ledge does nothing");
}

void buffering() {
    TileGrid grid = level();
    PlatformerController p = hero({5.5f, 1.25f});
    PlatformerInput jump;
    jump.jump = true;
    p.step({}, dt, grid, {});
    check(!p.grounded, "the hero is in the air just above the ground");
    p.step(jump, dt, grid, {});
    check(p.jumps == 0, "the press in the air does not jump yet");
    int i = 0;
    while (p.jumps == 0 && i++ < 40) p.step(jump, dt, grid, {});
    check(p.jumps == 1 && i < 40, "a press just before landing jumps on landing");
    PlatformerController q = hero({5.5f, 4});
    q.step({}, dt, grid, {});
    q.step(jump, dt, grid, {});
    PlatformerInput release;
    run(q, grid, release, 1);
    check(q.jumps == 0, "a press long before landing is forgotten");
}

void motions() {
    TileGrid grid = level();
    PlatformerController p = hero({5.5f, 1});
    run(p, grid, {}, 0.1f);
    PlatformerInput jump;
    jump.jump = true;
    p.step(jump, dt, grid, {});
    run(p, grid, jump, 0.1f);
    check(p.motion == Motion::Jump, "a rising hero is jumping");
    int i = 0;
    while (p.body.velocity.y > 0 && i++ < 200) p.step(jump, dt, grid, {});
    run(p, grid, jump, 0.05f);
    check(p.motion == Motion::Fall, "a hero coming down is falling");
    i = 0;
    while (!p.grounded && i++ < 300) p.step({}, dt, grid, {});
    check(p.motion == Motion::Land && p.fallSpeed > 5, "the hero lands with a landing pose and knows how fast it fell");
    run(p, grid, {}, 0.3f);
    check(p.motion == Motion::Idle, "the landing pose ends");
}

void springs() {
    TileGrid grid = level();
    PlatformerController p = hero({5.5f, 1});
    run(p, grid, {}, 0.1f);
    p.launch(26, false);
    float top = p.body.position.y;
    for (int i = 0; i < 200; ++i) {
        p.step({}, dt, grid, {});
        top = std::max(top, p.body.position.y);
    }
    check(top > 5, "a spring launch goes higher than a jump and is not cut short by a released button: " + std::to_string(top));
}

void riding() {
    TileGrid grid = level();
    std::vector<Solid2> solids{{{{3, 3}, {7, 3.5f}}, {2, 0}, true, true}};
    PlatformerController p = hero({5, 5});
    for (int i = 0; i < 240; ++i) {
        solids[0].box = solids[0].box.moved(solids[0].velocity * dt);
        p.step({}, dt, grid, solids);
    }
    check(p.grounded && p.carrier == 0, "the hero stands on the moving platform");
    check(p.body.position.x > 8.5f && std::fabs(p.body.position.y - solids[0].box.high.y) < 0.05f, "the hero rides the platform");
    PlatformerInput down;
    down.down = true;
    for (int i = 0; i < 60; ++i) {
        solids[0].box = solids[0].box.moved(solids[0].velocity * dt);
        p.step(down, dt, grid, solids);
    }
    check(p.body.position.y < 1.1f, "holding down drops through a one-way platform");
}

}

int main() {
    standing();
    running();
    jumping();
    coyote();
    buffering();
    motions();
    springs();
    riding();
    return numen::testing::finish("physics platformer");
}
