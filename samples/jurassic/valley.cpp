#include "valley.hpp"

#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace jurassic {

namespace {

using nvmen::length;
using nvmen::lerp;
using nvmen::normalize;

constexpr float kLength = 206;

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float mix(float a, float b, float t) { return a + (b - a) * t; }

float chance(int a, int b, std::uint32_t salt) { return nvmen::procedural::unit(nvmen::procedural::hash(a, b, salt)); }

Vec2 beside(float off, float z) { return {riverAt(z) + off, z}; }

struct Mark {
    float t = 0;
    Vec3 eye;
    Vec3 look;
    float lens = 0.8f;
    float roll = 0;
};

enum class Frame { World, Body, Head };

struct Shot {
    float start = 0;
    Frame frame = Frame::World;
    int actor = 0;
    bool head = false;
    std::vector<Mark> marks;
};

const std::vector<Shot> &film() {
    static const std::vector<Shot> shots = {
        {0, Frame::World, 0, false, {{0, {6, 66, -400}, {-34, 4, -130}, 0.6f, 0}, {0.5f, {0, 34, -290}, {-46, 6, -104}, 0.6f, 0.02f}, {1, {-22, 9, -172}, {-55, 7, -84}, 0.64f, 0}}},
        {17, Frame::Body, 0, false, {{0, {7.5f, 0.9f, 25}, {0, 6.5f, 3}, 0.86f, 0}, {0.5f, {6.4f, 0.8f, 15}, {0, 6.5f, 4}, 0.98f, 0.02f}, {1, {6.4f, 1.0f, 6.0f}, {0.4f, 5.2f, 1.5f}, 1.04f, 0.04f}}},
        {31, Frame::Body, 0, true, {{0, {13, 4, 6}, {}, 0.7f, 0}, {0.5f, {11, 9, 12}, {}, 0.6f, -0.03f}, {1, {5.4f, 12.8f, 12.4f}, {}, 0.55f, -0.05f}}},
        {45, Frame::Body, 1, false, {{0, {43, 2.6f, 26}, {0, 4.6f, 14}, 0.72f, 0}, {0.6f, {40, 1.7f, 10}, {0, 4.8f, 10}, 0.76f, 0}, {1, {37, 1.9f, 0}, {0, 5, 8}, 0.78f, 0}}},
        {58, Frame::Body, 4, false, {{0, {6.6f, 0.8f, 6.4f}, {0, 1.4f, 1.6f}, 0.66f, 0}, {0.5f, {6.0f, 1.0f, 2.6f}, {0, 1.6f, 0.7f}, 0.74f, 0.02f}, {1, {5.4f, 1.5f, -1.8f}, {0, 1.8f, 0}, 0.78f, 0.03f}}},
        {72, Frame::Body, 4, false, {{0, {-5.2f, 2.9f, -3.4f}, {0, 2.2f, 0.4f}, 0.62f, 0}, {0.5f, {-4.2f, 3.3f, -0.6f}, {0, 2.3f, 0.7f}, 0.62f, -0.02f}, {1, {-3.6f, 3.0f, 2.4f}, {0, 1.9f, 1.2f}, 0.66f, -0.04f}}},
        {82, Frame::Body, 8, false, {{0, {12.6f, 1.0f, 9.6f}, {-1, 0.8f, 0.6f}, 0.44f, 0}, {1, {9.6f, 0.8f, 7.6f}, {-1, 0.9f, 0.6f}, 0.48f, 0}}},
        {95, Frame::Head, 14, false, {{0, {-1.9f, 0.25f, 1.15f}, {0, 0.05f, 0.3f}, 0.42f, 0}, {1, {-1.05f, 0.14f, 0.72f}, {0, 0.07f, 0.28f}, 0.38f, 0.03f}}},
        {104, Frame::Body, 14, false, {{0, {-5.4f, 0.7f, 8.4f}, {0, 1.9f, 1.8f}, 0.7f, 0}, {0.5f, {-4.8f, 0.8f, 6.2f}, {0, 2.0f, 1.8f}, 0.76f, -0.02f}, {1, {-3.6f, 1.0f, 5.4f}, {0, 2.2f, 2.0f}, 0.8f, -0.04f}}},
        {117, Frame::Body, 14, true, {{0, {2.4f, 1.6f, 7.2f}, {}, 0.62f, 0.02f}, {1, {1.3f, 2.0f, 5.4f}, {}, 0.66f, 0.05f}}},
        {122.6f, Frame::Body, 6, false, {{0, {6.4f, 1.0f, 5.6f}, {0, 0.9f, -0.6f}, 0.8f, 0}, {1, {5.2f, 1.2f, -2.8f}, {0, 0.9f, 0.6f}, 0.86f, 0.05f}}},
        {130, Frame::Body, 14, false, {{0, {3.4f, 0.9f, 9.6f}, {0, 1.8f, 1}, 0.78f, 0.03f}, {1, {5.8f, 1.1f, 3.0f}, {0, 1.8f, 1.2f}, 0.84f, -0.03f}}},
        {138, Frame::Body, 5, false, {{0, {8.2f, 1.2f, -8.0f}, {-3.4f, 1.6f, -1.6f}, 0.56f, 0}, {0.5f, {5.0f, 1.3f, -11.6f}, {-4.4f, 1.8f, -1.8f}, 0.52f, 0.02f}, {1, {0.6f, 1.7f, -13.0f}, {-4.6f, 1.7f, -2.0f}, 0.54f, 0.03f}}},
        {157, Frame::Body, 15, false, {{0, {4.6f, 1.2f, -5.6f}, {0, 1.9f, 1.2f}, 0.74f, 0}, {1, {3.0f, 1.9f, -9.5f}, {0, 1.7f, 2}, 0.7f, 0}}},
        {168, Frame::Body, 1, false, {{0, {8.5f, 2.2f, -13}, {0, 6, 9}, 0.86f, 0}, {0.3f, {12, 9, -24}, {0, 7.5f, 14}, 0.82f, 0}, {0.65f, {17, 24, -50}, {0, 6, 34}, 0.76f, 0}, {1, {26, 58, -104}, {4, 0, 90}, 0.7f, 0}}},
    };
    return shots;
}

float along(const std::vector<Mark> &marks, float t, float (*value)(const Mark &)) {
    if (t <= marks.front().t) return value(marks.front());
    if (t >= marks.back().t) return value(marks.back());
    std::size_t k = 0;
    while (k + 2 < marks.size() && marks[k + 1].t <= t) ++k;
    const auto slope = [&](std::size_t i) { return (value(marks[i + 1]) - value(marks[i])) / (marks[i + 1].t - marks[i].t); };
    const auto tangent = [&](std::size_t i) {
        if (i == 0) return slope(0);
        if (i + 1 == marks.size()) return slope(i - 1);
        const float a = slope(i - 1), b = slope(i);
        return a * b <= 0 ? 0.0f : 2 * a * b / (a + b);
    };
    const float h = marks[k + 1].t - marks[k].t, u = (t - marks[k].t) / h, uu = u * u, uuu = uu * u;
    return (2 * uuu - 3 * uu + 1) * value(marks[k]) + (uuu - 2 * uu + u) * h * tangent(k) + (3 * uu - 2 * uuu) * value(marks[k + 1]) + (uuu - uu) * h * tangent(k + 1);
}

}

