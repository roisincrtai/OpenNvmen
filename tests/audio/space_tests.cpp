#include "../check.hpp"

#include "audio/binaural.hpp"
#include "audio/mixer.hpp"
#include "audio/sound.hpp"
#include "audio/space.hpp"
#include "audio/spatial.hpp"
#include "audio/thunder.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <atomic>
#include <thread>
#include <vector>

using namespace nvmen;
using namespace nvmen::audio;
using nvmen::testing::check;

namespace {

constexpr int kRate = 48000;

std::shared_ptr<Sound> impulse(int frames = 64) {
    std::vector<float> data(static_cast<std::size_t>(frames), 0.0f);
    data[0] = 1.0f;
    return makeSound(kRate, 1, data);
}

std::shared_ptr<Sound> sine(float frequency, float seconds) {
    std::vector<float> data(static_cast<std::size_t>(seconds * kRate));
    for (std::size_t i = 0; i < data.size(); ++i) data[i] = 0.5f * std::sin(2.0f * kPi * frequency * static_cast<float>(i) / kRate);
    return makeSound(kRate, 1, data);
}

std::shared_ptr<Sound> noise(float seconds, std::uint32_t seed) {
    std::vector<float> data(static_cast<std::size_t>(seconds * kRate));
    for (auto &x : data) {
        seed = seed * 1664525u + 1013904223u;
        x = static_cast<float>(seed >> 8) / 8388608.0f - 1.0f;
    }
    return makeSound(kRate, 1, data);
}

MixerSettings settings(int lines = 4) {
    MixerSettings s;
    s.sampleRate = kRate;
    s.blockSize = 256;
    s.delayLines = lines;
    s.maxDelay = 1.5f;
    return s;
}

Emitter plain(Vec3 position) {
    Emitter e;
    e.enabled = true;
    e.position = position;
    e.model = Attenuation::None;
    e.delay = true;
    return e;
}

std::vector<float> render(Mixer &mixer, int frames, int block = 480) {
    std::vector<float> out(static_cast<std::size_t>(frames) * 2, 0.0f);
    for (int done = 0; done < frames; done += block) {
        const int n = std::min(block, frames - done);
        mixer.render(out.data() + static_cast<std::ptrdiff_t>(done) * 2, n, 2);
    }
    return out;
}

int first(const std::vector<float> &stereo, int channel, float threshold = 1e-4f) {
    for (std::size_t i = static_cast<std::size_t>(channel); i < stereo.size(); i += 2)
        if (std::fabs(stereo[i]) > threshold) return static_cast<int>(i / 2);
    return -1;
}

int crossings(const std::vector<float> &stereo, int from, int to) {
    int n = 0;
    for (int i = from + 1; i < to; ++i)
        if ((stereo[static_cast<std::size_t>(i - 1) * 2] < 0) != (stereo[static_cast<std::size_t>(i) * 2] < 0)) ++n;
    return n;
}

double energy(const std::vector<float> &stereo, int channel, int from, int to) {
    double sum = 0;
    for (int i = from; i < to; ++i) {
        const float x = stereo[static_cast<std::size_t>(i) * 2 + static_cast<std::size_t>(channel)];
        sum += static_cast<double>(x) * x;
    }
    return sum;
}

void delays() {
    for (int lines : {4, 0}) {
        for (float seconds : {0.1f, 1.0f}) {
            Mixer mixer(settings(lines));
            PlayOptions o;
            o.emitter = plain({0, 0, -kSpeedOfSound * seconds});
            mixer.play(impulse(), o);
            const int frames = static_cast<int>((seconds + 0.2f) * kRate);
            std::vector<float> out = render(mixer, frames);
            const int expected = static_cast<int>(std::lround(seconds * kRate));
            const int heard = first(out, 0);
            const std::string what = std::to_string(seconds) + " s with " + std::to_string(lines) + " delay lines";
            check(std::abs(heard - expected) <= 2, "a sound " + what + " away is heard that much later: frame " + std::to_string(heard));
            check(first(out, 0, 1e-6f) >= expected - 3, "nothing of it is heard before it arrives: " + what);
        }
    }
    Mixer again(settings());
    PlayOptions o;
    o.loop = true;
    o.emitter = plain({0, 0, -kSpeedOfSound * 0.25f});
    const VoiceId held = again.play(sine(200, 2), o);
    render(again, kRate / 2);
    const auto seen = again.voiceStatus(held);
    check(seen && seen->delayed, "a delayed voice holds a delay line");
    check(seen && std::abs(seen->arrivedAt - seen->startedAt - kRate / 4) <= 2,
          "the voice status gives the arrival frame: " + std::to_string(seen ? seen->arrivedAt - seen->startedAt : -1));
    check(seen && std::fabs(seen->delay - 0.25f) < 1e-3f, "the voice status gives the delay in seconds");
    check(again.status().delayLinesUsed == 1, "one delay line is in use");
    again.stop(held);
    render(again, 960);
    check(again.status().delayLinesUsed == 0, "a stopped voice gives its delay line back");
    Mixer stopping(settings());
    const VoiceId far = stopping.play(sine(200, 2), o);
    render(stopping, kRate / 2);
    stopping.stop(far, 0.01f);
    const std::vector<float> after = render(stopping, kRate / 2);
    check(energy(after, 0, 0, kRate / 5) > 100 * energy(after, 0, kRate / 4 + kRate / 50, kRate / 2),
          "a voice stopped far away is still heard until its last sound arrives");
    check(energy(after, 0, 0, kRate / 5) > 1.0, "the sound already in the air keeps coming after the stop");
    check(!stopping.playing(far), "then it ends");
    Emitter off = plain({0, 0, -50});
    off.delay = false;
    Mixer instant(settings());
    PlayOptions p;
    p.emitter = off;
    instant.play(impulse(), p);
    check(first(render(instant, 4800), 0) == 0, "without distance delay a sound is heard at once, as before");
}

void doppler() {
    for (float direction : {1.0f, -1.0f}) {
        Mixer mixer(settings());
        const float speed = 0.1f * kSpeedOfSound;
        Vec3 position{0, 0, direction > 0 ? -200.0f : -20.0f};
        const Vec3 velocity{0, 0, speed * direction};
        PlayOptions o;
        o.loop = true;
        o.emitter = plain(position);
        o.emitter.velocity = velocity;
        const VoiceId voice = mixer.play(sine(1000, 1), o);
        const int block = 480, frames = kRate * 3 / 2;
        std::vector<float> out(static_cast<std::size_t>(frames) * 2, 0.0f);
        for (int done = 0; done < frames; done += block) {
            mixer.render(out.data() + static_cast<std::ptrdiff_t>(done) * 2, block, 2);
            position = position + velocity * (static_cast<float>(block) / kRate);
            mixer.move(voice, position, velocity);
        }
        const int from = kRate * 7 / 10, to = kRate * 14 / 10;
        const double heard = crossings(out, from, to) / 2.0 / (static_cast<double>(to - from) / kRate);
        const double expected = 1000.0 * kSpeedOfSound / (kSpeedOfSound - direction * speed);
        check(std::fabs(heard - expected) / expected < 0.01,
              std::string(direction > 0 ? "an approaching" : "a receding") + " source is heard at the Doppler pitch from its delay: " +
                  std::to_string(heard) + " Hz for " + std::to_string(expected));
    }
}

void curves() {
    Emitter e = plain({0, 0, -10});
    e.model = Attenuation::Curve;
    e.curveCount = 3;
    e.curveDistance = {1, 10, 100};
    e.curveGain = {1, 0.5f, 0};
    check(curveGain(e, 0.5f) == 1.0f, "a curve holds its first gain before its first point");
    check(std::fabs(curveGain(e, 5.5f) - 0.75f) < 1e-6f, "a curve is straight between points");
    check(std::fabs(curveGain(e, 55) - 0.25f) < 1e-6f, "a curve falls to its next point");
    check(curveGain(e, 1000) == 0.0f, "a curve holds its last gain past its last point");
    Listener listener;
    check(std::fabs(place(listener, e).gain - 0.5f) < 1e-6f, "placement uses the curve");
    check(airCutoff(4, 1) == 0.0f, "air takes nothing audible away over a few metres");
    check(std::fabs(airCutoff(1000, 1) - std::sqrt(3.0f / 1.5e-6f)) < 1.0f, "air turns a kilometre into a 1.4 kHz low pass");
    check(airCutoff(3000, 1) < airCutoff(1000, 1), "more air takes more of the highs");
    check(std::fabs(airLoss(100, 10000, 1) - 15.0f) < 1e-3f, "air absorbs 0.15 dB a metre at 10 kHz");
    Emitter far = plain({0, 0, -2000});
    far.air = 1;
    check(place(listener, far).cutoff > 0 && place(listener, far).cutoff < 1200, "a far emitter is low passed by air");
    Emitter cone = plain({0, 0, -10});
    cone.facing = {0, 0, -1};
    cone.innerAngle = kPi / 2;
    cone.outerAngle = kPi;
    cone.outerGain = 0.2f;
    check(std::fabs(coneGain(cone, {0, 0, 0}) - 0.2f) < 1e-6f, "an emitter facing away is heard at its outer gain");
    cone.facing = {0, 0, 1};
    check(coneGain(cone, {0, 0, 0}) == 1.0f, "an emitter facing the listener is heard fully");
    PlayOptions o;
    o.loop = true;
    o.emitter = plain({0, 0, -4});
    o.emitter.delay = false;
    o.emitter.model = Attenuation::Inverse;
    Mixer mixer(settings());
    mixer.play(sine(300, 1), o);
    std::vector<float> nearer = render(mixer, kRate / 4);
    Mixer other(settings());
    o.emitter.position = {0, 0, -8};
    other.play(sine(300, 1), o);
    std::vector<float> farther = render(other, kRate / 4);
    const double ratio = energy(nearer, 0, kRate / 8, kRate / 4) / energy(farther, 0, kRate / 8, kRate / 4);
    check(std::fabs(ratio - 4.0) < 0.2, "twice as far is a quarter of the power with inverse distance: " + std::to_string(ratio));
}

void cues() {
    Head head;
    check(std::fabs(interauralDelay(head, kPi / 2) - head.radius / head.speedOfSound * (kPi / 2 + 1)) < 1e-9f,
          "the interaural delay at the side follows Woodworth's formula");
    check(interauralDelay(head, 0) == 0.0f, "a source straight ahead reaches both ears together");
    check(std::fabs(headShadow(head, 0) - 2.0f) < 1e-5f && std::fabs(headShadow(head, head.shadowAngle) - head.shadowFloor) < 1e-5f,
          "the head shadow lifts the highs at the near ear and cuts them at the far ear");
    HeadShadow bright, dark;
    bright.set(head, kRate, 2.0f);
    dark.set(head, kRate, head.shadowFloor);
    check(std::fabs(bright.magnitude(kRate, 50) - 1.0f) < 0.02f && std::fabs(dark.magnitude(kRate, 50) - 1.0f) < 0.02f,
          "the head shadow leaves the lows alone");
    check(bright.magnitude(kRate, 12000) > 1.6f && dark.magnitude(kRate, 12000) < 0.2f, "the head shadow shapes the highs");
    check(pinnaNotch(0) == 8000.0f && pinnaNotch(kPi / 4) > pinnaNotch(0) && pinnaNotch(-kPi / 4) < pinnaNotch(0), "the pinna notch rises with elevation");
    Listener listener;
    const Direction right = directionOf(listener, {5, 0, 0});
    check(std::fabs(right.azimuth - kPi / 2) < 1e-5f && std::fabs(right.lateral - kPi / 2) < 1e-5f, "a source on the right is at azimuth 90 degrees");
    const BinauralCues c = binaural(head, right, 0);
    check(c.right.delay == 0.0f && c.left.delay > 6e-4f, "the left ear hears a source on the right later");
    check(c.right.shadow > 1.5f && c.left.shadow < 0.3f, "the left ear is in the head's shadow");
    const BinauralCues wide = binaural(head, right, 1);
    check(wide.left.delay == 0.0f && std::fabs(wide.left.shadow - 1.0f) < 1e-5f, "a source that surrounds the listener has no side");
    const BinauralCues front = binaural(head, directionOf(listener, {0, 0, -5}), 0);
    const BinauralCues back = binaural(head, directionOf(listener, {0, 0, 5}), 0);
    check(back.left.shadow < front.left.shadow && back.notchDepth < front.notchDepth, "a source behind is duller than one in front");

    MixerSettings s = settings();
    s.rendering = Rendering::Binaural;
    Mixer mixer(s);
    PlayOptions o;
    o.emitter = plain({3, 0, 0});
    o.emitter.delay = false;
    mixer.play(impulse(), o);
    std::vector<float> out = render(mixer, 4800);
    const int r = first(out, 1), l = first(out, 0);
    const int itd = static_cast<int>(std::lround(interauralDelay(head, kPi / 2) * kRate));
    check(r >= 0 && l > r && std::abs((l - r) - itd) <= 2, "binaural rendering delays the far ear: " + std::to_string(l - r) + " frames");
    check(energy(out, 1, 0, 4800) > 2 * energy(out, 0, 0, 4800), "binaural rendering makes the near ear louder");
    Mixer noisy(s);
    o.emitter.position = {-3, 0, 0};
    o.loop = true;
    noisy.play(noise(1, 3), o);
    std::vector<float> left = render(noisy, kRate / 2);
    check(energy(left, 0, kRate / 4, kRate / 2) > energy(left, 1, kRate / 4, kRate / 2), "noise on the left is louder in the left ear");
    check(mixer.rendering() == Rendering::Binaural, "the mixer reports binaural rendering");
    mixer.setRendering(Rendering::Stereo);
    check(mixer.rendering() == Rendering::Stereo, "rendering can be switched back to equal-power stereo");
}

void lines() {
    const Vec3 a{-50, 0, -20}, b{50, 0, -20};
    check(near(nearestOnSegment(a, b, {0, 0, 0}), Vec3{0, 0, -20}), "the nearest point of a line is found");
    check(near(nearestOnSegment(a, b, {80, 0, 0}), b), "past its end the nearest point of a line is its end");
    Emitter line = plain({0, 0, -20});
    line.shape = Shape::Line;
    line.extentU = {50, 0, 0};
    Listener listener;
    const Placement p = place(listener, line);
    check(near(p.heard, Vec3{0, 0, -20}) && std::fabs(p.distance - 20) < 1e-4f, "a line is heard from its nearest point");
    check(std::fabs(p.spread - 2 * std::atan(50.0f / 20.0f) / kPi) < 1e-4f, "a line's spread is the angle it covers");
    check(std::fabs(p.pan.left - p.pan.right) < 1e-5f, "a line straight ahead is centred");
    Emitter side = line;
    side.position = {60, 0, -20};
    const Placement q = place(listener, side);
    check(q.pan.right > q.pan.left && q.spread < p.spread, "a line off to the right is heard on the right and narrower");
    check(q.pan.right < equalPower(1).right, "spread pulls a wide source toward the middle");
    Emitter area = plain({0, -2, 0});
    area.shape = Shape::Area;
    area.extentU = {40, 0, 0};
    area.extentV = {0, 0, 40};
    const Placement r = place(listener, area);
    check(std::fabs(r.distance - 2) < 1e-4f && r.spread > 0.9f, "rain over an area around the listener is near and all around");
    area.position = {100, -2, 0};
    check(std::fabs(place(listener, area).distance - std::sqrt(60.0f * 60 + 4)) < 1e-3f, "an area is heard from its nearest edge");
    const std::vector<Vec3> bolt{{-300, 900, -700}, {-100, 500, -650}, {50, 0, -600}};
    const Emitter along = alongPath(plain({}), bolt, {});
    check(along.shape == Shape::Line && length(heardFrom(along, {}) - Vec3{50, 0, -600}) < 1.0f, "a bolt is heard from its nearest piece");
    check(along.spread > 0.2f, "a long bolt is a wide source");

    Mixer mixer(settings());
    Space space(mixer);
    PlayOptions o;
    o.emitter = alongPath(plain({}), bolt, {});
    const VoiceId voice = mixer.play(impulse(), o);
    space.attach(voice, fixed(Pose{}), plain({}));
    space.setPath(voice, bolt);
    const float distance = length(heardFrom(*space.emitter(voice), {}));
    std::vector<float> out = render(mixer, kRate * 2 + 4800);
    const int expected = static_cast<int>(std::lround(distance / kSpeedOfSound * kRate));
    check(std::abs(first(out, 0) - expected) <= 3,
          "thunder along a bolt arrives from the bolt's nearest point: " + std::to_string(first(out, 0)) + " for " + std::to_string(expected));
}

void attachments() {
    Mixer mixer(settings());
    Space space(mixer);
    Vec3 where{10, 0, 0};
    bool alive = true;
    auto object = [&]() -> std::optional<Pose> {
        if (!alive) return std::nullopt;
        return Pose{where, {0, 0, -1}, {0, 1, 0}};
    };
    PlayOptions o;
    o.loop = true;
    o.emitter = plain(where);
    const VoiceId voice = mixer.play(sine(220, 1), o);
    space.attach(voice, object);
    std::vector<float> scratch(960 * 2);
    for (int frame = 0; frame < 30; ++frame) {
        where.z -= 0.5f;
        space.update(0.01);
        mixer.render(scratch.data(), 480, 2);
    }
    const auto e = space.emitter(voice);
    check(e && near(e->position, where, 1e-4f), "an attached voice follows its object with no calls of its own");
    check(e && std::fabs(e->velocity.z + 50.0f) < 1.0f,
          "an attached voice takes its velocity from the object's motion: " + std::to_string(e ? e->velocity.z : 0));
    const auto status = mixer.voiceStatus(voice);
    check(status && std::fabs(status->distance - length(where)) < 0.6f, "the mixer hears the voice where the object is");
    Vec3 head{0, 0, 0};
    space.listen([&]() -> std::optional<Pose> { return Pose{head, {1, 0, 0}, {0, 1, 0}}; });
    space.update(0.01);
    check(near(space.listener().position, head) && near(space.listener().forward, Vec3{1, 0, 0}), "the listener follows its camera");
    Attachment offset;
    offset.offset = {0, 0, -2};
    space.attach(voice, [&]() -> std::optional<Pose> { return Pose{where, {1, 0, 0}, {0, 1, 0}}; }, plain({}), offset);
    space.update(0.01);
    check(space.emitter(voice) && near(space.emitter(voice)->position, where + Vec3{2, 0, 0}, 1e-4f), "an offset turns with its object");
    space.detach(voice);
    const Vec3 left = space.emitter(voice)->position;
    where.x += 100;
    space.update(0.01);
    check(near(space.emitter(voice)->position, left), "a detached voice stays where it was");
    space.attach(voice, object);
    alive = false;
    space.update(0.01);
    check(!space.attached(voice), "a voice whose object is destroyed is let go");
    render(mixer, 9600);
    check(!mixer.playing(voice), "a voice whose object is destroyed fades out");
    alive = true;
    const VoiceId stays = mixer.play(sine(220, 1), o);
    Attachment keep;
    keep.lost = Lost::Stay;
    space.attach(stays, object, plain({}), keep);
    alive = false;
    space.update(0.01);
    render(mixer, 4800);
    check(space.attached(stays) && !space.following(stays) && mixer.playing(stays), "a voice told to stay keeps playing where its object was");
    mixer.stop(stays);
    render(mixer, 480);
    space.update(0.01);
    check(!space.attached(stays), "a voice that ends leaves the space");
    Space blocked(mixer);
    const VoiceId hidden = mixer.play(sine(220, 1), o);
    blocked.attach(hidden, fixed(Pose{{0, 0, -10}, {0, 0, -1}, {0, 1, 0}}));
    blocked.setOcclusion([](Vec3, Vec3) { return 1.0f; }, 0);
    blocked.update(0.01);
    check(blocked.emitter(hidden) && blocked.emitter(hidden)->occlusion == 1.0f, "geometry between the listener and a voice occludes it");
}

void rooms() {
    ReverbZone room;
    room.centre = {0, 2, 0};
    room.inner = 10;
    room.outer = 20;
    room.room = {5, 2, 4};
    room.reflectivity = 0.5f;
    room.settings.wet = 0;
    std::array<Reflection, kReflections> found;
    const int n = reflections(room, 1, {0, 1.5f, 0}, {2, 1.5f, -2}, kSpeedOfSound, found);
    check(n == 6, "a box room gives six early reflections");
    bool later = true, weaker = true;
    const float direct = length(Vec3{2, 0, -2});
    for (int i = 0; i < n; ++i) {
        later = later && found[static_cast<std::size_t>(i)].delay * kSpeedOfSound >= direct - 1e-3f;
        weaker = weaker && found[static_cast<std::size_t>(i)].gain < 0.5f;
    }
    check(later && weaker, "early reflections come after the direct sound and are quieter");
    check(std::fabs(found[2].image.y + 1.5f) < 1e-4f, "the floor reflection comes from below the floor");
    const std::array<ReverbZone, 1> zones{room};
    check(roomOf(zones, {0, 1, 0}) == 0 && roomOf(zones, {100, 0, 0}) == -1, "the listener's room is the zone around it");
    Mixer mixer(settings());
    mixer.setZones(zones);
    Listener listener;
    listener.position = {0, 1.5f, 0};
    mixer.setListener(listener);
    PlayOptions o;
    o.emitter = plain({2, 1.5f, -2});
    mixer.play(impulse(), o);
    std::vector<float> out = render(mixer, 4800);
    const int direct0 = first(out, 0);
    int echoes = 0;
    for (int i = direct0 + 8; i < 4800; ++i)
        if (std::fabs(out[static_cast<std::size_t>(i) * 2]) > 0.01f) ++echoes;
    check(direct0 > 0 && echoes > 0, "a voice in a room is followed by its early reflections");
}

void thunders() {
    ThunderRecipe recipe;
    recipe.seed = 7;
    recipe.length = 2500;
    recipe.distance = 1200;
    const std::vector<float> one = thunder(recipe, kRate);
    check(!one.empty() && one == thunder(recipe, kRate), "a strike with the same seed sounds the same");
    ThunderRecipe other = recipe;
    other.seed = 8;
    check(one != thunder(other, kRate), "each strike sounds different");
    float peak = 0;
    for (float x : one) peak = std::max(peak, std::fabs(x));
    check(std::fabs(peak - 0.9f) < 1e-3f, "thunder is normalised");
    const std::vector<Vec3> path = channel(recipe);
    const ThunderShape shape = shapeOf(path, {});
    check(shape.length >= recipe.length * 0.9f, "the channel is as long as the bolt: " + std::to_string(shape.length));
    check(shape.nearest <= recipe.distance + 1 && shape.nearest > recipe.distance * 0.5f, "the channel strikes at its distance");
    check(std::fabs(static_cast<float>(one.size()) / kRate - (shape.roll + 4.0f)) < 0.3f, "thunder rolls for as long as the bolt's sound takes to arrive");
    ThunderRecipe longer = recipe;
    longer.length = 8000;
    check(thunder(longer, kRate).size() > one.size(), "a longer bolt rolls longer");
    ThunderRecipe close = recipe;
    close.distance = 150;
    close.length = 1500;
    const std::vector<float> crack = thunder(close, kRate);
    auto highs = [](const std::vector<float> &x, std::size_t to) {
        double sum = 0, all = 0;
        for (std::size_t i = 1; i < std::min(to, x.size()); ++i) {
            const double d = x[i] - x[i - 1];
            sum += d * d;
            all += static_cast<double>(x[i]) * x[i];
        }
        return all > 0 ? sum / all : 0.0;
    };
    check(highs(crack, kRate / 5) > 4 * highs(one, kRate / 5), "a near strike cracks and a far one rumbles");
    const std::vector<Vec3> run{{0, 1500, -2000}, {6000, 1500, -2000}};
    const ThunderRoll rolling = rollOf(run, {}, 0.05f);
    const float rolled = rolling.step * static_cast<float>(rolling.directions.size());
    check(std::fabs(rolling.nearest - 2500.0f) < 1.0f, "a roll starts at the nearest point of the bolt");
    check(std::fabs(rollDirection(rolling, 0).x) < 0.15f, "the first thunder comes from the nearest part of the bolt");
    check(rollDirection(rolling, rolled * 0.5f).x > rollDirection(rolling, rolled * 0.1f).x + 0.2f && rollDirection(rolling, rolled * 0.9f).x > 0.7f,
          "the thunder moves along the bolt as its far parts are heard: " + std::to_string(rollDirection(rolling, rolled * 0.9f).x));
    check(std::fabs(rolled - shapeOf(run, {}).roll) < 0.2f, "the roll lasts as long as the bolt's sound takes to arrive");
    double start = 0, later = 0;
    for (std::size_t i = 0; i < kRate / 10 && i < crack.size(); ++i) start = std::max(start, static_cast<double>(std::fabs(crack[i])));
    for (std::size_t i = crack.size() - kRate; i < crack.size(); ++i) later = std::max(later, static_cast<double>(std::fabs(crack[i])));
    check(start > 0.3 && later < start * 0.5, "thunder starts with its crack and dies away");
}

}

