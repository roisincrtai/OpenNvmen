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

const std::array<std::array<Chord, kSectionBars>, 11> kHarmony{{
    {kDm, kDm, kBb, kBb, kF, kF, kC, kC},
    {kDm, kBb, kF, kC, kDm, kBb, kGm, kA},
    {kDm, kDm, kBb, kC, kDm, kDm, kGm, kA},
    {kDm, kBb, kF, kC, kGm, kDm, kEb, kA},
    {kBb, kF, kGm, kDm, kBb, kF, kC, kC},
    {kDm, kEb, kDm, kEb, kGm, kEb, kA, kA},
    {kD, kG, kBm, kA, kD, kG, kEm, kA},
    {kG, kD, kEm, kBm, kG, kA, kD, kD},
    {kBm, kBm, kG, kG, kD, kD, kA, kA},
    {kG, kD, kA, kBm, kG, kD, kEm, kA},
    {kD, kA, kBm, kG, kEm, kG, kA, kA},
}};

struct Note {
    float beat;
    float length;
    int pitch;
};

const std::array<std::vector<Note>, 11> &melody() {
    static const std::array<std::vector<Note>, 11> lines{{
        {{0, 3, 62}, {3, 1, 64}, {4, 4, 69}, {8, 6, 70}, {14, 2, 69}, {16, 4, 72}, {20, 2, 69}, {22, 2, 67}, {24, 6, 67}, {30, 2, 64}},
        {{0, 1.5f, 62}, {1.5f, 0.5f, 64}, {2, 2, 69}, {4, 3, 70}, {7, 1, 69}, {8, 2, 72}, {10, 1, 69}, {11, 1, 67}, {12, 3, 67}, {15, 1, 64}, {16, 1.5f, 62}, {17.5f, 0.5f, 64}, {18, 2, 69}, {20, 3, 74}, {23, 1, 72},
         {24, 2, 70}, {26, 1, 69}, {27, 1, 67}, {28, 3, 69}, {31, 1, 73}},
        {{0, 1.5f, 62}, {1.5f, 0.5f, 62}, {2, 2, 69}, {6, 1, 67}, {7, 1, 65}, {8, 3, 65}, {11, 1, 62}, {12, 4, 64}, {16, 1.5f, 62}, {17.5f, 0.5f, 62}, {18, 2, 74}, {22, 1, 72}, {23, 1, 70}, {24, 4, 70}, {28, 4, 73}},
        {{0, 1.5f, 62}, {1.5f, 0.5f, 64}, {2, 2, 69}, {4, 3, 70}, {7, 1, 69}, {8, 2, 72}, {10, 1, 69}, {11, 1, 67}, {12, 3, 67}, {15, 1, 64}, {16, 3, 62}, {19, 1, 58}, {20, 2, 57}, {22, 2, 65}, {24, 3, 67}, {27, 1, 65}, {28, 4, 64}},
        {{0, 6, 74}, {6, 2, 72}, {8, 6, 70}, {14, 2, 69}, {16, 6, 70}, {22, 2, 72}, {24, 8, 67}},
        {{0, 2, 62}, {4, 2, 63}, {8, 2, 65}, {12, 2, 67}, {16, 3, 70}, {19, 1, 69}, {20, 4, 67}, {24, 4, 69}, {28, 4, 73}},
        {{0, 1.5f, 62}, {1.5f, 0.5f, 64}, {2, 2, 69}, {4, 3, 71}, {7, 1, 69}, {8, 2, 74}, {10, 1, 73}, {11, 1, 71}, {12, 3, 69}, {15, 1, 64}, {16, 1.5f, 62}, {17.5f, 0.5f, 64}, {18, 2, 69}, {20, 3, 74}, {23, 1, 73},
         {24, 2, 71}, {26, 1, 69}, {27, 1, 67}, {28, 3, 69}, {31, 1, 73}},
        {{0, 3, 71}, {3, 1, 69}, {4, 4, 66}, {8, 3, 67}, {11, 1, 69}, {12, 4, 62}, {16, 3, 71}, {19, 1, 74}, {20, 4, 73}, {24, 1.5f, 62}, {25.5f, 0.5f, 64}, {26, 2, 69}, {28, 4, 74}},
        {{0, 6, 66}, {6, 2, 64}, {8, 6, 62}, {14, 2, 64}, {16, 6, 66}, {22, 2, 69}, {24, 8, 64}},
        {{0, 3, 71}, {3, 1, 74}, {4, 3, 69}, {7, 1, 66}, {8, 3, 73}, {11, 1, 76}, {12, 4, 74}, {16, 3, 71}, {19, 1, 74}, {20, 3, 78}, {23, 1, 76}, {24, 3, 76}, {27, 1, 71}, {28, 4, 73}},
        {{0, 4, 66}, {4, 4, 64}, {8, 4, 62}, {12, 4, 67}, {16, 4, 71}, {20, 4, 74}, {24, 4, 73}, {28, 4, 76}},
    }};
    return lines;
}

