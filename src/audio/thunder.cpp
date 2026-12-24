#include "audio/thunder.hpp"

#include <algorithm>
#include <cmath>

namespace numen::audio {

namespace {

class Random {
public:
    explicit Random(std::uint32_t seed) : state_(seed * 2246822519u + 0x85ebca6bu) {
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
    Vec3 vector() { return {white(), white(), white()}; }

private:
    std::uint32_t state_;
};

class Pass {
public:
    void set(float rate, float cutoff) {
        const float f = std::clamp(cutoff, 5.0f, rate * 0.45f);
        const float g = std::tan(kPi * f / rate);
        k_ = 1.41421356f;
        a1_ = 1 / (1 + g * (g + k_));
        a2_ = g * a1_;
        a3_ = g * a2_;
    }
    float low(float x) {
        run(x);
        return low_;
    }
    float high(float x) {
        run(x);
        return x - k_ * band_ - low_;
    }

private:
    void run(float x) {
        const float v3 = x - s2_;
        const float v1 = a1_ * s1_ + a2_ * v3;
        const float v2 = s2_ + a2_ * s1_ + a3_ * v3;
        s1_ = 2 * v1 - s1_;
        s2_ = 2 * v2 - s2_;
        low_ = v2;
        band_ = v1;
    }
    float k_ = 1.41421356f, a1_ = 0, a2_ = 0, a3_ = 0, s1_ = 0, s2_ = 0, low_ = 0, band_ = 0;
};

constexpr float kBin = 0.005f;

}

std::vector<Vec3> tortuous(std::span<const Vec3> path, float step, float jag, std::uint32_t seed) {
    std::vector<Vec3> out;
    if (path.empty()) return out;
    Random random(seed);
    const float h = std::max(step, 0.01f);
    out.push_back(path[0]);
    Vec3 offset;
    for (std::size_t s = 0; s + 1 < path.size(); ++s) {
        const Vec3 a = path[s], b = path[s + 1];
        const float span = length(b - a);
        const int pieces = std::max(1, static_cast<int>(std::ceil(span / h)));
        for (int k = 1; k <= pieces; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(pieces);
            const bool last = s + 2 == path.size() && k == pieces;
            if (last) {
                out.push_back(b);
                continue;
            }
            offset = offset * 0.85f + random.vector() * (jag * h);
            out.push_back(lerp(a, b, t) + offset);
        }
    }
    return out;
}

std::vector<Vec3> channel(const ThunderRecipe &recipe) {
    Random random(recipe.seed ^ 0x51ed270bu);
    const float bearing = random.range(0, 2 * kPi);
    const float height = std::max(recipe.height, 100.0f);
    const Vec3 ground{recipe.distance * std::cos(bearing), 0, recipe.distance * std::sin(bearing)};
    const Vec3 top = ground + Vec3{random.range(-300, 300), height, random.range(-300, 300)};
    std::vector<Vec3> coarse{ground};
    const int rungs = 6;
    for (int i = 1; i < rungs; ++i) {
        const float t = static_cast<float>(i) / rungs;
        coarse.push_back(lerp(ground, top, t) + Vec3{random.range(-120, 120), 0, random.range(-120, 120)});
    }
    coarse.push_back(top);
    const float rest = std::max(recipe.length - length(top - ground), 0.0f);
    if (rest > 1.0f) {
        const float heading = random.range(0, 2 * kPi);
        const Vec3 run{rest * std::cos(heading), 0, rest * std::sin(heading)};
        for (int i = 1; i <= 4; ++i) {
            const float t = static_cast<float>(i) / 4.0f;
            coarse.push_back(top + run * t + Vec3{random.range(-150, 150), random.range(-150, 150), random.range(-150, 150)});
        }
    }
    return tortuous(coarse, 25.0f, 0.4f, recipe.seed);
}

ThunderShape shapeOf(std::span<const Vec3> path, Vec3 listener, float speedOfSound) {
    ThunderShape shape;
    if (path.empty()) return shape;
    shape.nearest = INFINITY;
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        shape.length += length(path[i + 1] - path[i]);
        const float near = length(nearestOnSegment(path[i], path[i + 1], listener) - listener);
        shape.nearest = std::min(shape.nearest, near);
    }
    for (Vec3 p : path) shape.farthest = std::max(shape.farthest, length(p - listener));
    if (path.size() == 1) shape.nearest = shape.farthest;
    shape.roll = speedOfSound > 0 ? (shape.farthest - shape.nearest) / speedOfSound : 0;
    shape.claps = static_cast<int>(path.size() > 0 ? path.size() - 1 : 0);
    return shape;
}

ThunderRoll rollOf(std::span<const Vec3> path, Vec3 listener, float step, float speedOfSound) {
    ThunderRoll roll;
    roll.step = step > 0 ? step : 0.05f;
    const float c = speedOfSound > 0 ? speedOfSound : kSpeedOfSound;
    if (path.empty()) return roll;
    const ThunderShape shape = shapeOf(path, listener, c);
    roll.nearest = std::max(shape.nearest, 1.0f);
    const auto bins = static_cast<std::size_t>(shape.roll / roll.step) + 2;
    std::vector<Vec3> sum(bins);
    std::vector<float> weight(bins, 0.0f);
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        const Vec3 a = path[i], b = path[i + 1];
        const float span = length(b - a);
        const int pieces = std::max(1, static_cast<int>(std::ceil(span / 10.0f)));
        for (int k = 0; k < pieces; ++k) {
            const Vec3 m = a + (b - a) * ((static_cast<float>(k) + 0.5f) / static_cast<float>(pieces));
            const float r = std::max(length(m - listener), 1.0f);
            const Vec3 u = (m - listener) / r;
            const Vec3 s = span > 1e-4f ? (b - a) / span : Vec3{0, 1, 0};
            const float along = dot(s, u);
            const float w = span / static_cast<float>(pieces) * (0.12f + 0.88f * (1.0f - along * along)) / r;
            const auto bin = std::min(static_cast<std::size_t>(std::max(r - roll.nearest, 0.0f) / c / roll.step), bins - 1);
            sum[bin] = sum[bin] + u * w;
            weight[bin] += w;
        }
    }
    Vec3 last = path.size() == 1 ? normalize(path[0] - listener) : normalize(nearestOnSegment(path[0], path[1], listener) - listener);
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        const Vec3 p = nearestOnSegment(path[i], path[i + 1], listener);
        if (std::fabs(length(p - listener) - roll.nearest) < 0.5f) last = normalize(p - listener);
    }
    roll.directions.resize(bins);
    roll.spreads.resize(bins);
    for (std::size_t bin = 0; bin < bins; ++bin) {
        const float l = length(sum[bin]);
        if (weight[bin] > 0 && l > 1e-6f) {
            last = sum[bin] / l;
            roll.spreads[bin] = std::clamp(1.0f - l / weight[bin], 0.0f, 1.0f);
        } else {
            roll.spreads[bin] = bin > 0 ? roll.spreads[bin - 1] : 0.0f;
        }
        roll.directions[bin] = last;
    }
    std::vector<Vec3> smooth(bins);
    for (std::size_t bin = 0; bin < bins; ++bin) {
        Vec3 t = roll.directions[bin] * 2.0f;
        if (bin > 0) t = t + roll.directions[bin - 1];
        if (bin + 1 < bins) t = t + roll.directions[bin + 1];
        smooth[bin] = length(t) > 1e-6f ? normalize(t) : roll.directions[bin];
    }
    if (!smooth.empty()) smooth[0] = roll.directions[0];
    roll.directions = std::move(smooth);
    return roll;
}

