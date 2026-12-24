#include "../check.hpp"
#include "physics/physics.hpp"

#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

constexpr float g = 9.81f;

struct Figure {
    animation::Skeleton skeleton;
    std::vector<Vec3> model;
    animation::Pose rest() const {
        animation::Pose p;
        for (const animation::Joint &j : skeleton.joints) p.push_back(j.rest);
        return p;
    }
};

int findJoint(const animation::Skeleton &skeleton, const std::string &name) {
    for (std::size_t i = 0; i < skeleton.joints.size(); ++i)
        if (skeleton.joints[i].name == name) return int(i);
    return -1;
}

Figure human() {
    Figure f;
    auto add = [&](const std::string &name, const std::string &parent, Vec3 at) {
        animation::Joint j;
        j.name = name;
        j.parent = parent.empty() ? -1 : findJoint(f.skeleton, parent);
        Vec3 base = j.parent < 0 ? Vec3{} : f.model[std::size_t(j.parent)];
        j.rest.position = at - base;
        f.skeleton.joints.push_back(j);
        f.model.push_back(at);
    };
    add("pelvis", "", {0, 1.0f, 0});
    add("spine", "pelvis", {0, 1.2f, 0});
    add("chest", "spine", {0, 1.4f, 0});
    add("neck", "chest", {0, 1.6f, 0});
    add("head", "neck", {0, 1.68f, 0});
    add("crown", "head", {0, 1.9f, 0});
    for (float side : {1.0f, -1.0f}) {
        std::string s = side > 0 ? "l_" : "r_";
        add(s + "arm", "chest", {0.2f * side, 1.52f, 0});
        add(s + "forearm", s + "arm", {0.48f * side, 1.52f, 0});
        add(s + "hand", s + "forearm", {0.74f * side, 1.52f, 0});
        add(s + "fingers", s + "hand", {0.84f * side, 1.52f, 0});
        add(s + "thigh", "pelvis", {0.1f * side, 0.95f, 0});
        add(s + "shin", s + "thigh", {0.1f * side, 0.52f, 0});
        add(s + "foot", s + "shin", {0.1f * side, 0.1f, 0});
        add(s + "toes", s + "foot", {0.1f * side, 0.04f, 0.16f});
    }
    return f;
}

RagdollSettings humanSettings(float spans = 0.785398f) {
    RagdollSettings s;
    auto bone = [&](const std::string &joint, float radius, float swing1, float swing2, float twist) {
        RagdollBone b;
        b.joint = joint;
        b.radius = radius;
        b.swingSpan1 = std::max(swing1, spans);
        b.swingSpan2 = std::max(swing2, spans);
        b.twistLower = -twist;
        b.twistUpper = twist;
        s.bones.push_back(b);
    };
    bone("pelvis", 0.12f, 0.3f, 0.3f, 0.3f);
    bone("spine", 0.11f, 0.4f, 0.4f, 0.3f);
    bone("chest", 0.12f, 0.3f, 0.3f, 0.3f);
    bone("head", 0.1f, 0.6f, 0.6f, 0.8f);
    for (std::string side : {"l_", "r_"}) {
        bone(side + "arm", 0.05f, 1.2f, 1.2f, 0.8f);
        bone(side + "forearm", 0.04f, 1.3f, 0.2f, 0.6f);
        bone(side + "thigh", 0.07f, 1.0f, 0.6f, 0.4f);
        bone(side + "shin", 0.055f, 1.3f, 0.15f, 0.2f);
    }
    return s;
}

BodyId ground(World &world) {
    BodySettings s;
    s.shape = Shape::box({20, 0.5f, 20});
    s.type = BodyType::Static;
    s.position = {0, -0.5f, 0};
    return world.createBody(s);
}

float lowest(const World &world, const Ragdoll &doll) {
    float y = INFINITY;
    for (BodyId b : doll.bodies()) y = std::min(y, world.bounds(b).lower.y);
    return y;
}

float potential(const World &world, const Ragdoll &doll) {
    float e = 0;
    for (BodyId b : doll.bodies()) e += world.mass(b) * g * world.centreOfMass(b).y;
    return e;
}

