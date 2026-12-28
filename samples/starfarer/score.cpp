#include "score.hpp"

#include "../resonance/instruments.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace starfarer {

namespace {

using resonance::Dice;
using resonance::Filter;
using resonance::Sung;
using resonance::Voice;
using resonance::Vowel;
using resonance::Wander;

constexpr int kRate = resonance::kRate;

struct Chord {
    int root;
    std::array<int, 4> notes;
};

constexpr Chord kDm{38, {50, 57, 62, 65}}, kBb{34, {50, 58, 62, 65}}, kF{41, {53, 57, 60, 65}}, kC{36, {52, 55, 60, 64}}, kGm{43, {50, 55, 58, 62}}, kA{33, {49, 52, 57, 64}},
    kEb{39, {51, 55, 58, 63}}, kD{38, {50, 54, 57, 62}}, kG{43, {50, 55, 59, 62}}, kEm{40, {52, 55, 59, 64}}, kBm{35, {50, 54, 59, 62}};

const std::array<std::array<Chord, kSectionBars>, kSections> kHarmony{{
    {kDm, kDm, kBb, kBb, kF, kF, kC, kC},
    {kDm, kBb, kF, kC, kDm, kBb, kGm, kA},
    {kDm, kDm, kBb, kC, kDm, kDm, kGm, kA},
    {kDm, kC, kBb, kF, kGm, kDm, kEb, kA},
    {kBb, kF, kGm, kDm, kBb, kF, kC, kC},
    {kDm, kEb, kDm, kEb, kGm, kEb, kA, kA},
    {kD, kA, kBm, kG, kD, kA, kG, kA},
    {kG, kD, kEm, kBm, kG, kA, kD, kD},
}};

struct Note {
    float beat;
    float length;
    int pitch;
};

const std::array<std::vector<Note>, kSections> &melody() {
    static const std::array<std::vector<Note>, kSections> lines{{
        {{8, 6, 69}, {14, 2, 65}, {16, 6, 67}, {22, 2, 69}, {24, 8, 64}, {32, 0, 0}},
        {{0, 3, 62}, {3, 1, 65}, {4, 3, 70}, {7, 1, 69}, {8, 4, 65}, {12, 3, 67}, {15, 1, 64}, {16, 3, 62}, {19, 1, 65}, {20, 3, 74}, {23, 1, 72}, {24, 4, 70}, {28, 4, 69}},
        {{0, 1.5f, 62}, {1.5f, 0.5f, 62}, {2, 2, 69}, {6, 1, 67}, {7, 1, 65}, {8, 3, 65}, {11, 1, 62}, {12, 4, 64}, {16, 1.5f, 62}, {17.5f, 0.5f, 62}, {18, 2, 74}, {22, 1, 72}, {23, 1, 70}, {24, 4, 70}, {28, 4, 73}},
        {{0, 3, 74}, {3, 1, 77}, {4, 4, 76}, {8, 3, 74}, {11, 1, 70}, {12, 4, 72}, {16, 3, 70}, {19, 1, 74}, {20, 4, 77}, {24, 4, 79}, {28, 4, 76}},
        {{0, 6, 74}, {6, 2, 72}, {8, 6, 70}, {14, 2, 69}, {16, 6, 70}, {22, 2, 72}, {24, 8, 67}},
        {{0, 2, 62}, {4, 2, 63}, {8, 2, 65}, {12, 2, 67}, {16, 3, 70}, {19, 1, 69}, {20, 4, 67}, {24, 4, 69}, {28, 4, 73}},
        {{0, 3, 74}, {3, 1, 78}, {4, 4, 76}, {8, 3, 74}, {11, 1, 73}, {12, 4, 71}, {16, 3, 74}, {19, 1, 78}, {20, 4, 81}, {24, 3, 79}, {27, 1, 78}, {28, 4, 76}},
        {{0, 4, 74}, {4, 4, 69}, {8, 4, 71}, {12, 4, 66}, {16, 4, 67}, {20, 4, 69}, {24, 8, 74}},
    }};
    return lines;
}

constexpr std::array<float, kSections> kForce{0.25f, 0.55f, 0.85f, 1.0f, 0.35f, 0.95f, 1.0f, 0.55f};

std::size_t frames(double seconds) { return static_cast<std::size_t>(seconds * kRate); }

void lay(Samples &out, const Samples &part, double at, float level) {
    const auto first = static_cast<std::ptrdiff_t>(at * kRate);
    for (std::size_t k = 0; k < part.size(); ++k) {
        const std::ptrdiff_t i = first + static_cast<std::ptrdiff_t>(k);
        if (i >= 0 && i < static_cast<std::ptrdiff_t>(out.size())) out[static_cast<std::size_t>(i)] += part[k] * level;
    }
}

std::vector<Sung> tune(int section, int shift, Vowel vowel) {
    std::vector<Sung> out;
    for (const Note &n : melody()[static_cast<std::size_t>(section)]) {
        if (n.length <= 0) continue;
        out.push_back({n.beat * kBeat, n.length * kBeat * 1.02, n.pitch + shift, vowel, 0.75f + 0.25f * std::min(n.length / 4.0f, 1.0f)});
    }
    return out;
}

std::vector<Sung> inner(int section, int voice, int shift, Vowel vowel) {
    std::vector<Sung> out;
    const auto &bars = kHarmony[static_cast<std::size_t>(section)];
    for (int b = 0; b < kSectionBars;) {
        const int pitch = bars[static_cast<std::size_t>(b)].notes[static_cast<std::size_t>(voice)];
        int end = b + 1;
        while (end < kSectionBars && bars[static_cast<std::size_t>(end)].notes[static_cast<std::size_t>(voice)] == pitch) ++end;
        out.push_back({b * kBar, (end - b) * kBar * 1.015, pitch + shift, vowel, 0.8f});
        b = end;
    }
    return out;
}

void swell(Samples &out, float from, float to) {
    const double body = kSection;
    for (std::size_t k = 0; k < out.size(); ++k) {
        const float u = std::clamp(static_cast<float>(static_cast<double>(k) / kRate / body), 0.0f, 1.0f);
        out[k] *= from + (to - from) * u;
    }
}

Samples deep(int section, std::uint32_t seed) {
    Samples out(frames(kSection + kTail), 0.0f);
    const auto &bars = kHarmony[static_cast<std::size_t>(section)];
    for (int b = 0; b < kSectionBars;) {
        int end = b + 1;
        while (end < kSectionBars && bars[static_cast<std::size_t>(end)].root == bars[static_cast<std::size_t>(b)].root) ++end;
        const auto length = static_cast<float>((end - b) * kBar + 0.9);
        Samples note = resonance::drone(bars[static_cast<std::size_t>(b)].root, length, seed + static_cast<std::uint32_t>(b));
        resonance::fadeEnds(note, b == 0 && section == 0 ? 4.0f : 0.25f, 0.9f);
        lay(out, note, b * kBar, 1);
        b = end;
    }
    resonance::scaleTo(out, 0.55f);
    return out;
}

Samples pulse(int section, std::uint32_t seed) {
    if (section == 0 || section == 4 || section == 7) return {};
    Samples out(frames(kSection + kTail), 0.0f);
    const auto &bars = kHarmony[static_cast<std::size_t>(section)];
    const bool fast = section == 2 || section == 3 || section == 5 || section == 6;
    const int per = fast ? 16 : 8;
    constexpr std::array<int, 16> figure{0, 0, 7, 0, 12, 0, 7, 0, 0, 0, 7, 0, 15, 12, 7, 0};
    Dice dice(seed);
    for (int b = 0; b < kSectionBars; ++b) {
        const Chord &chord = bars[static_cast<std::size_t>(b)];
        for (int k = 0; k < per; ++k) {
            int step = figure[static_cast<std::size_t>(fast ? k : k * 2)];
            if (step == 15) step = chord.notes[3] % 12 >= chord.root % 12 ? (chord.notes[3] - chord.root) % 12 + 12 : 12;
            const float accent = k % 4 == 0 ? 1.0f : k % 2 == 0 ? 0.72f : 0.55f;
            const Samples note = resonance::bowed(chord.root + 12 + step, static_cast<float>(kBar / per * 0.78), dice.next());
            lay(out, note, (b + static_cast<double>(k) / per) * kBar + dice.range(0, 0.008f), accent);
        }
    }
    resonance::scaleTo(out, 0.6f);
    return out;
}

Samples drums(int section, std::uint32_t seed) {
    if (section == 0) {
        Samples out(frames(kSection + kTail), 0.0f);
        lay(out, resonance::colossus(seed), 6 * kBar, 0.5f);
        lay(out, resonance::rise(static_cast<float>(kBar * 1.5), seed + 1), 6.5 * kBar, 0.35f);
        resonance::scaleTo(out, 0.45f);
        return out;
    }
    Samples out(frames(kSection + kTail), 0.0f);
    Dice dice(seed);
    const float force = kForce[static_cast<std::size_t>(section)];
    const std::array<std::array<const char *, 3>, 3> patterns{{
        {"x.......x.......", "................", "................"},
        {"x..x..x.x..x..xx", "....x.......x..x", "..x...x...x..x.x"},
        {"x..xx..xx..xx.xx", "..x...x...x..x.x", "x.xxx.xxx.xxxxxx"},
    }};
    const auto &pattern = patterns[section == 4 || section == 7 ? 0u : section == 1 ? 1u : 2u];
    std::array<Samples, 4> low, middle;
    std::array<Samples, 6> high;
    for (std::size_t k = 0; k < low.size(); ++k) low[k] = resonance::taiko(48 + static_cast<float>(k) * 1.2f, 0.7f + 0.3f * force, dice.next());
    for (std::size_t k = 0; k < middle.size(); ++k) middle[k] = resonance::taiko(78 + static_cast<float>(k) * 3, 0.7f, dice.next());
    for (Samples &s : high) s = resonance::shime(dice.next());
    for (int b = 0; b < kSectionBars; ++b) {
        const bool last = b == kSectionBars - 1;
        for (int k = 0; k < 16; ++k) {
            const double at = (b + k / 16.0) * kBar + dice.range(0, 0.006f);
            const auto step = static_cast<std::size_t>(k);
            if (pattern[0][step] == 'x') lay(out, low[dice.next() % low.size()], at, k == 0 ? 1.0f : dice.range(0.55f, 0.8f));
            if (pattern[1][step] == 'x') lay(out, middle[dice.next() % middle.size()], at, dice.range(0.4f, 0.6f));
            if (pattern[2][step] == 'x') lay(out, high[dice.next() % high.size()], at, dice.range(0.1f, 0.22f) * force);
            if (last && k >= 8 && section != 4 && section != 7) lay(out, middle[dice.next() % middle.size()], at, 0.3f + 0.06f * static_cast<float>(k - 8));
        }
    }
    if (section != 4 && section != 7) {
        lay(out, resonance::colossus(dice.next()), 0, 1.1f);
        lay(out, resonance::colossus(dice.next()), 4 * kBar, 0.8f);
    }
    if (section < kSections - 1) lay(out, resonance::rise(static_cast<float>(kBar), dice.next()), 7 * kBar, 0.4f);
    resonance::scaleTo(out, 0.35f + 0.5f * force);
    return out;
}

Samples metal(int section, std::uint32_t seed) {
    Samples out(frames(kSection + kTail), 0.0f);
    Dice dice(seed);
    const auto &bars = kHarmony[static_cast<std::size_t>(section)];
    if (section == 2 || section == 3 || section == 5) {
        for (const int b : {0, 4}) lay(out, resonance::braam(bars[static_cast<std::size_t>(b)].root, static_cast<float>(kBar * 1.7), dice.next()), b * kBar, 0.9f);
        if (section == 5) lay(out, resonance::braam(33, static_cast<float>(kBar * 1.9), dice.next()), 6 * kBar, 1);
    }
    if (section == 3 || section == 6 || section == 7) lay(out, resonance::tamtam(9, dice.next()), 0, 0.5f);
    if (section == 0 || section == 4 || section == 7 || section == 1) {
        for (int b = 0; b < kSectionBars; ++b) {
            const Chord &chord = bars[static_cast<std::size_t>(b)];
            for (int k = 0; k < 4; ++k) {
                if (section == 0 && b < 2) continue;
                const int pitch = chord.notes[static_cast<std::size_t>((k + b) % 4)] + 24;
                lay(out, resonance::bell(resonance::hertz(pitch), 3.2f, dice.next()), (b + k / 4.0) * kBar + dice.range(0, 0.02f), dice.range(0.10f, 0.2f));
            }
        }
    }
    resonance::scaleTo(out, section == 0 || section == 4 || section == 7 ? 0.3f : 0.6f);
    return out;
}

}

