#include "longlight.hpp"

#include "orchestra.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string_view>

namespace starfarer {

namespace {

using Line = std::vector<Event>;

struct Hymn {
    std::array<const char *, 4> voices;
    const char *call;
};

constexpr std::array<Hymn, 8> kHymns{{
    {{"A4:2 D5:2 F5:3 E5:1 D5:4 C5:2 A4:2 Bb4:2 D5:2 F5:4 G5:4 E5:2 C#5:2", "F4:4 A4:4 F4:4 F4:4 G4:4 A4:4 Bb4:4 A4:4", "A3:4 D4:4 Bb3:4 C4:4 D4:4 D4:4 Eb4:4 E4:4", "D3:4 C3:4 Bb2:4 A2:4 G2:4 F2:4 Eb3:4 A2:4"},
     "A3:3 D4:1 F4:4 D4:3 F4:1 C4:4 D4:3 G4:1 F4:4 G4:4 E4:4"},
    {{"D5:4 E5:3 G5:1 F5:6 D5:2 F5:4 G5:3 E5:1 A5:4 C#5:2 E5:2", "F4:4 G4:4 A4:8 Bb4:4 C5:4 C5:4 A4:4", "Bb3:4 C4:4 D4:8 D4:4 E4:4 F4:4 E4:4", "Bb2:4 C3:4 D3:8 Bb2:4 C3:4 F2:4 A2:4"},
     "F4:4 G4:4 A4:3 F4:1 D4:4 F4:4 G4:4 A4:4 E4:4"},
    {{"D5:3 F5:1 E5:4 F5:3 A5:1 G5:4 F5:2 D5:2 A4:2 D5:2 Bb4:2 E5:2 C#5:4", "F4:4 A4:4 A4:4 B4:4 Bb4:4 F4:4 G4:4 A4:4", "A3:4 E4:4 C4:4 D4:4 D4:4 D4:4 D4:4 E4:4", "D3:4 C#3:4 C3:4 B2:4 Bb2:4 A2:4 G2:4 A2:4"},
     "A3:4 C#4:4 F4:4 D4:4 F4:2 D4:2 F4:4 D4:4 E4:4"},
    {{"F#5:6 A5:2 B5:4 Bb5:4 A5:4 F#5:3 D5:1 E5:2 G5:2 E5:4", "A4:8 D5:4 D5:4 D5:4 B4:4 B4:4 C#5:4", "D4:8 G4:4 G4:4 F#4:4 F#4:4 G4:4 E4:4", "D3:8 D3:4 D3:4 D3:4 B2:4 E3:4 A2:4"},
     "D4:4 A4:4 B4:4 Bb4:4 A4:4 F#4:4 G4:4 E4:4"},
    {{"D5:3 E5:1 F5:4 G5:3 D5:1 Eb5:4 F5:4 A5:3 F5:1 Bb5:2 G5:2 E5:4", "A4:4 Bb4:4 Bb4:4 Bb4:4 Bb4:4 C5:4 D5:4 C#5:4", "F4:4 F4:4 D4:4 G4:4 F4:4 F4:4 G4:4 E4:4", "D3:4 Bb2:4 G2:4 Eb3:4 D3:4 C3:4 G2:4 A2:4"},
     "D4:3 A3:1 D4:4 D4:3 G4:1 G4:4 F4:4 A4:4 G4:4 A4:4"},
    {{"F#5:3 D5:1 E5:4 D5:2 F#5:2 B5:4 A5:3 F#5:1 G5:2 D5:2 B4:2 E5:2 C#5:4", "A4:4 A4:4 B4:4 D5:4 D5:4 B4:4 G4:4 A4:4", "D4:4 E4:4 F#4:4 G4:4 F#4:4 D4:4 E4:4 E4:4", "D3:4 C#3:4 B2:4 G2:4 F#2:4 G2:4 E3:4 A2:4"},
     "D4:3 F#4:1 A4:4 B4:3 A4:1 G4:4 A4:4 G4:4 G4:2 B4:2 A4:4"},
    {{"F5:4 F5:3 E5:1 D5:4 C#5:4 C5:2 F5:2 D5:2 G5:2 F5:4 E5:4", "A4:4 Bb4:4 Bb4:4 A4:4 A4:4 Bb4:4 Bb4:4 C#5:4", "D4:4 D4:4 G4:4 E4:4 F4:4 G4:4 D4:4 E4:4", "D3:16 F2:4 G2:4 Bb2:4 A2:4"},
     "A3:4 Bb3:4 D4:3 G4:1 E4:4 F4:3 A4:1 G4:4 F4:4 E4:4"},
    {{"B4:2 D5:2 C#5:2 E5:2 F#5:3 A5:1 D5:4 G5:3 F#5:1 E5:4 D5:8", "G4:4 A4:4 A4:4 F#4:4 B4:4 A4:4 F#4:4 A4:4", "D4:4 E4:4 D4:4 D4:4 D4:4 E4:4 F#4:8", "G2:4 A2:4 F#2:4 B2:4 G2:4 A2:4 D3:8"},
     "D4:4 E4:4 F#4:4 D4:4 G4:4 E4:4 A4:3 G4:1 F#4:4"},
}};

enum Part { Soprano, Alto, Tenor, Bass, Call };
enum Stage { Still, Vow, Summons, Climb, Glory, After };

constexpr std::array<float, 6> kForce{0.42f, 0.60f, 0.64f, 0.84f, 1.0f, 0.48f};

constexpr std::string_view kStages =
    "01122344" "50121344" "23501345" "01522344" "50051230" "00134451" "12344501" "23445012" "34501234" "45012344" "50123445" "01234450" "12134451" "02345012" "34502344" "44510234" "50123445" "01233444" "45";

struct Arc {
    int first, second;
    int key;
};

constexpr std::array<Arc, 19> kArcs{{{0, 5, 0}, {2, 4, -2}, {1, 3, 1}, {6, 0, 0}, {2, 6, -3}, {1, 5, 2}, {4, 1, -1}, {0, 4, 1}, {2, 3, 0}, {6, 5, -2}, {4, 0, 2}, {1, 2, -1}, {3, 5, 0}, {6, 1, -3}, {2, 4, 1}, {4, 6, 0}, {1, 5, -2}, {0, 7, 0}, {7, 7, 0}}};

Line sung(const char *text) {
    constexpr std::array<int, 7> kSteps{9, 11, 0, 2, 4, 5, 7};
    Line out;
    float at = 0;
    for (const char *c = text; *c;) {
        int pitch = kSteps[static_cast<std::size_t>(*c++ - 'A')];
        for (; *c == '#' || *c == 'b'; ++c) pitch += *c == '#' ? 1 : -1;
        pitch += 12 * (*c++ - '0' + 1);
        char *end = nullptr;
        const float length = std::strtof(++c, &end);
        c = end;
        while (*c == ' ') ++c;
        out.push_back({at, length, static_cast<float>(pitch), 1, 2, Stroke::None, Consonant::None});
        at += length;
    }
    return out;
}

class LongLight final : public Sheet {
public:
    LongLight() {
        for (std::size_t h = 0; h < kHymns.size(); ++h) {
            for (std::size_t v = 0; v < 4; ++v) parts_[h][v] = sung(kHymns[h].voices[v]);
            parts_[h][Call] = sung(kHymns[h].call);
        }
        pages_.resize(static_cast<std::size_t>(kSections) * kTracks);
        for (int s = 0; s < kSections; ++s)
            for (int t = 0; t < kTracks; ++t)
                for (int lane = 0; lane < lanesOf(static_cast<Track>(t)); ++lane) pages_[static_cast<std::size_t>(s * kTracks + t)][static_cast<std::size_t>(lane)] = finished(s, static_cast<Track>(t), page(s, static_cast<Track>(t), lane));
    }

