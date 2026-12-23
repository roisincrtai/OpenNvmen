#include "audio/sounds.hpp"

#include <algorithm>
#include <cmath>

namespace numen::audio {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

class Random {
public:
    explicit Random(std::uint32_t seed) : state_(seed * 2654435761u + 0x9e3779b9u) {
        if (state_ == 0) state_ = 1;
        for (int i = 0; i < 4; ++i) next();
    }
    std::uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.0f; }
    float range(float a, float b) { return a + (b - a) * unit(); }
    float white() { return unit() * 2 - 1; }
    float gap(float rate) { return -std::log(std::max(1e-6f, 1 - unit())) / std::max(rate, 1e-3f); }

private:
    std::uint32_t state_;
};

class Filter {
public:
    void set(float rate, float cutoff, float q) {
        float f = std::clamp(cutoff, 10.0f, rate * 0.45f);
        float g = std::tan(kPi * f / rate);
        k_ = 1 / std::max(q, 0.05f);
        a1_ = 1 / (1 + g * (g + k_));
        a2_ = g * a1_;
        a3_ = g * a2_;
    }
    void run(float x) {
        float v3 = x - s2_;
        float v1 = a1_ * s1_ + a2_ * v3;
        float v2 = s2_ + a2_ * s1_ + a3_ * v3;
        s1_ = 2 * v1 - s1_;
        s2_ = 2 * v2 - s2_;
        low_ = v2;
        band_ = v1;
        high_ = x - k_ * v1 - v2;
    }
    float low(float x) {
        run(x);
        return low_;
    }
    float band(float x) {
        run(x);
        return band_;
    }
    float high(float x) {
        run(x);
        return high_;
    }

private:
    float k_ = 1, a1_ = 0, a2_ = 0, a3_ = 0, s1_ = 0, s2_ = 0, low_ = 0, band_ = 0, high_ = 0;
};

class Wander {
public:
    Wander(Random &random, float rate, float period) : random_(random), step_(1 / std::max(period * rate, 1.0f)) {
        value_ = target_ = random_.unit();
        smooth_ = 1 - std::exp(-4 * step_);
    }
    float next() {
        clock_ += step_;
        if (clock_ >= 1) {
            clock_ -= 1;
            target_ = random_.unit();
        }
        value_ += smooth_ * (target_ - value_);
        return value_;
    }

private:
    Random &random_;
    float step_;
    float clock_ = 0, value_ = 0, target_ = 0, smooth_ = 0;
};

class Brown {
public:
    float next(Random &random) {
        value_ = 0.996f * value_ + 0.06f * random.white();
        return value_;
    }

private:
    float value_ = 0;
};

class Pink {
public:
    float next(Random &random) {
        float w = random.white();
        b0_ = 0.99765f * b0_ + w * 0.0990460f;
        b1_ = 0.96300f * b1_ + w * 0.2965164f;
        b2_ = 0.57000f * b2_ + w * 1.0526913f;
        return (b0_ + b1_ + b2_ + w * 0.1848f) * 0.25f;
    }

private:
    float b0_ = 0, b1_ = 0, b2_ = 0;
};

std::size_t frames(int rate, float seconds) { return static_cast<std::size_t>(std::max(0.0f, seconds) * static_cast<float>(std::max(rate, 1)) + 0.5f); }

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

void add(Samples &into, const Samples &from, std::size_t at, float gain) {
    for (std::size_t i = 0; i < from.size() && at + i < into.size(); ++i) into[at + i] += from[i] * gain;
}

void bubble(Samples &out, int rate, std::size_t at, float from, float to, float length, float gain) {
    float fs = static_cast<float>(rate);
    std::size_t count = frames(rate, length * 3);
    float phase = 0;
    for (std::size_t i = 0; i < count && at + i < out.size(); ++i) {
        float t = static_cast<float>(i) / fs;
        float u = std::min(t / length, 1.0f);
        phase += kTwoPi * from * std::pow(to / from, u) / fs;
        out[at + i] += std::sin(phase) * std::min(1.0f, t * 800) * std::exp(-t / (length * 0.45f)) * gain;
    }
}

