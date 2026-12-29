#include "longlight.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>

namespace starfarer {

namespace {

int letter(char c) {
    switch (c) {
    case 'C': return 0;
    case 'D': return 2;
    case 'E': return 4;
    case 'F': return 5;
    case 'G': return 7;
    case 'A': return 9;
    default: return 11;
    }
}

int tone(const std::string &text, std::size_t &at) {
    int pc = letter(text[at++]);
    while (at < text.size() && (text[at] == '#' || text[at] == 'b')) pc += text[at++] == '#' ? 1 : -1;
    return (pc + 12) % 12;
}

struct Chord {
    int bass = 38;
    std::array<int, 4> voices{};
};

struct Page {
    std::array<Chord, kSectionBars * 2> chords;
    std::vector<Event> tune;
};

struct Text {
    const char *chords;
    const char *tune;
};

constexpr std::array<Text, 16> kTexts{{
    {"Dm Dm/C Bb F/A Gm Dm/F Gm/Bb Asus4|A",
     "A4:1 D5:2 E5:1 F5:3 E5:1 D5:3 C5:1 C5:2 A4:2 Bb4:1 D5:2 C5:1 A4:3 F4:1 G4:1 Bb4:2 D5:1 D5:2 C#5:2"},
    {"Dm9 Bbmaj7 F C/E Dm Bbmaj7 Gm7 A",
     "F5:3 E5:1 D5:2 A5:2 A5:1.5 G5:.5 F5:1 C5:1 G5:3 E5:1 F5:1 E5:1 D5:1 A4:1 D5:3 C5:1 Bb4:1 D5:1 F5:1 G5:1 E5:3 C#5:1"},
    {"D A/C# Bm F#m G D/F# Em7 Asus4|A",
     "F#5:2 D5:1 A4:1 E5:3 A4:1 D5:1.5 E5:.5 F#5:1 B5:1 A5:3 F#5:1 G5:2 B4:1 D5:1 A5:1 F#5:2 D5:1 E5:1 G5:2 F#5:1 E5:3 C#5:1"},
    {"G A Bm Bm/A G A D D",
     "B4:1 D5:2 G5:1 A5:3 E5:1 F#5:1.5 E5:.5 D5:1 F#5:1 B5:3 A5:1 G5:1 A5:1 B5:1 D6:1 C#6:2 A5:1 E5:1 F#5:1 A5:3 D6:4"},
    {"Dm Dm Bb/D Bb/D Gm/D Gm/D A/C# A",
     "D5:1.5 D5:.5 A5:2 A5:1 G5:1 F5:1 E5:1 F5:1.5 F5:.5 Bb5:2 Bb5:1 A5:1 F5:2 G5:1.5 G5:.5 D6:2 D6:1 C6:1 Bb5:1 G5:1 A5:2 E5:2 E5:1 A5:1 C#6:2"},
    {"Dm F Gm Bb Dm F Eb A",
     "D5:1.5 C5:.5 A4:2 C5:1.5 A4:.5 F4:2 Bb4:1 A4:1 G4:1 Bb4:1 D5:3 F5:1 A5:1.5 G5:.5 F5:1 D5:1 C5:2 F5:2 G5:2 Bb4:1 Eb5:1 E5:2 C#5:2"},
    {"D Dmaj7/C# G/B G D/F# G Em7 A",
     "A4:1 F#5:2 E5:1 D5:1 C#5:2 A4:1 B4:1 D5:2 G4:1 B4:3 A4:1 A4:1 F#5:2 A5:1 G5:1 D5:2 B4:1 G4:1 B4:1 E5:2 C#5:3 A4:1"},
    {"Dmaj7 E/D Dmaj7 E/D Bm7 Gmaj7 Em9 A",
     "F#5:4 G#5:3 E5:1 A5:4 B5:3 G#5:1 F#5:3 D5:1 D5:2 F#5:2 G5:1 F#5:1 E5:1 B4:1 C#5:4"},
    {"Bb C Am Dm Bb C F F/E",
     "D5:2 F5:2 E5:1 D5:1 C5:1 G5:1 E5:3 C5:1 D5:1 F5:1 A5:2 Bb5:1 A5:1 F5:1 D5:1 E5:1 G5:2 C5:1 A5:3 G5:1 F5:3 C5:1"},
    {"Bb C A/C# Dm Gm7 C Fmaj7 A",
     "F5:1 D5:1 F5:2 G5:1 E5:1 G5:2 A5:3 G5:.5 E5:.5 F5:2 D5:1 A4:1 Bb4:1 D5:1 G5:2 E5:1 C5:1 G5:1 Bb5:1 A5:3 E5:1 C#5:2 E5:2"},
    {"F C/E Dm Bb F/A Gm7 Csus4|C F",
     "A4:2 C5:1 F5:1 E5:2 G4:1 C5:1 D5:1 F5:1 A4:2 Bb4:2 D5:2 C5:2 A4:1 F5:1 D5:1 Bb4:1 G4:1 F5:1 F5:2 E5:2 F5:4"},
    {"Dm Bb F C Dm Bb Gm|C A",
     "D5:1 A4:1 D5:1 F5:1 F5:3 D5:1 C5:1 F5:1 A5:2 G5:3 E5:1 F5:1 D5:1 F5:1 A5:1 Bb5:3 A5:1 G5:1 Bb5:1 G5:1 E5:1 A5:2 E5:1 C#5:1"},
    {"Dm F#m Dm F#m Bb Dm/A Gm A",
     "F5:4 C#5:3 A4:1 D5:2 F5:2 A5:3 F#5:1 D5:2 F5:1 Bb5:1 A5:3 F5:1 G5:1 D5:1 Bb4:2 C#5:4"},
    {"Bb F/A Gm F Eb Bb/D C Asus4|A",
     "D5:2 Bb4:1 F5:1 C5:3 A4:1 Bb4:1 D5:1 G5:2 F5:2 A5:2 G5:2 Eb5:1 Bb5:1 F5:2 D5:1 F5:1 G5:1 E5:1 C5:1 E5:1 D5:2 C#5:2"},
    {"D G/D D A/C# Bm G D/A A",
     "A4:1 D5:2 F#5:1 G5:3 B4:1 F#5:2 A5:2 E5:3 C#5:1 D5:1 F#5:1 B5:2 B5:1 A5:1 G5:1 D5:1 F#5:2 A5:1 F#5:1 E5:4"},
    {"G D/F# Em7 D/A G A D D",
     "B4:1 D5:1 G5:2 F#5:2 D5:2 E5:1 G5:1 B5:2 A5:2 F#5:2 G5:1 B5:1 A5:1 G5:1 E5:2 C#5:2 D5:4 D5:4"},
}};

std::array<int, 4> voiced(std::vector<int> pcs, std::array<int, 4> before) {
    constexpr std::array<int, 4> low{48, 53, 57, 62}, high{60, 65, 70, 76};
    while (pcs.size() < 4) pcs.push_back(pcs[0]);
    if (pcs.size() > 4) pcs.erase(pcs.begin());
    std::sort(pcs.begin(), pcs.end());
    std::array<int, 4> best = before;
    int least = std::numeric_limits<int>::max();
    do {
        std::array<int, 4> made{};
        int cost = 0;
        for (std::size_t v = 0; v < 4; ++v) {
            int near = 0, gap = 99;
            for (int p = low[v]; p <= high[v]; ++p)
                if (p % 12 == pcs[v] && std::abs(p - before[v]) < gap) {
                    near = p;
                    gap = std::abs(p - before[v]);
                }
            made[v] = near;
            cost += gap * gap + gap;
        }
        for (std::size_t v = 1; v < 4; ++v)
            if (made[v] - made[v - 1] < 2) cost += 60;
        if (cost < least) {
            least = cost;
            best = made;
        }
    } while (std::next_permutation(pcs.begin(), pcs.end()));
    return best;
}

Chord chord(const std::string &name, std::array<int, 4> before) {
    std::size_t at = 0;
    const int root = tone(name, at);
    const std::size_t slash = name.find('/');
    const std::string kind = name.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
    std::vector<int> steps;
    if (kind == "m") steps = {0, 3, 7};
    else if (kind == "m7") steps = {0, 3, 7, 10};
    else if (kind == "m9") steps = {0, 2, 3, 7};
    else if (kind == "maj7") steps = {0, 4, 7, 11};
    else if (kind == "sus4") steps = {0, 5, 7};
    else steps = {0, 4, 7};
    std::vector<int> pcs;
    for (int s : steps) pcs.push_back((root + s) % 12);
    int bass = root;
    if (slash != std::string::npos) {
        std::size_t k = slash + 1;
        bass = tone(name, k);
    }
    Chord c;
    c.bass = 28 + (bass - 28 % 12 + 12) % 12;
    c.voices = voiced(pcs, before);
    return c;
}

const Page &pageOf(int index) {
    static const std::array<Page, kTexts.size()> pages = [] {
        std::array<Page, kTexts.size()> made;
        for (std::size_t p = 0; p < kTexts.size(); ++p) {
            std::istringstream words(kTexts[p].chords);
            std::string word;
            std::array<int, 4> before{50, 57, 62, 65};
            for (std::size_t bar = 0; bar < kSectionBars && words >> word; ++bar) {
                const std::size_t cut = word.find('|');
                made[p].chords[bar * 2] = chord(word.substr(0, cut), before);
                before = made[p].chords[bar * 2].voices;
                made[p].chords[bar * 2 + 1] = cut == std::string::npos ? made[p].chords[bar * 2] : chord(word.substr(cut + 1), before);
                before = made[p].chords[bar * 2 + 1].voices;
            }
            std::istringstream notes(kTexts[p].tune);
            float beat = 0;
            while (notes >> word) {
                std::size_t at = 0;
                const int pc = tone(word, at), octave = word[at] - '0';
                const float length = std::strtof(word.c_str() + word.find(':') + 1, nullptr);
                Event e;
                e.start = beat;
                e.length = length;
                e.pitch = static_cast<float>(12 * (octave + 1) + pc);
                e.level = 0.8f + 0.2f * std::min(length / 3, 1.0f);
                made[p].tune.push_back(e);
                beat += length;
            }
        }
        return made;
    }();
    return pages[static_cast<std::size_t>(index)];
}

enum Lead { First = 1, Second = 2, Cello = 4, Horn = 8, Choir = 16, Voice = 32, SoloString = 64, Keys = 128, Trumpet = 256 };

struct Cue {
    int page;
    float force;
    int lead;
    int strings;
    int choir;
    float organ;
    int pulse, drums, harp, keys;
    bool bells;
    int horns, brass;
    bool braam, tamtam;
};

enum Scene { Dawn, Farewell, Flight, Wonder, Giant, Elegy, Tempest, Cathedral, Void, Ascent, Triumph, Nocturne, March, Lament, Homecoming };

constexpr std::array<std::array<Cue, 2>, 15> kScenes{{
    {{{6, 0.24f, Keys, 1, 0, 0, 0, 0, 0, 1, true, 0, 0, false, false}, {2, 0.60f, First | Horn, 2, 1, 0.2f, 0, 1, 1, 0, true, 2, 0, false, false}}},
    {{{0, 0.32f, SoloString, 1, 0, 0, 0, 0, 2, 0, false, 0, 0, false, false}, {1, 0.62f, First | Second, 2, 1, 0.2f, 8, 1, 1, 0, false, 1, 0, false, false}}},
    {{{11, 0.80f, Horn | Cello, 2, 0, 0, 16, 3, 0, 0, false, 2, 1, false, false}, {5, 0.95f, First | Second | Horn, 2, 3, 0.3f, 16, 3, 0, 0, false, 2, 2, true, true}}},
    {{{7, 0.38f, First, 1, 1, 0.15f, 0, 0, 1, 0, true, 0, 0, false, false}, {13, 0.76f, First | Second | Choir, 2, 3, 0.4f, 8, 2, 1, 0, true, 1, 1, false, false}}},
    {{{4, 0.72f, Cello | Horn, 3, 0, 0.5f, 8, 5, 0, 0, false, 2, 1, true, true}, {12, 0.95f, Choir | First, 2, 3, 0.8f, 8, 5, 0, 0, true, 1, 1, true, true}}},
    {{{8, 0.34f, Voice, 1, 0, 0.15f, 0, 0, 1, 0, false, 0, 0, false, false}, {9, 0.72f, First | Second | Choir, 2, 2, 0.35f, 8, 1, 1, 0, false, 1, 0, false, false}}},
    {{{5, 0.90f, Horn | Trumpet, 3, 4, 0.2f, 16, 3, 0, 0, false, 2, 2, true, false}, {11, 1.00f, First | Second | Choir | Horn, 2, 3, 0.4f, 16, 4, 0, 0, false, 2, 2, true, true}}},
    {{{10, 0.55f, Choir, 0, 2, 0.75f, 0, 0, 0, 0, true, 0, 0, false, false}, {3, 0.94f, First | Second | Choir, 2, 3, 1.0f, 8, 2, 1, 0, true, 1, 1, false, true}}},
    {{{12, 0.20f, Voice, 0, 0, 0.2f, 0, 0, 0, 0, true, 0, 0, false, false}, {0, 0.42f, Second | SoloString, 1, 1, 0.2f, 0, 0, 2, 0, false, 0, 0, false, false}}},
    {{{13, 0.58f, Cello | Second, 2, 1, 0.3f, 8, 1, 1, 0, false, 1, 0, false, false}, {3, 0.92f, First | Second | Horn | Choir, 2, 3, 0.7f, 16, 2, 1, 0, true, 2, 1, false, true}}},
    {{{2, 0.86f, First | Horn | Second, 2, 2, 0.4f, 16, 4, 1, 0, false, 2, 1, false, true}, {3, 1.00f, First | Second | Choir | Trumpet, 2, 3, 0.9f, 16, 4, 1, 0, true, 1, 1, false, true}}},
    {{{1, 0.28f, Keys, 1, 0, 0, 0, 0, 0, 1, false, 0, 0, false, false}, {8, 0.60f, First | Cello, 2, 1, 0.2f, 0, 1, 1, 2, false, 1, 0, false, false}}},
    {{{4, 0.70f, Horn, 3, 0, 0, 16, 2, 0, 0, false, 2, 2, false, false}, {11, 0.94f, First | Second | Trumpet, 2, 4, 0.2f, 16, 3, 0, 0, false, 1, 2, true, true}}},
    {{{0, 0.40f, Voice | SoloString, 1, 1, 0.2f, 0, 0, 2, 0, false, 0, 0, false, false}, {9, 0.86f, First | Second | Cello, 2, 3, 0.5f, 8, 4, 1, 0, false, 1, 1, false, true}}},
    {{{14, 0.70f, First | Second | Choir, 2, 2, 0.45f, 8, 2, 1, 0, true, 1, 0, false, true}, {15, 0.42f, SoloString | Voice, 1, 1, 0.45f, 0, 0, 1, 1, true, 0, 0, false, false}}},
}};

struct Setting {
    Scene scene;
    int key;
};

constexpr std::array<Setting, kPlaces> kSettings{{
    {Dawn, 0},       {Nocturne, 0},  {Ascent, 1},     {Flight, 0},     {Triumph, 0},   {Farewell, 0},  {March, 0},      {Void, 2},
    {Giant, 0},      {Tempest, 1},   {Wonder, -1},    {Cathedral, 2},  {Triumph, -1},  {Elegy, -1},    {Wonder, 1},     {Nocturne, 2},
    {Giant, -2},     {Void, 0},      {Lament, 1},     {March, 2},      {Farewell, -1}, {Ascent, 0},    {Flight, 1},     {Elegy, 0},
    {Void, 3},       {Triumph, 1},   {March, -1},     {Wonder, 2},     {Ascent, -2},   {Lament, 0},    {Dawn, 2},       {Wonder, 0},
    {Giant, 1},      {Lament, -2},   {Flight, -1},    {Cathedral, 0},  {Nocturne, 1},  {Flight, 2},    {Elegy, 1},      {Triumph, 2},
    {Lament, -1},    {Tempest, 0},   {March, 1},      {Cathedral, 1},  {Ascent, 1},    {Dawn, -1},     {Farewell, 2},   {Triumph, 0},
    {Elegy, 2},      {Void, -1},     {Lament, 2},     {Farewell, 1},   {Dawn, 1},      {Tempest, 2},   {Giant, -1},     {Nocturne, -1},
    {Cathedral, -1}, {Tempest, -1},  {Wonder, 1},     {Giant, 2},      {Cathedral, 3}, {Flight, 0},    {Elegy, -2},     {Dawn, 0},
    {Triumph, 1},    {Farewell, 0},  {Void, 1},       {March, 0},      {Tempest, 1},   {Giant, 0},     {Ascent, 2},     {Homecoming, 0},
}};

const Cue &cueOf(int section) { return kScenes[static_cast<std::size_t>(kSettings[static_cast<std::size_t>(section / 2)].scene)][static_cast<std::size_t>(section % 2)]; }

using Line = std::vector<Event>;

struct Book {
    const Cue &cue;
    const Page &page;
    float key;
    int section;
    std::uint32_t dice;