class Tone : public Generator {
public:
    explicit Tone(float frequency) : frequency_(frequency) {}
    void render(float *mono, int frames, int sampleRate) override {
        for (int i = 0; i < frames; ++i) {
            mono[i] = 0.5f * std::sin(phase_);
            phase_ += 2.0f * kPi * frequency_ / static_cast<float>(sampleRate);
            if (phase_ > 2.0f * kPi) phase_ -= 2.0f * kPi;
        }
        pulled_ += frames;
    }
    long pulled() const { return pulled_.load(); }

private:
    float frequency_;
    float phase_ = 0;
    std::atomic<long> pulled_{0};
};

void keptGenerators() {
    Mixer mixer;
    PlayOptions later;
    later.at = 1000;
    auto waiting = std::make_shared<Tone>(440.0f), first = std::make_shared<Tone>(440.0f);
    const VoiceId held = mixer.play(waiting, later);
    mixer.play(first);
    std::vector<float> out(512 * 2);
    mixer.render(out.data(), 256, 2);
    mixer.update();
    check(mixer.playing(held) && waiting.use_count() == 2, "a generator that waits for its moment is kept");
    for (int k = 0; k < 6; ++k) mixer.render(out.data(), 256, 2);
    mixer.update();
    check(waiting->pulled() > 0 && waiting.use_count() == 2, "and plays when it comes");

    std::atomic<bool> done{false};
    std::thread sounding([&] {
        std::vector<float> heard(64 * 2);
        while (!done.load()) mixer.render(heard.data(), 64, 2);
    });
    int dropped = 0;
    for (int k = 0; k < 4000; ++k) {
        auto tone = std::make_shared<Tone>(440.0f);
        PlayOptions options;
        options.at = k % 2 == 0 ? 0 : mixer.now() + 90;
        const VoiceId voice = mixer.play(tone, options);
        for (int wait = 0; wait < 100000 && tone->pulled() == 0; ++wait) {
            mixer.update();
            if (tone.use_count() == 1 && tone->pulled() == 0) {
                ++dropped;
                break;
            }
        }
        mixer.stop(voice, 0);
    }
    done = true;
    sounding.join();
    check(dropped == 0, "no generator is let go before it has begun, with another thread rendering: " + std::to_string(dropped) + " of 4000");
}