void building() {
    Figure f = human();
    World world;
    Ragdoll doll(world, f.skeleton, f.rest(), humanSettings());
    check(doll.size() == 12, "a ragdoll gets one body per named bone");
    check(doll.joints().size() == 11, "and one joint per bone below the root");
    check(doll.mass() > 40 && doll.mass() < 100, "a human ragdoll of capsules weighs like a person: " + std::to_string(doll.mass()));
    check(doll.parent(std::size_t(doll.boneOf(findJoint(f.skeleton, "l_shin")))) == doll.boneOf(findJoint(f.skeleton, "l_thigh")), "a shin hangs from its thigh");
    check(doll.parent(std::size_t(doll.boneOf(findJoint(f.skeleton, "l_arm")))) == doll.boneOf(findJoint(f.skeleton, "chest")), "an arm hangs from the chest, past the joints without bones");
    check(doll.boneOf(findJoint(f.skeleton, "neck")) < 0, "a joint without a bone has no body");
    BodyId shin = doll.body(std::size_t(doll.boneOf(findJoint(f.skeleton, "l_shin"))));
    Vec3 axis = world.rotation(shin).rotate({0, 1, 0});
    check(std::fabs(axis.y) > 0.999f && near(world.position(shin), Vec3{0.1f, 0.31f, 0}, 1e-4f) && near(world.pose(shin).apply({0, -0.21f, 0}), Vec3{0.1f, 0.52f, 0}, 1e-4f), "a bone's capsule runs from its joint to its child");

    animation::Pose read;
    doll.read(read);
    animation::Pose rest = f.rest();
    bool same = read.size() == rest.size();
    for (std::size_t i = 0; same && i < rest.size(); ++i)
        same = near(read[i].position, rest[i].position, 1e-4f) && std::fabs(quatDot(read[i].rotation, rest[i].rotation)) > 0.99999f;
    check(same, "reading a ragdoll before it moves gives back the pose it was built from");

    RagdollSettings automatic;
    Ragdoll all(world, f.skeleton, f.rest(), automatic);
    check(all.size() == 17, "with no bones named, every joint with a child gets a body: " + std::to_string(all.size()));
}

void falling() {
    Figure f = human();
    World world;
    ground(world);
    RagdollSettings settings = humanSettings();
    settings.root.position = {0, 0.6f, 0};
    settings.root.rotation = Quat::axisAngle({1, 0, 0}, 0.25f);
    Ragdoll doll(world, f.skeleton, f.rest(), settings);
    doll.setVelocity({1, 0, 0.5f}, {0, 0.5f, 0});
    float start = doll.kineticEnergy() + potential(world, doll);
    float worstGain = 0, floor = INFINITY, gap = 0;
    std::vector<Vec3> inParent(doll.size());
    {
        std::vector<Transform> placed;
        doll.modelTransforms(placed);
        for (std::size_t i = 0; i < doll.size(); ++i)
            if (doll.parent(i) >= 0) inParent[i] = world.pose(doll.body(std::size_t(doll.parent(i)))).applyInverse(placed[std::size_t(doll.skeletonJoint(i))].position);
    }
    auto separation = [&] {
        std::vector<Transform> placed;
        doll.modelTransforms(placed);
        float worst = 0;
        for (std::size_t i = 0; i < doll.size(); ++i) {
            if (doll.parent(i) < 0) continue;
            Vec3 fromParent = world.pose(doll.body(std::size_t(doll.parent(i)))).apply(inParent[i]);
            worst = std::max(worst, length(fromParent - placed[std::size_t(doll.skeletonJoint(i))].position));
        }
        return worst;
    };
    for (int i = 0; i < 360; ++i) {
        world.step();
        float e = doll.kineticEnergy() + potential(world, doll);
        worstGain = std::max(worstGain, (e - start) / start);
        floor = std::min(floor, lowest(world, doll));
        if (i % 6 == 0) gap = std::max(gap, separation());
    }
    check(worstGain < 0.02f, "a falling ragdoll never gains energy: " + std::to_string(worstGain));
    check(floor > -0.02f, "no part of it sinks into the floor: " + std::to_string(floor));
    check(gap < 0.03f, "its joints stay together through the fall: " + std::to_string(gap));
    check(separation() < 0.01f, "and when it lies still: " + std::to_string(separation()));
    check(doll.kineticEnergy() < 0.5f, "it comes to rest: " + std::to_string(doll.kineticEnergy()));
    check(doll.centreOfMass().y < 0.35f, "lying on the floor: " + std::to_string(doll.centreOfMass().y));
    bool within = true;
    std::string report;
    for (std::size_t i = 0; i < doll.size(); ++i) {
        if (doll.parent(i) < 0) continue;
        const RagdollBone *spec = nullptr;
        for (const RagdollBone &b : settings.bones)
            if (findJoint(f.skeleton, b.joint) == doll.skeletonJoint(i)) spec = &b;
        float swing = world.coneSwingAngle(doll.joint(i)), twist = world.coneTwistAngle(doll.joint(i));
        float span = std::max(spec->swingSpan1, spec->swingSpan2);
        if (swing > span + 0.06f || twist < spec->twistLower - 0.06f || twist > spec->twistUpper + 0.06f) {
            within = false;
            report += " " + spec->joint;
        }
    }
    check(within, "every joint ends inside its limits:" + report);

    animation::Pose pose;
    doll.read(pose);
    std::vector<Transform> placed;
    doll.modelTransforms(placed);
    int shin = findJoint(f.skeleton, "l_shin");
    BodyId shinBody = doll.body(std::size_t(doll.boneOf(shin)));
    check(near(placed[std::size_t(shin)].position, world.pose(shinBody).apply({0, -0.21f, 0}), 1e-3f), "the skeleton follows the bodies");
    std::vector<int> chain;
    for (int j = shin; j >= 0; j = f.skeleton.joints[std::size_t(j)].parent) chain.insert(chain.begin(), j);
    Pose acc{settings.root.position, settings.root.rotation};
    for (int j : chain) acc = acc * Pose{pose[std::size_t(j)].position, pose[std::size_t(j)].rotation};
    check(near(acc.position, placed[std::size_t(shin)].position, 1e-3f), "and the local pose it reads composes back to the same place");
}

