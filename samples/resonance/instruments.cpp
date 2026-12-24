#include "instruments.hpp"

#include "audio/music.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace resonance {

namespace {

constexpr float kStep = 1.0f / static_cast<float>(kRate);

std::size_t frames(double seconds) { return static_cast<std::size_t>(std::max(seconds, 0.0) * kRate); }

float smooth(float x) {
    const float t = std::clamp(x, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float decibels(float db) { return std::pow(10.0f, db / 20.0f); }

float saturate(float x, float drive) { return std::tanh(x * drive) / std::tanh(drive); }

void ring(Samples &out, std::size_t from, float frequency, float level, float decay, float phase, float glide = 0, float glideTime = 0.03f) {
    if (frequency >= 0.46f * kRate || frequency <= 0.0f) return;
    const auto last = std::min(out.size(), from + frames(decay * 7.0f));
    const float fall = std::exp(-kStep / decay);
    float amplitude = level;
    if (glide == 0.0f) {
        const double w = static_cast<double>(kTurn) * frequency / kRate;
        const double c = std::cos(w), s = std::sin(w);
        double x = std::cos(phase), y = std::sin(phase);
        for (std::size_t i = from; i < last; ++i) {
            out[i] += static_cast<float>(y) * amplitude;
            const double nx = x * c - y * s;
            y = x * s + y * c;
            x = nx;
            amplitude *= fall;
        }
        return;
    }
    double at = phase;
    float bend = glide;
    const float settle = std::exp(-kStep / glideTime);
    for (std::size_t i = from; i < last; ++i) {
        out[i] += std::sin(static_cast<float>(at)) * amplitude;
        at += static_cast<double>(kTurn) * frequency * (1.0f + bend) * kStep;
        if (at > static_cast<double>(kTurn)) at -= static_cast<double>(kTurn);
        bend *= settle;
        amplitude *= fall;
    }
}

struct Formants {
    std::array<float, 5> hertz;
    std::array<float, 5> level;
    std::array<float, 5> width;
};

const Formants &formants(Voice voice, Vowel vowel) {
    static const std::array<std::array<Formants, 3>, 4> table{{
        {{{{325, 700, 2700, 3800, 4950}, {0, -16, -35, -40, -60}, {50, 60, 170, 180, 200}},
          {{450, 800, 2830, 3800, 4950}, {0, -11, -22, -22, -50}, {70, 80, 100, 130, 135}},
          {{800, 1150, 2900, 3900, 4950}, {0, -6, -32, -20, -50}, {80, 90, 120, 130, 140}}}},
        {{{{325, 700, 2530, 3500, 4950}, {0, -12, -30, -40, -64}, {50, 60, 170, 180, 200}},
          {{450, 800, 2830, 3500, 4950}, {0, -9, -16, -28, -55}, {70, 80, 100, 130, 135}},
          {{800, 1150, 2800, 3500, 4950}, {0, -4, -20, -36, -60}, {80, 90, 120, 130, 140}}}},
        {{{{350, 600, 2700, 2900, 3300}, {0, -20, -17, -14, -26}, {40, 60, 100, 120, 120}},
          {{400, 800, 2600, 2800, 3000}, {0, -10, -12, -12, -26}, {40, 80, 100, 120, 120}},
          {{650, 1080, 2650, 2900, 3250}, {0, -6, -7, -8, -22}, {80, 90, 120, 130, 140}}}},
        {{{{350, 600, 2400, 2675, 2950}, {0, -20, -32, -28, -36}, {40, 80, 100, 120, 120}},
          {{400, 750, 2400, 2600, 2900}, {0, -11, -21, -20, -40}, {40, 80, 100, 120, 120}},
          {{600, 1040, 2250, 2450, 2750}, {0, -7, -9, -9, -20}, {60, 70, 110, 120, 130}}}},
    }};
    return table[static_cast<std::size_t>(voice)][static_cast<std::size_t>(vowel)];
}

struct Follow {
    float pitch = 0;
    float level = 0;
    int note = -1;
};

class Reader {
public:
    Reader(const std::vector<Sung> &line, double late) : line_(line), late_(late) {}

    Follow at(double t) {
        t -= late_;
        while (next_ < line_.size() && line_[next_].start <= t) now_ = static_cast<int>(next_++);
        Follow f;
        f.note = now_;
        if (now_ < 0) return f;
        const Sung &n = line_[static_cast<std::size_t>(now_)];
        f.pitch = static_cast<float>(n.pitch);
        f.level = t < n.start + n.length ? n.level : 0.0f;
        return f;
    }

private:
    const std::vector<Sung> &line_;
    double late_;
    std::size_t next_ = 0;
    int now_ = -1;
};

}

Dice::Dice(std::uint32_t seed) : state_(seed * 2654435761u + 0x9e3779b9u) {
    if (state_ == 0) state_ = 1;
    for (int i = 0; i < 4; ++i) next();
}

std::uint32_t Dice::next() {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return state_;
}

float Dice::unit() { return static_cast<float>(next() >> 8) / 16777216.0f; }

float Dice::gauss() {
    float sum = 0;
    for (int i = 0; i < 6; ++i) sum += white();
    return sum * 0.7071f;
}

void Filter::tune(float hertz, float q) {
    const float f = std::clamp(hertz, 5.0f, 0.46f * kRate);
    const float g = std::tan(0.5f * kTurn * f * kStep);
    k_ = 1.0f / std::max(q, 0.05f);
    a1_ = 1.0f / (1.0f + g * (g + k_));
    a2_ = g * a1_;
    a3_ = g * a2_;
}

float Saw::step(float hertz) {
    const float d = hertz * kStep;
    phase_ += d;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    float y = 2.0f * phase_ - 1.0f;
    if (phase_ < d) {
        const float t = phase_ / d;
        y -= t + t - t * t - 1.0f;
    } else if (phase_ > 1.0f - d) {
        const float t = (phase_ - 1.0f) / d;
        y -= t * t + t + t + 1.0f;
    }
    return y;
}

Wander::Wander(std::uint32_t seed, float hertz) : dice_(seed), span_(std::max(1, static_cast<int>(kRate / std::max(hertz, 0.01f)))) {
    to_ = dice_.white();
}

float Wander::step() {
    if (left_ <= 0) {
        from_ = to_;
        to_ = dice_.white();
        left_ = static_cast<int>(static_cast<float>(span_) * dice_.range(0.6f, 1.4f)) + 1;
        t_ = 0;
        const float whole = static_cast<float>(left_);
        span_ = std::max(span_, 1);
        step_ = 1.0f / whole;
    }
    --left_;
    t_ += step_;
    return from_ + (to_ - from_) * smooth(t_);
}

float hertz(int pitch) { return 440.0f * std::pow(2.0f, static_cast<float>(pitch - 69) / 12.0f); }

void scaleTo(Samples &samples, float peak) {
    float most = 0;
    for (float x : samples) most = std::max(most, std::fabs(x));
    if (most < 1e-9f) return;
    const float k = peak / most;
    for (float &x : samples) x *= k;
}

void fadeEnds(Samples &samples, float in, float out) {
    const std::size_t a = std::min(frames(in), samples.size()), b = std::min(frames(out), samples.size());
    for (std::size_t i = 0; i < a; ++i) samples[i] *= smooth(static_cast<float>(i) / static_cast<float>(a));
    for (std::size_t i = 0; i < b; ++i) samples[samples.size() - 1 - i] *= smooth(static_cast<float>(i) / static_cast<float>(b));
}

Samples seamless(const Samples &samples, float overlap) {
    const std::size_t n = std::min(frames(overlap), samples.size() / 3);
    if (n == 0) return samples;
    Samples out(samples.begin(), samples.end() - static_cast<std::ptrdiff_t>(n));
    for (std::size_t i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n) * 0.25f * kTurn;
        out[i] = samples[i] * std::sin(t) + samples[samples.size() - n + i] * std::cos(t);
    }
    return out;
}

Samples taiko(float base, float force, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(2.6), 0.0f);
    constexpr std::array<float, 11> ratios{1.0f, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f, 3.6f, 4.06f, 4.6f};
    constexpr std::array<float, 11> levels{1.0f, 0.55f, 0.36f, 0.42f, 0.24f, 0.2f, 0.16f, 0.13f, 0.1f, 0.08f, 0.06f};
    const float bend = 0.16f + 0.34f * force;
    for (std::size_t m = 0; m < ratios.size(); ++m) {
        const float f = base * ratios[m] * dice.range(0.99f, 1.01f);
        const float strength = levels[m] * (m == 0 ? 1.0f : std::pow(force, 0.5f + 0.12f * static_cast<float>(m))) * dice.range(0.8f, 1.2f);
        const float decay = (m == 0 ? 0.24f : 0.27f / (1.0f + 0.3f * static_cast<float>(m))) * dice.range(0.9f, 1.1f);
        ring(out, 0, f, strength, decay, dice.unit() * 0.4f, bend / (1.0f + 0.25f * static_cast<float>(m)), 0.032f);
    }
    ring(out, 0, base * 0.99f, 0.13f, 0.7f, 0.3f);
    ring(out, 0, 48.0f, 0.55f * force, 0.17f, 0.0f, 2.2f, 0.033f);
    for (int k = 0; k < 5; ++k) ring(out, 0, dice.range(170, 420), 0.09f * force, dice.range(0.05f, 0.11f), dice.unit() * kTurn);
    Filter skin, wood;
    skin.tune(1100 + 2300 * force, 0.8f);
    wood.tune(3000 + 2200 * force, 1.1f);
    const float slap = std::exp(-kStep / 0.011f), click = std::exp(-kStep / 0.0028f), air = std::exp(-kStep / 0.09f);
    float a = 1, b = 1, c = 1;
    Filter wind;
    wind.tune(260, 0.7f);
    for (std::size_t i = 0; i < frames(0.7); ++i) {
        const float n = dice.white();
        skin.step(n);
        wood.step(n);
        wind.step(n);
        out[i] += skin.low * a * 1.25f * force + (wood.band + wood.high * 0.35f) * b * 2.4f * force + wind.low * c * 0.2f;
        a *= slap;
        b *= click;
        c *= air;
    }
    for (float &x : out) x = saturate(x, 0.8f + 1.1f * force);
    scaleTo(out, 0.95f);
    fadeEnds(out, 0.0005f, 0.25f);
    return out;
}

