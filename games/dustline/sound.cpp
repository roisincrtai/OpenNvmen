#include "sound.hpp"

#include "audio/dsp.hpp"
#include "audio/music.hpp"
#include "audio/sounds.hpp"

#include <algorithm>
#include <cmath>

namespace dustline {

namespace audio = numen::audio;

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kLowRpm = 1600, kMidRpm = 3600, kHighRpm = 6200;

struct Dice {
    std::uint32_t state;
    explicit Dice(std::uint32_t seed) : state(seed * 747796405u + 2891336453u) {
        if (state == 0) state = 1;
    }
    float unit() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(state >> 8) / 16777216.0f;
    }
    float white() { return unit() * 2 - 1; }
};

struct Band {
    audio::Biquad high, low;
    Band(float rate, float from, float to) {
        high.set(audio::BiquadCoefficients::highPass(rate, from, 0.707));
        low.set(audio::BiquadCoefficients::lowPass(rate, to, 0.707));
    }
    float operator()(float x) { return low.process(high.process(x)); }
};

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

audio::Samples engineLoop(int rate, float rpm, float load, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    const float seconds = 3;
    audio::Samples out(std::size_t(seconds * r), 0.0f);
    float f0 = rpm / 30;
    float period = 1 / f0;
    const float imbalance[4] = {0.0f, 0.22f, -0.15f, 0.08f};
    int firings = int(std::lround(seconds * f0));
    std::vector<float> amplitude(std::size_t(firings) + 1);
    for (int k = 0; k <= firings; ++k)
        amplitude[std::size_t(k)] = load * (1 + 0.14f * imbalance[k % 4] + 0.04f * dice.white()) *
                                    (load < 0.5f && dice.unit() < 0.04f ? 2.6f : 1.0f);
    float res1 = 300 + rpm * 0.025f, res2 = 1150 + rpm * 0.05f;
    float tau1 = std::min(period * 0.5f, 0.0045f), tau2 = 0.0012f;
    Band hiss(r, 2200, 7000);
    Band shape(r, 32, 7500);
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        int k = int(t / period);
        float u = t - float(k) * period;
        float a = amplitude[std::size_t(std::min(k, firings))];
        float pulse = std::exp(-u / tau1) * (std::sin(kTwoPi * res1 * u) + 0.5f * std::sin(kTwoPi * res2 * u) * std::exp(-u / tau2));
        float thump = std::exp(-u / (period * 0.28f)) - 0.28f;
        float burst = dice.white() * std::exp(-u / 0.0014f) * 0.35f;
        float mech = hiss(dice.white()) * (0.04f + 0.03f * (rpm / 7000));
        float v = a * (0.8f * pulse + 0.55f * thump + burst) + mech;
        out[i] = shape(v);
    }
    return audio::seamless(audio::normalised(out, 0.5f), rate, 0.2f);
}

audio::Samples whine(int rate) {
    float r = float(rate);
    audio::Samples out(std::size_t(2 * r), 0.0f);
    Dice dice(77);
    Band air(r, 600, 3000);
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float am = 1 + 0.15f * std::sin(kTwoPi * 7 * t);
        float v = std::sin(kTwoPi * 900 * t) + 0.35f * std::sin(kTwoPi * 1800 * t + 0.4f) + 0.12f * std::sin(kTwoPi * 2700 * t);
        out[i] = v * am * 0.3f + air(dice.white()) * 0.04f;
    }
    return audio::seamless(audio::normalised(out, 0.3f), rate, 0.2f);
}

audio::Samples gravel(int rate, float density, float seconds, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(seconds * r), 0.0f);
    Band rumble(r, 50, 320);
    Band hiss(r, 500, 4500);
    struct Grain {
        float age = 1, pitch = 3000, gain = 0, decay = 0.004f;
    };
    std::vector<Grain> grains(24);
    std::size_t next = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (dice.unit() < density / r) {
            Grain &g = grains[next++ % grains.size()];
            g.age = 0;
            g.pitch = 1500 + 5000 * dice.unit();
            g.gain = 0.2f + 0.8f * dice.unit() * dice.unit();
            g.decay = 0.0015f + 0.005f * dice.unit();
        }
        float v = 0;
        for (Grain &g : grains) {
            if (g.age > 0.05f) continue;
            v += std::sin(kTwoPi * g.pitch * g.age) * std::exp(-g.age / g.decay) * g.gain;
            g.age += 1 / r;
        }
        out[i] = v * 0.25f + rumble(dice.white()) * 0.5f + hiss(dice.white()) * (0.04f + density / 40000);
    }
    return audio::seamless(audio::normalised(out, 0.45f), rate, 0.3f);
}