Vec3 rollDirection(const ThunderRoll &roll, float seconds) {
    if (roll.directions.empty()) return {0, 0, -1};
    const float k = std::max(seconds, 0.0f) / roll.step;
    const auto i = static_cast<std::size_t>(k);
    if (i + 1 >= roll.directions.size()) return roll.directions.back();
    const float f = k - static_cast<float>(i);
    const Vec3 d = roll.directions[i] * (1.0f - f) + roll.directions[i + 1] * f;
    return length(d) > 1e-6f ? normalize(d) : roll.directions[i];
}

float rollSpread(const ThunderRoll &roll, float seconds) {
    if (roll.spreads.empty()) return 0;
    const auto i = std::min(static_cast<std::size_t>(std::max(seconds, 0.0f) / roll.step), roll.spreads.size() - 1);
    return roll.spreads[i];
}

std::vector<float> thunder(std::span<const Vec3> path, Vec3 listener, std::uint32_t seed, int sampleRate, float crackle, float rumble, bool air,
                           float speedOfSound) {
    const int rate = std::max(sampleRate, 8000);
    const float fs = static_cast<float>(rate);
    const float c = speedOfSound > 0 ? speedOfSound : kSpeedOfSound;
    if (path.empty()) return {};
    std::vector<Vec3> fine = tortuous(path, 3.0f, 0.35f, seed * 7919u + 13u);
    if (fine.size() < 2) fine.push_back(fine[0] + Vec3{0, 1, 0});
    float nearest = INFINITY, farthest = 0;
    for (std::size_t i = 0; i + 1 < fine.size(); ++i) {
        const float r = length((fine[i] + fine[i + 1]) * 0.5f - listener);
        nearest = std::min(nearest, r);
        farthest = std::max(farthest, r);
    }
    nearest = std::max(nearest, 1.0f);
    const float roll = (farthest - nearest) / c;
    const float tail = 4.0f;
    const auto count = static_cast<std::size_t>((roll + tail) * fs) + 1;
    std::vector<float> out(count, 0.0f);
    std::vector<float> bins(static_cast<std::size_t>((roll + tail) / kBin) + 2, 0.0f);
    Random random(seed);
    const float sharp = std::max(crackle, 0.0f);
    for (std::size_t i = 0; i + 1 < fine.size(); ++i) {
        const Vec3 a = fine[i], b = fine[i + 1];
        const Vec3 m = (a + b) * 0.5f;
        const float span = length(b - a);
        if (span < 1e-4f) continue;
        const Vec3 s = (b - a) / span;
        const float r = std::max(length(m - listener), 1.0f);
        const Vec3 u = (m - listener) / r;
        const float along = dot(s, u);
        const float across = std::sqrt(std::max(0.0f, 1.0f - along * along));
        const float energy = random.range(0.4f, 1.6f);
        const float amplitude = energy * (0.12f + 0.88f * across * across) * nearest / r;
        const float extra = r - nearest;
        float tau = 0.0025f * (1.0f + 2.5f * (1.0f - across)) * std::sqrt(1.0f + extra / 400.0f);
        if (air) tau *= std::sqrt(1.0f + r / 1500.0f);
        const float t = extra / c + random.range(0.0f, 0.0005f);
        const auto start = static_cast<std::size_t>(t * fs);
        const int width = std::max(2, static_cast<int>(tau * fs));
        for (int k = 0; k < width && start + static_cast<std::size_t>(k) < count; ++k)
            out[start + static_cast<std::size_t>(k)] += amplitude * (1.0f - 2.0f * static_cast<float>(k) / static_cast<float>(width));
        const float closeness = std::clamp((1000.0f - r) / 850.0f, 0.0f, 1.0f);
        if (extra < 300.0f && sharp > 0.0f && closeness > 0.0f) {
            const float near = (1.0f - extra / 300.0f) * sharp * closeness;
            const int clicks = 3 + static_cast<int>(std::lround(6.0f * closeness));
            for (int click = 0; click < clicks; ++click) {
                const auto at = start + static_cast<std::size_t>(random.range(0.0f, 0.004f) * fs);
                const int w = std::max(2, static_cast<int>(0.0003f * fs));
                const float g = amplitude * near * random.range(0.2f, 0.7f);
                for (int k = 0; k < w && at + static_cast<std::size_t>(k) < count; ++k) out[at + static_cast<std::size_t>(k)] += g * random.white();
            }
        }
        const auto bin = static_cast<std::size_t>(t / kBin);
        if (bin < bins.size()) bins[bin] += amplitude * amplitude * tau;
    }
    float pulsePeak = 0;
    for (float x : out) pulsePeak = std::max(pulsePeak, std::fabs(x));
    std::vector<float> envelope(bins.size(), 0.0f);
    const float rise = 1.0f - std::exp(-kBin / 0.03f), fall = std::exp(-kBin / 0.9f);
    float level = 0, most = 0;
    for (std::size_t b = 0; b < bins.size(); ++b) {
        const float target = std::sqrt(bins[b]);
        level = target > level ? level + (target - level) * rise : std::max(target, level * fall);
        envelope[b] = level;
        most = std::max(most, level);
    }
    if (most > 0 && rumble > 0) {
        Pass deep, body;
        deep.set(fs, 70);
        body.set(fs, 170);
        float brown = 0;
        const float gain = 0.6f * pulsePeak * rumble / most;
        for (std::size_t i = 0; i < count; ++i) {
            brown = 0.997f * brown + 0.05f * random.white();
            const float position = static_cast<float>(i) / fs / kBin;
            const auto b = static_cast<std::size_t>(position);
            const float f = position - static_cast<float>(b);
            const float e = b + 1 < envelope.size() ? envelope[b] + (envelope[b + 1] - envelope[b]) * f : 0.0f;
            out[i] += gain * e * (deep.low(brown) * 2.2f + body.low(random.white()) * 0.35f);
        }
    }
    Pass dc;
    dc.set(fs, 18);
    for (float &x : out) x = dc.high(x);
    if (air) {
        const float cutoff = airCutoff(nearest, 1.0f);
        if (cutoff > 0) {
            Pass one, two;
            one.set(fs, cutoff);
            two.set(fs, cutoff);
            for (float &x : out) x = two.low(one.low(x));
        }
    }
    float peak = 0;
    for (float x : out) peak = std::max(peak, std::fabs(x));
    if (peak > 1e-9f)
        for (float &x : out) x *= 0.9f / peak;
    return out;
}

std::vector<float> thunder(const ThunderRecipe &recipe, int sampleRate) {
    const std::vector<Vec3> path = channel(recipe);
    return thunder(path, Vec3{}, recipe.seed, sampleRate, recipe.crackle, recipe.rumble, recipe.air, recipe.speedOfSound);
}

}