Samples shime(std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(0.5), 0.0f);
    const float base = dice.range(318, 336);
    constexpr std::array<float, 8> ratios{1.0f, 1.59f, 2.14f, 2.3f, 2.65f, 2.92f, 3.5f, 4.15f};
    for (std::size_t m = 0; m < ratios.size(); ++m)
        ring(out, 0, base * ratios[m] * dice.range(0.985f, 1.015f), 0.9f / (1.0f + 0.7f * static_cast<float>(m)), 0.06f / (1.0f + 0.12f * static_cast<float>(m)),
             dice.unit() * 0.5f, 0.12f, 0.012f);
    Filter snap;
    snap.tune(4200, 0.9f);
    float a = 1;
    const float fall = std::exp(-kStep / 0.007f);
    for (std::size_t i = 0; i < frames(0.12); ++i) {
        snap.step(dice.white());
        out[i] += snap.band * a * 0.9f;
        a *= fall;
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.0003f, 0.1f);
    return out;
}

Samples pulse(float level, std::uint32_t seed) {
    Samples out = numen::audio::instrument(numen::audio::Instrument::Kick, 36, 0, 1, kRate, seed);
    const Samples click = numen::audio::instrument(numen::audio::Instrument::Snare, 38, 0, 1, kRate, seed + 1);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kStep;
        if (i < click.size()) out[i] += click[i] * 0.4f * level * std::exp(-t / 0.02f);
        out[i] = saturate(out[i], 1.2f);
    }
    scaleTo(out, 0.95f);
    fadeEnds(out, 0.0002f, 0.08f);
    return out;
}