audio::Samples modes(int rate, const std::vector<float> &pitch, const std::vector<float> &decay, const std::vector<float> &gain, float noise,
                     float noiseDecay, float from, float to, float seconds, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(seconds * r), 0.0f);
    Band band(r, from, to);
    std::vector<float> phase(pitch.size());
    for (float &p : phase) p = dice.unit() * kTwoPi;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float v = 0;
        for (std::size_t m = 0; m < pitch.size(); ++m) v += std::sin(kTwoPi * pitch[m] * t + phase[m]) * std::exp(-t / decay[m]) * gain[m];
        v += band(dice.white()) * noise * std::exp(-t / noiseDecay);
        float attack = std::min(1.0f, t / 0.0008f);
        out[i] = v * attack;
    }
    return audio::normalised(out, 0.8f);
}

audio::Samples straw(int rate, std::uint32_t seed) {
    audio::Samples a = modes(rate, {68, 112}, {0.09f, 0.05f}, {1, 0.4f}, 0.0f, 0.1f, 100, 1000, 0.5f, seed);
    audio::Samples b = modes(rate, {}, {}, {}, 1.0f, 0.12f, 400, 3800, 0.5f, seed + 1);
    return audio::normalised(audio::mixed(a, b, 0.8f, 0.45f), 0.8f);
}

audio::Samples steel(int rate, std::uint32_t seed) {
    audio::Samples a = modes(rate, {96, 151, 247, 389, 562, 788, 1046, 1412, 1870}, {0.35f, 0.7f, 0.55f, 0.45f, 0.38f, 0.3f, 0.22f, 0.16f, 0.1f},
                             {0.6f, 1, 0.8f, 0.7f, 0.55f, 0.45f, 0.35f, 0.25f, 0.18f}, 0.6f, 0.01f, 800, 9000, 1.6f, seed);
    return a;
}

audio::Samples timber(int rate, std::uint32_t seed) {
    return modes(rate, {180, 410, 930, 1620}, {0.06f, 0.08f, 0.05f, 0.03f}, {0.8f, 1, 0.6f, 0.35f}, 0.5f, 0.008f, 300, 6000, 0.4f, seed);
}

audio::Samples snap(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(0.5f * r), 0.0f);
    Band crack(r, 900, 9000);
    Band body(r, 150, 1600);
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float v = crack(dice.white()) * std::exp(-t / 0.012f) * 1.2f;
        if (dice.unit() < 120 / r * std::exp(-t / 0.12f)) v += dice.white() * 0.8f;
        v += body(dice.white()) * std::exp(-t / 0.06f) * 0.5f;
        v += std::sin(kTwoPi * 240 * t) * std::exp(-t / 0.05f) * 0.4f;
        out[i] = v;
    }
    return audio::normalised(out, 0.85f);
}

audio::Samples crunch(int rate, std::uint32_t seed) {
    audio::Samples ring = modes(rate, {58, 140, 610, 1330, 2210}, {0.14f, 0.09f, 0.22f, 0.15f, 0.08f}, {1, 0.6f, 0.35f, 0.25f, 0.15f}, 1.0f, 0.05f, 250,
                                5000, 0.8f, seed);
    audio::Samples rattle = modes(rate, {}, {}, {}, 1.0f, 0.18f, 1500, 7000, 0.8f, seed + 3);
    return audio::normalised(audio::mixed(ring, rattle, 0.9f, 0.25f), 0.85f);
}

audio::Samples landing(int rate, std::uint32_t seed) {
    return modes(rate, {48, 92}, {0.16f, 0.1f}, {1, 0.4f}, 0.4f, 0.04f, 80, 1500, 0.6f, seed);
}

audio::Samples backfire(int rate, std::uint32_t seed) {
    return modes(rate, {82, 160}, {0.05f, 0.03f}, {1, 0.5f}, 1.4f, 0.006f, 200, 8000, 0.35f, seed);
}

audio::Samples stone(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float p = 2600 + 2400 * dice.unit();
    return modes(rate, {p, p * 1.63f}, {0.012f, 0.007f}, {1, 0.5f}, 0.6f, 0.002f, 2000, 9000, 0.08f, seed);
}

audio::Samples music(audio::Style style, int root, bool minor, float tempo, int bars, float energy, std::uint32_t seed, int rate) {
    audio::Mood mood;
    mood.style = style;
    mood.root = root;
    mood.minor = minor;
    mood.tempo = tempo;
    mood.bars = bars;
    mood.energy = energy;
    mood.seed = seed;
    return audio::render(audio::compose(mood), rate);
}

}