Samples stem(int section, int part) {
    if (section < 0 || section >= kSections || part < 0 || part >= kParts) return {};
    const std::uint32_t seed = static_cast<std::uint32_t>(section * 97 + part * 13 + 5);
    const float force = kForce[static_cast<std::size_t>(section)];
    const double whole = kSection + kTail;
    const auto mixed = [&](std::initializer_list<Samples> list, float peak) {
        Samples out(frames(whole), 0.0f);
        for (const Samples &s : list) lay(out, s, 0, 1);
        resonance::scaleTo(out, peak);
        return out;
    };
    switch (static_cast<Part>(part)) {
    case Part::Deep:
        return deep(section, seed);
    case Part::Pulse:
        return pulse(section, seed);
    case Part::Strings: {
        Samples out = mixed({resonance::legato(inner(section, 0, 0, Vowel::Ah), 5, whole, seed), resonance::legato(inner(section, 1, 0, Vowel::Ah), 5, whole, seed + 1),
                             resonance::legato(inner(section, 2, 0, Vowel::Ah), 5, whole, seed + 2)}, 0.3f + 0.2f * force);
        swell(out, section == 0 ? 0.35f : 0.85f, 1);
        return out;
    }
    case Part::Violins: {
        if (section == 0 || section == 5) return {};
        return mixed({resonance::legato(tune(section, section == 3 || section == 6 ? 12 : section == 1 ? 12 : 0, Vowel::Ah), 9, whole, seed),
                      resonance::legato(tune(section, 0, Vowel::Ah), 6, whole, seed + 3)}, 0.3f + 0.3f * force);
    }
    case Part::Horns: {
        if (section == 0 || section == 4) return {};
        return mixed({resonance::horns(tune(section, section == 3 || section == 6 ? -12 : 0, Vowel::Ah), 5, 0.35f + 0.4f * force, whole, seed),
                      resonance::horns(inner(section, 0, 0, Vowel::Ah), 3, 0.3f + 0.3f * force, whole, seed + 5)}, 0.3f + 0.45f * force);
    }
    case Part::Women: {
        if (section == 1 || section == 2) return {};
        const Vowel vowel = section == 0 || section == 4 ? Vowel::Oo : Vowel::Ah;
        Samples out = mixed({resonance::choir(section == 5 ? inner(section, 3, 12, vowel) : tune(section, 0, vowel), Voice::Soprano, section == 0 ? 4 : 8, whole, seed),
                             resonance::choir(inner(section, 2, section == 0 ? 0 : 0, vowel), Voice::Alto, 6, whole, seed + 7)}, 0.3f + 0.35f * force);
        if (section == 0) swell(out, 0.6f, 1);
        return out;
    }
    case Part::Men: {
        if (section < 2) return {};
        const Vowel vowel = section == 4 ? Vowel::Oh : Vowel::Ah;
        return mixed({resonance::choir(inner(section, 1, 0, vowel), Voice::Tenor, 7, whole, seed), resonance::choir(inner(section, 0, 0, vowel), Voice::Bass, 7, whole, seed + 9)},
                     0.25f + 0.35f * force);
    }
    case Part::Drums:
        return drums(section, seed);
    case Part::Metal:
        return metal(section, seed);
    }
    return {};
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
