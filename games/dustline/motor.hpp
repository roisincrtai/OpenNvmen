#pragma once

#include "audio/generator.hpp"

#include <array>
#include <atomic>
#include <cstdint>

namespace dustline {

class Motor : public numen::audio::Generator {
public:
    void set(float rpm, float load, float whineHz, float whine);
    void render(float *mono, int frames, int sampleRate) override;
    long firings() const { return firings_.load(std::memory_order_relaxed); }

private:
    struct Resonator {
        float low = 0, band = 0;
        float process(float x, float f, float q, int rate);
    };
    struct Pipe {
        std::array<float, 4096> line{};
        int head = 0;
        float smooth = 0;
        float process(float x, float seconds, float reflect, float damping, int rate);
    };

    float random();

    std::atomic<float> rpm_{900}, load_{0}, whineHz_{0}, whine_{0};
    std::atomic<long> firings_{0};
    float rpm = 900, load = 0, whineHz = 0, whine = 0;
    float crank = 0;
    float whinePhase = 0;
    float pulseAge = 1, pulseGain = 0, pulseTau = 0.0007f;
    float burstAge = 1, burstGain = 0;
    float popAge = 1, popGain = 0;
    float tick = 1;
    int cylinder = 0;
    int skipped = 0;
    std::array<float, 4> trim{1.0f, 0.93f, 1.05f, 0.97f};
    std::array<float, 4> lead{0.0f, 1.6f, -1.1f, 0.7f};
    Pipe header, pipe;
    Resonator muffler, intake, tone;
    float dcIn = 0, dcOut = 0;
    float hissLow = 0;
    std::uint32_t seed_ = 0x9e3779b9u;
};

}