Samples finish(int rate, float seconds, float overlap, const Samples &raw, float peak) {
    return normalised(seamless(raw, rate, std::min(overlap, seconds * 0.4f)), peak);
}

}

Samples seamless(const Samples &samples, int sampleRate, float overlap) {
    std::size_t n = samples.size();
    std::size_t o = std::min(frames(sampleRate, overlap), n / 2);
    if (o == 0) return samples;
    Samples out(samples.begin(), samples.begin() + static_cast<std::ptrdiff_t>(n - o));
    for (std::size_t i = 0; i < o; ++i) {
        float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(o);
        out[i] = samples[i] * std::sin(t * kPi * 0.5f) + samples[n - o + i] * std::cos(t * kPi * 0.5f);
    }
    return out;
}

Samples normalised(const Samples &samples, float peak) {
    float most = 0;
    for (float s : samples) most = std::max(most, std::fabs(s));
    Samples out = samples;
    if (most <= 1e-9f) return out;
    float k = peak / most;
    for (float &s : out) s *= k;
    return out;
}

Samples mixed(const Samples &a, const Samples &b, float gainA, float gainB) {
    Samples out(std::max(a.size(), b.size()), 0.0f);
    for (std::size_t i = 0; i < a.size(); ++i) out[i] += a[i] * gainA;
    for (std::size_t i = 0; i < b.size(); ++i) out[i] += b[i] * gainB;
    return out;
}

Samples surf(int rate, float seconds, std::uint32_t seed) {
    const float overlap = 1.5f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    struct Wave {
        float start, length, strength;
    };
    std::vector<Wave> waves;
    for (float t = random.range(0, 1.5f); t < seconds + overlap;) {
        Wave w{t, random.range(4.0f, 6.5f), random.range(0.55f, 1.0f)};
        waves.push_back(w);
        t += w.length * 0.55f + random.range(1.2f, 3.2f);
    }
    Samples out(n);
    Filter crash, foam, body;
    Brown brown;
    body.set(fs, 260, 0.7f);
    foam.set(fs, 3200, 0.7f);
    float gain = 0;
    for (std::size_t i = 0; i < n; ++i) {
        float t = static_cast<float>(i) / fs;
        if (i % 32 == 0) {
            gain = 0;
            float bright = 0;
            for (const Wave &w : waves) {
                float u = t - w.start;
                if (u < 0 || u > w.length + 4) continue;
                float e = smooth(0, 1.1f, u) * std::exp(-std::max(0.0f, u - 1.1f) / 1.7f) * w.strength;
                gain += e;
                bright = std::max(bright, e * std::exp(-std::max(0.0f, u - 0.9f) / 1.2f));
            }
            crash.set(fs, 280 + 3000 * bright, 0.6f);
        }
        float wash = crash.low(random.white()) * gain;
        float fizz = foam.high(random.white()) * gain * gain * 0.12f;
        out[i] = wash * 0.8f + fizz + body.low(brown.next(random)) * 1.8f;
    }
    return finish(rate, seconds, overlap, out, 0.7f);
}

Samples wind(int rate, float seconds, float strength, std::uint32_t seed) {
    const float overlap = 1.5f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Wander centre(random, fs, 2.2f), gusts(random, fs, 3.4f), tone(random, fs, 5.0f);
    Pink pink;
    Filter band, whistle;
    Samples out(n);
    for (std::size_t i = 0; i < n; ++i) {
        float c = centre.next(), g = gusts.next(), h = tone.next();
        if (i % 32 == 0) {
            band.set(fs, 260 + 700 * c * (0.5f + 0.5f * g), 0.8f);
            whistle.set(fs, 700 + 1100 * h + 400 * g, 14);
        }
        float p = pink.next(random);
        float s = band.band(p) * (0.3f + 0.7f * g * g);
        float w = whistle.band(p) * g * g * g * 0.9f * strength;
        out[i] = s * (0.6f + 0.4f * strength) + w;
    }
    return finish(rate, seconds, overlap, out, 0.65f);
}