float riverAt(float z) { return 46 * std::sin(z / 165) + 17 * std::sin(z / 71 + 1.3f); }
float riverWidth(float z) { return 17 + 4 * std::sin(z / 97 + 0.6f); }

Bearing Actor::at(float time) const {
    Bearing out;
    out.time = time;
    std::size_t k = 0;
    while (k + 1 < beats.size() && beats[k + 1].time <= time) ++k;
    const Beat &a = beats[k], &b = beats[std::min(k + 1, beats.size() - 1)];
    const float t = b.time > a.time ? smooth(a.time, b.time, time) : 0;
    out.speed = mix(a.speed, b.speed, t);
    out.look = mix(a.look, b.look, t);
    out.bow = mix(a.bow, b.bow, t);
    out.jaw = mix(a.jaw, b.jaw, t);
    out.crouch = mix(a.crouch, b.crouch, t);
    out.alarm = mix(a.alarm, b.alarm, t);
    out.lean = mix(a.lean, b.lean, t);
    if (track) {
        out.distance = track->distance(time);
        out.cycle = track->cycle(time);
    }
    return out;
}

Valley::Valley(float detail) {
    shape();
    cast(detail);
    grow();
}

float Valley::length() const { return kLength; }
int Valley::shots() const { return static_cast<int>(film().size()); }
float Valley::shotStart(int k) const { return k >= shots() ? kLength : film()[static_cast<std::size_t>(std::max(k, 0))].start; }