Samples snare(std::uint32_t seed) {
    Samples out = numen::audio::instrument(numen::audio::Instrument::Snare, 38, 0, 1, kRate, seed);
    for (float &x : out) x = saturate(x, 1.3f);
    scaleTo(out, 0.95f);
    fadeEnds(out, 0.0002f, 0.06f);
    return out;
}

Samples hat(std::uint32_t seed) {
    Samples out = numen::audio::instrument(numen::audio::Instrument::Hat, 42, 0, 1, kRate, seed);
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.0002f, 0.03f);
    return out;
}

Samples rim(std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(0.45), 0.0f);
    for (float f : {430.0f, 905.0f, 1330.0f, 1980.0f, 2740.0f, 3900.0f})
        ring(out, 0, f * dice.range(0.97f, 1.03f), 0.6f / std::sqrt(f / 430.0f), 0.045f * std::sqrt(430.0f / f), dice.unit() * kTurn);
    Filter snap;
    snap.tune(3200, 1.2f);
    float a = 1;
    const float fall = std::exp(-kStep / 0.002f);
    for (std::size_t i = 0; i < frames(0.03); ++i) {
        snap.step(dice.white());
        out[i] += snap.band * a;
        a *= fall;
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.0003f, 0.1f);
    return out;
}

Samples colossus(std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(5.5), 0.0f);
    for (int k = 0; k < 4; ++k) {
        const Samples hit = taiko(dice.range(39, 62), 1.0f, seed * 17u + static_cast<std::uint32_t>(k));
        const std::size_t late = frames(dice.range(0.0f, 0.014f) * static_cast<float>(k > 0));
        for (std::size_t i = 0; i < hit.size() && i + late < out.size(); ++i) out[i + late] += hit[i] * (k == 0 ? 0.8f : 0.45f);
    }
    ring(out, 0, 36.7f, 0.75f, 0.5f, 0.0f, 1.8f, 0.05f);
    ring(out, 0, 48.0f, 0.7f, 0.2f, 0.0f, 2.3f, 0.033f);
    Filter body, rubble;
    float a = 1, b = 1;
    const float fallA = std::exp(-kStep / 0.38f), fallB = std::exp(-kStep / 0.13f);
    Wander shake(seed + 5, 14);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kStep;
        if (i % 32 == 0) {
            body.tune(90 + 520 * std::exp(-t / 0.3f), 0.8f);
            rubble.tune(500 + 7500 * std::exp(-t / 0.08f), 0.7f);
        }
        const float n = dice.white();
        body.step(n);
        rubble.step(n);
        out[i] += body.low * a * (0.75f + 0.45f * shake.step()) + rubble.low * b * 1.1f;
        a *= fallA;
        b *= fallB;
    }
    for (float &x : out) x = saturate(x, 1.35f);
    scaleTo(out, 0.98f);
    fadeEnds(out, 0.0005f, 1.2f);
    return out;
}

Samples depth(float base, float seconds) {
    Samples out(frames(seconds), 0.0f);
    ring(out, 0, base, 1.0f, seconds * 0.24f, 0.0f, 1.1f, 0.12f);
    ring(out, 0, base * 2.0f, 0.16f, seconds * 0.12f, 0.0f, 1.1f, 0.12f);
    for (float &x : out) x = saturate(x, 1.5f);
    scaleTo(out, 0.95f);
    fadeEnds(out, 0.004f, seconds * 0.3f);
    return out;
}

Samples bell(float prime, float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds), 0.0f);
    constexpr std::array<std::array<float, 3>, 16> partials{{{0.5f, 0.62f, 1.0f},
                                                             {1.0f, 0.5f, 0.62f},
                                                             {1.183f, 0.6f, 0.5f},
                                                             {1.506f, 0.28f, 0.38f},
                                                             {2.0f, 0.75f, 0.33f},
                                                             {2.514f, 0.24f, 0.21f},
                                                             {2.662f, 0.3f, 0.2f},
                                                             {3.011f, 0.42f, 0.18f},
                                                             {4.166f, 0.36f, 0.125f},
                                                             {5.433f, 0.27f, 0.09f},
                                                             {6.796f, 0.2f, 0.066f},
                                                             {8.215f, 0.15f, 0.05f},
                                                             {9.67f, 0.11f, 0.038f},
                                                             {11.2f, 0.08f, 0.03f},
                                                             {12.8f, 0.055f, 0.024f},
                                                             {14.4f, 0.04f, 0.019f}}};
    const float longest = seconds * 0.27f;
    for (const auto &p : partials) {
        const float split = dice.range(0.25f, 0.9f);
        const float f = prime * p[0] * dice.range(0.998f, 1.002f);
        ring(out, 0, f - split * 0.5f, p[1] * 0.55f, longest * p[2], dice.unit() * kTurn);
        ring(out, 0, f + split * 0.5f, p[1] * 0.45f, longest * p[2] * dice.range(0.85f, 1.1f), dice.unit() * kTurn);
    }
    for (int k = 0; k < 26; ++k) ring(out, 0, prime * dice.range(7, 26), 0.05f, dice.range(0.012f, 0.07f), dice.unit() * kTurn);
    Filter clap;
    clap.tune(prime * 9.0f, 0.8f);
    float a = 1;
    const float fall = std::exp(-kStep / 0.006f);
    for (std::size_t i = 0; i < frames(0.06); ++i) {
        clap.step(dice.white());
        out[i] += clap.band * a * 0.9f;
        a *= fall;
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.0006f, seconds * 0.25f);
    return out;
}

