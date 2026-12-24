#include "audio/dsp.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

namespace numen::audio {

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

double clampCutoff(double sampleRate, double cutoff) { return std::clamp(cutoff, 10.0, sampleRate * 0.49); }

BiquadCoefficients normalized(double b0, double b1, double b2, double a0, double a1, double a2) {
    return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
}

float decibels(float linear) { return 20.0f * std::log10(std::max(linear, 1e-6f)); }

float linear(float decibels) { return std::pow(10.0f, decibels / 20.0f); }

float smoothing(double seconds, double sampleRate) {
    if (seconds <= 0) return 0.0f;
    return static_cast<float>(std::exp(-1.0 / (seconds * sampleRate)));
}

constexpr std::array<double, Reverb::kLines> kLineMilliseconds{31.3, 37.9, 41.7, 47.3, 53.9, 59.3, 67.1, 73.7};
constexpr std::array<double, Reverb::kDiffusers> kDiffuserMilliseconds{4.7, 3.6, 12.7, 9.3};
constexpr std::array<float, Reverb::kLines> kLeftSigns{1, -1, 1, -1, 1, -1, 1, -1};
constexpr std::array<float, Reverb::kLines> kRightSigns{1, 1, -1, -1, 1, 1, -1, -1};
constexpr double kMaxSize = 3.0;
constexpr double kMaxPreDelay = 0.25;
constexpr std::array<double, Reverb::kLines> kDriftHertz{0.31, 0.43, 0.53, 0.61, 0.71, 0.83, 0.97, 1.09};

void hadamard(std::array<float, Reverb::kLines> &v) {
    for (int span = 1; span < Reverb::kLines; span *= 2) {
        for (int i = 0; i < Reverb::kLines; i += 2 * span) {
            for (int j = i; j < i + span; ++j) {
                const float a = v[static_cast<std::size_t>(j)];
                const float b = v[static_cast<std::size_t>(j + span)];
                v[static_cast<std::size_t>(j)] = a + b;
                v[static_cast<std::size_t>(j + span)] = a - b;
            }
        }
    }
    for (auto &x : v) x *= 0.35355339f;
}

}