void Valley::shape() {
    nvmen::procedural::TerrainRecipe recipe;
    recipe.seed = 41;
    recipe.resolution = 385;
    recipe.size = 26000;
    recipe.baseHeight = 5;
    recipe.hillHeight = 170;
    recipe.hillScale = 2100;
    recipe.mountainHeight = 1500;
    recipe.mountainScale = 4200;
    recipe.ridgeShare = 0.62f;
    recipe.mountainCover = 0.8f;
    recipe.octaves = 9;
    recipe.warp = 700;
    recipe.warpScale = 5200;
    recipe.peakSharpness = 1.3f;
    recipe.basins.push_back({{0, 0}, 3600, 3, 0.3f, 4});
    distant_ = std::make_shared<nvmen::procedural::Heightfield>(nvmen::procedural::generate(recipe));
    constexpr int kSide = 701;
    constexpr float kSpacing = 2.5f;
    ground_ = std::make_shared<nvmen::procedural::Heightfield>(kSide, kSide, kSpacing, Vec2{-0.5f * kSpacing * (kSide - 1), -0.5f * kSpacing * (kSide - 1)});
    const nvmen::procedural::Noise noise(12);
    for (int row = 0; row < kSide; ++row) {
        for (int column = 0; column < kSide; ++column) {
            const Vec3 at = ground_->position(column, row);
            const float off = std::fabs(at.x - riverAt(at.z)) - riverWidth(at.z);
            const float broad = noise.solidFbm({at.x / 95, 0, at.z / 95}, {4, 1, 2, 0.5f}), small = noise.solidFbm({at.x / 9, 3, at.z / 9}, {3, 1, 2, 0.5f});
            float h = off < 0 ? -0.25f - 2.4f * smooth(0, 9, -off) : mix(-0.25f, 1.25f, smooth(0, 11, off));
            h += smooth(4, 40, off) * (0.75f * broad + 0.16f * small) + 0.07f * small;
            const float far = smooth(150, 640, off);
            h += far * (5 + 30 * std::max(0.0f, noise.solidFbm({at.x / 330, 7, at.z / 330}, {4, 1, 2, 0.5f}) + 0.35f));
            const float edge = smooth(620, 850, std::max(std::fabs(at.x), std::fabs(at.z)));
            ground_->set(column, row, mix(h, distant_->sample({at.x, at.z}), edge));
        }
    }
    for (int row = 0; row < distant_->rows; ++row) {
        for (int column = 0; column < distant_->columns; ++column) {
            const Vec3 at = distant_->position(column, row);
            const float keep = smooth(760, 900, std::max(std::fabs(at.x), std::fabs(at.z)));
            distant_->set(column, row, at.y * keep - (1 - keep) * 160);
        }
    }
}