void generators() {
    Mixer mixer(settings());
    auto tone = std::make_shared<Tone>(440);
    PlayOptions o;
    o.pan = 0;
    const VoiceId voice = mixer.play(tone, o);
    const std::vector<float> out = render(mixer, kRate);
    check(voice != 0 && mixer.playing(voice), "a generator plays as a voice");
    check(std::abs(crossings(out, 0, kRate) - 880) <= 2, "a generator's own signal is heard: " + std::to_string(crossings(out, 0, kRate)));
    check(tone->pulled() == kRate, "the mixer pulls exactly the frames it plays from a generator: " + std::to_string(tone->pulled()));
    check(std::fabs(energy(out, 0, 0, kRate) / kRate - 0.125 * 0.5) < 0.002, "a generator in the middle is panned at equal power");
    mixer.stop(voice);
    render(mixer, 960);
    mixer.update();
    check(!mixer.playing(voice) && tone.use_count() == 1, "a stopped generator is let go");
    Mixer far(settings());
    auto distant = std::make_shared<Tone>(300);
    PlayOptions p;
    p.emitter = plain({0, 0, -kSpeedOfSound * 0.1f});
    far.play(distant, p);
    const std::vector<float> heard = render(far, kRate / 2);
    check(std::abs(first(heard, 0, 1e-4f) - kRate / 10) <= 30, "a generator far away is heard after the time sound takes: " + std::to_string(first(heard, 0, 1e-4f)));
}

int main() {
    generators();
    keptGenerators();
    delays();
    doppler();
    curves();
    cues();
    lines();
    attachments();
    rooms();
    thunders();
    return nvmen::testing::finish("audio.space");
}