Samples lapping(int rate, float seconds, std::uint32_t seed) {
    const float overlap = 1.0f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(n);
    Filter wash;
    wash.set(fs, 320, 0.7f);
    Brown brown;
    Wander swell(random, fs, 3.0f);
    for (std::size_t i = 0; i < n; ++i) out[i] = wash.low(brown.next(random)) * (0.4f + 0.8f * swell.next()) * 1.2f;
    for (float t = random.gap(3.2f); t < seconds + overlap; t += random.gap(3.2f)) {
        float f = random.range(340, 1150);
        bubble(out, rate, frames(rate, t), f, f * random.range(1.3f, 1.9f), random.range(0.04f, 0.14f), random.range(0.05f, 0.2f));
    }
    return finish(rate, seconds, overlap, out, 0.55f);
}

Samples rumble(int rate, float seconds, std::uint32_t seed) {
    const float overlap = 1.5f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(n);
    Filter low, boom;
    low.set(fs, 85, 0.7f);
    boom.set(fs, 180, 0.7f);
    Brown brown;
    Wander level(random, fs, 4.0f);
    for (std::size_t i = 0; i < n; ++i) {
        float t = static_cast<float>(i) / fs;
        float sub = std::sin(kTwoPi * 31 * t) * (0.5f + 0.5f * std::sin(kTwoPi * 0.13f * t));
        out[i] = low.low(brown.next(random)) * 6 * (0.5f + 0.5f * level.next()) + sub * 0.12f;
    }
    for (float t = random.range(1, 4); t < seconds + overlap; t += random.range(5, 10)) {
        std::size_t at = frames(rate, t), length = frames(rate, 2.4f);
        float phase = 0;
        for (std::size_t i = 0; i < length && at + i < n; ++i) {
            float u = static_cast<float>(i) / fs;
            phase += kTwoPi * (24 + 22 * std::exp(-u * 1.6f)) / fs;
            float e = std::min(1.0f, u * 30) * std::exp(-u / 0.9f);
            out[at + i] += (std::sin(phase) * 0.6f + boom.low(random.white()) * 0.8f) * e;
        }
    }
    return finish(rate, seconds, overlap, out, 0.75f);
}

Samples bubbling(int rate, float seconds, std::uint32_t seed) {
    const float overlap = 1.0f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(n);
    Filter hiss, under;
    hiss.set(fs, 900, 0.7f);
    under.set(fs, 140, 0.7f);
    Brown brown;
    for (std::size_t i = 0; i < n; ++i) out[i] = hiss.low(random.white()) * 0.05f + under.low(brown.next(random)) * 1.4f;
    for (float t = random.gap(5); t < seconds + overlap; t += random.gap(5)) {
        float f = random.range(85, 260), length = random.range(0.06f, 0.22f), gain = random.range(0.15f, 0.45f);
        std::size_t at = frames(rate, t);
        bubble(out, rate, at, f, f * 1.8f, length, gain);
        bubble(out, rate, at, f * 2.7f, f * 4.2f, length * 0.6f, gain * 0.25f);
    }
    return finish(rate, seconds, overlap, out, 0.6f);
}

Samples crackle(int rate, float seconds, std::uint32_t seed) {
    const float overlap = 0.8f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(n);
    Filter roar, snap;
    roar.set(fs, 480, 0.7f);
    snap.set(fs, 1800, 0.8f);
    Brown brown;
    Wander level(random, fs, 1.2f);
    for (std::size_t i = 0; i < n; ++i) out[i] = roar.low(brown.next(random)) * 2.2f * (0.6f + 0.4f * level.next());
    for (float t = random.gap(14); t < seconds + overlap; t += random.gap(14)) {
        bool pop = random.unit() < 0.2f;
        std::size_t at = frames(rate, t), length = std::max<std::size_t>(1, frames(rate, pop ? 0.012f : random.range(0.001f, 0.004f)));
        float gain = random.unit() * random.unit() * (pop ? 0.9f : 0.6f);
        for (std::size_t i = 0; i < length && at + i < n; ++i) {
            float e = 1 - static_cast<float>(i) / static_cast<float>(length);
            out[at + i] += snap.high(random.white()) * gain * e * e;
        }
    }
    return finish(rate, seconds, overlap, out, 0.6f);
}