BiquadCoefficients BiquadCoefficients::lowPass(double sampleRate, double cutoff, double q) {
    const double w = kTwoPi * clampCutoff(sampleRate, cutoff) / sampleRate;
    const double alpha = std::sin(w) / (2.0 * std::max(q, 0.05));
    const double c = std::cos(w);
    return normalized((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha);
}

BiquadCoefficients BiquadCoefficients::highPass(double sampleRate, double cutoff, double q) {
    const double w = kTwoPi * clampCutoff(sampleRate, cutoff) / sampleRate;
    const double alpha = std::sin(w) / (2.0 * std::max(q, 0.05));
    const double c = std::cos(w);
    return normalized((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
}

BiquadCoefficients BiquadCoefficients::make(FilterKind kind, double sampleRate, double cutoff, double q) {
    switch (kind) {
    case FilterKind::LowPass: return lowPass(sampleRate, cutoff, q);
    case FilterKind::HighPass: return highPass(sampleRate, cutoff, q);
    case FilterKind::None: break;
    }
    return {};
}

double BiquadCoefficients::magnitude(double sampleRate, double frequency) const {
    const std::complex<double> z = std::polar(1.0, -kTwoPi * frequency / sampleRate);
    const std::complex<double> top = b0 + b1 * z + b2 * z * z;
    const std::complex<double> bottom = 1.0 + a1 * z + a2 * z * z;
    return std::abs(top / bottom);
}

float Compressor::curve(float level, float threshold, float ratio, float knee) {
    const float over = level - threshold;
    const float slope = 1.0f / std::max(ratio, 1.0f) - 1.0f;
    if (knee > 0.0f) {
        if (2.0f * over < -knee) return level;
        if (2.0f * std::fabs(over) <= knee) {
            const float x = over + knee / 2.0f;
            return level + slope * x * x / (2.0f * knee);
        }
    }
    if (over <= 0.0f) return level;
    return level + slope * over;
}

void Compressor::configure(const CompressorSettings &settings, double sampleRate) {
    const bool resize = settings.limiter != settings_.limiter || sampleRate != rate_ || settings.lookahead != settings_.lookahead ||
                        delayLeft_.empty();
    settings_ = settings;
    rate_ = sampleRate;
    attack_ = smoothing(settings.attack, sampleRate);
    release_ = smoothing(settings.release, sampleRate);
    if (resize) {
        lookahead_ = settings.limiter ? std::max(1, static_cast<int>(std::lround(settings.lookahead * sampleRate))) : 0;
        delayLeft_.assign(static_cast<std::size_t>(lookahead_ + 1), 0.0f);
        delayRight_.assign(static_cast<std::size_t>(lookahead_ + 1), 0.0f);
        peaks_.assign(static_cast<std::size_t>(lookahead_ + 1), 1.0f);
        cursor_ = 0;
        gain_ = 1.0f;
    }
}

void Compressor::reset() {
    envelope_ = -120.0f;
    gain_ = 1.0f;
    reduction_ = 0.0f;
    std::fill(delayLeft_.begin(), delayLeft_.end(), 0.0f);
    std::fill(delayRight_.begin(), delayRight_.end(), 0.0f);
    std::fill(peaks_.begin(), peaks_.end(), 1.0f);
    cursor_ = 0;
}

void Compressor::process(float *left, float *right, int count) {
    if (!settings_.enabled) {
        reduction_ = 0.0f;
        return;
    }
    if (settings_.limiter) {
        const float ceiling = linear(settings_.threshold);
        const std::size_t size = peaks_.size();
        float least = 1.0f;
        for (int i = 0; i < count; ++i) {
            const float peak = std::max(std::fabs(left[i]), std::fabs(right[i]));
            peaks_[cursor_] = peak > ceiling ? ceiling / peak : 1.0f;
            const float inLeft = left[i], inRight = right[i];
            const std::size_t oldest = (cursor_ + 1) % size;
            left[i] = delayLeft_[oldest];
            right[i] = delayRight_[oldest];
            delayLeft_[cursor_] = inLeft;
            delayRight_[cursor_] = inRight;
            float target = 1.0f;
            for (float g : peaks_) target = std::min(target, g);
            gain_ = target < gain_ ? target : target + (gain_ - target) * release_;
            left[i] *= gain_;
            right[i] *= gain_;
            least = std::min(least, gain_);
            cursor_ = oldest;
        }
        reduction_ = -decibels(least);
        return;
    }
    float most = 0.0f;
    const float makeup = settings_.makeup;
    for (int i = 0; i < count; ++i) {
        const float level = decibels(std::max(std::fabs(left[i]), std::fabs(right[i])));
        const float k = level > envelope_ ? attack_ : release_;
        envelope_ = k * envelope_ + (1.0f - k) * level;
        const float change = curve(envelope_, settings_.threshold, settings_.ratio, settings_.knee) - envelope_;
        const float g = linear(change + makeup);
        left[i] *= g;
        right[i] *= g;
        most = std::max(most, -change);
    }
    reduction_ = most;
}

ReverbSettings ReverbSettings::lerp(const ReverbSettings &a, const ReverbSettings &b, float t) {
    auto mix = [t](float x, float y) { return x + (y - x) * t; };
    return {mix(a.size, b.size), mix(a.decay, b.decay), mix(a.damping, b.damping), mix(a.preDelay, b.preDelay),
            mix(a.wet, b.wet), mix(a.diffusion, b.diffusion), mix(a.drift, b.drift), mix(a.lowCut, b.lowCut)};
}

Reverb::Reverb(double sampleRate) : rate_(sampleRate) {
    for (std::size_t i = 0; i < kLines; ++i) {
        const auto most = static_cast<std::size_t>(kLineMilliseconds[i] * 0.001 * kMaxSize * rate_) + 4;
        lines_[i].buffer.assign(most, 0.0f);
    }
    for (std::size_t i = 0; i < kDiffusers; ++i) {
        diffusers_[i].length = std::max<std::size_t>(1, static_cast<std::size_t>(kDiffuserMilliseconds[i] * 0.001 * rate_));
        diffusers_[i].buffer.assign(diffusers_[i].length, 0.0f);
    }
    preDelay_.assign(static_cast<std::size_t>(kMaxPreDelay * rate_) + 2, 0.0f);
    configure(settings_);
}

void Reverb::configure(const ReverbSettings &settings) {
    settings_ = settings;
    settings_.size = std::clamp(settings.size, 0.1f, static_cast<float>(kMaxSize));
    settings_.decay = std::clamp(settings.decay, 0.05f, 30.0f);
    settings_.damping = std::clamp(settings.damping, 0.0f, 1.0f);
    settings_.preDelay = std::clamp(settings.preDelay, 0.0f, static_cast<float>(kMaxPreDelay));
    settings_.wet = std::max(settings.wet, 0.0f);
    settings_.diffusion = std::clamp(settings.diffusion, 0.0f, 0.85f);
    settings_.drift = std::clamp(settings.drift, 0.0f, 0.004f);
    settings_.lowCut = std::clamp(settings.lowCut, 0.0f, 2000.0f);
    for (std::size_t i = 0; i < kLines; ++i) {
        Line &line = lines_[i];
        line.target = kLineMilliseconds[i] * 0.001 * settings_.size * rate_;
        if (!configured_) line.length = line.target;
        const double seconds = line.target / rate_;
        line.gain = static_cast<float>(std::pow(10.0, -3.0 * seconds / settings_.decay));
        line.lowpass = settings_.damping * 0.85f;
    }
    preLength_ = static_cast<std::size_t>(settings_.preDelay * rate_);
    configured_ = true;
}

void Reverb::reset() {
    for (auto &line : lines_) {
        std::fill(line.buffer.begin(), line.buffer.end(), 0.0f);
        line.state = 0;
    }
    for (auto &d : diffusers_) std::fill(d.buffer.begin(), d.buffer.end(), 0.0f);
    std::fill(preDelay_.begin(), preDelay_.end(), 0.0f);
    cutState_.fill(0.0f);
}

void Reverb::process(const float *inLeft, const float *inRight, float *outLeft, float *outRight, int count) {
    const float g = settings_.diffusion;
    const float wet = settings_.wet;
    const float cut = settings_.lowCut > 0.0f ? static_cast<float>(1.0 - std::exp(-6.283185307179586 * settings_.lowCut / rate_)) : 0.0f;
    const std::size_t preSize = preDelay_.size();
    std::array<double, kLines> step{};
    for (std::size_t l = 0; l < kLines; ++l) step[l] = (lines_[l].target - lines_[l].length) / std::max(count, 1);
    std::array<double, kLines> swing{}, swingStep{};
    if (settings_.drift > 0.0f) {
        constexpr double turn = 6.283185307179586;
        for (std::size_t l = 0; l < kLines; ++l) {
            const double before = std::sin(phase_[l] + static_cast<double>(l) * 0.7853981633974483);
            phase_[l] = std::fmod(phase_[l] + turn * kDriftHertz[l] * count / rate_, turn);
            const double after = std::sin(phase_[l] + static_cast<double>(l) * 0.7853981633974483);
            swing[l] = before * settings_.drift * rate_;
            swingStep[l] = (after - before) * settings_.drift * rate_ / std::max(count, 1);
        }
    }
    std::array<float, kLines> taps{};
    for (int i = 0; i < count; ++i) {
        float in = 0.5f * (inLeft[i] + inRight[i]);
        if (cut > 0.0f) {
            for (float &state : cutState_) {
                state += (in - state) * cut;
                in -= state;
            }
        }
        preDelay_[preCursor_] = in;
        float x = preDelay_[(preCursor_ + preSize - preLength_) % preSize];
        preCursor_ = (preCursor_ + 1) % preSize;
        for (auto &d : diffusers_) {
            const float delayed = d.buffer[d.cursor];
            const float w = x + g * delayed;
            d.buffer[d.cursor] = w;
            d.cursor = (d.cursor + 1) % d.length;
            x = delayed - g * w;
        }
        for (std::size_t l = 0; l < kLines; ++l) {
            Line &line = lines_[l];
            line.length += step[l];
            const std::size_t size = line.buffer.size();
            swing[l] += swingStep[l];
            const double back = std::clamp(line.length + swing[l], 1.0, static_cast<double>(size - 2));
            const auto whole = static_cast<std::size_t>(back);
            const float frac = static_cast<float>(back - static_cast<double>(whole));
            const float a = line.buffer[(line.cursor + size - whole) % size];
            const float b = line.buffer[(line.cursor + size - whole - 1) % size];
            taps[l] = a + (b - a) * frac;
        }
        float left = 0, right = 0;
        for (std::size_t l = 0; l < kLines; ++l) {
            left += taps[l] * kLeftSigns[l];
            right += taps[l] * kRightSigns[l];
        }
        hadamard(taps);
        for (std::size_t l = 0; l < kLines; ++l) {
            Line &line = lines_[l];
            const float fed = taps[l] * line.gain;
            line.state = fed * (1.0f - line.lowpass) + line.state * line.lowpass;
            line.buffer[line.cursor] = x + line.state;
            line.cursor = (line.cursor + 1) % line.buffer.size();
        }
        outLeft[i] = left * 0.35f * wet;
        outRight[i] = right * 0.35f * wet;
    }
    for (auto &line : lines_) line.length = line.target;
}

}