struct Cue {
    int harmony;
    int tune;
    float force;
    int drums;
    int pulse;
    bool braam;
    float organ;
    int choir;
    bool solo, bells, horns, brass, violins, runs, tamtam;
};

enum Mood { Dawn, Wonder, March, Hush, Tempest, Triumph, Night, Giant, Hymn, Home };

constexpr std::array<std::array<Cue, 2>, 10> kCues{{
    {{{0, 0, 0.25f, 0, 0, false, 0.25f, 1, true, true, false, false, false, false, false}, {1, 1, 0.55f, 1, 8, false, 0.2f, 1, false, true, true, false, true, false, false}}},
    {{{9, 9, 0.55f, 0, 8, false, 0.2f, 1, false, true, false, false, true, false, false}, {9, 9, 0.8f, 2, 16, false, 0.4f, 2, false, true, true, false, true, true, false}}},
    {{{2, 2, 0.85f, 3, 16, true, 0, 3, false, false, true, true, true, true, false}, {3, 3, 1.0f, 3, 16, true, 0.5f, 2, false, false, true, true, true, true, true}}},
    {{{4, 4, 0.32f, 0, 0, false, 0.25f, 1, true, true, false, false, false, false, false}, {8, 8, 0.42f, 0, 8, false, 0.35f, 1, false, true, true, false, true, false, false}}},
    {{{5, 5, 0.92f, 3, 16, true, 0.3f, 3, false, false, true, true, false, true, false}, {3, 3, 1.0f, 3, 16, true, 0.4f, 3, false, false, true, true, true, true, true}}},
    {{{6, 6, 0.9f, 4, 16, false, 0.4f, 2, false, false, true, true, true, true, true}, {6, 6, 1.0f, 4, 16, false, 0.9f, 2, false, true, true, true, true, true, true}}},
    {{{8, 8, 0.4f, 0, 8, false, 0.35f, 0, false, true, true, false, false, false, false}, {0, 0, 0.55f, 1, 8, false, 0.3f, 1, false, false, true, false, true, false, false}}},
    {{{5, 5, 0.7f, 5, 8, true, 0.5f, 2, false, false, true, false, false, false, true}, {1, 1, 0.95f, 4, 16, true, 0.7f, 2, false, false, true, true, true, true, true}}},
    {{{10, 10, 0.55f, 0, 0, false, 0.8f, 1, true, false, false, false, true, false, false}, {10, 10, 0.9f, 5, 8, false, 1.0f, 2, false, true, true, true, true, false, true}}},
    {{{7, 7, 0.6f, 1, 8, false, 0.4f, 2, false, true, true, false, true, false, false}, {7, 7, 0.4f, 0, 0, false, 0.4f, 1, true, true, false, false, true, false, false}}},
}};

struct Setting {
    Mood mood;
    int key;
};