Samples drone(int rate, float seconds, float base, std::uint32_t seed) {
    const float overlap = 2.0f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    const float ratios[] = {1, 1.5f, 2, 3, 4.01f, 6};
    const float amps[] = {0.5f, 0.24f, 0.3f, 0.14f, 0.08f, 0.05f};
    float rates[6], offsets[6];
    for (int k = 0; k < 6; ++k) {
        rates[k] = random.range(0.03f, 0.12f);
        offsets[k] = random.range(0, kTwoPi);
    }
    Samples out(n);
    Filter breath;
    Wander centre(random, fs, 6);
    for (std::size_t i = 0; i < n; ++i) {
        float t = static_cast<float>(i) / fs, v = 0;
        for (int k = 0; k < 6; ++k) {
            float f = base * ratios[k], beat = 0.12f * static_cast<float>(k + 1);
            float a = amps[k] * (0.55f + 0.45f * std::sin(kTwoPi * rates[k] * t + offsets[k]));
            v += a * (std::sin(kTwoPi * (f - beat) * t) + std::sin(kTwoPi * (f + beat) * t + offsets[k])) * 0.5f;
        }
        float c = centre.next();
        if (i % 64 == 0) breath.set(fs, 180 + 520 * c, 2.2f);
        out[i] = v + breath.band(random.white()) * 0.09f;
    }
    return finish(rate, seconds, overlap, out, 0.6f);
}

Samples hum(int rate, float seconds, float base, std::uint32_t seed) {
    const float overlap = 1.0f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(n);
    Filter tone;
    tone.set(fs, 1300, 0.7f);
    for (std::size_t i = 0; i < n; ++i) {
        float t = static_cast<float>(i) / fs, v = 0;
        for (int k = 1; k <= 10; ++k) v += std::sin(kTwoPi * base * static_cast<float>(k) * 1.0007f * t) / static_cast<float>(k);
        v += 0.35f * std::sin(kTwoPi * base * 1.498f * t) + 0.1f * std::sin(kTwoPi * base * 2.996f * t);
        out[i] = tone.low(v) * 0.5f;
    }
    const float partials[] = {1, 2.76f, 5.4f, 8.93f};
    for (float t = random.range(0.2f, 0.8f); t < seconds + overlap; t += random.range(1.1f, 1.7f)) {
        float f = random.range(280, 680), gain = random.range(0.12f, 0.3f);
        std::size_t at = frames(rate, t), length = frames(rate, 0.6f);
        for (std::size_t i = 0; i < length && at + i < n; ++i) {
            float u = static_cast<float>(i) / fs, v = 0;
            for (int k = 0; k < 4; ++k) v += std::sin(kTwoPi * f * partials[k] * u) * std::exp(-u * (1 + 0.5f * static_cast<float>(k)) / 0.22f);
            out[at + i] += v * gain * 0.4f;
        }
    }
    for (float t = random.range(1, 3); t < seconds + overlap; t += random.range(4, 6.5f)) {
        std::size_t at = frames(rate, t), length = frames(rate, 1.2f);
        float phase = 0;
        for (std::size_t i = 0; i < length && at + i < n; ++i) {
            float u = static_cast<float>(i) / static_cast<float>(length);
            phase += kTwoPi * (900 + 500 * std::sin(kPi * u)) / fs;
            out[at + i] += std::sin(phase) * std::sin(kPi * u) * 0.05f;
        }
    }
    return finish(rate, seconds, overlap, out, 0.6f);
}

