#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace resonance {

using Samples = std::vector<float>;

inline constexpr int kRate = 48000;
inline constexpr float kTurn = 6.2831853071795865f;

class Dice {
public:
    explicit Dice(std::uint32_t seed);
    std::uint32_t next();
    float unit();
    float range(float low, float high) { return low + (high - low) * unit(); }
    float white() { return unit() * 2.0f - 1.0f; }
    float gauss();

private:
    std::uint32_t state_;
};

class Filter {
public:
    void tune(float hertz, float q);
    void step(float x) {
        const float v3 = x - two_;
        band = a1_ * one_ + a2_ * v3;
        low = two_ + a2_ * one_ + a3_ * v3;
        one_ = 2.0f * band - one_;
        two_ = 2.0f * low - two_;
        high = x - k_ * band - low;
        peak = band * k_;
    }
    float low = 0, band = 0, high = 0, peak = 0;

private:
    float k_ = 1, a1_ = 1, a2_ = 0, a3_ = 0;
    float one_ = 0, two_ = 0;
};

class Saw {
public:
    explicit Saw(float phase = 0) : phase_(phase) {}
    float step(float hertz);

private:
    float phase_ = 0;
};

class Wander {
public:
    Wander(std::uint32_t seed, float hertz);
    float step();

private:
    Dice dice_;
    int span_;
    int left_ = 0;
    float from_ = 0, to_ = 0, t_ = 0, step_ = 0;
};

enum class Voice { Soprano, Alto, Tenor, Bass };
enum class Vowel { Oo, Oh, Ah };

struct Sung {
    double start = 0;
    double length = 1;
    int pitch = 60;
    Vowel vowel = Vowel::Ah;
    float level = 1;
};

struct Formants {
    std::array<float, 5> hertz;
    std::array<float, 5> level;
    std::array<float, 5> width;
};

const Formants &formants(Voice voice, Vowel vowel);
float hertz(int pitch);
void scaleTo(Samples &samples, float peak);
void fadeEnds(Samples &samples, float in, float out);
Samples seamless(const Samples &samples, float overlap);

Samples taiko(float base, float force, std::uint32_t seed);
Samples shime(std::uint32_t seed);
Samples pulse(float level, std::uint32_t seed);
Samples snare(std::uint32_t seed);
Samples hat(std::uint32_t seed);
Samples rim(std::uint32_t seed);
Samples colossus(std::uint32_t seed);
Samples depth(float base, float seconds);
Samples bell(float prime, float seconds, std::uint32_t seed);
Samples tamtam(float seconds, std::uint32_t seed);
Samples rise(float seconds, std::uint32_t seed);

Samples choir(const std::vector<Sung> &line, Voice voice, int singers, double seconds, std::uint32_t seed);
Samples horns(const std::vector<Sung> &line, int players, float brightness, double seconds, std::uint32_t seed);
Samples braam(int root, float seconds, std::uint32_t seed);
Samples bowed(int pitch, float seconds, std::uint32_t seed);
Samples legato(const std::vector<Sung> &line, int players, double seconds, std::uint32_t seed);
Samples drone(int root, float seconds, std::uint32_t seed);

Samples drip(std::uint32_t seed);
Samples plunge(std::uint32_t seed);
Samples breath(float seconds, std::uint32_t seed);
Samples whisper(float seconds, std::uint32_t seed);
Samples hearth(float seconds, std::uint32_t seed);
Samples torch(float seconds, std::uint32_t seed);
Samples ignite(std::uint32_t seed);
Samples gust(float seconds, std::uint32_t seed);
Samples chain(std::uint32_t seed);
Samples release(std::uint32_t seed);
Samples rainfall(float seconds, std::uint32_t seed);
Samples moan(float seconds, std::uint32_t seed);

}
