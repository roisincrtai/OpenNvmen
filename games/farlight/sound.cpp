#include "sound.hpp"

#include "audio/dsp.hpp"
#include "audio/music.hpp"
#include "audio/sounds.hpp"

#include <algorithm>
#include <cmath>

namespace farlight {

namespace audio = numen::audio;

namespace {

constexpr float kTwoPi = 6.28318530718f;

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

audio::Samples rocket(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(4 * r), 0.0f);
    Band roar(r, 28, 160);
    Band body(r, 120, 700);
    Band hiss(r, 1500, 6000);
    float flutter = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        flutter += (dice.white() - flutter) * 0.0015f;
        float crack = dice.unit() < 60 / r ? dice.white() * 3 : 0;
        float v = roar(dice.white()) * (2.2f + flutter * 8) + body(dice.white() + crack) * 0.5f + hiss(dice.white()) * 0.05f;
        v += std::sin(kTwoPi * 41 * t) * 0.08f;
        out[i] = v;
    }
    return audio::seamless(audio::normalised(out, 0.55f), rate, 0.4f);
}

audio::Samples puff(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(2 * r), 0.0f);
    Band gas(r, 900, 5200);
    Band thud(r, 60, 400);
    float next = 0;
    float age = 1;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        if (t >= next) {
            next = t + 0.06f + 0.12f * dice.unit();
            age = 0;
        }
        float env = std::min(1.0f, age / 0.004f) * std::exp(-age / 0.035f);
        out[i] = gas(dice.white()) * env * 0.7f + thud(dice.white()) * env * 0.5f;
        age += 1 / r;
    }
    return audio::seamless(audio::normalised(out, 0.5f), rate, 0.2f);
}

audio::Samples cannon(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(0.45f * r), 0.0f);
    Band crack(r, 1200, 9000);
    Band chest(r, 40, 260);
    float ring1 = 820 + 120 * dice.unit(), ring2 = ring1 * 2.41f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float v = crack(dice.white()) * std::exp(-t / 0.006f) * 1.2f;
        v += chest(dice.white()) * std::exp(-t / 0.05f) * 2.5f;
        v += std::sin(kTwoPi * 62 * t) * std::exp(-t / 0.045f) * 0.9f;
        v += (std::sin(kTwoPi * ring1 * t) * 0.25f + std::sin(kTwoPi * ring2 * t) * 0.12f) * std::exp(-t / 0.09f);
        out[i] = v * std::min(1.0f, t / 0.0004f);
    }
    return audio::normalised(out, 0.8f);
}

audio::Samples hostile(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(0.35f * r), 0.0f);
    Band buzz(r, 300, 3000);
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float f = 1400 * std::exp(-t / 0.08f) + 240;
        float v = std::sin(kTwoPi * f * t) * std::exp(-t / 0.07f) * 0.6f + buzz(dice.white()) * std::exp(-t / 0.02f) * 0.8f;
        out[i] = v;
    }
    return audio::normalised(out, 0.7f);
}

audio::Samples launch(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(1.6f * r), 0.0f);
    Band clunk(r, 60, 900);
    float low = 0, band = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float centre = 300 + 2400 * std::min(1.0f, t / 0.9f);
        float f = 2 * std::sin(numen::kPi * centre / r);
        low += f * band;
        float high = dice.white() - low - 0.6f * band;
        band += f * high;
        float roar = band * std::min(1.0f, t / 0.05f) * std::exp(-std::max(0.0f, t - 0.3f) / 0.5f) * 1.6f;
        float bang = clunk(dice.white()) * std::exp(-t / 0.03f) * 2 + std::sin(kTwoPi * 95 * t) * std::exp(-t / 0.06f);
        out[i] = roar + bang;
    }
    return audio::normalised(out, 0.75f);
}

audio::Samples explosion(int rate, float size, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    float seconds = 1.5f + size * 2.5f;
    audio::Samples out(std::size_t(seconds * r), 0.0f);
    Band boom(r, 22, 140 + 80 * (1 - size));
    Band body(r, 100, 1800);
    Band debris(r, 1800, 8000);
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float attack = std::min(1.0f, t / 0.003f);
        float v = boom(dice.white()) * std::exp(-t / (0.35f + size * 0.9f)) * 4.5f;
        v += body(dice.white()) * std::exp(-t / (0.08f + size * 0.2f)) * 1.2f;
        float rate2 = (300 + 500 * size) * std::exp(-t / (0.4f + size * 0.6f));
        if (dice.unit() < rate2 / r) v += dice.white() * 1.2f * std::exp(-t / 1.2f);
        v += debris(dice.white()) * std::exp(-t / 0.05f) * 0.6f;
        out[i] = v * attack;
    }
    return audio::normalised(out, 0.9f);
}