constexpr std::array<Setting, kPlaces> kSettings{{
    {Dawn, 0}, {Wonder, 0}, {Hymn, 2}, {Night, 1}, {Triumph, 0}, {March, -1}, {March, 0}, {Hush, 2},
    {Giant, 0}, {Tempest, 1}, {Wonder, -1}, {Triumph, 0}, {Wonder, 2}, {Hymn, -1}, {Hush, -1}, {Night, 2},
    {Giant, -2}, {Hush, 0}, {Hymn, 1}, {March, 2}, {Hush, 0}, {Triumph, 1}, {Tempest, 1}, {Night, -1},
    {Hush, 3}, {Hymn, 0}, {March, -1}, {Wonder, 1}, {Giant, 2}, {Hymn, -2}, {Hush, 2}, {Wonder, 3},
    {Triumph, -1}, {Giant, -2}, {Tempest, 0}, {Wonder, 1}, {Night, 0}, {March, 1}, {Hymn, 2}, {Triumph, 2},
    {Hush, 1}, {Tempest, 0}, {March, 3}, {Triumph, 2}, {Hymn, 0}, {Wonder, -1}, {Night, 2}, {Triumph, 0},
    {Hush, 1}, {Hymn, 3}, {Wonder, 0}, {Night, 1}, {Triumph, -1}, {Tempest, 2}, {Giant, 1}, {Hush, -1},
    {Hymn, -1}, {Tempest, -1}, {Hymn, 1}, {Tempest, 3}, {Triumph, 3}, {March, 0}, {Hymn, 3}, {Wonder, 1},
    {Triumph, 1}, {Hush, 2}, {Giant, 1}, {March, 2}, {Tempest, 0}, {Giant, -1}, {Triumph, 2}, {Home, 2},
}};

const Cue &cueOf(int section) { return kCues[static_cast<std::size_t>(kSettings[static_cast<std::size_t>(section / 2)].mood)][static_cast<std::size_t>(section % 2)]; }
int keyOf(int section) { return kSettings[static_cast<std::size_t>(section / 2)].key; }

std::array<Chord, kSectionBars> chordsOf(int section) {
    std::array<Chord, kSectionBars> out = kHarmony[static_cast<std::size_t>(cueOf(section).harmony)];
    for (Chord &c : out) {
        c.root += keyOf(section);
        for (int &n : c.notes) n += keyOf(section);
    }
    return out;
}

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
    for (const Note &n : melody()[static_cast<std::size_t>(cueOf(section).tune)])
        out.push_back({n.beat * kBeat, n.length * kBeat * 1.02, n.pitch + shift + keyOf(section), vowel, 0.75f + 0.25f * std::min(n.length / 4.0f, 1.0f)});
    return out;
}

std::vector<Sung> inner(int section, int voice, int shift, Vowel vowel) {
    std::vector<Sung> out;
    const auto bars = chordsOf(section);
    for (int b = 0; b < kSectionBars;) {
        const int pitch = bars[static_cast<std::size_t>(b)].notes[static_cast<std::size_t>(voice)];
        int end = b + 1;
        while (end < kSectionBars && bars[static_cast<std::size_t>(end)].notes[static_cast<std::size_t>(voice)] == pitch) ++end;
        out.push_back({b * kBar, (end - b) * kBar * 1.015, pitch + shift, vowel, 0.8f});
        b = end;
    }
    return out;
}

std::vector<Sung> chant(int section, int voice, int shift) {
    std::vector<Sung> out;
    const auto bars = chordsOf(section);
    for (int b = 0; b < kSectionBars; ++b) {
        const int pitch = bars[static_cast<std::size_t>(b)].notes[static_cast<std::size_t>(voice)] + shift;
        int k = 0;
        for (const auto &[beat, length] : {std::pair{0.0, 0.9}, {1.0, 0.45}, {1.5, 0.45}, {2.0, 0.9}, {3.0, 0.45}, {3.5, 0.45}})
            out.push_back({b * kBar + beat * kBeat, length * kBeat, pitch, k++ % 3 == 0 ? Vowel::Ah : Vowel::Oh, beat == 0 ? 1.0f : 0.78f});
    }
    return out;
}

