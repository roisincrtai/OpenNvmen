#include "voices.hpp"

#include <algorithm>
#include <cmath>

namespace jurassic {

namespace {

using nvmen::audio::Samples;

constexpr float kTurn = 6.2831853f;

struct Dice {
    std::uint32_t state;
    explicit Dice(std::uint32_t seed) : state(seed * 2654435761u + 12345u) {}
    float unit() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state >> 8) / 16777216.0f;
    }
    float white() { return unit() * 2 - 1; }
    float range(float a, float b) { return a + (b - a) * unit(); }
};

struct Resonator {
    float low = 0, band = 0;
    float step(float x, float f, float width, float fs) {
        const float g = 2 * std::sin(3.14159265f * std::min(f, fs * 0.16f) / fs), damp = width / f;
        low += g * band;
        const float high = x - low - damp * band;
        band += g * high;
        return band * damp;
    }
};

struct Lowpass {
    float y = 0;
    float step(float x, float f, float fs) { return y += (1 - std::exp(-kTurn * f / fs)) * (x - y); }
};

struct Drift {
    float value = 0, goal = 0, left = 0;
    float step(Dice &dice, float seconds, float fs) {
        if (left <= 0) {
            goal = dice.white();
            left = seconds * fs * dice.range(0.5f, 1.5f);
        }
        --left;
        return value += (goal - value) * (4 / (seconds * fs));
    }
};

float bump(float t, float rise, float hold, float fall) {
    if (t < 0) return 0;
    if (t < rise) return 0.5f - 0.5f * std::cos(3.14159265f * t / rise);
    if (t < rise + hold) return 1;
    const float u = (t - rise - hold) / fall;
    return u < 1 ? 0.5f + 0.5f * std::cos(3.14159265f * u) : 0;
}

float pulse(float phase, float open) {
    const float p = phase - std::floor(phase);
    return p < open ? 0.5f - 0.5f * std::cos(kTurn * p / open) - 0.5f * open : (p < open + 0.08f ? -(p - open) / 0.08f : -1 + (p - open - 0.08f) / (0.92f - open)) * 0.6f;
}

Samples settled(Samples s, float peak) {
    float top = 1e-6f, mean = 0;
    for (float v : s) mean += v;
    mean /= static_cast<float>(std::max<std::size_t>(s.size(), 1));
    for (float &v : s) {
        v -= mean;
        top = std::max(top, std::fabs(v));
    }
    for (float &v : s) v *= peak / top;
    const std::size_t edge = std::min<std::size_t>(s.size() / 2, 96);
    for (std::size_t i = 0; i < edge; ++i) {
        const float g = static_cast<float>(i) / static_cast<float>(edge);
        s[i] *= g;
        s[s.size() - 1 - i] *= g;
    }
    return s;
}

}

Samples boom(int rate, float size, std::uint32_t seed) {
    Dice dice(seed);
    const auto fs = static_cast<float>(rate);
    const float seconds = dice.range(4.2f, 5.6f), base = 43 / std::pow(size, 0.8f) * dice.range(0.94f, 1.06f);
    Samples out(static_cast<std::size_t>(seconds * fs));
    Resonator chest, throat, nose;
    Lowpass breath, close;
    Drift shake, swell;
    float phase = 0, beat = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) / fs, u = t / seconds;
        const float f = base * (1 + 0.32f * std::sin(3.14159265f * std::pow(u, 0.7f)) + 0.02f * shake.step(dice, 0.12f, fs));
        phase += f / fs;
        beat += f * 0.503f / fs;
        const float level = bump(t, 0.7f, seconds - 2.4f, 1.7f) * (1 + 0.25f * swell.step(dice, 0.35f, fs));
        const float source = pulse(phase, 0.55f) + 0.35f * pulse(beat, 0.6f) + 0.10f * dice.white();
        const float body = 1.6f * chest.step(source, 88 / size, 30, fs) + 1.2f * throat.step(source, 210 / size + 60 * std::sin(3.14159265f * u), 70, fs) + 0.35f * nose.step(source, 520, 160, fs);
        out[i] = level * (close.step(body, 900, fs) + 0.05f * breath.step(dice.white(), 420, fs));
    }
    return settled(out, 0.86f);
}