void Valley::cast(float detail) {
    const auto made = [&](Kind kind, std::uint32_t seed, float share) { return std::make_shared<const Beast>(jurassic::beast(kind, seed, detail * share)); };
    for (int k = 0; k < kKinds; ++k)
        for (float share : {1.0f, 0.55f, 0.27f}) coats_[static_cast<std::size_t>(k)].push_back(made(static_cast<Kind>(k), 7, share));
    const auto first = [&](Kind kind) { return coats_[static_cast<std::size_t>(kind)].front(); };
    const auto sauropod = first(Kind::Brachiosaurus), plated = first(Kind::Stegosaurus), hunter = first(Kind::Allosaurus), runner = first(Kind::Dryosaurus);
    const auto add = [&](const std::shared_ptr<const Beast> &beast, const std::vector<Vec2> &points, float start, float size, std::vector<Beat> beats) {
        Actor actor;
        actor.kind = beast->kind;
        actor.walker = std::make_shared<Walker>(beast, Route(points), ground_.get(), size, static_cast<std::uint32_t>(actors_.size() * 13 + 3));
        actor.beats = std::move(beats);
        auto track = std::make_shared<Track>();
        track->pace = beast->stride * size;
        const int count = static_cast<int>((kLength + 2) * Track::kRate);
        float gone = start, cycle = start / track->pace;
        for (int k = 0; k <= count; ++k) {
            track->gone.push_back(gone);
            track->cycles.push_back(cycle);
            const float speed = actor.at(static_cast<float>(k) / Track::kRate).speed;
            gone += speed / Track::kRate;
            if (speed > 1e-4f) cycle += speed / Track::kRate / strideAt(*beast, speed, size);
        }
        actor.track = track;
        actor.walker->follow(track);
        actors_.push_back(std::move(actor));
    };
    const auto lane = [](float off, float from, float to, float wander, float turn) {
        std::vector<Vec2> out;
        for (float z = from; z <= to; z += 22) out.push_back(beside(off + wander * std::sin(z / 38 + turn), z));
        return out;
    };
    const float offs[4] = {-52, -61, -46, -57}, back[4] = {70, 36, 4, 52}, sizes[4] = {1, 0.93f, 0.86f, 0.44f};
    for (int k = 0; k < 4; ++k) {
        const float pace = 1.22f + 0.03f * static_cast<float>(k % 2);
        const auto turn = static_cast<float>(k);
        std::vector<Beat> beats = {{0, pace}, {22 + turn * 3, pace, 0.1f}, {33, pace, k == 0 ? 0.35f : -0.2f, 0.05f}, {43, pace, k == 0 ? 0.5f : 0.1f, -0.04f}, {60, pace, -0.1f}, {110, pace, 0.25f}, {126, pace, 0.4f}, {150, pace}, {kLength, pace, 0.05f}};
        add(sauropod, lane(offs[k], -210, 420, 2.5f, turn), back[k], sizes[k], beats);
    }
    for (int k = 0; k < 2; ++k) {
        const auto lag = static_cast<float>(k);
        std::vector<Beat> beats = {{0, 0.72f}, {57, 0.72f}, {64, 0.72f, 0.25f, 0.05f}, {72, 0.72f, -0.2f, 0.15f}, {90, 0.6f, 0, 0.35f}, {120, 0.6f}, {k == 1 ? 134.0f : 150.0f, 0.6f, -0.1f},
                                  {k == 1 ? 139.0f : 156.0f, k == 1 ? 0.0f : 0.5f, 0.45f, 0.1f, 0, 0.1f, k == 1 ? 0.9f : 0.1f}, {153, k == 1 ? 0.0f : 0.5f, 0.55f, 0.1f, 0.15f, 0.2f, k == 1 ? 1.0f : 0.1f}, {161, k == 1 ? 0.0f : 0.6f, 0.4f, 0, 0, 0, 0.35f}, {170, 0.7f}, {kLength, 0.7f}};
        add(plated, lane(-96 - 9 * lag, 20, 330, 2.0f, lag * 2), 46 - 13 * lag, k == 0 ? 1 : 0.94f, beats);
    }
    for (int k = 0; k < 8; ++k) {
        const auto n = static_cast<float>(k);
        const float early = 0.5f * chance(k, 1, 9), startled = 104 + 3 * chance(k, 2, 9), bolt = 120.4f + 1.1f * chance(k, 3, 9), fast = 8.2f + 1.5f * chance(k, 4, 9);
        const bool drinks = k % 3 != 1;
        std::vector<Beat> beats = {{0, 0.0f, 0.2f, 0.5f}, {40 + n, 0, -0.3f}, {52 + n, 0.7f}, {60 + n, 0.0f, 0.3f, 0.7f}, {80 + early * 4, 0, 0.35f, drinks ? 1.35f : 0.2f, 0, drinks ? 1.0f : 0.0f},
                                  {92 + early * 6, 0, 0.3f, drinks ? 1.4f : -0.05f, 0.1f, drinks ? 1.0f : 0.0f}, {startled, 0, -0.5f, 0.1f}, {startled + 1.2f, 0, -1.0f, -0.12f}, {bolt, 0, -1.0f, -0.12f, 0, 0.3f}, {bolt + 1.3f, fast, -0.2f, 0.1f, 0.15f, 0, 0.3f, 1},
                                  {bolt + 13, fast, 0, 0.1f, 0.1f, 0, 0.2f, 1}, {bolt + 20, 2.2f}, {kLength, 1.6f}};
        add(runner, lane(-20.5f - 1.6f * static_cast<float>((k % 4) * 2 + k / 4), 150, 850, 1.4f, 0.08f * n), 8 + 5.4f * static_cast<float>(k / 2) + 2.1f * static_cast<float>(k % 2), 0.9f + 0.03f * n, beats);
    }
    const std::vector<Vec2> chase = {beside(-168, 110), beside(-136, 132), beside(-108, 150), beside(-82, 164), beside(-60, 182), beside(-45, 206), beside(-41, 246), beside(-48, 296), beside(-72, 336), beside(-112, 362), beside(-170, 372)};
    add(hunter, chase, 38, 1, {{0, 0}, {95, 0, 0.1f, 0.05f, 0.06f, 0.4f}, {100, 0, -0.12f, 0.1f, 0.12f, 0.55f}, {104, 1.2f, 0, 0.12f, 0.08f, 0.6f}, {114, 1.5f, 0.05f, 0.12f, 0.08f, 0.55f}, {116.8f, 0.25f, 0, 0, 0.1f, 0.2f}, {118.0f, 0, 0, -0.14f, 1.0f, 0},
                               {120.6f, 0, 0.05f, -0.02f, 0.95f, 0.05f}, {122.0f, 2.5f, 0, 0.05f, 0.3f, 0.2f, 0, 0.6f}, {124.0f, 8.4f, 0, 0.1f, 0.35f, 0.1f, 0, 1}, {136.0f, 8.4f, 0, 0.08f, 0.4f, 0.1f, 0, 1}, {144, 1.6f, 0.2f, 0, 0.35f}, {kLength, 1.4f, 0}});
    const std::vector<Vec2> meeting = {beside(-190, 128), beside(-165, 132), beside(-140, 137), beside(-125, 140), beside(-115, 141), beside(-110.5f, 136), beside(-113, 129), beside(-124, 126), beside(-145, 124), beside(-190, 118)};
    add(hunter, meeting, 34.5f, 0.95f, {{0, 0}, {118, 0}, {122, 1.9f}, {138, 1.9f, 0, 0.08f, 0.1f, 0.2f}, {143, 0.5f, 0.3f, 0, 0.15f, 0.3f}, {145, 0, 0.35f, -0.25f, 0.95f, 0.1f}, {148.6f, 0, 0.35f, -0.12f, 0.85f, 0.2f}, {151, 0, 0.45f, 0.1f, 0.25f, 0.5f, 0.3f}, {154.5f, 0, 0.5f, 0, 0.1f, 0.3f},
                                    {158, 1.5f, 0.35f}, {166, 1.7f, 0}, {kLength, 1.6f}});
    voices_ = {{9, 1, Call::Boom, 0.8f}, {24, 0, Call::Boom, 1}, {36, 2, Call::Boom, 0.7f}, {41.5f, 0, Call::Boom, 0.9f}, {52, 1, Call::Boom, 0.8f}, {62, 4, Call::Grunt, 0.8f}, {76, 4, Call::Grunt, 0.6f}, {87, 8, Call::Honk, 0.5f}, {98.5f, 14, Call::Growl, 0.8f},
               {104.8f, 7, Call::Honk, 0.8f}, {106.4f, 10, Call::Honk, 0.7f}, {109, 14, Call::Growl, 0.6f}, {117.6f, 14, Call::Roar, 1}, {120.8f, 9, Call::Honk, 1}, {121.5f, 12, Call::Honk, 0.9f}, {123.2f, 8, Call::Honk, 0.8f}, {127, 14, Call::Growl, 0.9f},
               {133, 14, Call::Growl, 1}, {140, 5, Call::Grunt, 1}, {144.7f, 15, Call::Roar, 0.95f}, {149.6f, 5, Call::Grunt, 1}, {152.4f, 5, Call::Grunt, 0.8f}, {159.5f, 15, Call::Growl, 0.7f}, {173, 1, Call::Boom, 0.9f}, {181, 0, Call::Boom, 1}, {190, 2, Call::Boom, 0.8f}};
}