void swell(Samples &out, float from, float to) {
    for (std::size_t k = 0; k < out.size(); ++k) {
        const float u = std::clamp(static_cast<float>(static_cast<double>(k) / kRate / kSection), 0.0f, 1.0f);
        out[k] *= from + (to - from) * u;
    }
}

Samples deep(int section, std::uint32_t seed) {
    Samples out(frames(kSection + kTail), 0.0f);
    const auto bars = chordsOf(section);
    std::vector<Sung> basses;
    for (int b = 0; b < kSectionBars;) {
        int end = b + 1;
        while (end < kSectionBars && bars[static_cast<std::size_t>(end)].root == bars[static_cast<std::size_t>(b)].root) ++end;
        Samples note = resonance::drone(bars[static_cast<std::size_t>(b)].root, static_cast<float>((end - b) * kBar + 0.9), seed + static_cast<std::uint32_t>(b));
        resonance::fadeEnds(note, b == 0 && section == 0 ? 4.0f : 0.25f, 0.9f);
        lay(out, note, b * kBar, 0.8f);
        basses.push_back({b * kBar, (end - b) * kBar * 1.01, bars[static_cast<std::size_t>(b)].root, Vowel::Ah, 0.9f});
        b = end;
    }
    lay(out, resonance::legato(basses, 4, kSection + kTail, seed + 70), 0, 0.3f + 0.4f * cueOf(section).force);
    resonance::scaleTo(out, 0.55f);
    return out;
}

Samples pulse(int section, std::uint32_t seed) {
    const Cue &cue = cueOf(section);
    if (cue.pulse == 0) return {};
    Samples out(frames(kSection + kTail), 0.0f);
    const auto bars = chordsOf(section);
    constexpr std::array<std::array<int, 16>, 3> figures{{
        {0, 0, 7, 0, 12, 0, 7, 0, 0, 0, 7, 0, 15, 12, 7, 0},
        {0, 7, 12, 7, 15, 12, 7, 12, 0, 7, 12, 15, 12, 7, 12, 7},
        {0, 0, 0, 12, 0, 0, 7, 0, 0, 0, 15, 0, 12, 0, 7, 12},
    }};
    const auto &figure = figures[static_cast<std::size_t>((section / 2 + section) % 3)];
    Dice dice(seed);
    for (int b = 0; b < kSectionBars; ++b) {
        const Chord &chord = bars[static_cast<std::size_t>(b)];
        const float build = 0.72f + 0.28f * static_cast<float>(b) / (kSectionBars - 1);
        for (int k = 0; k < cue.pulse; ++k) {
            int step = figure[static_cast<std::size_t>(cue.pulse == 16 ? k : k * 2)];
            if (step == 15) step = ((chord.notes[3] - chord.root) % 12 + 12) % 12 + 12;
            const float accent = k % 4 == 0 ? 1.0f : k % 2 == 0 ? 0.72f : 0.55f;
            const Samples note = resonance::bowed(chord.root + 12 + step, static_cast<float>(kBar / cue.pulse * 0.78), dice.next());
            lay(out, note, (b + static_cast<double>(k) / cue.pulse) * kBar + dice.range(0, 0.008f), accent * build);
            if (cue.force > 0.8f && k % 2 == 0) lay(out, resonance::bowed(chord.root + 24 + step, static_cast<float>(kBar / cue.pulse * 0.7), dice.next()), (b + static_cast<double>(k) / cue.pulse) * kBar + dice.range(0, 0.01f), 0.5f * accent * build);
        }
    }
    resonance::scaleTo(out, 0.6f);
    return out;
}

