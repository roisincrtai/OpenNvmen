#include "hiker.hpp"

#include "animation/blend.hpp"
#include "animation/clip.hpp"
#include "animation/ik.hpp"

#include <algorithm>
#include <cmath>

namespace saltmere {

namespace anim = numen::animation;

namespace {

constexpr float kDegree = numen::kPi / 180;

Quat pitch(float degrees) { return Quat::axisAngle(Vec3{1, 0, 0}, degrees * kDegree); }
Quat roll(float degrees) { return Quat::axisAngle(Vec3{0, 0, 1}, degrees * kDegree); }
Quat yaw(float degrees) { return Quat::axisAngle(Vec3{0, 1, 0}, degrees * kDegree); }

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

using Sampler = std::function<void(float phase, std::array<Quat, JointCount> &rotation, Vec3 &pelvis)>;

anim::Clip makeClip(const std::string &name, float duration, int samples, const Sampler &sampler,
                    const std::vector<std::pair<float, std::string>> &events) {
    anim::Clip clip;
    clip.name = name;
    clip.duration = duration;
    clip.tracks.resize(JointCount);
    for (int j = 0; j < JointCount; ++j) clip.tracks[std::size_t(j)].joint = j;
    for (int k = 0; k <= samples; ++k) {
        float phase = float(k) / float(samples);
        std::array<Quat, JointCount> rotation;
        rotation.fill(Quat{});
        Vec3 pelvis{0, 0.98f, 0};
        sampler(phase, rotation, pelvis);
        for (int j = 0; j < JointCount; ++j) {
            auto &track = clip.tracks[std::size_t(j)];
            track.rotation.times.push_back(phase * duration);
            track.rotation.values.push_back(rotation[std::size_t(j)].normalized());
        }
        clip.tracks[Pelvis].translation.times.push_back(phase * duration);
        clip.tracks[Pelvis].translation.values.push_back(pelvis);
    }
    for (const auto &[at, label] : events) clip.events.push_back({at * duration, label});
    return clip;
}

struct Part {
    Vec3 a, b;
    Vec2 ra, rb;
    float bulge = 0;
    Vec3 colour;
    float roughness = 0.8f;
    int joint = 0;
    int parent = -1;
    int child = -1;
};

struct Blob {
    Vec3 centre;
    Vec3 radii;
    Vec3 colour;
    float roughness = 0.8f;
    int joint = 0;
    int second = -1;
    float split = 1e9f;
    int shape = 0;
};

float bump(Vec3 u, Vec3 c, Vec3 width) {
    Vec3 d = u - normalize(c);
    float q = d.x * d.x / (width.x * width.x) + d.y * d.y / (width.y * width.y) + d.z * d.z / (width.z * width.z);
    return std::exp(-q);
}

struct Sculpt {
    float lift = 0;
    Vec3 colour;
    float roughness = 0.55f;
};

const Vec3 kHair{0.07f, 0.045f, 0.03f};

Sculpt head(Vec3 u, Vec3 skin) {
    Sculpt s;
    float d = 0;
    d += 0.017f * bump(u, Vec3{0, -0.12f, 1}, Vec3{0.09f, 0.2f, 0.3f});
    d += 0.011f * bump(u, Vec3{0, -0.32f, 0.95f}, Vec3{0.1f, 0.1f, 0.3f});
    for (float x : {-1.0f, 1.0f}) {
        d += 0.006f * bump(u, Vec3{0.35f * x, 0.24f, 0.91f}, Vec3{0.22f, 0.07f, 0.3f});
        d -= 0.009f * bump(u, Vec3{0.34f * x, 0.08f, 0.93f}, Vec3{0.12f, 0.08f, 0.3f});
        d += 0.004f * bump(u, Vec3{0.34f * x, 0.07f, 0.94f}, Vec3{0.05f, 0.04f, 0.3f});
        d += 0.006f * bump(u, Vec3{0.62f * x, -0.08f, 0.78f}, Vec3{0.2f, 0.12f, 0.3f});
        d -= 0.012f * bump(u, Vec3{0.8f * x, -0.62f, 0.2f}, Vec3{0.3f, 0.3f, 0.4f});
        d += 0.013f * bump(u, Vec3{0.99f * x, 0.0f, -0.08f}, Vec3{0.06f, 0.16f, 0.12f});
        d -= 0.003f * bump(u, Vec3{0.24f * x, -0.27f, 0.93f}, Vec3{0.05f, 0.06f, 0.3f});
    }
    d += 0.004f * bump(u, Vec3{0, -0.53f, 0.84f}, Vec3{0.16f, 0.045f, 0.3f});
    d -= 0.002f * bump(u, Vec3{0, -0.58f, 0.81f}, Vec3{0.14f, 0.012f, 0.3f});
    d += 0.008f * bump(u, Vec3{0, -0.82f, 0.55f}, Vec3{0.18f, 0.16f, 0.3f});
    d += 0.006f * bump(u, Vec3{0, 0.3f, -0.9f}, Vec3{0.5f, 0.4f, 0.4f});
    d -= 0.02f * bump(u, Vec3{0, -1, 0}, Vec3{0.45f, 0.4f, 0.45f});
    s.colour = skin;
    float flush = bump(u, Vec3{0.55f, -0.18f, 0.82f}, Vec3{0.2f, 0.14f, 0.3f}) + bump(u, Vec3{-0.55f, -0.18f, 0.82f}, Vec3{0.2f, 0.14f, 0.3f}) +
                  0.7f * bump(u, Vec3{0, -0.3f, 0.95f}, Vec3{0.08f, 0.08f, 0.3f});
    s.colour = s.colour * (1 - 0.25f * flush) + Vec3{0.62f, 0.3f, 0.24f} * (0.25f * flush);
    float lips = bump(u, Vec3{0, -0.555f, 0.83f}, Vec3{0.13f, 0.04f, 0.3f});
    s.colour = s.colour * (1 - 0.6f * lips) + Vec3{0.42f, 0.17f, 0.15f} * (0.6f * lips);
    float stubble = smooth(-0.35f, -0.65f, u.y) * smooth(0.0f, 0.5f, u.z) * (1 - lips);
    s.colour = s.colour * (1 - 0.3f * stubble) + Vec3{0.2f, 0.13f, 0.1f} * (0.3f * stubble);
    for (float x : {-1.0f, 1.0f}) {
        float white = bump(u, Vec3{0.34f * x, 0.07f, 0.94f}, Vec3{0.075f, 0.03f, 0.3f});
        float iris = bump(u, Vec3{0.34f * x, 0.07f, 0.94f}, Vec3{0.028f, 0.028f, 0.3f});
        s.colour = s.colour * (1 - white) + Vec3{0.62f, 0.58f, 0.54f} * white;
        s.colour = s.colour * (1 - iris) + Vec3{0.05f, 0.035f, 0.025f} * iris;
        if (iris > 0.5f) s.roughness = 0.15f;
        float brow = bump(u, Vec3{0.35f * x, 0.27f, 0.9f}, Vec3{0.17f, 0.03f, 0.3f});
        s.colour = s.colour * (1 - 0.85f * brow) + kHair * (0.85f * brow);
    }
    float sideways = std::sqrt(u.x * u.x + u.z * u.z);
    float hair = smooth(-0.05f, 0.1f, u.y) * smooth(0.35f, 0.05f, u.z) * smooth(0.2f, 0.5f, sideways);
    hair = std::max(hair, smooth(0.55f, 0.7f, u.y));
    if (hair > 0.01f) {
        float theta = std::atan2(u.z, u.x);
        float strand = 0.5f + 0.5f * std::sin(theta * 70 + u.y * 9) * std::sin(theta * 23 - u.y * 4);
        Vec3 c = kHair * (0.75f + 0.5f * strand);
        s.colour = s.colour * (1 - hair) + c * hair;
        s.roughness = s.roughness * (1 - hair) + 0.42f * hair;
        d += 0.006f * hair;
    }
    s.lift = d;
    return s;
}

const Vec3 kSole{0.03f, 0.028f, 0.027f};
const Vec3 kLace{0.42f, 0.34f, 0.22f};

Sculpt bootFoot(Vec3 u, Vec3 &p, const Blob &blob) {
    Sculpt s;
    s.colour = blob.colour;
    s.roughness = blob.roughness;
    float floor = blob.centre.y - blob.radii.y * 0.62f;
    float sole = smooth(-0.3f, -0.45f, u.y);
    if (p.y < floor) p.y = floor;
    float theta = std::atan2(u.z, u.x);
    if (sole > 0.5f) {
        s.colour = kSole;
        s.roughness = 0.88f;
        s.lift = 0.003f * smooth(0.4f, 0.6f, std::fabs(std::sin(theta * 13)));
    }
    float rand = smooth(0.55f, 0.75f, u.z) * smooth(0.0f, -0.3f, u.y) * (1 - sole);
    s.colour = s.colour * (1 - rand) + kSole * 1.4f * rand;
    float laces = smooth(0.35f, 0.55f, u.y) * smooth(0.25f, 0.5f, u.z) * smooth(0.25f, 0.1f, std::fabs(u.x));
    if (laces > 0.01f) {
        float band = smooth(0.2f, 0.6f, std::fabs(std::sin((p.z - blob.centre.z) * 140)));
        s.colour = s.colour * (1 - laces * band) + kLace * (laces * band);
        s.lift += 0.002f * laces;
    }
    return s;
}

}

Hiker::Hiker() {
    buildSkeleton();
    buildClips();
    buildSkin();
    pose_ = skeleton_.restPose();
    numen::Transform place;
    anim::modelTransforms(skeleton_, pose_, model_);
    world_ = model_;
    skin(place);
}

void Hiker::buildSkeleton() {
    struct Spec {
        const char *name;
        int parent;
        Vec3 offset;
    };
    const Spec specs[JointCount] = {
        {"pelvis", -1, {0, 0.98f, 0}},       {"spine", Pelvis, {0, 0.10f, 0}},     {"chest", Spine, {0, 0.24f, 0}},
        {"neck", Chest, {0, 0.22f, 0}},      {"head", Neck, {0, 0.10f, 0}},        {"shoulder.l", Chest, {0.19f, 0.16f, 0}},
        {"elbow.l", ShoulderL, {0, -0.29f, 0}}, {"wrist.l", ElbowL, {0, -0.26f, 0}}, {"shoulder.r", Chest, {-0.19f, 0.16f, 0}},
        {"elbow.r", ShoulderR, {0, -0.29f, 0}}, {"wrist.r", ElbowR, {0, -0.26f, 0}}, {"hip.l", Pelvis, {0.095f, -0.06f, 0}},
        {"knee.l", HipL, {0, -0.43f, 0}},    {"ankle.l", KneeL, {0, -0.42f, 0}},  {"toe.l", AnkleL, {0, -0.06f, 0.15f}},
        {"hip.r", Pelvis, {-0.095f, -0.06f, 0}}, {"knee.r", HipR, {0, -0.43f, 0}}, {"ankle.r", KneeR, {0, -0.42f, 0}},
        {"toe.r", AnkleR, {0, -0.06f, 0.15f}},
    };
    for (const Spec &s : specs) {
        anim::Joint joint;
        joint.name = s.name;
        joint.parent = s.parent;
        joint.rest.position = s.offset;
        skeleton_.joints.push_back(joint);
    }
    skeleton_.bindToRestPose();
}

void Hiker::buildClips() {
    auto legs = [](float phase, float stride, float lift, float stance, float bias, std::array<Quat, JointCount> &r) {
        for (int side = 0; side < 2; ++side) {
            float p = 2 * numen::kPi * (phase + (side == 0 ? 0.0f : 0.5f));
            float s = std::sin(p), c = std::cos(p);
            float thigh = stride * s + bias;
            float knee = stance + lift * std::pow(std::max(0.0f, c), 1.3f) + stance * 1.5f * std::max(0.0f, s) * std::max(0.0f, -c);
            float push = 16 * std::max(0.0f, -s) * std::max(0.0f, -c);
            r[std::size_t(side == 0 ? HipL : HipR)] = pitch(-thigh);
            r[std::size_t(side == 0 ? KneeL : KneeR)] = pitch(knee);
            r[std::size_t(side == 0 ? AnkleL : AnkleR)] = pitch(thigh - knee + push);
        }
    };
    auto arms = [](float phase, float swing, float out, float elbow, std::array<Quat, JointCount> &r) {
        float s = std::sin(2 * numen::kPi * phase);
        float left = -swing * s, right = swing * s;
        r[ShoulderL] = roll(out) * pitch(-left);
        r[ShoulderR] = roll(-out) * pitch(-right);
        r[ElbowL] = pitch(-(elbow + 0.5f * elbow * std::max(0.0f, left / std::max(swing, 1.0f))));
        r[ElbowR] = pitch(-(elbow + 0.5f * elbow * std::max(0.0f, right / std::max(swing, 1.0f))));
    };
    std::vector<std::pair<float, std::string>> steps = {{0.25f, "step.l"}, {0.75f, "step.r"}};

    anim::Clip idle = makeClip("idle", 2.0f, 16, [&](float phase, std::array<Quat, JointCount> &r, Vec3 &pelvis) {
        float breath = std::sin(2 * numen::kPi * phase);
        pelvis.y = 0.975f + 0.003f * breath;
        r[Pelvis] = roll(0.8f * std::sin(numen::kPi * 2 * phase + 0.4f));
        r[Chest] = pitch(-1.2f * breath);
        r[Head] = pitch(2 + 1.5f * std::sin(2 * numen::kPi * phase + 1));
        r[ShoulderL] = roll(5 + 0.6f * breath);
        r[ShoulderR] = roll(-5 - 0.6f * breath);
        r[ElbowL] = pitch(-9);
        r[ElbowR] = pitch(-9);
        r[HipL] = pitch(-2);
        r[HipR] = pitch(-2);
        r[KneeL] = pitch(4);
        r[KneeR] = pitch(4);
        r[AnkleL] = pitch(-2);
        r[AnkleR] = pitch(-2);
    }, {});
    anim::Clip walk = makeClip("walk", 1.0f, 24, [&](float phase, std::array<Quat, JointCount> &r, Vec3 &pelvis) {
        float s = std::sin(2 * numen::kPi * phase);
        pelvis.y = 0.975f - 0.022f * std::cos(4 * numen::kPi * (phase - 0.25f));
        r[Pelvis] = yaw(-5 * s);
        r[Spine] = yaw(3 * s) * pitch(2);
        r[Chest] = yaw(3 * s);
        r[Head] = yaw(-1 * s) * pitch(2);
        legs(phase, 22, 52, 6, 0, r);
        arms(phase, 18, 6, 12, r);
    }, steps);
    anim::Clip run = makeClip("run", 0.7f, 24, [&](float phase, std::array<Quat, JointCount> &r, Vec3 &pelvis) {
        float s = std::sin(2 * numen::kPi * phase);
        pelvis.y = 0.95f - 0.035f * std::cos(4 * numen::kPi * (phase - 0.3f));
        r[Pelvis] = yaw(-7 * s) * pitch(4);
        r[Spine] = yaw(5 * s) * pitch(6);
        r[Chest] = yaw(4 * s) * pitch(3);
        r[Head] = pitch(-6);
        legs(phase, 36, 92, 18, 6, r);
        arms(phase, 32, 9, 80, r);
    }, steps);
    anim::Clip air = makeClip("air", 1.0f, 8, [&](float phase, std::array<Quat, JointCount> &r, Vec3 &pelvis) {
        float wave = std::sin(2 * numen::kPi * phase);
        pelvis.y = 0.98f;
        r[Spine] = pitch(5);
        r[HipL] = pitch(-32);
        r[HipR] = pitch(-8);
        r[KneeL] = pitch(62);
        r[KneeR] = pitch(38);
        r[AnkleL] = pitch(-10);
        r[AnkleR] = pitch(-14);
        r[ShoulderL] = roll(28 + 3 * wave) * pitch(-12);
        r[ShoulderR] = roll(-28 - 3 * wave) * pitch(10);
        r[ElbowL] = pitch(-30);
        r[ElbowR] = pitch(-30);
    }, {});

    std::size_t idleClip = machine_.addClip(idle);
    std::size_t walkClip = machine_.addClip(walk);
    std::size_t runClip = machine_.addClip(run);
    std::size_t airClip = machine_.addClip(air);
    anim::BlendSpace1D space;
    space.add(0, idleClip);
    space.add(1.45f, walkClip);
    space.add(4.6f, runClip);
    int move = machine_.addState({"move", anim::Motion::blend1D(space, "speed"), 1, true});
    int jump = machine_.addState({"air", anim::Motion::single(airClip), 1, true});
    anim::Transition lift;
    lift.from = move;
    lift.to = jump;
    lift.conditions.push_back({"grounded", anim::Condition::Test::False, 0});
    lift.duration = 0.15f;
    machine_.addTransition(lift);
    anim::Transition land;
    land.from = jump;
    land.to = move;
    land.conditions.push_back({"grounded", anim::Condition::Test::True, 0});
    land.duration = 0.12f;
    machine_.addTransition(land);
    machine_.setFloat("speed", 0);
    machine_.setBool("grounded", true);
    machine_.start(move);
}

void Hiker::buildSkin() {
    const Vec3 jacket{0.30f, 0.045f, 0.035f}, trousers{0.055f, 0.06f, 0.068f}, boot{0.085f, 0.055f, 0.035f};
    const Vec3 skinTone{0.55f, 0.36f, 0.27f}, hat{0.11f, 0.13f, 0.17f}, pack{0.07f, 0.11f, 0.075f}, roll{0.24f, 0.19f, 0.08f};
    std::vector<Part> parts = {
        {{0, 0.84f, 0}, {0, 1.08f, 0}, {0.165f, 0.11f}, {0.155f, 0.10f}, 0.01f, trousers, 0.9f, Pelvis, -1, Spine},
        {{0, 1.04f, 0}, {0, 1.32f, 0}, {0.155f, 0.10f}, {0.17f, 0.11f}, 0.0f, jacket, 0.75f, Spine, Pelvis, Chest},
        {{0, 1.30f, 0}, {0, 1.53f, 0}, {0.17f, 0.11f}, {0.12f, 0.08f}, 0.03f, jacket, 0.75f, Chest, Spine, Neck},
        {{0, 1.50f, 0.005f}, {0, 1.63f, 0.01f}, {0.05f, 0.05f}, {0.048f, 0.048f}, 0.0f, skinTone, 0.55f, Neck, Chest, Head},
        {{0.19f, 1.50f, 0}, {0.19f, 1.19f, 0}, {0.055f, 0.055f}, {0.044f, 0.044f}, 0.005f, jacket, 0.75f, ShoulderL, Chest, ElbowL},
        {{0.19f, 1.19f, 0}, {0.19f, 0.95f, 0}, {0.044f, 0.044f}, {0.037f, 0.037f}, 0.004f, jacket, 0.75f, ElbowL, -1, WristL},
        {{-0.19f, 1.50f, 0}, {-0.19f, 1.19f, 0}, {0.055f, 0.055f}, {0.044f, 0.044f}, 0.005f, jacket, 0.75f, ShoulderR, Chest, ElbowR},
        {{-0.19f, 1.19f, 0}, {-0.19f, 0.95f, 0}, {0.044f, 0.044f}, {0.037f, 0.037f}, 0.004f, jacket, 0.75f, ElbowR, -1, WristR},
        {{0.095f, 0.96f, 0}, {0.095f, 0.49f, 0}, {0.088f, 0.088f}, {0.058f, 0.058f}, 0.006f, trousers, 0.9f, HipL, Pelvis, KneeL},
        {{0.095f, 0.49f, 0}, {0.095f, 0.15f, 0}, {0.058f, 0.058f}, {0.048f, 0.048f}, 0.004f, trousers, 0.9f, KneeL, -1, AnkleL},
        {{0.095f, 0.17f, 0}, {0.095f, 0.05f, 0}, {0.053f, 0.053f}, {0.055f, 0.06f}, 0.0f, boot, 0.65f, AnkleL, KneeL, -1},
        {{-0.095f, 0.96f, 0}, {-0.095f, 0.49f, 0}, {0.088f, 0.088f}, {0.058f, 0.058f}, 0.006f, trousers, 0.9f, HipR, Pelvis, KneeR},
        {{-0.095f, 0.49f, 0}, {-0.095f, 0.15f, 0}, {0.058f, 0.058f}, {0.048f, 0.048f}, 0.004f, trousers, 0.9f, KneeR, -1, AnkleR},
        {{-0.095f, 0.17f, 0}, {-0.095f, 0.05f, 0}, {0.053f, 0.053f}, {0.055f, 0.06f}, 0.0f, boot, 0.65f, AnkleR, KneeR, -1},
        {{-0.17f, 1.47f, -0.2f}, {0.17f, 1.47f, -0.2f}, {0.065f, 0.065f}, {0.065f, 0.065f}, 0.0f, roll, 0.85f, Chest, -1, -1},
    };
    std::vector<Blob> blobs = {
        {{0, 1.70f, 0.01f}, {0.078f, 0.105f, 0.095f}, skinTone, 0.55f, Head, -1, 1e9f, 1},
        {{0, 1.765f, -0.008f}, {0.086f, 0.066f, 0.099f}, hat, 0.95f, Head},
        {{0.19f, 0.885f, 0.005f}, {0.028f, 0.058f, 0.04f}, skinTone, 0.6f, WristL},
        {{-0.19f, 0.885f, 0.005f}, {0.028f, 0.058f, 0.04f}, skinTone, 0.6f, WristR},
        {{0.095f, 0.06f, 0.045f}, {0.055f, 0.06f, 0.14f}, boot, 0.65f, AnkleL, ToeL, 0.1f, 2},
        {{-0.095f, 0.06f, 0.045f}, {0.055f, 0.06f, 0.14f}, boot, 0.65f, AnkleR, ToeR, 0.1f, 2},
        {{0, 1.26f, -0.17f}, {0.15f, 0.21f, 0.085f}, pack, 0.8f, Chest, Spine, -1.0f},
    };

    auto addVertex = [&](Vec3 p, Vec3 n, Vec3 colour, float roughness, std::array<int, 3> joints, std::array<float, 3> weights, Vec2 uv,
                         Vec3 tangent) {
        float total = weights[0] + weights[1] + weights[2];
        for (float &w : weights) w /= total;
        Skin k;
        k.position = p;
        k.normal = normalize(n);
        k.albedo = colour;
        k.roughness = roughness;
        k.uv = uv;
        k.tangent = tangent;
        k.joints = joints;
        k.weights = weights;
        skin_.push_back(k);
        return std::uint32_t(skin_.size() - 1);
    };
    auto cloth = [&](Vec3 colour) {
        return colour.x == jacket.x || colour.x == trousers.x || colour.x == hat.x || colour.x == pack.x || colour.x == roll.x;
    };

    const int sides = 28;
    std::uint32_t seed = 3;
    for (const Part &part : parts) {
        ++seed;
        Vec3 axis = part.b - part.a;
        float length = numen::length(axis);
        Vec3 along = axis / length;
        Vec3 side = std::fabs(along.y) > 0.7f ? Vec3{1, 0, 0} : normalize(cross(Vec3{0, 1, 0}, along));
        Vec3 depth = normalize(cross(side, along));
        if (std::fabs(along.y) > 0.7f) depth = Vec3{0, 0, 1};
        bool fabric = cloth(part.colour);
        float uvScale = fabric ? 1.0f : 0.05f;
        groups_.push_back({std::uint32_t(skin_.size()), fabric ? 0 : 2});
        const int rings = std::max(6, int(length / 0.018f));
        const int domes = 5;
        float capA = std::min(part.ra.x, part.ra.y) * 0.85f, capB = std::min(part.rb.x, part.rb.y) * 0.85f;
        std::uint32_t first = std::uint32_t(skin_.size());
        int total = rings + 2 * domes;
        for (int r = 0; r <= total; ++r) {
            float t, shrink = 1, push = 0;
            if (r < domes) {
                float k = float(domes - r) / float(domes);
                t = 0;
                shrink = std::cos(k * numen::kPi * 0.5f);
                push = -std::sin(k * numen::kPi * 0.5f) * capA;
            } else if (r > rings + domes) {
                float k = float(r - rings - domes) / float(domes);
                t = 1;
                shrink = std::cos(k * numen::kPi * 0.5f);
                push = std::sin(k * numen::kPi * 0.5f) * capB;
            } else {
                t = float(r - domes) / float(rings);
            }
            shrink = std::max(shrink, 0.02f);
            Vec3 centre = part.a + axis * t + along * push;
            float bulge = part.bulge * std::sin(numen::kPi * t);
            float rx = (part.ra.x + (part.rb.x - part.ra.x) * t + bulge) * shrink;
            float rz = (part.ra.y + (part.rb.y - part.ra.y) * t + bulge) * shrink;
            float wp = part.parent >= 0 ? 0.5f * (1 - smooth(0, 0.35f, t)) : 0;
            float wc = part.child >= 0 ? 0.5f * smooth(0.65f, 1, t) : 0;
            std::array<int, 3> joints{part.joint, std::max(part.parent, 0), std::max(part.child, 0)};
            std::array<float, 3> weights{1 - wp - wc, wp, wc};
            float girth = numen::kPi * (rx + rz);
            for (int k = 0; k <= sides; ++k) {
                float a = 2 * numen::kPi * float(k) / float(sides);
                float fold = 0;
                if (fabric && shrink > 0.9f) {
                    float nearJoint = std::max(smooth(0.3f, 0.0f, t), smooth(0.7f, 1.0f, t));
                    float phase = t * length * 85 + 1.6f * std::sin(a * 2 + float(seed)) + 0.7f * std::sin(a * 5 + float(seed) * 1.7f);
                    fold = (0.004f + 0.006f * nearJoint) * std::sin(phase) + 0.0025f * std::sin(a * 7 + t * 9 + float(seed));
                    if (part.colour.x == jacket.x && t > 0.85f && part.child < 0) fold += 0.004f;
                }
                float fx = rx + fold, fz = rz + fold;
                Vec3 out = side * (std::cos(a) * fx) + depth * (std::sin(a) * fz);
                Vec3 n = side * (std::cos(a) / rx) + depth * (std::sin(a) / rz);
                Vec3 tangent = side * -std::sin(a) + depth * std::cos(a);
                Vec2 uv{a / (2 * numen::kPi) * girth * uvScale, (t * length + push) * uvScale};
                Vec3 colour = part.colour;
                float rough = part.roughness;
                if (part.colour.x == boot.x) {
                    float front = smooth(0.75f, 0.92f, std::sin(a));
                    float band = smooth(0.2f, 0.6f, std::fabs(std::sin(t * length * 150)));
                    colour = colour * (1 - front * band) + kLace * (front * band);
                    float collar = smooth(0.2f, 0.0f, t);
                    colour = colour * (1 - collar) + Vec3{0.03f, 0.03f, 0.03f} * collar;
                    out = out * (1 + 0.08f * collar);
                    rough = rough * (1 - collar) + 0.8f * collar;
                }
                addVertex(centre + out, n, colour, rough, joints, weights, uv, tangent);
            }
        }
        for (int r = 0; r < total; ++r)
            for (int k = 0; k < sides; ++k) {
                std::uint32_t i = first + std::uint32_t(r * (sides + 1) + k), w = sides + 1;
                indices_.insert(indices_.end(), {i, i + w, i + 1, i + 1, i + w, i + w + 1});
            }
        std::size_t last = skin_.size();
        std::vector<Vec3> sum(last - first, Vec3{});
        for (int r = 0; r < total; ++r)
            for (int k = 0; k < sides; ++k) {
                std::uint32_t i = std::uint32_t(r * (sides + 1) + k), w = sides + 1;
                std::uint32_t tri[2][3] = {{i, i + w, i + 1}, {i + 1, i + w, i + w + 1}};
                for (auto &q : tri) {
                    Vec3 p0 = skin_[first + q[0]].position, p1 = skin_[first + q[1]].position, p2 = skin_[first + q[2]].position;
                    Vec3 face = cross(p1 - p0, p2 - p0);
                    for (std::uint32_t v : q) sum[v] += face;
                }
            }
        for (int r = 0; r <= total; ++r) {
            for (int k = 0; k <= sides; ++k) {
                std::size_t i = std::size_t(r * (sides + 1) + k);
                std::size_t twin = std::size_t(r * (sides + 1) + (k == sides ? 0 : k == 0 ? sides : k));
                Vec3 n = sum[i] + (k == 0 || k == sides ? sum[twin] : Vec3{});
                float l = numen::length(n);
                if (l > 1e-9f) {
                    Vec3 g = n / l;
                    if (dot(g, skin_[first + i].normal) < 0) g = g * -1.0f;
                    skin_[first + i].normal = g;
                }
            }
        }
    }
    for (const Blob &blob : blobs) {
        const int segments = blob.shape == 1 ? 56 : blob.shape == 2 ? 44 : 32;
        const int bands = blob.shape == 1 ? 44 : blob.shape == 2 ? 30 : 22;
        std::uint32_t first = std::uint32_t(skin_.size());
        bool fabric = cloth(blob.colour);
        float uvScale = fabric ? 1.0f : 0.05f;
        float mean = (blob.radii.x + blob.radii.y + blob.radii.z) / 3;
        groups_.push_back({first, blob.colour.x == hat.x ? 1 : fabric ? 0 : 2});
        for (int b = 0; b <= bands; ++b) {
            float phi = numen::kPi * float(b) / float(bands);
            for (int s = 0; s <= segments; ++s) {
                float theta = 2 * numen::kPi * float(s) / float(segments);
                Vec3 unit{std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta)};
                Vec3 p = blob.centre + blob.radii * unit;
                Vec3 n{unit.x / blob.radii.x, unit.y / blob.radii.y, unit.z / blob.radii.z};
                std::array<int, 3> joints{blob.joint, std::max(blob.second, 0), 0};
                float w = 0;
                if (blob.second >= 0) {
                    if (blob.split > 0 && blob.split < 1e8f) w = 0.6f * smooth(blob.split - 0.04f, blob.split + 0.08f, p.z);
                    else if (blob.split < 0) w = 0.3f * smooth(1.35f, 1.1f, p.y);
                }
                Vec3 tangent{-std::sin(theta), 0, std::cos(theta)};
                Vec2 uv{theta * mean * uvScale, phi * mean * uvScale};
                Vec3 colour = blob.colour;
                float rough = blob.roughness;
                if (blob.shape == 1) {
                    Sculpt k = head(unit, blob.colour);
                    p = p + normalize(n) * k.lift;
                    colour = k.colour;
                    rough = k.roughness;
                } else if (blob.shape == 2) {
                    Sculpt k = bootFoot(unit, p, blob);
                    p = p + normalize(n) * k.lift;
                    colour = k.colour;
                    rough = k.roughness;
                }
                addVertex(p, n, colour, rough, joints, {1 - w, w, 0}, uv, tangent);
            }
        }
        for (int b = 0; b < bands; ++b)
            for (int s = 0; s < segments; ++s) {
                std::uint32_t i = first + std::uint32_t(b * (segments + 1) + s), w = segments + 1;
                indices_.insert(indices_.end(), {i, i + 1, i + w, i + 1, i + w + 1, i + w});
            }
        if (blob.shape != 0) {
            std::vector<Vec3> sum(skin_.size() - first, Vec3{});
            for (int b = 0; b < bands; ++b)
                for (int s = 0; s < segments; ++s) {
                    std::uint32_t i = std::uint32_t(b * (segments + 1) + s), w = segments + 1;
                    std::uint32_t tri[2][3] = {{i, i + 1, i + w}, {i + 1, i + w + 1, i + w}};
                    for (auto &q : tri) {
                        Vec3 p0 = skin_[first + q[0]].position, p1 = skin_[first + q[1]].position, p2 = skin_[first + q[2]].position;
                        Vec3 face = cross(p1 - p0, p2 - p0);
                        for (std::uint32_t v : q) sum[v] += face;
                    }
                }
            for (int b = 0; b <= bands; ++b)
                for (int s = 0; s <= segments; ++s) {
                    std::size_t i = std::size_t(b * (segments + 1) + s);
                    std::size_t twin = std::size_t(b * (segments + 1) + (s == segments ? 0 : s == 0 ? segments : s));
                    Vec3 n = sum[i] + (s == 0 || s == segments ? sum[twin] : Vec3{});
                    float l = numen::length(n);
                    if (l > 1e-12f) {
                        Vec3 g = n / l;
                        if (dot(g, skin_[first + i].normal) < 0) g = g * -1.0f;
                        skin_[first + i].normal = g;
                    }
                }
        }
    }
    groups_.push_back({std::uint32_t(skin_.size()), -1});
    std::vector<int> groupOf(skin_.size(), 2);
    for (std::size_t g = 0; g + 1 < groups_.size(); ++g)
        for (std::uint32_t v = groups_[g].first; v < groups_[g + 1].first; ++v) groupOf[v] = groups_[g].group;
    local_.assign(skin_.size(), 0);
    std::array<std::uint32_t, 3> counts{0, 0, 0};
    for (std::size_t v = 0; v < skin_.size(); ++v) {
        group_.push_back(groupOf[v]);
        local_[v] = counts[std::size_t(groupOf[v])]++;
    }
    for (auto &m : meshes_) m = numen::render::MeshData{};
    for (std::size_t k = 0; k + 2 < indices_.size(); k += 3) {
        int g = groupOf[indices_[k]];
        auto &m = meshes_[std::size_t(g)];
        for (int j = 0; j < 3; ++j) m.indices.push_back(local_[indices_[k + std::size_t(j)]]);
    }
}