bool Soundscape::start() {
    if (started_) return true;
    if (!engine_.start("", 0, 256)) return false;
    started_ = true;
    int rate = engine_.sampleRate();
    engine_.store("engine.low", engineLoop(rate, kLowRpm, 1, 3), 1);
    engine_.store("engine.mid", engineLoop(rate, kMidRpm, 1, 5), 1);
    engine_.store("engine.high", engineLoop(rate, kHighRpm, 1, 7), 1);
    engine_.store("engine.overrun", engineLoop(rate, kMidRpm, 0.32f, 9), 1);
    engine_.store("whine", whine(rate), 1);
    engine_.store("gravel", gravel(rate, 700, 4, 11), 1);
    engine_.store("scrub", gravel(rate, 2600, 3, 13), 1);
    engine_.store("wind", audio::wind(rate, 10, 0.8f, 15), 1);
    engine_.store("breeze", audio::wind(rate, 12, 0.4f, 16), 1);
    engine_.store("birds", audio::birds(rate, 16, 17), 1);
    for (int v = 0; v < 3; ++v) {
        std::string n = std::to_string(v);
        engine_.store("straw." + n, straw(rate, 30 + std::uint32_t(v)), 3);
        engine_.store("steel." + n, steel(rate, 40 + std::uint32_t(v)), 3);
        engine_.store("timber." + n, timber(rate, 50 + std::uint32_t(v)), 3);
        engine_.store("stone." + n, stone(rate, 60 + std::uint32_t(v)), 3);
    }
    engine_.store("snap", snap(rate, 70), 3);
    engine_.store("crunch", crunch(rate, 71), 2);
    engine_.store("landing", landing(rate, 72), 2);
    engine_.store("backfire", backfire(rate, 73), 2);
    engine_.store("beep.low", audio::chime(rate, 0.5f, 74), 2);
    engine_.store("beep.high", audio::chime(rate, 1.0f, 75), 2);
    engine_.store("music.stage", music(audio::Style::Action, 50, true, 132, 8, 0.6f, 21, rate), 1);
    engine_.store("music.title", music(audio::Style::Adventure, 52, false, 108, 8, 0.45f, 23, rate), 1);
    engine_.store("music.won", music(audio::Style::Victory, 57, false, 120, 4, 0.75f, 25, rate), 1);
    engine_.store("music.lost", music(audio::Style::Night, 45, true, 60, 4, 0.25f, 27, rate), 1);
    engine_.setBusVolume("master", 0.85f);
    engine_.setBusVolume("music", 0.3f);
    engine_.setBusVolume("ambience", 0.6f);
    engine_.setBusVolume("effects", 0.95f);
    low_ = engine_.emit("engine.low", "effects", 0, 0, 0, 0, true, 3, 400);
    mid_ = engine_.emit("engine.mid", "effects", 0, 0, 0, 0, true, 3, 400);
    high_ = engine_.emit("engine.high", "effects", 0, 0, 0, 0, true, 3, 400);
    overrun_ = engine_.emit("engine.overrun", "effects", 0, 0, 0, 0, true, 3, 300);
    whine_ = engine_.emit("whine", "effects", 0, 0, 0, 0, true, 2, 120);
    roll_ = engine_.emit("gravel", "effects", 0, 0, 0, 0, true, 2, 150);
    scrub_ = engine_.emit("scrub", "effects", 0, 0, 0, 0, true, 2, 200);
    wind_ = engine_.loop("wind", "ambience", 0, 1);
    breeze_ = engine_.loop("breeze", "ambience", 0, 2);
    birds_ = engine_.loop("birds", "ambience", 0, 2);
    stage_ = engine_.loop("music.stage", "music", 0, 2);
    theme_ = engine_.loop("music.title", "music", 0, 2);
    return true;
}

