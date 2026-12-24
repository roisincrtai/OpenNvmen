#include "../check.hpp"
#include "crowd.hpp"

#include <algorithm>
#include <cmath>
#include <string>

using namespace numen;
using namespace numen::navigation;
using numen::testing::check;

namespace {

constexpr float kStep = 1.0f / 30;

Geometry floorGeometry(float x0, float z0, float x1, float z1, float y = 0) {
    Geometry g;
    g.addQuad({x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0});
    return g;
}

float flatGap(Vec3 a, Vec3 b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

bool onMesh(const Crowd &crowd, Vec3 p) {
    Nearest n = crowd.query().nearest(p, {0.5f, 1, 0.5f});
    return n && flatGap(n.point, p) < 0.05f;
}

void single() {
    Geometry g = floorGeometry(0, 0, 30, 30);
    g.addBox({15, 1.5f, 11}, {1, 1.5f, 11});
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, g).build();
    Crowd crowd(mesh);
    int id = crowd.addAgent({5, 0, 5});
    check(id >= 0 && crowd.agent(id)->state == AgentState::Walking, "an agent placed on the mesh walks");
    check(crowd.requestMove(id, {25, 0, 5}), "a target on the mesh is accepted");
    bool inWall = false, offMesh = false;
    float time = 0, walked = 0, fastest = 0;
    float planned = crowd.query().pathLength(crowd.query().path({5, 0, 5}, {25, 0, 5}));
    float speed = crowd.agent(id)->params.maxSpeed;
    while (time < 30 && !crowd.agent(id)->arrived) {
        Vec3 before = crowd.agent(id)->position;
        crowd.update(kStep);
        time += kStep;
        Vec3 p = crowd.agent(id)->position;
        walked += flatGap(before, p);
        fastest = std::max(fastest, flatGap(before, p) / kStep);
        if (p.x > 14 && p.x < 16 && p.z < 22) inWall = true;
        if (!onMesh(crowd, p)) offMesh = true;
    }
    const CrowdAgent *a = crowd.agent(id);
    check(a->arrived && flatGap(a->position, {25, 0, 5}) < 0.5f, "the agent walks round the wall to its target, took " + std::to_string(time) + " s");
    float expected = planned / speed;
    check(time > expected * 0.95f && time < expected * 1.5f + 1, "the walk takes about as long as the path at walking speed: took " + std::to_string(time) + " s, path " + std::to_string(planned) + " m / " + std::to_string(speed) + " m/s = " + std::to_string(expected) + " s, walked " + std::to_string(walked) + " m, top speed " + std::to_string(fastest) + " m/s");
    check(!inWall, "the agent never walks through the wall");
    check(!offMesh, "the agent stays on the mesh");
    check(a->corridor.path().size() <= 3, "the corridor has been used up behind the agent");
    check(crowd.query().nearest({-50, 0, 0}, {1, 1, 1}).polygon == 0 && !crowd.requestMove(id, {-50, 0, 0}), "a target off the mesh is refused");
}

void headOn() {
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, floorGeometry(0, 0, 30, 30)).build();
    Crowd crowd(mesh);
    int a = crowd.addAgent({5, 0, 15}), b = crowd.addAgent({25, 0, 15});
    crowd.requestMove(a, {25, 0, 15});
    crowd.requestMove(b, {5, 0, 15});
    float closest = 100;
    for (int i = 0; i < 30 * 15; ++i) {
        crowd.update(kStep);
        closest = std::min(closest, flatGap(crowd.agent(a)->position, crowd.agent(b)->position));
    }
    check(closest > 1.1f, "two agents walking head on pass without touching, closest " + std::to_string(closest));
    check(flatGap(crowd.agent(a)->position, {25, 0, 15}) < 0.6f && flatGap(crowd.agent(b)->position, {5, 0, 15}) < 0.6f, "both reach their targets");
}

void many() {
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, floorGeometry(0, 0, 40, 40)).build();
    Crowd crowd(mesh);
    std::vector<int> ids;
    std::vector<Vec3> targets;
    for (int i = 0; i < 20; ++i) {
        float row = static_cast<float>(i % 5) * 2.5f + 14, col = static_cast<float>(i / 5) * 2.5f;
        ids.push_back(crowd.addAgent({3 + col, 0, row}));
        targets.push_back({29 + col, 0, row});
        ids.push_back(crowd.addAgent({29 + col, 0, row + 1.2f}));
        targets.push_back({3 + col, 0, row + 1.2f});
    }
    for (std::size_t i = 0; i < ids.size(); ++i) crowd.requestMove(ids[i], targets[i]);
    check(crowd.activeCount() == 40, "forty agents join the crowd");
    float closest = 100;
    for (int step = 0; step < 30 * 50; ++step) {
        crowd.update(kStep);
        for (std::size_t i = 0; i < ids.size(); ++i)
            for (std::size_t j = i + 1; j < ids.size(); ++j)
                closest = std::min(closest, flatGap(crowd.agent(ids[i])->position, crowd.agent(ids[j])->position));
    }
    int arrived = 0;
    for (std::size_t i = 0; i < ids.size(); ++i)
        if (flatGap(crowd.agent(ids[i])->position, targets[i]) < 1.0f) ++arrived;
    check(arrived == 40, "two crossing groups of twenty all reach their places, " + std::to_string(arrived) + " did");
    check(closest > 0.6f, "agents in a crowd never overlap deeply, closest " + std::to_string(closest));
}