Samples tamtam(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds), 0.0f);
    for (int k = 0; k < 340; ++k) {
        const float u = dice.unit();
        const float f = 62.0f * std::pow(180.0f, u) * dice.range(0.98f, 1.02f);
        const float level = 1.0f / std::sqrt(1.0f + f / 420.0f) * dice.range(0.3f, 1.0f);
        const float decay = std::clamp(seconds * 0.26f / (1.0f + f / 2600.0f), 0.25f, 4.0f);
        const float bloom = 0.012f + 0.42f * smooth(std::log2(f / 200.0f) / 5.0f);
        const auto last = std::min(out.size(), frames(decay * 7.0f + bloom));
        const double w = static_cast<double>(kTurn) * f / kRate;
        const double c = std::cos(w), s = std::sin(w);
        const float phase = dice.unit() * kTurn;
        double x = std::cos(phase), y = std::sin(phase);
        float fall = 1, grow = 1;
        const float down = std::exp(-kStep / decay), up = std::exp(-kStep / bloom);
        for (std::size_t i = 0; i < last; ++i) {
            out[i] += static_cast<float>(y) * level * fall * (1.0f - grow);
            const double nx = x * c - y * s;
            y = x * s + y * c;
            x = nx;
            fall *= down;
            grow *= up;
        }
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.001f, seconds * 0.3f);
    return out;
}

Samples rise(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds), 0.0f);
    Filter one, two, floor;
    std::array<double, 6> phase{};
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(out.size());
        if (i % 32 == 0) {
            one.tune(180.0f * std::pow(28.0f, t), 2.2f);
            two.tune(320.0f * std::pow(30.0f, t), 3.5f);
            floor.tune(40.0f + 60.0f * t, 0.9f);
        }
        const float n = dice.white();
        one.step(n);
        two.step(n);
        floor.step(n);
        float shepard = 0;
        for (std::size_t k = 0; k < phase.size(); ++k) {
            const float place = std::fmod(static_cast<float>(k) / 6.0f + t * 1.5f / 6.0f * 1.0f, 1.0f);
            const float f = 55.0f * std::pow(2.0f, place * 6.0f);
            phase[k] += static_cast<double>(kTurn * f) * kStep;
            if (phase[k] > static_cast<double>(kTurn)) phase[k] -= static_cast<double>(kTurn);
            shepard += std::sin(static_cast<float>(phase[k])) * std::pow(std::sin(place * 0.5f * kTurn), 2.0f);
        }
        const float swell = std::pow(t, 2.4f);
        out[i] = (one.band * 1.1f + two.band * 0.8f + floor.low * 1.4f + shepard * 0.16f) * swell;
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.05f, 0.012f);
    return out;
}

Samples choir(const std::vector<Sung> &line, Voice voice, int singers, double seconds, std::uint32_t seed) {
    Samples out(frames(seconds), 0.0f);
    for (int s = 0; s < singers; ++s) {
        Dice dice(seed * 131u + static_cast<std::uint32_t>(s) * 7919u);
        Reader reader(line, dice.range(-0.02f, 0.075f));
        Saw source(dice.unit());
        Wander drift(dice.next(), 2.3f), tremble(dice.next(), 19.0f), swell(dice.next(), 0.6f);
        const float detune = dice.gauss() * 0.075f;
        const float tract = dice.range(0.95f, 1.05f);
        const float rate = dice.range(4.8f, 6.1f), widest = dice.range(0.16f, 0.34f);
        const float attack = dice.range(0.11f, 0.2f), fall = dice.range(0.2f, 0.32f);
        float vibrato = dice.unit() * kTurn, pitch = 0, level = 0, age = 0;
        std::array<Filter, 5> mouth;
        std::array<float, 5> gains{};
        std::array<float, 5> centre{}, width{};
        Filter throat, breathy;
        breathy.tune(3000, 0.7f);
        int note = -1;
        bool first = true;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const Follow f = reader.at(static_cast<double>(i) * kStep);
            if (f.note < 0) continue;
            if (f.note != note) {
                note = f.note;
                if (level < 0.02f) pitch = f.pitch - 0.7f;
                age = 0;
            }
            age += kStep;
            pitch += (f.pitch - pitch) * (1.0f - std::exp(-kStep / 0.045f));
            level += (f.level - level) * (1.0f - std::exp(-kStep / (f.level > level ? attack : fall)));
            if (level < 1e-4f && f.level == 0.0f) continue;
            vibrato += kTurn * rate * kStep;
            if (vibrato > kTurn) vibrato -= kTurn;
            const float depth = widest * smooth((age - 0.25f) / 0.8f);
            const float bend = detune + depth * std::sin(vibrato) + 0.07f * drift.step() + 0.035f * tremble.step();
            if (i % 24 == 0) {
                const Formants &goal = formants(voice, line[static_cast<std::size_t>(note)].vowel);
                const float ease = first ? 1.0f : 1.0f - std::exp(-24.0f * kStep / 0.12f);
                for (std::size_t k = 0; k < mouth.size(); ++k) {
                    centre[k] += (goal.hertz[k] * tract - centre[k]) * ease;
                    width[k] += (goal.width[k] * 1.25f - width[k]) * ease;
                    gains[k] += (decibels(goal.level[k] * 0.86f) - gains[k]) * ease;
                    mouth[k].tune(centre[k], centre[k] / width[k]);
                }
                throat.tune(900.0f + 2700.0f * level, 0.6f);
                first = false;
            }
            const float f0 = 440.0f * std::exp2((pitch + bend - 69.0f) / 12.0f);
            throat.step(source.step(f0));
            breathy.step(dice.white());
            const float x = throat.low + breathy.high * 0.05f;
            float y = 0;
            for (std::size_t k = 0; k < mouth.size(); ++k) {
                mouth[k].step(x);
                y += mouth[k].peak * gains[k];
            }
            out[i] += y * level * (1.0f + 0.16f * swell.step());
        }
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.01f, 0.1f);
    return out;
}