    int sections() const override { return kSections; }
    double beat() const override { return kBeat; }

    std::vector<Event> written(int section, Track track, int lane) const override {
        if (section < 0 || section >= kSections || lane < 0 || lane > 1) return {};
        return pages_[static_cast<std::size_t>(section * kTracks + static_cast<int>(track))][static_cast<std::size_t>(lane)];
    }

    float forceAt(double seconds) const override {
        const double at = std::clamp(seconds / kSection, 0.0, static_cast<double>(kSections) - 1e-6);
        const int k = static_cast<int>(at);
        const float u = static_cast<float>(at - k), now = forceOf(k), next = k + 1 < kSections ? forceOf(k + 1) : 0.12f, before = k > 0 ? forceOf(k - 1) : 0.16f;
        const auto eased = [](float x) {
            const float t = std::clamp(x, 0.0f, 1.0f);
            return t * t * (3 - 2 * t);
        };
        const float turn = next > now ? 0.65f * eased((u - 0.2f) / 0.8f) : 0.4f * eased((u - 0.8f) / 0.2f), settle = 1 - eased(u / 0.12f);
        return now * (1 - turn) + next * turn + (arrives(k) ? 0.0f : (before - now) * 0.35f * settle);
    }

    float softens(Track track) const override {
        if (track <= Track::SecondsBack || track == Track::SoloViolin) return 5600;
        if (track >= Track::TrumpetOne && track <= Track::TrumpetThree) return 4800;
        if (track >= Track::PulseLeft && track <= Track::PulseRight) return 4200;
        if (track == Track::Cymbals || track == Track::Tamtam) return 5600;
        return 0;
    }

private:
    static Stage stageOf(int section) { return static_cast<Stage>(kStages[static_cast<std::size_t>(std::clamp(section, 0, kSections - 1))] - '0'); }
    static float forceOf(int section) { return section == kSections - 1 ? 0.42f : kForce[stageOf(section)]; }
    static bool arrives(int section) { return section > 0 && section < kSections && stageOf(section) == Glory && stageOf(section - 1) != Glory; }
    static float cutOf(int section) { return arrives(section + 1) ? 30.5f : static_cast<float>(kSectionBeats); }
    static const Arc &arcOf(int section) { return kArcs[static_cast<std::size_t>(section / 8)]; }

