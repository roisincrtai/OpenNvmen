#include "motor.hpp"

#include <algorithm>
#include <cmath>

namespace dustline {

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr float kMaxRpm = 7250;

}

void Motor::set(float rpm, float load, float whineHz, float whine) {
    rpm_.store(rpm, std::memory_order_relaxed);
    load_.store(load, std::memory_order_relaxed);
    whineHz_.store(whineHz, std::memory_order_relaxed);
    whine_.store(whine, std::memory_order_relaxed);
}

float Motor::random() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return float(seed_ >> 8) / 8388608.0f - 1;
}

float Motor::Resonator::process(float x, float f, float q, int rate) {
    float g = 2 * std::sin(3.14159265f * std::min(f, float(rate) * 0.2f) / float(rate));
    float high = x - low - band / q;
    band += g * high;
    low += g * band;
    return band;
}

float Motor::Pipe::process(float x, float seconds, float reflect, float damping, int rate) {
    int size = int(line.size());
    float delay = std::clamp(seconds * float(rate), 2.0f, float(size - 2));
    float at = float(head) - delay;
    while (at < 0) at += float(size);
    int i = int(at);
    float f = at - float(i);
    float back = line[std::size_t(i % size)] * (1 - f) + line[std::size_t((i + 1) % size)] * f;
    smooth += (back - smooth) * damping;
    float y = x + reflect * smooth;
    line[std::size_t(head)] = y;
    head = (head + 1) % size;
    return y;
}

void Motor::render(float *mono, int frames, int sampleRate) {
    if (sampleRate <= 0) return;
    float rate = float(sampleRate);
    float targetRpm = rpm_.load(std::memory_order_relaxed);
    float targetLoad = load_.load(std::memory_order_relaxed);
    float targetWhineHz = whineHz_.load(std::memory_order_relaxed);
    float targetWhine = whine_.load(std::memory_order_relaxed);
    float glide = 1 - std::exp(-1 / (0.012f * rate));
    long fired = 0;
    for (int n = 0; n < frames; ++n) {
        rpm += (targetRpm - rpm) * glide;
        load += (targetLoad - load) * glide;
        whineHz += (targetWhineHz - whineHz) * glide;
        whine += (targetWhine - whine) * glide;
        float r = std::clamp(rpm, 500.0f, 7600.0f);
        float step = r / 60 * 360 / rate;
        float before = crank;
        crank += step;
        float next = float(cylinder) * 180 + lead[std::size_t(cylinder)];
        if (next < 0) next += 720;
        bool crossed = before <= next && crank > next;
        if (crank >= 720) {
            crank -= 720;
            if (!crossed && next < crank) crossed = true;
        }
        if (crossed) {
            ++fired;
            bool cut = r > kMaxRpm && (skipped++ % 3) != 0;
            float manifold = 0.12f + 0.88f * load;
            float overrun = (1 - load) * std::clamp((r - 1800) / 2500, 0.0f, 1.0f);
            float jitter = 1 + 0.07f * random();
            bool misfire = overrun > 0.4f && random() > 0.86f;
            if (!cut && !misfire) {
                pulseAge = 0;
                pulseGain = manifold * trim[std::size_t(cylinder)] * jitter;
                pulseTau = 0.00055f + 0.0006f * (1 - r / 7600) + 0.0003f * load;
                burstAge = 0;
                burstGain = 0.25f + 0.55f * load;
            }
            if (overrun > 0.5f && random() > 0.985f) {
                popAge = 0;
                popGain = 0.8f + 0.4f * random();
            }
            cylinder = (cylinder + 1) % 4;
        }
        float t = pulseAge / pulseTau;
        float pulse = t < 12 ? pulseGain * t * std::exp(1 - t) : 0.0f;
        float burst = burstAge < 0.004f ? burstGain * random() * std::exp(-burstAge / 0.0011f) : 0.0f;
        float pop = popAge < 0.05f ? popGain * (random() * std::exp(-popAge / 0.006f) + 0.6f * std::exp(-popAge / 0.012f)) : 0.0f;
        pulseAge += 1 / rate;
        burstAge += 1 / rate;
        popAge += 1 / rate;
        float source = pulse + 0.35f * burst + pop;
        float hot = 1 + 0.25f * load;
        float a = header.process(source, 2 * 0.85f / (480 * hot), -0.42f, 0.55f, sampleRate);
        float b = pipe.process(a, 2 * 2.7f / (430 * hot), 0.5f, 0.32f, sampleRate);
        float box = muffler.process(b, 190 + r * 0.012f, 1.4f, sampleRate);
        tone.low += (b - tone.low) * (1 - std::exp(-kTwoPi * 2600 / rate));
        float exhaust = 0.55f * tone.low + 0.9f * box;
        float firing = r / 30;
        float roarCentre = 420 + r * 0.09f;
        float breath = intake.process(random(), roarCentre, 2.2f, sampleRate);
        float roar = breath * load * std::pow(r / 7600, 1.4f) * (0.7f + 0.3f * std::sin(kTwoPi * crank / 180)) * 0.9f;
        tick -= r / 60 / 2 * 8 / rate;
        float valve = 0;
        if (tick <= 0) tick += 1;
        if (tick > 0.97f) valve = random() * 0.05f * (r / 7600);
        hissLow += (random() - hissLow) * 0.35f;
        float mech = (random() - hissLow) * 0.03f * (0.3f + r / 7600) + valve;
        whinePhase += kTwoPi * whineHz / rate;
        if (whinePhase > kTwoPi) whinePhase -= kTwoPi;
        float gear = whine * (std::sin(whinePhase) + 0.3f * std::sin(2 * whinePhase + 0.4f)) * 0.06f;
        float mix = exhaust * (0.9f + 0.3f * load) + roar + mech + gear;
        (void)firing;
        float hp = mix - dcIn + 0.996f * dcOut;
        dcIn = mix;
        dcOut = hp;
        mono[n] += std::tanh(hp * 1.3f) * 0.6f;
    }
    if (fired) firings_.fetch_add(fired, std::memory_order_relaxed);
}

}