Samples drums(int section, std::uint32_t seed) {
    const Cue &cue = cueOf(section);
    Samples out(frames(kSection + kTail), 0.0f);
    Dice dice(seed);
    const auto bars = chordsOf(section);
    if (cue.drums == 0) {
        lay(out, resonance::colossus(seed), section % 2 == 0 ? 0 : 4 * kBar, 0.5f);
        lay(out, resonance::rise(static_cast<float>(kBar * 1.5), seed + 1), 6.5 * kBar, 0.35f);
        resonance::scaleTo(out, 0.34f);
        return out;
    }
    constexpr std::array<std::array<const char *, 2>, 6> patterns{{
        {"................", "................"},
        {"x.......x.......", "................"},
        {"x..x..x.x..x..xx", "....x.......x..x"},
        {"x..xx..xx..xx.xx", "..x...x...x..x.x"},
        {"x.....x...x.x...", "......x......xxx"},
        {"x...............", "............x.xx"},
    }};
    const auto &pattern = patterns[static_cast<std::size_t>(cue.drums)];
    std::array<Samples, 4> low, middle;
    for (std::size_t k = 0; k < low.size(); ++k) low[k] = resonance::taiko(48 + static_cast<float>(k) * 1.2f, 0.7f + 0.3f * cue.force, dice.next());
    for (std::size_t k = 0; k < middle.size(); ++k) middle[k] = resonance::taiko(78 + static_cast<float>(k) * 3, 0.7f, dice.next());
    for (int b = 0; b < kSectionBars; ++b) {
        const bool last = b == kSectionBars - 1;
        const float build = 0.8f + 0.2f * static_cast<float>(b) / (kSectionBars - 1);
        if (cue.drums >= 4) lay(out, resonance::taiko(resonance::hertz(bars[static_cast<std::size_t>(b)].root + 12), 1.0f, dice.next()), b * kBar, 0.8f);
        for (int k = 0; k < (last && cue.force > 0.7f ? 15 : 16); ++k) {
            const double at = (b + k / 16.0) * kBar + dice.range(0, 0.006f);
            const auto step = static_cast<std::size_t>(k);
            if (pattern[0][step] == 'x') lay(out, low[dice.next() % low.size()], at, build * (k == 0 ? 1.0f : dice.range(0.55f, 0.8f)));
            if (pattern[1][step] == 'x') lay(out, middle[dice.next() % middle.size()], at, build * dice.range(0.4f, 0.6f));
            if (last && k >= 8 && cue.drums != 1) lay(out, middle[dice.next() % middle.size()], at, 0.3f + 0.06f * static_cast<float>(k - 8));
        }
    }
    if (cue.drums > 1) {
        lay(out, resonance::colossus(dice.next()), 0, 1.1f);
        lay(out, resonance::colossus(dice.next()), 4 * kBar, 0.8f);
    }
    if (section < kSections - 1) lay(out, resonance::rise(static_cast<float>(kBar), dice.next()), 7 * kBar, 0.4f);
    resonance::scaleTo(out, 0.35f + 0.5f * cue.force);
    return out;
}

Samples high(int section, std::uint32_t seed) {
    const Cue &cue = cueOf(section);
    if (cue.drums != 2 && cue.drums != 3 && cue.drums != 4) return {};
    Samples out(frames(kSection + kTail), 0.0f);
    Dice dice(seed);
    std::array<Samples, 6> small, snares;
    for (Samples &s : small) s = resonance::shime(dice.next());
    for (Samples &s : snares) s = resonance::snare(dice.next());
    const char *march = "x.xxx.x.x.xxx.xx", *drive = "x.xxx.xxx.xxxxxx";
    for (int b = 0; b < kSectionBars; ++b) {
        for (int k = 0; k < 16; ++k) {
            const double at = (b + k / 16.0) * kBar + dice.range(0, 0.005f);
            const float grow = 0.55f + 0.45f * static_cast<float>(b * 16 + k) / (kSectionBars * 16);
            const char step = (cue.drums == 3 ? drive : march)[k];
            if (step == 'x') lay(out, snares[dice.next() % snares.size()], at, grow * (k % 4 == 0 ? 0.62f : dice.range(0.22f, 0.36f)));
            if (cue.drums == 3 && k % 2 == 0) lay(out, small[dice.next() % small.size()], at, grow * dice.range(0.3f, 0.5f));
        }
        if (b == 3 || b == 7)
            for (int k = 0; k < 16; ++k) lay(out, snares[dice.next() % snares.size()], (b + 0.5 + k / 32.0) * kBar, 0.1f + 0.03f * static_cast<float>(k));
    }
    resonance::scaleTo(out, 0.16f + 0.2f * cue.force);
    return out;
}