    Line voice(int section, Part part, int shift, float level, float from = 0, float to = kSectionBeats, int vowel = 2) const {
        const Arc &arc = arcOf(section);
        const auto &line = parts_[static_cast<std::size_t>(section % 8 < 4 ? arc.first : arc.second)][part];
        const Stage stage = stageOf(section);
        Line out;
        for (Event e : line) {
            if (e.start + e.length <= from || e.start >= to) continue;
            const float end = std::min(e.start + e.length, to);
            e.start = std::max(e.start, from);
            e.length = end - e.start;
            e.pitch += static_cast<float>(shift + arc.key);
            e.vowel = vowel;
            const float middle = (e.start + 0.5f * e.length) / kSectionBeats, wave = 0.86f + 0.14f * std::sin(6.2831853f * (2 * middle - 0.25f));
            e.level = level * wave * (stage == Climb ? 0.72f + 0.28f * middle : 1.0f);
            out.push_back(e);
        }
        return out;
    }

    float pitchAt(int section, Part part, float beat) const {
        const Arc &arc = arcOf(section);
        const auto &line = parts_[static_cast<std::size_t>(section % 8 < 4 ? arc.first : arc.second)][part];
        const Event *found = &line.front();
        for (const Event &e : line)
            if (e.start <= beat + 0.001f) found = &e;
        return found->pitch + static_cast<float>(arc.key);
    }

    static void also(Line &line, Line more) { line.insert(line.end(), more.begin(), more.end()); }

    static float within(float pitch, float low, float high) {
        while (pitch < low) pitch += 12;
        while (pitch > high) pitch -= 12;
        return pitch;
    }

    Line choir(int section, Part part, bool right) const {
        switch (stageOf(section)) {
        case Still: return part == Soprano ? Line{} : voice(section, part, 0, right == (part == Alto) ? 0.62f : 0.42f, 0, kSectionBeats, 0);
        case Vow: {
            Line out = voice(section, part, 0, 0.60f, 0, 16, 0);
            also(out, voice(section, part, 0, 0.72f, 16, kSectionBeats, 2));
            return out;
        }
        case Summons: return part >= Tenor ? voice(section, part, 0, 0.42f, 0, kSectionBeats, 0) : voice(section, part, 0, 0.36f, 16, kSectionBeats, 0);
        case Climb: return voice(section, part, 0, 0.88f);
        case Glory: return voice(section, part, 0, 1.0f);
        case After: return voice(section, part, 0, right ? 0.42f : 0.50f, 0, kSectionBeats, 0);
        }
        return {};
    }