void jumping() {
    Geometry g = floorGeometry(0, 0, 10, 10);
    Geometry b = floorGeometry(14, 0, 24, 10, -1);
    g.addMesh(b.vertices, b.triangles);
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, g).build();
    OffMeshLink jump;
    jump.start = {8.5f, 0, 5};
    jump.end = {15.5f, -1, 5};
    jump.bidirectional = false;
    mesh.addLink(jump);
    OffMeshLink door;
    door.start = {15.5f, -1, 8};
    door.end = {8.5f, 0, 8};
    door.bidirectional = false;
    door.kind = LinkKind::Door;
    door.flags = kFlagDoor;
    std::uint32_t doorId = mesh.addLink(door);
    Crowd crowd(mesh);
    int id = crowd.addAgent({2, 0, 5});
    crowd.requestMove(id, {20, -1, 5});
    bool flew = false;
    float highest = -10;
    for (int i = 0; i < 30 * 20; ++i) {
        crowd.update(kStep);
        const CrowdAgent *a = crowd.agent(id);
        if (a->state == AgentState::OffMesh) {
            flew = true;
            highest = std::max(highest, a->position.y);
        }
    }
    check(flew, "the agent takes the jump");
    check(highest > 0.3f, "a jump arcs above both floors, peak " + std::to_string(highest));
    check(flatGap(crowd.agent(id)->position, {20, -1, 5}) < 0.6f && crowd.agent(id)->state == AgentState::Walking, "the agent lands and walks on to its target");

    mesh.setLinkOpen(doorId, false);
    crowd.requestMove(id, {3, 0, 5});
    for (int i = 0; i < 30 * 10; ++i) crowd.update(kStep);
    check(crowd.agent(id)->position.x > 13, "with the door shut the agent stays on the far floor");
    mesh.setLinkOpen(doorId, true);
    for (int i = 0; i < 30 * 15; ++i) crowd.update(kStep);
    check(flatGap(crowd.agent(id)->position, {3, 0, 5}) < 0.6f, "once the door opens the agent goes through it to its target");
}

void velocity() {
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, floorGeometry(0, 0, 20, 20)).build();
    Crowd crowd(mesh);
    int id = crowd.addAgent({5, 0, 10});
    crowd.requestVelocity(id, {2, 0, 0});
    for (int i = 0; i < 60; ++i) crowd.update(kStep);
    float x = crowd.agent(id)->position.x;
    check(x > 8 && x < 9.2f, "a requested velocity moves the agent, x " + std::to_string(x));
    for (int i = 0; i < 300; ++i) crowd.update(kStep);
    check(crowd.agent(id)->position.x < 20 && onMesh(crowd, crowd.agent(id)->position), "an agent driven into the edge stays on the mesh");
    crowd.stop(id);
    crowd.setSteering(id, {0, 0, 1.5f});
    float z = crowd.agent(id)->position.z;
    for (int i = 0; i < 60; ++i) crowd.update(kStep);
    check(crowd.agent(id)->position.z > z + 2, "a steering velocity is added to the agent's own");
    Agent s = crowd.steeringAgent(id);
    check(near(s.position, crowd.agent(id)->position) && s.maxSpeed == crowd.agent(id)->params.maxSpeed, "steering behaviours see the agent as a point mass");
    check(crowd.removeAgent(id) && !crowd.agent(id) && crowd.activeCount() == 0, "an agent can be removed");
}

void rebuild() {
    BuildSettings s;
    s.tileSize = 10;
    NavMeshBuilder builder(s, floorGeometry(0, 0, 40, 10));
    NavMesh mesh = builder.build();
    Crowd crowd(mesh);
    int id = crowd.addAgent({2, 0, 5});
    crowd.requestMove(id, {38, 0, 5});
    for (int i = 0; i < 15; ++i) crowd.update(kStep);
    builder.addObstacle(Obstacle::box({20, 1, 3.5f}, {1, 1, 3.5f}));
    builder.update(mesh);
    bool inside = false;
    for (int i = 0; i < 30 * 20; ++i) {
        crowd.update(kStep);
        Vec3 p = crowd.agent(id)->position;
        if (p.x > 19 && p.x < 21 && p.z < 7) inside = true;
    }
    check(!inside, "an agent goes round an obstacle dropped in its way");
    check(flatGap(crowd.agent(id)->position, {38, 0, 5}) < 0.6f, "and still reaches its target");
}

void determinism() {
    auto run = [] {
        NavMesh mesh = NavMeshBuilder(BuildSettings{}, floorGeometry(0, 0, 30, 30)).build();
        Crowd crowd(mesh);
        std::vector<int> ids;
        for (int i = 0; i < 8; ++i) {
            ids.push_back(crowd.addAgent({3, 0, 3.0f + i * 3}));
            crowd.requestMove(ids.back(), {27, 0, 27.0f - i * 3});
        }
        for (int i = 0; i < 300; ++i) crowd.update(kStep);
        std::vector<Vec3> out;
        for (int id : ids) out.push_back(crowd.agent(id)->position);
        return out;
    };
    check(run() == run(), "a crowd moves the same way every run");
}

}

int main() {
    single();
    headOn();
    many();
    jumping();
    velocity();
    rebuild();
    determinism();
    return numen::testing::finish("numen.navigation.crowd");
}
