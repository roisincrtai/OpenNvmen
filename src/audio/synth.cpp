#include "audio/synth.hpp"

#include <algorithm>
#include <cmath>

namespace numen::audio {

namespace {

constexpr double kTwoPi = 6.283185307179586;

float oscillate(Wave wave, double phase, float duty, std::uint32_t &state) {
    double f = phase - std::floor(phase);
    switch (wave) {
    case Wave::Sine: return static_cast<float>(std::sin(kTwoPi * f));
    case Wave::Triangle: return static_cast<float>(f < 0.5 ? f * 4 - 1 : 3 - f * 4);
    case Wave::Square: return f < duty ? 1.0f : -1.0f;
    case Wave::Saw: return static_cast<float>(f * 2 - 1);
    case Wave::Noise:
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(state >> 8) / 8388608.0f - 1.0f;
    }
    return 0;
}

}

std::vector<float> synthesize(const std::vector<Tone> &tones, int rate) {
    double longest = 0;
    for (const Tone &t : tones) longest = std::max(longest, static_cast<double>(t.delay + t.duration + t.release));
    std::vector<float> out(static_cast<std::size_t>(std::ceil(longest * rate)) + 1, 0.0f);
    for (const Tone &t : tones) {
        std::uint32_t state = t.seed ? t.seed : 1;
        double phase = 0;
        float smooth = 0;
        float alpha = t.lowpass > 0 ? static_cast<float>(1 - std::exp(-kTwoPi * t.lowpass / rate)) : 1.0f;
        std::size_t first = static_cast<std::size_t>(std::llround(t.delay * rate));
        std::size_t count = static_cast<std::size_t>(std::llround((t.duration + t.release) * rate));
        for (std::size_t i = 0; i < count && first + i < out.size(); ++i) {
            double s = static_cast<double>(i) / rate;
            double u = std::clamp(s / std::max(static_cast<double>(t.duration), 1e-6), 0.0, 1.0);
            double freq = t.start * std::pow(static_cast<double>(t.end) / t.start, u);
            if (t.vibrato > 0) freq *= 1 + t.vibrato * std::sin(kTwoPi * t.vibratoRate * s);
            phase += freq / rate;
            float v = oscillate(t.wave, phase, t.duty, state);
            smooth += (v - smooth) * alpha;
            double env = std::min(1.0, s / std::max(static_cast<double>(t.attack), 1e-6));
            if (s > t.duration) env *= std::max(0.0, 1 - (s - t.duration) / std::max(static_cast<double>(t.release), 1e-6));
            double tail = static_cast<double>(count - i) / std::max(1.0, rate * 0.002);
            env *= std::min(1.0, tail);
            out[first + i] += static_cast<float>(smooth * env * t.volume);
        }
    }
    for (float &v : out) v = std::clamp(v, -1.0f, 1.0f);
    return out;
}

float peak(const std::vector<float> &samples) {
    float p = 0;
    for (float v : samples) p = std::max(p, std::fabs(v));
    return p;
}

int crossings(const std::vector<float> &samples, std::size_t from, std::size_t to) {
    int n = 0;
    to = std::min(to, samples.size());
    for (std::size_t i = from + 1; i < to; ++i)
        if ((samples[i - 1] < 0) != (samples[i] < 0)) ++n;
    return n;
}

}
