#include "../check.hpp"
#include "core/jobs.hpp"
#include "physics/physics.hpp"

#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

void build(World &world) {
    BodySettings floor;
    floor.shape = Shape::box({40, 0.5f, 40});
    floor.type = BodyType::Static;
    floor.position = {0, -0.5f, 0};
    world.createBody(floor);
    for (int stack = 0; stack < 16; ++stack)
        for (int level = 0; level < 6; ++level) {
            BodySettings box;
            box.shape = Shape::box({0.4f, 0.25f, 0.4f});
            box.position = {float(stack % 4) * 3 - 4.5f + 0.01f * float(level), 0.25f + 0.5f * float(level), float(stack / 4) * 3 - 4.5f};
            box.rotation = Quat::axisAngle({0, 1, 0}, 0.05f * float(level + stack));
            world.createBody(box);
        }
    for (int i = 0; i < 12; ++i) {
        BodySettings ball;
        ball.shape = Shape::sphere(0.3f);
        ball.position = {float(i % 4) * 3 - 4.5f, 6 + float(i), float(i / 4) * 3 - 4.5f};
        ball.linearVelocity = {0.5f, 0, -0.3f};
        world.createBody(ball);
    }
    BodySettings pivot;
    pivot.type = BodyType::Static;
    pivot.shape = Shape::sphere(0.05f);
    pivot.position = {8, 4, 0};
    pivot.mask = 0;
    BodyId top = world.createBody(pivot);
    BodyId last = top;
    for (int i = 0; i < 6; ++i) {
        BodySettings link;
        link.shape = Shape::capsule(0.2f, 0.06f);
        link.position = {8 + 0.5f * float(i + 1), 4, 0};
        link.rotation = Quat::axisAngle({0, 0, 1}, kPi / 2);
        link.mask = 0;
        BodyId next = world.createBody(link);
        BallJointSettings j;
        j.a = last;
        j.b = next;
        j.anchor = {8 + 0.5f * float(i) + 0.25f, 4, 0};
        world.createJoint(j);
        last = next;
    }
}

std::vector<float> state(const World &world) {
    std::vector<float> out;
    for (BodyId id : world.overlapBounds({{-100, -100, -100}, {100, 100, 100}})) {
        Pose p = world.pose(id);
        Vec3 v = world.linearVelocity(id);
        for (float x : {p.position.x, p.position.y, p.position.z, p.rotation.x, p.rotation.y, p.rotation.z, p.rotation.w, v.x, v.y, v.z}) out.push_back(x);
    }
    return out;
}

void islands() {
    JobSystem jobs(JobOptions{4, 1024, "physics"});
    World serial, parallel, again;
    parallel.settings().jobs = &jobs;
    again.settings().jobs = &jobs;
    build(serial);
    build(parallel);
    build(again);
    for (int i = 0; i < 240; ++i) {
        serial.step();
        parallel.step();
        again.step();
    }
    std::vector<float> a = state(serial), b = state(parallel), c = state(again);
    check(!a.empty() && a == b, "solving islands on four workers gives bit for bit what one thread gives");
    check(b == c, "and the same again on a second run");
    check(serial.statistics().islands > 1, "the scene is many islands: " + std::to_string(serial.statistics().islands));
}

int count(const std::vector<DebugLine> &lines, std::uint32_t colour) {
    int n = 0;
    for (const DebugLine &l : lines) n += l.colour == colour ? 1 : 0;
    return n;
}

void drawing() {
    World world;
    BodySettings floor;
    floor.shape = Shape::box({5, 0.5f, 5});
    floor.type = BodyType::Static;
    floor.position = {0, -0.5f, 0};
    world.createBody(floor);
    BodySettings box;
    box.shape = Shape::box({0.5f, 0.5f, 0.5f});
    box.position = {0, 0.5f, 0};
    BodyId cube = world.createBody(box);
    BodySettings ball;
    ball.shape = Shape::sphere(0.25f);
    ball.position = {3, 2, 0};
    ball.allowSleep = false;
    BodyId sphere = world.createBody(ball);
    BallJointSettings j;
    j.a = cube;
    j.b = sphere;
    j.anchor = {3, 2.5f, 0};
    world.createJoint(j);
    world.step();
    std::vector<DebugLine> lines;
    DebugDrawSettings settings;
    settings.circleSegments = 16;
    world.debugLines(lines, settings);
    check(count(lines, 0x808080ffu) == 12, "the static floor is drawn as a box's twelve edges in grey");
    check(count(lines, 0x60d070ffu) == 12 + 3 * 16, "an awake box and ball in green, the ball as three circles");
    check(count(lines, 0xe04040ffu) == 4, "each of the box's four contacts with the floor has a normal");
    check(count(lines, 0xffa020ffu) == 4, "and a line for the force it carries");
    check(count(lines, 0xe0e040ffu) == 3, "the joint is drawn from body to anchor to anchor to body");
    for (const DebugLine &l : lines)
        if (l.colour == 0xe04040ffu) {
            check(std::fabs(l.a.y) < 0.03f && std::fabs(l.b.y - l.a.y) > 0.19f, "contact normals start on the floor and point along the normal");
            break;
        }
    settings.bounds = true;
    settings.contacts = false;
    settings.joints = false;
    lines.clear();
    world.debugLines(lines, settings);
    check(count(lines, 0xa040e0ffu) == 36, "bounds add a box for each body");
    check(count(lines, 0xe04040ffu) == 0 && count(lines, 0xe0e040ffu) == 0, "and contacts and joints can be left out");
}

}

int main() {
    islands();
    drawing();
    return numen::testing::finish("physics parallel");
}
