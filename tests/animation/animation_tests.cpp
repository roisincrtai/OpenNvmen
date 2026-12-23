#include "../check.hpp"
#include "animation/blend.hpp"
#include "animation/clip.hpp"
#include "animation/ik.hpp"
#include "animation/skeleton.hpp"
#include "animation/skinning.hpp"
#include "animation/state_machine.hpp"

#include <cmath>
#include <string>

using namespace numen;
using namespace numen::animation;
using numen::testing::check;

namespace {

bool nearQuat(Quat a, Quat b, float tolerance = 1e-5f) {
    return std::fabs(std::fabs(quatDot(a.normalized(), b.normalized())) - 1) <= tolerance;
}

Skeleton arm() {
    Skeleton s;
    s.joints.push_back({"shoulder", -1, {{0, 0, 0}, {}, {1, 1, 1}}, {}});
    s.joints.push_back({"elbow", 0, {{1, 0, 0}, {}, {1, 1, 1}}, {}});
    s.joints.push_back({"hand", 1, {{1, 0, 0}, {}, {1, 1, 1}}, {}});
    s.bindToRestPose();
    return s;
}

float cubic(float t) { return t * t * t - 2 * t * t + 3 * t + 1; }
float cubicSlope(float t) { return 3 * t * t - 4 * t + 3; }

void skeletons() {
    Skeleton s = arm();
    check(s.ordered() && s.find("elbow") == 1 && s.find("knee") == -1, "joints are found by name, parents first");
    check(s.isAncestor(0, 2) && !s.isAncestor(2, 0), "ancestors");
    std::vector<Mat4> model;
    Pose pose = s.restPose();
    pose[0].rotation = Quat::axisAngle({0, 0, 1}, kPi / 2);
    modelMatrices(s, pose, model);
    check(near(model[2].transformPoint({0, 0, 0}), Vec3{0, 2, 0}), "a quarter turn at the shoulder points the arm up");
    std::vector<Transform> transforms;
    modelTransforms(s, pose, transforms);
    check(near(transforms[1].position, Vec3{0, 1, 0}) && nearQuat(transforms[2].rotation, pose[0].rotation),
          "model transforms agree with model matrices");
    std::vector<Mat4> palette;
    skinningPalette(s, s.restPose(), palette);
    bool identity = true;
    for (const Mat4 &m : palette)
        for (int i = 0; i < 16; ++i)
            identity = identity && near(m.m[static_cast<std::size_t>(i)], Mat4::identity().m[static_cast<std::size_t>(i)]);
    check(identity, "in the bind pose every palette matrix is the identity");
    Transform t{{1, 2, 3}, Quat::axisAngle({1, 1, 0}, 0.7f), {2, 2, 2}};
    Transform round = t * inverseTransform(t);
    check(near(round.position, Vec3{}, 1e-5f) && nearQuat(round.rotation, Quat{}) && near(round.scale, Vec3{1, 1, 1}),
          "a transform times its inverse is the identity");
    check(nearQuat(quatFromTo({1, 0, 0}, {0, 1, 0}), Quat::axisAngle({0, 0, 1}, kPi / 2)), "from x to y");
    check(near(quatFromTo({1, 0, 0}, {-1, 0, 0}).rotate({1, 0, 0}), Vec3{-1, 0, 0}), "from x to minus x");
}

void keys() {
    Keys<Vec3> linear{Interpolation::Linear, {0, 1, 3}, {{0, 0, 0}, {2, 0, 0}, {2, 4, 0}}};
    check(near(sample(linear, 0.25f), Vec3{0.5f, 0, 0}), "linear inside the first segment");
    check(near(sample(linear, 2), Vec3{2, 2, 0}), "linear inside the second segment");
    check(near(sample(linear, -1), Vec3{0, 0, 0}) && near(sample(linear, 9), Vec3{2, 4, 0}), "clamped at both ends");
    Keys<Vec3> step{Interpolation::Step, {0, 1, 3}, linear.values};
    check(near(sample(step, 0.99f), Vec3{0, 0, 0}) && near(sample(step, 1), Vec3{2, 0, 0}), "step holds until the key");
    Keys<Vec3> spline{Interpolation::CubicSpline, {0, 1, 2.5f}, {}};
    for (float t : spline.times) {
        Vec3 slope{cubicSlope(t), 2 * cubicSlope(t), 0};
        Vec3 value{cubic(t), 2 * cubic(t), 5};
        spline.values.insert(spline.values.end(), {slope, value, slope});
    }
    bool exact = true;
    for (float t = 0; t <= 2.5f; t += 0.05f) {
        Vec3 v = sample(spline, t);
        exact = exact && near(v.x, cubic(t), 1e-4f) && near(v.y, 2 * cubic(t), 2e-4f) && near(v.z, 5);
    }
    check(exact, "a cubic spline with the curve's own tangents reproduces the cubic exactly");
    Keys<Quat> turn{Interpolation::Linear, {0, 1}, {Quat{}, Quat::axisAngle({0, 1, 0}, kPi / 2)}};
    check(nearQuat(sample(turn, 0.5f), Quat::axisAngle({0, 1, 0}, kPi / 4)), "rotation keys interpolate on the sphere");
    Keys<Quat> wide{Interpolation::Linear, {0, 2}, {Quat{}, Quat::axisAngle({0, 0, 1}, 3)}};
    check(nearQuat(sample(wide, 0.5f), Quat::axisAngle({0, 0, 1}, 0.75f)), "constant angular speed across a wide turn");
    Quat flipped = Quat::axisAngle({0, 0, 1}, 1);
    flipped = {-flipped.x, -flipped.y, -flipped.z, -flipped.w};
    Keys<Quat> shortWay{Interpolation::Linear, {0, 1}, {Quat{}, flipped}};
    check(nearQuat(sample(shortWay, 0.5f), Quat::axisAngle({0, 0, 1}, 0.5f)), "the shorter way round");
    Keys<Quat> splineTurn{Interpolation::CubicSpline, {0, 1}, {{0, 0, 0, 0}, Quat{}, {0, 0, 0, 0}, {0, 0, 0, 0},
                                                              Quat::axisAngle({1, 0, 0}, 1), {0, 0, 0, 0}}};
    Quat mid = sample(splineTurn, 0.5f);
    check(near(mid.x * mid.x + mid.y * mid.y + mid.z * mid.z + mid.w * mid.w, 1), "spline rotations are normalised");
    WeightKeys weights{Interpolation::Linear, 2, {0, 1}, {0, 1, 1, 0}};
    std::vector<float> w;
    sample(weights, 0.25f, w);
    check(w.size() == 2 && near(w[0], 0.25f) && near(w[1], 0.75f), "morph weights interpolate per target");
    WeightKeys splineWeights{Interpolation::CubicSpline, 1, {0, 2}, {0, cubic(0), cubicSlope(0), cubicSlope(2), cubic(2), 0}};
    sample(splineWeights, 1.2f, w);
    check(near(w[0], cubic(1.2f), 1e-4f), "cubic morph weights use the in and out tangents of each key");
}

Clip walkClip() {
    Clip c;
    c.name = "walk";
    JointTrack root;
    root.joint = 0;
    root.translation = {Interpolation::Linear, {0, 2}, {{0, 1, 0}, {0, 1, 4}}};
    root.rotation = {Interpolation::Linear, {0, 2}, {Quat{}, Quat::axisAngle({0, 1, 0}, kPi / 2)}};
    JointTrack elbow;
    elbow.joint = 1;
    elbow.rotation = {Interpolation::Linear, {0, 1, 2},
                      {Quat{}, Quat::axisAngle({0, 0, 1}, 1), Quat{}}};
    c.tracks = {root, elbow};
    c.events = {{0, "left"}, {1, "right"}, {1.9f, "late"}};
    c.fitDuration();
    return c;
}

void clips() {
    Clip c = walkClip();
    check(near(c.duration, 2), "duration fits the last key");
    check(near(clipTime(c, 2.5f, true), 0.5f) && near(clipTime(c, -0.5f, true), 1.5f) && clipTime(c, 3, false) == 2,
          "looping wraps time, a single play clamps it");
    Skeleton s = arm();
    Pose pose = s.restPose();
    sampleClip(c, 2.5f, true, pose);
    check(near(pose[0].position, Vec3{0, 1, 1}), "a looped sample reads the wrapped time");
    check(nearQuat(pose[1].rotation, Quat::axisAngle({0, 0, 1}, 0.5f)), "the elbow is half way to its key");
    check(near(pose[2].position, Vec3{1, 0, 0}), "an untracked joint keeps its pose");
    std::vector<const ClipEvent *> found;
    clipEvents(c, 1.8f, 2.6f, true, found);
    check(found.size() == 2 && found[0]->name == "late" && found[1]->name == "left", "events across a loop's end");
    found.clear();
    clipEvents(c, 0, 4, true, found);
    check(found.size() == 6, "two whole loops give every event twice");
    found.clear();
    clipEvents(c, 0.5f, 5, false, found);
    check(found.size() == 2 && found[0]->name == "right", "a single play stops at its end");
    found.clear();
    clipEvents(c, 1, 1, true, found);
    check(found.empty(), "no time, no events");
    RootMotion once = rootMotion(c, 0, 0.5f, 1.5f, false);
    check(near(once.translation, Vec3{0, 0, 2}) && nearQuat(once.rotation, Quat::axisAngle({0, 1, 0}, kPi / 4)),
          "root motion over half the clip");
    RootMotion laps = rootMotion(c, 0, 0.5f, 4.5f, true);
    check(near(laps.translation, Vec3{0, 0, 8}, 1e-4f), "two loops move twice the clip's distance");
    check(nearQuat(laps.rotation, Quat::axisAngle({0, 1, 0}, kPi)), "and turn twice its angle");
    RootMotion wrap = rootMotion(c, 0, 1.5f, 2.5f, true);
    check(near(wrap.translation, Vec3{0, 0, 2}, 1e-4f) && nearQuat(wrap.rotation, Quat::axisAngle({0, 1, 0}, kPi / 4)),
          "across the loop's end the motion continues instead of jumping back");
    stripRootMotion(c, 0, pose);
    check(near(pose[0].position, Vec3{0, 1, 0}), "stripping root motion pins the root to its start on the ground plane");
}

void blending() {
    Skeleton s = arm();
    Pose a = s.restPose(), b = s.restPose();
    b[0].position = {0, 2, 0};
    b[1].rotation = Quat::axisAngle({0, 0, 1}, 1);
    b[2].scale = {3, 3, 3};
    Pose out;
    blendPoses(a, b, 0.5f, out);
    check(near(out[0].position, Vec3{0, 1, 0}) && nearQuat(out[1].rotation, Quat::axisAngle({0, 0, 1}, 0.5f)) &&
              near(out[2].scale, Vec3{2, 2, 2}),
          "half way between two poses");
    BoneMask lowerArm = BoneMask::branch(s, 1);
    check(lowerArm.weights == std::vector<float>{0, 1, 1}, "a branch mask covers a joint and its descendants");
    blendPoses(a, b, 1, out, &lowerArm);
    check(near(out[0].position, Vec3{0, 0, 0}) && nearQuat(out[1].rotation, b[1].rotation),
          "a masked blend leaves joints outside the mask alone");
    Pose c = s.restPose();
    c[1].rotation = Quat::axisAngle({0, 0, 1}, -1);
    blendPoses({&a, &b, &c}, {1, 2, 1}, out);
    check(near(out[0].position, Vec3{0, 1, 0}) && near(out[2].scale, Vec3{2, 2, 2}), "weights are normalised");
    check(nearQuat(out[1].rotation, Quat::axisAngle({0, 0, 1}, 0.25f), 2e-3f),
          "weighted rotations average near the weighted angle");
    Pose reference = s.restPose();
    Pose leaning = s.restPose();
    leaning[0].rotation = Quat::axisAngle({1, 0, 0}, 0.3f);
    leaning[1].position = {1, 0.5f, 0};
    Pose delta;
    makeAdditive(leaning, reference, delta);
    Pose base = b;
    applyAdditive(base, delta, 1);
    check(nearQuat(base[0].rotation, Quat::axisAngle({1, 0, 0}, 0.3f)) && near(base[1].position, Vec3{1, 0.5f, 0}),
          "an additive layer adds its difference from the reference");
    check(nearQuat(base[1].rotation, b[1].rotation) && near(base[2].scale, b[2].scale), "and changes nothing else");
    Pose halfBase = b;
    applyAdditive(halfBase, delta, 0.5f);
    check(nearQuat(halfBase[0].rotation, Quat::axisAngle({1, 0, 0}, 0.15f)) && near(halfBase[1].position, Vec3{1, 0.25f, 0}),
          "a half-weighted layer adds half");
    BoneMask upper = BoneMask::uniform(3, 0);
    upper.weights[0] = 1;
    Pose masked = b;
    applyAdditive(masked, delta, 1, &upper);
    check(nearQuat(masked[0].rotation, Quat::axisAngle({1, 0, 0}, 0.3f)) && near(masked[1].position, b[1].position),
          "a masked layer touches only its joints");
}

float weightOf(const std::vector<MotionWeight> &w, std::size_t motion) {
    float total = 0;
    for (const MotionWeight &m : w)
        if (m.motion == motion) total += m.weight;
    return total;
}

void blendSpaces() {
    BlendSpace1D speed;
    speed.add(4, 2);
    speed.add(0, 0);
    speed.add(1.5f, 1);
    std::vector<MotionWeight> w;
    speed.weights(0.75f, w);
    check(near(weightOf(w, 0), 0.5f) && near(weightOf(w, 1), 0.5f), "1D: half way between idle and walk");
    speed.weights(3.375f, w);
    check(near(weightOf(w, 1), 0.25f) && near(weightOf(w, 2), 0.75f), "1D: three quarters of the way to run");
    speed.weights(-1, w);
    check(w.size() == 1 && weightOf(w, 0) == 1, "1D: below the first sample");
    speed.weights(9, w);
    check(w.size() == 1 && weightOf(w, 2) == 1, "1D: above the last sample");
    BlendSpace2D plane;
    plane.add({0, 0}, 0);
    plane.add({1, 0}, 1);
    plane.add({0, 1}, 2);
    plane.add({1, 1}, 3);
    plane.add({0.5f, 0.5f}, 4);
    for (std::size_t i = 0; i < 4; ++i) {
        Vec2 p{static_cast<float>(i % 2), static_cast<float>(i / 2)};
        plane.weights(p, w);
        check(w.size() == 1 && near(weightOf(w, i), 1), "2D: a sample point gives only its own motion");
    }
    plane.weights({0.5f, 0.5f}, w);
    check(near(weightOf(w, 4), 1), "2D: the centre sample");
    BlendSpace2D square;
    square.add({0, 0}, 0);
    square.add({1, 0}, 1);
    square.add({0, 1}, 2);
    square.add({1, 1}, 3);
    square.weights({0.5f, 0}, w);
    check(w.size() == 2 && near(weightOf(w, 0), 0.5f) && near(weightOf(w, 1), 0.5f), "2D: half way along an edge");
    square.weights({0.5f, 0.5f}, w);
    check(w.size() == 4 && near(weightOf(w, 0), 0.25f) && near(weightOf(w, 3), 0.25f), "2D: the middle of a square");
    plane.weights({0.5f, 0}, w);
    check(near(weightOf(w, 0), weightOf(w, 1)) && weightOf(w, 2) == 0 && weightOf(w, 4) > 0,
          "2D: an inner sample shares an edge it is near");
    bool sums = true;
    bool positive = true;
    for (float x = -0.5f; x <= 1.5f; x += 0.125f) {
        for (float y = -0.5f; y <= 1.5f; y += 0.125f) {
            plane.weights({x, y}, w);
            float total = 0;
            for (const MotionWeight &m : w) {
                total += m.weight;
                positive = positive && m.weight > 0;
            }
            sums = sums && near(total, 1);
        }
    }
    check(sums && positive, "2D: weights are positive and sum to one everywhere, inside and out");
    plane.weights({0.25f, 0.25f}, w);
    check(weightOf(w, 0) > 0 && weightOf(w, 4) > 0 && weightOf(w, 3) < weightOf(w, 0),
          "2D: between two samples both contribute and a far one less");
}

Clip still(int joint, Vec3 position, float duration) {
    Clip c;
    JointTrack t;
    t.joint = joint;
    t.translation = {Interpolation::Linear, {0, duration}, {position, position}};
    c.tracks = {t};
    c.duration = duration;
    return c;
}

void stateMachines() {
    Skeleton s = arm();
    StateMachine m;
    std::size_t idleClip = m.addClip(still(2, {1, 0, 0}, 1));
    std::size_t walkIndex = m.addClip(still(2, {2, 0, 0}, 1));
    Clip runClip = still(2, {4, 0, 0}, 0.5f);
    runClip.events = {{0.25f, "step"}};
    std::size_t run = m.addClip(runClip);
    Clip jumpClip = still(2, {0, 3, 0}, 0.5f);
    jumpClip.events = {{0.5f, "land"}};
    std::size_t jump = m.addClip(jumpClip);
    BlendSpace1D locomotion;
    locomotion.add(1, walkIndex);
    locomotion.add(3, run);
    int idle = m.addState({"idle", Motion::single(idleClip), 1, true});
    int move = m.addState({"move", Motion::blend1D(locomotion, "speed"), 1, true});
    int air = m.addState({"jump", Motion::single(jump), 1, false});
    m.addTransition({idle, move, {{"speed", Condition::Test::Greater, 0.5f}}, -1, 0.25f});
    m.addTransition({move, idle, {{"speed", Condition::Test::Less, 0.5f}}, -1, 0.25f});
    m.addTransition({Transition::kAnyState, air, {{"jump", Condition::Test::Trigger}}, -1, 0});
    m.addTransition({air, idle, {}, 1, 0.1f});
    m.start(idle);
    Pose pose;
    m.update(0.1f);
    m.evaluate(s, pose);
    check(m.current() == idle && near(pose[2].position, Vec3{1, 0, 0}), "the machine starts in idle");
    m.setFloat("speed", 2);
    m.update(0.1f);
    check(m.next() == move && near(m.fade(), 0), "a condition starts a cross-fade");
    m.update(0.125f);
    m.evaluate(s, pose);
    check(near(m.fade(), 0.5f) && near(pose[2].position, Vec3{2, 0, 0}),
          "half way through the fade: idle at 1 and move at 3 blend to 2");
    check(near(m.duration(move), 0.75f), "a blend space's length is the weighted length of its clips");
    m.update(0.125f);
    check(m.current() == move && m.next() == -1, "the fade ends in the new state");
    m.evaluate(s, pose);
    check(near(pose[2].position, Vec3{3, 0, 0}), "speed 2 is half walk, half run");
    m.takeEvents();
    m.setFloat("speed", 2.5f);
    m.update(0.3f);
    std::vector<MachineEvent> events = m.takeEvents();
    check(events.size() == 1 && events[0].kind == MachineEvent::Kind::Clip && events[0].name == "step",
          "the dominant clip's events fire as the state plays");
    m.setTrigger("jump");
    m.update(0.01f);
    check(m.current() == air && m.next() == -1, "a trigger with no fade switches at once");
    m.update(0.01f);
    check(m.current() == air, "the trigger is used once");
    m.update(0.6f);
    m.evaluate(s, pose);
    events = m.takeEvents();
    bool landed = false;
    for (const MachineEvent &e : events) landed = landed || (e.kind == MachineEvent::Kind::Clip && e.name == "land");
    check(landed, "an event at the very end of a single play fires");
    check(m.next() == idle, "an exit time of 1 leaves the jump when it ends");
    check(near(m.normalizedTime(), 1), "a single play holds at its end");
    m.update(0.1f);
    check(m.current() == idle, "and returns to idle");
    events = m.takeEvents();
    check(!events.empty() && events.back().kind == MachineEvent::Kind::Exited && events.back().state == air,
          "leaving a state is an event");
    StateMachine walker;
    Clip forward = walkClip();
    std::size_t f = walker.addClip(forward);
    walker.addState({"walk", Motion::single(f), 1, true});
    walker.setRootMotion(0);
    walker.start(0);
    for (int i = 0; i < 10; ++i) walker.update(0.3f);
    RootMotion travelled = walker.takeRootMotion();
    check(near(travelled.translation, Vec3{0, 0, 6}, 1e-3f), "root motion adds up over many updates and loops");
    Pose walking;
    walker.evaluate(s, walking);
    check(near(walking[0].position, Vec3{0, 1, 0}), "with root motion on, the pose's root stays at its start");
    check(near(walker.takeRootMotion().translation, Vec3{}), "taking root motion resets it");
}

void twoBone() {
    Skeleton s = arm();
    Pose pose = s.restPose();
    std::vector<Transform> model;
    Vec3 target{1, 1, 0};
    bool reached = solveTwoBone(s, pose, 0, 1, 2, target);
    modelTransforms(s, pose, model);
    check(reached && near(model[2].position, target, 1e-4f), "the hand reaches a reachable target");
    check(near(length(model[1].position - model[0].position), 1) && near(length(model[2].position - model[1].position), 1),
          "bone lengths are kept");
    pose = s.restPose();
    target = {1.2f, 0.3f, 0.9f};
    TwoBoneSettings pole;
    pole.usePole = true;
    pole.pole = {0, -5, 0};
    solveTwoBone(s, pose, 0, 1, 2, target, pole);
    modelTransforms(s, pose, model);
    Vec3 normal = normalize(cross(target, pole.pole));
    check(near(model[2].position, target, 1e-4f), "with a pole the hand still reaches");
    check(std::fabs(dot(model[1].position, normal)) < 1e-4f && model[1].position.y < 0,
          "the elbow bends in the plane of the target and the pole, towards the pole");
    pose = s.restPose();
    reached = solveTwoBone(s, pose, 0, 1, 2, {0, 0, 5});
    modelTransforms(s, pose, model);
    check(!reached && near(model[2].position, Vec3{0, 0, 2}, 1e-3f), "an unreachable target gets a straight arm towards it");
    Skeleton tilted = arm();
    tilted.joints.insert(tilted.joints.begin(), {"body", -1, {{5, 0, 0}, Quat::axisAngle({0, 1, 0}, 0.8f), {1, 1, 1}}, {}});
    for (std::size_t i = 1; i < tilted.joints.size(); ++i) tilted.joints[i].parent += 1;
    tilted.joints[1].rest.rotation = Quat::axisAngle({0, 0, 1}, 0.4f);
    tilted.joints[2].rest.rotation = Quat::axisAngle({0, 0, 1}, 0.6f);
    pose = tilted.restPose();
    modelTransforms(tilted, pose, model);
    target = model[1].position + Vec3{0.3f, 1.2f, -0.4f};
    reached = solveTwoBone(tilted, pose, 1, 2, 3, target);
    modelTransforms(tilted, pose, model);
    check(reached && near(model[3].position, target, 1e-4f), "a rotated parent and bent rest pose still reach");
    pose = s.restPose();
    TwoBoneSettings half;
    half.weight = 0;
    solveTwoBone(s, pose, 0, 1, 2, {1, 1, 0}, half);
    modelTransforms(s, pose, model);
    check(near(model[2].position, Vec3{2, 0, 0}), "a weight of zero changes nothing");
}

void fabrikChains() {
    std::vector<Vec3> points{{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {3, 0, 0}};
    FabrikResult r = fabrik(points, {1, 2, 0.5f});
    check(r.reached && length(points.back() - Vec3{1, 2, 0.5f}) <= 1e-4f, "FABRIK reaches a reachable target");
    bool kept = true;
    for (std::size_t i = 0; i + 1 < points.size(); ++i) kept = kept && near(length(points[i + 1] - points[i]), 1, 1e-4f);
    check(kept && points[0] == Vec3{}, "segment lengths and the root are kept");
    check(r.iterations > 0 && r.iterations < 32, "within the iteration limit");
    points = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}};
    r = fabrik(points, {0, 10, 0});
    check(!r.reached && near(points[2], Vec3{0, 2, 0}) && near(r.error, 8), "an unreachable target gets a straight chain");
    Skeleton tail;
    for (int i = 0; i < 5; ++i)
        tail.joints.push_back({"t" + std::to_string(i), i - 1, {{i == 0 ? 0.0f : 0.5f, 0, 0}, {}, {1, 1, 1}}, {}});
    Pose pose = tail.restPose();
    Vec3 target{0.5f, 1.2f, 0.3f};
    r = solveFabrik(tail, pose, {0, 1, 2, 3, 4}, target, {64, 1e-5f});
    std::vector<Transform> model;
    modelTransforms(tail, pose, model);
    check(r.reached && near(model[4].position, target, 1e-3f), "the skeleton's chain ends at the target");
    check(near(length(model[2].position - model[1].position), 0.5f), "and keeps its bones");
}