    Line drums(int section, int seat) const {
        Line out;
        const Stage stage = stageOf(section);
        if (stage != Summons && stage != Climb && stage != Glory) return out;
        constexpr std::array<float, 4> kSkins{54, 66, 58, 72};
        const auto hit = [&](float beat, float level) { out.push_back({beat, 1, kSkins[static_cast<std::size_t>(seat)], level, 0, Stroke::Taiko, Consonant::None}); };
        const float cut = cutOf(section);
        for (int bar = 0; bar < kSectionBars; ++bar) {
            const float at = static_cast<float>(bar * 4), grow = static_cast<float>(bar) / 7;
            const bool gathers = arrives(section + 1) && bar == kSectionBars - 1;
            if (gathers) {
                for (int k = 0; k < 10; ++k)
                    if (k % 4 == seat) hit(at + 0.25f * static_cast<float>(k), 0.20f + 0.055f * static_cast<float>(k));
                continue;
            }
            if (stage == Summons) {
                if (bar % 2 == 0 && seat == bar / 2 % 4) hit(at, 0.42f);
                if (bar % 2 == 1 && seat == (bar / 2 + 2) % 4) {
                    hit(at + 2.5f, 0.24f);
                    hit(at + 3, 0.32f);
                }
            } else if (stage == Climb) {
                constexpr std::array<int, 5> steps{0, 6, 8, 11, 14};
                for (std::size_t k = 0; k < steps.size(); ++k)
                    if ((static_cast<int>(k) + bar) % 4 == seat) hit(at + 0.25f * static_cast<float>(steps[k]), (k == 0 ? 0.62f : 0.34f) * (0.55f + 0.45f * grow));
            } else {
                if (bar % 2 == 0) hit(at, bar % 4 == 0 ? 0.92f : 0.72f);
                constexpr std::array<int, 5> steps{6, 8, 11, 12, 14};
                for (std::size_t k = 0; k < steps.size(); ++k)
                    if ((static_cast<int>(k) + bar) % 4 == seat) hit(at + 0.25f * static_cast<float>(steps[k]), bar % 2 == 0 ? 0.40f : 0.50f);
            }
        }
        std::erase_if(out, [&](const Event &e) { return e.start >= cut; });
        return out;
    }

    Line circling(int section, Track track) const {
        Line out;
        const Stage stage = stageOf(section);
        if (stage == Still || stage == After) return out;
        const bool quick = stage >= Climb;
        for (int n = stage == Vow ? 64 : 0; n < 128; ++n) {
            const float beat = 0.25f * static_cast<float>(n), u = beat / kSectionBeats;
            const float low = pitchAt(section, Bass, beat) + 12, inner = pitchAt(section, Tenor, beat), third = pitchAt(section, Alto, beat);
            const float level = stage == Vow ? 0.10f + 0.20f * (2 * u - 1) : stage == Summons ? 0.32f + 0.10f * u : stage == Climb ? 0.34f + 0.34f * u : 0.60f;
            if (track == Track::PulseCentre) {
                if (n % 4 == 0) out.push_back({beat, 0.45f, within(low - 12, 36, 52), level * (n % 16 == 0 ? 1.0f : 0.74f), 2, Stroke::None, Consonant::None});
                continue;
            }
            const int step = quick ? n : n / 2;
            if ((!quick && n % 2 == 1) || (step % 2 == 1) != (track == Track::PulseRight)) continue;
            const std::array<float, 8> shape{low, inner, low + 12, third, low + 12, inner, third, inner};
            const float accent = step % 8 == 0 ? 1.0f : step % 4 == 0 ? 0.84f : step % 2 == 0 ? 0.68f : 0.54f;
            out.push_back({beat, quick ? 0.23f : 0.42f, within(shape[static_cast<std::size_t>(step % 8)], track == Track::PulseRight ? 50 : 55, 76), level * accent, 2, Stroke::None, Consonant::None});
        }
        return out;
    }

