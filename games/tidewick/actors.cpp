#include "art.hpp"
#include "paint.hpp"

#include <cstring>

namespace tidewick {

using namespace paint;

namespace {

constexpr float kActor = 112;

Lighting form() {
    Lighting l;
    l.key = {-0.3f, 0.65f, 0.7f};
    l.keyColour = {0.68f, 0.66f, 0.62f, 1};
    l.ambient = {0.42f, 0.44f, 0.48f, 1};
    l.rimColour = {0.42f, 0.5f, 0.62f, 1};
    l.rim = {0.8f, 0.5f, -0.3f};
    l.sky = {0.5f, 0.56f, 0.66f, 1};
    return l;
}

int frameOf(numen::render::Atlas &atlas, float w, float h, float density) {
    int f = atlas.add(int(std::lround(w * density)), int(std::lround(h * density)));
    return f < 0 ? atlas.white() : f;
}

int store(numen::render::Atlas &atlas, const Pixels &px, float w, float h, float density = kActor) {
    int f = frameOf(atlas, w, h, density);
    if (f != atlas.white()) px.commit(atlas, f);
    return f;
}

Stuff stuff(Rgba c, float shine, float gloss, float grain, float grainScale, float wet, std::uint32_t seed = 1) {
    Stuff s;
    s.colour = c;
    s.shine = shine;
    s.gloss = gloss;
    s.grain = grain;
    s.grainScale = grainScale;
    s.wet = wet;
    s.seed = seed;
    return s;
}

struct Pose {
    float hipX = 0, hipY = 0.92f, lean = 0.05f;
    float thighN = 0.05f, kneeN = 0.08f, thighF = -0.08f, kneeF = 0.1f;
    float armN = 0.3f, elbowN = 0.9f, armF = -0.15f, elbowF = 0.4f;
    float head = 0;
    float flare = 0;
    float open = 0;
    float pole = 0.55f;
    float footN = 0, footF = 0;
};

Pose blend(const Pose &a, const Pose &b, float t) {
    auto m = [t](float x, float y) { return x + (y - x) * t; };
    Pose p;
    p.hipX = m(a.hipX, b.hipX);
    p.hipY = m(a.hipY, b.hipY);
    p.lean = m(a.lean, b.lean);
    p.thighN = m(a.thighN, b.thighN);
    p.kneeN = m(a.kneeN, b.kneeN);
    p.thighF = m(a.thighF, b.thighF);
    p.kneeF = m(a.kneeF, b.kneeF);
    p.armN = m(a.armN, b.armN);
    p.elbowN = m(a.elbowN, b.elbowN);
    p.armF = m(a.armF, b.armF);
    p.elbowF = m(a.elbowF, b.elbowF);
    p.head = m(a.head, b.head);
    p.flare = m(a.flare, b.flare);
    p.open = m(a.open, b.open);
    p.pole = m(a.pole, b.pole);
    p.footN = m(a.footN, b.footN);
    p.footF = m(a.footF, b.footF);
    return p;
}

Vec2 down(float angle, float len) { return {std::sin(angle) * len, -std::cos(angle) * len}; }

const Rgba kCoat = hex(0x8a6a28), kCoatDeep = hex(0x5e4818), kWool = hex(0x23262e), kBoot = hex(0x1a1716), kSkin = hex(0xc4927a), kGlove = hex(0x3a2a20);

void paintHero(Pixels &px, const Pose &p) {
    const Lighting light = form();
    const Vec2 origin{0.9f, 0.12f};
    auto at = [&](Vec2 q) { return q + origin; };
    Stuff coat = stuff(kCoat, 0.32f, 28, 0.06f, 60, 0.65f, 3);
    Stuff coatBack = stuff(kCoatDeep, 0.25f, 24, 0.06f, 60, 0.6f, 4);
    Stuff wool = stuff(kWool, 0.04f, 8, 0.12f, 90, 0.3f, 5);
    Stuff woolBack = stuff(scale(kWool, 0.7f), 0.03f, 8, 0.12f, 90, 0.3f, 6);
    Stuff boot = stuff(kBoot, 0.45f, 40, 0.05f, 50, 0.6f, 7);
    Stuff skin = stuff(kSkin, 0.12f, 18, 0.04f, 80, 0.25f, 8);
    Stuff glove = stuff(kGlove, 0.2f, 20, 0.08f, 70, 0.4f, 9);
    Vec2 hip{p.hipX, p.hipY};
    Vec2 shoulder = hip + v2(std::sin(p.lean), std::cos(p.lean)) * 0.5f;
    auto leg = [&](float thigh, float knee, float footAngle, const Stuff &cloth, const Stuff &shoe, Vec2 offset) {
        Vec2 h = hip + offset;
        Vec2 k = h + down(thigh, 0.44f);
        Vec2 a = k + down(thigh - knee, 0.43f);
        float fa = footAngle;
        Vec2 toe = a + v2(std::cos(fa) * 0.2f, std::sin(fa) * 0.2f - 0.02f);
        draw(px, limb(at(h), at(k), 0.085f, 0.07f), cloth, light, 0.04f, 0.35f);
        draw(px, limb(at(k), at(a), 0.068f, 0.055f), cloth, light, 0.04f, 0.35f);
        draw(px, limb(at(a + v2(0, 0.04f)), at(a + v2(-0.01f, 0.16f)), 0.065f, 0.068f), shoe, light, 0.03f, 0.3f);
        draw(px, limb(at(a - v2(0.03f, 0.0f)), at(toe), 0.06f, 0.045f), shoe, light, 0.03f, 0.3f);
        return k;
    };
    auto arm = [&](float upper, float elbow, const Stuff &sleeve, Vec2 offset, bool front) {
        Vec2 s = shoulder + offset;
        Vec2 e = s + down(upper, 0.3f);
        Vec2 w = e + down(upper + elbow, 0.27f);
        draw(px, limb(at(s), at(e), 0.075f, 0.065f), sleeve, light, 0.04f, front ? 0.4f : 0.3f);
        draw(px, limb(at(e), at(w), 0.065f, 0.06f), sleeve, light, 0.04f, front ? 0.4f : 0.3f);
        draw(px, blob(at(w + down(upper + elbow, 0.04f)), v2(0.05f, 0.045f), upper + elbow), glove, light, 0.03f, 0.3f);
        return w;
    };
    arm(p.armF, p.elbowF, coatBack, v2(-0.03f, -0.02f), false);
    Vec2 kneeFar = leg(p.thighF, p.kneeF, p.footF, woolBack, stuff(scale(kBoot, 0.8f), 0.35f, 40, 0.05f, 50, 0.6f), v2(-0.02f, 0));
    float hemY = 0.42f - p.flare * 0.08f;
    {
        Vec2 back = hip + v2(-0.15f, 0.05f);
        Vec2 hemBack = v2(std::min(kneeFar.x, hip.x) - 0.14f - p.flare * 0.25f - p.open * 0.5f, hemY + p.flare * 0.12f + p.open * 0.3f);
        Vec2 hemMid = v2(kneeFar.x + 0.02f, hemY - 0.02f);
        draw(px, poly({at(back), at(hip + v2(0.05f, 0.1f)), at(hemMid), at(hemBack)}, 0.06f), coatBack, light, 0.06f, 0.4f);
    }
    draw(px, poly({at(hip + v2(-0.17f, 0.08f)), at(hip + v2(0.14f, 0.06f)), at(shoulder + v2(0.13f, -0.04f)), at(shoulder + v2(-0.15f, 0.0f))}, 0.12f),
         coat, light, 0.06f, 0.45f);
    draw(px, blob(at(shoulder + v2(-0.02f, -0.06f)), v2(0.16f, 0.1f), p.lean), coat, light, 0.04f, 0.3f);
    Vec2 kneeNear = leg(p.thighN, p.kneeN, p.footN, wool, boot, v2(0.02f, 0));
    {
        Vec2 hemFront = v2(std::max(kneeNear.x, hip.x) + 0.12f + p.flare * 0.15f, hemY + p.flare * 0.15f);
        Vec2 hemMid = v2(std::min(kneeNear.x, hip.x + 0.05f) - 0.06f, hemY - 0.03f);
        draw(px, poly({at(hip + v2(-0.08f, 0.1f)), at(hip + v2(0.16f, 0.08f)), at(hemFront), at(hemMid)}, 0.07f), coat, light, 0.06f, 0.45f);
        draw(px, limb(at(hip + v2(0.14f, 0.1f)), at(hemFront + v2(-0.02f, 0.02f)), 0.012f, 0.012f), stuff(scale(kCoatDeep, 0.8f), 0.2f, 20, 0, 1, 0.5f), light, 0.0f);
    }
    draw(px, limb(at(hip + v2(-0.17f, 0.13f)), at(hip + v2(0.16f, 0.12f)), 0.035f, 0.035f), stuff(hex(0x2a2018), 0.3f, 30, 0.05f, 40, 0.5f), light, 0.02f, 0.3f);
    Vec2 neck = shoulder + v2(std::sin(p.lean) * 0.07f, std::cos(p.lean) * 0.07f);
    Vec2 head = neck + v2(std::sin(p.lean + p.head) * 0.14f + 0.02f, std::cos(p.lean + p.head) * 0.14f);
    draw(px, limb(at(neck), at(head - v2(0.0f, 0.05f)), 0.05f, 0.05f), skin, light, 0.02f, 0.3f);
    draw(px, blob(at(head), v2(0.105f, 0.12f), p.head), skin, light, 0.03f, 0.35f);
    draw(px, blob(at(head + v2(0.1f, -0.01f)), v2(0.035f, 0.025f), -0.3f), skin, light, 0.01f, 0.2f);
    draw(px, blob(at(head + v2(0.07f, 0.02f)), v2(0.014f, 0.01f)), stuff(hex(0x1a1210), 0.6f, 60, 0, 1, 0.3f), light, 0.0f);
    draw(px, blob(at(head + v2(-0.03f, -0.0f)), v2(0.03f, 0.04f)), stuff(scale(kSkin, 0.85f), 0.1f, 18, 0.04f, 80, 0.2f), light, 0.01f, 0.25f);
    draw(px, blob(at(head + v2(-0.07f, -0.06f)), v2(0.06f, 0.06f)), stuff(hex(0x3a2a20), 0.15f, 20, 0.2f, 120, 0.4f), light, 0.0f);
    draw(px, poly({at(head + v2(-0.13f, 0.07f)), at(head + v2(0.1f, 0.09f)), at(head + v2(0.05f, 0.2f)), at(head + v2(-0.1f, 0.19f))}, 0.06f), coat, light, 0.04f, 0.4f);
    draw(px, poly({at(head + v2(-0.3f, -0.02f + p.flare * 0.04f)), at(head + v2(-0.12f, 0.08f)), at(head + v2(0.16f, 0.09f)), at(head + v2(0.2f, 0.06f)),
                   at(head + v2(-0.1f, 0.03f))}, 0.025f),
         stuff(kCoat, 0.38f, 32, 0.05f, 60, 0.7f, 11), light, 0.04f, 0.45f);
    draw(px, poly({at(shoulder + v2(-0.13f, -0.02f)), at(shoulder + v2(0.1f, -0.03f)), at(neck + v2(0.07f, 0.05f)), at(neck + v2(-0.1f, 0.08f))}, 0.04f), coat, light, 0.03f, 0.35f);
    Vec2 hand = arm(p.armN, p.elbowN, coat, v2(0.02f, -0.02f), true);
    Vec2 dir{std::sin(p.pole), std::cos(p.pole)};
    Vec2 tail = hand - dir * 0.35f, tip = hand + dir * 1.0f;
    draw(px, limb(at(tail), at(tip), 0.016f, 0.012f), stuff(hex(0x8a6a3a), 0.6f, 60, 0.05f, 40, 0.6f), light, 0.02f, 0.25f);
    draw(px, limb(at(tip), at(tip + v2(dir.y * 0.08f, -dir.x * 0.08f) + dir * 0.03f), 0.013f, 0.01f), stuff(hex(0x6a5030), 0.6f, 60, 0, 1, 0.6f), light, 0.0f);
    draw(px, blob(at(hand + down(p.armN + p.elbowN, 0.04f)), v2(0.052f, 0.046f), p.armN + p.elbowN), glove, light, 0.02f, 0.3f);
    if (p.open > 0) {
        Vec2 h2 = hand;
        Vec2 wingTop = shoulder + v2(-0.05f, 0.02f);
        draw(px, poly({at(wingTop), at(h2 + v2(0.02f, 0.02f)), at(v2(h2.x + 0.1f, hemY + 0.3f)), at(v2(hip.x - 0.1f, hemY + 0.1f))}, 0.1f), coat, light, 0.05f, 0.35f);
    }
}

std::vector<Pose> idlePoses() {
    std::vector<Pose> out;
    for (int i = 0; i < 12; ++i) {
        float a = float(i) / 12 * 6.283f;
        Pose p;
        p.hipY = 0.92f + 0.011f * std::sin(a);
        p.lean = 0.04f + 0.018f * std::sin(a);
        p.armN = 0.35f + 0.05f * std::sin(a);
        p.armF = -0.15f + 0.04f * std::sin(a + 0.4f);
        p.elbowN = 0.85f;
        p.pole = 0.42f + 0.03f * std::sin(a + 0.5f);
        p.head = 0.02f * std::sin(a + 1);
        p.footN = 0;
        p.footF = 0;
        out.push_back(p);
    }
    return out;
}

std::vector<Pose> runPoses(int count, float amount) {
    std::vector<Pose> out;
    for (int i = 0; i < count; ++i) {
        float f = float(i) / float(count) * 6.283f;
        Pose p;
        auto legAt = [amount](float phase, float &thigh, float &knee, float &foot) {
            thigh = 0.62f * amount * std::sin(phase);
            float swing = std::max(0.0f, std::cos(phase));
            knee = 0.12f + 1.25f * amount * amount * std::pow(swing, 1.4f) + 0.2f * amount * std::max(0.0f, -std::sin(phase));
            foot = std::clamp(-(thigh - knee) * 0.7f, -1.0f, 0.35f) * (swing > 0.2f ? 1.0f : 0.4f);
        };
        legAt(f, p.thighN, p.kneeN, p.footN);
        legAt(f + 3.14159f, p.thighF, p.kneeF, p.footF);
        p.hipY = 0.92f - 0.02f * amount + 0.035f * amount * std::cos(2 * f);
        p.lean = 0.03f + 0.13f * amount;
        p.armN = 0.35f - 0.25f * amount * std::sin(f);
        p.elbowN = 0.85f + 0.3f * amount;
        p.armF = 0.55f * amount * std::sin(f);
        p.elbowF = 0.4f + 0.6f * amount;
        p.pole = 0.45f + 0.3f * amount - 0.1f * amount * std::sin(f);
        p.flare = (0.35f + 0.15f * std::sin(2 * f)) * amount;
        p.head = -0.1f * amount;
        out.push_back(p);
    }
    return out;
}

void paintHeroFrames(numen::render::Atlas &atlas, Frames &frames) {
    auto make = [&](const Pose &p) {
        Pixels px(int(1.8f * kActor), int(2.1f * kActor), kActor);
        paintHero(px, p);
        int frame = store(atlas, px, 1.8f, 2.1f);
        int flipped = store(atlas, px.mirrored(), 1.8f, 2.1f);
        if (frame >= 0) {
            if (int(frames.mirror.size()) <= frame) frames.mirror.resize(std::size_t(frame) + 1, -1);
            frames.mirror[std::size_t(frame)] = flipped;
        }
        return frame;
    };
    std::vector<Pose> idle = idlePoses();
    for (const Pose &p : idle) frames.idle.push_back(make(p));
    std::vector<Pose> run = runPoses(16, 1.0f);
    for (const Pose &p : run) frames.run.push_back(make(p));
    for (const Pose &p : runPoses(12, 0.55f)) frames.walk.push_back(make(p));
    std::vector<Pose> glideKeys, swingKeys;
    Pose jump;
    jump.thighN = 0.95f;
    jump.kneeN = 1.4f;
    jump.thighF = -0.25f;
    jump.kneeF = 0.7f;
    jump.footN = 0.2f;
    jump.footF = -0.6f;
    jump.armN = 1.6f;
    jump.elbowN = 0.6f;
    jump.armF = -0.6f;
    jump.elbowF = 0.8f;
    jump.pole = 0.3f;
    jump.lean = 0.1f;
    jump.flare = 0.6f;
    frames.jump = make(jump);
    Pose keyJump = jump;
    Pose fall;
    fall.thighN = 0.35f;
    fall.kneeN = 0.5f;
    fall.thighF = -0.2f;
    fall.kneeF = 0.35f;
    fall.footN = -0.3f;
    fall.footF = -0.4f;
    fall.armN = 1.2f;
    fall.elbowN = 0.4f;
    fall.armF = -1.0f;
    fall.elbowF = 0.3f;
    fall.pole = 0.9f;
    fall.flare = 0.9f;
    fall.lean = 0.02f;
    frames.fall = make(fall);
    Pose keyFall = fall;
    Pose land;
    land.hipY = 0.74f;
    land.thighN = 0.95f;
    land.kneeN = 1.6f;
    land.thighF = 0.4f;
    land.kneeF = 1.4f;
    land.footN = 0;
    land.footF = 0;
    land.lean = 0.35f;
    land.armN = 0.7f;
    land.elbowN = 0.9f;
    land.armF = 0.3f;
    land.elbowF = 0.6f;
    land.pole = 1.0f;
    land.flare = 0.3f;
    frames.land = make(land);
    Pose keyLand = land;
    for (int k = 0; k < 2; ++k) {
        Pose g;
        g.thighN = 0.25f;
        g.kneeN = 0.4f;
        g.thighF = -0.1f;
        g.kneeF = 0.3f;
        g.footN = -0.4f;
        g.footF = -0.5f;
        g.armN = 2.3f + 0.15f * float(k);
        g.elbowN = 0.15f;
        g.armF = -1.9f - 0.15f * float(k);
        g.elbowF = 0.1f;
        g.pole = 0.2f;
        g.flare = 1.0f;
        g.open = 0.8f + 0.2f * float(k);
        g.lean = 0.1f;
        glideKeys.push_back(g);
    }
    for (int k = 0; k < 2; ++k) {
        Pose s;
        s.thighN = 0.3f + 0.25f * float(k);
        s.kneeN = 0.5f;
        s.thighF = 0.0f + 0.25f * float(k);
        s.kneeF = 0.6f;
        s.footN = -0.5f;
        s.footF = -0.6f;
        s.armN = 3.0f;
        s.elbowN = 0.1f;
        s.armF = 2.7f;
        s.elbowF = 0.2f;
        s.pole = -0.6f;
        s.flare = 0.5f;
        s.lean = -0.1f;
        s.hipY = 0.92f;
        swingKeys.push_back(s);
    }
    for (int k = 0; k < 2; ++k) {
        Pose s;
        s.armN = 2.4f + 0.2f * float(k);
        s.elbowN = 0.3f;
        s.pole = 0.15f;
        s.lean = -0.05f;
        s.head = -0.25f;
        s.thighN = 0.1f;
        s.kneeN = 0.1f;
        frames.kindle.push_back(make(s));
    }
    Pose hurt;
    hurt.lean = -0.35f;
    hurt.thighN = 0.5f;
    hurt.kneeN = 0.8f;
    hurt.thighF = 0.1f;
    hurt.kneeF = 0.6f;
    hurt.armN = 2.2f;
    hurt.elbowN = 0.6f;
    hurt.armF = 1.8f;
    hurt.elbowF = 0.5f;
    hurt.head = -0.3f;
    hurt.pole = -0.9f;
    hurt.flare = 0.8f;
    frames.hurt = make(hurt);
    for (int k = 0; k < 8; ++k) {
        float t = float(k) / 7;
        frames.arc.push_back(make(blend(keyJump, keyFall, t * t * (3 - 2 * t))));
    }
    for (int k = 0; k < 4; ++k) frames.landing.push_back(make(blend(keyLand, idle[0], float(k) / 4)));
    for (int k = 0; k < 4; ++k) frames.takeoff.push_back(make(blend(run[0], keyJump, float(k + 1) / 5)));
    for (int k = 0; k < 6; ++k) frames.glide.push_back(make(blend(glideKeys[0], glideKeys[1], 0.5f - 0.5f * std::cos(float(k) / 6 * 6.283f))));
    for (int k = 0; k < 8; ++k) frames.swing.push_back(make(blend(swingKeys[0], swingKeys[1], float(k) / 7)));
}

void paintCrab(numen::render::Atlas &atlas, Frames &frames) {
    const Lighting light = form();
    auto make = [&](float phase, int mode) {
        Pixels px(int(1.8f * kActor), int(1.2f * kActor), kActor);
        Stuff shell = stuff(hex(0x5a3a22), 0.45f, 40, 0.1f, 30, 0.85f, 21);
        Stuff shellDeep = stuff(hex(0x3a2616), 0.35f, 40, 0.1f, 30, 0.8f, 22);
        Stuff joint = stuff(hex(0x8a4a2a), 0.4f, 40, 0.08f, 30, 0.8f, 23);
        float bodyY = mode == 2 ? 0.35f : 0.58f + 0.03f * std::sin(phase * 2);
        Vec2 c{0.9f, bodyY};
        for (int side = -1; side <= 1; side += 2) {
            for (int k = 0; k < 4; ++k) {
                float lift = mode == 2 ? 0.0f : std::max(0.0f, std::sin(phase + float(k) * 1.6f + (side > 0 ? 3.14f : 0)));
                Vec2 root = c + v2(float(side) * (0.32f + 0.04f * float(k)), -0.06f - 0.03f * float(k));
                Vec2 knee = root + v2(float(side) * (0.22f + 0.04f * float(k)), 0.18f - 0.02f * float(k) + lift * 0.08f);
                Vec2 tip = v2(c.x + float(side) * (0.6f + 0.07f * float(k)) + float(side) * lift * 0.05f, mode == 2 ? 0.55f : 0.04f + lift * 0.12f);
                const Stuff &s = k % 2 == 0 ? shellDeep : shell;
                draw(px, limb(root, knee, 0.05f, 0.042f), s, light, 0.03f, 0.3f);
                draw(px, limb(knee, tip, 0.04f, 0.012f), s, light, 0.03f, 0.3f);
            }
        }
        std::vector<Vec2> carapace;
        for (int i = 0; i < 24; ++i) {
            float a = float(i) / 24 * 6.283f;
            float r = 1.0f;
            if (std::sin(a) > 0.2f) r = 1.0f + 0.06f * std::fabs(std::sin(a * 9));
            carapace.push_back(c + v2(std::cos(a) * 0.6f * r, std::sin(a) * (std::sin(a) > 0 ? 0.3f : 0.2f) * r));
        }
        draw(px, poly(carapace, 0.22f), [&](Vec2 p, Vec3 n) {
            float mott = fbm(p * 9.0f, 4, 25);
            Rgba col = mix(hex(0x4a3a20), hex(0x6a4a26), mott);
            if (p.y < c.y - 0.05f) col = mix(col, hex(0x9a5a30), smooth(c.y - 0.05f, c.y - 0.18f, p.y));
            float barn = fbm(p * 24.0f, 2, 27);
            if (barn > 0.7f && p.y > c.y) col = mix(col, hex(0x9a9488), 0.6f);
            return shadeWith(stuff(col, 0.5f, 45, 0.06f, 40, 0.9f), n, p, light);
        }, 0.05f, 0.4f);
        for (int side = -1; side <= 1; side += 2) {
            Vec2 eye = c + v2(float(side) * 0.1f, 0.28f);
            draw(px, limb(c + v2(float(side) * 0.08f, 0.2f), eye, 0.025f, 0.02f), joint, light, 0.0f);
            draw(px, blob(eye + v2(0, 0.02f), v2(0.03f, 0.03f)), stuff(hex(0x101010), 0.9f, 80, 0, 1, 1), light, 0.0f);
        }
        for (int side = -1; side <= 1; side += 2) {
            float raise = mode == 1 ? 0.35f : (mode == 2 ? -0.1f : 0.04f * std::sin(phase));
            Vec2 base = c + v2(float(side) * 0.42f, -0.02f);
            Vec2 elbow = base + v2(float(side) * 0.18f, 0.04f + raise * 0.5f);
            Vec2 claw = elbow + v2(float(side) * 0.06f, 0.14f + raise);
            draw(px, limb(base, elbow, 0.06f, 0.055f), shell, light, 0.03f, 0.35f);
            draw(px, limb(elbow, claw, 0.055f, 0.06f), shell, light, 0.03f, 0.35f);
            draw(px, blob(claw + v2(float(side) * 0.02f, 0.08f), v2(0.12f, 0.16f), float(side) * 0.3f), [&](Vec2 p, Vec3 n) {
                float tipDark = smooth(claw.y + 0.1f, claw.y + 0.24f, p.y);
                Rgba col = mix(hex(0x6a4224), hex(0x1a1410), tipDark);
                return shadeWith(stuff(col, 0.55f, 50, 0.05f, 40, 0.9f), n, p, light);
            }, 0.04f, 0.4f);
            Vec2 finger = claw + v2(float(side) * 0.11f, 0.12f);
            draw(px, limb(claw + v2(float(side) * 0.06f, 0.05f), finger, 0.04f, 0.015f), stuff(hex(0x2a1c14), 0.5f, 50, 0, 1, 0.9f), light, 0.02f, 0.3f);
        }
        return store(atlas, px, 1.8f, 1.2f);
    };
    for (int i = 0; i < 6; ++i) frames.crab.push_back(make(float(i) / 6 * 6.283f, 0));
    frames.crabUp = make(0.5f, 1);
    frames.crabDead = make(0, 2);
}

void paintEel(numen::render::Atlas &atlas, Frames &frames) {
    const Lighting light = form();
    for (int f = 0; f < 4; ++f) {
        Pixels px(int(2.4f * kActor), int(0.8f * kActor), kActor);
        float phase = float(f) / 4 * 6.283f;
        std::vector<Vec2> spine;
        for (int i = 0; i <= 16; ++i) {
            float t = float(i) / 16;
            float x = 0.15f + t * 2.05f;
            float y = 0.4f + std::sin(phase + t * 6.0f) * 0.12f * t;
            spine.push_back(v2(2.4f - x, y));
        }
        for (int i = 16; i > 0; --i) {
            float t = float(i) / 16;
            float r0 = 0.05f + 0.1f * std::sin(std::min(1.0f, (1 - t) * 1.3f + 0.15f) * 3.14159f * 0.5f);
            float t1 = float(i - 1) / 16;
            float r1 = 0.05f + 0.1f * std::sin(std::min(1.0f, (1 - t1) * 1.3f + 0.15f) * 3.14159f * 0.5f);
            Vec2 a = spine[std::size_t(i)], b = spine[std::size_t(i - 1)];
            draw(px, limb(a, b, r0 * (0.4f + 0.6f * (1 - t)), r1 * (0.4f + 0.6f * (1 - t1))), [&](Vec2 p, Vec3 n) {
                float mott = fbm(p * 12.0f, 3, 31);
                Rgba col = mix(hex(0x4a5248), hex(0x7a8270), mott);
                Vec2 mid = lerp2(a, b, 0.5f);
                if (p.y < mid.y - 0.02f) col = mix(col, hex(0xa8a890), 0.5f);
                return shadeWith(stuff(col, 0.6f, 60, 0.05f, 50, 1.0f), n, p, light);
            }, 0.02f, 0.2f);
        }
        Vec2 head = spine[0];
        draw(px, blob(head + v2(0.05f, 0.0f), v2(0.17f, 0.12f), 0.1f), [&](Vec2 p, Vec3 n) {
            float mott = fbm(p * 12.0f, 3, 33);
            return shadeWith(stuff(mix(hex(0x4a5248), hex(0x6a7262), mott), 0.6f, 60, 0.05f, 50, 1.0f), n, p, light);
        }, 0.03f, 0.3f);
        float gape = 0.06f + 0.05f * std::sin(phase);
        draw(px, poly({head + v2(0.05f, 0.0f), head + v2(0.24f, gape), head + v2(0.24f, -gape)}, 0.01f), stuff(hex(0x3a1a1a), 0.3f, 30, 0, 1, 1), light, 0.0f);
        for (int t = 0; t < 4; ++t) {
            float x = 0.1f + float(t) * 0.035f;
            draw(px, poly({head + v2(x, gape * 0.5f + 0.02f), head + v2(x + 0.015f, gape * 0.5f - 0.03f), head + v2(x + 0.03f, gape * 0.5f + 0.02f)}, 0.002f),
                 stuff(hex(0xd8d0c0), 0.5f, 40, 0, 1, 0.5f), light, 0.0f);
        }
        draw(px, blob(head + v2(0.04f, 0.05f), v2(0.025f, 0.025f)), stuff(hex(0xc0a040), 0.9f, 90, 0, 1, 1), light, 0.0f);
        draw(px, blob(head + v2(0.045f, 0.05f), v2(0.012f, 0.02f)), stuff(hex(0x050505), 0.9f, 90, 0, 1, 1), light, 0.0f);
        frames.eel.push_back(store(atlas, px, 2.4f, 0.8f));
    }
}

void paintWhelk(numen::render::Atlas &atlas, Frames &frames) {
    const Lighting light = form();
    Stuff iron = stuff(hex(0x4a4038), 0.45f, 40, 0.1f, 30, 0.6f, 41);
    Stuff piston = stuff(hex(0x8a8a84), 0.8f, 70, 0.02f, 30, 0.5f, 42);
    for (int f = 0; f < 6; ++f) {
        Pixels px(int(1.8f * kActor), int(2.0f * kActor), kActor);
        float phase = float(f) / 6 * 6.283f;
        float bob = 0.04f * std::max(0.0f, std::sin(phase * 2));
        Vec2 c{0.9f, 1.15f + bob};
        for (int leg = 0; leg < 3; ++leg) {
            float lp = phase + float(leg) * 2.094f;
            float lift = std::max(0.0f, std::sin(lp));
            float reach = std::cos(lp) * 0.35f;
            Vec2 hip = c + v2(-0.25f + float(leg) * 0.25f, -0.35f);
            Vec2 foot{hip.x + reach, 0.06f + lift * 0.18f};
            Vec2 knee = lerp2(hip, foot, 0.5f) + v2(0.2f, 0.12f);
            Stuff s = leg == 1 ? stuff(hex(0x2e2824), 0.3f, 30, 0.1f, 30, 0.5f) : iron;
            draw(px, limb(hip, knee, 0.075f, 0.06f), s, light, 0.04f, 0.4f);
            draw(px, limb(knee, foot, 0.06f, 0.045f), s, light, 0.04f, 0.4f);
            draw(px, limb(lerp2(hip, knee, 0.2f), lerp2(knee, foot, 0.5f), 0.022f, 0.022f), piston, light, 0.02f, 0.3f);
            draw(px, blob(foot + v2(0, -0.01f), v2(0.12f, 0.05f)), s, light, 0.02f, 0.3f);
        }
        draw(px, blob(c, v2(0.62f, 0.62f)), [&](Vec2 p, Vec3 n) {
            if (p.y < c.y - 0.42f) return Rgba{0, 0, 0, 0};
            float rust = fbm(p * 4.0f, 5, 43);
            Rgba col = mix(hex(0x6a5a3a), hex(0x7a4a2a), smooth(0.45f, 0.8f, rust));
            float band = std::fabs(std::fmod((p.y - c.y) * 4.0f + 10, 1.0f) - 0.5f);
            if (band > 0.45f) col = scale(col, 0.6f);
            for (float a = -1.4f; a <= 1.41f; a += 0.2f) {
                Vec2 rv = c + v2(std::sin(a) * 0.5f, std::cos(a) * 0.5f);
                if (numen::length(p - rv) < 0.025f) col = scale(col, 1.3f);
            }
            return shadeWith(stuff(col, 0.5f * (1 - rust), 45, 0.08f, 40, 0.65f), n, p, light);
        }, 0.06f, 0.45f);
        draw(px, rectShape(c + v2(-0.66f, -0.48f), c + v2(0.66f, -0.36f)), iron, light, 0.04f, 0.4f);
        draw(px, blob(c + v2(0.25f, 0.05f), v2(0.2f, 0.2f)), stuff(hex(0x8a7040), 0.8f, 60, 0.05f, 30, 0.6f), light, 0.04f, 0.4f);
        draw(px, blob(c + v2(0.25f, 0.05f), v2(0.15f, 0.15f)), stuff(hex(0x2a1a0e), 0.95f, 100, 0, 1, 0.9f), light, 0.0f);
        draw(px, limb(c + v2(-0.3f, 0.45f), c + v2(-0.38f, 0.82f), 0.07f, 0.06f), iron, light, 0.03f, 0.35f);
        draw(px, limb(c + v2(-0.38f, 0.82f), c + v2(-0.38f, 0.86f), 0.09f, 0.09f), iron, light, 0.02f, 0.3f);
        frames.whelk.push_back(store(atlas, px, 1.8f, 2.0f));
    }
    Pixels port(int(0.5f * kActor), int(0.5f * kActor), kActor);
    port.fill([&](Vec2 p) {
        float d = numen::length(p - v2(0.25f, 0.25f)) / 0.16f;
        if (d > 1) return Rgba{0, 0, 0, 0};
        float flick = fbm(p * 20.0f, 3, 47);
        return Rgba{1.0f, 0.55f + 0.3f * flick, 0.2f, (1 - d * d) * (0.7f + 0.3f * flick)};
    });
    frames.whelkPort = store(atlas, port, 0.5f, 0.5f);
}

void paintMoth(numen::render::Atlas &atlas, Frames &frames) {
    const Lighting light = form();
    for (int f = 0; f < 4; ++f) {
        Pixels px(int(1.6f * kActor), int(1.2f * kActor), kActor);
        float stroke = std::sin(float(f) / 4 * 6.283f);
        Vec2 c{0.8f, 0.6f};
        for (int side = -1; side <= 1; side += 2) {
            float s = float(side);
            float lift = stroke * 0.35f;
            std::vector<Vec2> fore = {c + v2(s * 0.05f, 0.08f), c + v2(s * 0.45f, 0.3f + lift), c + v2(s * 0.72f, 0.22f + lift * 1.2f), c + v2(s * 0.62f, 0.0f + lift * 0.6f),
                                      c + v2(s * 0.1f, -0.04f)};
            std::vector<Vec2> hind = {c + v2(s * 0.06f, -0.02f), c + v2(s * 0.5f, -0.04f + lift * 0.4f), c + v2(s * 0.42f, -0.32f + lift * 0.2f), c + v2(s * 0.1f, -0.22f)};
            auto wing = [&](Vec2 p, Vec3 n) {
                float mott = fbm(p * 7.0f, 4, 51);
                float vein = std::fabs(std::sin((std::atan2(p.y - c.y, (p.x - c.x) * s)) * 9.0f));
                Rgba col = mix(hex(0x5a4a3a), hex(0x8a7a62), mott);
                if (vein < 0.08f) col = scale(col, 0.7f);
                Vec2 spot = c + v2(s * 0.42f, 0.14f + lift);
                float d = numen::length(p - spot);
                if (d < 0.08f) col = d < 0.04f ? hex(0x1a1410) : hex(0xc0a070);
                Vec3 nn = numen::normalize(v3(n.x * 0.3f, n.y * 0.3f + stroke * 0.3f, 1));
                Rgba out = shadeWith(stuff(col, 0.05f, 10, 0.15f, 80, 0.1f), nn, p, light);
                out.a = 0.97f;
                return out;
            };
            draw(px, poly(hind, 0.08f), wing, 0.03f, 0.25f);
            draw(px, poly(fore, 0.1f), wing, 0.03f, 0.3f);
        }
        draw(px, limb(c + v2(0, 0.12f), c + v2(0, -0.28f), 0.075f, 0.035f), stuff(hex(0x6a5844), 0.05f, 10, 0.4f, 120, 0.1f), light, 0.03f, 0.35f);
        draw(px, blob(c + v2(0, 0.17f), v2(0.07f, 0.06f)), stuff(hex(0x5a4838), 0.05f, 10, 0.4f, 120, 0.1f), light, 0.02f, 0.3f);
        for (int side = -1; side <= 1; side += 2) {
            draw(px, limb(c + v2(float(side) * 0.03f, 0.21f), c + v2(float(side) * 0.16f, 0.36f), 0.012f, 0.008f), stuff(hex(0x4a3a2a), 0.05f, 10, 0, 1, 0.1f), light, 0.0f);
            draw(px, blob(c + v2(float(side) * 0.035f, 0.19f), v2(0.02f, 0.02f)), stuff(hex(0x1a1008), 0.9f, 80, 0, 1, 0.5f), light, 0.0f);
        }
        frames.moth.push_back(store(atlas, px, 1.6f, 1.2f));
    }
}

void paintBoss(numen::render::Atlas &atlas, Frames &frames) {
    const Lighting light = form();
    const float density = 64;
    auto rusty = [&](Vec2 p, Vec3 n, std::uint32_t seed, Rgba base) {
        float rust = fbm(p * 1.4f, 5, seed);
        float streak = fbm(v2(p.x * 9.0f, p.y * 0.6f), 3, seed + 1);
        Rgba col = mix(base, hex(0x6a3a22), smooth(0.45f, 0.75f, rust + 0.2f * streak));
        float plate = std::min(std::fabs(std::fmod(p.x * 1.25f + 10, 1.0f) - 0.5f), std::fabs(std::fmod(p.y * 1.6f + 10, 1.0f) - 0.5f));
        if (plate > 0.47f) col = scale(col, 0.55f);
        float barn = fbm(p * 7.0f, 3, seed + 3);
        if (barn > 0.68f && p.y < 2.0f) col = mix(col, hex(0x9a968a), smooth(0.68f, 0.75f, barn));
        float weed = fbm(v2(p.x * 3.0f, p.y * 9.0f), 3, seed + 5);
        if (p.y < 1.3f && weed > 0.55f) col = mix(col, hex(0x2a3a1a), 0.7f);
        return shadeWith(stuff(col, 0.35f * (1 - rust), 40, 0.1f, 20, 0.8f), n, p, light);
    };
    {
        const float W = 9, H = 6;
        Pixels px(int(W * density), int(H * density), density);
        Pixels lit(int(W * density), int(H * density), density);
        std::vector<Vec2> hull = {{0.3f, 0.2f}, {8.4f, 0.1f}, {8.8f, 1.6f}, {8.2f, 3.6f}, {6.8f, 4.9f}, {4.2f, 5.4f}, {1.8f, 5.0f}, {0.6f, 3.6f}, {0.1f, 1.6f}};
        draw(px, poly(hull, 1.4f), [&](Vec2 p, Vec3 n) { return rusty(p, n, 61, hex(0x3a3c3a)); }, 0.1f, 0.4f);
        draw(px, poly({{0.6f, 3.0f}, {2.6f, 3.4f}, {2.8f, 1.4f}, {0.5f, 1.2f}}, 0.2f), stuff(hex(0x120c0a), 0.3f, 20, 0.1f, 30, 0.6f), light, 0.15f, 0.6f);
        for (float x : {0.8f, 1.2f, 1.6f, 2.0f, 2.4f}) draw(px, limb(v2(x, 1.35f), v2(x + 0.05f, 3.25f), 0.05f, 0.05f), stuff(hex(0x2a2420), 0.5f, 40, 0.1f, 30, 0.7f), light, 0.03f, 0.3f);
        for (float x : {3.6f, 5.4f}) {
            draw(px, blob(v2(x, 3.9f), v2(0.42f, 0.42f)), stuff(hex(0x5a4a30), 0.7f, 50, 0.1f, 20, 0.8f), light, 0.06f, 0.5f);
            draw(px, blob(v2(x, 3.9f), v2(0.3f, 0.3f)), stuff(hex(0x1a0a06), 0.95f, 100, 0, 1, 1), light, 0.0f);
            glow(lit, v2(x, 3.9f), 0.5f, Rgba{1.0f, 0.35f, 0.12f, 0.9f}, 1.5f);
        }
        for (int i = 0; i < 9; ++i) {
            float x = 3.0f + float(i) * 0.6f;
            draw(px, poly({{x, 0.2f}, {x + 0.3f, 0.2f}, {x + 0.15f, -0.0f}}, 0.02f), stuff(hex(0x2a2622), 0.4f, 30, 0.1f, 20, 0.8f), light, 0.0f);
        }
        lit.region(v2(0.6f, 1.2f), v2(2.8f, 3.4f), [&](Vec2 p) {
            float coals = fbm(p * 5.0f, 4, 67);
            float d = numen::length(v2((p.x - 1.6f) / 1.1f, (p.y - 2.2f) / 1.0f));
            if (d > 1) return Rgba{0, 0, 0, 0};
            float bars = std::fabs(std::fmod(p.x * 2.5f + 10, 1.0f) - 0.5f) < 0.12f ? 0.35f : 1.0f;
            return Rgba{1.0f, 0.4f + 0.35f * coals, 0.1f + 0.1f * coals, (1 - d) * (0.5f + 0.5f * coals) * bars};
        });
        frames.hull = store(atlas, px, W, H, density);
        frames.hullGlow = store(atlas, lit, W, H, density);
    }
    {
        Pixels px(int(5.5f * density), int(1.1f * density), density);
        draw(px, rectShape(v2(0.1f, 0.15f), v2(5.4f, 0.95f), 0.25f), [&](Vec2 p, Vec3 n) { return rusty(p, n, 71, hex(0x3a3830)); }, 0.06f, 0.4f);
        for (float x = 0.5f; x < 5.2f; x += 0.5f) draw(px, blob(v2(x, 0.55f), v2(0.05f, 0.05f)), stuff(hex(0x5a5048), 0.6f, 50, 0, 1, 0.7f), light, 0.0f);
        draw(px, limb(v2(0.4f, 0.2f), v2(4.6f, 0.2f), 0.08f, 0.08f), stuff(hex(0x9a9a92), 0.9f, 80, 0.02f, 30, 0.6f), light, 0.03f, 0.3f);
        frames.arm = store(atlas, px, 5.5f, 1.1f, density);
    }
    {
        Pixels px(int(5.0f * density), int(1.0f * density), density);
        draw(px, poly({{0.1f, 0.2f}, {4.9f, 0.3f}, {4.9f, 0.7f}, {0.1f, 0.85f}}, 0.22f), [&](Vec2 p, Vec3 n) { return rusty(p, n, 73, hex(0x3c3a34)); }, 0.06f, 0.4f);
        frames.forearm = store(atlas, px, 5.0f, 1.0f, density);
    }
    {
        Pixels px(int(3.0f * density), int(2.4f * density), density);
        std::vector<Vec2> bucket = {{0.2f, 2.2f}, {2.8f, 2.2f}, {2.6f, 0.9f}, {1.8f, 0.2f}, {0.6f, 0.3f}, {0.2f, 0.9f}};
        draw(px, poly(bucket, 0.5f), [&](Vec2 p, Vec3 n) { return rusty(p, n, 77, hex(0x34342e)); }, 0.08f, 0.45f);
        for (int i = 0; i < 5; ++i) {
            float x = 0.5f + float(i) * 0.45f;
            draw(px, poly({{x, 0.35f}, {x + 0.3f, 0.3f}, {x + 0.12f, -0.0f + 0.02f}}, 0.04f), stuff(hex(0x6a6a64), 0.8f, 60, 0.05f, 20, 0.7f), light, 0.03f, 0.3f);
        }
        frames.claw = store(atlas, px, 3.0f, 2.4f, density);
    }
    {
        Pixels px(int(1.2f * density), int(3.0f * density), density);
        draw(px, limb(v2(0.6f, 0.1f), v2(0.6f, 2.7f), 0.42f, 0.36f), [&](Vec2 p, Vec3 n) { return rusty(p, n, 79, hex(0x2a2a28)); }, 0.05f, 0.4f);
        draw(px, rectShape(v2(0.1f, 2.6f), v2(1.1f, 2.95f), 0.06f), stuff(hex(0x2a2622), 0.4f, 30, 0.1f, 20, 0.7f), light);
        frames.stack = store(atlas, px, 1.2f, 3.0f, density);
    }
    {
        Pixels px(int(1.6f * density), int(1.6f * density), density);
        px.fill([&](Vec2 p) {
            float d = numen::length(p - v2(0.8f, 0.8f)) / 0.75f;
            if (d > 1) return Rgba{0, 0, 0, 0};
            float coals = fbm(p * 6.0f, 4, 83);
            return Rgba{1.0f, 0.5f + 0.4f * coals, 0.15f + 0.3f * coals * (1 - d), (1 - d * d) * (0.6f + 0.4f * coals)};
        });
        frames.furnace = store(atlas, px, 1.6f, 1.6f, density);
    }
}

void paintItems(numen::render::Atlas &atlas, Frames &frames) {
    const Lighting light = form();
    {
        Pixels px(int(0.4f * kActor), int(0.6f * kActor), kActor);
        draw(px, limb(v2(0.2f, 0.12f), v2(0.2f, 0.36f), 0.12f, 0.1f), [&](Vec2 p, Vec3 n) {
            float level = 0.32f;
            Rgba glass = p.y < level ? hex(0xc8781e) : hex(0x5a6a70);
            Rgba out = shadeWith(stuff(glass, 0.9f, 90, 0, 1, 0.7f), n, p, light);
            if (p.y < level) out = add(out, scale(hex(0xffa040), 0.35f * (1 - n.z * 0.5f)));
            out.a = p.y < level ? 0.95f : 0.55f;
            return out;
        }, 0.0f);
        draw(px, limb(v2(0.2f, 0.36f), v2(0.2f, 0.47f), 0.045f, 0.04f), [&](Vec2 p, Vec3 n) {
            Rgba out = shadeWith(stuff(hex(0x5a6a70), 0.9f, 90, 0, 1, 0.6f), n, p, light);
            out.a = 0.6f;
            return out;
        }, 0.0f);
        draw(px, limb(v2(0.2f, 0.47f), v2(0.2f, 0.54f), 0.045f, 0.045f), stuff(hex(0x8a6a48), 0.1f, 10, 0.2f, 80, 0.3f), light, 0.0f);
        frames.vial = store(atlas, px, 0.4f, 0.6f);
    }
    {
        Pixels px(int(1.0f * kActor), int(1.2f * kActor), kActor);
        Stuff coat = stuff(kCoat, 0.35f, 30, 0.06f, 60, 0.7f, 91);
        draw(px, limb(v2(0.5f, 1.15f), v2(0.5f, 1.02f), 0.025f, 0.025f), stuff(hex(0x3a3a3a), 0.6f, 40, 0, 1, 0.7f), light);
        draw(px, poly({{0.3f, 1.0f}, {0.7f, 1.0f}, {0.92f, 0.08f}, {0.5f, 0.02f}, {0.08f, 0.08f}}, 0.15f), coat, light);
        draw(px, poly({{0.38f, 1.0f}, {0.62f, 1.0f}, {0.55f, 0.6f}, {0.45f, 0.6f}}, 0.04f), stuff(kCoatDeep, 0.3f, 30, 0.06f, 60, 0.7f), light);
        draw(px, limb(v2(0.5f, 0.6f), v2(0.5f, 0.06f), 0.01f, 0.01f), stuff(scale(kCoatDeep, 0.7f), 0.2f, 20, 0, 1, 0.5f), light, 0.0f);
        frames.coat = store(atlas, px, 1.0f, 1.2f);
    }
    {
        Pixels px(int(1.0f * kActor), int(1.0f * kActor), kActor);
        Stuff rope = stuff(hex(0x8a7a5a), 0.05f, 10, 0.3f, 120, 0.4f, 93);
        for (int i = 0; i < 4; ++i)
            draw(px, blob(v2(0.42f, 0.32f + float(i) * 0.02f), v2(0.32f - float(i) * 0.02f, 0.2f - float(i) * 0.01f)), [&](Vec2 p, Vec3 n) {
                float d = numen::length(v2((p.x - 0.42f) / 0.3f, (p.y - 0.33f) / 0.18f));
                if (d < 0.6f) return Rgba{0, 0, 0, 0};
                float twist = std::fabs(std::sin(std::atan2(p.y - 0.33f, p.x - 0.42f) * 40.0f));
                return shadeWith(stuff(scale(rope.colour, 0.7f + 0.4f * twist), 0.05f, 10, 0.2f, 120, 0.4f), n, p, light);
            }, 0.03f, 0.3f);
        Stuff iron = stuff(hex(0x3a3a3c), 0.7f, 60, 0.05f, 30, 0.7f, 95);
        draw(px, limb(v2(0.72f, 0.3f), v2(0.72f, 0.85f), 0.03f, 0.03f), iron, light);
        for (int s = -1; s <= 1; ++s) {
            float a = float(s) * 0.9f;
            Vec2 base{0.72f, 0.32f};
            Vec2 mid = base + v2(std::sin(a) * 0.15f, -0.04f);
            Vec2 tip = mid + v2(std::sin(a) * 0.05f, 0.14f);
            draw(px, limb(base, mid, 0.025f, 0.022f), iron, light, 0.02f, 0.3f);
            draw(px, limb(mid, tip, 0.022f, 0.008f), iron, light, 0.02f, 0.3f);
        }
        draw(px, blob(v2(0.72f, 0.88f), v2(0.05f, 0.05f)), iron, light);
        frames.grapnel = store(atlas, px, 1.0f, 1.0f);
    }
    {
        Pixels px(int(0.7f * kActor), int(1.0f * kActor), kActor);
        Stuff tin = stuff(hex(0x3a4038), 0.5f, 40, 0.06f, 30, 0.6f, 97);
        draw(px, rectShape(v2(0.12f, 0.02f), v2(0.58f, 0.18f), 0.04f), tin, light);
        draw(px, blob(v2(0.35f, 0.44f), v2(0.2f, 0.26f)), [&](Vec2 p, Vec3 n) {
            Rgba out = shadeWith(stuff(hex(0xd8c090), 0.9f, 90, 0, 1, 0.5f), n, p, light);
            float d = numen::length(v2((p.x - 0.35f) / 0.08f, (p.y - 0.4f) / 0.14f));
            out = add(out, scale(hex(0xffb050), std::exp(-d * d) * 0.8f));
            out.a = 0.85f;
            return out;
        }, 0.0f);
        for (float x : {0.15f, 0.55f}) draw(px, limb(v2(x, 0.16f), v2(x, 0.72f), 0.018f, 0.018f), tin, light);
        draw(px, poly({{0.1f, 0.7f}, {0.6f, 0.7f}, {0.35f, 0.86f}}, 0.03f), tin, light);
        draw(px, blob(v2(0.35f, 0.9f), v2(0.12f, 0.08f)), [&](Vec2 p, Vec3 n) {
            if (numen::length(v2((p.x - 0.35f) / 0.12f, (p.y - 0.9f) / 0.08f)) < 0.6f) return Rgba{0, 0, 0, 0};
            return shadeWith(tin, n, p, light);
        });
        frames.lantern = store(atlas, px, 0.7f, 1.0f);
    }
    {
        Pixels px(int(0.5f * kActor), int(0.6f * kActor), kActor);
        px.fill([&](Vec2 p) {
            Vec2 q{(p.x - 0.25f) / 0.12f, (p.y - 0.25f) / 0.25f};
            float shape = q.y < 0 ? numen::length(q) : numen::length(v2(q.x / std::max(0.05f, 1 - q.y), q.y * 0.3f));
            if (shape > 1 || q.y > 1) return Rgba{0, 0, 0, 0};
            float core = std::exp(-(q.x * q.x * 4 + (q.y + 0.2f) * (q.y + 0.2f) * 2));
            return Rgba{1.0f, 0.6f + 0.35f * core, 0.2f + 0.6f * core, std::min(1.0f, (1 - shape) * 2.5f)};
        });
        frames.lampIcon = store(atlas, px, 0.5f, 0.6f);
    }
}

void paintParticles(numen::render::Atlas &atlas, Frames &frames) {
    auto radial = [&](float size, float density, float falloff) {
        Pixels px(int(size * density), int(size * density), density);
        px.fill([&](Vec2 p) {
            float d = numen::length(p - v2(size / 2, size / 2)) / (size / 2);
            if (d >= 1) return Rgba{1, 1, 1, 0};
            return Rgba{1, 1, 1, std::pow(1 - d, falloff)};
        });
        return store(atlas, px, size, size, density);
    };
    frames.glow = radial(1.0f, 128, 2.2f);
    frames.soft = radial(1.0f, 96, 1.1f);
    frames.dot = radial(0.25f, 96, 0.6f);
    {
        Pixels px(16, 48, 96);
        px.fill([&](Vec2 p) {
            Vec2 q{(p.x - 0.0833f) / 0.06f, (p.y - 0.25f) / 0.23f};
            float d = numen::length(q);
            return Rgba{1, 1, 1, d < 1 ? (1 - d) * (0.4f + 0.6f * smooth(1.0f, -1.0f, q.y)) : 0};
        });
        frames.drop = store(atlas, px, 16.0f / 96, 48.0f / 96, 96);
    }
    {
        Pixels px(8, 96, 96);
        px.fill([&](Vec2 p) {
            float x = std::fabs(p.x - 4.0f / 96) / (4.0f / 96);
            float y = p.y / 1.0f;
            return Rgba{1, 1, 1, (1 - x * x) * std::sin(y * 3.14159f) * (0.4f + 0.6f * y)};
        });
        frames.streak = store(atlas, px, 8.0f / 96, 1.0f, 96);
    }
    {
        Pixels px(128, 128, 128);
        px.fill([&](Vec2 p) {
            float d = numen::length(p - v2(0.5f, 0.5f)) / 0.5f;
            float n = fbm(p * 5.0f, 5, 301);
            float a = std::max(0.0f, 1 - d * (0.7f + 0.6f * n));
            return Rgba{1, 1, 1, a * a * (0.6f + 0.4f * n)};
        });
        frames.steam = store(atlas, px, 1, 1, 128);
    }
    {
        Pixels px(256, 128, 64);
        px.fill([&](Vec2 p) {
            Vec2 q{(p.x - 2.0f) / 2.0f, (p.y - 1.0f) / 1.0f};
            float d = numen::length(q);
            float n = fbm(p * 1.6f, 5, 311);
            float a = std::max(0.0f, 1 - d * (0.8f + 0.5f * n));
            return Rgba{1, 1, 1, a * a * (0.5f + 0.5f * n)};
        });
        frames.fog = store(atlas, px, 4, 2, 64);
    }
    {
        Pixels px(32, 32, 96);
        px.fill([&](Vec2 p) {
            Vec2 q = p - v2(16.0f / 96, 16.0f / 96);
            float d = numen::length(q) / (16.0f / 96);
            float cross = std::max(0.0f, 1 - std::min(std::fabs(q.x), std::fabs(q.y)) * 60) * std::max(0.0f, 1 - d);
            float core = std::pow(std::max(0.0f, 1 - d), 3.0f);
            return Rgba{1, 1, 1, std::min(1.0f, core + cross * 0.6f)};
        });
        frames.spark = store(atlas, px, 32.0f / 96, 32.0f / 96, 96);
    }
    {
        Pixels px(24, 24, 96);
        Stuff pale;
        pale.colour = Rgba{1, 1, 1, 1};
        pale.grain = 0;
        Lighting soft;
        soft.ambient = Rgba{0.8f, 0.8f, 0.8f, 1};
        soft.keyColour = Rgba{0.4f, 0.4f, 0.4f, 1};
        draw(px, poly({{0.02f, 0.05f}, {0.2f, 0.02f}, {0.23f, 0.17f}, {0.07f, 0.22f}}, 0.03f), pale, soft, 0.0f);
        frames.chip = store(atlas, px, 0.25f, 0.25f, 96);
    }
    {
        Pixels px(128, 48, 128);
        px.fill([&](Vec2 p) {
            Vec2 q{(p.x - 0.5f) / 0.5f, (p.y - 0.1875f) / 0.1875f};
            float d = numen::length(q);
            return Rgba{0, 0, 0, d < 1 ? std::pow(1 - d, 1.3f) : 0};
        });
        frames.shadow = store(atlas, px, 1, 0.375f, 128);
    }
}

using Stroke = std::vector<Vec2>;

Stroke arcOf(float cx, float cy, float rx, float ry, float from, float to) {
    Stroke out;
    int steps = std::max(4, int(std::fabs(to - from) / 12));
    for (int i = 0; i <= steps; ++i) {
        float a = (from + (to - from) * float(i) / float(steps)) * 3.14159265f / 180;
        out.push_back(v2(cx + rx * std::cos(a), cy + ry * std::sin(a)));
    }
    return out;
}

Stroke join(Stroke a, const Stroke &b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::vector<Stroke> letterform(char c) {
    auto L = [](std::initializer_list<Vec2> p) { return Stroke(p); };
    auto dot = [](float x, float y) { return Stroke{v2(x, y), v2(x, y)}; };
    switch (c) {
    case '0': return {arcOf(2, 3, 2, 3, 0, 360)};
    case '1': return {L({{2, 0}, {2, 6}, {0.9f, 5}}), L({{1.1f, 0}, {2.9f, 0}})};
    case '2': return {join(arcOf(2, 4.4f, 1.9f, 1.6f, 160, -40), L({{0, 0}, {4, 0}}))};
    case '3': return {join(arcOf(2, 4.6f, 1.8f, 1.4f, 150, -90), arcOf(2, 1.6f, 2, 1.6f, 90, -150))};
    case '4': return {L({{3, 0}, {3, 6}, {0, 1.8f}, {4, 1.8f}})};
    case '5': return {L({{3.8f, 6}, {0.4f, 6}, {0.2f, 3.4f}}), arcOf(2, 2, 2, 2, 130, -150)};
    case '6': return {arcOf(2.1f, 3, 1.9f, 3, 65, 200), arcOf(2, 1.9f, 2, 1.9f, 0, 360)};
    case '7': return {L({{0, 6}, {4, 6}, {1.5f, 0}}), L({{0, 6}, {0, 5.3f}})};
    case '8': return {arcOf(2, 4.6f, 1.7f, 1.4f, 0, 360), arcOf(2, 1.7f, 2, 1.7f, 0, 360)};
    case '9': return {arcOf(2, 4.1f, 2, 1.9f, 0, 360), arcOf(1.9f, 3, 1.9f, 3, 15, -115)};
    case 'A': return {L({{0, 0}, {2, 6}, {4, 0}}), L({{0.75f, 2}, {3.25f, 2}})};
    case 'B': return {L({{0, 0}, {0, 6}}), join(L({{0, 6}, {2.4f, 6}}), join(arcOf(2.4f, 4.6f, 1.4f, 1.4f, 90, -90), L({{0, 3.2f}}))),
                      join(L({{0, 3.2f}, {2.6f, 3.2f}}), join(arcOf(2.6f, 1.6f, 1.4f, 1.6f, 90, -90), L({{0, 0}})))};
    case 'C': return {arcOf(2.2f, 3, 2.1f, 3, 48, 312)};
    case 'D': return {L({{0, 0}, {0, 6}}), join(L({{0, 6}, {1.5f, 6}}), join(arcOf(1.5f, 3, 2.5f, 3, 90, -90), L({{0, 0}})))};
    case 'E': return {L({{0, 0}, {0, 6}}), L({{0, 6}, {3.6f, 6}}), L({{0, 3.1f}, {2.7f, 3.1f}}), L({{0, 0}, {3.8f, 0}}), L({{3.6f, 6}, {3.6f, 5.2f}}),
                      L({{3.8f, 0}, {3.8f, 0.8f}}), L({{2.7f, 2.6f}, {2.7f, 3.6f}})};
    case 'F': return {L({{0, 0}, {0, 6}}), L({{0, 6}, {3.7f, 6}}), L({{0, 3.1f}, {2.7f, 3.1f}}), L({{3.7f, 6}, {3.7f, 5.2f}}), L({{2.7f, 2.6f}, {2.7f, 3.6f}})};
    case 'G': return {join(arcOf(2.2f, 3, 2.1f, 3, 48, 330), L({{4.1f, 2.7f}, {2.5f, 2.7f}}))};
    case 'H': return {L({{0, 0}, {0, 6}}), L({{4, 0}, {4, 6}}), L({{0, 3}, {4, 3}})};
    case 'I': return {L({{2, 0}, {2, 6}})};
    case 'J': return {join(L({{3, 6}, {3, 1.6f}}), arcOf(1.6f, 1.6f, 1.4f, 1.6f, 0, -180))};
    case 'K': return {L({{0, 0}, {0, 6}}), L({{4, 6}, {0, 2.2f}}), L({{1.4f, 3.4f}, {4, 0}})};
    case 'L': return {L({{0, 6}, {0, 0}, {3.8f, 0}}), L({{3.8f, 0}, {3.8f, 0.8f}})};
    case 'M': return {L({{0, 0}, {0, 6}, {2, 1.2f}, {4, 6}, {4, 0}})};
    case 'N': return {L({{0, 0}, {0, 6}, {4, 0}, {4, 6}})};
    case 'O': return {arcOf(2, 3, 2.1f, 3, 0, 360)};
    case 'P': return {L({{0, 0}, {0, 6}}), join(L({{0, 6}, {2.5f, 6}}), join(arcOf(2.5f, 4.5f, 1.5f, 1.5f, 90, -90), L({{0, 3}})))};
    case 'Q': return {arcOf(2, 3, 2.1f, 3, 0, 360), L({{2.4f, 1.2f}, {4.2f, -0.6f}})};
    case 'R': return {L({{0, 0}, {0, 6}}), join(L({{0, 6}, {2.5f, 6}}), join(arcOf(2.5f, 4.5f, 1.5f, 1.5f, 90, -90), L({{0, 3}}))), L({{1.8f, 3}, {4, 0}})};
    case 'S': return {join(arcOf(2, 4.5f, 1.9f, 1.5f, 25, 270), arcOf(2, 1.5f, 2, 1.5f, 90, -155))};
    case 'T': return {L({{0, 6}, {4, 6}}), L({{2, 6}, {2, 0}}), L({{0, 6}, {0, 5.2f}}), L({{4, 6}, {4, 5.2f}})};
    case 'U': return {join(L({{0, 6}, {0, 1.8f}}), join(arcOf(2, 1.8f, 2, 1.8f, 180, 360), L({{4, 6}})))};
    case 'V': return {L({{0, 6}, {2, 0}, {4, 6}})};
    case 'W': return {L({{0, 6}, {1, 0}, {2, 4.2f}, {3, 0}, {4, 6}})};
    case 'X': return {L({{0, 6}, {4, 0}}), L({{4, 6}, {0, 0}})};
    case 'Y': return {L({{0, 6}, {2, 3}, {4, 6}}), L({{2, 3}, {2, 0}})};
    case 'Z': return {L({{0, 6}, {4, 6}, {0, 0}, {4, 0}}), L({{0, 6}, {0, 5.2f}}), L({{4, 0}, {4, 0.8f}})};
    case '-': return {L({{0.8f, 3}, {3.2f, 3}})};
    case ':': return {dot(2, 0.5f), dot(2, 3.6f)};
    case '!': return {L({{2, 6}, {2, 2}}), dot(2, 0.4f)};
    case '/': return {L({{0.5f, -0.2f}, {3.5f, 6.2f}})};
    case '.': return {dot(2, 0.4f)};
    case ',': return {dot(2.1f, 0.5f), L({{2.2f, 0.4f}, {1.6f, -0.9f}})};
    case '\'': return {L({{2, 6.2f}, {1.8f, 4.8f}})};
    case 'x': return {L({{0.6f, 4}, {3.4f, 0}}), L({{3.4f, 4}, {0.6f, 0}})};
    default: return {};
    }
}

struct Pen {
    Vec2 a, b;
    float width;
};

std::vector<Pen> pens(const std::vector<Stroke> &strokes, Vec2 origin, Vec2 unit, float thick, float thin) {
    std::vector<Pen> out;
    auto place = [&](Vec2 g) { return v2(origin.x + g.x * unit.x, origin.y + g.y * unit.y); };
    auto width = [&](Vec2 a, Vec2 b) {
        Vec2 d = b - a;
        float l = numen::length(d);
        if (l < 1e-5f) return thick * 1.35f;
        float vertical = std::fabs(d.y) / l;
        return thin + (thick - thin) * std::pow(vertical, 1.4f);
    };
    for (const Stroke &s : strokes) {
        for (std::size_t i = 0; i + 1 < s.size(); ++i) {
            Vec2 a = place(s[i]), b = place(s[i + 1]);
            out.push_back({a, b, width(a, b)});
        }
        if (s.size() < 2) continue;
        for (int end = 0; end < 2; ++end) {
            Vec2 g = end == 0 ? s.front() : s.back(), h = end == 0 ? s[1] : s[s.size() - 2];
            Vec2 d = g - h;
            float l = numen::length(d);
            if (l < 1e-5f || std::fabs(d.y) / l < 0.6f) continue;
            if (g.y > 0.05f && g.y < 5.95f) continue;
            Vec2 p = place(g);
            float half = thick * 0.9f;
            out.push_back({v2(p.x - half, p.y), v2(p.x + half, p.y), thin * 1.1f});
        }
    }
    return out;
}

float inkDistance(const std::vector<Pen> &list, Vec2 p) {
    float best = 1e9f;
    for (const Pen &s : list) {
        Vec2 ab = s.b - s.a;
        float l2 = numen::dot(ab, ab);
        float t = l2 > 1e-10f ? std::clamp(numen::dot(p - s.a, ab) / l2, 0.0f, 1.0f) : 0.0f;
        float d = numen::length(p - (s.a + ab * t)) - s.width * 0.5f;
        best = std::min(best, d);
    }
    return best;
}

void ink(Pixels &px, const std::vector<Pen> &list, float outline, const std::function<Rgba(Vec2, float)> &fill, Rgba edge, Vec2 shadow) {
    float e = 1.0f / px.scale();
    for (int y = 0; y < px.height(); ++y)
        for (int x = 0; x < px.width(); ++x) {
            Vec2 p = px.point(x, y);
            float d = inkDistance(list, p);
            float back = inkDistance(list, p - shadow);
            float shade = clamp01(0.5f - (back - outline) * px.scale()) * 0.6f;
            float rim = clamp01(0.5f - (d - outline) * px.scale());
            float body = clamp01(0.5f - d * px.scale());
            if (shade <= 0 && rim <= 0) continue;
            float gx = inkDistance(list, p + v2(e, 0)) - d, gy = inkDistance(list, p + v2(0, e)) - d;
            Vec3 n = numen::normalize(v3(-gx / e * 0.6f, -gy / e * 0.6f, 1));
            if (d > -0.004f) n = v3(0, 0, 1);
            Rgba under = Rgba{edge.r, edge.g, edge.b, std::max(rim * edge.a, shade * edge.a)};
            Rgba top = fill(p, d);
            float a = body;
            Rgba c{top.r * a + under.r * (1 - a), top.g * a + under.g * (1 - a), top.b * a + under.b * (1 - a), a + under.a * (1 - a)};
            if (c.a <= 0) continue;
            c.r /= c.a;
            c.g /= c.a;
            c.b /= c.a;
            px.normalNext(a > 0.5f ? n : v3(0, 0, 1));
            px.over(x, y, c);
        }
}

void paintType(numen::render::Atlas &atlas, Frames &frames) {
    const char *letters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ-:!/.,'x";
    const float density = 112;
    for (const char *c = letters; *c; ++c) {
        Pixels px(int(0.5f * density), int(0.75f * density), density);
        bool small = *c == 'x';
        Vec2 origin = small ? v2(0.11f, 0.1f) : v2(0.075f, 0.1f);
        Vec2 unit = small ? v2(0.07f, 0.085f) : v2(0.0875f, 0.0933f);
        std::vector<Pen> list = pens(letterform(*c), origin, unit, 0.088f, 0.03f);
        ink(px, list, 0.026f, [](Vec2 p, float d) {
            float k = 0.86f + 0.14f * clamp01((p.y - 0.1f) / 0.56f);
            float bevel = d < -0.012f ? 1.0f : 0.92f;
            return Rgba{k * bevel, k * bevel, k * bevel, 1};
        }, Rgba{0.04f, 0.03f, 0.03f, 0.85f}, v2(0.012f, -0.016f));
        int index = store(atlas, px, 0.5f, 0.75f, density);
        if (index == atlas.white()) continue;
        frames.font[std::size_t(*c)] = index;
    }
    {
        const float W = 8.0f, H = 1.6f, density2 = 128;
        Pixels px(int(W * density2), int(H * density2), density2);
        const char *word = "TIDEWICK";
        float height = 1.05f, unitY = height / 6, unitX = unitY * 0.92f, advance = unitX * 4 + 0.3f;
        float total = advance * float(std::strlen(word)) - 0.3f;
        std::vector<Pen> list;
        for (std::size_t i = 0; i < std::strlen(word); ++i) {
            std::vector<Pen> one = pens(letterform(word[i]), v2((W - total) * 0.5f + advance * float(i), 0.3f), v2(unitX, unitY), 0.17f, 0.055f);
            list.insert(list.end(), one.begin(), one.end());
        }
        ink(px, list, 0.05f, [](Vec2 p, float d) {
            float t = clamp01((p.y - 0.3f) / 1.05f);
            Rgba low{0.55f, 0.36f, 0.14f, 1}, high{1.0f, 0.88f, 0.58f, 1};
            Rgba c = mix(low, high, t);
            float edge = clamp01(-d / 0.03f);
            float shine = std::exp(-std::pow((t - 0.62f) / 0.08f, 2.0f)) * 0.35f;
            return Rgba{c.r * (0.8f + 0.2f * edge) + shine, c.g * (0.8f + 0.2f * edge) + shine * 0.9f, c.b * (0.8f + 0.2f * edge) + shine * 0.6f, 1};
        }, Rgba{0.02f, 0.02f, 0.03f, 0.85f}, v2(0.05f, -0.06f));
        frames.logo = store(atlas, px, W, H, density2);
    }
}


}

void paintHero(numen::render::Atlas &atlas, Frames &frames) {
    frames.white = atlas.white();
    paintHeroFrames(atlas, frames);
}

void paintActors(numen::render::Atlas &atlas, Frames &frames) {
    frames.white = atlas.white();
    paintBoss(atlas, frames);
    paintWhelk(atlas, frames);
    paintCrab(atlas, frames);
    paintEel(atlas, frames);
    paintMoth(atlas, frames);
    paintItems(atlas, frames);
    paintParticles(atlas, frames);
    paintType(atlas, frames);
}

}