audio::Samples clang(int rate, std::uint32_t seed, float low) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(1.2f * r), 0.0f);
    float modes[6] = {low, low * 1.73f, low * 2.61f, low * 3.9f, low * 5.3f, low * 7.1f};
    float decay[6] = {0.4f, 0.32f, 0.25f, 0.18f, 0.12f, 0.08f};
    Band noise(r, 300, 6000);
    float phase[6];
    for (float &p : phase) p = dice.unit() * kTwoPi;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float v = 0;
        for (int m = 0; m < 6; ++m) v += std::sin(kTwoPi * modes[m] * t + phase[m]) * std::exp(-t / decay[m]) / float(m + 1);
        v += noise(dice.white()) * std::exp(-t / 0.01f) * 1.4f;
        out[i] = v * std::min(1.0f, t / 0.0005f);
    }
    return audio::normalised(out, 0.8f);
}

audio::Samples tone(int rate, float pitch, float on, float off, float seconds) {
    float r = float(rate);
    audio::Samples out(std::size_t(seconds * r), 0.0f);
    float period = on + off;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float u = std::fmod(t, period);
        float env = u < on ? std::min(1.0f, u / 0.004f) * std::min(1.0f, (on - u) / 0.004f) : 0.0f;
        out[i] = (std::sin(kTwoPi * pitch * t) + 0.2f * std::sin(kTwoPi * pitch * 3 * t)) * env * 0.5f;
    }
    return out;
}

audio::Samples klaxon(int rate) {
    float r = float(rate);
    audio::Samples out(std::size_t(2 * r), 0.0f);
    float phase = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float f = std::fmod(t, 1.0f) < 0.5f ? 660 : 520;
        phase += kTwoPi * f / r;
        float sq = std::sin(phase) + std::sin(phase * 3) / 3 + std::sin(phase * 5) / 5;
        float env = std::min(1.0f, std::fmod(t, 0.5f) / 0.01f);
        out[i] = sq * env * 0.35f;
    }
    return out;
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
    engine_.store("thrust", rocket(rate, 3), 1);
    engine_.store("rcs", puff(rate, 5), 1);
    engine_.store("cabin", audio::hum(rate, 8, 55, 7), 1);
    engine_.store("space", audio::drone(rate, 16, 36, 9), 1);
    engine_.store("raider", audio::engine(rate, 4, 2.2f, 11), 4);
    engine_.store("lock.seek", tone(rate, 880, 0.06f, 0.19f, 1.0f), 1);
    engine_.store("lock.held", tone(rate, 1320, 1, 0, 1.0f), 1);
    engine_.store("alarm", klaxon(rate), 1);
    for (int v = 0; v < 3; ++v) {
        std::string n = std::to_string(v);
        engine_.store("cannon." + n, cannon(rate, 20 + std::uint32_t(v)), 6);
        engine_.store("hostile." + n, hostile(rate, 30 + std::uint32_t(v)), 6);
        engine_.store("blast." + n, explosion(rate, 0.35f, 40 + std::uint32_t(v)), 4);
        engine_.store("clang." + n, clang(rate, 50 + std::uint32_t(v), 140 + 40 * float(v)), 3);
    }
    engine_.store("launch", launch(rate, 60), 3);
    engine_.store("big", explosion(rate, 1, 61), 2);
    engine_.store("struck", clang(rate, 62, 55), 2);
    engine_.store("beep.low", audio::chime(rate, 0.6f, 63), 2);
    engine_.store("beep.high", audio::chime(rate, 1.2f, 64), 2);
    engine_.store("music.battle", music(audio::Style::Space, 45, true, 96, 16, 0.7f, 31, rate), 1);
    engine_.store("music.title", music(audio::Style::Calm, 50, false, 72, 8, 0.35f, 33, rate), 1);
    engine_.store("music.won", music(audio::Style::Victory, 52, false, 112, 4, 0.75f, 35, rate), 1);
    engine_.store("music.lost", music(audio::Style::Night, 43, true, 56, 4, 0.25f, 37, rate), 1);
    engine_.setBusVolume("master", 0.85f);
    engine_.setBusVolume("music", 0.32f);
    engine_.setBusVolume("ambience", 0.5f);
    engine_.setBusVolume("effects", 0.95f);
    thrust_ = engine_.loop("thrust", "effects", 0, 0.5f);
    rcs_ = engine_.loop("rcs", "effects", 0, 0.1f);
    hum_ = engine_.loop("cabin", "ambience", 0, 2);
    space_ = engine_.loop("space", "ambience", 0, 3);
    tone_ = engine_.loop("lock.seek", "effects", 0, 0.01f);
    lockTone_ = engine_.loop("lock.held", "effects", 0, 0.01f);
    alarm_ = engine_.loop("alarm", "effects", 0, 0.05f);
    for (std::uint32_t &v : raiders_) v = engine_.emit("raider", "effects", 0, 0, 0, 0, true, 15, 900);
    battle_ = engine_.loop("music.battle", "music", 0, 2);
    theme_ = engine_.loop("music.title", "music", 0, 2);
    return true;
}