Samples birds(int rate, float seconds, std::uint32_t seed) {
    const float overlap = 0.5f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(n);
    Filter leaves;
    leaves.set(fs, 2400, 0.7f);
    Wander rustle(random, fs, 1.6f);
    for (std::size_t i = 0; i < n; ++i) out[i] = leaves.high(random.white()) * 0.02f * rustle.next();
    std::uint32_t call = seed * 31 + 7;
    for (float t = random.range(0.2f, 1.2f); t < seconds - 1; t += random.range(1.4f, 3.8f)) add(out, chirp(rate, call++), frames(rate, t), random.range(0.25f, 0.7f));
    return finish(rate, seconds, overlap, out, 0.5f);
}

Samples engine(int rate, float seconds, float pitch, std::uint32_t seed) {
    const float overlap = 0.3f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    float weights[24];
    for (int k = 1; k <= 24; ++k) {
        float h = pitch * static_cast<float>(k);
        weights[k - 1] = (std::exp(-std::pow((h - 700) / 500, 2.0f)) + 0.6f * std::exp(-std::pow((h - 1800) / 700, 2.0f)) + 0.3f / static_cast<float>(k)) /
                         static_cast<float>(k);
    }
    Samples out(n);
    Filter exhaust;
    exhaust.set(fs, 1200, 0.9f);
    float phase = 0;
    for (std::size_t i = 0; i < n; ++i) {
        phase += pitch * (1 + 0.01f * random.white()) / fs;
        if (phase >= 1) phase -= 1;
        float v = 0;
        for (int k = 1; k <= 24; ++k) v += std::sin(kTwoPi * phase * static_cast<float>(k)) * weights[k - 1];
        float firing = std::pow(0.5f + 0.5f * std::cos(kTwoPi * phase), 6.0f);
        out[i] = v * 0.6f + exhaust.band(random.white()) * firing * 0.5f;
    }
    return finish(rate, seconds, overlap, out, 0.6f);
}

Samples stream(int rate, float seconds, std::uint32_t seed) {
    const float overlap = 1.0f;
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(n);
    Filter rush;
    Wander level(random, fs, 1.5f);
    rush.set(fs, 1500, 0.7f);
    for (std::size_t i = 0; i < n; ++i) out[i] = rush.band(random.white()) * 0.18f * (0.6f + 0.4f * level.next());
    for (float t = random.gap(28); t < seconds + overlap; t += random.gap(28)) {
        float f = random.range(600, 2600);
        bubble(out, rate, frames(rate, t), f, f * random.range(1.2f, 1.7f), random.range(0.015f, 0.05f), random.range(0.03f, 0.12f));
    }
    return finish(rate, seconds, overlap, out, 0.55f);
}

Samples gull(int rate, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    int cries = 2 + static_cast<int>(random.unit() * 2);
    Samples out;
    for (int c = 0; c < cries; ++c) {
        float length = random.range(0.3f, 0.45f), start = random.range(1100, 1350);
        std::size_t count = frames(rate, length);
        float phase = 0;
        for (std::size_t i = 0; i < count; ++i) {
            float u = static_cast<float>(i) / static_cast<float>(count), t = static_cast<float>(i) / fs;
            float f0 = start * (1 + 0.12f * std::sin(kPi * std::min(u * 3, 1.0f))) * (1 - 0.35f * u) * (1 + 0.015f * std::sin(kTwoPi * 27 * t));
            phase += kTwoPi * f0 / fs;
            float v = 0;
            for (int k = 1; k <= 6; ++k) {
                float h = f0 * static_cast<float>(k);
                v += std::sin(phase * static_cast<float>(k)) * (std::exp(-std::pow((h - 2600) / 1300, 2.0f)) + 0.3f / static_cast<float>(k));
            }
            out.push_back(v * smooth(0, 0.08f, u) * (1 - smooth(0.7f, 1, u)));
        }
        out.insert(out.end(), frames(rate, random.range(0.1f, 0.2f)), 0.0f);
    }
    return normalised(out, 0.8f);
}