void Hiker::animate(float dt, float speed, bool grounded, float climb) {
    machine_.setFloat("speed", std::clamp(speed, 0.0f, 4.6f));
    machine_.setBool("grounded", grounded);
    machine_.update(dt);
    for (const anim::MachineEvent &e : machine_.takeEvents())
        if (e.kind == anim::MachineEvent::Kind::Clip && grounded && speed > 0.4f) steps_.push_back(e.name);
    grounded_ = grounded;
    (void)climb;
}

std::vector<std::string> Hiker::takeSteps() {
    std::vector<std::string> out;
    out.swap(steps_);
    return out;
}

std::string Hiker::state() const {
    int now = machine_.next() >= 0 ? machine_.next() : machine_.current();
    if (now < 0) return "none";
    std::string name = machine_.state(now).name;
    if (name == "move") {
        float speed = machine_.parameter("speed");
        return speed < 0.3f ? "idle" : speed < 2.6f ? "walk" : "run";
    }
    return name;
}

void Hiker::pose(const numen::Transform &place, const std::function<float(Vec2)> &ground, const std::function<Vec3(Vec2)> &normal,
                 bool grounded, float dt) {
    machine_.evaluate(skeleton_, pose_);
    anim::modelTransforms(skeleton_, pose_, model_);
    const int ankles[2] = {AnkleL, AnkleR}, knees[2] = {KneeL, KneeR}, hips[2] = {HipL, HipR};
    Vec3 animated[2];
    float offsets[2];
    Quat back = place.rotation.conjugate();
    for (int i = 0; i < 2; ++i) {
        animated[i] = model_[std::size_t(ankles[i])].position;
        Vec3 world = place.position + place.rotation.rotate(animated[i]);
        float g = ground(Vec2{world.x, world.z}) - place.position.y;
        offsets[i] = std::clamp(g, -0.45f, 0.45f);
    }
    float follow = 1 - std::exp(-dt * 14);
    float pelvisTarget = grounded ? std::clamp(std::min(offsets[0], offsets[1]), -0.4f, 0.05f) : 0.0f;
    pelvisOffset_ += (pelvisTarget - pelvisOffset_) * follow;
    for (int i = 0; i < 2; ++i) footOffset_[std::size_t(i)] += ((grounded ? offsets[i] : 0.0f) - footOffset_[std::size_t(i)]) * follow;
    pose_[Pelvis].position.y += pelvisOffset_;
    ik_ = {};
    ik_.active = grounded;
    ik_.left = footOffset_[0];
    ik_.right = footOffset_[1];
    ik_.pelvis = pelvisOffset_;
    for (int i = 0; i < 2; ++i) {
        Vec3 target = animated[i] + Vec3{0, footOffset_[std::size_t(i)], 0};
        anim::modelTransforms(skeleton_, pose_, model_);
        anim::TwoBoneSettings settings;
        settings.usePole = true;
        settings.pole = model_[std::size_t(knees[i])].position + Vec3{0, 0, 0.6f};
        settings.weight = 1;
        anim::solveTwoBone(skeleton_, pose_, hips[i], knees[i], ankles[i], target, settings);
        anim::modelTransforms(skeleton_, pose_, model_);
        float error = numen::length(model_[std::size_t(ankles[i])].position - target);
        if (i == 0) ik_.leftError = error;
        else ik_.rightError = error;
        if (grounded) {
            Vec3 world = place.position + place.rotation.rotate(target);
            Vec3 n = back.rotate(normal(Vec2{world.x, world.z}));
            Quat tilt = anim::quatFromTo(Vec3{0, 1, 0}, normalize(n));
            float lifted = smooth(0.22f, 0.1f, animated[i].y);
            Quat wanted = (anim::quatSlerp(Quat{}, tilt, 0.8f * lifted) * model_[std::size_t(ankles[i])].rotation).normalized();
            Quat parent = model_[std::size_t(knees[i])].rotation;
            pose_[std::size_t(ankles[i])].rotation = (anim::quatInverse(parent) * wanted).normalized();
        }
    }
    anim::modelTransforms(skeleton_, pose_, model_);
    world_.resize(model_.size());
    for (std::size_t j = 0; j < model_.size(); ++j) world_[j] = place * model_[j];
    skin(place);
}