void Soundscape::update(const Hearing &h, float dt) {
    if (!started_) return;
    engine_.setListener(h.listener.x, h.listener.y, h.listener.z, h.forward.x, h.forward.y, h.forward.z);
    bool live = !h.title;
    float wanted[6] = {
        live && h.playing ? 0.15f + 0.85f * h.thrust : 0.0f,
        live && h.playing ? std::min(1.0f, h.turning) * 0.5f : 0.0f,
        live ? 0.35f : 0.0f,
        h.title ? 0.7f : 0.45f,
        h.alarm ? 0.35f : 0.0f,
        0,
    };
    float follow = 1 - std::exp(-dt * 10);
    for (int k = 0; k < 5; ++k) level_[k] += (wanted[k] - level_[k]) * follow;
    engine_.setVolume(thrust_, level_[0]);
    engine_.setPitch(thrust_, 0.85f + 0.3f * h.thrust);
    engine_.setVolume(rcs_, level_[1]);
    engine_.setVolume(hum_, level_[2]);
    engine_.setVolume(space_, level_[3]);
    engine_.setVolume(alarm_, level_[4]);
    engine_.setVolume(tone_, h.playing && !h.locked && h.locking > 0 ? 0.25f : 0.0f);
    engine_.setVolume(lockTone_, h.playing && h.locked ? 0.2f : 0.0f);
    for (int k = 0; k < 4; ++k) {
        engine_.move(raiders_[k], h.raiders[k].x, h.raiders[k].y, h.raiders[k].z, 0, 0, 0);
        engine_.setVolume(raiders_[k], h.playing ? h.raiderLevel[k] : 0.0f);
    }
    engine_.setVolume(battle_, h.playing ? 0.75f : 0.0f);
    engine_.setVolume(theme_, h.title ? 0.85f : 0.0f);
    if (h.won && !fanfare_) {
        fanfare_ = true;
        engine_.play("music.won", "music", 0.9f);
    }
    if (h.lost && !sting_) {
        sting_ = true;
        engine_.play("music.lost", "music", 0.8f);
    }
    if (!h.won) fanfare_ = false;
    if (!h.lost) sting_ = false;
    engine_.update();
}

void Soundscape::cue(Cue cue, Vec3 at, float strength) {
    if (!started_) return;
    float v = std::clamp(strength, 0.05f, 1.0f);
    std::string n = std::to_string(seed_++ % 3);
    std::uint32_t voice = 0;
    switch (cue) {
    case Cue::Cannon: voice = engine_.play("cannon." + n, "effects", 0.55f * v); break;
    case Cue::Hostile: voice = engine_.emit("hostile." + n, "effects", v, at.x, at.y, at.z, false, 20, 900); break;
    case Cue::Launch: voice = engine_.play("launch", "effects", 0.8f * v); break;
    case Cue::Blast: voice = engine_.emit("blast." + n, "effects", v, at.x, at.y, at.z, false, 40, 2500); break;
    case Cue::Big: voice = engine_.emit("big", "effects", v, at.x, at.y, at.z, false, 80, 4000); break;
    case Cue::Hit: voice = engine_.emit("clang." + n, "effects", v * 0.6f, at.x, at.y, at.z, false, 20, 800); break;
    case Cue::Struck: voice = engine_.play("struck", "effects", v); break;
    case Cue::Clank: voice = engine_.emit("clang." + n, "effects", v * 0.4f, at.x, at.y, at.z, false, 10, 500); break;
    }
    engine_.setPitch(voice, 0.92f + 0.16f * float((seed_ * 53) % 100) / 100);
    ++effects_;
}

void Soundscape::beep(bool high) {
    if (!started_) return;
    engine_.play(high ? "beep.high" : "beep.low", "effects", 0.5f);
    ++effects_;
}

std::string Soundscape::answer(const std::vector<std::string> &words) { return engine_.answer(words); }

}