Samples horns(const std::vector<Sung> &line, int players, float brightness, double seconds, std::uint32_t seed) {
    Samples out(frames(seconds), 0.0f);
    for (int s = 0; s < players; ++s) {
        Dice dice(seed * 257u + static_cast<std::uint32_t>(s) * 6151u);
        Reader reader(line, dice.range(-0.012f, 0.03f));
        Saw source(dice.unit());
        Wander drift(dice.next(), 1.7f), lip(dice.next(), 31.0f);
        const float detune = dice.gauss() * 0.05f;
        const float rate = dice.range(4.4f, 5.4f);
        float vibrato = dice.unit() * kTurn, pitch = 0, level = 0, age = 10, bite = 0;
        Filter bore, body, bellmouth;
        body.tune(480, 1.1f);
        bellmouth.tune(1250, 1.4f);
        int note = -1;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const Follow f = reader.at(static_cast<double>(i) * kStep);
            if (f.note < 0) continue;
            if (f.note != note) {
                note = f.note;
                pitch = f.pitch;
                age = 0;
                bite = 1;
                level *= 0.45f;
            }
            age += kStep;
            bite *= std::exp(-kStep / 0.09f);
            level += (f.level - level) * (1.0f - std::exp(-kStep / (f.level > level ? 0.034f : 0.11f)));
            if (level < 1e-4f && f.level == 0.0f) continue;
            vibrato += kTurn * rate * kStep;
            if (vibrato > kTurn) vibrato -= kTurn;
            const float bend = detune - 0.55f * std::exp(-age / 0.028f) + 0.07f * smooth((age - 0.4f) / 0.7f) * std::sin(vibrato) + 0.05f * drift.step() +
                               0.03f * lip.step() * (0.3f + bite);
            if (i % 16 == 0) bore.tune((230.0f + 3300.0f * brightness * std::pow(level, 1.7f)) * (1.0f + 0.7f * bite), 0.75f);
            const float f0 = 440.0f * std::exp2((pitch + bend - 69.0f) / 12.0f);
            bore.step(source.step(f0) + dice.white() * 0.05f * bite);
            const float x = std::tanh(bore.low * (1.2f + 1.8f * level * brightness));
            body.step(x);
            bellmouth.step(x);
            out[i] += (x * 0.55f + body.peak * 0.7f + bellmouth.peak * 0.5f) * level;
        }
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.004f, 0.08f);
    return out;
}

Samples braam(int root, float seconds, std::uint32_t seed) {
    Samples out(frames(seconds), 0.0f);
    constexpr std::array<int, 7> stack{0, 0, 0, 7, 12, 12, 19};
    constexpr std::array<float, 7> levels{1.0f, 1.0f, 0.9f, 0.7f, 0.75f, 0.7f, 0.35f};
    for (std::size_t s = 0; s < stack.size() * 2; ++s) {
        Dice dice(seed * 521u + static_cast<std::uint32_t>(s) * 4099u);
        Saw source(dice.unit());
        Wander drift(dice.next(), 3.0f), growl(dice.next(), 38.0f);
        const float detune = dice.gauss() * 0.09f;
        const float base = static_cast<float>(root + stack[s % stack.size()]);
        const float level = levels[s % stack.size()];
        Filter bore;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const float t = static_cast<float>(i) * kStep;
            const float shape = smooth(t / 0.055f) * std::exp(-std::max(t - 0.35f * seconds, 0.0f) / (0.2f * seconds));
            if (i % 16 == 0) bore.tune(140.0f + 2700.0f * std::pow(shape, 1.6f) * std::exp(-t / (0.42f * seconds)), 0.9f);
            const float bend = detune - 0.8f * std::exp(-t / 0.05f) - 0.35f * smooth((t / seconds - 0.55f) * 2.0f) + 0.05f * drift.step();
            const float f0 = 440.0f * std::exp2((base + bend - 69.0f) / 12.0f);
            bore.step(source.step(f0) * (1.0f + 0.35f * growl.step() * shape));
            out[i] += std::tanh(bore.low * 2.2f) * shape * level;
        }
    }
    ring(out, 0, hertz(root) * 0.5f, 4.5f, seconds * 0.2f, 0.0f, 0.4f, 0.08f);
    for (float &x : out) x = saturate(x * 0.12f, 1.4f);
    scaleTo(out, 0.95f);
    fadeEnds(out, 0.003f, seconds * 0.25f);
    return out;
}

Samples bowed(int pitch, float seconds, std::uint32_t seed) {
    Samples out(frames(seconds + 0.16), 0.0f);
    const float f = hertz(pitch);
    for (int s = 0; s < 6; ++s) {
        Dice dice(seed * 97u + static_cast<std::uint32_t>(s) * 3001u);
        Saw source(dice.unit());
        const float detune = std::exp2(dice.gauss() * 0.075f / 12.0f);
        const float late = dice.range(0.0f, 0.012f);
        Filter string, rosin;
        rosin.tune(2600, 1.1f);
        for (std::size_t i = 0; i < out.size(); ++i) {
            const float t = static_cast<float>(i) * kStep - late;
            if (t < 0) continue;
            const float shape = smooth(t / 0.012f) * std::exp(-t / (seconds * 0.62f));
            if (i % 16 == 0) string.tune(700.0f + 4600.0f * std::exp(-t / 0.05f) + 1200.0f * shape, 0.8f);
            string.step(source.step(f * detune));
            rosin.step(dice.white());
            out[i] += (string.low + rosin.band * 0.34f * std::exp(-t / 0.03f)) * shape;
        }
    }
    std::array<Filter, 4> wood;
    constexpr std::array<float, 4> places{290, 470, 1150, 2700}, gains{0.55f, 0.5f, 0.45f, 0.6f};
    for (std::size_t k = 0; k < wood.size(); ++k) wood[k].tune(places[k], 2.4f);
    for (float &x : out) {
        float y = x * 0.6f;
        for (std::size_t k = 0; k < wood.size(); ++k) {
            wood[k].step(x);
            y += wood[k].peak * gains[k];
        }
        x = y;
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.001f, 0.09f);
    return out;
}