    Line page(int section, Track track, int lane) const {
        const Stage stage = stageOf(section);
        const int turn = (section / 8 + (section % 8 >= 4 ? 1 : 0)) % 3;
        const bool leading = arrives(section + 1), arriving = arrives(section), full = stage == Glory;
        const float cut = cutOf(section);
        const auto pick = [&](std::array<float, 6> levels) { return levels[stage]; };
        const auto hold = [&](Part part, int shift, std::array<float, 6> levels, float from = 0) { return pick(levels) > 0 ? voice(section, part, shift, pick(levels), from) : Line{}; };
        const auto deep = [&](Line line, float low, float high) {
            for (Event &e : line) e.pitch = within(e.pitch, low, high);
            return line;
        };
        Line out;
        switch (track) {
        case Track::ViolinsFront: return hold(stage == Summons ? Alto : Soprano, full || stage == Summons ? 12 : 0, {0.52f, 0.62f, 0.42f, 0.78f, 0.86f, 0.40f});
        case Track::ViolinsMiddle: return hold(Soprano, stage == Climb || full ? 12 : 0, {0.24f, 0.62f, 0.34f, 0.62f, 0.86f, 0.42f});
        case Track::ViolinsBack: return hold(Soprano, 0, {0, 0.60f, 0.36f, 0.78f, 0.92f, 0.36f});
        case Track::SecondsFront: return hold(Alto, 0, {0.62f, 0.62f, 0.42f, 0.74f, 0.88f, 0.42f});
        case Track::SecondsBack: return hold(full ? Soprano : stage == Still ? Tenor : Alto, stage == Still ? 12 : 0, {0.54f, 0.56f, 0.40f, 0.74f, 0.90f, 0.36f});
        case Track::ViolasFront: return hold(Tenor, 0, {0.56f, 0.64f, 0.50f, 0.78f, 0.90f, 0.46f});
        case Track::ViolasBack: return hold(stage == Climb || full ? Alto : Tenor, 0, {0.50f, 0.58f, 0.46f, 0.74f, 0.88f, 0.40f});
        case Track::CellosFront: return stage == Summons ? voice(section, Call, -12, 0.74f) : hold(Bass, 12, {0.44f, 0.66f, 0, 0.80f, 0.92f, 0.48f});
        case Track::CellosBack: return hold(Bass, 0, {0.54f, 0.70f, 0.60f, 0.84f, 0.96f, 0.54f});
        case Track::BassesFront:
        case Track::BassesBack: return deep(hold(Bass, -12, {0.44f, 0.66f, 0.62f, 0.84f, 0.96f, 0.48f}), 28, 45);
        case Track::HornOne:
        case Track::HornTwo:
            if (full) {
                out = voice(section, Soprano, -12, 1.0f, 0, 16);
                also(out, voice(section, Call, 0, 1.0f, 16));
                return out;
            }
            if (stage == Still || stage == After) return track == Track::HornOne ? voice(section, Tenor, 0, 0.30f) : Line{};
            return voice(section, Call, 0, pick({0, 0.62f, 0.84f, 0.92f, 0, 0}), stage == Vow ? 16 : 0);
        case Track::HornThree:
        case Track::HornFour:
            if (full) return voice(section, track == Track::HornThree ? Soprano : Call, track == Track::HornThree ? -12 : -12, 1.0f);
            if (stage == Still) return {};
            if (stage == After) return track == Track::HornFour ? voice(section, Bass, 12, 0.28f) : Line{};
            return voice(section, Call, -12, pick({0, 0.58f, 0.84f, 0.92f, 0, 0}), stage == Vow ? 16 : 0);
        case Track::TrumpetOne: return full ? voice(section, Soprano, 0, 0.78f, 16) : Line{};
        case Track::TrumpetTwo: return full ? voice(section, Alto, 0, 0.74f, 16) : stage == Climb ? voice(section, Call, 0, 0.44f, 16) : Line{};
        case Track::TrumpetThree: return full ? voice(section, Tenor, 0, 0.70f, 16) : Line{};
        case Track::TromboneOne: return hold(Tenor, 0, {0, 0, 0.36f, 0.62f, 0.90f, 0}, stage == Climb ? 16 : 0);
        case Track::TromboneTwo: return hold(full ? Alto : Tenor, full ? -12 : -12, {0, 0, 0.34f, 0.60f, 0.86f, 0}, stage == Climb ? 16 : 0);
        case Track::BassTrombone: return hold(Bass, 0, {0, 0, 0.36f, 0.66f, 0.94f, 0}, stage == Climb ? 16 : 0);
        case Track::Tuba: return deep(hold(Bass, -12, {0, 0, 0, 0.60f, 0.90f, 0}, stage == Climb ? 16 : 0), 29, 46);
        case Track::Flutes: return hold(lane == 0 ? Soprano : Alto, 12, {0, 0.40f, 0.30f, 0.56f, 0.72f, 0.30f}, stage == After ? 16 : 0);
        case Track::Oboe: return hold(stage == Vow ? Alto : Soprano, 0, {0.30f, 0.40f, 0.44f, 0.56f, 0.64f, 0.40f}, stage == Still || stage == After ? 16 : 0);
        case Track::Clarinets: return hold(lane == 0 ? Alto : Tenor, 0, {0.34f, 0.44f, 0.40f, 0.56f, 0.64f, 0.38f});
        case Track::Bassoons: return hold(Bass, lane == 0 ? 12 : 0, {0.34f, 0.44f, 0.44f, 0.58f, 0.68f, 0.36f});
        case Track::SopranosLeft:
        case Track::SopranosRight: return choir(section, Soprano, track == Track::SopranosRight);
        case Track::AltosLeft:
        case Track::AltosRight: return choir(section, Alto, track == Track::AltosRight);
        case Track::TenorsLeft:
        case Track::TenorsRight: return choir(section, Tenor, track == Track::TenorsRight);
        case Track::BassVoicesLeft:
        case Track::BassVoicesRight: return choir(section, Bass, track == Track::BassVoicesRight);
        case Track::FarChoir: return voice(section, stage == Glory || stage == Still ? Soprano : Alto, stage == Still || stage == Glory ? 0 : 12, pick({0.20f, 0.36f, 0.30f, 0.50f, 0.66f, 0.24f}), 0, kSectionBeats, full ? 2 : 0);
        case Track::SoloVoice: return (stage == Still || stage == After) && turn == 0 ? voice(section, Soprano, 0, 0.42f, 0, kSectionBeats, 2) : Line{};
        case Track::SoloViolin: return (stage == Still || stage == After) && turn == 1 ? voice(section, Soprano, 0, 0.54f) : Line{};
        case Track::SoloCello: return (stage == Still || stage == After) && turn == 2 ? voice(section, Soprano, -12, 0.60f) : Line{};
        case Track::Piano:
            if (stage == Still || stage == After)
                for (int bar = 0; bar < kSectionBars; ++bar) {
                    const float at = static_cast<float>(bar * 4);
                    out.push_back({at, 4, within(pitchAt(section, Bass, at), 33, 50), 0.34f, 2, Stroke::None, Consonant::None});
                    if (bar % 2 == 1) out.push_back({at + 2, 4, pitchAt(section, Soprano, at + 2) + 12, 0.24f, 2, Stroke::None, Consonant::None});
                }
            return out;
        case Track::Harp:
            if (stage == Vow || stage == After || stage == Climb)
                for (int bar = 0; bar < kSectionBars; bar += 2) {
                    const float at = static_cast<float>(bar * 4);
                    const std::array<float, 7> up{pitchAt(section, Bass, at), pitchAt(section, Tenor, at), pitchAt(section, Alto, at), pitchAt(section, Bass, at) + 24, pitchAt(section, Tenor, at) + 12, pitchAt(section, Alto, at) + 12, pitchAt(section, Tenor, at) + 24};
                    for (std::size_t k = 0; k < up.size(); ++k) out.push_back({at + 0.18f * static_cast<float>(k), 3, up[k], 0.44f - 0.02f * static_cast<float>(k), 2, Stroke::None, Consonant::None});
                }
            return out;
        case Track::Celesta:
            if (stage == Still || stage == After)
                for (float at : {6.0f, 14.0f, 22.0f, 29.0f}) out.push_back({at, 3, pitchAt(section, Alto, at) + 12, 0.30f, 2, Stroke::None, Consonant::None});
            return out;
        case Track::TubularBells:
            if (stage == Vow || full)
                for (int bar = 0; bar < kSectionBars; bar += 2) out.push_back({static_cast<float>(bar * 4), 6, within(pitchAt(section, Bass, static_cast<float>(bar * 4)), 57, 68), full ? 0.62f : 0.34f + 0.03f * static_cast<float>(bar), 2, Stroke::None, Consonant::None});
            else if (stage == After) out.push_back({0, 8, within(pitchAt(section, Bass, 0), 57, 68), 0.40f, 2, Stroke::None, Consonant::None});
            return out;
        case Track::OrganLeft: return hold(lane == 0 ? Soprano : Tenor, 0, {0, 0, 0, 0.36f, 0.72f, 0}, stage == Climb ? 16 : 0);
        case Track::OrganRight: return hold(lane == 0 ? Alto : Bass, lane == 0 ? 0 : 12, {0, 0, 0, 0.36f, 0.72f, 0}, stage == Climb ? 16 : 0);
        case Track::OrganPedal: return deep(hold(Bass, -12, {0, 0.24f, 0, 0.44f, 0.80f, 0.24f}), 26, 45);
        case Track::Timpani:
            if (stage == Climb || full)
                for (int bar = 0; bar < kSectionBars; bar += 2) out.push_back({static_cast<float>(bar * 4), 2, within(pitchAt(section, Bass, static_cast<float>(bar * 4)), 38, 49), full ? (bar == 0 ? 0.92f : 0.66f) : 0.32f + 0.05f * static_cast<float>(bar), 2, Stroke::None, Consonant::None});
            if (leading)
                for (int k = 0; k < 24; ++k) out.push_back({cut - 3 + 0.125f * static_cast<float>(k), 0.5f, within(pitchAt(section, Bass, 28), 38, 49), 0.12f + 0.022f * static_cast<float>(k), 2, Stroke::None, Consonant::None});
            return out;
        case Track::DrumFrontLeft: return drums(section, 0);
        case Track::DrumFrontRight: return drums(section, 1);
        case Track::DrumRearLeft: return drums(section, 2);
        case Track::DrumRearRight: return drums(section, 3);
        case Track::BassDrum:
            for (int bar = 0; bar < kSectionBars; ++bar) {
                const float at = static_cast<float>(bar * 4), grow = static_cast<float>(bar) / 7;
                const bool even = bar % 2 == 0;
                if (stage == Vow && even) out.push_back({at, 3, 40, 0.26f + 0.16f * grow, 0, Stroke::Colossus, Consonant::None});
                if (stage == Summons && !even) {
                    out.push_back({at, 2, 40, 0.34f, 0, Stroke::Colossus, Consonant::None});
                    out.push_back({at + 0.75f, 2, 40, 0.20f, 0, Stroke::Colossus, Consonant::None});
                }
                if (stage == Climb && even) out.push_back({at, 3, 40, 0.44f + 0.36f * grow, 0, Stroke::Colossus, Consonant::None});
                if (full) out.push_back({at, 3, 40, bar % 4 == 0 ? 1.0f : even ? 0.80f : 0.44f, 0, Stroke::Colossus, Consonant::None});
            }
            if (stage == After && section > 0 && stageOf(section - 1) == Glory) out.push_back({0, 3, 40, 0.5f, 0, Stroke::Colossus, Consonant::None});
            return out;
        case Track::SideDrum:
            if (leading)
                for (int k = 0; k < 28; ++k) out.push_back({cut - 2.4f + static_cast<float>(k) / 12, 0.1f, 60, 0.03f + 0.007f * static_cast<float>(k), 0, Stroke::Snare, Consonant::None});
            return out;
        case Track::Cymbals:
            if (leading) out.push_back({cut - 6, 6, 60, 0.42f, 0, Stroke::Roll, Consonant::None});
            if (arriving) out.push_back({0, 8, 60, 0.50f, 0, Stroke::Crash, Consonant::None});
            if (stage >= Vow && stage <= Glory) out.push_back({12, 4, 60, full ? 0.34f : 0.24f + 0.03f * static_cast<float>(stage), 0, Stroke::Roll, Consonant::None});
            if (full) out.push_back({16, 6, 60, 0.34f, 0, Stroke::Crash, Consonant::None});
            if (!leading && (full || stage == Climb)) out.push_back({28, 4, 60, 0.28f, 0, Stroke::Roll, Consonant::None});
            return out;
        case Track::Tamtam:
            if (full) out.push_back({0, 8, 60, arriving ? 0.74f : 0.44f, 0, Stroke::Tamtam, Consonant::None});
            if (full) out.push_back({16, 8, 60, 0.40f, 0, Stroke::Tamtam, Consonant::None});
            if (stage == Vow || stage == Climb) out.push_back({0, 8, 60, 0.28f, 0, Stroke::Tamtam, Consonant::None});
            return out;
        case Track::PulseLeft:
        case Track::PulseCentre:
        case Track::PulseRight: return circling(section, track);
        case Track::Deep: return deep(hold(Bass, -12, {0.48f, 0.66f, 0.66f, 0.74f, 0.80f, 0.62f}), 26, 37);
        case Track::Braam:
            if (arriving) out.push_back({0, 7, within(pitchAt(section, Bass, 0), 24, 35), 0.72f, 0, Stroke::Braam, Consonant::None});
            else if (stage == Summons) out.push_back({0, 7, within(pitchAt(section, Bass, 0), 24, 35), 0.30f, 0, Stroke::Braam, Consonant::None});
            return out;
        case Track::Rise:
            if (leading) out.push_back({cut - 8, 8, 60, 0.42f, 0, Stroke::Rise, Consonant::None});
            return out;
        }
        return out;
    }