void skinning() {
    Skeleton s = arm();
    Pose pose = s.restPose();
    pose[1].rotation = Quat::axisAngle({0, 0, 1}, kPi / 2);
    std::vector<Mat4> palette;
    skinningPalette(s, pose, palette);
    check(near(skinPosition(palette, {1.5f, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0}), Vec3{1, 0.5f, 0}),
          "a vertex on the forearm turns with the elbow");
    check(near(skinPosition(palette, {0.5f, 0, 0}, {0, 0, 0, 0}, {1, 0, 0, 0}), Vec3{0.5f, 0, 0}),
          "a vertex on the upper arm stays");
    check(near(skinPosition(palette, {1.5f, 0, 0}, {0, 1, 0, 0}, {0.5f, 0.5f, 0, 0}), Vec3{1.25f, 0.25f, 0}),
          "a vertex shared half and half lies between both");
    std::vector<float> rows;
    packPalette(palette, rows);
    check(rows.size() == 36 && near(rows[12 + 3], 1) && near(rows[12 + 7], -1) && near(rows[12 + 1], -1),
          "the GPU palette is three rows of four per joint");
    Pose stretched = s.restPose();
    stretched[0].scale = {2, 1, 1};
    std::vector<Mat4> p2, normals;
    skinningPalette(s, stretched, p2);
    normalPalette(p2, normals);
    check(near(skinNormal(normals, normalize(Vec3{1, 1, 0}), {0, 0, 0, 0}, {1, 0, 0, 0}), normalize(Vec3{0.5f, 1, 0})),
          "normals use the inverse transpose under non-uniform scale");
    std::vector<Vec4> weights{{2, 2, 0, 0}, {0, 0, 0, 0}};
    normalizeWeights(weights);
    check(weights[0] == Vec4{0.5f, 0.5f, 0, 0} && weights[1] == Vec4{1, 0, 0, 0}, "weights are normalised");
    std::vector<Vec3> base{{0, 0, 0}, {1, 0, 0}};
    std::vector<MorphTarget> targets{{{{0, 1, 0}, {0, 2, 0}}, {}}, {{{1, 0, 0}, {0, 0, 1}}, {}}};
    std::vector<Vec3> morphed;
    applyMorphTargets(base, targets, {0.5f, 2}, false, morphed);
    check(near(morphed[0], Vec3{2, 0.5f, 0}) && near(morphed[1], Vec3{1, 1, 2}), "morph targets add their weighted offsets");
    std::vector<float> mixed;
    blendMorphWeights({1, 0}, {0, 1, 1}, 0.25f, mixed);
    check(mixed.size() == 3 && near(mixed[0], 0.75f) && near(mixed[2], 0.25f), "morph weights blend, filling with zero");
}

}

int main() {
    skeletons();
    keys();
    clips();
    blending();
    blendSpaces();
    stateMachines();
    twoBone();
    fabrikChains();
    skinning();
    return numen::testing::finish("animation");
}
