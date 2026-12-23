#include "sound.hpp"

#include "audio/dsp.hpp"
#include "audio/music.hpp"
#include "audio/sounds.hpp"

#include <algorithm>
#include <cmath>

namespace saltmere {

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

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

audio::Samples footstep(int rate, Ground ground, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    float length = ground == Ground::Sand ? 0.32f : ground == Ground::Water ? 0.45f : 0.24f;
    audio::Samples out(std::size_t(length * r), 0.0f);
    float heel = 0.0f, toe = ground == Ground::Rock ? 0.07f : 0.1f + 0.03f * dice.unit();
    Band crunch(r, ground == Ground::Sand ? 500.0f : 1800.0f, ground == Ground::Sand ? 2600.0f : 7500.0f);
    Band body(r, 60, ground == Ground::Rock ? 900.0f : 400.0f);
    Band wash(r, 350, 2800);
    float grain = 0;
    float bubble = 0, bubblePitch = 0, bubbleAge = 1;
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        auto contact = [&](float at, float decay) {
            float d = t - at;
            return d < 0 ? 0.0f : std::exp(-d / decay) * std::min(1.0f, d * 2000);
        };
        float density = contact(heel, ground == Ground::Sand ? 0.07f : 0.035f) + 0.8f * contact(toe, ground == Ground::Sand ? 0.09f : 0.04f);
        float v = 0;
        if (ground == Ground::Water) {
            float splash = contact(heel, 0.09f) + 0.7f * contact(toe + 0.04f, 0.12f);
            v += wash(dice.white()) * splash * 0.9f;
            if (bubbleAge > 0.03f && dice.unit() < 0.0015f * splash * 40) {
                bubbleAge = 0;
                bubblePitch = 500 + 900 * dice.unit();
            }
            bubbleAge += 1 / r;
            bubble += kTwoPi * bubblePitch * (1 + bubbleAge * 18) / r;
            v += std::sin(bubble) * std::exp(-bubbleAge * 90) * 0.25f;
        } else {
            float chance = density * (ground == Ground::Grass ? 0.09f : ground == Ground::Sand ? 0.05f : 0.03f);
            if (dice.unit() < chance) grain = dice.white() * (0.4f + 0.6f * dice.unit());
            grain *= ground == Ground::Rock ? 0.86f : 0.93f;
            v += crunch(grain + dice.white() * 0.05f * density) * (ground == Ground::Sand ? 1.4f : 1.0f);
            float thump = contact(heel, ground == Ground::Rock ? 0.012f : 0.025f);
            v += body(dice.white()) * thump * (ground == Ground::Rock ? 2.4f : 1.6f);
            if (ground == Ground::Rock) v += std::sin(kTwoPi * (210 + 40 * dice.unit()) * t) * contact(heel, 0.018f) * 0.3f;
        }
        out[i] = v;
    }
    return audio::normalised(out, ground == Ground::Rock ? 0.55f : 0.45f);
}

audio::Samples thud(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(0.35f * r), 0.0f);
    Band body(r, 40, 700);
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float e = std::exp(-t / 0.05f) * std::min(1.0f, t * 1500);
        out[i] = body(dice.white()) * e * 1.5f + std::sin(kTwoPi * (70 - 30 * t) * t) * e * 0.6f;
    }
    return audio::normalised(out, 0.6f);
}

audio::Samples glass(int rate, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(1.2f * r), 0.0f);
    const float base = 1180 + 120 * dice.unit();
    const float ratios[] = {1.0f, 2.32f, 4.25f, 6.63f, 9.38f};
    const float decays[] = {0.55f, 0.32f, 0.2f, 0.12f, 0.07f};
    const float gains[] = {0.5f, 0.32f, 0.22f, 0.14f, 0.08f};
    const float hits[] = {0.0f, 0.16f + 0.04f * dice.unit()};
    Band rope(r, 200, 1800);
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float v = 0;
        for (int h = 0; h < 2; ++h) {
            float d = t - hits[h];
            if (d < 0) continue;
            float strike = h == 0 ? 1.0f : 0.55f;
            for (int m = 0; m < 5; ++m)
                v += gains[m] * strike * std::sin(kTwoPi * base * ratios[m] * (1 + 0.002f * float(h)) * d) * std::exp(-d / decays[m]);
            v += dice.white() * std::exp(-d / 0.003f) * 0.3f * strike;
        }
        v += rope(dice.white()) * std::exp(-t / 0.08f) * 0.25f;
        out[i] = v;
    }
    return audio::normalised(out, 0.5f);
}