Samples legato(const std::vector<Sung> &line, int players, double seconds, std::uint32_t seed) {
    Samples out(frames(seconds), 0.0f);
    for (int s = 0; s < players; ++s) {
        Dice dice(seed * 389u + static_cast<std::uint32_t>(s) * 5227u);
        Reader reader(line, dice.range(-0.02f, 0.05f));
        Saw source(dice.unit());
        Wander drift(dice.next(), 2.0f), bow(dice.next(), 9.0f);
        const float detune = dice.gauss() * 0.08f;
        const float rate = dice.range(5.1f, 6.4f), depth = dice.range(0.12f, 0.24f);
        float vibrato = dice.unit() * kTurn, pitch = 0, level = 0;
        Filter string;
        int note = -1;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const Follow f = reader.at(static_cast<double>(i) * kStep);
            if (f.note < 0) continue;
            if (f.note != note) {
                note = f.note;
                if (level < 0.02f) pitch = f.pitch;
            }
            pitch += (f.pitch - pitch) * (1.0f - std::exp(-kStep / 0.03f));
            level += (f.level - level) * (1.0f - std::exp(-kStep / (f.level > level ? 0.14f : 0.2f)));
            if (level < 1e-4f && f.level == 0.0f) continue;
            vibrato += kTurn * rate * kStep;
            if (vibrato > kTurn) vibrato -= kTurn;
            if (i % 24 == 0) string.tune(900.0f + 3600.0f * level, 0.7f);
            const float f0 = 440.0f * std::exp2((pitch + detune + depth * std::sin(vibrato) + 0.05f * drift.step() - 69.0f) / 12.0f);
            string.step(source.step(f0) + dice.white() * 0.05f);
            out[i] += string.low * level * (1.0f + 0.12f * bow.step());
        }
    }
    std::array<Filter, 4> wood;
    constexpr std::array<float, 4> places{280, 460, 1150, 2900}, gains{0.5f, 0.5f, 0.4f, 0.45f};
    for (std::size_t k = 0; k < wood.size(); ++k) wood[k].tune(places[k], 2.0f);
    for (float &x : out) {
        float y = x * 0.6f;
        for (std::size_t k = 0; k < wood.size(); ++k) {
            wood[k].step(x);
            y += wood[k].peak * gains[k];
        }
        x = y;
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.01f, 0.1f);
    return out;
}

Samples drone(int root, float seconds, std::uint32_t seed) {
    Samples out(frames(seconds), 0.0f);
    constexpr std::array<int, 5> stack{0, 0, 7, 12, 19};
    for (std::size_t s = 0; s < 10; ++s) {
        Dice dice(seed * 73u + static_cast<std::uint32_t>(s) * 2203u);
        Saw source(dice.unit());
        Wander breathe(dice.next(), 0.13f), open(dice.next(), 0.09f), drift(dice.next(), 0.7f);
        const float base = static_cast<float>(root + stack[s % stack.size()]) + dice.gauss() * 0.06f;
        Filter dark;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const float gate = open.step();
            if (i % 64 == 0) dark.tune(150.0f + 260.0f * (0.5f + 0.5f * gate), 1.3f);
            dark.step(source.step(440.0f * std::exp2((base + 0.05f * drift.step() - 69.0f) / 12.0f)));
            out[i] += dark.low * (0.6f + 0.4f * breathe.step()) / (1.0f + 0.4f * static_cast<float>(s % stack.size()));
        }
    }
    scaleTo(out, 0.85f);
    return out;
}

Samples drip(std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(0.42), 0.0f);
    const float f = dice.range(620, 1900);
    const float late = dice.range(0.011f, 0.03f);
    ring(out, 0, f * dice.range(2.6f, 3.8f), 0.18f, 0.003f, dice.unit() * kTurn);
    const float decay = 26.0f / f;
    float at = 0;
    for (std::size_t i = frames(late); i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kStep - late;
        at += kTurn * f * (1.0f + 5.5f * t) * kStep;
        out[i] += std::sin(at) * std::exp(-t / decay) * smooth(t / 0.0012f);
    }
    if (dice.unit() < 0.6f) {
        const float again = late + dice.range(0.05f, 0.12f), g = f * dice.range(1.3f, 1.9f);
        at = 0;
        for (std::size_t i = frames(again); i < out.size(); ++i) {
            const float t = static_cast<float>(i) * kStep - again;
            at += kTurn * g * (1.0f + 7.0f * t) * kStep;
            out[i] += 0.4f * std::sin(at) * std::exp(-t / (18.0f / g)) * smooth(t / 0.001f);
        }
    }
    scaleTo(out, 0.85f);
    fadeEnds(out, 0.0004f, 0.08f);
    return out;
}

Samples plunge(std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(1.5), 0.0f);
    Filter slap, spray;
    float a = 1, b = 0;
    const float fall = std::exp(-kStep / 0.06f);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kStep;
        if (i % 32 == 0) {
            slap.tune(300 + 1700 * std::exp(-t / 0.05f), 0.8f);
            spray.tune(2300 + 2500 * std::exp(-t / 0.3f), 0.7f);
        }
        const float n = dice.white();
        slap.step(n);
        spray.step(n);
        b = smooth(t / 0.07f) * std::exp(-t / 0.28f);
        out[i] = slap.low * a * 1.4f + spray.band * b * 0.5f;
        a *= fall;
    }
    for (int k = 0; k < 70; ++k) {
        const std::size_t from = frames(0.03f - 0.33f * std::log(std::max(dice.unit(), 0.02f)));
        const float f = dice.range(380, 2700);
        if (from < out.size()) ring(out, from, f, dice.range(0.05f, 0.2f), 16.0f / f, 0.0f, -0.12f, 0.02f);
    }
    scaleTo(out, 0.85f);
    fadeEnds(out, 0.001f, 0.4f);
    return out;
}

Samples breath(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds), 0.0f);
    std::array<Filter, 4> mouth;
    Filter air;
    air.tune(5200, 0.6f);
    Wander flutter(seed + 1, 9.0f);
    const float in = seconds * 0.4f;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kStep;
        const bool inhale = t < in;
        const float u = inhale ? t / in : (t - in * 1.12f) / (seconds - in * 1.12f);
        const float shape = u <= 0 ? 0.0f : std::pow(std::sin(std::clamp(u, 0.0f, 1.0f) * 0.5f * kTurn), inhale ? 1.6f : 0.9f) * (inhale ? 0.6f : 1.0f);
        if (i % 32 == 0) {
            const float open = inhale ? 1.12f : 0.92f - 0.14f * u;
            mouth[0].tune(520 * open, 3.0f);
            mouth[1].tune(1350 * open, 4.0f);
            mouth[2].tune(2550 * open, 5.0f);
            mouth[3].tune(3700 * open, 5.0f);
        }
        const float n = dice.white();
        air.step(n);
        float y = air.band * (inhale ? 0.34f : 0.2f);
        constexpr std::array<float, 4> gains{0.75f, 1.0f, 0.8f, 0.5f};
        for (std::size_t k = 0; k < mouth.size(); ++k) {
            mouth[k].step(n);
            y += mouth[k].peak * gains[k];
        }
        out[i] = y * shape * (1.0f + 0.14f * flutter.step());
    }
    scaleTo(out, 0.8f);
    fadeEnds(out, 0.02f, 0.05f);
    return out;
}

