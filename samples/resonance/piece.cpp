#include "piece.hpp"

#include "audio/sounds.hpp"
#include "audio/thunder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <tuple>
#include <utility>

namespace resonance {

namespace {

constexpr float kSound = numen::audio::kSpeedOfSound;
constexpr std::array<double, kMovements + 1> kBars{0, kDrumsIn, kRing, kLand + 2, kShout + 2, kGather, kEye + 2, kEnd, kBarsInAll};

double bar(double index) { return index * kBar; }

float ease(float x) {
    const float t = std::clamp(x, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

struct Chord {
    int root;
    std::array<int, 3> tones;
};

constexpr Chord kD{38, {0, 4, 7}}, kBm{35, {0, 3, 7}}, kG{31, {0, 4, 7}};
constexpr Chord kDm{38, {0, 3, 7}}, kBb{34, {0, 4, 7}}, kF{41, {0, 4, 7}}, kC{36, {0, 4, 7}}, kGm{31, {0, 3, 7}}, kA{33, {0, 4, 7}};

struct Tune {
    float beats;
    int pitch;
};

std::vector<Sung> sing(double start, const std::vector<Tune> &tune, Vowel vowel, float level, float breathe = 0.12f) {
    std::vector<Sung> out;
    double at = start;
    for (const Tune &n : tune) {
        const double length = n.beats * kBeat;
        if (n.pitch > 0) out.push_back({at, length - static_cast<double>(breathe) * (n.beats >= 2 ? 1.0 : 0.3), n.pitch, vowel, level});
        at += length;
    }
    return out;
}

std::vector<Sung> shifted(std::vector<Sung> line, int by, float level = 1) {
    for (Sung &n : line) {
        n.pitch += by;
        n.level *= level;
    }
    return line;
}

void swell(std::vector<Sung> &line, float from, float to) {
    if (line.size() < 2) return;
    for (std::size_t i = 0; i < line.size(); ++i) line[i].level *= from + (to - from) * static_cast<float>(i) / static_cast<float>(line.size() - 1);
}

const std::array<Vec3, 4> kChoir{ringAt(23, 11.5f, 0.125f), ringAt(23, 11.5f, 0.375f), ringAt(23, 11.5f, 0.625f), ringAt(23, 11.5f, 0.875f)};
const Vec3 kHornLeft = ringAt(20, 4.5f, 0.89f), kHornRight = ringAt(20, 4.5f, 0.11f);
const Vec3 kBrass = ringAt(22, 4, 0.0f);

}

Vec3 ringAt(float radius, float height, float turn) {
    const float a = turn * kTurn;
    return {radius * std::sin(a), height, -radius * std::cos(a)};
}

Vec3 drumPlace(int drum) { return ringAt(kDrumRing, 3.1f, static_cast<float>(drum) / kDrums); }
Vec3 bellPlace(int bell) { return ringAt(11.0f, 15.5f + 0.9f * static_cast<float>(bell % 2), (static_cast<float>(bell) + 0.5f) / kBells); }
Vec3 bowlPlace(int bowl) { return ringAt(20.0f, 5.2f, (static_cast<float>(bowl) + 0.5f) / kBowls); }

float censerAngle(int censer, double time) {
    const double from = bar(kCensing + censer);
    const float ease = time < bar(kEnd + 2) ? 1.0f : std::exp(static_cast<float>(-(time - bar(kEnd + 2)) / 14.0));
    if (time <= from) return -kSwing;
    return -kSwing * static_cast<float>(std::cos((time - from) * static_cast<double>(kTurn) / (4.0 * kBar))) * ease;
}

Vec3 censerPlace(int censer, double time) {
    const float a = censerAngle(censer, time);
    const float across = kRope * std::sin(a), up = kPivot - kRope * std::cos(a);
    return censer == 0 ? Vec3{across, up, 0} : Vec3{0, up, across};
}

float troughTurn(double time) {
    const float u = static_cast<float>((time - bar(9)) / (bar(12) - bar(9)));
    return u <= 0 ? 0.0f : 0.35f * u + 0.65f * u * u;
}

float crownTurn(double time) {
    const float u = static_cast<float>((time - bar(12.5)) / (bar(15) - bar(12.5)));
    return u <= 0 ? 0.0f : 0.5f * u + 0.5f * u * u;
}

float snuffTurn(double time) {
    const float u = static_cast<float>((time - bar(kEnd + 1.5)) / (2.0 * kBar));
    return u <= 0 ? 0.0f : u;
}

Vec3 moverPlace(Mover mover, double time) {
    const float t = static_cast<float>(time);
    switch (mover) {
    case Mover::Breath: {
        const float a = 0.5f + t / 9.5f;
        const float r = 0.85f + 0.35f * std::sin(t * 0.7f);
        return ringAt(r, kHead + 0.12f * std::sin(t * 0.9f), a);
    }
    case Mover::Whisper: {
        const float a = 0.72f - 0.5f * ease((t - static_cast<float>(bar(4))) / static_cast<float>(3.2 * kBar)) - 0.04f * std::sin(t * 2.1f);
        const float r = 0.42f + 0.5f * std::pow(std::sin(t * 0.55f), 2.0f);
        return ringAt(r, kHead + 0.05f, a);
    }
    case Mover::Trough: return ringAt(kTroughRing, 1.4f, troughTurn(time));
    case Mover::Crown: return ringAt(kCrownRing, 12.0f, 1.0f - crownTurn(time));
    case Mover::CenserA: return censerPlace(0, time);
    case Mover::CenserB: return censerPlace(1, time);
    case Mover::Riser: {
        double end = bar(kCrownOfIt);
        for (int b : {kTriumph, kStormAgain, kStorm, kVowAgain, kRefrain, kAll, kVow})
            if (time < bar(b + 0.5)) end = bar(b);
        const float u = std::clamp(1.0f - static_cast<float>((end - time) / (2.0 * kBar)), 0.0f, 1.0f);
        return ringAt(9.0f - 5.0f * u, 3.0f + 9.0f * u, 0.5f + 0.4f * u + 2.6f * u * u * u);
    }
    case Mover::Flight: {
        const float u = static_cast<float>((time - bar(kDawn)) / kBar);
        const float a = 0.5f + 0.28f * u + 0.012f * u * u;
        const float r = 5.2f - 2.2f * std::sin(u * 0.62f);
        return ringAt(r, 4.2f + 1.9f * std::sin(u * 0.9f + 0.4f), a);
    }
    case Mover::Orbit: {
        const float u = static_cast<float>((time - bar(kDawn)) / kBar);
        return ringAt(0.75f + 0.25f * std::sin(u * 2.3f), kHead + 0.1f * std::sin(u * 3.1f), 0.2f - 0.55f * u);
    }
    case Mover::GaleLeft:
    case Mover::GaleRight: {
        const float side = mover == Mover::GaleLeft ? 0.75f : 0.25f;
        return ringAt(3.2f + 1.1f * std::sin(t * 0.43f + side * 9.0f), kHead + 0.6f * std::sin(t * 0.31f), side + 0.16f * std::sin(t * 0.57f + side * 5.0f));
    }
    case Mover::None: break;
    }
    return {};
}

double movementStart(int movement) { return bar(kBars[static_cast<std::size_t>(std::clamp(movement, 0, kMovements))]); }
double pieceLength() { return bar(kBars[kMovements]); }

bool outside(double time) {
    const double b = time / kBar;
    return std::any_of(std::begin(kTrips), std::end(kTrips), [&](const Trip &t) { return b >= t.from && b < t.to; });
}

std::vector<std::pair<double, double>> indoors(double from, double to) {
    std::vector<std::pair<double, double>> out;
    double since = from;
    for (const Trip &t : kTrips) {
        const double leaves = bar(t.from) + 1.4, returns = bar(t.to) - 1.6;
        if (returns <= since) continue;
        if (leaves > since + 1.0 && leaves < to) out.push_back({since, leaves});
        since = std::max(since, returns);
        if (since >= to) return out;
    }
    if (to > since + 1.0) out.push_back({since, to});
    return out;
}

float blaze(double time) {
    const float b = static_cast<float>(time / kBar);
    float out = 1.0f + 0.25f * ease((b - (kReturn - 0.5f)) / 0.6f) * (1.0f - ease((b - kEnd) / 1.5f));
    for (int at : {15, kVow, kFireEnd, kAll, kRing, kChant, kChant + 4, kVowAgain, kShout, kPraise, kAmen, kStorm, kStorm + 8, kStormAgain, kEye, kReturn, kCrownOfIt, kCrownOfIt + 4, kEnd}) {
        const double since = time - bar(at);
        if (since > 0) out += 0.95f * static_cast<float>(std::exp(-since / 0.55));
    }
    return out;
}

float downpour(double time) {
    const float b = static_cast<float>(time / kBar);
    const float opening = 0.34f * ease((b - 4.4f) / 1.2f) * (1.0f - ease((b - 6.2f) / 3.0f));
    const float storm = ease((b - (kGather + 0.5f)) / 4.0f) * (1.0f - ease((b - (kEye + 0.6f)) / 3.4f));
    return std::max(opening, storm);
}

int Piece::add(std::string name, std::function<Samples()> make, bool loop) {
    recipes.push_back({std::move(name), std::move(make), loop, 1e9});
    return static_cast<int>(recipes.size()) - 1;
}

Cue &Piece::cue(double heard, int sound, Vec3 place, float volume, float near, Bus bus) {
    Cue c;
    c.heard = heard;
    c.sound = sound;
    c.place = place;
    c.volume = volume;
    c.near = near;
    c.bus = bus;
    cues.push_back(c);
    return cues.back();
}

void Piece::strike(double at, int drum, float force) {
    const int d = ((drum % kDrums) + kDrums) % kDrums;
    const std::size_t turn = drums[d].size();
    const int layer = force > 0.72f ? 2 : force > 0.4f ? 1 : 0;
    Cue &c = cue(at, drumSounds[d][static_cast<std::size_t>(layer * 2) + turn % 2], drumPlace(d), 0.2f + 0.8f * force, 13.0f);
    c.pitch = 1.0f + 0.012f * static_cast<float>(static_cast<int>(turn * 7 % 5) - 2);
    c.send = 0.12f;
    drums[d].push_back({at - static_cast<double>(numen::length(drumPlace(d) - Vec3{0, kHead, 0}) / kSound), force});
}

void Piece::toll(double at, int bell, float force) {
    Cue &c = cue(at, bellSounds[bell], bellPlace(bell), 0.62f * force, 17.0f);
    c.send = 0.3f;
    bells[bell].push_back({at - static_cast<double>(numen::length(bellPlace(bell) - Vec3{0, kHead, 0}) / kSound), force});
}

Piece::Piece() {
    constexpr std::array<float, kDrums> skins{54, 72, 61, 82, 58, 77, 65, 88};
    for (int d = 0; d < kDrums; ++d)
        for (int layer = 0; layer < 3; ++layer)
            for (int take = 0; take < 2; ++take) {
                const float force = layer == 0 ? 0.3f : layer == 1 ? 0.62f : 1.0f;
                const auto seed = static_cast<std::uint32_t>(100 + d * 10 + layer * 3 + take);
                drumSounds[d].push_back(add("drum", [=] { return taiko(skins[static_cast<std::size_t>(d)], force, seed); }));
            }
    constexpr std::array<float, kBells> primes{146.83f, 220.0f, 174.61f, 261.63f, 293.66f};
    for (int b = 0; b < kBells; ++b)
        bellSounds[b] = add("bell", [=] { return bell(primes[static_cast<std::size_t>(b)], b == 0 ? 15.0f : 11.0f, static_cast<std::uint32_t>(40 + b)); });
    dropSounds = static_cast<int>(recipes.size());
    for (int k = 0; k < 14; ++k) add("drip", [=] { return drip(static_cast<std::uint32_t>(500 + k)); });
    tickSound = add("tick", [] { return rim(1118); });
    recipes.back().wanted = 0;

    announce();
    water();
    fire();
    drumming();
    censers();
    storm();
    bridges();
    eye();
    triumph();
    skyfall();
    grace();
    for (Cue &c : cues) {
        const double b = c.heard / kBar;
        if (c.length > 0) continue;
        if (b > kChant - 0.1 && b < kChant + 3.95) c.volume *= 0.84f;
        else if (b > kStorm - 0.1 && b < kStorm + 7.95) c.volume *= 0.8f;
        else if (b >= kStorm + 7.95 && b < kStormHush - 0.05) c.volume *= 0.88f;
        else if (b > kTriumph - 3 && b < kTriumph - 0.05) c.volume *= 0.7f;
        else if (b > kTriumph + 0.1 && b < kReturn - 0.05) c.volume *= 0.86f;
    }

    for (Cue &c : cues) {
        const Vec3 from = c.mover == Mover::None ? c.place : moverPlace(c.mover, c.heard);
        const double late = c.travels ? static_cast<double>(numen::length(from - Vec3{0, kHead, 0}) / kSound) : 0.0;
        c.emitted = std::max(c.heard - late, 0.0);
        Recipe &r = recipes[static_cast<std::size_t>(c.sound)];
        r.wanted = std::min(r.wanted, c.emitted);
    }
    std::stable_sort(cues.begin(), cues.end(), [](const Cue &a, const Cue &b) { return a.emitted < b.emitted; });
    for (auto &d : drums) std::stable_sort(d.begin(), d.end(), [](const Hit &a, const Hit &b) { return a.at < b.at; });
    for (auto &b : bells) std::stable_sort(b.begin(), b.end(), [](const Hit &a, const Hit &b2) { return a.at < b2.at; });
    std::stable_sort(flashes.begin(), flashes.end(), [](const Hit &a, const Hit &b) { return a.at < b.at; });
    std::stable_sort(drops.begin(), drops.end(), [](const Drop &a, const Drop &b) { return a.at < b.at; });
}

void Piece::announce() {
    const auto play = [&](double at, int sound, Vec3 place, float volume, float near, Bus bus, float send, float spread = 0) {
        Cue c;
        c.heard = c.emitted = at;
        c.sound = sound;
        c.place = place;
        c.volume = volume;
        c.near = near;
        c.bus = bus;
        c.send = send;
        c.spread = spread;
        c.travels = false;
        herald.push_back(c);
    };
    const std::size_t first = recipes.size();
    const double hit = kHeraldHit;
    const int climb = add("rise", [] { return rise(static_cast<float>(kHeraldHit), 3001); });
    play(0, climb, ringAt(7, 6, 0.75f), 0.5f, 7, Bus::Effects, 0.3f);
    play(0.004, climb, ringAt(7, 6, 0.25f), 0.5f, 7, Bus::Effects, 0.3f);
    const int rush = add("gust", [] { return gust(2.8f, 3002); });
    play(0.5, rush, ringAt(5, 3, 0.5f), 0.7f, 5, Bus::Effects, 0.3f, 0.4f);
    constexpr std::array<std::array<int, 3>, 4> chords{{{62, 69, 78}, {57, 65, 74}, {50, 62, 69}, {38, 46, 50}}};
    for (std::size_t p = 0; p < 4; ++p) {
        const Voice voice = std::array<Voice, 4>{Voice::Soprano, Voice::Alto, Voice::Tenor, Voice::Bass}[p];
        const int sung = add("choir", [=] {
            const std::vector<Sung> line{{0.15, 1.2, chords[p][0], Vowel::Oo, 0.35f}, {1.35, hit - 1.38, chords[p][1], Vowel::Ah, 0.7f}, {hit, 3.7, chords[p][2], Vowel::Ah, 1.0f}};
            return choir(line, voice, 14, 7.6, static_cast<std::uint32_t>(3010 + p));
        });
        play(0, sung, kChoir[p], 0.74f, 24, Bus::Music, 0.45f, 0.12f);
    }
    for (int side = 0; side < 2; ++side) {
        const int blown = add("horns", [=] {
            const int by = side == 0 ? 0 : -12;
            const std::vector<Sung> line{{hit, 0.44, 62 + by, Vowel::Ah, 0.95f}, {hit + 0.5, 0.44, 69 + by, Vowel::Ah, 0.95f}, {hit + 1.0, 2.9, 74 + by, Vowel::Ah, 1.0f}};
            return horns(line, 6, 1.0f, 7.4, static_cast<std::uint32_t>(3021 + side));
        });
        play(0, blown, side == 0 ? kHornLeft : kHornRight, 0.68f, 20, Bus::Music, 0.35f, 0.08f);
    }
    const int brass = add("braam", [] { return braam(26, 4.6f, 3031); });
    play(hit, brass, kBrass, 0.8f, 22, Bus::Music, 0.4f, 0.3f);
    const int below = add("depth", [] { return depth(36.7f, 4.0f); });
    play(hit, below, {0, 1, -12}, 0.6f, 12, Bus::Music, 0.1f, 0.6f);
    const int gong = add("tamtam", [] { return tamtam(8.0f, 3041); });
    play(hit, gong, ringAt(17, 9, 0), 0.8f, 18, Bus::Effects, 0.35f, 0.25f);
    const std::array<int, 2> giants{add("colossus", [] { return colossus(3051); }), add("colossus", [] { return colossus(3052); })};
    for (const auto &[at, force] : {std::pair{0.0, 1.0f}, std::pair{0.5, 0.5f}, std::pair{1.0, 0.85f}, std::pair{2.5, 0.35f}, std::pair{3.0, 0.45f}})
        for (int k = 0; k < 2; ++k) play(hit + at, giants[static_cast<std::size_t>(k)], ringAt(15, 2.5f, 0.5f * static_cast<float>(k)), 0.95f * force, 15, Bus::Effects, 0.25f);
    const std::array<int, 3> skins{add("drum", [] { return taiko(54, 1.0f, 3061); }), add("drum", [] { return taiko(66, 1.0f, 3062); }), add("drum", [] { return taiko(82, 1.0f, 3063); })};
    for (double at : {0.0, 1.0})
        for (int d = 0; d < kDrums; ++d) play(hit + at + 0.003 * d, skins[static_cast<std::size_t>(d % 3)], drumPlace(d), at > 0 ? 0.7f : 0.95f, 13, Bus::Effects, 0.15f);
    for (int n = 0; n < 12; ++n) {
        const float u = static_cast<float>(n) / 12.0f;
        play(hit - 1.2 + 0.1 * n, skins[static_cast<std::size_t>(n % 3)], drumPlace(n), 0.15f + 0.6f * u * u, 13, Bus::Effects, 0.15f);
    }
    const int away = add("gust", [] { return gust(2.6f, 3071); });
    play(kHeraldLeaves - 0.7, away, ringAt(4, 3, 0.2f), 0.7f, 4, Bus::Effects, 0.45f, 0.2f);
    std::stable_sort(herald.begin(), herald.end(), [](const Cue &a, const Cue &b) { return a.emitted < b.emitted; });
    for (std::size_t k = first; k < recipes.size(); ++k) recipes[k].wanted = -1;
}

void Piece::water() {
    const double end = pieceLength();
    struct Shower {
        double from, to;
        float volume, in, out;
    };
    constexpr std::array<Shower, 2> showers{{{4.6, 9.6, 0.13f, 3.0f, 6.0f}, {kGather + 0.3, kEye + 4.2, 0.24f, 10.0f, 9.0f}}};
    for (int k = 0; k < 6; ++k) {
        const int rain = add("rain", [=] { return rainfall(9.0f + static_cast<float>(k) * 0.7f, static_cast<std::uint32_t>(700 + k)); }, true);
        for (const Shower &s : showers) {
            Cue &c = cue(bar(s.from), rain, ringAt(6.2f, 0.2f, (static_cast<float>(k) + 0.5f) / 6.0f), s.volume, 5.0f, Bus::Ambience);
            c.length = bar(s.to - s.from);
            c.fadeIn = s.in;
            c.fadeOut = s.out;
            c.spread = 0.18f;
            c.travels = false;
        }
    }
    for (int k = 0; k < 2; ++k) {
        const int gale = add("gale", [=] { return numen::audio::wind(kRate, 13.0f + 2.3f * static_cast<float>(k), 0.85f, static_cast<std::uint32_t>(761 + k)); }, true);
        for (const Trip &trip : kTrips) {
            const bool sea = trip.place == Place::SeaDusk || trip.place == Place::SeaNoon || trip.place == Place::SeaNight || trip.place == Place::SeaDawn, still = trip.place == Place::Glow;
            const float volume = still ? 0.07f : sea ? 0.22f : trip.place == Place::Ridge || trip.place == Place::SeaStorm || trip.place == Place::Dawn ? 0.5f : 0.36f;
            const double from = std::max(trip.from - 1.0, 0.0), to = std::min(trip.to + 1.0, static_cast<double>(kBarsInAll));
            Cue &c = cue(bar(from), gale, {}, volume, 3.0f, Bus::Ambience);
            c.mover = k == 0 ? Mover::GaleLeft : Mover::GaleRight;
            c.length = bar(to - from);
            c.fadeIn = 2.8f;
            c.fadeOut = 2.8f;
            c.spread = 0.12f;
            c.air = 0;
            c.travels = false;
        }
        const int sea = add("surf", [=] { return seamless(numen::audio::surf(kRate, 15.0f + 2.0f * static_cast<float>(k), static_cast<std::uint32_t>(771 + k)), 1.2f); }, true);
        for (const Trip &trip : kTrips) {
            if (trip.place != Place::SeaDusk && trip.place != Place::SeaNoon && trip.place != Place::SeaNight && trip.place != Place::SeaStorm && trip.place != Place::SeaDawn && trip.place != Place::Glow) continue;
            const bool still = trip.place == Place::Glow;
            Cue &c = cue(bar(trip.from - 0.7), sea, ringAt(7, -4, k == 0 ? 0.8f : 0.2f), trip.place == Place::SeaStorm ? 0.75f : still ? 0.3f : 0.5f, 7.0f, Bus::Ambience);
            c.length = bar(std::min(trip.to + 0.7, static_cast<double>(kBarsInAll)) - trip.from + 0.7);
            c.fadeIn = still ? 6.0f : 2.2f;
            c.fadeOut = still ? 7.0f : 2.4f;
            c.spread = 0.3f;
            c.travels = false;
        }
    }
    const int wind = add("moan", [] { return moan(23, 801); }, true);
    Cue &w = cue(0, wind, {0, 33, 0}, 0.5f, 31.0f, Bus::Ambience);
    w.length = std::min(end, bar(kEnd + 3.0));
    w.fadeIn = 4.0f;
    w.fadeOut = 6.0f;
    w.spread = 0.3f;
    w.send = 0.4f;
    w.travels = false;

    const int low = add("drone", [] { return drone(26, static_cast<float>(27.0 * kBar), 811); });
    for (int k = 0; k < 2; ++k) {
        Cue &c = cue(bar(0.5 + 0.15 * k), low, ringAt(18, 1.5f, k == 0 ? 0.8f : 0.2f), 0.34f, 18.0f, Bus::Music);
        c.length = bar(25.6);
        c.fadeIn = 7.0f;
        c.fadeOut = 5.0f;
        c.spread = 0.35f;
        c.pitch = k == 0 ? 1.0f : 1.0029f;
        c.travels = false;
    }

    Dice dice(4242);
    auto falling = [&](double from, double to, double gap) {
        for (double t = from; t < to; t += gap * static_cast<double>(dice.range(0.5f, 1.6f))) {
            const Vec3 place = ringAt(dice.range(2.9f, 12.0f), 0.05f, dice.unit());
            Cue &c = cue(t, dropSounds + static_cast<int>(dice.unit() * 13.99f), place, dice.range(0.5f, 1.0f), 5.5f);
            c.pitch = dice.range(0.8f, 1.2f);
            c.send = 0.7f;
            drops.push_back({t, place});
        }
    };
    falling(bar(4.9), bar(8.0), 0.5);
    falling(bar(kShout + 0.8), bar(kCensing + 1.0), 0.8);
    falling(bar(kEye + 3.0), bar(kEye + 4.5), 0.6);

    const int sigh = add("breath", [] { return breath(4.6f, 821); });
    for (double at : {bar(1.6), bar(5.9)}) {
        Cue &c = cue(at, sigh, {}, 0.62f, 0.8f, Bus::Voice);
        c.mover = Mover::Breath;
        c.air = 0;
        c.length = 4.6;
        c.send = 0.12f;
    }
    const int secret = add("whisper", [] { return whisper(static_cast<float>(3.0 * kBar), 831); });
    Cue &s = cue(bar(3.9), secret, {}, 0.6f, 0.5f, Bus::Voice);
    s.mover = Mover::Whisper;
    s.air = 0;
    s.length = 3.0 * kBar;
    s.send = 0.1f;

    const std::vector<Vec3> far{{-2600, 1900, -900}, {-2350, 1200, -1100}, {-2500, 500, -1000}, {-2420, 0, -1080}};
    const double arrives = bar(6.6);
    const int roll = add("thunder", [far] { return numen::audio::thunder(far, Vec3{0, kHead, 0}, 77, kRate, 0.7f, 1.2f); });
    Cue &t = cue(arrives, roll, {-90, 60, -40}, 0.5f, 110.0f, Bus::Ambience);
    t.travels = false;
    t.spread = 0.5f;
    t.send = 0.25f;
    flashes.push_back({arrives - 5.2, 0.25f});
}

void Piece::fire() {
    const int spark = add("ignite", [] { return ignite(901); }), spark2 = add("ignite", [] { return ignite(902); }), spark3 = add("ignite", [] { return ignite(903); });
    const std::array<int, 3> sparks{spark, spark2, spark3};
    Cue &first = cue(bar(9) - 0.04, spark, ringAt(kTroughRing, 1.4f, 0), 0.95f, 14.0f);
    first.send = 0.3f;
    const int front = add("torch", [] { return torch(8.3f, 911); }, true);
    Cue &low = cue(bar(9), front, {}, 0.95f, 13.0f);
    low.mover = Mover::Trough;
    low.length = bar(3.05);
    low.fadeIn = 0.15f;
    low.fadeOut = 0.35f;
    low.send = 0.15f;
    Cue &high = cue(bar(12.5), front, {}, 1.0f, 20.0f);
    high.mover = Mover::Crown;
    high.length = bar(2.5);
    high.fadeIn = 0.2f;
    high.fadeOut = 0.3f;
    high.pitch = 1.16f;
    high.send = 0.2f;
    Cue &lift = cue(bar(12.42), spark3, ringAt(kCrownRing, 11.0f, 0), 0.9f, 22.0f);
    lift.send = 0.4f;
    for (int b = 0; b < kBowls; ++b) {
        const float turn = (static_cast<float>(b) + 0.5f) / kBowls;
        double at = bar(9);
        while (troughTurn(at) < turn) at += 0.004;
        Cue &c = cue(at + 0.05, sparks[static_cast<std::size_t>(b % 3)], bowlPlace(b), 0.55f + 0.05f * static_cast<float>(b), 19.0f);
        c.pitch = 0.9f + 0.03f * static_cast<float>(b);
        c.send = 0.25f;
        const int burning = add("hearth", [=] { return hearth(8.0f + 0.61f * static_cast<float>(b), static_cast<std::uint32_t>(920 + b)); }, true);
        const double out = bar(kEnd + 1.6 + 2.0 * static_cast<double>(turn));
        for (const auto &[from, to] : indoors(at + 0.12, out)) {
            Cue &h = cue(from, burning, bowlPlace(b), 0.3f, 18.0f, Bus::Ambience);
            h.length = to - from;
            h.fadeIn = from > at + 0.2 ? 1.6f : 0.8f;
            h.fadeOut = 1.6f;
            h.travels = false;
        }
    }
    for (int k = 0; k < 8; ++k) {
        Cue &c = cue(bar(15) + 0.012 * k, sparks[static_cast<std::size_t>(k % 3)], bowlPlace(k), 0.8f, 19.0f);
        c.pitch = 0.78f + 0.035f * static_cast<float>(k % 4);
        c.send = 0.4f;
    }
    const int fall = add("depth", [] { return depth(36.7f, 5.0f); });
    Cue &boom = cue(bar(15), fall, {0, 1, -12}, 0.75f, 12.0f, Bus::Music);
    boom.travels = false;
    boom.spread = 0.6f;

    std::vector<Sung> tenor = sing(0, {{8, 45}, {8, 45}, {8, 46}, {4, 45}}, Vowel::Oo, 0.75f), bass = sing(0, {{8, 38}, {8, 38}, {8, 34}, {4, 33}}, Vowel::Oo, 0.85f);
    std::vector<Sung> alto = sing(0, {{8, 0}, {8, 53}, {8, 53}, {4, 52}}, Vowel::Oo, 0.6f), top = sing(0, {{8, 0}, {8, 0}, {8, 62}, {4, 61}}, Vowel::Oo, 0.55f);
    swell(tenor, 0.45f, 1);
    swell(bass, 0.45f, 1);
    const std::array<std::pair<Voice, std::vector<Sung>>, 4> parts{{{Voice::Soprano, top}, {Voice::Alto, alto}, {Voice::Tenor, tenor}, {Voice::Bass, bass}}};
    for (std::size_t p = 0; p < parts.size(); ++p) {
        const auto part = parts[p];
        const int hum = add("choir", [=] { return choir(part.second, part.first, 9, 7.35 * kBar, static_cast<std::uint32_t>(1000 + p)); });
        Cue &c = cue(bar(8.5), hum, kChoir[p], p < 2 ? 0.3f : 0.4f, 24.0f, Bus::Music);
        c.spread = 0.12f;
        c.send = 0.35f;
    }
    const int climb = add("rise", [] { return rise(static_cast<float>(2.0 * kBar), 941); });
    for (double end : {bar(kVow), bar(kAll), bar(kRefrain), bar(kVowAgain), bar(kStorm), bar(kStormAgain), bar(kTriumph), bar(kCrownOfIt)}) {
        Cue &c = cue(end - 2.0 * kBar, climb, {}, end > bar(20) ? 0.62f : 0.5f, 6.0f);
        c.mover = Mover::Riser;
        c.length = 2.0 * kBar;
        c.send = 0.2f;
    }
}

void Piece::drumming() {
    std::array<int, 4> ticks{};
    for (int k = 0; k < 4; ++k) ticks[static_cast<std::size_t>(k)] = add("shime", [=] { return shime(static_cast<std::uint32_t>(1100 + k)); });
    std::array<int, 2> beats{add("pulse", [] { return pulse(1, 1151); }), add("pulse", [] { return pulse(0.4f, 1153); })};
    std::array<int, 3> snares{}, hats{};
    for (int k = 0; k < 3; ++k) {
        snares[static_cast<std::size_t>(k)] = add("snare", [=] { return snare(static_cast<std::uint32_t>(1161 + k)); });
        hats[static_cast<std::size_t>(k)] = add("hat", [=] { return hat(static_cast<std::uint32_t>(1171 + k)); });
    }
    std::array<int, 3> rims{};
    for (int k = 0; k < 3; ++k) rims[static_cast<std::size_t>(k)] = add("rim", [=] { return rim(static_cast<std::uint32_t>(1110 + k)); });
    std::array<int, 2> giants{add("colossus", [] { return colossus(1121); }), add("colossus", [] { return colossus(1122); })};
    const int gong = add("tamtam", [] { return tamtam(9.0f, 1131); });
    std::map<int, int> strings;
    auto bow = [&](int pitch) {
        const auto found = strings.find(pitch);
        if (found != strings.end()) return found->second;
        return strings[pitch] = add("bowed", [=] { return bowed(pitch, 0.2f, static_cast<std::uint32_t>(1200 + pitch)); });
    };
    std::map<int, int> blasts;
    auto blast = [&](double at, int root, float volume, float seconds) {
        const int key = root * 100 + static_cast<int>(seconds * 10);
        auto found = blasts.find(key);
        if (found == blasts.end()) found = blasts.emplace(key, add("braam", [=] { return braam(root, seconds, static_cast<std::uint32_t>(1300 + root)); })).first;
        Cue &c = cue(at, found->second, kBrass, volume, 22.0f, Bus::Music);
        c.spread = 0.3f;
        c.send = 0.4f;
    };
    auto great = [&](double at, float force) {
        for (int k = 0; k < 2; ++k) {
            Cue &c = cue(at, giants[static_cast<std::size_t>(k)], ringAt(15, 2.5f, k == 0 ? 0.0f : 0.5f), 0.95f * force, 15.0f);
            c.send = 0.25f;
        }
        for (int d : {0, 4}) drums[d].push_back({at - 0.04, force});
    };
    auto crash = [&](double at, float volume) {
        Cue &c = cue(at, gong, ringAt(17, 9, 0.0f), volume, 18.0f);
        c.send = 0.35f;
        c.spread = 0.25f;
    };
    auto ostinato = [&](double at, const Chord &chord, float volume, int phase, int lift) {
        const int r = chord.root + 12 + lift;
        const std::array<int, 8> shape{r, r + chord.tones[2], r + 12, r + chord.tones[1] + 12, r + 12, r + chord.tones[2], r + 12, r + chord.tones[2]};
        for (int n = 0; n < 16; ++n) {
            const float accent = n % 4 == 0 ? 1.0f : n % 2 == 0 ? 0.72f : 0.56f;
            Cue &c = cue(at + n * kStepTime, bow(shape[static_cast<std::size_t>(n % 8)]), ringAt(8.5f, 6.0f, static_cast<float>((n + phase) % 8) / 8.0f), volume * accent, 9.0f, Bus::Music);
            c.send = 0.12f;
            if (n % 4 == 0) {
                Cue &d = cue(at + n * kStepTime, bow(r - 12), ringAt(9, 3.0f, 0.5f * static_cast<float>(n / 4 % 2)), volume * 0.8f, 9.0f, Bus::Music);
                d.send = 0.12f;
            }
        }
    };
    auto patter = [&](double at, float volume, int phase, int stride) {
        for (int n = 0; n < 16; ++n) {
            const float accent = n % 4 == 0 ? 1.0f : n % 4 == 2 ? 0.7f : 0.45f;
            Cue &c = cue(at + n * kStepTime, ticks[static_cast<std::size_t>((n * 3 + phase) % 4)], ringAt(6.5f, 2.2f, static_cast<float>(((n * stride + phase) % 16 + 16) % 16) / 16.0f), volume * accent, 6.5f);
            c.pitch = 1.0f + 0.01f * static_cast<float>(n % 5 - 2);
            c.send = 0.2f;
        }
    };
    auto drive = [&](double at, float volume, bool doubled, bool fill, int bar) {
        for (int n = 0; n < 16; n += doubled ? 2 : 4) {
            const bool strong = n % 4 == 0;
            Cue &c = cue(at + n * kStepTime, beats[strong ? 0 : 1], ringAt(6.0f, 1.2f, static_cast<float>((n / 4 + bar) % 4) / 4.0f), volume * (strong ? 1.0f : 0.6f), 6.0f);
            c.send = 0.05f;
        }
        for (int n : {4, 12, 13, 14, 15}) {
            if (n > 12 && !fill) continue;
            const float turn = n == 4 ? 0.3f : n == 12 ? 0.7f : 0.7f + 0.2f * static_cast<float>(n - 12);
            Cue &c = cue(at + n * kStepTime, snares[static_cast<std::size_t>(n % 3)], ringAt(8.0f, 3.0f, turn), volume * (n > 12 ? 0.44f : 0.6f), 8.0f);
            c.send = 0.5f;
        }
        for (int n = 0; n < 16; ++n) {
            Cue &c = cue(at + n * kStepTime, hats[static_cast<std::size_t>(n * 7 % 3)], ringAt(4.0f, 2.8f, static_cast<float>((n + bar * 4) % 16) / 16.0f), volume * (n % 2 == 0 ? 0.4f : 0.27f), 4.0f);
            c.send = 0.12f;
        }
    };
    auto roll = [&](double from, double to, float low, float high, float turns, float start) {
        const double span = to - from;
        double at = from;
        while (at < to - 0.02) {
            const float u = static_cast<float>((at - from) / span);
            strike(at, static_cast<int>(std::lround((start + turns * u) * kDrums)), low + (high - low) * u);
            at += kStepTime * (u < 0.5f ? 1.0 : 0.5);
        }
    };

    auto everyone = [&](double at, float force) {
        for (int d = 0; d < kDrums; ++d) strike(at + 0.003 * d, d, force);
    };
    auto heart = [&](double at, float force) {
        for (double lub : {0.0, 0.75}) {
            Cue &c = cue(at + lub * kBeat, giants[lub > 0 ? 1 : 0], ringAt(14, 2, 0.5f), force * (lub > 0 ? 0.65f : 1.0f), 14.0f);
            c.send = 0.3f;
        }
    };
    auto shout = [&](double at, int side, const std::vector<std::tuple<double, double, int>> &notes, float volume, double seconds) {
        std::vector<Sung> line;
        for (const auto &[beat, length, pitch] : notes) line.push_back({beat * kBeat, length * kBeat, pitch, Vowel::Ah, 1.0f});
        const Voice voice = std::array<Voice, 4>{Voice::Soprano, Voice::Alto, Voice::Tenor, Voice::Bass}[static_cast<std::size_t>(side)];
        const int made = add("chant", [=] { return choir(line, voice, 13, seconds, static_cast<std::uint32_t>(1480 + side)); });
        Cue &c = cue(at, made, kChoir[static_cast<std::size_t>(side)], volume, 24.0f, Bus::Music);
        c.spread = 0.1f;
        c.send = 0.4f;
    };

    crash(bar(kVow), 0.6f);
    for (int b = kVow; b < kFireEnd; ++b) {
        const float grow = static_cast<float>(b - kVow) / 7.0f;
        if (b % 2 == 0) great(bar(b), 0.55f + 0.3f * grow);
        else heart(bar(b), 0.3f + 0.2f * grow);
        ostinato(bar(b), std::array<Chord, 8>{kDm, kBb, kF, kC, kDm, kBb, kGm, kA}[static_cast<std::size_t>(b - kVow)], 0.06f + 0.16f * grow, b % 2 * 4, 0);
    }
    roll(bar(kFireEnd - 1), bar(kFireEnd) - kStepTime, 0.18f, 0.85f, 2.0f, 0.5f);
    great(bar(kFireEnd), 1.0f);
    crash(bar(kFireEnd), 0.85f);
    everyone(bar(kFireEnd), 0.95f);
    blast(bar(kFireEnd), 26, 0.55f, 6.5f);
    heart(bar(kFireEnd + 2), 0.34f);
    heart(bar(kFireEnd + 3), 0.42f);

    crash(bar(kDrumsIn), 0.5f);
    great(bar(kDrumsIn), 0.9f);
    for (int k = 0; k < 4; ++k) {
        const double at = bar(kDrumsIn + k);
        const bool back = k % 2 == 1;
        const int here = back ? 4 : 0;
        if (k > 0) strike(at, here, 0.95f);
        strike(at + 6 * kStepTime, here, 0.5f);
        strike(at + 8 * kStepTime, here, 0.8f);
        strike(at + 11 * kStepTime, back ? 5 : 1, 0.45f);
        strike(at + 12 * kStepTime, back ? 3 : 7, 0.6f);
        strike(at + 14 * kStepTime, here, 0.66f);
        for (int n : {4, 10, 13}) {
            Cue &c = cue(at + n * kStepTime, rims[static_cast<std::size_t>(n % 3)], drumPlace(back ? 6 : 2), 0.42f, 13.0f);
            c.send = 0.4f;
        }
    }
    for (int k = 0; k < 4; ++k) {
        const int b = kCircle - 4 + k;
        const double at = bar(b);
        const int pair = k * 2 % 8 + 1;
        const float force = 0.7f + 0.09f * static_cast<float>(k);
        for (int half = 0; half < 2; ++half) {
            const int drum = pair + 4 * half;
            for (int n : {0, 2, 3, 6}) strike(at + (half * 8 + n) * kStepTime, drum, force * (n == 0 ? 1.0f : n == 3 ? 0.55f : 0.8f));
            strike(at + (half * 8 + 4) * kStepTime, drum + 1, force * 0.6f);
            strike(at + (half * 8 + 5) * kStepTime, drum + 1, force * 0.5f);
        }
        great(at, 0.6f + 0.08f * static_cast<float>(k));
        patter(at, 0.22f + 0.04f * static_cast<float>(k), b % 2 * 8, k % 2 == 0 ? 1 : -1);
    }
    roll(bar(kCircle - 0.5), bar(kCircle) - kStepTime, 0.45f, 0.9f, 1.0f, 0.0f);
    for (int b = kCircle; b < kHush; ++b) {
        const double at = bar(b);
        const int k = b - kCircle;
        const float grow = static_cast<float>(k) / 3.0f;
        great(at, 0.75f + 0.2f * grow);
        for (int n = 0; n < 16; ++n) {
            const int stride = k < 2 ? 2 : 1;
            if (n % stride != 0) continue;
            const int drum = k < 2 ? k * 8 + n / 2 : n;
            strike(at + n * kStepTime, k % 2 == 0 ? drum : -drum, (n % 4 == 0 ? 0.95f : 0.55f) + 0.05f * grow);
        }
        patter(at, 0.26f + 0.2f * grow, b % 2 * 8, k % 2 == 0 ? -1 : 1);
        drive(at, 0.5f + 0.2f * grow, k >= 2, k == 3, b);
    }
    great(bar(kHush), 1.0f);
    everyone(bar(kHush), 0.95f);
    crash(bar(kHush), 0.6f);
    for (int k = 0; k < 4; ++k) {
        const double at = bar(kHush + k);
        if (k > 0) heart(at, 0.36f + 0.05f * static_cast<float>(k));
        patter(at, 0.13f + 0.03f * static_cast<float>(k), k % 2 * 8, k % 2 == 0 ? 1 : -1);
        ostinato(at, kDm, 0.07f + 0.03f * static_cast<float>(k), k % 2 * 4, 0);
        for (int n : {6, 10, 11, 14}) strike(at + n * kStepTime, k * 3 + n, 0.3f + 0.04f * static_cast<float>(k));
    }
    for (int k = 0; k < 4; ++k) {
        const double at = bar(kGrowl + k);
        const float grow = static_cast<float>(k) / 3.0f;
        great(at, 0.55f + 0.35f * grow);
        for (int n = 0; n < 16; ++n) strike(at + n * kStepTime, (k % 2 == 0 ? n : -n) / 2 + n % 2 * 4, (n % 4 == 0 ? 0.6f : 0.32f) + 0.3f * grow);
        drive(at, 0.42f + 0.3f * grow, k >= 2, k % 2 == 1, k);
        patter(at, 0.24f + 0.2f * grow, k % 2 * 8, -1);
        ostinato(at, k < 2 ? kDm : k == 2 ? kGm : kA, 0.17f + 0.13f * grow, k % 2 * 4, 0);
    }
    roll(bar(kAll - 1), bar(kAll) - kStepTime, 0.5f, 1.0f, 4.0f, 0.0f);

    constexpr std::array<Chord, 8> circle{kDm, kDm, kBb, kC, kDm, kF, kGm, kA};
    crash(bar(kAll), 0.9f);
    crash(bar(kAll + 4), 0.6f);
    for (int k = 0; k < 8; ++k) {
        const double at = bar(kAll + k);
        const Chord &chord = circle[static_cast<std::size_t>(k)];
        for (int n : {0, 3, 6, 10, 12}) everyone(at + n * kStepTime, n == 0 ? 1.0f : 0.8f);
        for (int n : {1, 2, 4, 5, 7, 8, 9, 11, 13, 14, 15}) strike(at + n * kStepTime, (k % 2 == 0 ? n : -n) + k, 0.44f);
        great(at, k % 2 == 0 ? 1.0f : 0.8f);
        drive(at, 0.94f, true, k % 4 == 3, k);
        patter(at, 0.48f, k % 2 * 8, k % 2 == 0 ? 1 : -1);
        ostinato(at, chord, 0.32f, k % 2 * 4, k >= 4 ? 12 : 0);
        blast(at, chord.root - (chord.root >= 36 ? 12 : 0), k % 2 == 0 ? 0.56f : 0.44f, 2.7f);
        const int root = chord.root + (chord.root < 38 ? 12 : 0);
        shout(at, 3, {{0, 0.45, root}, {0.75, 0.45, root}, {1.5, 0.8, root}}, 0.5f, 3.0);
        shout(at, 2, {{0, 0.45, root + 7}, {0.75, 0.45, root + 7}, {1.5, 0.8, root + 7}}, 0.45f, 3.0);
    }
    for (double beat : {0.0, 1.5, 3.0, 4.0, 4.5, 5.0}) {
        everyone(bar(kTag) + beat * kBeat, 1.0f);
        great(bar(kTag) + beat * kBeat, beat < 4 ? 1.0f : 0.7f);
    }
    blast(bar(kTag), 26, 0.6f, 2.7f);
    blast(bar(kTag + 1), 21, 0.6f, 2.7f);
    roll(bar(kTag + 1) + 1.5 * kBeat, bar(kRing) - kStepTime, 0.4f, 1.0f, 3.0f, 0.0f);
    great(bar(kRing), 1.0f);
    crash(bar(kRing), 0.9f);
    everyone(bar(kRing), 1.0f);
    blast(bar(kRing), 26, 0.8f, 6.5f);

    constexpr std::array<Chord, 32> ride{kDm, kDm, kBb, kBb, kF, kF, kC, kC, kDm, kDm, kBb, kBb, kBb, kC, kF, kF, kBb, kC, kGm, kA, kBb, kBb, kF, kF, kC, kC, kDm, kDm, kBb, kGm, kA, kA};
    crash(bar(kSoar), 0.5f);
    crash(bar(kHigh), 0.45f);
    crash(bar(kRefrain), 0.9f);
    crash(bar(kRefrain + 6), 0.55f);
    for (int b = kSoar; b < kLand; ++b) {
        const double at = bar(b);
        const Chord &chord = ride[static_cast<std::size_t>(b - kSoar)];
        const int phase = b * 3, since = b - kSoar;
        const bool full = b >= kRefrain, light = b >= kHigh && !full, last = b == kLand - 1 || b == kRefrain - 1;
        int step = 0;
        if (light) {
            for (int n : {0, 6, 8, 14}) strike(at + n * kStepTime, phase + step++, n == 0 ? 0.8f : 0.45f);
            if (since % 2 == 0) great(at, 0.7f);
            patter(at, 0.24f, b % 2 * 8, -1);
        } else {
            for (int n : {0, 3, 6, 8, 11, 14}) {
                if (last && n >= 8) break;
                strike(at + n * kStepTime, phase + step, n == 0 || n == 8 ? 0.97f : 0.64f);
                if (full) strike(at + n * kStepTime + 0.004, phase + step + 4, 0.7f);
                ++step;
            }
            if (since >= 4 && !last)
                for (int n : {2, 5, 10, 13, 15}) strike(at + n * kStepTime, phase + 4 + n, full ? 0.44f : 0.34f);
            if (!last) drive(at, full ? 0.95f : since < 4 ? 0.62f : 0.76f, full || since >= 8, b % 4 == 1, b);
            if (since >= 2 && !last) patter(at, full ? 0.5f : 0.34f, b % 2 * 8, 1);
            if (full ? b % 2 == 0 : since % 4 == 0) great(at, full ? 1.0f : 0.8f);
        }
        ostinato(at, chord, light ? 0.24f : full ? 0.34f : 0.18f + 0.012f * static_cast<float>(since), b % 2 * 4, full ? 12 : 0);
        if (full) blast(at, chord.root - (chord.root >= 36 ? 12 : 0), b % 2 == 0 ? 0.56f : 0.42f, 2.7f);
        else if (!light && since % 2 == 0) blast(at, chord.root - 12, 0.46f, 4.6f);
    }
    roll(bar(kRefrain - 0.5), bar(kRefrain) - kStepTime, 0.5f, 1.0f, 2.0f, 0.0f);
    roll(bar(kLand - 0.5), bar(kLand) - kStepTime, 0.5f, 1.0f, 2.0f, 0.0f);
    great(bar(kLand), 1.0f);
    crash(bar(kLand), 0.9f);
    everyone(bar(kLand), 1.0f);
    blast(bar(kLand), 26, 0.75f, 6.5f);

    for (int k = 1; k < 4; ++k) heart(bar(kLand + k), 0.36f + 0.06f * static_cast<float>(k));
    roll(bar(kChant - 1), bar(kChant) - kStepTime, 0.16f, 0.9f, 2.0f, 0.5f);

    great(bar(kChant), 1.0f);
    crash(bar(kChant), 0.7f);
    constexpr std::array<Chord, 8> oath{kDm, kDm, kBb, kC, kDm, kF, kGm, kA};
    for (const int start : {kChant, kVowAgain}) {
        const bool again = start == kVowAgain;
        std::vector<Sung> low, high;
        for (int k = 0; k < 8; ++k) {
            const Chord &chord = oath[static_cast<std::size_t>(k)];
            const int root = chord.root + (chord.root < 38 ? 12 : 0);
            const float grow = again ? 1.0f : 0.66f + 0.3f * static_cast<float>(k) / 7.0f;
            for (const auto &[beat, length] : {std::pair{0.0, 0.42}, std::pair{0.75, 0.42}, std::pair{1.5, 0.9}, std::pair{2.5, 0.42}, std::pair{3.0, 0.9}}) {
                const double from = k * kBar + beat * kBeat;
                low.push_back({from, length * kBeat, root, beat == 1.5 ? Vowel::Oh : Vowel::Ah, grow});
                if (k >= 4 || again) high.push_back({from, length * kBeat, root + chord.tones[beat == 1.5 || beat == 3.0 ? 2 : 1] + 12, beat == 1.5 ? Vowel::Oh : Vowel::Ah, grow});
            }
        }
        if (again) {
            low.push_back({8.0 * kBar, 1.7 * kBar, 38, Vowel::Ah, 1.0f});
            high.push_back({8.0 * kBar, 1.7 * kBar, 57, Vowel::Ah, 1.0f});
        }
        const double long_ = (again ? 10.1 : 8.3) * kBar;
        for (int side = 0; side < 2; ++side) {
            const int men = add("chant", [=] { return choir(low, side == 0 ? Voice::Bass : Voice::Tenor, 14, long_, static_cast<std::uint32_t>(1450 + side)); });
            Cue &c = cue(bar(start), men, kChoir[static_cast<std::size_t>(2 + side)], again ? 0.72f : 0.62f, 24.0f, Bus::Music);
            c.spread = 0.1f;
            c.send = 0.35f;
            const int women = add("chant", [=] { return choir(high, side == 0 ? Voice::Alto : Voice::Soprano, 12, long_, static_cast<std::uint32_t>(1460 + side)); });
            Cue &w = cue(bar(start), women, kChoir[static_cast<std::size_t>(side)], again ? 0.62f : 0.52f, 24.0f, Bus::Music);
            w.spread = 0.1f;
            w.send = 0.4f;
        }
        for (int k = 0; k < 8; ++k) {
            const int b = start + k;
            const double at = bar(b);
            const bool last = k == 7, stopped = k == 3 && !again;
            const Chord &chord = oath[static_cast<std::size_t>(k)];
            const float lift = again ? 0.18f : 0.0f;
            for (int n : {0, 3, 6, 10, 12}) {
                if (last && n >= 8) break;
                for (int d = 0; d < (again ? 8 : 4); ++d) strike(at + n * kStepTime + 0.003 * d, again ? d : d * 2 + k % 2, n == 0 ? 1.0f : 0.72f + lift);
            }
            if (!stopped && !last) {
                const int turns = k < 4 && !again ? 1 : 2;
                for (int n = 0; n < 16; ++n) {
                    if (n % 3 == 0 && n < 13) continue;
                    strike(at + n * kStepTime, (n * turns + b * 2) / (turns == 1 ? 2 : 1), 0.3f + lift + 0.02f * static_cast<float>(k));
                }
                drive(at, 0.6f + 0.04f * static_cast<float>(k) + lift, k >= 4 || again, k % 4 == 2, b);
                if (k >= 2 || again) patter(at, 0.28f + 0.02f * static_cast<float>(k) + 0.5f * lift, b % 2 * 8, b % 2 == 0 ? 1 : -1);
            }
            if (k % 2 == 0 || again) great(at, again ? 1.0f : 0.88f);
            if (k >= 4 || again) {
                ostinato(at, chord, again ? 0.34f : 0.26f, b % 2 * 4, again ? 12 : 0);
                blast(at, chord.root - (chord.root >= 36 ? 12 : 0), again ? 0.6f : 0.44f, 2.7f);
            }
        }
        crash(bar(start + 4), 0.6f);
    }
    crash(bar(kParley), 0.8f);
    crash(bar(kVowAgain), 0.95f);
    everyone(bar(kParley), 1.0f);
    constexpr std::array<Chord, 4> parley{kBb, kC, kGm, kA};
    for (int k = 0; k < 4; ++k) {
        const double at = bar(kParley + k);
        const Chord &chord = parley[static_cast<std::size_t>(k)];
        const int root = chord.root + (chord.root < 38 ? 12 : 0);
        const float force = 0.8f + 0.06f * static_cast<float>(k);
        great(at, force);
        for (double beat : {0.0, 0.75}) for (int d : {5, 6, 7}) strike(at + beat * kBeat + 0.003 * d, d, force);
        for (double beat : {2.0, 2.75}) for (int d : {1, 2, 3}) strike(at + beat * kBeat + 0.003 * d, d, force);
        shout(at, 3, {{0, 0.45, root}, {0.75, 1.0, root}}, 0.62f, 2.4);
        shout(at, 2, {{0, 0.45, root + 7}, {0.75, 1.0, root + 7}}, 0.56f, 2.4);
        shout(at + 2 * kBeat, 0, {{0, 0.45, root + 24}, {0.75, 1.0, root + 24}}, 0.5f, 2.4);
        shout(at + 2 * kBeat, 1, {{0, 0.45, root + 12 + chord.tones[1]}, {0.75, 1.0, root + 12 + chord.tones[1]}}, 0.54f, 2.4);
        patter(at, 0.16f + 0.07f * static_cast<float>(k), k % 2 * 8, 1);
        ostinato(at, chord, 0.1f + 0.06f * static_cast<float>(k), k % 2 * 4, 0);
    }
    roll(bar(kVowAgain - 0.5), bar(kVowAgain) - kStepTime, 0.5f, 1.0f, 2.0f, 0.0f);
    roll(bar(kShout - 0.5), bar(kShout) - kStepTime, 0.5f, 1.0f, -2.0f, 0.0f);
    great(bar(kShout), 1.0f);
    crash(bar(kShout), 0.95f);
    everyone(bar(kShout), 1.0f);
    blast(bar(kShout), 26, 0.75f, 6.5f);

    const std::vector<Tune> call{{4, 0}, {4, 0}, {2.5f, 62}, {0.5f, 64}, {1, 65}, {4, 69}, {2.5f, 65}, {0.5f, 67}, {1, 69}, {4, 72}, {2.5f, 67}, {0.5f, 65}, {1, 64}, {4, 67},
                                 {2, 65}, {2, 69}, {4, 74}, {2, 70}, {2, 69}, {2, 65}};
    const std::vector<Sung> theme = sing(0, call, Vowel::Ah, 0.8f, 0.06f);
    const int left = add("horns", [=] { return horns(shifted(theme, -12), 5, 0.75f, 12.0 * kBar, 1401); });
    const int right = add("horns", [=] { return horns(shifted(theme, -12, 0.95f), 5, 0.7f, 12.0 * kBar, 1402); });
    Cue &l = cue(bar(kSoar), left, kHornLeft, 0.5f, 20.0f, Bus::Music);
    l.send = 0.35f;
    l.spread = 0.08f;
    Cue &r = cue(bar(kSoar), right, kHornRight, 0.5f, 20.0f, Bus::Music);
    r.send = 0.35f;
    r.spread = 0.08f;

    crash(bar(kCensing), 0.7f);
    crash(bar(kCensing + 8), 0.4f);
    crash(bar(kPraise), 0.85f);
    constexpr std::array<Chord, 10> praise{kDm, kDm, kBb, kBb, kF, kF, kC, kC, kGm, kA};
    for (int b = kCensing; b < kAmen; ++b) {
        const bool again = b >= kPraise;
        const float more = again ? 0.2f : 0.0f;
        if (b % 2 == 0) great(bar(b), again ? 0.95f : b == kCensing ? 0.9f : 0.7f);
        strike(bar(b) + 2 * kBeat, b * 3 + 2, 0.5f + more);
        strike(bar(b) + 2.5 * kBeat, b * 3 + 6, 0.32f + more);
        strike(bar(b) + 3.5 * kBeat, b * 3 + 5, 0.4f + more);
        if (!again) continue;
        const float grow = static_cast<float>(b - kPraise) / 9.0f;
        for (int n : {0, 6}) for (int d : {0, 4}) strike(bar(b) + n * kStepTime + 0.003 * d, d + b, 0.62f + 0.3f * grow);
        ostinato(bar(b), praise[static_cast<std::size_t>(b - kPraise)], 0.16f + 0.16f * grow, b % 2 * 4, 0);
        drive(bar(b), 0.3f + 0.4f * grow, b >= kPraise + 4, b == kPraise + 7, b);
        if (b % 2 == 0) blast(bar(b), praise[static_cast<std::size_t>(b - kPraise)].root - 12 + (praise[static_cast<std::size_t>(b - kPraise)].root < 36 ? 12 : 0), 0.4f, 4.6f);
    }
    roll(bar(kPraise - 0.5), bar(kPraise) - kStepTime, 0.3f, 0.71f, 1.0f, 0.0f);
    roll(bar(kAmen - 1), bar(kAmen) - kStepTime, 0.3f, 1.0f, 3.0f, 0.0f);
    great(bar(kAmen), 1.0f);
    crash(bar(kAmen), 0.95f);
    everyone(bar(kAmen), 1.0f);
    blast(bar(kAmen), 26, 0.6f, 6.5f);
    great(bar(kGather), 0.6f);
    for (int b = kGather; b < kStorm; ++b) {
        const float grow = static_cast<float>(b - kGather) / 3.0f;
        for (int n = 0; n < 4; ++n) {
            Cue &c = cue(bar(b) + n * kBeat, giants[static_cast<std::size_t>(n % 2)], ringAt(14, 2, 0.25f * static_cast<float>(n)), 0.22f + 0.4f * grow, 14.0f);
            c.send = 0.25f;
        }
        ostinato(bar(b), kA, 0.08f + 0.2f * grow, b % 2 * 4, 0);
    }
    roll(bar(kStorm - 2), bar(kStorm) - kStepTime, 0.16f, 0.71f, -4.0f, 0.5f);

    constexpr std::array<Chord, 16> march{kDm, kBb, kF, kC, kDm, kBb, kGm, kA, kDm, kBb, kF, kC, kBb, kC, kGm, kA};
    for (int b = kStorm; b < kEye; ++b) {
        if (b >= kStormHush && b < kStormAgain) continue;
        const double at = bar(b);
        const Chord &chord = march[static_cast<std::size_t>(b < kStormHush ? b - kStorm : b - kStormAgain + 8)];
        const bool turnaround = b == kStorm + 7 || b == kStormHush - 1 || b == kEye - 1;
        const int phase = b * 5;
        int step = 0;
        for (int n : {0, 3, 6, 8, 11, 14}) {
            if (turnaround && n >= 8) break;
            strike(at + n * kStepTime, phase + step, n == 0 || n == 8 ? 1.0f : 0.74f);
            if (b >= kStorm + 8) strike(at + n * kStepTime + 0.004, phase + step + 4, 0.6f);
            ++step;
        }
        if (!turnaround) {
            for (int n : {1, 4, 7, 10, 12, 15}) strike(at + n * kStepTime, phase + 2 + n, 0.42f);
            drive(at, b < kStorm + 8 ? 0.92f : 1.0f, true, b % 4 == 3, b);
            patter(at, 0.5f, b % 2 * 8, b % 2 == 0 ? 1 : -1);
            if (b >= kStorm + 8) patter(at + 0.5 * kStepTime, 0.3f, 8, 1);
        }
        ostinato(at, chord, 0.34f, b % 2 * 4, b >= kStorm + 8 ? 12 : 0);
        if (b % 2 == 0) great(at, b % 4 == 0 ? 1.0f : 0.8f);
        if (b % 4 == 0) crash(at, b == kStorm || b == kStorm + 8 || b == kStormAgain ? 0.85f : 0.5f);
        blast(at, chord.root - (chord.root >= 36 ? 12 : 0), b % 2 == 0 ? 0.56f : 0.44f, 2.7f);
    }
    roll(bar(kStorm + 7.5), bar(kStorm + 8), 0.6f, 1.0f, 2.0f, 0.0f);
    roll(bar(kStormHush - 0.5), bar(kStormHush) - kStepTime, 0.6f, 1.0f, -2.0f, 0.0f);
    great(bar(kStormHush), 1.0f);
    crash(bar(kStormHush), 0.9f);
    everyone(bar(kStormHush), 1.0f);
    blast(bar(kStormHush), 26, 0.7f, 6.5f);
    for (int k = 1; k < 4; ++k) {
        heart(bar(kStormHush + k), 0.4f + 0.1f * static_cast<float>(k));
        ostinato(bar(kStormHush + k), k == 1 ? kDm : k == 2 ? kGm : kA, 0.1f + 0.07f * static_cast<float>(k), k % 2 * 4, 0);
        patter(bar(kStormHush + k), 0.12f + 0.08f * static_cast<float>(k), k % 2 * 8, -1);
    }
    roll(bar(kStormAgain - 1), bar(kStormAgain) - kStepTime, 0.3f, 1.0f, 4.0f, 0.0f);
    roll(bar(kEye - 0.5), bar(kEye) - kStepTime, 0.6f, 1.0f, -3.0f, 0.0f);

    great(bar(kEye), 1.0f);
    crash(bar(kEye), 1.0f);
    for (int d = 0; d < kDrums; ++d) strike(bar(kEye) + 0.002 * d, d, 1.0f);
    blast(bar(kEye), 26, 0.9f, 6.5f);

    for (int b = kDawn + 1; b < kTriumph; ++b) {
        const double at = bar(b);
        const float grow = static_cast<float>(b - kDawn - 1) / 9.0f;
        for (int n : {0, 2}) {
            Cue &c = cue(at + n * kStepTime, giants[static_cast<std::size_t>(n / 2)], ringAt(12, 2, b % 2 == 0 ? 0.25f : 0.75f), (n == 0 ? 0.34f : 0.22f) * (0.6f + grow), 12.0f);
            c.send = 0.2f;
        }
        constexpr std::array<Chord, 9> veil{kBb, kBb, kF, kF, kGm, kGm, kA, kA, kA};
        const Chord &chord = veil[static_cast<std::size_t>(b - kDawn - 1)];
        for (int n = 0; n < 16; ++n) {
            const int tone = chord.root + 36 + chord.tones[static_cast<std::size_t>(n % 3)] + (n % 6 > 2 ? 12 : 0);
            Cue &c = cue(at + n * kStepTime, bow(tone), ringAt(5.0f, 3.0f + 5.0f * grow, static_cast<float>(n + (b % 2) * 16) / 32.0f), 0.05f + 0.13f * grow * grow, 6.0f, Bus::Music);
            c.send = 0.35f;
        }
    }
    roll(bar(kTriumph - 3), bar(kTriumph) - kBeat, 0.18f, 0.71f, 4.0f, 0.0f);
    for (int n = 0; n < 28; ++n) {
        const float u = static_cast<float>(n) / 28.0f;
        Cue &c = cue(bar(kTriumph - 2) + n * kStepTime, snares[static_cast<std::size_t>(n % 3)], ringAt(8, 3, 0.5f + 1.5f * u), 0.05f + 0.26f * u * u, 8.0f);
        c.send = 0.4f;
    }

    constexpr std::array<Chord, 24> glory{kD, kA, kBm, kG, kD, kA, kG, kA, kD, kA, kBm, kG, kD, kA, kG, kA, kBb, kC, kD, kD, kBb, kC, kD, kD};
    for (int b = kTriumph; b < kEnd; ++b) {
        const double at = bar(b);
        const Chord &chord = glory[static_cast<std::size_t>(b - kTriumph)];
        const bool turnaround = b == kReturn - 1 || b == kCrownOfIt - 1 || b == kEnd - 1, grand = b >= kCrownOfIt;
        const int phase = b * 3;
        if (b % 4 == 0 || grand) everyone(at, 0.98f);
        int step = 0;
        for (int n : {0, 3, 6, 8, 11, 14}) {
            if (turnaround && n >= 8) break;
            strike(at + n * kStepTime, phase + step, n == 0 || n == 8 ? 1.0f : 0.76f);
            strike(at + n * kStepTime + 0.005, phase + step + 4, 0.66f);
            ++step;
        }
        if (grand && !turnaround) everyone(at + 8 * kStepTime, 0.86f);
        if (!turnaround) {
            for (int n : {1, 4, 7, 10, 12, 15}) strike(at + n * kStepTime, phase + 2 + n, 0.46f);
            drive(at, 1.0f, true, b % 4 == 3, b);
            patter(at, 0.5f, b % 2 * 8, b % 2 == 0 ? 1 : -1);
            if (b >= kReturn) patter(at + 0.5 * kStepTime, 0.3f, 8, -1);
        }
        ostinato(at, chord, 0.36f, b % 2 * 4, 12);
        great(at, b % 2 == 0 ? 1.0f : 0.72f);
        if (b % 4 == 0) crash(at, b == kTriumph || b == kReturn || b == kCrownOfIt ? 0.9f : 0.55f);
        blast(at, chord.root - (chord.root >= 36 ? 12 : 0), b % 2 == 0 || grand ? 0.6f : 0.46f, 2.7f);
    }
    roll(bar(kReturn - 0.5), bar(kReturn) - kStepTime, 0.6f, 1.0f, 2.0f, 0.0f);
    roll(bar(kCrownOfIt - 0.5), bar(kCrownOfIt) - kStepTime, 0.6f, 1.0f, -2.0f, 0.0f);
    roll(bar(kEnd - 0.75), bar(kEnd) - kStepTime, 0.5f, 1.0f, 4.0f, 0.0f);

    great(bar(kEnd), 1.0f);
    crash(bar(kEnd), 1.0f);
    everyone(bar(kEnd), 1.0f);
    blast(bar(kEnd), 26, 1.0f, 6.5f);
}

void Piece::censers() {
    const int latch = add("release", [] { return release(1501); });
    std::array<int, 4> links{};
    for (int k = 0; k < 4; ++k) links[static_cast<std::size_t>(k)] = add("chain", [=] { return chain(static_cast<std::uint32_t>(1510 + k)); });
    const int lit = add("ignite", [] { return ignite(1521); });
    std::array<int, 2> flames{add("torch", [] { return torch(9.7f, 1531); }, true), add("torch", [] { return torch(8.9f, 1532); }, true)};
    std::array<int, 3> passes{};
    for (int k = 0; k < 3; ++k) passes[static_cast<std::size_t>(k)] = add("gust", [=] { return gust(2.2f, static_cast<std::uint32_t>(1541 + k)); });
    for (int k = 0; k < kCensers; ++k) {
        const Mover mover = k == 0 ? Mover::CenserA : Mover::CenserB;
        const double from = bar(kCensing + k), end = bar(kEnd + 2.4 + 0.4 * k);
        Cue &fire = cue(bar(kCensing - 1.5 + 0.5 * k), lit, censerPlace(k, 0), 0.8f, 16.0f);
        fire.send = 0.3f;
        for (const auto &[since, until] : indoors(bar(kCensing - 1.5 + 0.5 * k) + 0.1, end)) {
            Cue &roar = cue(since, flames[static_cast<std::size_t>(k)], {}, 0.95f, 2.6f);
            roar.mover = mover;
            roar.roll = 1.25f;
            roar.length = until - since;
            roar.fadeIn = since > bar(kCensing) ? 1.5f : 0.6f;
            roar.fadeOut = 1.5f;
            roar.send = 0.12f;
        }
        Cue &drop = cue(from + 0.02, latch, censerPlace(k, 0), 0.8f, 16.0f);
        drop.send = 0.4f;
        int n = 0;
        for (double pass = from + kBar; pass < bar(kEnd + 6); pass += 2.0 * kBar, ++n) {
            if (outside(pass) || outside(pass + 1.0)) continue;
            Cue &c = cue(pass - 0.327 * 2.2, passes[static_cast<std::size_t>((n + k) % 3)], {}, pass < bar(kEnd) ? 0.95f : 0.45f, 2.6f);
            c.mover = mover;
            c.length = 2.2;
            c.pitch = 0.94f + 0.05f * static_cast<float>((n * 2 + k) % 3);
            c.send = 0.12f;
            Cue &groan = cue(pass + 0.55 * kBar, links[static_cast<std::size_t>((n + k * 2) % 4)], {0, kPivot, 0}, pass < bar(kEnd) ? 0.34f : 0.5f, 30.0f);
            groan.pitch = 0.82f + 0.06f * static_cast<float>(n % 4);
            groan.send = 0.5f;
        }
    }
    int turn = 0;
    for (int b = kCensing; b < kAmen; b += 2) {
        constexpr std::array<int, 6> order{0, 2, 1, 3, 4, 1};
        toll(bar(b), order[static_cast<std::size_t>(turn % 6)], b < kPraise ? 0.85f : 1.0f);
        toll(bar(b + 1), order[static_cast<std::size_t>((turn + 3) % 6)], b < kPraise ? 0.45f : 0.7f);
        ++turn;
    }
    const std::vector<Tune> soprano{{4, 69}, {4, 74}, {6, 77}, {2, 76}, {4, 72}, {4, 77}, {4, 76}, {4, 79}, {4, 79}, {4, 74}, {4, 76}, {4, 73}};
    const std::vector<Tune> alto{{4, 65}, {4, 69}, {8, 70}, {8, 69}, {4, 67}, {4, 72}, {4, 70}, {4, 70}, {4, 69}, {4, 69}};
    const std::vector<Tune> tenor{{8, 57}, {8, 58}, {8, 57}, {8, 55}, {8, 58}, {4, 57}, {4, 57}};
    const std::vector<Tune> bass{{8, 50}, {8, 46}, {8, 41}, {8, 48}, {8, 43}, {8, 45}};
    const std::array<std::pair<Voice, std::vector<Tune>>, 4> parts{{{Voice::Soprano, soprano}, {Voice::Alto, alto}, {Voice::Tenor, tenor}, {Voice::Bass, bass}}};
    for (std::size_t p = 0; p < parts.size(); ++p) {
        std::vector<Sung> line = sing(0, parts[p].second, Vowel::Ah, 0.9f, 0.16f);
        swell(line, 0.72f, 1.0f);
        const Voice voice = parts[p].first;
        const int sung = add("choir", [=] { return choir(line, voice, 11, 12.1 * kBar, static_cast<std::uint32_t>(1600 + p)); });
        Cue &c = cue(bar(kCensing), sung, kChoir[p], p == 0 ? 0.52f : 0.46f, 24.0f, Bus::Music);
        c.spread = 0.1f;
        c.send = 0.4f;
    }
    std::vector<Sung> high = shifted(sing(0, soprano, Vowel::Ah, 0.7f, 0.05f), 0), deep = shifted(sing(0, bass, Vowel::Ah, 0.8f, 0.05f), 0);
    const int violins = add("legato", [=] { return legato(high, 9, 12.1 * kBar, 1701); }), cellos = add("legato", [=] { return legato(deep, 7, 12.1 * kBar, 1702); });
    Cue &v = cue(bar(kCensing), violins, ringAt(16, 5, 0.84f), 0.3f, 16.0f, Bus::Music);
    v.spread = 0.2f;
    v.send = 0.3f;
    Cue &x = cue(bar(kCensing), cellos, ringAt(16, 4, 0.16f), 0.42f, 16.0f, Bus::Music);
    x.spread = 0.2f;
    x.send = 0.25f;
}

void Piece::storm() {
    const std::vector<Tune> melody{{1.5f, 74}, {0.5f, 76}, {2, 77},   {1.5f, 77}, {0.5f, 79}, {2, 74},   {1.5f, 81}, {0.5f, 79}, {2, 77}, {1.5f, 76}, {0.5f, 77}, {2, 79},
                                   {3, 81},    {1, 77},               {2, 82},    {2, 81},               {1.5f, 79}, {0.5f, 81}, {2, 82}, {2, 81},    {1, 76},    {1, 73},
                                   {1.5f, 74}, {0.5f, 77}, {2, 81},   {1.5f, 82}, {0.5f, 81}, {2, 77},   {1.5f, 81}, {0.5f, 84}, {2, 81}, {3, 79},    {1, 76},
                                   {1.5f, 77}, {0.5f, 79}, {2, 82},   {2, 84},    {2, 79},               {2, 82},    {2, 86},            {2, 85},    {1.4f, 81}, {0.6f, 0}};
    const std::vector<Tune> alto{{4, 69}, {4, 70}, {4, 72}, {4, 72}, {4, 74}, {4, 74}, {4, 74}, {2, 76}, {2, 69}, {4, 74}, {4, 74}, {4, 77}, {4, 72}, {4, 74}, {4, 76}, {4, 74}, {3.4f, 76}, {0.6f, 0}};
    const std::vector<Tune> tenor{{4, 65}, {4, 65}, {4, 65}, {4, 64}, {4, 65}, {4, 65}, {4, 62}, {4, 64}, {4, 65}, {4, 65}, {4, 65}, {4, 67}, {4, 65}, {4, 67}, {4, 67}, {3.4f, 64}, {0.6f, 0}};
    const std::vector<Tune> bass{{4, 50}, {4, 46}, {4, 53}, {4, 48}, {4, 50}, {4, 46}, {4, 43}, {4, 45}, {4, 50}, {4, 46}, {4, 53}, {4, 48}, {4, 46}, {4, 48}, {4, 43}, {3.4f, 45}, {0.6f, 0}};
    const std::array<std::pair<Voice, std::vector<Tune>>, 4> parts{{{Voice::Soprano, melody}, {Voice::Alto, alto}, {Voice::Tenor, tenor}, {Voice::Bass, bass}}};
    constexpr std::array<int, 4> closing{74, 69, 62, 50};
    for (std::size_t p = 0; p < parts.size(); ++p) {
        std::vector<Sung> line = sing(0, parts[p].second, Vowel::Ah, 0.92f, 0.08f);
        swell(line, 0.85f, 1.0f);
        line.push_back({16.0 * kBar, 2.1 * kBar, closing[p], Vowel::Ah, 1.0f});
        const Voice voice = parts[p].first;
        const int sung = add("choir", [=] { return choir(line, voice, 12, 18.6 * kBar, static_cast<std::uint32_t>(1800 + p)); });
        Cue &c = cue(bar(kStorm), sung, kChoir[p], p == 0 ? 0.66f : 0.6f, 24.0f, Bus::Music);
        c.spread = 0.1f;
        c.send = 0.4f;
    }
    const auto tail = [](const std::vector<Tune> &all, float skipped) {
        std::size_t n = 0;
        for (float at = 0; n < all.size() && at < skipped - 0.01f; ++n) at += all[n].beats;
        return std::vector<Tune>(all.begin() + static_cast<std::ptrdiff_t>(n), all.end());
    };
    for (std::size_t p = 0; p < parts.size(); ++p) {
        std::vector<Sung> line = sing(0, tail(parts[p].second, 32), Vowel::Ah, 0.97f, 0.06f);
        line.push_back({8.0 * kBar, 2.3 * kBar, closing[p], Vowel::Ah, 1.0f});
        const Voice voice = parts[p].first;
        const int sung = add("choir", [=] { return choir(line, voice, 13, 10.8 * kBar, static_cast<std::uint32_t>(1820 + p)); });
        Cue &c = cue(bar(kStormAgain), sung, kChoir[p], p == 0 ? 0.74f : 0.68f, 24.0f, Bus::Music);
        c.spread = 0.1f;
        c.send = 0.4f;
    }
    std::vector<Sung> reprise = sing(0, tail(melody, 32), Vowel::Ah, 0.97f, 0.04f);
    reprise.push_back({8.0 * kBar, 2.0 * kBar, 74, Vowel::Ah, 1.0f});
    for (int side = 0; side < 2; ++side) {
        const int blown = add("horns", [=] { return horns(shifted(reprise, side == 0 ? -12 : -24), 6, 1.0f, 10.4 * kBar, static_cast<std::uint32_t>(1921 + side)); });
        Cue &h = cue(bar(kStormAgain), blown, side == 0 ? kHornLeft : kHornRight, 0.68f, 20.0f, Bus::Music);
        h.send = 0.3f;
        h.spread = 0.08f;
    }
    const int high = add("legato", [=] { return legato(reprise, 11, 10.4 * kBar, 1931); });
    for (float turn : {0.3f, 0.7f}) {
        Cue &v = cue(bar(kStormAgain) + (turn > 0.5f ? 0.011 : 0.0), high, ringAt(16, 6, turn), 0.34f, 16.0f, Bus::Music);
        v.send = 0.3f;
        v.spread = 0.2f;
    }
    std::vector<Sung> tune = sing(0, melody, Vowel::Ah, 0.95f, 0.04f);
    tune.push_back({16.0 * kBar, 1.9 * kBar, 74, Vowel::Ah, 1.0f});
    const int left = add("horns", [=] { return horns(shifted(tune, -12), 6, 1.0f, 18.3 * kBar, 1901); });
    const int right = add("horns", [=] { return horns(shifted(tune, -24), 6, 1.0f, 18.3 * kBar, 1902); });
    Cue &l = cue(bar(kStorm), left, kHornLeft, 0.62f, 20.0f, Bus::Music);
    l.send = 0.3f;
    l.spread = 0.08f;
    Cue &r = cue(bar(kStorm), right, kHornRight, 0.62f, 20.0f, Bus::Music);
    r.send = 0.3f;
    r.spread = 0.08f;
    const int violins = add("legato", [=] { return legato(tune, 10, 18.3 * kBar, 1911); });
    for (float turn : {0.3f, 0.7f}) {
        Cue &v = cue(bar(kStorm) + (turn > 0.5f ? 0.011 : 0.0), violins, ringAt(16, 6, turn), 0.3f, 16.0f, Bus::Music);
        v.send = 0.3f;
        v.spread = 0.2f;
    }
    for (int b = kStorm; b < kEye; b += 2)
        if (b < kStormHush || b >= kStormAgain) toll(bar(b), (b / 2) % kBells, 0.8f);
    toll(bar(kEye), 0, 1.0f);

    struct Strike {
        double heard;
        Vec3 top, foot;
        float volume;
    };
    const std::array<Strike, 9> bolts{{{bar(kGather + 1.5), {900, 1300, -700}, {620, 0, -520}, 0.6f},
                                       {bar(kStorm), {150, 900, -260}, {90, 60, -130}, 0.95f},
                                       {bar(kStorm + 4), {-420, 1000, 300}, {-260, 40, 170}, 0.7f},
                                       {bar(kStorm + 8), {-90, 900, 260}, {-70, 60, 110}, 0.9f},
                                       {bar(kStorm + 12), {480, 1000, 260}, {240, 40, 150}, 0.7f},
                                       {bar(kStormHush), {-300, 1000, -260}, {-120, 50, -90}, 0.9f},
                                       {bar(kStormAgain), {200, 900, 240}, {80, 60, 100}, 0.95f},
                                       {bar(kStormAgain + 4), {-420, 1000, -300}, {-220, 40, -150}, 0.75f},
                                       {bar(kEye), {40, 900, -60}, {20, 44, -24}, 1.0f}}};
    std::uint32_t seed = 2001;
    for (const Strike &s : bolts) {
        const std::vector<Vec3> path{s.top, s.top * 0.6f + s.foot * 0.4f + Vec3{40, 0, -30}, s.top * 0.25f + s.foot * 0.75f + Vec3{-20, 0, 25}, s.foot};
        const std::uint32_t mine = seed++;
        const int crack = add("thunder", [=] { return numen::audio::thunder(path, Vec3{0, kHead, 0}, mine, kRate, 1.0f, 1.0f); });
        const float away = numen::length(s.foot);
        Cue &c = cue(s.heard, crack, s.foot * (60.0f / std::max(away, 1.0f)) + Vec3{0, 26, 0}, s.volume, 60.0f);
        c.travels = false;
        c.spread = 0.35f;
        c.send = 0.2f;
        flashes.push_back({s.heard - static_cast<double>(away / kSound), s.volume});
    }
}

void Piece::eye() {
    const std::vector<Tune> flown{{2, 0}, {2, 81}, {3, 77}, {1, 79}, {4, 81}, {2, 84}, {2, 81}, {3, 82}, {1, 81}, {4, 79}, {3, 81}, {1, 83}, {4, 85}, {4, 85}};
    std::vector<Sung> solo = sing(0, flown, Vowel::Ah, 0.8f, 0.05f);
    swell(solo, 0.7f, 1.0f);
    const int alone = add("choir", [=] { return choir(solo, Voice::Soprano, 2, 9.4 * kBar, 2201); });
    Cue &f = cue(bar(kDawn + 1), alone, {}, 0.55f, 4.0f, Bus::Music);
    f.mover = Mover::Flight;
    f.length = 9.3 * kBar;
    f.fadeOut = 0.5f;
    f.send = 0.35f;
    f.air = 0.2f;

    const std::vector<Tune> soprano{{8, 74}, {4, 72}, {4, 77}, {4, 74}, {4, 79}}, alto{{8, 70}, {8, 69}, {8, 70}}, tenor{{8, 65}, {8, 65}, {8, 62}}, bass{{8, 46}, {8, 41}, {8, 43}};
    const std::vector<Tune> soprano2{{4, 76}, {4, 81}, {3.8f, 81}}, alto2{{4, 69}, {4, 74}, {3.8f, 73}}, tenor2{{4, 64}, {4, 64}, {3.8f, 64}}, bass2{{4, 45}, {4, 45}, {3.8f, 45}};
    const std::array<Voice, 4> voices{Voice::Soprano, Voice::Alto, Voice::Tenor, Voice::Bass};
    const std::array<std::vector<Tune>, 4> soft{soprano, alto, tenor, bass}, open{soprano2, alto2, tenor2, bass2};
    for (std::size_t p = 0; p < 4; ++p) {
        std::vector<Sung> line = sing(0, soft[p], Vowel::Oo, 0.62f, 0.1f);
        const std::vector<Sung> rest = sing(6.0 * kBar, open[p], Vowel::Ah, 0.95f, 0.06f);
        line.insert(line.end(), rest.begin(), rest.end());
        swell(line, 0.6f, 1.0f);
        const Voice voice = voices[p];
        const int sung = add("choir", [=] { return choir(line, voice, 11, 9.3 * kBar, static_cast<std::uint32_t>(2210 + p)); });
        Cue &c = cue(bar(kDawn + 1), sung, kChoir[p], 0.5f, 24.0f, Bus::Music);
        c.spread = 0.12f;
        c.send = 0.4f;
    }
    const std::vector<Sung> floor = sing(0, {{8, 46}, {8, 41}, {8, 43}, {11.8f, 45}}, Vowel::Ah, 0.8f, 0.04f);
    const int cellos = add("legato", [=] { return legato(floor, 8, 9.2 * kBar, 2221); });
    Cue &x = cue(bar(kDawn + 1), cellos, ringAt(14, 3, 0.5f), 0.4f, 14.0f, Bus::Music);
    x.spread = 0.3f;
    x.send = 0.3f;

    const int secret = add("whisper", [] { return whisper(static_cast<float>(3.6 * kBar), 2231); });
    Cue &w = cue(bar(kDawn + 2), secret, {}, 0.55f, 0.6f, Bus::Voice);
    w.mover = Mover::Orbit;
    w.length = 3.6 * kBar;
    w.fadeOut = 0.4f;
    w.air = 0;
    w.send = 0.12f;
    constexpr std::array<int, 9> order{0, 3, 1, 4, 2, 0, 3, 1, 4};
    for (int k = 0; k < 9; ++k) toll(bar(kDawn + 1 + k), order[static_cast<std::size_t>(k)], 0.42f + 0.05f * static_cast<float>(k));
}

void Piece::triumph() {
    const std::vector<Tune> melody{
        {1.5f, 74}, {0.5f, 76}, {2, 78}, {1.5f, 76}, {0.5f, 73}, {2, 69}, {1, 78}, {1, 76}, {2, 74}, {1.5f, 79}, {0.5f, 78}, {2, 74},
        {1.5f, 78}, {0.5f, 79}, {2, 81}, {1.5f, 81}, {0.5f, 79}, {2, 76}, {1, 79}, {1, 81}, {2, 83}, {3, 81}, {1, 76},
        {2, 81}, {1, 78}, {1, 81}, {1.5f, 81}, {0.5f, 83}, {2, 85}, {2, 86}, {1, 85}, {1, 83}, {2, 83}, {2, 79},
        {2, 81}, {1, 86}, {1, 81}, {1.5f, 81}, {0.5f, 83}, {2, 85}, {1, 86}, {1, 83}, {2, 79}, {2, 81}, {2, 85},
        {4, 86}, {2, 84}, {2, 79}, {4, 81}, {4, 86}, {2, 86}, {2, 82}, {2, 84}, {2, 79}, {7.6f, 86}, {0.4f, 0}};
    const std::vector<Tune> alto{{4, 69}, {4, 64}, {4, 66}, {4, 67}, {4, 69}, {4, 73}, {4, 74}, {4, 73}, {4, 74}, {4, 76}, {4, 78}, {4, 74},
                                 {4, 74}, {4, 76}, {4, 74}, {4, 76}, {4, 77}, {4, 76}, {4, 74}, {4, 78}, {4, 77}, {4, 76}, {7.6f, 78}, {0.4f, 0}};
    const std::vector<Tune> tenor{{4, 66}, {4, 61}, {4, 62}, {4, 62}, {4, 66}, {4, 64}, {4, 67}, {4, 64}, {4, 66}, {4, 69}, {4, 66}, {4, 67},
                                  {4, 69}, {4, 69}, {4, 67}, {4, 69}, {4, 70}, {4, 67}, {4, 69}, {4, 69}, {4, 70}, {4, 67}, {7.6f, 69}, {0.4f, 0}};
    const std::vector<Tune> bass{{4, 50}, {4, 45}, {4, 47}, {4, 43}, {4, 50}, {4, 45}, {4, 43}, {4, 45}, {4, 50}, {4, 45}, {4, 47}, {4, 43},
                                 {4, 50}, {4, 45}, {4, 43}, {4, 45}, {4, 46}, {4, 48}, {4, 50}, {4, 50}, {4, 46}, {4, 48}, {7.6f, 50}, {0.4f, 0}};
    const std::array<std::pair<Voice, std::vector<Tune>>, 4> parts{{{Voice::Soprano, melody}, {Voice::Alto, alto}, {Voice::Tenor, tenor}, {Voice::Bass, bass}}};
    constexpr std::array<int, 4> closing{81, 78, 69, 50};
    for (std::size_t p = 0; p < parts.size(); ++p) {
        std::vector<Sung> line = sing(0, parts[p].second, Vowel::Ah, 0.95f, 0.07f);
        swell(line, 0.86f, 1.0f);
        line.push_back({24.0 * kBar, 2.3 * kBar, closing[p], Vowel::Ah, 1.0f});
        const Voice voice = parts[p].first;
        const int sung = add("choir", [=] { return choir(line, voice, 13, 26.9 * kBar, static_cast<std::uint32_t>(2300 + p)); });
        Cue &c = cue(bar(kTriumph), sung, kChoir[p], p == 0 ? 0.72f : 0.66f, 24.0f, Bus::Music);
        c.spread = 0.1f;
        c.send = 0.4f;
    }
    std::vector<Sung> tune = sing(0, melody, Vowel::Ah, 0.95f, 0.04f);
    tune.push_back({24.0 * kBar, 2.0 * kBar, 74, Vowel::Ah, 1.0f});
    const int left = add("horns", [=] { return horns(shifted(tune, -12), 6, 1.0f, 26.3 * kBar, 2311); });
    const int right = add("horns", [=] { return horns(shifted(tune, -24), 6, 1.0f, 26.3 * kBar, 2312); });
    for (int side = 0; side < 2; ++side) {
        Cue &h = cue(bar(kTriumph), side == 0 ? left : right, side == 0 ? kHornLeft : kHornRight, 0.66f, 20.0f, Bus::Music);
        h.send = 0.3f;
        h.spread = 0.08f;
    }
    const int violins = add("legato", [=] { return legato(tune, 10, 26.3 * kBar, 2321); });
    for (float turn : {0.3f, 0.7f}) {
        Cue &v = cue(bar(kTriumph) + (turn > 0.5f ? 0.011 : 0.0), violins, ringAt(16, 6, turn), 0.32f, 16.0f, Bus::Music);
        v.send = 0.3f;
        v.spread = 0.2f;
    }
    for (int b = kTriumph; b < kEnd; ++b) toll(bar(b), b * 2 % kBells, b % 2 == 0 ? 0.8f : 0.5f);
    for (int k : {0, 1, 4}) toll(bar(kEnd) + 0.004 * k, k, 0.75f);
}

void Piece::bridges() {
    const auto strings = [&](double at, const std::vector<Tune> &tune, int players, float volume, Vec3 place, std::uint32_t seed, float from, float to) {
        std::vector<Sung> line = sing(0, tune, Vowel::Ah, 0.85f, 0.03f);
        swell(line, from, to);
        const double long_ = line.back().start + line.back().length + 1.6;
        const int made = add("legato", [=] { return legato(line, players, long_, seed); });
        Cue &c = cue(bar(at), made, place, volume, 15.0f, Bus::Music);
        c.spread = 0.25f;
        c.send = 0.35f;
    };
    const auto voices = [&](double at, const std::array<std::vector<Tune>, 4> &tunes, Vowel vowel, float volume, std::uint32_t seed, float from, float to) {
        for (std::size_t p = 0; p < 4; ++p) {
            if (tunes[p].empty()) continue;
            std::vector<Sung> line = sing(0, tunes[p], vowel, 0.8f, 0.08f);
            swell(line, from, to);
            const double long_ = line.back().start + line.back().length + 1.8;
            const Voice voice = std::array<Voice, 4>{Voice::Soprano, Voice::Alto, Voice::Tenor, Voice::Bass}[p];
            const int made = add("choir", [=] { return choir(line, voice, 11, long_, static_cast<std::uint32_t>(seed + p)); });
            Cue &c = cue(bar(at), made, kChoir[p], volume, 24.0f, Bus::Music);
            c.spread = 0.12f;
            c.send = 0.42f;
        }
    };
    const auto call = [&](double at, const std::vector<Tune> &tune, Vec3 place, float volume, float brightness, std::uint32_t seed) {
        const std::vector<Sung> line = sing(0, tune, Vowel::Ah, 0.8f, 0.06f);
        const double long_ = line.back().start + line.back().length + 1.4;
        const int made = add("horns", [=] { return horns(line, 4, brightness, long_, seed); });
        Cue &c = cue(bar(at), made, place, volume, 20.0f, Bus::Music);
        c.send = 0.55f;
        c.spread = 0.06f;
    };
    const Vec3 left = ringAt(15, 4, 0.8f), right = ringAt(15, 4, 0.2f), behind = ringAt(15, 3, 0.5f);

    const std::array<std::vector<Tune>, 4> vow{{{{3, 69}, {1, 72}, {4, 74}, {3, 72}, {1, 77}, {4, 76}, {3, 77}, {1, 76}, {4, 74}, {2, 74}, {2, 70}, {4, 73}, {9, 74}},
                                                 {{4, 65}, {4, 65}, {4, 69}, {4, 67}, {4, 69}, {4, 65}, {4, 67}, {4, 69}, {9, 66}},
                                                 {{4, 57}, {4, 58}, {4, 60}, {4, 60}, {4, 62}, {4, 58}, {4, 58}, {4, 64}, {9, 57}},
                                                 {{4, 50}, {4, 46}, {4, 41}, {4, 48}, {4, 50}, {4, 46}, {4, 43}, {4, 45}, {9, 50}}}};
    voices(kVow, vow, Vowel::Ah, 0.6f, 2540, 0.62f, 1.0f);
    strings(kVow, vow[0], 9, 0.3f, left, 2551, 0.6f, 1.0f);
    strings(kVow, vow[3], 7, 0.42f, behind, 2552, 0.6f, 1.0f);
    call(kVow + 4, {{4, 62}, {4, 65}, {2, 67}, {2, 70}, {4, 69}, {8, 66}}, kHornLeft, 0.5f, 0.8f, 2553);
    call(kVow + 4, {{4, 57}, {4, 58}, {4, 58}, {4, 57}, {8, 57}}, kHornRight, 0.46f, 0.8f, 2554);
    for (int k = 0; k < 4; ++k) toll(bar(kVow + 2 * k), k, 0.5f + 0.08f * static_cast<float>(k));
    for (int k : {0, 1, 4}) toll(bar(kFireEnd) + 0.004 * k, k, 0.75f);

    voices(kHigh, {{{{3, 74}, {1, 72}, {4, 76}, {4, 77}, {2, 77}, {2, 72}, {3, 74}, {1, 77}, {4, 79}, {2, 79}, {2, 74}, {2, 76}, {1.8f, 73}},
                    {{4, 70}, {4, 67}, {8, 69}, {4, 70}, {4, 72}, {4, 70}, {3.8f, 69}},
                    {{4, 65}, {4, 64}, {8, 60}, {4, 65}, {4, 64}, {4, 62}, {3.8f, 64}},
                    {{4, 46}, {4, 48}, {8, 41}, {4, 46}, {4, 48}, {4, 43}, {3.8f, 45}}}}, Vowel::Ah, 0.6f, 2560, 0.7f, 1.0f);
    strings(kHigh, {{3, 86}, {1, 84}, {4, 88}, {4, 89}, {2, 89}, {2, 84}, {3, 86}, {1, 89}, {4, 91}, {2, 91}, {2, 86}, {2, 88}, {1.8f, 85}}, 9, 0.24f, right, 2571, 0.6f, 1.0f);
    strings(kHigh, {{4, 46}, {4, 48}, {8, 41}, {4, 46}, {4, 48}, {4, 43}, {3.8f, 45}}, 7, 0.36f, behind, 2572, 0.8f, 1.0f);

    const std::vector<Tune> beacons{{2.5f, 62}, {0.5f, 64}, {1, 65}, {4, 69}, {2.5f, 65}, {0.5f, 67}, {1, 69}, {4, 72}, {2.5f, 67}, {0.5f, 65}, {1, 64}, {4, 67},
                                    {2, 65}, {2, 69}, {4, 74}, {2, 74}, {2, 77}, {2, 79}, {2, 74}, {3, 76}, {1, 74}, {4, 73}, {8, 74}};
    std::vector<Tune> lower = beacons, upper = beacons;
    for (Tune &n : lower) n.pitch -= 12;
    for (Tune &n : upper) n.pitch += 12;
    call(kRefrain, beacons, kHornLeft, 0.62f, 1.0f, 2581);
    call(kRefrain, lower, kHornRight, 0.68f, 1.0f, 2582);
    strings(kRefrain, upper, 10, 0.3f, left, 2583, 0.9f, 1.0f);
    strings(kRefrain, upper, 10, 0.3f, right, 2584, 0.9f, 1.0f);
    voices(kRefrain, {{{{8, 74}, {8, 72}, {8, 76}, {8, 77}, {4, 77}, {4, 79}, {4, 76}, {4, 73}, {8, 74}},
                       {{8, 70}, {8, 69}, {8, 72}, {8, 69}, {4, 70}, {4, 70}, {8, 69}, {8, 66}},
                       {{8, 65}, {8, 65}, {8, 67}, {8, 65}, {4, 65}, {4, 62}, {8, 64}, {8, 57}},
                       {{8, 46}, {8, 41}, {8, 48}, {8, 50}, {4, 46}, {4, 43}, {8, 45}, {8, 38}}}}, Vowel::Ah, 0.62f, 2590, 0.85f, 1.0f);

    const std::vector<Tune> banner{{3, 69}, {1, 67}, {4, 65}, {3, 70}, {1, 69}, {4, 67}, {3, 69}, {1, 74}, {4, 72}, {2, 74}, {2, 70}, {4, 73}, {7, 74}};
    std::vector<Tune> under = banner;
    for (Tune &n : under) n.pitch -= 12;
    call(kVowAgain, banner, kHornLeft, 0.6f, 1.0f, 2601);
    call(kVowAgain, under, kHornRight, 0.66f, 1.0f, 2602);

    const std::array<std::vector<Tune>, 4> praise{{{{4, 69}, {4, 74}, {6, 77}, {2, 76}, {4, 72}, {4, 77}, {4, 76}, {4, 79}, {4, 79}, {2, 76}, {2, 73}, {9, 74}},
                                                    {{4, 65}, {4, 69}, {8, 70}, {8, 69}, {4, 67}, {4, 72}, {4, 70}, {4, 69}, {9, 66}},
                                                    {{8, 57}, {8, 58}, {8, 57}, {8, 55}, {4, 58}, {4, 64}, {9, 57}},
                                                    {{8, 50}, {8, 46}, {8, 41}, {8, 48}, {4, 43}, {4, 45}, {9, 50}}}};
    std::vector<Tune> bright = praise[0];
    for (Tune &n : bright) n.pitch += 12;
    voices(kPraise, praise, Vowel::Ah, 0.66f, 2610, 0.85f, 1.0f);
    strings(kPraise, bright, 10, 0.26f, left, 2621, 0.8f, 1.0f);
    strings(kPraise, praise[0], 9, 0.3f, right, 2622, 0.8f, 1.0f);
    strings(kPraise, praise[3], 8, 0.42f, behind, 2623, 0.8f, 1.0f);
    call(kPraise, {{8, 62}, {8, 58}, {8, 60}, {8, 64}, {4, 62}, {4, 61}, {8, 62}}, kHornLeft, 0.52f, 0.85f, 2631);
    call(kPraise, {{8, 57}, {8, 53}, {8, 57}, {8, 55}, {4, 55}, {4, 57}, {8, 54}}, kHornRight, 0.5f, 0.85f, 2632);
    for (int k : {0, 1, 4}) toll(bar(kAmen) + 0.004 * k, k, 1.0f);
    toll(bar(kAmen + 1), 1, 0.5f);
    toll(bar(kAmen + 2), 0, 0.55f);
    voices(kAmen + 2.4, {{{{2, 74}, {4, 74}}, {{2, 71}, {4, 69}}, {{2, 67}, {4, 66}}, {{2, 43}, {4, 50}}}}, Vowel::Oo, 0.42f, 2640, 0.9f, 0.8f);

    voices(kStormHush + 1, {{{}, {}, {{4, 57}, {4, 58}, {3.6f, 57}}, {{4, 50}, {4, 43}, {3.6f, 45}}}}, Vowel::Oo, 0.56f, 2650, 0.6f, 1.0f);
    call(kStormHush + 1, {{1.5f, 62}, {0.5f, 62}, {2, 65}, {1.5f, 67}, {0.5f, 65}, {2, 62}, {1.6f, 64}, {2, 61}}, ringAt(30, 8, 0.5f), 0.7f, 0.8f, 2661);

    strings(kRing + 0.3, {{6, 38}, {8.8f, 38}}, 7, 0.4f, behind, 2401, 0.5f, 1.0f);
    strings(kRing + 0.8, {{4, 57}, {4, 62}, {4.8f, 65}}, 8, 0.26f, left, 2402, 0.4f, 1.0f);
    strings(kRing + 1.8, {{4, 69}, {4.8f, 74}}, 8, 0.2f, right, 2403, 0.5f, 1.0f);
    call(kRing + 1.5, {{1.5f, 57}, {0.5f, 57}, {2, 62}, {1, 60}, {1, 57}, {3.6f, 62}}, ringAt(38, 14, 0.96f), 0.55f, 0.45f, 2411);
    voices(kRing + 1.0, {{{}, {{4, 0}, {4, 62}, {4, 65}}, {{4, 57}, {4, 57}, {4, 57}}, {{4, 38}, {8, 38}}}}, Vowel::Oo, 0.34f, 2420, 0.6f, 1.0f);

    call(kLand, {{3, 57}, {1, 59}, {7, 62}}, kHornLeft, 0.4f, 0.7f, 2431);
    call(kLand, {{4, 54}, {7, 57}}, kHornRight, 0.38f, 0.7f, 2432);
    strings(kLand, {{4, 38}, {4, 38}, {8.4f, 38}}, 7, 0.42f, behind, 2441, 1.0f, 0.6f);
    strings(kLand, {{4, 69}, {4, 66}, {4, 62}}, 8, 0.28f, left, 2442, 1.0f, 0.5f);
    voices(kLand + 1.4, {{{}, {}, {{4, 45}, {4, 45}, {2.4f, 45}}, {{4, 38}, {4, 38}, {2.4f, 38}}}}, Vowel::Oo, 0.42f, 2450, 0.35f, 1.0f);

    voices(kShout + 1.0, {{{{4, 74}, {4, 70}, {4.6f, 69}}, {{4, 69}, {4, 65}, {4.6f, 64}}, {{4, 65}, {4, 62}, {4.6f, 61}}, {{4, 50}, {4, 43}, {4.6f, 45}}}}, Vowel::Oo, 0.4f, 2460, 1.0f, 0.75f);
    strings(kShout + 0.4, {{6.4f, 38}, {4, 43}, {4, 45}}, 7, 0.36f, behind, 2471, 1.0f, 0.8f);
    toll(bar(kShout + 1), 0, 0.7f);
    toll(bar(kShout + 2), 2, 0.55f);
    toll(bar(kShout + 3), 1, 0.6f);

    voices(kGather, {{{{4, 73}, {4, 76}, {4, 79}, {3.8f, 81}}, {{4, 69}, {4, 69}, {4, 73}, {3.8f, 76}}, {{4, 57}, {4, 61}, {4, 64}, {3.8f, 64}}, {{8, 45}, {7.8f, 45}}}}, Vowel::Ah, 0.52f, 2480, 0.55f, 1.0f);
    strings(kGather, {{8, 33}, {7.8f, 33}}, 8, 0.4f, behind, 2491, 0.6f, 1.0f);
    call(kGather + 2, {{2, 57}, {2, 57}, {2, 61}, {1.6f, 64}}, kHornLeft, 0.5f, 0.8f, 2492);

    strings(kEye + 0.6, {{8, 38}, {8, 34}, {8.4f, 33}}, 8, 0.4f, behind, 2501, 1.0f, 0.6f);
    voices(kEye + 1.8, {{{{4, 69}, {4, 70}, {4, 69}, {4, 69}}, {{4, 65}, {4, 65}, {4, 64}, {4, 64}}, {{4, 57}, {4, 58}, {4, 57}, {4, 61}}, {{4, 50}, {4, 46}, {8, 45}}}}, Vowel::Oo, 0.36f, 2510, 0.9f, 0.5f);
    toll(bar(kEye + 1.5), 3, 0.5f);
    toll(bar(kEye + 3), 0, 0.42f);
    const std::vector<Vec3> parting{{2600, 1900, 900}, {2350, 1200, 1100}, {2500, 500, 1000}, {2420, 0, 1080}};
    const int rolling = add("thunder", [parting] { return numen::audio::thunder(parting, Vec3{0, kHead, 0}, 79, kRate, 0.7f, 1.2f); });
    Cue &t = cue(bar(kEye + 2.4), rolling, {90, 60, 40}, 0.5f, 110.0f, Bus::Ambience);
    t.travels = false;
    t.spread = 0.5f;
    t.send = 0.25f;
    flashes.push_back({bar(kEye + 2.4) - 5.0, 0.2f});
}

void Piece::skyfall() {
    const auto front = [](float ring, float height, float aside) { return ringAt(ring, height, (3.73f + aside) / (2.0f * 3.14159265f)); };
    const int climb = add("rise", [] { return rise(static_cast<float>(4.0 * kBar), 2701); });
    for (float aside : {-0.5f, 0.5f}) {
        Cue &c = cue(bar(kEye - 4) + (aside > 0 ? 0.006 : 0.0), climb, front(14, 11, aside), 0.42f, 14.0f);
        c.travels = false;
        c.send = 0.3f;
    }
    std::array<int, 5> rushes{};
    for (std::size_t k = 0; k < rushes.size(); ++k) rushes[k] = add("gust", [=] { return gust(1.1f + 0.35f * static_cast<float>(k), static_cast<std::uint32_t>(2711 + k)); });
    Dice dice(2720);
    for (double b = kStormHush + 1; b < kEye - 0.3;) {
        const float near = static_cast<float>((b - kStormHush) / (kEye - kStormHush));
        Cue &c = cue(bar(b), rushes[static_cast<std::size_t>(dice.unit() * 4.99f)], front(12, dice.range(5, 14), dice.range(-1.3f, 1.3f)), 0.2f + 0.34f * near, 12.0f);
        c.pitch = dice.range(0.8f, 1.35f);
        c.send = 0.35f;
        c.travels = false;
        b += static_cast<double>(dice.range(0.7f, 1.3f) * (1.15f - 0.8f * near));
    }
    const int below = add("depth", [] { return depth(32.7f, 6.0f); });
    Cue &d = cue(bar(kEye), below, front(14, 2, 0), 0.62f, 14.0f);
    d.travels = false;
    d.spread = 0.6f;
    const int gong = add("tamtam", [] { return tamtam(9.0f, 2731); });
    Cue &g = cue(bar(kEye), gong, front(18, 9, 0), 0.7f, 18.0f);
    g.travels = false;
    g.send = 0.45f;
    const int after = add("gust", [] { return gust(5.0f, 2741); });
    Cue &w = cue(bar(kEye) + 0.35, after, front(10, 4, 0), 0.62f, 10.0f);
    w.travels = false;
    w.spread = 0.6f;
    w.send = 0.4f;
}

void Piece::grace() {
    const auto choirOf = [&](double at, const std::array<std::vector<Tune>, 4> &tunes, Vowel vowel, int singers, float volume, std::uint32_t seed, float from, float to) {
        for (std::size_t p = 0; p < 4; ++p) {
            std::vector<Sung> line = sing(0, tunes[p], vowel, 0.72f, 0.05f);
            swell(line, from, to);
            const double whole = line.back().start + line.back().length + 2.6;
            const Voice voice = std::array<Voice, 4>{Voice::Soprano, Voice::Alto, Voice::Tenor, Voice::Bass}[p];
            const int made = add("choir", [=] { return choir(line, voice, singers, whole, static_cast<std::uint32_t>(seed + p)); });
            Cue &c = cue(bar(at), made, kChoir[p], volume, 24.0f, Bus::Music);
            c.spread = 0.14f;
            c.send = 0.6f;
        }
    };
    const auto bow = [&](double at, const std::vector<Tune> &tune, int players, float volume, Vec3 place, std::uint32_t seed, float from, float to) {
        std::vector<Sung> line = sing(0, tune, Vowel::Ah, 0.7f, 0.01f);
        swell(line, from, to);
        const double whole = line.back().start + line.back().length + 2.4;
        const int made = add("legato", [=] { return legato(line, players, whole, seed); });
        Cue &c = cue(bar(at), made, place, volume, 15.0f, Bus::Music);
        c.spread = 0.3f;
        c.send = 0.5f;
    };
    const auto alone = [&](double at, const std::vector<Tune> &tune, Vec3 place, float volume, std::uint32_t seed, float from, float to) {
        std::vector<Sung> line = sing(0, tune, Vowel::Ah, 0.75f, 0.03f);
        swell(line, from, to);
        const double whole = line.back().start + line.back().length + 2.4;
        const int made = add("choir", [=] { return choir(line, Voice::Soprano, 2, whole, seed); });
        Cue &c = cue(bar(at), made, place, volume, 9.0f, Bus::Music);
        c.spread = 0.04f;
        c.send = 0.65f;
    };
    const Vec3 left = ringAt(15, 5, 0.8f), right = ringAt(15, 5, 0.2f), behind = ringAt(15, 3, 0.5f), above = ringAt(9, 9, 0.0f), higher = ringAt(9, 13, 0.06f);

    const double hum = kEnd + 2.4, chant = kEnd + 4, hymn = kEnd + 12, amen = kEnd + 24, rest = kEnd + 28;
    bow(hum, {{6.4f, 38}, {8, 38}, {8, 43}, {4, 45}, {4, 42}, {4, 40}, {4, 45}}, 7, 0.3f, behind, 2531, 0.5f, 0.8f);
    bow(hum + 0.2, {{5.6f, 62}, {8, 62}, {8, 62}, {4, 61}, {4, 62}, {4, 59}, {4, 57}}, 8, 0.2f, right, 2532, 0.5f, 0.8f);
    choirOf(chant, {{{{8, 66}, {8, 67}, {4, 64}, {4, 69}, {4, 67}, {3.8f, 66}},
                     {{4, 62}, {4, 62}, {8, 62}, {4, 61}, {4, 62}, {2, 64}, {2, 61}, {3.8f, 62}},
                     {{4, 57}, {4, 59}, {8, 59}, {8, 57}, {4, 59}, {3.8f, 57}},
                     {{4, 50}, {4, 47}, {4, 43}, {4, 52}, {4, 45}, {4, 54}, {2, 52}, {2, 45}, {3.8f, 50}}}},
            Vowel::Oo, 9, 0.34f, 2520, 0.6f, 0.9f);
    alone(chant, {{3, 69}, {1, 71}, {4, 74}, {2, 76}, {2, 74}, {4, 71}, {2, 73}, {1, 74}, {1, 76}, {4, 78}, {2, 76}, {1, 74}, {1, 73}, {3.8f, 74}}, above, 0.42f, 2541, 0.75f, 1.0f);

    const std::array<std::vector<Tune>, 4> song{{{{2, 78}, {1, 76}, {1, 74}, {4, 76}, {2, 74}, {1, 73}, {1, 71}, {4, 73}, {2, 74}, {2, 76}, {4, 78}, {2, 79}, {1, 78}, {1, 76}, {4, 76},
                                                   {3, 81}, {1, 79}, {2, 83}, {1, 81}, {1, 79}, {2, 78}, {2, 76}, {4, 74}},
                                                  {{4, 69}, {4, 69}, {4, 66}, {4, 69}, {4, 71}, {4, 69}, {4, 71}, {2, 74}, {2, 73}, {4, 74}, {4, 74}, {2, 74}, {2, 73}, {4, 69}},
                                                  {{4, 62}, {4, 64}, {4, 62}, {4, 61}, {4, 62}, {4, 62}, {4, 64}, {4, 64}, {4, 66}, {4, 67}, {2, 69}, {2, 67}, {4, 66}},
                                                  {{4, 50}, {4, 49}, {4, 47}, {4, 54}, {4, 43}, {4, 54}, {4, 52}, {4, 45}, {4, 50}, {4, 43}, {4, 45}, {4, 50}}}};
    choirOf(hymn, song, Vowel::Ah, 14, 0.6f, 2550, 0.62f, 1.0f);
    bow(hymn, song[0], 10, 0.24f, left, 2561, 0.6f, 1.0f);
    bow(hymn, song[1], 8, 0.2f, right, 2562, 0.6f, 1.0f);
    bow(hymn, song[3], 7, 0.36f, behind, 2563, 0.6f, 1.0f);
    {
        const std::vector<Sung> warm = sing(0, {{4, 57}, {4, 59}, {2, 57}, {2, 57}, {4, 54}}, Vowel::Ah, 0.6f, 0.03f);
        const int made = add("horns", [=] { return horns(warm, 4, 0.35f, 7.8 * kBar, 2571); });
        for (Vec3 place : {kHornLeft, kHornRight}) {
            Cue &c = cue(bar(hymn + 8), made, place, 0.26f, 20.0f, Bus::Music);
            c.spread = 0.12f;
            c.send = 0.6f;
        }
    }

    choirOf(amen, {{{{8, 74}, {8, 74}}, {{8, 71}, {8, 69}}, {{8, 67}, {8, 66}}, {{8, 43}, {8, 50}}}}, Vowel::Ah, 14, 0.52f, 2580, 1.0f, 0.75f);
    alone(amen, {{2, 83}, {2, 86}, {4, 83}, {2, 81}, {2, 78}, {4, 81}}, higher, 0.36f, 2591, 1.0f, 0.8f);
    bow(amen, {{8, 79}, {8, 78}, {14, 74}}, 9, 0.17f, left, 2592, 0.9f, 0.4f);
    bow(amen, {{8, 43}, {8, 38}, {14, 38}}, 7, 0.32f, behind, 2593, 0.9f, 0.5f);
    choirOf(rest, {{{{14, 74}}, {{14, 69}}, {{14, 66}}, {{14, 50}}}}, Vowel::Oo, 9, 0.38f, 2600, 1.0f, 1.0f);

    toll(bar(chant), 0, 0.42f);
    toll(bar(chant + 4), 1, 0.34f);
    toll(bar(hymn), 0, 0.5f);
    toll(bar(hymn + 4), 1, 0.4f);
    toll(bar(hymn + 8), 0, 0.5f);
    toll(bar(amen), 4, 0.42f);
    toll(bar(amen + 2), 0, 0.46f);
    toll(bar(rest), 0, 0.38f);
    toll(bar(rest + 2), 1, 0.26f);
}

}