    static Line finished(int section, Track track, Line line) {
        const float cut = cutOf(section);
        const bool hit = struck(track), closing = section == kSections - 1;
        Line out;
        for (Event e : line) {
            if (e.start >= cut) continue;
            if (!hit) e.length = std::min(e.length, cut - e.start);
            e.level = std::clamp(e.level * (closing ? 1 - 0.5f * std::clamp((e.start - 16) / 16, 0.0f, 1.0f) : 1.0f), 0.0f, 1.0f);
            e.pitch = std::clamp(e.pitch, 20.0f, 108.0f);
            if (e.level > 0.004f && e.length > 0.05f) out.push_back(e);
        }
        std::stable_sort(out.begin(), out.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
        return out;
    }

    std::array<std::array<Line, 5>, kHymns.size()> parts_;
    std::vector<std::array<Line, 2>> pages_;
};

static_assert(kStages.size() == kSections);

}

std::shared_ptr<const Sheet> longLight() {
    static const std::shared_ptr<const Sheet> sheet = std::make_shared<LongLight>();
    return sheet;
}

Orchestra::Orchestra(int workers, double startSeconds) : Orchestra(longLight(), workers, startSeconds) {}

std::vector<Event> written(int section, Track track, int lane) { return longLight()->written(section, track, lane); }
float forceAt(double seconds) { return longLight()->forceAt(seconds); }

const char *movementOf(int place) {
    struct Movement { int from; const char *name; };
    constexpr std::array<Movement, 9> movements{{{0, "I. Leaving Home"}, {7, "II. The Great Lamps"}, {14, "III. Cold and Far"}, {21, "IV. Neighbour Suns"}, {35, "V. The Rose Cathedral"}, {49, "VI. What the Stars Leave Behind"},
                                                 {58, "VII. The Heart of Darkness"}, {61, "VIII. Islands of Light"}, {71, "IX. A New Morning"}}};
    const char *name = movements[0].name;
    for (const Movement &m : movements)
        if (place >= m.from) name = m.name;
    return name;
}

}