Samples whisper(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds), 0.0f);
    constexpr std::array<std::array<float, 3>, 6> vowels{{{730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}, {660, 1720, 2410}}};
    float t = 0.02f;
    while (t < seconds - 0.35f) {
        const int words = 2 + static_cast<int>(dice.unit() * 3.0f);
        for (int w = 0; w < words && t < seconds - 0.35f; ++w) {
            const float kind = dice.unit();
            const float hiss = dice.range(0.06f, 0.15f), voiced = dice.range(0.08f, 0.17f);
            Filter teeth;
            const float place = kind < 0.4f ? dice.range(5600, 7600) : kind < 0.75f ? dice.range(2700, 3700) : dice.range(1400, 2200);
            teeth.tune(place, 1.3f);
            const std::size_t a = frames(t), b = frames(t + hiss);
            for (std::size_t i = a; i < b && i < out.size(); ++i) {
                teeth.step(dice.white());
                const float u = static_cast<float>(i - a) / static_cast<float>(b - a);
                out[i] += teeth.band * std::sin(u * 0.5f * kTurn) * (kind < 0.4f ? 0.55f : 0.7f);
            }
            const auto &from = vowels[static_cast<std::size_t>(dice.unit() * 5.99f)];
            const auto &to = vowels[static_cast<std::size_t>(dice.unit() * 5.99f)];
            std::array<Filter, 3> mouth;
            const std::size_t c = frames(t + hiss * 0.7f), d = frames(t + hiss * 0.7f + voiced);
            for (std::size_t i = c; i < d && i < out.size(); ++i) {
                const float u = static_cast<float>(i - c) / static_cast<float>(d - c);
                if ((i - c) % 32 == 0)
                    for (std::size_t k = 0; k < 3; ++k) mouth[k].tune(from[k] + (to[k] - from[k]) * smooth(u * 1.4f - 0.2f), 7.0f);
                const float n = dice.white();
                float y = 0;
                for (std::size_t k = 0; k < 3; ++k) {
                    mouth[k].step(n);
                    y += mouth[k].peak * (k == 0 ? 0.8f : 1.1f);
                }
                out[i] += y * std::pow(std::sin(u * 0.5f * kTurn), 0.7f) * 1.5f;
            }
            t += hiss * 0.7f + voiced + dice.range(0.0f, 0.05f);
        }
        t += dice.range(0.12f, 0.4f);
    }
    scaleTo(out, 0.8f);
    fadeEnds(out, 0.01f, 0.1f);
    return out;
}

Samples hearth(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds + 1.0f), 0.0f);
    Filter roar, body, hiss;
    hiss.tune(5200, 0.7f);
    Wander slow(seed + 1, 1.3f), quick(seed + 2, 8.0f), lick(seed + 3, 23.0f);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float s = slow.step(), q = quick.step(), l = lick.step();
        if (i % 32 == 0) {
            roar.tune(130 + 60 * s, 0.8f);
            body.tune(420 + 170 * q, 0.9f);
        }
        const float n = dice.white();
        roar.step(n);
        body.step(n);
        hiss.step(n);
        out[i] = roar.low * (1.8f + 0.8f * s) + body.band * (0.42f + 0.3f * q + 0.18f * l) + hiss.band * (0.03f + 0.02f * q);
    }
    scaleTo(out, 0.55f);
    double t = 0;
    while (t < static_cast<double>(seconds)) {
        t += static_cast<double>(-0.075f * std::log(std::max(dice.unit(), 0.004f)));
        const std::size_t at = frames(t);
        const float size = std::pow(dice.unit(), 3.0f);
        Filter snap;
        snap.tune(dice.range(900, 5200), dice.range(0.9f, 2.6f));
        const float decay = 0.0006f + 0.0045f * size;
        const std::size_t many = frames(decay * 8.0f);
        for (std::size_t i = 0; i < many && at + i < out.size(); ++i) {
            snap.step(dice.white());
            out[at + i] += snap.band * std::exp(-static_cast<float>(i) * kStep / decay) * (0.12f + 1.1f * size);
        }
    }
    scaleTo(out, 0.8f);
    return seamless(out, 0.9f);
}

Samples torch(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds + 1.0f), 0.0f);
    Filter roar, rush, tear;
    Wander slow(seed + 1, 2.2f), quick(seed + 2, 13.0f), flap(seed + 3, 31.0f);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float s = slow.step(), q = quick.step(), f = flap.step();
        if (i % 32 == 0) {
            roar.tune(170 + 60 * s, 0.9f);
            rush.tune(620 + 240 * q, 0.8f);
            tear.tune(2300 + 600 * s, 0.7f);
        }
        const float n = dice.white();
        roar.step(n);
        rush.step(n);
        tear.step(n);
        out[i] = roar.low * (1.5f + 0.7f * f + 0.4f * q) + rush.band * (0.7f + 0.35f * f) + tear.band * (0.22f + 0.12f * q);
    }
    scaleTo(out, 0.85f);
    return seamless(out, 0.9f);
}

