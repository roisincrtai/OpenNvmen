#pragma once

#include <array>
#include <cstddef>
#include <vector>

namespace numen::audio {

enum class FilterKind { None, LowPass, HighPass };

struct BiquadCoefficients {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static BiquadCoefficients lowPass(double sampleRate, double cutoff, double q);
    static BiquadCoefficients highPass(double sampleRate, double cutoff, double q);
    static BiquadCoefficients make(FilterKind kind, double sampleRate, double cutoff, double q);
    double magnitude(double sampleRate, double frequency) const;
};

class Biquad {
public:
    void set(const BiquadCoefficients &coefficients) { c_ = coefficients; }
    const BiquadCoefficients &coefficients() const { return c_; }
    void reset() { z1_ = z2_ = 0; }

    float process(float x) {
        const double in = x;
        const double out = c_.b0 * in + z1_;
        z1_ = c_.b1 * in - c_.a1 * out + z2_;
        z2_ = c_.b2 * in - c_.a2 * out;
        return static_cast<float>(out);
    }

    void process(float *samples, int count) {
        for (int i = 0; i < count; ++i) samples[i] = process(samples[i]);
    }

private:
    BiquadCoefficients c_;
    double z1_ = 0, z2_ = 0;
};

struct CompressorSettings {
    bool enabled = false;
    float threshold = -12.0f;
    float ratio = 4.0f;
    float knee = 0.0f;
    float attack = 0.005f;
    float release = 0.1f;
    float makeup = 0.0f;
    bool limiter = false;
    float lookahead = 0.0015f;
};

class Compressor {
public:
    void configure(const CompressorSettings &settings, double sampleRate);
    void process(float *left, float *right, int count);
    float reduction() const { return reduction_; }
    int latency() const { return settings_.limiter ? lookahead_ : 0; }
    void reset();

    static float curve(float level, float threshold, float ratio, float knee);

private:
    CompressorSettings settings_;
    double rate_ = 48000;
    float attack_ = 0, release_ = 0;
    float envelope_ = -120.0f;
    float gain_ = 1.0f;
    float reduction_ = 0.0f;
    int lookahead_ = 0;
    std::vector<float> delayLeft_, delayRight_, peaks_;
    std::size_t cursor_ = 0;
};

struct ReverbSettings {
    float size = 1.0f;
    float decay = 1.5f;
    float damping = 0.4f;
    float preDelay = 0.02f;
    float wet = 0.3f;
    float diffusion = 0.6f;
    float drift = 0.0f;
    float lowCut = 0.0f;

    static ReverbSettings lerp(const ReverbSettings &a, const ReverbSettings &b, float t);
};

class Reverb {
public:
    static constexpr int kLines = 8;
    static constexpr int kDiffusers = 4;

    explicit Reverb(double sampleRate = 48000);
    void configure(const ReverbSettings &settings);
    const ReverbSettings &settings() const { return settings_; }
    void process(const float *inLeft, const float *inRight, float *outLeft, float *outRight, int count);
    void reset();
    double sampleRate() const { return rate_; }

private:
    struct Line {
        std::vector<float> buffer;
        std::size_t cursor = 0;
        double length = 0;
        double target = 0;
        float gain = 0;
        float lowpass = 0;
        float state = 0;
    };
    struct Diffuser {
        std::vector<float> buffer;
        std::size_t cursor = 0;
        std::size_t length = 1;
    };

    double rate_;
    ReverbSettings settings_;
    std::array<Line, kLines> lines_;
    std::array<Diffuser, kDiffusers> diffusers_;
    std::vector<float> preDelay_;
    std::size_t preCursor_ = 0;
    std::size_t preLength_ = 0;
    std::array<double, kLines> phase_{};
    std::array<float, 2> cutState_{};
    bool configured_ = false;
};

}