void Hiker::skin(const numen::Transform &place) {
    (void)place;
    std::vector<numen::Mat4> palette(world_.size());
    for (std::size_t j = 0; j < world_.size(); ++j) palette[j] = world_[j].matrix() * skeleton_.joints[j].inverseBind;
    for (auto &m : meshes_) {
        m.vertices.clear();
        m.surface.clear();
        m.bounds = numen::Bounds3{};
    }
    for (std::size_t i = 0; i < skin_.size(); ++i) {
        const Skin &s = skin_[i];
        Vec3 p{}, n{}, g{};
        for (int k = 0; k < 3; ++k) {
            float w = s.weights[std::size_t(k)];
            if (w <= 0) continue;
            const numen::Mat4 &m = palette[std::size_t(s.joints[std::size_t(k)])];
            p += m.transformPoint(s.position) * w;
            n += m.transformDirection(s.normal) * w;
            g += m.transformDirection(s.tangent) * w;
        }
        numen::render::Vertex v;
        v.position = p;
        v.normal = normalize(n);
        v.albedo = s.albedo;
        v.roughness = s.roughness;
        v.uv = s.uv;
        Vec3 t = g - v.normal * dot(g, v.normal);
        float tl = numen::length(t);
        t = tl > 1e-6f ? t / tl : Vec3{1, 0, 0};
        v.tangent = numen::Vec4{t.x, t.y, t.z, 1};
        meshes_[std::size_t(group_[i])].add(v);
    }
}

}