Samples metal(int section, std::uint32_t seed) {
    const Cue &cue = cueOf(section);
    if (!cue.braam && !cue.tamtam && !cue.bells) return {};
    Samples out(frames(kSection + kTail), 0.0f);
    Dice dice(seed);
    const auto bars = chordsOf(section);
    if (cue.braam) {
        for (const int b : {0, 4}) lay(out, resonance::braam(bars[static_cast<std::size_t>(b)].root, static_cast<float>(kBar * 1.7), dice.next()), b * kBar, 0.9f);
        if (cue.force > 0.9f) lay(out, resonance::braam(bars[6].root, static_cast<float>(kBar * 1.9), dice.next()), 6 * kBar, 0.9f);
    }
    if (cue.tamtam) lay(out, resonance::tamtam(9, dice.next()), 0, 0.5f);
    if (cue.bells) {
        const int per = cue.force > 0.5f ? 8 : 4;
        for (int b = section == 0 ? 2 : 0; b < kSectionBars; ++b) {
            const Chord &chord = bars[static_cast<std::size_t>(b)];
            for (int k = 0; k < per; ++k) {
                const int pitch = chord.notes[static_cast<std::size_t>((k * (per == 8 ? 3 : 1) + b) % 4)] + (k % 4 == 3 ? 36 : 24);
                lay(out, resonance::bell(resonance::hertz(pitch), per == 8 ? 1.8f : 3.2f, dice.next()), (b + static_cast<double>(k) / per) * kBar + dice.range(0, 0.02f), dice.range(0.10f, 0.2f));
            }
        }
    }
    resonance::scaleTo(out, cue.braam ? 0.6f : 0.3f);
    return out;
}

Samples organ(int section, std::uint32_t seed) {
    const Cue &cue = cueOf(section);
    if (cue.organ <= 0) return {};
    Samples out(frames(kSection + kTail), 0.0f);
    Dice dice(seed);
    const auto bars = chordsOf(section);
    const float full = cue.organ;
    const std::array<std::pair<float, float>, 8> ranks{{{1, 1.0f}, {2, 0.62f}, {3, 0.26f * full}, {4, 0.42f * full}, {5, 0.12f * full}, {6, 0.2f * full}, {8, 0.24f * full * full}, {0.5f, 0.4f}}};
    const auto pipe = [&](int pitch, double at, double length, float level) {
        const std::size_t first = frames(at), count = std::min(frames(length + 0.5), out.size() - std::min(first, out.size()));
        for (const auto &[ratio, strength] : ranks) {
            const float hz = resonance::hertz(pitch) * ratio * (1 + 0.0012f * dice.gauss());
            if (hz > 9000 || hz < 24) continue;
            const float step = hz / kRate, speak = 0.035f + 0.05f / ratio;
            float phase = dice.unit();
            for (std::size_t i = 0; i < count; ++i) {
                const float t = static_cast<float>(i) / kRate, left = static_cast<float>(length) - t;
                const float shape = std::min(1.0f, t / speak) * (left > 0 ? 1.0f : std::exp(left / 0.12f));
                phase += step;
                phase -= std::floor(phase);
                out[first + i] += std::sin(phase * resonance::kTurn) * strength * level * shape;
            }
        }
    };
    for (int b = 0; b < kSectionBars; ++b) {
        const Chord &chord = bars[static_cast<std::size_t>(b)];
        for (int note : chord.notes) pipe(note, b * kBar, kBar * 0.99, 0.5f);
        pipe(chord.root, b * kBar, kBar * 0.99, 0.9f);
        if (full > 0.6f)
            for (int note : chord.notes) pipe(note + 12, b * kBar, kBar * 0.99, 0.3f);
    }
    resonance::scaleTo(out, 0.2f + 0.4f * full);
    swell(out, section == 0 ? 0.2f : 0.8f, 1);
    return out;
}