void Valley::pose(float time) {
    for (Actor &actor : actors_) actor.walker->pose(actor.at(time));
}

nvmen::render::MeshData Valley::soft(int k, int level) const {
    nvmen::render::MeshData out;
    const Actor &a = actor(k);
    a.walker->wear(coats_[static_cast<std::size_t>(a.kind)][static_cast<std::size_t>(std::clamp(level, 0, 2))]->skin, out);
    return out;
}

nvmen::render::MeshData Valley::hard(int k, int level) const {
    nvmen::render::MeshData out;
    const Actor &a = actor(k);
    a.walker->wear(coats_[static_cast<std::size_t>(a.kind)][static_cast<std::size_t>(std::clamp(level, 0, 2))]->hard, out);
    return out;
}

Vec3 Valley::middle(int k) const {
    const Actor &a = actor(k);
    const Beast &b = a.walker->beast();
    return a.walker->place(b.spine.front(), b.bones[static_cast<std::size_t>(b.spine.front())].tail);
}

Vec3 Valley::mouth(int k) const {
    const Actor &a = actor(k);
    const Beast &b = a.walker->beast();
    return a.walker->place(b.head, b.bones[static_cast<std::size_t>(b.head)].tail);
}

std::vector<Tread> Valley::treads(float before, float after) const {
    std::vector<Tread> out;
    if (after <= before || after - before > 0.5f) return out;
    for (int k = 0; k < actors(); ++k) {
        const Actor &a = actor(k);
        const float size = a.walker->size();
        for (const Step &step : a.walker->footfalls(a.track->cycle(before), a.track->cycle(after))) out.push_back({step.place, a.walker->beast().weight * size * size * size, static_cast<int>(a.kind), k, a.at(after).speed});
    }
    return out;
}