void driving() {
    Figure f = human();
    World world;
    world.settings().gravity = {};
    Ragdoll doll(world, f.skeleton, f.rest(), humanSettings(1.6f));
    animation::Pose target = f.rest();
    int elbow = findJoint(f.skeleton, "l_forearm");
    int knee = findJoint(f.skeleton, "r_shin");
    target[std::size_t(elbow)].rotation = Quat::axisAngle({0, 0, 1}, 1.0f);
    target[std::size_t(knee)].rotation = Quat::axisAngle({1, 0, 0}, 0.8f);
    doll.drive(target, 2, 1, 200);
    for (int i = 0; i < 300; ++i) world.step();
    animation::Pose now;
    doll.read(now);
    float elbowError = 2 * std::acos(std::min(1.0f, std::fabs(quatDot(now[std::size_t(elbow)].rotation, target[std::size_t(elbow)].rotation))));
    float kneeError = 2 * std::acos(std::min(1.0f, std::fabs(quatDot(now[std::size_t(knee)].rotation, target[std::size_t(knee)].rotation))));
    check(elbowError < 0.06f, "a driven ragdoll bends its elbow to the animation: " + std::to_string(elbowError));
    check(kneeError < 0.06f, "and its knee: " + std::to_string(kneeError));
    check(length(doll.linearMomentum()) < 1e-2f * doll.mass(), "the drive's torques are internal and leave the momentum at zero: " + std::to_string(length(doll.linearMomentum())));
    doll.relax();
    Vec3 before = doll.linearMomentum();
    for (int i = 0; i < 30; ++i) world.step();
    check(length(doll.linearMomentum() - before) < 1e-2f * doll.mass(), "a relaxed ragdoll floats on with its momentum");
}

void thrown() {
    Figure f = human();
    World world;
    ground(world);
    BodySettings wall;
    wall.shape = Shape::box({0.02f, 1.5f, 2});
    wall.type = BodyType::Static;
    wall.position = {2, 1.5f, 0};
    world.createBody(wall);
    RagdollSettings settings = humanSettings();
    settings.root.position = {0, 0.02f, 0};
    Ragdoll doll(world, f.skeleton, f.rest(), settings);
    doll.setVelocity({14, 1, 0}, {});
    float farthest = -INFINITY, gap = 0;
    std::vector<Vec3> inParent(doll.size());
    {
        std::vector<Transform> placed;
        doll.modelTransforms(placed);
        for (std::size_t i = 0; i < doll.size(); ++i)
            if (doll.parent(i) >= 0) inParent[i] = world.pose(doll.body(std::size_t(doll.parent(i)))).applyInverse(placed[std::size_t(doll.skeletonJoint(i))].position);
    }
    for (int i = 0; i < 120; ++i) {
        world.step();
        for (BodyId b : doll.bodies()) farthest = std::max(farthest, world.centreOfMass(b).x);
        std::vector<Transform> placed;
        doll.modelTransforms(placed);
        for (std::size_t k = 0; k < doll.size(); ++k) {
            if (doll.parent(k) < 0) continue;
            Vec3 fromParent = world.pose(doll.body(std::size_t(doll.parent(k)))).apply(inParent[k]);
            gap = std::max(gap, length(fromParent - placed[std::size_t(doll.skeletonJoint(k))].position));
        }
    }
    check(farthest < 2 - 0.02f, "a ragdoll thrown across a floor into a thin wall stays on its side: " + std::to_string(farthest));
    check(gap < 0.05f, "and stays in one piece: " + std::to_string(gap));
}

void determinism() {
    auto once = [] {
        Figure f = human();
        World world;
        ground(world);
        RagdollSettings settings = humanSettings();
        settings.root.position = {0, 0.4f, 0};
        settings.root.rotation = Quat::axisAngle({0, 0, 1}, 0.4f);
        Ragdoll doll(world, f.skeleton, f.rest(), settings);
        for (int i = 0; i < 120; ++i) world.step();
        std::vector<float> out;
        for (BodyId b : doll.bodies()) {
            Pose p = world.pose(b);
            out.insert(out.end(), {p.position.x, p.position.y, p.position.z, p.rotation.x, p.rotation.y, p.rotation.z, p.rotation.w});
        }
        return out;
    };
    check(once() == once(), "two identical ragdoll falls are bit for bit the same");
}

}

int main() {
    building();
    falling();
    driving();
    thrown();
    determinism();
    return numen::testing::finish("physics ragdoll");
}