Samples roar(int rate, std::uint32_t seed) {
    Dice dice(seed);
    const auto fs = static_cast<float>(rate);
    const float seconds = dice.range(3.3f, 3.9f), base = dice.range(74, 84);
    Samples out(static_cast<std::size_t>(seconds * fs));
    Resonator a, b, c, d, deep;
    Drift jitter, rasp, wander;
    Lowpass air, tame;
    float phase = 0, sub = 0, flutter = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) / fs, u = t / seconds, open = std::pow(std::max(std::sin(3.14159265f * std::min(u * 1.12f, 1.0f)), 0.0f), 0.6f);
        const float strain = bump(t, 0.35f, 1.3f, 1.4f);
        const float f = base * (0.72f + 0.75f * strain) * (1 + 0.09f * jitter.step(dice, 0.02f, fs) + 0.05f * wander.step(dice, 0.2f, fs));
        phase += f / fs;
        sub += f * 0.5f / fs;
        flutter += (24 + 9 * wander.value) / fs;
        const float torn = 0.62f + 0.38f * std::sin(kTurn * flutter + 2.2f * rasp.step(dice, 0.05f, fs));
        const float noise = dice.white(), source = (pulse(phase, 0.38f) + 0.85f * pulse(sub, 0.45f) + strain * 0.7f * noise * std::fabs(pulse(phase, 0.38f))) * torn;
        const float voice = 1.2f * a.step(source, 230 + 330 * open, 110, fs) + 1.0f * b.step(source, 760 + 480 * open, 190, fs) + 0.55f * c.step(source, 1750 + 500 * open, 380, fs) + 0.28f * d.step(source + 0.5f * noise * strain, 3100, 800, fs) + 1.1f * deep.step(source, 74, 40, fs);
        out[i] = bump(t, 0.16f, seconds - 1.5f, 1.3f) * (std::tanh(2.6f * voice) + 0.16f * air.step(noise, 1500, fs) * open);
        out[i] = tame.step(out[i], 6500, fs);
    }
    return settled(out, 0.92f);
}

Samples growl(int rate, std::uint32_t seed) {
    Dice dice(seed);
    const auto fs = static_cast<float>(rate);
    const float seconds = dice.range(2.2f, 3.0f), base = dice.range(27, 33);
    Samples out(static_cast<std::size_t>(seconds * fs));
    Resonator a, b, c;
    Drift jitter, swell;
    Lowpass air;
    float phase = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) / fs, u = t / seconds;
        phase += base * (1 + 0.28f * std::sin(3.14159265f * u) + 0.16f * jitter.step(dice, 0.03f, fs)) / fs;
        const float knock = pulse(phase, 0.22f), noise = dice.white(), source = knock * (1 + 0.5f * noise);
        const float voice = 1.4f * a.step(source, 150, 55, fs) + b.step(source, 390 + 90 * std::sin(3.14159265f * u), 130, fs) + 0.35f * c.step(source, 1150, 320, fs);
        out[i] = bump(t, 0.4f, seconds - 1.5f, 1.0f) * (1 + 0.3f * swell.step(dice, 0.15f, fs)) * (std::tanh(1.7f * voice) + 0.07f * air.step(noise, 900, fs));
    }
    return settled(out, 0.85f);
}

Samples honk(int rate, std::uint32_t seed) {
    Dice dice(seed);
    const auto fs = static_cast<float>(rate);
    const int calls = 1 + static_cast<int>(dice.unit() * 2.9f);
    const float gap = dice.range(0.24f, 0.32f), base = dice.range(255, 340);
    Samples out(static_cast<std::size_t>((gap * static_cast<float>(calls) + 0.35f) * fs), 0.0f);
    for (int k = 0; k < calls; ++k) {
        Resonator a, b, c;
        const float length = dice.range(0.17f, 0.27f), lift = dice.range(0.2f, 0.45f);
        const auto at = static_cast<std::size_t>(gap * static_cast<float>(k) * fs);
        float phase = 0;
        for (std::size_t i = 0; i < static_cast<std::size_t>(length * 1.4f * fs) && at + i < out.size(); ++i) {
            const float t = static_cast<float>(i) / fs, u = std::min(t / length, 1.0f);
            phase += base * (1 + lift * std::sin(3.14159265f * std::pow(u, 0.6f))) * (1 + 0.025f * dice.white()) / fs;
            const float source = pulse(phase, 0.3f) * (1 + 0.25f * dice.white());
            out[at + i] += bump(t, 0.025f, length * 0.5f, length * 0.75f) * (a.step(source, 620, 130, fs) + 0.8f * b.step(source, 1350, 240, fs) + 0.35f * c.step(source, 2700, 500, fs));
        }
    }
    return settled(out, 0.8f);
}

