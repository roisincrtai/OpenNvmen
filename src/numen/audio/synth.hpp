#pragma once

#include <cstdint>
#include <vector>

namespace numen::audio {

enum class Wave { Sine, Triangle, Square, Saw, Noise };

struct Tone {
    Wave wave = Wave::Sine;
    float start = 440;
    float end = 440;
    float duration = 0.2f;
    float delay = 0;
    float attack = 0.005f;
    float release = 0.1f;
    float volume = 0.5f;
    float duty = 0.5f;
    float vibrato = 0;
    float vibratoRate = 6;
    float lowpass = 0;
    std::uint32_t seed = 1;
};

using Tones = std::vector<Tone>;

std::vector<float> synthesize(const std::vector<Tone> &tones, int sampleRate);
float peak(const std::vector<float> &samples);
int crossings(const std::vector<float> &samples, std::size_t from, std::size_t to);

}
