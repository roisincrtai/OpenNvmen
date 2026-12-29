#pragma once

#include "audio/dsp.hpp"
#include "audio/spatial.hpp"

#include <array>

namespace nvmen::audio {

struct Head {
    float radius = 0.0875f;
    float speedOfSound = kSpeedOfSound;
    float shadowFloor = 0.1f;
    float shadowAngle = 5.0f * kPi / 6.0f;
    float notchDepth = 10.0f;
    float rearShade = 0.45f;
};

struct Direction {
    float azimuth = 0;
    float elevation = 0;
    float lateral = 0;
    float front = 1;
};

struct EarCue {
    float delay = 0;
    float shadow = 1;
};

struct BinauralCues {
    EarCue left;
    EarCue right;
    float notch = 8000;
    float notchDepth = 0;
};

constexpr int kEarFrames = 128;

Direction directionOf(const Listener &listener, Vec3 position);
float interauralDelay(const Head &head, float lateral);
float headShadow(const Head &head, float angleFromEar);
float pinnaNotch(float elevation);
BinauralCues binaural(const Head &head, const Direction &direction, float spread);
BiquadCoefficients notchFilter(double sampleRate, double frequency, double depth, double q);

class HeadShadow {
public:
    void set(const Head &head, double sampleRate, float alpha);
    float process(float x) {
        const float y = b0_ * x + z_;
        z_ = b1_ * x - a1_ * y;
        return y;
    }
    float magnitude(double sampleRate, double frequency) const;
    void reset() { z_ = 0; }

private:
    float b0_ = 1, b1_ = 0, a1_ = 0, z_ = 0;
};

class CloseSpeakers {
public:
    void set(const Head &head, double sampleRate, float halfAngle);
    bool resting() const { return amount_ == 0 && target_ == 0; }
    void process(float &left, float &right);

private:
    struct Side {
        std::array<float, 64> past{};
        float low = 0, base = 0;
    };

    float across(Side &side) const;

    std::array<Side, 2> sides_;
    int cursor_ = 0;
    float delay_ = 5, smooth_ = 0, floor_ = 0, amount_ = 0, target_ = 0, step_ = 0;
};

class Ears {
public:
    void configure(const Head &head, double sampleRate);
    void reset();
    void place(const BinauralCues &cues, int frames);
    void process(float x, float &left, float &right);

private:
    Head head_;
    double rate_ = 48000;
    std::array<float, kEarFrames> history_{};
    int cursor_ = 0;
    std::array<float, 2> delay_{}, delayTarget_{}, delayStep_{};
    std::array<HeadShadow, 2> shadow_;
    std::array<Biquad, 2> notch_;
    float notchFrequency_ = 0, notchDepth_ = -1;
    bool fresh_ = true;
};

}