Samples flight(int section, std::uint32_t seed) {
    const Cue &cue = cueOf(section);
    if (!cue.runs) return {};
    Samples out(frames(kSection + kTail), 0.0f);
    Dice dice(seed);
    const auto bars = chordsOf(section);
    for (const int b : {1, 3, 5, 7}) {
        const Chord &chord = bars[static_cast<std::size_t>(b)];
        std::vector<int> ladder;
        for (int octave = 0; octave < 3; ++octave)
            for (int note : chord.notes) ladder.push_back((note - chord.root) % 12 + chord.root + 24 + octave * 12);
        std::sort(ladder.begin(), ladder.end());
        ladder.erase(std::unique(ladder.begin(), ladder.end()), ladder.end());
        const int count = b == 7 ? 16 : 8;
        for (int k = 0; k < count; ++k) {
            const auto step = static_cast<std::size_t>(k) * ladder.size() / static_cast<std::size_t>(count);
            lay(out, resonance::bowed(ladder[step], 0.13f, dice.next()), (b + 1 - static_cast<double>(count - k) / 16.0) * kBar + dice.range(0, 0.006f), 0.4f + 0.6f * static_cast<float>(k) / static_cast<float>(count));
        }
    }
    resonance::scaleTo(out, 0.3f + 0.2f * cue.force);
    return out;
}

std::vector<Sung> stabs(int section, int voice, int shift) {
    std::vector<Sung> out;
    const auto bars = chordsOf(section);
    for (int b = 0; b < kSectionBars; ++b) {
        const Chord &chord = bars[static_cast<std::size_t>(b)];
        const int pitch = voice < 0 ? chord.root : chord.notes[static_cast<std::size_t>(voice)];
        for (const auto &[beat, length] : {std::pair{0.0, 0.8}, {1.5, 0.35}, {2.0, 0.35}, {3.0, 0.8}})
            if (b % 2 == 0 || beat < 2.5) out.push_back({b * kBar + beat * kBeat, length * kBeat, pitch + shift, Vowel::Ah, beat == 0 ? 1.0f : 0.8f});
    }
    return out;
}

}

float forceOf(int section) { return section < 0 || section >= kSections ? 0.0f : cueOf(section).force; }

Seat seatOf(int part) {
    constexpr std::array<Seat, kParts> seats{{{0, -0.6f, -4, 0.5f}, {-2.2f, -0.2f, -3.6f, 0.42f}, {-3.4f, 0, -2.6f, 0.5f}, {-3.0f, 0.4f, -3.0f, 0.6f}, {3.0f, 0.3f, -3.2f, 0.62f}, {2.2f, 0.1f, -3.9f, 0.5f}, {-2.6f, 1.2f, 3.2f, 0.6f},
                                              {2.6f, 1.0f, 3.4f, 0.5f}, {0, -0.4f, -4.4f, 0.85f}, {1.4f, 0.2f, -4.2f, 0.5f}, {3.4f, 0.8f, -2.4f, 0.5f}, {0, 3.0f, -3.2f, 0.42f}, {-1.4f, 0.6f, -4.0f, 0.4f}, {0.6f, 1.0f, -3.4f, 0.55f}}};
    return seats[static_cast<std::size_t>(std::clamp(part, 0, kParts - 1))];
}

