#include "sound.hpp"

#include "audio/music.hpp"
#include "audio/sounds.hpp"
#include "audio/thunder.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace tidewick {

namespace {

constexpr float kTau = 6.2831853f;

struct Noise {
    std::uint32_t state;
    explicit Noise(std::uint32_t seed) : state(seed * 747796405u + 2891336453u) {}
    float unit() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(state >> 8) / 16777216.0f;
    }
    float white() { return unit() * 2 - 1; }
    float range(float a, float b) { return a + (b - a) * unit(); }
};

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void band(float rate, float f, float q) {
        float w = kTau * std::clamp(f, 20.0f, rate * 0.45f) / rate, alpha = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + alpha;
        b0 = alpha / a0;
        b1 = 0;
        b2 = -alpha / a0;
        a1 = -2 * c / a0;
        a2 = (1 - alpha) / a0;
    }
    void low(float rate, float f, float q = 0.707f) {
        float w = kTau * std::clamp(f, 20.0f, rate * 0.45f) / rate, alpha = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + alpha;
        b0 = (1 - c) / 2 / a0;
        b1 = (1 - c) / a0;
        b2 = (1 - c) / 2 / a0;
        a1 = -2 * c / a0;
        a2 = (1 - alpha) / a0;
    }
    void high(float rate, float f, float q = 0.707f) {
        float w = kTau * std::clamp(f, 20.0f, rate * 0.45f) / rate, alpha = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + alpha;
        b0 = (1 + c) / 2 / a0;
        b1 = -(1 + c) / a0;
        b2 = (1 + c) / 2 / a0;
        a1 = -2 * c / a0;
        a2 = (1 - alpha) / a0;
    }
    float run(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

struct Buffer {
    int rate;
    Samples out;
    Buffer(int r, float seconds) : rate(r), out(std::size_t(std::max(1.0f, seconds * float(r))), 0.0f) {}
    std::size_t at(float t) const { return std::size_t(std::max(0.0f, t) * float(rate)); }
    float fs() const { return float(rate); }

    void noise(float start, float length, float lowCut, float highCut, float gain, float attack, Noise &n, float curve = 2) {
        Biquad hp, lp;
        hp.high(fs(), lowCut);
        lp.low(fs(), highCut);
        std::size_t s = at(start), count = at(length);
        for (std::size_t i = 0; i < count && s + i < out.size(); ++i) {
            float u = float(i) / float(std::max<std::size_t>(count, 1));
            float e = std::min(1.0f, u / std::max(attack, 1e-4f)) * std::pow(1 - u, curve);
            out[s + i] += lp.run(hp.run(n.white())) * e * gain;
        }
    }
    void band(float start, float length, float centre, float q, float gain, float attack, Noise &n, float sweep = 1) {
        Biquad bp;
        std::size_t s = at(start), count = at(length);
        for (std::size_t i = 0; i < count && s + i < out.size(); ++i) {
            float u = float(i) / float(std::max<std::size_t>(count, 1));
            if (i % 32 == 0) bp.band(fs(), centre * std::pow(sweep, u), q);
            float e = std::min(1.0f, u / std::max(attack, 1e-4f)) * (1 - u) * (1 - u);
            out[s + i] += bp.run(n.white()) * e * gain;
        }
    }
    void mode(float start, float f, float decay, float gain, float bend = 0) {
        std::size_t s = at(start), count = at(decay * 7);
        float phase = 0;
        for (std::size_t i = 0; i < count && s + i < out.size(); ++i) {
            float t = float(i) / fs();
            phase += kTau * f * (1 + bend * t) / fs();
            out[s + i] += std::sin(phase) * std::exp(-t / decay) * std::min(1.0f, t * 3000) * gain;
        }
    }
    void bubble(float start, float f, float decay, float gain) { mode(start, f, decay, gain, 4.0f); }
    void thump(float start, float f, float decay, float gain) {
        std::size_t s = at(start), count = at(decay * 6);
        float phase = 0;
        for (std::size_t i = 0; i < count && s + i < out.size(); ++i) {
            float t = float(i) / fs();
            phase += kTau * f * (1 + 0.8f * std::exp(-t / 0.01f)) / fs();
            out[s + i] += std::sin(phase) * std::exp(-t / decay) * std::min(1.0f, t * 1500) * gain;
        }
    }
    void pluck(float start, float f, float decay, float gain, Noise &n) {
        int period = std::max(2, int(fs() / f));
        std::vector<float> line(static_cast<std::size_t>(period));
        for (float &v : line) v = n.white();
        std::size_t s = at(start), count = at(decay * 5);
        float loss = std::exp(-1.0f / (decay * f));
        for (std::size_t i = 0; i < count && s + i < out.size(); ++i) {
            std::size_t k = i % std::size_t(period), j = (i + 1) % std::size_t(period);
            float v = (line[k] + line[j]) * 0.5f * loss;
            line[k] = v;
            out[s + i] += v * gain;
        }
    }
    Samples done(float peak = 0.8f) {
        float most = 0;
        for (float v : out) most = std::max(most, std::fabs(v));
        if (most > 0)
            for (float &v : out) v *= peak / most;
        std::size_t fadeCount = std::min<std::size_t>(out.size(), std::size_t(rate / 200));
        for (std::size_t i = 0; i < fadeCount; ++i) out[out.size() - 1 - i] *= float(i) / float(fadeCount);
        return out;
    }
};

void splashes(Buffer &b, float start, float length, int count, float lowF, float highF, float gain, Noise &n) {
    for (int i = 0; i < count; ++i) {
        float t = start + std::pow(n.unit(), 1.6f) * length;
        b.bubble(t, n.range(lowF, highF), n.range(0.002f, 0.009f), gain * n.range(0.3f, 1.0f) * (1 - (t - start) / (length + 0.01f)));
    }
}

float smoothstepLike(float u) { return u < 0.85f ? 1.0f : std::max(0.0f, 1 - (u - 0.85f) / 0.15f); }

Samples step(int rate, int surface, bool heavy, std::uint32_t seed) {
    Noise n(seed);
    Buffer b(rate, heavy ? 0.7f : 0.45f);
    float k = heavy ? 1.6f : 1.0f;
    float heel = 0.004f, toe = heel + n.range(0.07f, 0.11f) * (heavy ? 0.6f : 1.0f);
    switch (surface) {
    case 0:
        b.noise(heel, 0.012f, 1800, 7000, 0.6f * k, 0.05f, n);
        b.thump(heel, n.range(90, 130), 0.018f * k, 0.7f * k);
        b.mode(heel, n.range(1500, 2300), 0.004f, 0.25f);
        splashes(b, heel + 0.005f, 0.09f * k, int(18 * k), 900, 3800, 0.22f, n);
        b.noise(heel + 0.01f, 0.12f * k, 2500, 9000, 0.18f * k, 0.1f, n, 3);
        b.noise(toe, 0.008f, 2000, 7000, 0.35f, 0.05f, n);
        splashes(b, toe, 0.06f, 9, 1200, 4200, 0.15f, n);
        break;
    case 1:
        b.noise(heel, 0.006f, 1500, 6000, 0.5f * k, 0.05f, n);
        b.thump(heel, n.range(70, 95), 0.03f * k, 0.9f * k);
        b.mode(heel, n.range(150, 210), 0.045f * k, 0.55f);
        b.mode(heel, n.range(390, 480), 0.025f, 0.3f);
        b.mode(heel, n.range(820, 1000), 0.012f, 0.18f);
        b.noise(toe, 0.005f, 1800, 6000, 0.3f, 0.05f, n);
        b.mode(toe, n.range(180, 240), 0.03f, 0.3f);
        if (n.unit() < 0.25f) b.band(toe + 0.02f, 0.18f, n.range(500, 800), 6, 0.12f, 0.3f, n, 0.8f);
        break;
    case 2: {
        b.noise(heel, 0.004f, 2500, 12000, 0.7f * k, 0.05f, n);
        b.thump(heel, n.range(60, 80), 0.02f * k, 0.6f * k);
        float f0 = n.range(220, 320);
        const float ratios[] = {1.0f, 1.59f, 2.14f, 2.65f, 3.16f, 3.73f, 4.6f};
        for (int m = 0; m < 7; ++m) b.mode(heel, f0 * ratios[m] * n.range(0.98f, 1.02f), (0.12f + 0.25f * n.unit()) * k / (1 + float(m) * 0.3f), 0.28f / (1 + float(m) * 0.4f));
        for (int r = 0; r < 4; ++r) b.mode(heel + 0.01f + float(r) * n.range(0.008f, 0.02f), n.range(1800, 3500), 0.01f, 0.08f);
        b.noise(toe, 0.003f, 2500, 10000, 0.35f, 0.05f, n);
        b.mode(toe, f0 * 1.3f, 0.08f, 0.15f);
        break;
    }
    case 3:
        b.noise(heel, 0.005f, 3000, 10000, 0.7f * k, 0.05f, n);
        b.mode(heel, n.range(1400, 2100), 0.008f, 0.35f);
        b.mode(heel, n.range(2600, 3400), 0.005f, 0.2f);
        b.thump(heel, n.range(100, 140), 0.012f * k, 0.5f * k);
        splashes(b, heel, 0.05f, 6, 1500, 4000, 0.1f, n);
        b.noise(toe, 0.004f, 3000, 9000, 0.35f, 0.05f, n);
        b.mode(toe, n.range(1600, 2400), 0.006f, 0.2f);
        break;
    default:
        b.thump(heel, n.range(70, 100), 0.025f * k, 0.8f * k);
        for (int g = 0; g < int(40 * k); ++g) b.mode(heel + std::pow(n.unit(), 1.5f) * 0.09f, n.range(2500, 7500), n.range(0.0004f, 0.0012f), n.range(0.05f, 0.3f));
        b.noise(heel, 0.08f, 1500, 6000, 0.25f * k, 0.15f, n);
        for (int g = 0; g < 20; ++g) b.mode(toe + std::pow(n.unit(), 1.5f) * 0.06f, n.range(2500, 7500), n.range(0.0004f, 0.0012f), n.range(0.05f, 0.2f));
        break;
    }
    return b.done(heavy ? 0.85f : 0.7f);
}

Samples build(const std::string &name, int rate, std::uint32_t seed) {
    Noise n(seed);
    if (name.rfind("step.", 0) == 0 || name.rfind("land.", 0) == 0) {
        bool heavy = name[0] == 'l';
        std::string kind = name.substr(5);
        int surface = kind == "cobble" ? 0 : kind == "wood" ? 1 : kind == "metal" ? 2 : kind == "slate" ? 3 : 4;
        return step(rate, surface, heavy, seed);
    }
    if (name == "jump") {
        Buffer b(rate, 0.35f);
        b.band(0, 0.22f, n.range(700, 1100), 0.8f, 0.6f, 0.4f, n, 1.6f);
        b.band(0.02f, 0.16f, n.range(400, 600), 3, 0.25f, 0.3f, n, 0.8f);
        b.noise(0, 0.03f, 800, 5000, 0.3f, 0.1f, n);
        return b.done(0.55f);
    }
    if (name == "flap") {
        Buffer b(rate, 0.5f);
        int snaps = 3 + int(n.unit() * 3);
        float t = 0.01f;
        for (int i = 0; i < snaps; ++i) {
            b.noise(t, n.range(0.02f, 0.05f), 300, 3500, n.range(0.5f, 1.0f), 0.08f, n, 3);
            b.thump(t, n.range(80, 140), 0.01f, 0.3f);
            t += n.range(0.05f, 0.11f);
        }
        b.band(0, 0.45f, 600, 0.6f, 0.3f, 0.5f, n, 1.3f);
        return b.done(0.6f);
    }
    if (name == "throw") {
        Buffer b(rate, 0.5f);
        std::size_t count = b.at(0.42f);
        Biquad bp;
        for (std::size_t i = 0; i < count; ++i) {
            float t = float(i) / b.fs(), u = t / 0.42f;
            if (i % 32 == 0) bp.band(b.fs(), 500 + 1800 * u, 2.0f);
            float whirl = 0.55f + 0.45f * std::sin(kTau * (10 + 18 * u) * t);
            b.out[i] += bp.run(n.white()) * whirl * std::sin(u * 3.14159f) * 0.8f;
        }
        b.noise(0.0f, 0.03f, 500, 3000, 0.3f, 0.1f, n);
        return b.done(0.6f);
    }
    if (name == "catch") {
        Buffer b(rate, 1.0f);
        float f0 = n.range(620, 820);
        const float ratios[] = {1.0f, 2.32f, 4.25f, 6.63f};
        for (int m = 0; m < 4; ++m) b.mode(0.002f, f0 * ratios[m], 0.18f / (1 + float(m) * 0.6f), 0.4f / (1 + float(m) * 0.5f));
        b.noise(0, 0.006f, 2000, 11000, 0.6f, 0.05f, n);
        b.pluck(0.01f, n.range(85, 120), 0.18f, 0.6f, n);
        return b.done(0.7f);
    }
    if (name == "creak") return numen::audio::creak(rate, seed);
    if (name == "splash") {
        Buffer b(rate, 1.4f);
        std::size_t count = b.at(0.9f);
        Biquad lp;
        for (std::size_t i = 0; i < count; ++i) {
            float t = float(i) / b.fs();
            if (i % 32 == 0) lp.low(b.fs(), 7000 * std::exp(-t * 3) + 300);
            b.out[i] += lp.run(n.white()) * std::exp(-t * 4.5f) * std::min(1.0f, t * 200) * 0.9f;
        }
        b.thump(0, 55, 0.08f, 0.9f);
        splashes(b, 0.02f, 1.1f, 90, 250, 1600, 0.35f, n);
        splashes(b, 0.15f, 0.8f, 60, 1200, 4000, 0.18f, n);
        return b.done(0.85f);
    }
    if (name == "puddle") {
        Buffer b(rate, 0.4f);
        b.noise(0, 0.08f, 600, 6000, 0.5f, 0.05f, n, 3);
        splashes(b, 0.0f, 0.25f, 25, 700, 3500, 0.3f, n);
        return b.done(0.6f);
    }
    if (name == "vial") {
        Buffer b(rate, 0.9f);
        float f0 = n.range(2300, 2900);
        const float ratios[] = {1.0f, 1.62f, 2.71f, 3.9f};
        for (int hit = 0; hit < 2; ++hit) {
            float t = float(hit) * n.range(0.05f, 0.09f);
            for (int m = 0; m < 4; ++m) b.mode(t, f0 * ratios[m] * (hit ? 1.03f : 1.0f), 0.22f / (1 + float(m) * 0.8f), (hit ? 0.25f : 0.45f) / (1 + float(m)));
            b.noise(t, 0.003f, 4000, 14000, 0.3f, 0.05f, n);
        }
        splashes(b, 0.02f, 0.2f, 6, 1500, 3000, 0.08f, n);
        return b.done(0.55f);
    }
    if (name == "kindle") {
        Buffer b(rate, 1.6f);
        b.thump(0.0f, 60, 0.06f, 0.6f);
        b.noise(0.0f, 0.05f, 200, 2500, 0.5f, 0.05f, n);
        std::size_t s = b.at(0.02f), count = b.at(0.45f);
        Biquad lp;
        lp.low(b.fs(), 600, 0.9f);
        for (std::size_t i = 0; i < count && s + i < b.out.size(); ++i) {
            float u = float(i) / float(count);
            b.out[s + i] += lp.run(n.white()) * std::sin(u * 3.14159f) * 0.9f;
        }
        b.noise(0.2f, 1.3f, 3500, 12000, 0.12f, 0.3f, n, 1.5f);
        b.mode(0.05f, n.range(3000, 3600), 0.15f, 0.08f);
        return b.done(0.65f);
    }
    if (name == "beacon") {
        Buffer b(rate, 3.0f);
        std::size_t count = b.at(2.8f);
        Biquad lp, bp;
        for (std::size_t i = 0; i < count; ++i) {
            float t = float(i) / b.fs(), u = t / 2.8f;
            if (i % 64 == 0) {
                lp.low(b.fs(), 300 + 900 * std::sin(u * 3.14159f), 0.8f);
                bp.band(b.fs(), 1800, 1.5f);
            }
            float env = std::min(1.0f, t * 3) * std::pow(1 - u, 1.5f);
            float crackle = n.unit() > 0.997f ? n.white() * 4 : 0;
            b.out[i] += (lp.run(n.white()) * 1.2f + bp.run(crackle) * 0.5f) * env;
        }
        b.thump(0, 45, 0.25f, 0.8f);
        return b.done(0.85f);
    }
    if (name == "crab.click") {
        Buffer b(rate, 0.4f);
        int clicks = 3 + int(n.unit() * 4);
        float t = 0;
        for (int i = 0; i < clicks; ++i) {
            b.noise(t, 0.003f, 2000, 9000, n.range(0.4f, 1.0f), 0.02f, n);
            b.mode(t, n.range(1800, 3200), 0.006f, 0.3f);
            t += n.range(0.025f, 0.06f);
        }
        return b.done(0.6f);
    }
    if (name == "crack") {
        Buffer b(rate, 0.6f);
        b.thump(0, n.range(70, 110), 0.05f, 0.9f);
        for (int g = 0; g < 50; ++g) b.mode(std::pow(n.unit(), 2.0f) * 0.12f, n.range(1200, 6000), n.range(0.0008f, 0.003f), n.range(0.1f, 0.5f));
        b.noise(0, 0.1f, 400, 5000, 0.5f, 0.02f, n);
        return b.done(0.8f);
    }
    if (name == "leap") {
        Buffer b(rate, 0.8f);
        b.noise(0, 0.25f, 400, 5000, 0.6f, 0.05f, n, 3);
        splashes(b, 0.0f, 0.5f, 40, 400, 2500, 0.3f, n);
        b.band(0.05f, 0.3f, 900, 2, 0.3f, 0.3f, n, 0.6f);
        return b.done(0.7f);
    }
    if (name == "hiss") {
        Buffer b(rate, 1.0f);
        b.noise(0, 0.9f, 2500, 12000, 0.7f, 0.08f, n, 1.2f);
        b.band(0, 0.9f, n.range(3500, 5000), 2, 0.4f, 0.1f, n, 0.85f);
        return b.done(0.55f);
    }
    if (name == "clank") {
        Buffer b(rate, 1.0f);
        b.thump(0, n.range(48, 62), 0.07f, 1.0f);
        float f0 = n.range(260, 340);
        const float ratios[] = {1.0f, 1.48f, 2.31f, 3.02f, 4.1f};
        for (int m = 0; m < 5; ++m) b.mode(0.002f, f0 * ratios[m], 0.15f / (1 + float(m) * 0.5f), 0.35f / (1 + float(m) * 0.4f));
        b.noise(0, 0.01f, 1500, 9000, 0.5f, 0.05f, n);
        b.noise(0.05f, 0.4f, 3000, 11000, 0.12f, 0.2f, n);
        return b.done(0.8f);
    }
    if (name == "flutter") {
        Buffer b(rate, 0.6f);
        std::size_t count = b.at(0.55f);
        Biquad bp;
        bp.band(b.fs(), n.range(500, 900), 0.9f);
        float rateHz = n.range(18, 26);
        for (std::size_t i = 0; i < count; ++i) {
            float t = float(i) / b.fs(), u = t / 0.55f;
            float beat = std::pow(std::max(0.0f, std::sin(kTau * rateHz * t)), 3.0f);
            b.out[i] += bp.run(n.white()) * beat * std::sin(u * 3.14159f);
        }
        return b.done(0.5f);
    }
    if (name == "hurt") {
        Buffer b(rate, 0.6f);
        b.thump(0, 70, 0.06f, 0.9f);
        b.noise(0, 0.12f, 300, 3000, 0.5f, 0.05f, n);
        b.band(0.02f, 0.25f, n.range(450, 600), 5, 0.35f, 0.15f, n, 0.75f);
        return b.done(0.75f);
    }
    if (name == "stomp") {
        Buffer b(rate, 0.5f);
        b.thump(0, n.range(80, 110), 0.04f, 1.0f);
        b.noise(0, 0.03f, 800, 6000, 0.6f, 0.05f, n);
        for (int g = 0; g < 25; ++g) b.mode(std::pow(n.unit(), 2.0f) * 0.06f, n.range(1500, 5000), 0.0015f, n.range(0.1f, 0.3f));
        return b.done(0.8f);
    }
    if (name == "roar") {
        Buffer b(rate, 2.6f);
        std::size_t count = b.at(2.4f);
        float phase[3] = {0, 0, 0};
        Biquad lp, screech;
        for (std::size_t i = 0; i < count; ++i) {
            float t = float(i) / b.fs(), u = t / 2.4f;
            if (i % 64 == 0) {
                lp.low(b.fs(), 400 + 300 * std::sin(u * 3.14f), 1.2f);
                screech.band(b.fs(), 900 + 700 * std::sin(u * 7.0f), 8);
            }
            float f = 46 * (1 - 0.25f * u);
            float saw = 0;
            for (int k = 0; k < 3; ++k) {
                phase[k] += f * (1 + 0.013f * float(k)) / b.fs();
                saw += (phase[k] - std::floor(phase[k])) * 2 - 1;
            }
            float env = std::min(1.0f, t * 4) * std::pow(1 - u, 1.2f);
            b.out[i] += (std::tanh(lp.run(saw) * 2.5f) * 0.8f + screech.run(n.white()) * 0.35f) * env;
        }
        return b.done(0.85f);
    }
    if (name == "slam") {
        Buffer b(rate, 2.0f);
        b.thump(0, 34, 0.35f, 1.0f);
        b.thump(0, 70, 0.12f, 0.6f);
        b.noise(0, 0.3f, 100, 3000, 0.8f, 0.01f, n, 2.5f);
        for (int g = 0; g < 40; ++g) b.mode(0.05f + std::pow(n.unit(), 1.5f) * 0.9f, n.range(800, 4000), n.range(0.002f, 0.01f), n.range(0.05f, 0.25f));
        splashes(b, 0.05f, 1.2f, 60, 200, 1200, 0.2f, n);
        return b.done(0.9f);
    }
    if (name == "blast") {
        Buffer b(rate, 1.8f);
        b.noise(0, 1.6f, 1200, 12000, 0.9f, 0.03f, n, 1.4f);
        b.band(0, 1.6f, 2500, 1.2f, 0.5f, 0.05f, n, 0.6f);
        b.thump(0, 50, 0.1f, 0.5f);
        return b.done(0.8f);
    }
    if (name == "ring") {
        Buffer b(rate, 3.0f);
        float f0 = n.range(110, 140);
        const float ratios[] = {1.0f, 2.76f, 5.4f, 8.93f, 1.5f};
        for (int m = 0; m < 5; ++m) b.mode(0.002f, f0 * ratios[m], 0.9f / (1 + float(m) * 0.7f), 0.45f / (1 + float(m) * 0.5f));
        b.noise(0, 0.01f, 1000, 8000, 0.6f, 0.05f, n);
        b.noise(0.0f, 0.8f, 3000, 12000, 0.15f, 0.05f, n);
        return b.done(0.85f);
    }
    if (name == "sink") {
        Samples r = numen::audio::rumble(rate, 3.5f, seed);
        Samples bub = numen::audio::bubbling(rate, 3.5f, seed + 1);
        Samples m = numen::audio::mixed(r, bub, 0.8f, 0.6f);
        std::size_t total = m.size();
        for (std::size_t i = 0; i < total; ++i) m[i] *= std::min(1.0f, float(i) / float(rate) * 4) * (1 - float(i) / float(total));
        return numen::audio::normalised(m, 0.85f);
    }
    if (name == "thunder.near" || name == "thunder.far") {
        numen::audio::ThunderRecipe recipe;
        recipe.seed = seed;
        bool near = name == "thunder.near";
        recipe.distance = near ? n.range(350, 900) : n.range(2200, 5000);
        recipe.length = near ? n.range(1500, 3000) : n.range(3000, 6000);
        recipe.height = n.range(1200, 2400);
        recipe.crackle = near ? 1.2f : 0.5f;
        recipe.rumble = near ? 1.0f : 1.3f;
        Samples s = numen::audio::thunder(recipe, rate);
        return numen::audio::normalised(s, near ? 0.95f : 0.8f);
    }
    if (name == "gull") return numen::audio::gull(rate, seed);
    if (name == "bell") {
        Buffer b(rate, 5.0f);
        float f0 = n.range(200, 250);
        const float ratios[] = {0.5f, 1.0f, 1.19f, 1.56f, 2.0f, 2.51f, 3.01f};
        const float decays[] = {2.2f, 1.6f, 1.2f, 0.9f, 0.7f, 0.5f, 0.35f};
        for (int m = 0; m < 7; ++m) b.mode(0.002f, f0 * ratios[m], decays[m], 0.4f / (1 + float(m) * 0.3f));
        b.noise(0, 0.006f, 1500, 9000, 0.4f, 0.05f, n);
        return b.done(0.7f);
    }
    if (name == "foghorn") {
        Buffer b(rate, 4.0f);
        std::size_t count = b.at(3.4f);
        float phase = 0;
        Biquad lp;
        lp.low(b.fs(), 900, 1.4f);
        float f = n.range(98, 112);
        for (std::size_t i = 0; i < count; ++i) {
            float t = float(i) / b.fs(), u = t / 3.4f;
            float bend = u > 0.85f ? 1 - (u - 0.85f) * 1.6f : 1.0f;
            phase += f * bend / b.fs();
            float reed = 0;
            for (int h = 1; h <= 9; ++h) reed += std::sin(kTau * phase * float(h)) / float(h) * (h % 2 ? 1.0f : 0.6f);
            float env = std::min(1.0f, t * 2.5f) * smoothstepLike(u);
            b.out[i] += lp.run(reed) * env;
        }
        return b.done(0.7f);
    }
    if (name == "chain") {
        Buffer b(rate, 0.8f);
        for (int g = 0; g < 14; ++g) {
            float t = std::pow(n.unit(), 1.3f) * 0.6f;
            float f0 = n.range(1800, 3200);
            b.mode(t, f0, n.range(0.01f, 0.04f), n.range(0.2f, 0.5f));
            b.mode(t, f0 * 2.7f, 0.008f, 0.15f);
            b.noise(t, 0.003f, 3000, 12000, 0.2f, 0.05f, n);
        }
        return b.done(0.55f);
    }
    if (name == "drip") {
        Buffer b(rate, 0.3f);
        b.bubble(0.0f, n.range(900, 1800), n.range(0.01f, 0.03f), 0.8f);
        return b.done(0.5f);
    }
    if (name == "menu") {
        Buffer b(rate, 0.2f);
        b.noise(0, 0.004f, 2000, 9000, 0.5f, 0.05f, n);
        b.mode(0, n.range(900, 1100), 0.02f, 0.4f);
        return b.done(0.45f);
    }
    if (name == "select") {
        Buffer b(rate, 1.2f);
        b.mode(0.0f, 784, 0.4f, 0.35f);
        b.mode(0.0f, 784 * 2.76f, 0.15f, 0.12f);
        b.mode(0.09f, 1175, 0.5f, 0.3f);
        b.mode(0.09f, 1175 * 2.76f, 0.15f, 0.1f);
        return b.done(0.5f);
    }
    if (name == "extra") {
        Buffer b(rate, 1.6f);
        const float notes[] = {659, 880, 1109, 1319};
        for (int i = 0; i < 4; ++i) {
            b.mode(float(i) * 0.1f, notes[i], 0.5f, 0.3f);
            b.mode(float(i) * 0.1f, notes[i] * 2.76f, 0.15f, 0.08f);
        }
        return b.done(0.55f);
    }
    Buffer b(rate, 0.1f);
    b.mode(0, 440, 0.02f, 0.2f);
    return b.done(0.2f);
}

}