Vec3 Valley::spot(int k, Vec3 offset, float time) const {
    const Actor &actor = actors_[static_cast<std::size_t>(k)];
    const Bearing now = actor.at(time);
    const Route &route = actor.walker->route();
    const float heading = route.heading(now.distance), size = actor.walker->size();
    const Vec2 at = route.at(now.distance);
    const float base = (ground_->sample(at) * 2 + ground_->sample(route.at(now.distance + 2)) + ground_->sample(route.at(now.distance - 2))) / 4;
    return Vec3{at.x, base, at.y} + Quat::axisAngle({0, 1, 0}, heading).rotate(offset * size);
}

Eye Valley::eye(float time) const {
    const float t = std::clamp(time, 0.0f, kLength - 0.001f);
    int k = 0;
    while (k + 1 < shots() && shotStart(k + 1) <= t) ++k;
    const Shot &shot = film()[static_cast<std::size_t>(k)];
    Eye out;
    out.shot = k;
    out.into = t - shot.start;
    const float raw = out.into / (shotStart(k + 1) - shot.start), u = mix(raw, smooth(0, 1, raw), 0.55f);
    const auto part = [&](float (*value)(const Mark &)) { return along(shot.marks, u, value); };
    const Vec3 eye{part([](const Mark &m) { return m.eye.x; }), part([](const Mark &m) { return m.eye.y; }), part([](const Mark &m) { return m.eye.z; })};
    const Vec3 look{part([](const Mark &m) { return m.look.x; }), part([](const Mark &m) { return m.look.y; }), part([](const Mark &m) { return m.look.z; })};
    out.lens = part([](const Mark &m) { return m.lens; });
    out.roll = part([](const Mark &m) { return m.roll; });
    if (shot.frame == Frame::World) {
        out.place = {riverAt(eye.z) + eye.x, eye.y, eye.z};
        out.target = {riverAt(look.z) + look.x, look.y, look.z};
    } else {
        const Actor &actor = actors_[static_cast<std::size_t>(shot.actor)];
        const Beast &b = actor.walker->beast();
        const Bone &skull = b.bones[static_cast<std::size_t>(b.head)];
        if (shot.frame == Frame::Head) {
            Vec3 middle;
            for (float s : {-0.5f, 0.0f, 0.5f}) middle += spot(shot.actor, skull.head, t + s) / 3;
            const float turn = actor.walker->route().heading(actor.at(t).distance);
            const Quat facing = Quat::axisAngle({0, 1, 0}, turn);
            const Vec3 live = actor.walker->place(b.head, skull.head);
            out.place = middle + facing.rotate(eye) + (live - middle) * 0.85f;
            out.target = live + facing.rotate(look);
        } else {
            out.place = spot(shot.actor, eye, t);
            out.target = shot.head ? actor.walker->place(b.head, lerp(skull.head, skull.tail, 0.35f)) : spot(shot.actor, look, t);
        }
    }
    const float floor = std::max(ground_->sample({out.place.x, out.place.z}), 0.0f) + 0.45f;
    const float low = out.place.y - floor;
    if (low < 0.3f) out.place.y = floor + 0.3f * std::exp((low - 0.3f) / 0.3f);
    const float shake = 0.012f * out.lens;
    out.target += Vec3{std::sin(t * 1.7f) + 0.5f * std::sin(t * 3.1f + 1), std::sin(t * 1.3f + 2) + 0.4f * std::sin(t * 2.9f), 0} * (shake * nvmen::length(out.target - out.place) * 0.25f);
    return out;
}