    explicit Book(int s) : cue(cueOf(s)), page(pageOf(cue.page)), key(static_cast<float>(kSettings[static_cast<std::size_t>(s / 2)].key)), section(s), dice(static_cast<std::uint32_t>(s * 7919 + 17)) {}

    float roll() {
        dice ^= dice << 13;
        dice ^= dice >> 17;
        dice ^= dice << 5;
        return static_cast<float>(dice >> 8) / 16777216.0f;
    }

    const Chord &at(int half) const { return page.chords[static_cast<std::size_t>(std::clamp(half, 0, kSectionBars * 2 - 1))]; }

    Line tune(float low, float high, int vowel = 2) const {
        Line out = page.tune;
        float most = 0, least = 200;
        for (Event &e : out) {
            e.pitch += key;
            most = std::max(most, e.pitch);
            least = std::min(least, e.pitch);
        }
        float shift = 0;
        while (most + shift > high) shift -= 12;
        while (least + shift < low && most + shift + 12 <= high) shift += 12;
        for (Event &e : out) {
            e.pitch += shift;
            e.vowel = vowel;
        }
        return out;
    }

    Line voice(int v, float shift = 0, float level = 0.8f, int vowel = 2, Stroke stroke = Stroke::None) const {
        Line out;
        for (int half = 0; half < kSectionBars * 2; ++half) {
            const float pitch = static_cast<float>(at(half).voices[static_cast<std::size_t>(v)]) + key + shift;
            if (!out.empty() && out.back().pitch == pitch && half % 4 != 0) out.back().length += 2;
            else out.push_back({static_cast<float>(half * 2), 2, pitch, level, vowel, stroke});
        }
        return out;
    }