Names effectNames() {
    return {"step.cobble", "step.wood", "step.metal", "step.slate", "step.rock", "land.cobble", "land.wood", "land.metal", "land.slate", "land.rock",
            "jump", "flap", "throw", "catch", "creak", "splash", "puddle", "vial", "kindle", "beacon", "crab.click", "crack", "leap", "hiss",
            "clank", "flutter", "hurt", "stomp", "roar", "slam", "blast", "ring", "sink", "thunder.near", "thunder.far", "gull", "bell",
            "foghorn", "chain", "drip", "menu", "select", "extra"};
}

int effectVariants(const std::string &name) {
    if (name.rfind("step.", 0) == 0) return 12;
    if (name.rfind("land.", 0) == 0) return 6;
    if (name.rfind("thunder.", 0) == 0) return 3;
    if (name == "roar" || name == "slam" || name == "sink" || name == "beacon" || name == "foghorn" || name == "bell" || name == "ring") return 2;
    if (name == "menu" || name == "select" || name == "extra" || name == "blast") return 2;
    return 6;
}

Samples effect(const std::string &name, int rate, std::uint32_t seed) { return build(name, std::max(rate, 8000), seed); }

namespace {

using numen::audio::Instrument;
using numen::audio::Note;
using numen::audio::Song;
using numen::audio::Track;

struct Plan {
    float tempo;
    int root;
    bool minor;
    int bars;
    std::vector<int> chords;
    Instrument lead;
    Instrument accompany;
    bool drums;
    bool waltz;
    float energy;
    std::uint32_t seed;
};

Plan planOf(int piece) {
    switch (piece) {
    case 0: return {84, 62, true, 16, {0, 5, 3, 4, 0, 5, 6, 4}, Instrument::Organ, Instrument::Pluck, false, true, 0.35f, 11};
    case 1: return {96, 62, true, 16, {0, 0, 5, 4, 0, 3, 4, 0}, Instrument::Organ, Instrument::Pluck, true, false, 0.55f, 21};
    case 2: return {108, 64, true, 16, {0, 5, 2, 6, 0, 5, 3, 4}, Instrument::Pluck, Instrument::Pad, true, false, 0.6f, 31};
    case 3: return {90, 57, true, 16, {0, 0, 1, 0, 5, 4, 1, 0}, Instrument::Bell, Instrument::Pad, true, false, 0.5f, 41};
    case 4: return {120, 55, true, 16, {0, 6, 5, 4, 0, 6, 3, 4}, Instrument::Lead, Instrument::Pluck, true, false, 0.75f, 51};
    case 5: return {138, 60, true, 16, {0, 0, 6, 6, 5, 5, 4, 4}, Instrument::Lead, Instrument::Organ, true, false, 0.95f, 61};
    default: return {76, 62, false, 16, {0, 4, 5, 3, 0, 3, 4, 0}, Instrument::Organ, Instrument::Bell, false, true, 0.3f, 71};
    }
}

std::vector<int> scaleOf(int root, bool minor) {
    static const int dorian[] = {0, 2, 3, 5, 7, 9, 10};
    static const int major[] = {0, 2, 4, 5, 7, 9, 11};
    std::vector<int> s;
    for (int i = 0; i < 7; ++i) s.push_back(root + (minor ? dorian[i] : major[i]));
    return s;
}

int degree(const std::vector<int> &s, int d) {
    int octave = d >= 0 ? d / 7 : (d - 6) / 7;
    int k = d - octave * 7;
    return s[std::size_t(k)] + 12 * octave;
}

Song compose(int piece) {
    Plan plan = planOf(piece);
    Noise dice(plan.seed);
    Song song;
    song.tempo = plan.tempo;
    int perBar = plan.waltz ? 3 : 4;
    song.beats = plan.bars * perBar;
    std::vector<int> s = scaleOf(plan.root, plan.minor);
    Track pad{Instrument::Pad, 0.18f, {}};
    Track bass{Instrument::Bass, 0.32f + 0.1f * plan.energy, {}};
    Track arp{plan.accompany, 0.2f, {}};
    Track lead{plan.lead, 0.26f, {}};
    Track kick{Instrument::Kick, 0.34f, {}}, snare{Instrument::Snare, 0.2f, {}}, hat{Instrument::Hat, 0.1f, {}}, drum{Instrument::Drum, 0.26f, {}};
    std::vector<int> motif;
    for (int i = 0; i < perBar * 2; ++i) motif.push_back(int(dice.unit() * 5) - 1);
    for (int bar = 0; bar < plan.bars; ++bar) {
        int chord = plan.chords[std::size_t(bar % int(plan.chords.size()))];
        float at = float(bar * perBar);
        int r = degree(s, chord), third = degree(s, chord + 2), fifth = degree(s, chord + 4);
        for (int note : {r, third, fifth}) pad.notes.push_back({at, float(perBar), note - 12, 0.5f});
        if (plan.waltz) {
            bass.notes.push_back({at, 1, r - 24, 0.8f});
            bass.notes.push_back({at + 1, 1, fifth - 24, 0.5f});
            bass.notes.push_back({at + 2, 1, fifth - 24, 0.5f});
        } else {
            for (int b = 0; b < perBar; ++b) {
                bool push = plan.energy > 0.7f;
                bass.notes.push_back({at + float(b), push ? 0.5f : 0.9f, (b == 2 ? fifth : r) - 24, b == 0 ? 0.85f : 0.6f});
                if (push) bass.notes.push_back({at + float(b) + 0.5f, 0.45f, r - 24, 0.5f});
            }
        }
        int arpNotes[] = {r, fifth, third + 12, fifth, r + 12, fifth};
        int steps = perBar * 2;
        for (int k = 0; k < steps; ++k) arp.notes.push_back({at + float(k) * 0.5f, 0.5f, arpNotes[k % 6], 0.45f + 0.15f * float(k % 2 == 0)});
        bool answer = (bar / 2) % 2 == 1;
        int base = chord + 7;
        float t = 0;
        int k = 0;
        while (t < float(perBar) - 0.01f) {
            float len = (k % 3 == 2) ? 1.0f : 0.5f;
            if (plan.waltz) len = (k % 2 == 0) ? 1.0f : 0.5f;
            if (t + len > float(perBar)) len = float(perBar) - t;
            int step = motif[std::size_t(k % int(motif.size()))] + (answer ? 2 : 0);
            int pitch = degree(s, base + step);
            bool rest = (bar % 4 == 3 && t > 1.5f) || (dice.unit() < 0.12f);
            if (!rest) lead.notes.push_back({at + t, len * 0.95f, pitch, 0.55f + 0.2f * float(t == 0)});
            t += len;
            ++k;
        }
        if (bar % 4 == 3) lead.notes.push_back({at + float(perBar) - 1.5f, 1.4f, degree(s, chord + 7), 0.6f});
        if (plan.drums) {
            for (int b = 0; b < perBar; ++b) {
                float beat = at + float(b);
                if (plan.energy > 0.7f) {
                    if (b % 2 == 0) kick.notes.push_back({beat, 1, 36, 0.9f});
                    if (b % 2 == 1) snare.notes.push_back({beat, 1, 38, 0.8f});
                    hat.notes.push_back({beat, 0.5f, 42, 0.5f});
                    hat.notes.push_back({beat + 0.5f, 0.5f, 42, 0.35f});
                } else {
                    drum.notes.push_back({beat, 1, 45, b == 0 ? 0.8f : 0.45f});
                    if (b == 3) drum.notes.push_back({beat + 0.5f, 0.5f, 45, 0.35f});
                    if (plan.energy > 0.5f && b % 2 == 1) hat.notes.push_back({beat + 0.5f, 0.5f, 42, 0.3f});
                }
            }
        }
    }
    song.tracks = {pad, bass, arp, lead};
    if (plan.drums) {
        if (!kick.notes.empty()) song.tracks.push_back(kick);
        if (!snare.notes.empty()) song.tracks.push_back(snare);
        if (!hat.notes.empty()) song.tracks.push_back(hat);
        if (!drum.notes.empty()) song.tracks.push_back(drum);
    }
    return song;
}

}

int musicPieces() { return 7; }

Samples music(int piece, int rate) {
    Song song = compose(std::clamp(piece, 0, 6));
    return numen::audio::render(song, std::max(rate, 8000));
}

Names bedNames() { return {"rain", "downpour", "wind", "gale", "sea", "surf", "gutter", "machines"}; }

Samples bed(const std::string &name, int rate, std::uint32_t seed) {
    if (name == "rain") return numen::audio::rain(rate, 12, 0.65f, seed);
    if (name == "downpour") return numen::audio::rain(rate, 12, 1.0f, seed);
    if (name == "wind") return numen::audio::wind(rate, 14, 0.45f, seed);
    if (name == "gale") return numen::audio::wind(rate, 14, 1.0f, seed);
    if (name == "sea") return numen::audio::lapping(rate, 12, seed);
    if (name == "surf") return numen::audio::surf(rate, 16, seed);
    if (name == "gutter") return numen::audio::stream(rate, 10, seed);
    return numen::audio::hum(rate, 10, 52, seed);
}

}