Samples stem(int section, int part) {
    if (section < 0 || section >= kSections || part < 0 || part >= kParts) return {};
    const std::uint32_t seed = static_cast<std::uint32_t>(section * 97 + part * 13 + 5);
    const Cue &cue = cueOf(section);
    const float force = cue.force;
    const bool grand = force >= 0.9f;
    const double whole = kSection + kTail;
    const auto mixed = [&](const std::vector<Samples> &list, float peak) {
        Samples out(frames(whole), 0.0f);
        for (const Samples &s : list) lay(out, s, 0, 1);
        resonance::scaleTo(out, peak);
        return out;
    };
    const bool tall = cue.tune == 4 || cue.tune == 9;
    switch (static_cast<Part>(part)) {
    case Part::Deep:
        return deep(section, seed);
    case Part::Pulse:
        return pulse(section, seed);
    case Part::Strings: {
        std::vector<Samples> list;
        for (int v = 0; v < 3; ++v) list.push_back(resonance::legato(inner(section, v, 0, Vowel::Ah), 5, whole, seed + static_cast<std::uint32_t>(v)));
        if (force > 0.7f) list.push_back(resonance::legato(tune(section, tall ? -12 : 0, Vowel::Ah), 5, whole, seed + 6));
        Samples out = mixed(list, 0.3f + 0.2f * force);
        swell(out, section == 0 ? 0.35f : 0.8f, 1);
        return out;
    }
    case Part::Violins: {
        if (!cue.violins) return {};
        std::vector<Samples> list{resonance::legato(tune(section, tall ? 0 : 12, Vowel::Ah), force < 0.5f ? 3 : 9, whole, seed)};
        if (force > 0.5f) list.push_back(resonance::legato(tune(section, tall ? -12 : 0, Vowel::Ah), 6, whole, seed + 3));
        return mixed(list, 0.3f + 0.3f * force);
    }
    case Part::Horns:
        if (!cue.horns) return {};
        return mixed({resonance::horns(tune(section, tall ? -12 : 0, Vowel::Ah), grand ? 6 : 4, 0.3f + 0.4f * force, whole, seed), resonance::horns(inner(section, 0, 0, Vowel::Ah), 3, 0.3f + 0.3f * force, whole, seed + 5)},
                     0.3f + 0.45f * force);
    case Part::Brass:
        if (!cue.brass) return {};
        return mixed({resonance::horns(stabs(section, -1, 0), 3, 0.95f, whole, seed), resonance::horns(stabs(section, 0, 0), 3, 0.9f, whole, seed + 1), resonance::horns(stabs(section, 2, 0), 3, 0.9f, whole, seed + 2)}, 0.25f + 0.4f * force);
    case Part::Women: {
        if (cue.choir == 0) return {};
        const Vowel vowel = cue.choir == 1 ? Vowel::Oo : Vowel::Ah;
        if (cue.choir == 3) return mixed({resonance::choir(chant(section, 3, 0), Voice::Soprano, 7, whole, seed), resonance::choir(chant(section, 2, 0), Voice::Alto, 6, whole, seed + 7)}, 0.3f + 0.3f * force);
        Samples out = mixed({resonance::choir(tune(section, 0, vowel), Voice::Soprano, force < 0.4f ? 4 : 8, whole, seed), resonance::choir(inner(section, 2, 0, vowel), Voice::Alto, 6, whole, seed + 7)}, 0.3f + 0.35f * force);
        if (section == 0) swell(out, 0.5f, 1);
        return out;
    }
    case Part::Men: {
        if (cue.choir == 0 || (cue.choir == 1 && force < 0.4f)) return {};
        if (cue.choir == 3) return mixed({resonance::choir(chant(section, 1, 0), Voice::Tenor, 7, whole, seed), resonance::choir(chant(section, 0, -12), Voice::Bass, 7, whole, seed + 9)}, 0.35f + 0.3f * force);
        const Vowel vowel = cue.choir == 1 ? Vowel::Oh : Vowel::Ah;
        return mixed({resonance::choir(inner(section, 1, 0, vowel), Voice::Tenor, 7, whole, seed), resonance::choir(inner(section, 0, 0, vowel), Voice::Bass, 7, whole, seed + 9)}, 0.25f + 0.35f * force);
    }
    case Part::Drums:
        return drums(section, seed);
    case Part::High:
        return high(section, seed);
    case Part::Metal:
        return metal(section, seed);
    case Part::Organ:
        return organ(section, seed);
    case Part::Flight:
        return flight(section, seed);
    case Part::Solo: {
        if (!cue.solo) return {};
        Samples out = resonance::choir(tune(section, section == 0 ? 12 : 0, Vowel::Ah), Voice::Soprano, 1, whole, seed);
        resonance::scaleTo(out, 0.5f);
        return out;
    }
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