audio::Samples crickets(int rate, float seconds, std::uint32_t seed) {
    Dice dice(seed);
    float r = float(rate);
    audio::Samples out(std::size_t(seconds * r), 0.0f);
    struct Singer {
        float pitch, period, offset, gain, pulses;
    };
    std::vector<Singer> singers;
    for (int k = 0; k < 7; ++k)
        singers.push_back({4200 + 900 * dice.unit(), 0.55f + 0.6f * dice.unit(), dice.unit(), 0.2f + 0.8f * dice.unit(), 2 + float(int(dice.unit() * 3))});
    for (std::size_t i = 0; i < out.size(); ++i) {
        float t = float(i) / r;
        float v = 0;
        for (const Singer &s : singers) {
            float cycle = std::fmod(t / s.period + s.offset, 1.0f) * s.period;
            float pulse = cycle * 30;
            if (pulse < s.pulses) {
                float within = std::fmod(pulse, 1.0f);
                float shape = within < 0.6f ? std::sin(kTwoPi * 0.5f * within / 0.6f) : 0.0f;
                v += std::sin(kTwoPi * s.pitch * t) * shape * s.gain;
            }
        }
        out[i] = v * 0.2f;
    }
    return audio::seamless(audio::normalised(out, 0.35f), rate, 0.5f);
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
    engine_.store("surf", audio::surf(rate, 14, 3), 2);
    engine_.store("wind", audio::wind(rate, 12, 0.7f, 5), 1);
    engine_.store("birds", audio::birds(rate, 16, 9), 1);
    engine_.store("crickets", crickets(rate, 9, 13), 1);
    engine_.store("fire", audio::crackle(rate, 8, 17), 1);
    engine_.store("gull.a", audio::gull(rate, 21), 2);
    engine_.store("gull.b", audio::gull(rate, 22), 2);
    engine_.store("whoosh", audio::whoosh(rate, 1.6f, 23), 1);
    engine_.store("clink", glass(rate, 29), 2);
    engine_.store("land", thud(rate, 31), 2);
    const char *names[] = {"sand", "grass", "rock", "water"};
    for (int g = 0; g < 4; ++g)
        for (int v = 0; v < 3; ++v)
            engine_.store(std::string("step.") + names[g] + "." + std::to_string(v), footstep(rate, Ground(g), std::uint32_t(100 + g * 10 + v)), 3);
    engine_.store("music.day", music(audio::Style::Calm, 57, false, 74, 8, 0.35f, 3, rate), 1);
    engine_.store("music.dusk", music(audio::Style::Night, 52, true, 68, 8, 0.55f, 5, rate), 1);
    engine_.store("music.title", music(audio::Style::Adventure, 55, false, 84, 8, 0.4f, 9, rate), 1);
    engine_.store("music.won", music(audio::Style::Victory, 60, false, 96, 4, 0.7f, 7, rate), 1);
    engine_.store("music.lost", music(audio::Style::Night, 45, true, 56, 4, 0.2f, 11, rate), 1);
    engine_.setBusVolume("master", 0.8f);
    engine_.setBusVolume("music", 0.42f);
    engine_.setBusVolume("ambience", 0.75f);
    engine_.setBusVolume("effects", 0.9f);
    surfNear_ = engine_.emit("surf", "ambience", 0, 0, 0, 0, true, 6, 160);
    surfFar_ = engine_.loop("surf", "ambience", 0, 2);
    wind_ = engine_.loop("wind", "ambience", 0, 2);
    birds_ = engine_.loop("birds", "ambience", 0, 2);
    crickets_ = engine_.loop("crickets", "ambience", 0, 2);
    day_ = engine_.loop("music.day", "music", 0, 2);
    dusk_ = engine_.loop("music.dusk", "music", 0, 2);
    theme_ = engine_.loop("music.title", "music", 0, 2);
    return true;
}