void Valley::grow() {
    constexpr int kSide = 1300;
    constexpr float kHalf = kSide * 0.5f;
    std::vector<std::uint8_t> trees(kSide * kSide, 0), low(kSide * kSide, 0);
    const auto stamp = [&](std::vector<std::uint8_t> &mask, Vec2 at, float radius) {
        const int reach = static_cast<int>(std::ceil(radius)), cx = static_cast<int>(at.x + kHalf), cz = static_cast<int>(at.y + kHalf);
        for (int z = std::max(cz - reach, 0); z <= std::min(cz + reach, kSide - 1); ++z)
            for (int x = std::max(cx - reach, 0); x <= std::min(cx + reach, kSide - 1); ++x) {
                const float dx = static_cast<float>(x) + 0.5f - kHalf - at.x, dz = static_cast<float>(z) + 0.5f - kHalf - at.y;
                if (dx * dx + dz * dz <= radius * radius) mask[static_cast<std::size_t>(z * kSide + x)] = 1;
            }
    };
    const auto free = [&](const std::vector<std::uint8_t> &mask, Vec2 at) {
        const int x = static_cast<int>(at.x + kHalf), z = static_cast<int>(at.y + kHalf);
        return x < 0 || z < 0 || x >= kSide || z >= kSide || mask[static_cast<std::size_t>(z * kSide + x)] == 0;
    };
    for (const Actor &actor : actors_) {
        const float from = actor.track->gone.front() - 6, to = actor.track->gone.back() + 12, wide = (actor.kind == Kind::Brachiosaurus ? 7.5f : actor.kind == Kind::Dryosaurus ? 3.0f : 4.5f) * actor.walker->size();
        for (float d = from; d < to; d += 1) stamp(trees, actor.walker->route().at(d), wide);
    }
    for (float t = 0; t < kLength; t += 0.1f) {
        for (Actor &actor : actors_)
            if (&actor == &actors_[static_cast<std::size_t>(film()[static_cast<std::size_t>(eye(t).shot)].actor)]) actor.walker->pose(actor.at(t));
        const Eye view = eye(t);
        const float high = view.place.y - ground_->sample({view.place.x, view.place.z});
        if (high < 45) stamp(trees, {view.place.x, view.place.z}, 6);
        if (high < 3) stamp(low, {view.place.x, view.place.z}, 1.5f);
        const Vec3 toward = view.target - view.place;
        const float far = std::min(nvmen::length(toward), 60.0f);
        const Vec3 step = normalize(toward);
        for (float d = 2; d < far; d += 2) {
            const Vec3 p = view.place + step * d;
            if (p.y - ground_->sample({p.x, p.z}) < 30) stamp(trees, {p.x, p.z}, 1.5f + 0.16f * d);
        }
    }
    const nvmen::procedural::Noise noise(77);
    const auto scatter = [&](Plant kind, float gap, Vec2 lower, Vec2 upper, int variants, std::uint32_t salt, auto &&rule) {
        const bool tall = kind != Plant::Fern && kind != Plant::Horsetail;
        for (int j = 0; j < static_cast<int>((upper.y - lower.y) / gap); ++j) {
            for (int i = 0; i < static_cast<int>((upper.x - lower.x) / gap); ++i) {
                const Vec2 at{lower.x + (static_cast<float>(i) + chance(i, j, salt)) * gap, lower.y + (static_cast<float>(j) + chance(i, j, salt + 1)) * gap};
                const float off = at.x - riverAt(at.y), bank = std::fabs(off) - riverWidth(at.y);
                const float odds = rule(at, off, bank);
                if (chance(i, j, salt + 2) >= odds || !free(tall ? trees : low, at)) continue;
                Growth g;
                g.kind = kind;
                g.variant = static_cast<int>(chance(i, j, salt + 3) * static_cast<float>(variants)) % variants;
                g.place = {at.x, ground_->sample(at) - 0.03f, at.y};
                g.turn = 2 * nvmen::kPi * chance(i, j, salt + 4);
                g.size = 0.72f + 0.56f * chance(i, j, salt + 5);
                g.lean = 0.07f * (chance(i, j, salt + 6) - 0.5f);
                growth_.push_back(g);
            }
        }
    };
    const auto patch = [&](Vec2 at, float scale, float salt) { return noise.solidFbm({at.x / scale, salt, at.y / scale}, {3, 1, 2, 0.5f}); };
    scatter(Plant::Conifer, 11, {-640, -640}, {640, 640}, 4, 100, [&](Vec2 at, float off, float bank) {
        const float forest = off < 0 ? smooth(125, 190, bank) : smooth(45, 110, bank);
        return forest * std::clamp(0.42f + 1.1f * patch(at, 90, 1), 0.06f, 0.8f) + (bank > 14 ? 0.012f : 0);
    });
    scatter(Plant::Sapling, 7, {-420, -420}, {420, 480}, 3, 200, [&](Vec2 at, float off, float bank) { return (off < 0 ? smooth(90, 150, bank) : smooth(18, 60, bank)) * std::clamp(0.12f + 0.5f * patch(at, 60, 2), 0.0f, 0.4f); });
    scatter(Plant::TreeFern, 5.6f, {-330, -340}, {260, 440}, 4, 300, [&](Vec2 at, float off, float bank) { return (off < 0 ? smooth(62, 130, bank) : smooth(7, 30, bank)) * std::clamp(0.10f + 0.75f * patch(at, 45, 3), 0.0f, 0.55f); });
    scatter(Plant::Cycad, 6, {-260, -330}, {200, 440}, 3, 400, [&](Vec2 at, float, float bank) { return bank < 9 ? 0 : std::clamp(0.05f + 0.55f * patch(at, 38, 4), 0.0f, 0.4f); });
    scatter(Plant::Fern, 1.15f, {-250, -230}, {130, 400}, 4, 500, [&](Vec2 at, float off, float bank) { return bank < 6.5f || (off > 0 && bank > 60) ? 0 : std::clamp(0.55f + 1.6f * patch(at, 17, 5), 0.08f, 0.95f); });
    scatter(Plant::Horsetail, 0.8f, {-140, -230}, {140, 400}, 3, 600, [&](Vec2 at, float, float bank) { return bank < -1.2f || bank > 7 ? 0 : std::clamp(-0.05f + 1.7f * patch(at, 15, 6), 0.0f, 0.8f); });
    scatter(Plant::Boulder, 12, {-260, -330}, {200, 440}, 3, 700, [&](Vec2, float, float bank) { return bank < 14 && bank > -4 ? 0.2f : 0.035f; });
    scatter(Plant::Log, 34, {-260, -330}, {200, 440}, 2, 800, [&](Vec2, float, float bank) { return bank < 3 ? 0 : 0.16f; });
    for (Growth &g : growth_) {
        if (g.kind == Plant::Boulder) g.size = 0.3f + 1.5f * std::pow(g.size - 0.72f, 2.0f) / 0.31f + 0.3f;
        if (g.kind == Plant::Log) g.lean = 0;
    }
}

std::vector<Vec3> Valley::places(Plant kind, int variant) const {
    std::vector<Vec3> out;
    for (const Growth &g : growth_)
        if (g.kind == kind && g.variant == variant) out.push_back(g.place);
    return out;
}

}