void Soundscape::update(const Hearing &h, float dt) {
    if (!started_) return;
    engine_.setListener(h.listener.x, h.listener.y, h.listener.z, h.forward.x, h.forward.y, h.forward.z);
    for (std::uint32_t v : {low_, mid_, high_, overrun_, whine_, roll_, scrub_})
        engine_.move(v, h.car.x, h.car.y + 0.3f, h.car.z, h.velocity.x, h.velocity.y, h.velocity.z);
    float rpm = std::clamp(h.rpm, 700.0f, 7600.0f);
    float wLow = smooth(kMidRpm, kLowRpm, rpm);
    float wHigh = smooth(kMidRpm, kHighRpm, rpm);
    float wMid = 1 - std::max(wLow, wHigh);
    float on = 0.35f + 0.65f * h.throttle;
    float off = (1 - h.throttle) * smooth(1200, 2600, rpm);
    float loud = 0.55f + 0.45f * smooth(900, 7000, rpm);
    bool live = !h.title;
    float wanted[10] = {
        live ? wLow * on * loud : 0.0f,
        live ? wMid * on * loud : 0.0f,
        live ? wHigh * on * loud : 0.0f,
        live ? off * 0.7f * loud : 0.0f,
        live ? 0.22f * smooth(2, 30, h.gearSpeed) : 0.0f,
        live ? std::min(1.0f, h.rolling * smooth(0.5f, 14, h.speed)) * 0.8f : 0.0f,
        live ? std::min(1.0f, h.slip * 1.4f) * smooth(1, 6, h.speed) : 0.0f,
        live ? 0.6f * smooth(8, 40, h.speed) : 0.0f,
        h.title ? 0.4f : 0.25f,
        0.5f,
    };
    float follow = 1 - std::exp(-dt * 14);
    for (int k = 0; k < 10; ++k) level_[k] += (wanted[k] - level_[k]) * (k < 7 ? follow : 1 - std::exp(-dt * 2));
    engine_.setVolume(low_, level_[0]);
    engine_.setVolume(mid_, level_[1]);
    engine_.setVolume(high_, level_[2]);
    engine_.setVolume(overrun_, level_[3]);
    engine_.setPitch(low_, rpm / kLowRpm);
    engine_.setPitch(mid_, rpm / kMidRpm);
    engine_.setPitch(high_, rpm / kHighRpm);
    engine_.setPitch(overrun_, rpm / kMidRpm);
    engine_.setVolume(whine_, level_[4]);
    engine_.setPitch(whine_, std::clamp(0.4f + h.gearSpeed / 28, 0.3f, 2.2f));
    engine_.setVolume(roll_, level_[5]);
    engine_.setPitch(roll_, 0.8f + 0.5f * smooth(0, 30, h.speed));
    engine_.setVolume(scrub_, level_[6]);
    engine_.setPitch(scrub_, 0.85f + 0.3f * smooth(0, 25, h.speed));
    engine_.setVolume(wind_, level_[7]);
    engine_.setPitch(wind_, 0.8f + 0.6f * smooth(5, 40, h.speed));
    engine_.setVolume(breeze_, level_[8]);
    engine_.setVolume(birds_, live ? level_[9] * (1 - smooth(5, 25, h.speed) * 0.6f) : 0.3f);
    engine_.setVolume(stage_, h.racing ? 0.7f : 0.0f);
    engine_.setVolume(theme_, h.title ? 0.8f : 0.0f);
    if (h.finished && !fanfare_) {
        fanfare_ = true;
        engine_.play("music.won", "music", 0.9f);
    }
    if (h.lost && !sting_) {
        sting_ = true;
        engine_.play("music.lost", "music", 0.8f);
    }
    if (!h.finished) fanfare_ = false;
    if (!h.lost) sting_ = false;
    if (live && lastThrottle_ > 0.6f && h.throttle < 0.15f && rpm > 4800) pop(h.car + Vec3{0, 0.2f, 0});
    lastThrottle_ = h.throttle;
    if (live && h.rolling > 0.5f && h.speed > 12) {
        Dice dice(seed_ * 17 + 3);
        if (dice.unit() < dt * (h.speed / 6) * (0.4f + h.slip)) ping(h.car);
        ++seed_;
    }
    engine_.update();
}

void Soundscape::impact(Impact kind, Vec3 at, float strength) {
    if (!started_) return;
    float v = std::clamp(strength, 0.05f, 1.0f);
    std::string n = std::to_string(seed_++ % 3);
    std::string name;
    switch (kind) {
    case Impact::Straw: name = "straw." + n; break;
    case Impact::Steel: name = "steel." + n; break;
    case Impact::Timber: name = "timber." + n; break;
    case Impact::Snap: name = "snap"; break;
    case Impact::Body: name = "crunch"; break;
    case Impact::Landing: name = "landing"; break;
    }
    std::uint32_t voice = engine_.emit(name, "effects", v, at.x, at.y, at.z, false, 2, 220);
    engine_.setPitch(voice, 0.9f + 0.2f * float((seed_ * 53) % 100) / 100);
    ++effects_;
}

void Soundscape::pop(Vec3 at) {
    if (!started_) return;
    engine_.emit("backfire", "effects", 0.75f, at.x, at.y, at.z, false, 2, 300);
    ++effects_;
}

void Soundscape::ping(Vec3 at) {
    if (!started_) return;
    std::uint32_t voice = engine_.emit("stone." + std::to_string(seed_ % 3), "effects", 0.35f, at.x, at.y - 0.2f, at.z, false, 1, 60);
    engine_.setPitch(voice, 0.85f + 0.3f * float((seed_ * 29) % 100) / 100);
    ++effects_;
}

void Soundscape::beep(bool high) {
    if (!started_) return;
    engine_.play(high ? "beep.high" : "beep.low", "effects", 0.6f);
    ++effects_;
}

std::string Soundscape::answer(const std::vector<std::string> &words) { return engine_.answer(words); }

}