Samples chirp(int rate, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    int notes = 3 + static_cast<int>(random.unit() * 6);
    float base = random.range(2500, 4800);
    Samples out;
    for (int k = 0; k < notes; ++k) {
        float length = random.range(0.03f, 0.11f), f = base * random.range(0.85f, 1.2f), sweep = random.range(-0.4f, 0.4f);
        std::size_t count = frames(rate, length);
        float phase = 0;
        for (std::size_t i = 0; i < count; ++i) {
            float u = static_cast<float>(i) / static_cast<float>(count);
            phase += kTwoPi * f * (1 + sweep * u) / fs;
            float e = std::sin(kPi * u);
            out.push_back((std::sin(phase) + 0.15f * std::sin(2 * phase)) * e * e);
        }
        out.insert(out.end(), frames(rate, random.range(0.03f, 0.08f)), 0.0f);
    }
    return normalised(out, 0.7f);
}

Samples zap(int rate, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    float top = random.range(1800, 2600), bottom = random.range(150, 260);
    std::size_t count = frames(rate, 0.38f);
    Samples out(count);
    Filter grit;
    grit.set(fs, 3000, 0.7f);
    float phase = 0;
    for (std::size_t i = 0; i < count; ++i) {
        float t = static_cast<float>(i) / fs;
        phase += kTwoPi * (top * std::exp(-t * 9) + bottom) / fs;
        float e = std::min(1.0f, t * 900) * std::exp(-t / 0.12f);
        out[i] = (std::tanh(2.5f * std::sin(phase)) * 0.8f + grit.low(random.white()) * 0.25f) * e;
    }
    return normalised(out, 0.75f);
}

Samples blast(int rate, float size, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    float s = std::clamp(size, 0.1f, 2.0f);
    std::size_t count = frames(rate, 0.8f + 1.6f * s);
    Samples out(count);
    Filter body;
    float phase = 0;
    for (std::size_t i = 0; i < count; ++i) {
        float t = static_cast<float>(i) / fs;
        if (i % 32 == 0) body.set(fs, 120 + 5000 * std::exp(-t * 3 / s), 0.7f);
        float e = std::min(1.0f, t * 250) * (0.75f * std::exp(-t / (0.35f * (0.5f + s))) + 0.25f * std::exp(-t / (0.9f * s + 0.3f)));
        phase += kTwoPi * (28 + 42 * std::exp(-t * 2.2f)) / fs;
        out[i] = body.low(random.white()) * e * 1.4f + std::sin(phase) * std::exp(-t / 0.5f) * 0.8f;
        if (t > 0.2f && random.unit() < 0.0006f * s) out[i] += random.white() * 0.5f * e;
    }
    return normalised(out, 0.9f);
}

Samples creak(int rate, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    float length = random.range(0.5f, 0.9f);
    std::size_t count = frames(rate, length);
    Samples out(count);
    Filter a, b;
    a.set(fs, random.range(480, 650), 6);
    b.set(fs, random.range(1150, 1450), 8);
    float next = 0, from = random.range(0.006f, 0.009f), to = random.range(0.009f, 0.013f);
    for (std::size_t i = 0; i < count; ++i) {
        float t = static_cast<float>(i) / fs, u = t / length, impulse = 0;
        if (t >= next) {
            impulse = 1 + 0.4f * random.white();
            next = t + (from + (to - from) * u) * (1 + 0.15f * random.white());
        }
        out[i] = (a.band(impulse) + 0.6f * b.band(impulse)) * std::sin(kPi * u);
    }
    return normalised(out, 0.7f);
}