void Soundscape::update(const Listening &l, float dt) {
    if (!started_) return;
    engine_.setListener(l.position.x, l.position.y, l.position.z, l.forward.x, l.forward.y, l.forward.z);
    engine_.move(surfNear_, l.shore.x, 0.3f, l.shore.y, 0, 0, 0);
    float follow = 1 - std::exp(-dt * 1.5f);
    float wanted[6] = {
        l.title ? 0.0f : 0.9f,
        0.35f * smooth(90, 10, l.altitude) + 0.15f,
        0.12f + 0.55f * smooth(5, 110, l.altitude),
        l.title ? 0.0f : 0.45f * smooth(0.1f, 0.6f, l.daylight) * smooth(10, 60, l.shoreDistance),
        l.title ? 0.0f : 0.5f * smooth(0.45f, 0.05f, l.daylight) * smooth(5, 40, l.shoreDistance),
        0,
    };
    for (int k = 0; k < 5; ++k) level_[k] += (wanted[k] - level_[k]) * follow;
    engine_.setVolume(surfNear_, level_[0]);
    engine_.setVolume(surfFar_, level_[1]);
    engine_.setVolume(wind_, level_[2]);
    engine_.setPitch(wind_, 0.85f + 0.3f * smooth(0, 110, l.altitude));
    engine_.setVolume(birds_, level_[3]);
    engine_.setVolume(crickets_, level_[4]);
    bool playing = !l.title && !l.won && !l.lost;
    float dusk = smooth(0.7f, 0.15f, l.daylight);
    float day = playing ? (1 - dusk) * (0.55f + 0.45f * l.progress) : 0.0f;
    float tense = playing ? std::max(dusk, l.urgency) : 0.0f;
    engine_.setVolume(day_, day);
    engine_.setVolume(dusk_, tense * 0.9f);
    engine_.setPitch(dusk_, 1 + 0.06f * l.urgency);
    engine_.setVolume(theme_, l.title ? 0.85f : 0.0f);
    if (l.won && !fanfare_) {
        fanfare_ = true;
        engine_.play("music.won", "music", 0.9f);
    }
    if (l.lost && !sting_) {
        sting_ = true;
        engine_.play("music.lost", "music", 0.8f);
    }
    if (!l.won) fanfare_ = false;
    if (!l.lost) sting_ = false;
    if (l.fire && fire_ == 0) fire_ = engine_.emit("fire", "ambience", 1.0f, l.beacon.x, l.beacon.y + 0.6f, l.beacon.z, true, 2, 90);
    if (!l.fire && fire_ != 0) {
        engine_.stop(fire_, 0.5f);
        fire_ = 0;
    }
    gullClock_ -= dt;
    if (gullClock_ <= 0 && !l.title) {
        Dice dice(seed_++);
        gullClock_ = 5 + 12 * dice.unit();
        if (l.daylight > 0.25f) {
            Vec2 out = l.shore - Vec2{l.hiker.x, l.hiker.z};
            float d = std::max(numen::length(out), 1.0f);
            Vec2 at = l.shore + out * (1 / d) * (20 + 60 * dice.unit()) + Vec2{dice.white() * 40, dice.white() * 40};
            engine_.emit(dice.unit() < 0.5f ? "gull.a" : "gull.b", "ambience", 0.7f, at.x, 18 + 20 * dice.unit(), at.y, false, 10, 250);
            ++effects_;
        }
    }
    engine_.update();
}

void Soundscape::step(Vec3 at, Ground ground, float loudness) {
    if (!started_) return;
    const char *names[] = {"sand", "grass", "rock", "water"};
    std::string name = std::string("step.") + names[int(ground)] + "." + std::to_string(seed_++ % 3);
    std::uint32_t voice = engine_.emit(name, "effects", 0.5f * loudness, at.x, at.y, at.z, false, 1.5f, 40);
    engine_.setPitch(voice, 0.92f + 0.16f * float((seed_ * 37) % 100) / 100);
    ++steps_;
}

void Soundscape::land(Vec3 at, float strength) {
    if (!started_) return;
    engine_.emit("land", "effects", std::clamp(strength, 0.1f, 1.0f), at.x, at.y, at.z, false, 1.5f, 40);
    ++effects_;
}

void Soundscape::clink(Vec3 at) {
    if (!started_) return;
    engine_.emit("clink", "effects", 0.9f, at.x, at.y, at.z, false, 1.5f, 50);
    ++effects_;
}

void Soundscape::ignite(Vec3 at) {
    if (!started_) return;
    engine_.emit("whoosh", "effects", 1.0f, at.x, at.y + 0.5f, at.z, false, 2, 80);
    ++effects_;
}

std::string Soundscape::answer(const std::vector<std::string> &words) { return engine_.answer(words); }

}