Samples ignite(std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(1.9), 0.0f);
    Filter puff, rush, sparks;
    sparks.tune(4600, 0.8f);
    Wander flap(seed + 1, 17.0f);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kStep;
        const float shape = smooth(t / 0.05f) * std::exp(-t / 0.36f);
        if (i % 32 == 0) {
            puff.tune(90 + 260 * std::exp(-t / 0.16f), 1.0f);
            rush.tune(380 + 1900 * std::exp(-t / 0.2f), 0.8f);
        }
        const float n = dice.white();
        puff.step(n);
        rush.step(n);
        sparks.step(n);
        out[i] = (puff.low * 2.6f + rush.band * 0.9f * (1.0f + 0.5f * flap.step()) + sparks.band * 0.12f) * shape;
    }
    ring(out, frames(0.012), 46.0f, 0.75f, 0.17f, 0.0f, 1.0f, 0.05f);
    for (int k = 0; k < 34; ++k) {
        const std::size_t at = frames(0.05f + 0.9f * std::pow(dice.unit(), 1.8f));
        ring(out, at, dice.range(1400, 6200), dice.range(0.03f, 0.16f), 0.0016f, dice.unit() * kTurn);
    }
    for (float &x : out) x = saturate(x, 1.1f);
    scaleTo(out, 0.92f);
    fadeEnds(out, 0.002f, 0.5f);
    return out;
}

Samples gust(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds), 0.0f);
    Filter low, high, whistle;
    Wander turn(seed + 1, 6.0f);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(out.size());
        const float shape = std::pow(std::sin(std::pow(u, 0.62f) * 0.5f * kTurn), 1.7f);
        const float w = turn.step();
        if (i % 32 == 0) {
            low.tune(140 + 420 * shape, 0.9f);
            high.tune(500 + 2600 * shape + 260 * w, 1.0f);
            whistle.tune(760 + 700 * shape + 120 * w, 14.0f);
        }
        const float n = dice.white();
        low.step(n);
        high.step(n);
        whistle.step(n);
        out[i] = (low.low * 1.6f + high.band * 0.8f + whistle.peak * 0.7f) * shape;
    }
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.02f, 0.1f);
    return out;
}

Samples chain(std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(2.4), 0.0f);
    float t = 0.02f;
    while (t < 1.7f) {
        const std::size_t at = frames(t);
        const float strength = dice.range(0.25f, 1.0f) * std::exp(-t / 1.1f);
        for (int k = 0; k < 9; ++k) ring(out, at, dice.range(520, 5200), strength * dice.range(0.05f, 0.24f), dice.range(0.02f, 0.13f), dice.unit() * kTurn);
        t += dice.range(0.03f, 0.21f);
    }
    Saw groan;
    Filter iron, iron2;
    iron.tune(390, 9.0f);
    iron2.tune(870, 11.0f);
    Wander stick(seed + 4, 7.0f);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(out.size());
        const float x = groan.step(34.0f + 16.0f * stick.step() + 18.0f * u);
        iron.step(x);
        iron2.step(x);
        out[i] += (iron.peak + iron2.peak * 0.7f) * 0.32f * std::pow(std::sin(u * 0.5f * kTurn), 1.4f);
    }
    scaleTo(out, 0.85f);
    fadeEnds(out, 0.004f, 0.4f);
    return out;
}

Samples release(std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(2.2), 0.0f);
    for (int k = 0; k < 30; ++k) ring(out, 0, dice.range(180, 5200), dice.range(0.06f, 0.3f), dice.range(0.03f, 0.5f), dice.unit() * kTurn);
    const std::size_t latch = frames(0.085);
    for (int k = 0; k < 26; ++k) ring(out, latch, dice.range(120, 3200), dice.range(0.06f, 0.26f), dice.range(0.05f, 0.42f), dice.unit() * kTurn);
    ring(out, latch, 58.0f, 1.0f, 0.22f, 0.0f, 0.7f, 0.03f);
    scaleTo(out, 0.9f);
    fadeEnds(out, 0.0005f, 0.5f);
    return out;
}

Samples rainfall(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds + 1.0f), 0.0f);
    Filter wash, floor;
    wash.tune(5200, 0.55f);
    floor.tune(700, 0.6f);
    Wander sway(seed + 1, 0.7f);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float n = dice.white();
        wash.step(n);
        floor.step(n);
        out[i] = (wash.band * 0.1f + wash.high * 0.035f + floor.band * 0.04f) * (1.0f + 0.2f * sway.step());
    }
    const int drops = static_cast<int>(420.0f * (seconds + 1.0f));
    for (int k = 0; k < drops; ++k) {
        const std::size_t at = frames(dice.unit() * (seconds + 0.95f));
        const float size = std::pow(dice.unit(), 2.5f);
        const float f = 1100.0f + 13500.0f * std::pow(dice.unit(), 1.7f);
        ring(out, at, f, 0.02f + 0.3f * size, (7.0f + 9.0f * size) / f, 0.0f, -0.05f, 0.01f);
        if (at < out.size()) out[at] += dice.white() * 0.18f * size;
    }
    scaleTo(out, 0.8f);
    return seamless(out, 0.9f);
}

Samples moan(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(frames(seconds + 2.0f), 0.0f);
    std::array<Filter, 4> holes;
    Filter air;
    Wander slow(seed + 1, 0.16f), gusts(seed + 2, 0.45f), wobble(seed + 3, 2.2f);
    constexpr std::array<float, 4> places{73.4f, 110.0f, 164.8f, 293.7f}, gains{1.0f, 0.75f, 0.5f, 0.24f};
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float s = slow.step(), g = gusts.step(), w = wobble.step();
        if (i % 48 == 0) {
            for (std::size_t k = 0; k < holes.size(); ++k) holes[k].tune(places[k] * (1.0f + 0.03f * s + 0.012f * w), 16.0f);
            air.tune(420 + 260 * g, 0.7f);
        }
        const float n = dice.white();
        air.step(n);
        float y = air.band * 0.12f;
        for (std::size_t k = 0; k < holes.size(); ++k) {
            holes[k].step(n);
            y += holes[k].peak * gains[k] * (k < 2 ? 1.0f : std::max(0.0f, 0.4f + 0.8f * g));
        }
        out[i] = y * (0.62f + 0.38f * g) * (0.8f + 0.2f * s);
    }
    scaleTo(out, 0.85f);
    return seamless(out, 1.8f);
}

}