Samples thunder(int rate, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    std::size_t count = frames(rate, 4.5f);
    Samples out(count);
    Filter crack, roll;
    crack.set(fs, 2500, 0.7f);
    roll.set(fs, 170, 0.7f);
    Brown brown;
    float bumps[5], widths[5];
    for (int k = 0; k < 5; ++k) {
        bumps[k] = random.range(0.2f, 3.2f);
        widths[k] = random.range(0.25f, 0.8f);
    }
    for (std::size_t i = 0; i < count; ++i) {
        float t = static_cast<float>(i) / fs, level = 0;
        for (int k = 0; k < 5; ++k) level += std::exp(-std::pow((t - bumps[k]) / widths[k], 2.0f)) * (1 - 0.15f * static_cast<float>(k));
        out[i] = crack.high(random.white()) * std::exp(-t / 0.08f) * 0.8f + roll.low(brown.next(random)) * 5 * level * std::exp(-t / 2.5f);
    }
    return normalised(out, 0.85f);
}

Samples chime(int rate, float pitch, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    std::size_t count = frames(rate, 2.5f);
    const float ratios[] = {1, 2, 2.76f, 5.4f, 8.9f};
    const float amps[] = {1, 0.5f, 0.4f, 0.2f, 0.1f};
    const float decays[] = {1.4f, 0.9f, 0.7f, 0.35f, 0.2f};
    float detune = random.range(-0.002f, 0.002f);
    Samples out(count);
    for (std::size_t i = 0; i < count; ++i) {
        float t = static_cast<float>(i) / fs, v = 0;
        for (int k = 0; k < 5; ++k) v += amps[k] * std::sin(kTwoPi * pitch * ratios[k] * (1 + detune) * t) * std::exp(-t / decays[k]);
        out[i] = v * std::min(1.0f, t * 2000);
    }
    return normalised(out, 0.7f);
}

Samples whoosh(int rate, float seconds, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    std::size_t count = frames(rate, std::max(seconds, 0.1f));
    Samples out(count);
    Filter band;
    for (std::size_t i = 0; i < count; ++i) {
        float u = static_cast<float>(i) / static_cast<float>(count);
        if (i % 32 == 0) band.set(fs, 300 + 2200 * std::sin(kPi * u), 1.2f);
        float e = std::sin(kPi * u);
        out[i] = band.band(random.white()) * e * e;
    }
    return normalised(out, 0.7f);
}

Samples rain(int rate, float seconds, float heaviness, std::uint32_t seed) {
    const float overlap = 0.8f;
    const float h = std::clamp(heaviness, 0.0f, 1.0f);
    std::size_t n = frames(rate, seconds + overlap);
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(n);
    Filter air, sheen, wash;
    air.set(fs, 1500, 0.6f);
    sheen.set(fs, 6000, 0.9f);
    wash.set(fs, 380, 0.7f);
    Pink pink;
    Brown brown;
    Wander gust(random, fs, 2.5f);
    const float hiss = 0.05f + 0.16f * h;
    for (std::size_t i = 0; i < n; ++i) {
        const float p = pink.next(random);
        const float g = 0.75f + 0.25f * gust.next();
        out[i] = (air.high(p) * 0.8f + sheen.band(p) * 0.6f) * hiss * g + wash.low(brown.next(random)) * (0.3f + 1.2f * h) * h * g;
    }
    const float drops = 50.0f + 1500.0f * h;
    for (float t = random.gap(drops); t < seconds + overlap; t += random.gap(drops)) {
        const std::size_t at = frames(rate, t);
        const float gain = random.unit() * random.unit() * (0.12f + 0.18f * random.unit());
        if (random.unit() < 0.68f) {
            const float f = random.range(2000, 8000), tau = random.range(0.0008f, 0.004f), phase = random.range(0, kTwoPi);
            const std::size_t length = frames(rate, tau * 6);
            for (std::size_t i = 0; i < length && at + i < n; ++i) {
                const float u = static_cast<float>(i) / fs;
                out[at + i] += (std::sin(kTwoPi * f * u + phase) * 0.8f + random.white() * 0.35f * std::exp(-u / 0.0004f)) * std::exp(-u / tau) * gain;
            }
        } else {
            const float f = random.range(1400, 4500);
            bubble(out, rate, at, f, f * random.range(1.15f, 1.6f), random.range(0.004f, 0.014f), gain * 0.9f);
        }
    }
    return finish(rate, seconds, overlap, out, 0.6f);
}