    Line bass(float shift, float level = 0.9f, int vowel = 2) const {
        Line out;
        for (int half = 0; half < kSectionBars * 2; ++half) {
            const float pitch = static_cast<float>(at(half).bass) + key + shift;
            if (!out.empty() && out.back().pitch == pitch) out.back().length += 2;
            else out.push_back({static_cast<float>(half * 2), 2, pitch, level, vowel, Stroke::None});
        }
        return out;
    }

    Line counter() const {
        Line out;
        for (int bar = 0; bar < kSectionBars; ++bar) {
            const Chord &c = at(bar * 2), &n = at(bar * 2 + 2);
            const int a = c.voices[static_cast<std::size_t>(bar % 2)], goal = n.voices[static_cast<std::size_t>((bar + 1) % 2)];
            int b = c.voices[static_cast<std::size_t>(1 + bar % 2)];
            for (int v : c.voices)
                if (v != a && std::abs(v - goal) <= std::abs(b - goal)) b = v;
            const float beat = static_cast<float>(bar * 4);
            out.push_back({beat, bar % 2 == 0 ? 2.0f : 1.0f, static_cast<float>(a) + key, 0.85f, 2, Stroke::None});
            out.push_back({beat + (bar % 2 == 0 ? 2.0f : 1.0f), bar % 2 == 0 ? 2.0f : 3.0f, static_cast<float>(b) + key, 0.8f, 2, Stroke::None});
        }
        return out;
    }