Samples grunt(int rate, std::uint32_t seed) {
    Dice dice(seed);
    const auto fs = static_cast<float>(rate);
    const float seconds = dice.range(1.0f, 1.5f), base = dice.range(56, 68);
    Samples out(static_cast<std::size_t>(seconds * fs));
    Resonator a, b, nose;
    Drift jitter;
    float phase = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) / fs, u = t / seconds;
        phase += base * (1.25f - 0.45f * u + 0.06f * jitter.step(dice, 0.03f, fs)) / fs;
        const float noise = dice.white(), source = pulse(phase, 0.42f);
        const float snort = bump(t - seconds * 0.45f, 0.05f, 0.1f, 0.35f) * nose.step(noise, 1100, 700, fs) * 1.3f;
        out[i] = bump(t, 0.06f, seconds * 0.35f, seconds * 0.45f) * std::tanh(1.8f * (1.3f * a.step(source, 175, 60, fs) + b.step(source, 460, 150, fs))) + 0.5f * snort;
    }
    return settled(out, 0.82f);
}

Samples tread(int rate, float tonnes, std::uint32_t seed) {
    Dice dice(seed);
    const auto fs = static_cast<float>(rate);
    const float heavy = std::clamp(std::log10(std::max(tonnes, 0.05f) / 0.05f) / 2.9f, 0.0f, 1.0f), seconds = 0.35f + 0.95f * heavy;
    Samples out(static_cast<std::size_t>(seconds * fs));
    Lowpass soil, under, leaf;
    float phase = 0, crackle = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) / fs;
        phase += (30 + 60 * (1 - heavy) + (45 + 30 * (1 - heavy)) * std::exp(-t * 16)) / fs;
        const float noise = dice.white(), tau = 0.05f + 0.16f * heavy;
        if (dice.unit() < 700 / fs * std::exp(-t * 5)) crackle = dice.white();
        crackle *= 0.86f;
        const float press = std::exp(-t / tau) * std::min(t * 220, 1.0f);
        out[i] = (0.35f + 0.85f * heavy) * std::sin(kTurn * phase) * press + (0.9f * soil.step(noise, 190 + 260 * (1 - heavy), fs) * 3) * press + 0.5f * under.step(noise, 60, fs) * 6 * heavy * std::exp(-t / (tau * 2)) +
                 (0.16f + 0.16f * (1 - heavy)) * (noise - leaf.step(noise, 2400, fs)) * bump(t, 0.03f, 0.05f, 0.22f) * 0.5f + 0.12f * crackle;
    }
    return settled(out, 0.86f);
}

Samples katydids(int rate, float seconds, std::uint32_t seed) {
    Dice dice(seed);
    const auto fs = static_cast<float>(rate);
    const auto count = static_cast<std::size_t>(seconds * fs);
    std::vector<float> ring(count, 0.0f);
    for (int singer = 0; singer < 9; ++singer) {
        const float f = 6400 * dice.range(0.9f, 1.09f), level = 0.05f + 0.5f * std::pow(dice.unit(), 2.5f), every = dice.range(0.7f, 1.7f);
        const int beats = 2 + static_cast<int>(dice.unit() * 3);
        float phase = dice.unit();
        for (float at = dice.range(0, every); at < seconds; at += every * dice.range(0.9f, 1.12f)) {
            for (int k = 0; k < beats; ++k) {
                const auto start = static_cast<std::size_t>((at + 0.055f * static_cast<float>(k)) * fs);
                for (std::size_t i = 0; i < static_cast<std::size_t>(0.024f * fs); ++i) {
                    const float t = static_cast<float>(i) / fs;
                    phase += f / fs;
                    ring[(start + i) % count] += level * std::sin(kTurn * (phase - std::floor(phase))) * bump(t, 0.007f, 0.003f, 0.013f);
                }
            }
        }
    }
    float top = 1e-6f;
    for (float v : ring) top = std::max(top, std::fabs(v));
    for (float &v : ring) v *= 0.6f / top;
    return ring;
}

}