Samples footstep(int rate, int surface, std::uint32_t seed) {
    Random random(seed);
    float fs = static_cast<float>(rate);
    Samples out(frames(rate, 0.42f), 0.0f);
    auto noise = [&](std::size_t at, float length, float low, float high, float gain, float attack) {
        Filter hp, lp;
        hp.set(fs, low, 0.7f);
        lp.set(fs, high, 0.7f);
        const std::size_t count = frames(rate, length);
        for (std::size_t i = 0; i < count && at + i < out.size(); ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(std::max<std::size_t>(count, 1));
            const float e = std::min(1.0f, u / std::max(attack, 1e-3f)) * (1 - u) * (1 - u);
            out[at + i] += lp.low(hp.high(random.white())) * e * gain;
        }
    };
    auto ring = [&](std::size_t at, float f, float tau, float gain) {
        const std::size_t count = frames(rate, tau * 6);
        for (std::size_t i = 0; i < count && at + i < out.size(); ++i) {
            const float u = static_cast<float>(i) / fs;
            out[at + i] += std::sin(kTwoPi * f * u) * std::exp(-u / tau) * std::min(1.0f, u * 4000) * gain;
        }
    };
    auto grains = [&](std::size_t at, float length, float density, float gain) {
        for (float t = random.gap(density); t < length; t += random.gap(density)) {
            const std::size_t g = at + frames(rate, t);
            const float e = 1 - t / length;
            ring(g, random.range(2500, 7500), random.range(0.0003f, 0.0012f), gain * e * random.unit());
        }
    };
    const float gap = random.range(0.075f, 0.11f);
    const std::size_t heel = frames(rate, 0.004f), toe = heel + frames(rate, gap);
    switch (std::clamp(surface, 0, 3)) {
    case 0:
        noise(heel, 0.09f, 1800, 6500, 0.5f, 0.15f);
        noise(heel, 0.035f, 40, 180, 0.9f, 0.05f);
        grains(heel, 0.08f, 260, 0.25f);
        noise(toe, 0.07f, 2200, 7000, 0.35f, 0.2f);
        grains(toe, 0.06f, 200, 0.18f);
        break;
    case 1:
        noise(heel, 0.006f, 2500, 12000, 0.9f, 0.02f);
        ring(heel, random.range(1100, 1400), 0.006f, 0.45f);
        ring(heel, random.range(2300, 2900), 0.004f, 0.3f);
        noise(heel, 0.025f, 60, 260, 0.8f, 0.05f);
        noise(toe, 0.004f, 3000, 12000, 0.55f, 0.02f);
        ring(toe, random.range(1500, 1900), 0.004f, 0.25f);
        noise(toe, 0.05f, 3500, 9000, 0.08f, 0.1f);
        break;
    case 2:
        grains(heel, 0.12f, 900, 0.32f);
        noise(heel, 0.1f, 1200, 5000, 0.3f, 0.2f);
        noise(heel, 0.04f, 50, 200, 0.6f, 0.08f);
        grains(toe, 0.09f, 700, 0.24f);
        noise(toe, 0.08f, 1500, 5500, 0.2f, 0.25f);
        break;
    default:
        noise(heel, 0.004f, 2000, 9000, 0.6f, 0.02f);
        ring(heel, random.range(170, 200), 0.045f, 0.8f);
        ring(heel, random.range(400, 460), 0.03f, 0.45f);
        ring(heel, random.range(900, 1050), 0.015f, 0.25f);
        noise(toe, 0.003f, 2500, 9000, 0.4f, 0.02f);
        ring(toe, random.range(230, 270), 0.03f, 0.45f);
        ring(toe, random.range(560, 640), 0.018f, 0.2f);
        break;
    }
    return normalised(out, 0.8f);
}

}