    Line chant(int v, float shift) const {
        Line out;
        for (int bar = 0; bar < kSectionBars; ++bar) {
            int k = 0;
            for (const auto &[beat, length] : {std::pair{0.0f, 0.9f}, {1.0f, 0.45f}, {1.5f, 0.45f}, {2.0f, 0.9f}, {3.0f, 0.45f}, {3.5f, 0.45f}}) {
                const Chord &c = at(bar * 2 + (beat >= 2 ? 1 : 0));
                const float pitch = static_cast<float>(v < 0 ? c.bass + 12 : c.voices[static_cast<std::size_t>(v)]) + key + shift;
                out.push_back({static_cast<float>(bar * 4) + beat, length, pitch, beat == 0 ? 1.0f : 0.78f, k++ % 3 == 0 ? 2 : 1, Stroke::None});
            }
        }
        return out;
    }
};

Line pattern(Book &book, bool right) {
    Line out;
    const Cue &cue = book.cue;
    if (cue.drums == 0) return out;
    constexpr std::array<std::array<const char *, 2>, 6> beats{{
        {"................", "................"},
        {"x...............", "........x......."},
        {"x..x..x.x..x..xx", "....x..x....x..x"},
        {"x..xx..xx..xx.xx", "..x...x...x..x.x"},
        {"x.....x...x.x...", "...x..x.x....xxx"},
        {"x...............", "............x.xx"},
    }};
    const char *row = beats[static_cast<std::size_t>(cue.drums)][right ? 1 : 0];
    for (int bar = 0; bar < kSectionBars; ++bar) {
        const bool last = bar == kSectionBars - 1;
        const float build = 0.8f + 0.2f * static_cast<float>(bar) / (kSectionBars - 1);
        for (int k = 0; k < 16; ++k) {
            const float beat = static_cast<float>(bar * 4) + static_cast<float>(k) / 4;
            float level = row[k] == 'x' ? build * (k == 0 ? 1.0f : 0.55f + 0.3f * book.roll()) : 0;
            if (last && cue.drums > 1 && k >= 8 && (k % 2 == 1) == right) level = std::max(level, 0.4f + 0.07f * static_cast<float>(k - 8));
            if (level > 0) out.push_back({beat + 0.015f * book.roll(), 1, (right ? 64.0f : 50.0f) + 6 * book.roll(), level, 0, Stroke::Taiko});
        }
        if (cue.drums > 2 && bar % 4 == 0 && !right) out.push_back({static_cast<float>(bar * 4), 1, 40, 0.9f, 0, Stroke::Colossus});
    }
    return out;
}

Line pulse(Book &book, bool right) {
    Line out;
    const Cue &cue = book.cue;
    if (cue.pulse == 0) return out;
    constexpr std::array<std::array<int, 16>, 4> figures{{
        {0, 2, 1, 2, 3, 2, 1, 2, 0, 2, 1, 2, 3, 2, 1, 3},
        {0, 1, 2, 3, 2, 1, 2, 3, 0, 1, 2, 3, 2, 3, 2, 1},
        {0, 0, 2, 0, 3, 0, 2, 0, 0, 0, 1, 0, 3, 2, 1, 2},
        {0, 3, 2, 3, 1, 3, 2, 3, 0, 3, 2, 3, 1, 3, 2, 1},
    }};
    const auto &figure = figures[static_cast<std::size_t>((book.section * 5 + book.section / 2) % 4)];
    for (int bar = 0; bar < kSectionBars; ++bar)
        for (int k = 0; k < cue.pulse; ++k) {
            const int step = cue.pulse == 16 ? k : k * 2;
            const bool mine = cue.pulse == 16 ? (step / 2) % 2 == (right ? 1 : 0) : k % 2 == (right ? 1 : 0);
            const Chord &c = book.at(bar * 2 + step / 8);
            const float accent = step % 8 == 0 ? 1.0f : step % 4 == 0 ? 0.8f : 0.55f, build = 0.75f + 0.25f * static_cast<float>(bar) / (kSectionBars - 1);
            const float pitch = static_cast<float>(c.voices[static_cast<std::size_t>(figure[static_cast<std::size_t>(step)])]) + book.key;
            if (mine) out.push_back({static_cast<float>(bar * 4) + static_cast<float>(step) / 4 + 0.012f * book.roll(), 0.42f * 16 / static_cast<float>(cue.pulse), pitch, accent * build, 0, Stroke::None});
            else if (cue.force > 0.85f && step % 4 == 0) out.push_back({static_cast<float>(bar * 4) + static_cast<float>(step) / 4, 0.4f, pitch + 12, 0.5f * accent * build, 0, Stroke::None});
        }
    return out;
}

}

int lanesOf(Track track) {
    switch (track) {
    case Track::Violins:
    case Track::SecondViolins:
    case Track::Violas:
    case Track::Cellos:
    case Track::Sopranos:
    case Track::Altos:
    case Track::OrganRight: return 2;
    case Track::Horns:
    case Track::Brass:
    case Track::Men:
    case Track::OrganLeft: return 3;
    default: return 1;
    }
}

std::vector<Event> written(int section, Track track, int lane) {
    if (section < 0 || section >= kSections) return {};
    Book book(section);
    book.dice += static_cast<std::uint32_t>(track) * 104729u + static_cast<std::uint32_t>(lane) * 1299709u;
    const Cue &cue = book.cue;
    const Stroke bow = cue.strings == 3 ? Stroke::Tremolo : Stroke::None;
    const int vowel = cue.choir == 1 ? 0 : cue.choir == 2 ? 1 : 2;
    const float soft = cue.strings == 1 ? 0.72f : 0.85f;
    switch (track) {
    case Track::Violins:
        if (cue.lead & First) return lane == 0 ? book.tune(62, 91) : cue.force > 0.7f ? book.tune(62, 79) : book.voice(3, 12, 0.5f);
        if (cue.strings == 0) return {};
        return lane == 0 ? book.voice(3, 12, soft * 0.8f, 2, bow) : cue.force > 0.5f ? book.voice(2, 12, soft * 0.7f, 2, bow) : Line{};
    case Track::SecondViolins:
        if (cue.lead & Second) return lane == 0 ? book.tune(57, 81) : book.voice(3, 0, 0.6f);
        if (cue.strings == 0) return {};
        return book.voice(lane == 0 ? 3 : 2, 0, soft, 2, bow);
    case Track::Violas:
        if (cue.strings == 0) return {};
        return book.voice(lane == 0 ? 1 : 2, 0, soft, 2, bow);
    case Track::Cellos:
        if (lane == 0 && (cue.lead & Cello)) return book.tune(43, 71);
        if (cue.strings == 0) return {};
        return lane == 0 ? book.counter() : book.voice(0, 0, soft);
    case Track::Basses:
        return cue.strings == 0 && cue.force < 0.5f ? Line{} : book.bass(0, cue.strings == 1 ? 0.7f : 0.95f);
    case Track::Horns:
        if (cue.horns == 0) return {};
        if (lane == 0) return cue.lead & Horn ? book.tune(48, 74) : book.voice(2, 0, 0.75f);
        return lane == 1 ? book.voice(1, 0, 0.7f) : book.voice(0, 0, 0.7f);
    case Track::Brass:
        if (lane == 0 && (cue.lead & Trumpet)) return book.tune(57, 81);
        if (cue.brass == 0) return {};
        if (cue.brass == 2) {
            Line out;
            for (int bar = 0; bar < kSectionBars; ++bar)
                for (const auto &[beat, length] : {std::pair{0.0f, 0.8f}, {1.5f, 0.35f}, {2.0f, 0.35f}, {3.0f, 0.8f}}) {
                    if (bar % 2 == 1 && beat > 2) continue;
                    const Chord &c = book.at(bar * 2 + (beat >= 2 ? 1 : 0));
                    const int pitch = lane == 0 ? c.voices[1] : lane == 1 ? c.voices[0] : c.bass + 12;
                    out.push_back({static_cast<float>(bar * 4) + beat, length, static_cast<float>(pitch) + book.key, beat == 0 ? 1.0f : 0.8f, 2, Stroke::None});
                }
            return out;
        }
        return lane == 0 ? book.voice(1, 0, 0.75f) : lane == 1 ? book.voice(0, 0, 0.8f) : book.bass(12, 0.9f);
    case Track::Sopranos:
        if (cue.choir == 0) return {};
        if (cue.choir == 4) return book.chant(lane == 0 ? 3 : 2, 0);
        if (cue.lead & Choir) return lane == 0 ? book.tune(60, 82, vowel) : book.voice(3, 0, 0.55f, vowel);
        return lane == 0 ? book.voice(3, 0, 0.8f, vowel) : book.voice(2, 0, 0.6f, vowel);
    case Track::Altos:
        if (cue.choir == 0) return {};
        if (cue.choir == 4) return book.chant(lane == 0 ? 2 : 1, 0);
        return book.voice(lane == 0 ? 2 : 1, 0, 0.75f, vowel);
    case Track::Men:
        if (cue.choir == 0 || (cue.choir == 1 && lane == 0)) return {};
        if (cue.choir == 4) return book.chant(lane == 0 ? 1 : lane == 1 ? 0 : -1, 0);
        return lane == 0 ? book.voice(1, 0, 0.75f, vowel) : lane == 1 ? book.voice(0, 0, 0.8f, vowel) : book.bass(12, 0.8f, vowel);
    case Track::SoloVoice: return cue.lead & Voice ? book.tune(62, 82, 2) : Line{};
    case Track::SoloCello: return cue.lead & SoloString ? book.tune(48, 72) : Line{};
    case Track::Piano: {
        Line out;
        if (cue.keys == 0) return out;
        constexpr std::array<int, 8> rolling{-1, 0, 1, 2, 3, 2, 1, 0};
        for (int bar = 0; bar < kSectionBars; ++bar)
            for (int k = 0; k < (cue.keys == 1 ? 8 : 4); ++k) {
                const int step = cue.keys == 1 ? k : k * 2;
                const Chord &c = book.at(bar * 2 + step / 4);
                const int v = rolling[static_cast<std::size_t>(step)];
                out.push_back({static_cast<float>(bar * 4) + static_cast<float>(step) / 2 + 0.02f * book.roll(), 2, static_cast<float>(v < 0 ? c.bass + 12 : c.voices[static_cast<std::size_t>(v)]) + book.key, k == 0 ? 0.5f : 0.3f + 0.08f * book.roll(), 0, Stroke::None});
            }
        if (cue.lead & Keys)
            for (Event e : book.tune(69, 93)) {
                e.level *= 0.85f;
                out.push_back(e);
            }
        std::sort(out.begin(), out.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
        return out;
    }
    case Track::Harp: {
        Line out;
        if (cue.harp == 0) return out;
        constexpr std::array<int, 8> wave{0, 1, 2, 3, 4, 3, 2, 1};
        for (int bar = 0; bar < kSectionBars; ++bar)
            for (int k = 0; k < (cue.harp == 1 ? 8 : 4); ++k) {
                const Chord &c = book.at(bar * 2 + (cue.harp == 1 ? k / 4 : k / 2));
                const int v = cue.harp == 1 ? wave[static_cast<std::size_t>(k)] : k;
                const int pitch = v == 4 ? c.voices[1] + 12 : c.voices[static_cast<std::size_t>(v)];
                out.push_back({static_cast<float>(bar * 4) + static_cast<float>(k) * (cue.harp == 1 ? 0.5f : 1.0f) + 0.015f * book.roll(), 1, static_cast<float>(pitch) + book.key + (book.section % 4 < 2 ? 0.0f : 12.0f), k == 0 ? 0.8f : 0.5f + 0.15f * book.roll(), 0, Stroke::None});
            }
        return out;
    }
    case Track::DrumsLeft: return pattern(book, false);
    case Track::DrumsRight: return pattern(book, true);
    case Track::Timpani: {
        Line out;
        if (cue.force < 0.55f) return out;
        for (int bar = 0; bar < kSectionBars; ++bar) {
            const float root = static_cast<float>(book.at(bar * 2).bass) + 12 + book.key;
            const float pitch = root > 50 ? root - 12 : root;
            out.push_back({static_cast<float>(bar * 4), 2, pitch, 0.9f, 0, Stroke::None});
            if (cue.drums > 1 && bar % 2 == 1)
                for (int k = 0; k < 4; ++k) out.push_back({static_cast<float>(bar * 4 + 3) + static_cast<float>(k) / 4, 0.5f, pitch, 0.4f + 0.12f * static_cast<float>(k), 0, Stroke::None});
            if (bar == kSectionBars - 1)
                for (int k = 0; k < 16; ++k) out.push_back({static_cast<float>(bar * 4) + 2 + static_cast<float>(k) / 8, 0.3f, pitch, 0.2f + 0.04f * static_cast<float>(k), 0, Stroke::None});
        }
        std::sort(out.begin(), out.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
        return out;
    }
    case Track::High: {
        Line out;
        if (cue.drums < 2 || cue.drums == 5) return out;
        const char *row = cue.drums == 3 ? "x.xxx.xxx.xxxxxx" : "x.xxx.x.x.xxx.xx";
        for (int bar = 0; bar < kSectionBars; ++bar)
            for (int k = 0; k < 16; ++k) {
                const float grow = 0.5f + 0.5f * static_cast<float>(bar * 16 + k) / (kSectionBars * 16), beat = static_cast<float>(bar * 4) + static_cast<float>(k) / 4 + 0.01f * book.roll();
                if (row[k] == 'x') out.push_back({beat, 0.2f, 60, grow * (k % 4 == 0 ? 0.62f : 0.2f + 0.16f * book.roll()), 0, Stroke::Snare});
                if (cue.drums == 3 && k % 2 == 0) out.push_back({beat, 0.2f, 60, grow * (0.3f + 0.2f * book.roll()), 0, Stroke::Shime});
            }
        std::sort(out.begin(), out.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
        return out;
    }
    case Track::Bells: {
        Line out;
        if (!cue.bells) return out;
        const int per = cue.force > 0.5f ? 8 : 4;
        for (int bar = section == 0 ? 2 : 0; bar < kSectionBars; ++bar)
            for (int k = 0; k < per; ++k) {
                const Chord &c = book.at(bar * 2 + k * 2 / per);
                float pitch = static_cast<float>(c.voices[static_cast<std::size_t>((k * (per == 8 ? 3 : 1) + bar) % 4)] + (k % 4 == 3 ? 36 : 24)) + book.key;
                if (pitch > 108) pitch -= 12;
                out.push_back({static_cast<float>(bar * 4) + static_cast<float>(k * 4) / static_cast<float>(per) + 0.03f * book.roll(), per == 8 ? 1.4f : 2.6f, pitch, 0.5f + 0.4f * book.roll(), 0, Stroke::None});
            }
        return out;
    }
    case Track::OrganLeft:
        if (cue.organ <= 0) return {};
        return lane == 0 ? book.bass(0, cue.organ) : lane == 1 ? book.voice(1, 0, cue.organ * 0.8f) : book.voice(3, 0, cue.organ * 0.8f);
    case Track::OrganRight:
        if (cue.organ <= 0) return {};
        return lane == 0 ? book.voice(0, 0, cue.organ * 0.8f) : book.voice(2, cue.organ > 0.6f ? 12.0f : 0.0f, cue.organ * 0.7f);
    case Track::PulseLeft: return pulse(book, false);
    case Track::PulseRight: return pulse(book, true);
    case Track::Deep: return book.bass(0, 0.6f + 0.4f * cue.force);
    case Track::Metal: {
        Line out;
        if (cue.tamtam) out.push_back({0, 8, 60, 0.6f, 0, Stroke::Tamtam});
        if (cue.braam)
            for (int bar : {0, 4}) out.push_back({static_cast<float>(bar * 4), 6.8f, static_cast<float>(book.at(bar * 2).bass) + book.key, 0.8f, 0, Stroke::Braam});
        if (section + 1 < kSections && cueOf(section + 1).force > cue.force) out.push_back({28, 4, 60, 0.3f + 0.4f * cueOf(section + 1).force, 0, Stroke::Rise});
        std::sort(out.begin(), out.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
        return out;
    }
    }
    return {};
}

float forceAt(double seconds) {
    const double at = std::clamp(seconds / kSection, 0.0, static_cast<double>(kSections) - 1e-6);
    const int k = static_cast<int>(at);
    const float u = static_cast<float>(at - k), now = cueOf(k).force, next = k + 1 < kSections ? cueOf(k + 1).force : 0.2f, before = k > 0 ? cueOf(k - 1).force : 0.1f;
    const float rise = std::clamp((u - 0.72f) / 0.28f, 0.0f, 1.0f), settle = std::clamp(1 - u / 0.06f, 0.0f, 1.0f);
    return (now * (0.90f + 0.10f * u)) * (1 - 0.45f * rise * rise) + next * 0.45f * rise * rise + (before - now) * 0.25f * settle * settle;
}

const char *movementOf(int place) {
    struct Movement { int from; const char *name; };
    constexpr std::array<Movement, 9> movements{{{0, "I. Leaving Home"}, {8, "II. The Great Lamps"}, {15, "III. Cold and Far"}, {21, "IV. Neighbour Suns"}, {35, "V. The Rose Cathedral"}, {48, "VI. What the Stars Leave Behind"},
                                                 {57, "VII. The Heart of Darkness"}, {60, "VIII. Islands of Light"}, {70, "IX. A New Morning"}}};
    const char *name = movements[0].name;
    for (const Movement &m : movements)
        if (place >= m.from) name = m.name;
    return name;
}

}
