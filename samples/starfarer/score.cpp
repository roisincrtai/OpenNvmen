#include "score.hpp"

#include "../resonance/instruments.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace starfarer {

namespace {

using resonance::Dice;
using resonance::Filter;
using resonance::Wander;

constexpr int kRate = resonance::kRate;

std::size_t frames(double seconds) { return static_cast<std::size_t>(seconds * kRate); }

}

Samples passage(float seconds, std::uint32_t seed) {
    Samples out(frames(seconds), 0.0f);
    Dice dice(seed);
    Filter body, air, floor;
    Wander rough(dice.next(), 24), slow(dice.next(), 2);
    float phase = 0;
    for (std::size_t k = 0; k < out.size(); ++k) {
        const float u = static_cast<float>(k) / static_cast<float>(out.size()), near = std::exp(-std::pow((u - 0.45f) * 5.2f, 2.0f));
        const float bend = 1.35f - 0.7f / (1 + std::exp(-(u - 0.45f) * 26));
        if (k % 32 == 0) {
            body.tune(150 * bend * (1 + 0.1f * slow.step()), 1.6f);
            air.tune(300 + 5200 * near, 0.8f);
            floor.tune(62 * bend, 2.2f);
        }
        const float n = dice.white();
        body.step(n);
        air.step(n);
        floor.step(n);
        phase += 41 * bend / kRate;
        phase -= std::floor(phase);
        const float hum = std::sin(phase * resonance::kTurn) + 0.5f * std::sin(phase * 2 * resonance::kTurn + 0.6f) + 0.25f * std::sin(phase * 3 * resonance::kTurn);
        const float gain = near * near * 0.9f + near * 0.35f + 0.02f;
        out[k] = gain * (body.band * 1.7f + air.low * 0.28f * near + floor.band * 3.2f + hum * 0.42f) * (1 + 0.18f * rough.step());
    }
    resonance::fadeEnds(out, 0.3f, 0.6f);
    resonance::scaleTo(out, 0.95f);
    return out;
}

Samples reactor(float seconds, std::uint32_t seed) {
    Samples out(frames(seconds), 0.0f);
    Dice dice(seed);
    Filter low, mid;
    Wander breathe(dice.next(), 0.7f), wide(dice.next(), 0.23f);
    std::array<float, 5> phase{};
    constexpr std::array<float, 5> pitch{36.7f, 55.05f, 73.6f, 110.4f, 146.6f}, level{1.0f, 0.55f, 0.4f, 0.16f, 0.08f};
    for (std::size_t k = 0; k < out.size(); ++k) {
        if (k % 64 == 0) {
            low.tune(88 + 14 * breathe.step(), 1.1f);
            mid.tune(420 + 120 * wide.step(), 0.7f);
        }
        const float n = dice.white();
        low.step(n);
        mid.step(n);
        float tone = 0;
        for (std::size_t i = 0; i < phase.size(); ++i) {
            phase[i] += pitch[i] / kRate;
            phase[i] -= std::floor(phase[i]);
            tone += level[i] * std::sin(phase[i] * resonance::kTurn);
        }
        out[k] = low.band * 2.4f + mid.band * 0.18f + tone * 0.3f;
    }
    out = resonance::seamless(out, 1.5f);
    resonance::scaleTo(out, 0.8f);
    return out;
}

Samples boulder(float seconds, std::uint32_t seed) {
    Samples out(frames(seconds), 0.0f);
    Dice dice(seed);
    Filter body, dust;
    Wander grind(dice.next(), 38);
    const float base = dice.range(46, 90);
    for (std::size_t k = 0; k < out.size(); ++k) {
        const float u = static_cast<float>(k) / static_cast<float>(out.size()), near = std::exp(-std::pow((u - 0.42f) * 6.4f, 2.0f));
        if (k % 32 == 0) {
            body.tune(base * (1.25f - 0.45f * u) * (1 + 0.7f * near), 1.3f);
            dust.tune(700 + 2600 * near, 0.7f);
        }
        const float n = dice.white();
        body.step(n);
        dust.step(n);
        out[k] = near * (body.band * 3.0f * (1 + 0.6f * grind.step()) + dust.band * 0.22f * near);
    }
    resonance::fadeEnds(out, 0.08f, 0.3f);
    resonance::scaleTo(out, 0.9f);
    return out;
}

Samples discharge(std::uint32_t seed) {
    Samples out(frames(6.5), 0.0f);
    Dice dice(seed);
    Filter crack, roll, floor;
    Wander rumble(dice.next(), 9), wide(dice.next(), 2);
    for (std::size_t k = 0; k < out.size(); ++k) {
        const float t = static_cast<float>(k) / kRate;
        if (k % 32 == 0) {
            crack.tune(std::max(300.0f, 6400 * std::exp(-t * 5)), 0.8f);
            roll.tune(95 + 60 * std::exp(-t * 1.4f) + 24 * wide.step(), 0.9f);
            floor.tune(44, 1.4f);
        }
        const float n = dice.white();
        crack.step(n);
        roll.step(n);
        floor.step(n);
        out[k] = crack.low * std::exp(-t * 7) * 0.8f + roll.low * std::exp(-t * 0.8f) * 2.1f * std::max(0.0f, 1 + 0.8f * rumble.step()) + floor.band * 2.2f * std::exp(-t * 0.65f);
    }
    resonance::fadeEnds(out, 0.002f, 1.2f);
    resonance::scaleTo(out, 0.95f);
    return out;
}

}
