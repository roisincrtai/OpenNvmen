#include "audio/music.hpp"
#include "audio/dsp.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace numen::audio {

namespace {

constexpr float kTwoPi = 6.28318530717959f;

class Dice {
public:
    explicit Dice(std::uint32_t seed) : state_(seed * 747796405u + 2891336453u) {
        if (state_ == 0) state_ = 1;
        for (int i = 0; i < 3; ++i) next();
    }
    std::uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.0f; }
    int below(int n) { return n <= 1 ? 0 : static_cast<int>(next() % static_cast<std::uint32_t>(n)); }
    float white() { return unit() * 2 - 1; }

private:
    std::uint32_t state_;
};

float blep(float t, float dt) {
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1;
    }
    if (t > 1 - dt) {
        t = (t - 1) / dt;
        return t * t + t + t + 1;
    }
    return 0;
}

float saw(float phase, float dt) { return 2 * phase - 1 - blep(phase, dt); }

float square(float phase, float dt, float duty) {
    float a = phase < duty ? 1.0f : -1.0f;
    float shifted = phase - duty;
    if (shifted < 0) shifted += 1;
    return a + blep(phase, dt) - blep(shifted, dt);
}

float envelope(float t, float held, float attack, float decay, float sustain, float release) {
    float level;
    if (t < attack) level = t / attack;
    else level = sustain + (1 - sustain) * std::exp(-(t - attack) / std::max(decay, 1e-4f));
    if (t > held) {
        float at = held < attack ? held / attack : sustain + (1 - sustain) * std::exp(-(held - attack) / std::max(decay, 1e-4f));
        level = at * std::exp(-(t - held) / std::max(release, 1e-4f));
    }
    return level;
}

std::size_t framesOf(int rate, float seconds) { return static_cast<std::size_t>(std::max(0.0f, seconds) * static_cast<float>(rate) + 0.5f); }

bool percussive(Instrument i) { return i == Instrument::Kick || i == Instrument::Snare || i == Instrument::Hat || i == Instrument::Drum; }

const std::vector<std::vector<int>> kMajor{{0, 4, 5, 3}, {0, 5, 3, 4}, {0, 3, 0, 4}, {5, 3, 0, 4}, {0, 2, 3, 4}, {0, 3, 5, 4}};
const std::vector<std::vector<int>> kMinor{{0, 5, 2, 6}, {0, 3, 4, 0}, {0, 6, 5, 6}, {0, 3, 5, 4}, {0, 5, 3, 4}};
const std::vector<std::vector<int>> kDesert{{0, 1, 0, 6}, {0, 1, 6, 0}, {0, 6, 5, 1}};
const std::vector<std::vector<float>> kCalmRhythms{{2, 2}, {3, 1}, {4}, {1, 1, 2}, {2, 1, 1}};
const std::vector<std::vector<float>> kBusyRhythms{{1, 1, 1, 1}, {2, 1, 1}, {1.5f, 0.5f, 1, 1}, {0.5f, 0.5f, 1, 2}, {1, 0.5f, 0.5f, 2}, {0.5f, 0.5f, 0.5f, 0.5f, 1, 1}, {1, 1, 2}};
const std::vector<std::vector<float>> kFastRhythms{{0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 1}, {0.75f, 0.75f, 0.5f, 1, 1}, {0.5f, 0.5f, 1, 0.5f, 0.5f, 1}, {1, 0.5f, 0.5f, 0.5f, 0.5f, 1}};

struct Harmony {
    std::vector<int> scale;
    int root;
    int tone(int degree) const {
        int n = static_cast<int>(scale.size());
        int octave = degree >= 0 ? degree / n : -((-degree + n - 1) / n);
        int index = degree - octave * n;
        return root + 12 * octave + scale[static_cast<std::size_t>(index)];
    }
    std::vector<int> chord(int degree) const { return {degree, degree + 2, degree + 4}; }
};

int nearestChordDegree(int degree, int chordRoot) {
    int best = degree, distance = 1000;
    for (int d = degree - 3; d <= degree + 3; ++d) {
        int r = ((d - chordRoot) % 7 + 7) % 7;
        if (r != 0 && r != 2 && r != 4) continue;
        if (std::abs(d - degree) < distance) {
            distance = std::abs(d - degree);
            best = d;
        }
    }
    return best;
}

std::vector<Note> melody(const Harmony &h, const std::vector<int> &chords, int bars, int span, const std::vector<std::vector<float>> &rhythms, int lift, Dice &dice,
                         float rest) {
    std::vector<Note> notes;
    std::vector<std::vector<float>> chosen(4);
    for (auto &r : chosen) r = rhythms[static_cast<std::size_t>(dice.below(static_cast<int>(rhythms.size())))];
    chosen[2] = chosen[0];
    std::vector<Note> phrase;
    int degree = 7;
    for (int bar = 0; bar < bars; ++bar) {
        int chordRoot = chords[static_cast<std::size_t>((bar / span) % static_cast<int>(chords.size()))];
        if (bar >= 4 && bar < bars - 1 && bar % 4 != 3 && !phrase.empty()) {
            int source = bar % 4;
            float shift = static_cast<float>((bar - source) * 4);
            for (const Note &n : phrase)
                if (n.beat >= static_cast<float>(source * 4) && n.beat < static_cast<float>((source + 1) * 4)) {
                    Note copy = n;
                    copy.beat += shift;
                    notes.push_back(copy);
                }
            continue;
        }
        const std::vector<float> &rhythm = chosen[static_cast<std::size_t>(bar % 4)];
        float beat = static_cast<float>(bar * 4);
        for (std::size_t k = 0; k < rhythm.size(); ++k) {
            bool strong = std::fmod(beat, 2.0f) < 0.01f;
            bool last = k + 1 == rhythm.size();
            if (strong) degree = nearestChordDegree(degree, chordRoot);
            else degree += (dice.unit() < 0.5f ? -1 : 1) * (dice.unit() < 0.75f ? 1 : 2);
            degree = std::clamp(degree, 3, 13);
            if (last && bar % 4 == 3) degree = nearestChordDegree(bar == bars - 1 ? 7 : degree, bar == bars - 1 ? 0 : chordRoot);
            if (!(dice.unit() < rest && !strong)) {
                Note n{beat, rhythm[k] * 0.92f, h.tone(degree) + lift, 0.7f + 0.25f * (strong ? 1.0f : dice.unit())};
                notes.push_back(n);
                if (bar < 4) phrase.push_back(n);
            }
            beat += rhythm[k];
        }
    }
    return notes;
}

Track chordTrack(Instrument instrument, float volume, const Harmony &h, const std::vector<int> &chords, int bars, int span, int lift, float hit, float every) {
    Track t{instrument, volume, {}};
    for (int bar = 0; bar < bars; bar += span) {
        int chordRoot = chords[static_cast<std::size_t>((bar / span) % static_cast<int>(chords.size()))];
        float length = static_cast<float>(span * 4);
        for (float b = 0; b < length; b += every)
            for (int d : h.chord(chordRoot)) t.notes.push_back({static_cast<float>(bar * 4) + b, std::min(hit, every), h.tone(d) + lift, 0.6f});
    }
    return t;
}

Track arpeggio(Instrument instrument, float volume, const Harmony &h, const std::vector<int> &chords, int bars, int span, int lift, float step) {
    Track t{instrument, volume, {}};
    const int order[] = {0, 1, 2, 3, 2, 1};
    int k = 0;
    for (float beat = 0; beat < static_cast<float>(bars * 4); beat += step, ++k) {
        int bar = static_cast<int>(beat / 4);
        int chordRoot = chords[static_cast<std::size_t>((bar / span) % static_cast<int>(chords.size()))];
        int d = chordRoot + 2 * order[k % 6];
        t.notes.push_back({beat, step * 1.6f, h.tone(d) + lift, 0.55f + 0.2f * static_cast<float>(k % 2 == 0)});
    }
    return t;
}

Track bass(float volume, const Harmony &h, const std::vector<int> &chords, int bars, int span, Style style, Dice &dice) {
    Track t{Instrument::Bass, volume, {}};
    for (int bar = 0; bar < bars; ++bar) {
        int chordRoot = chords[static_cast<std::size_t>((bar / span) % static_cast<int>(chords.size()))];
        int root = h.tone(chordRoot) - 12, fifth = h.tone(chordRoot + 4) - 12;
        float b = static_cast<float>(bar * 4);
        switch (style) {
        case Style::Action:
            for (int k = 0; k < 8; ++k) t.notes.push_back({b + 0.5f * static_cast<float>(k), 0.4f, k % 4 == 3 ? root + 12 : root, k % 2 == 0 ? 0.9f : 0.65f});
            break;
        case Style::Calm:
        case Style::Night:
            t.notes.push_back({b, 1.9f, root, 0.7f});
            t.notes.push_back({b + 2, 1.9f, dice.unit() < 0.5f ? fifth : root, 0.6f});
            break;
        case Style::Space:
            if (bar % span == 0) t.notes.push_back({b, static_cast<float>(span * 4) - 0.1f, root - 12, 0.7f});
            break;
        case Style::Desert:
            t.notes.push_back({b, 1.4f, root, 0.85f});
            t.notes.push_back({b + 1.5f, 0.45f, root, 0.6f});
            t.notes.push_back({b + 2, 0.9f, fifth, 0.7f});
            break;
        default:
            t.notes.push_back({b, 0.9f, root, 0.85f});
            t.notes.push_back({b + 1, 0.45f, root, 0.55f});
            t.notes.push_back({b + 1.5f, 0.45f, root, 0.6f});
            t.notes.push_back({b + 2, 0.9f, fifth, 0.8f});
            t.notes.push_back({b + 3, 0.9f, dice.unit() < 0.5f ? root + 12 : fifth, 0.6f});
            break;
        }
    }
    return t;
}

std::vector<Track> drums(Style style, int bars, float energy) {
    Track kick{Instrument::Kick, 0.8f, {}}, snare{Instrument::Snare, 0.45f, {}}, hat{Instrument::Hat, 0.22f, {}}, frame{Instrument::Drum, 0.6f, {}};
    for (int bar = 0; bar < bars; ++bar) {
        float b = static_cast<float>(bar * 4);
        bool fill = bar == bars - 1 && energy > 0.5f;
        if (style == Style::Desert) {
            for (float d : {0.0f, 1.5f, 2.0f}) frame.notes.push_back({b + d, 0.5f, 40, 0.9f});
            for (float d : {1.0f, 2.5f, 3.0f, 3.5f}) frame.notes.push_back({b + d, 0.25f, 64, 0.6f});
            continue;
        }
        if (style == Style::Action) {
            for (int k = 0; k < 4; ++k) kick.notes.push_back({b + static_cast<float>(k), 0.5f, 36, 0.9f});
        } else {
            kick.notes.push_back({b, 0.5f, 36, 0.9f});
            kick.notes.push_back({b + 2.5f, 0.5f, 36, 0.7f});
            if (energy > 0.7f) kick.notes.push_back({b + 2, 0.5f, 36, 0.8f});
        }
        snare.notes.push_back({b + 1, 0.5f, 38, 0.8f});
        snare.notes.push_back({b + 3, 0.5f, 38, 0.85f});
        if (fill)
            for (float d : {3.25f, 3.5f, 3.75f}) snare.notes.push_back({b + d, 0.25f, 38, 0.6f});
        float step = style == Style::Action || energy > 0.8f ? 0.25f : 0.5f;
        int k = 0;
        for (float d = 0; d < 4; d += step, ++k) hat.notes.push_back({b + d, 0.1f, 42, k % 2 == 0 ? 0.7f : 0.45f});
    }
    if (style == Style::Desert) return {frame};
    return {kick, snare, hat};
}

}

float frequency(int pitch) { return 440.0f * std::pow(2.0f, static_cast<float>(pitch - 69) / 12.0f); }

std::vector<int> scale(int, bool minor, Style style) {
    if (style == Style::Desert) return {0, 1, 4, 5, 7, 8, 10};
    if (style == Style::Space) return minor ? std::vector<int>{0, 2, 3, 5, 7, 9, 10} : std::vector<int>{0, 2, 4, 6, 7, 9, 11};
    if (minor) return {0, 2, 3, 5, 7, 8, 10};
    return {0, 2, 4, 5, 7, 9, 11};
}

Song compose(const Mood &mood) {
    Dice dice(mood.seed);
    int bars = std::max(2, mood.bars);
    Song song;
    song.tempo = std::clamp(mood.tempo, 40.0f, 220.0f);
    song.beats = bars * 4;
    Harmony h{scale(mood.root, mood.minor, mood.style), mood.root};
    const auto &pool = mood.style == Style::Desert ? kDesert : (mood.minor ? kMinor : kMajor);
    std::vector<int> chords = pool[static_cast<std::size_t>(dice.below(static_cast<int>(pool.size())))];
    if (mood.style == Style::Victory) chords = {0, 3, 4, 0};
    bool slow = mood.style == Style::Calm || mood.style == Style::Space || mood.style == Style::Night;
    int span = slow ? 2 : 1;
    switch (mood.style) {
    case Style::Calm:
    case Style::Night:
        song.tracks.push_back(chordTrack(Instrument::Pad, 0.28f, h, chords, bars, span, 0, 8, 8));
        song.tracks.push_back(arpeggio(Instrument::Pluck, 0.3f, h, chords, bars, span, 12, mood.style == Style::Night ? 1.0f : 0.5f));
        song.tracks.push_back({Instrument::Bell, 0.3f, melody(h, chords, bars, span, kCalmRhythms, 12, dice, 0.35f)});
        song.tracks.push_back(bass(0.35f, h, chords, bars, span, mood.style, dice));
        if (mood.energy > 0.5f) song.tracks.push_back({Instrument::Hat, 0.1f, drums(Style::Calm, bars, 0).back().notes});
        break;
    case Style::Space:
        song.tracks.push_back(chordTrack(Instrument::Pad, 0.32f, h, chords, bars, span, 0, 8, 8));
        song.tracks.push_back({Instrument::Bell, 0.26f, melody(h, chords, bars, span, kCalmRhythms, 12, dice, 0.5f)});
        song.tracks.push_back(bass(0.3f, h, chords, bars, span, mood.style, dice));
        break;
    case Style::Desert: {
        song.tracks.push_back(chordTrack(Instrument::Pad, 0.18f, h, {0}, bars, bars, -12, static_cast<float>(bars * 4), static_cast<float>(bars * 4)));
        song.tracks.push_back({Instrument::Pluck, 0.45f, melody(h, chords, bars, span, kFastRhythms, 12, dice, 0.15f)});
        song.tracks.push_back(bass(0.35f, h, chords, bars, span, mood.style, dice));
        for (Track &t : drums(Style::Desert, bars, mood.energy)) song.tracks.push_back(t);
        break;
    }
    case Style::Action:
        song.tracks.push_back(bass(0.42f, h, chords, bars, span, mood.style, dice));
        song.tracks.push_back({Instrument::Lead, 0.26f, melody(h, chords, bars, span, kFastRhythms, 12, dice, 0.2f)});
        song.tracks.push_back(chordTrack(Instrument::Pad, 0.16f, h, chords, bars, span, 0, 4, 4));
        for (Track &t : drums(Style::Action, bars, mood.energy)) song.tracks.push_back(t);
        break;
    case Style::Victory:
        song.tracks.push_back(arpeggio(Instrument::Lead, 0.3f, h, chords, bars, span, 12, 0.25f));
        song.tracks.push_back(chordTrack(Instrument::Organ, 0.22f, h, chords, bars, span, 0, 3.8f, 4));
        song.tracks.push_back(bass(0.35f, h, chords, bars, span, Style::Adventure, dice));
        for (Track &t : drums(Style::Adventure, bars, 1)) song.tracks.push_back(t);
        break;
    case Style::Adventure:
        song.tracks.push_back({Instrument::Lead, 0.28f, melody(h, chords, bars, span, kBusyRhythms, 12, dice, 0.1f)});
        song.tracks.push_back(bass(0.4f, h, chords, bars, span, mood.style, dice));
        song.tracks.push_back(chordTrack(Instrument::Organ, 0.14f, h, chords, bars, span, 0, 0.4f, 1));
        if (mood.energy > 0.2f)
            for (Track &t : drums(Style::Adventure, bars, mood.energy)) song.tracks.push_back(t);
        break;
    }
    return song;
}

float seconds(const Song &song) { return static_cast<float>(song.beats) * 60.0f / std::max(song.tempo, 1.0f); }

Samples instrument(Instrument kind, int pitch, float held, float velocity, int rate, std::uint32_t seed) {
    float fs = static_cast<float>(rate);
    float f = frequency(pitch), dt = f / fs;
    Dice dice(seed + static_cast<std::uint32_t>(pitch) * 977u);
    float tail = 0.2f;
    switch (kind) {
    case Instrument::Pad: tail = 0.9f; break;
    case Instrument::Pluck: tail = 1.6f; break;
    case Instrument::Bell: tail = 2.5f; break;
    case Instrument::Kick: held = 0; tail = 0.5f; break;
    case Instrument::Snare: held = 0; tail = 0.35f; break;
    case Instrument::Hat: held = 0; tail = 0.12f; break;
    case Instrument::Drum: held = 0; tail = 0.6f; break;
    default: break;
    }
    std::size_t count = framesOf(rate, held + tail);
    Samples out(count, 0.0f);
    Biquad filter;
    float phase = 0, phase2 = 0, phase3 = 0;
    switch (kind) {
    case Instrument::Lead:
        filter.set(BiquadCoefficients::lowPass(fs, std::min(4200.0, static_cast<double>(f) * 8), 0.8));
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs;
            float vib = 1 + 0.004f * std::sin(kTwoPi * 5.5f * t) * std::min(1.0f, std::max(0.0f, t - 0.18f) * 4);
            phase += dt * vib;
            if (phase >= 1) phase -= 1;
            out[i] = filter.process(square(phase, dt, 0.3f) * 0.5f) * envelope(t, held, 0.008f, 0.12f, 0.7f, 0.09f);
        }
        break;
    case Instrument::Bass:
        filter.set(BiquadCoefficients::lowPass(fs, 900, 0.9));
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs;
            phase += dt;
            if (phase >= 1) phase -= 1;
            float tri = 4 * std::fabs(phase - 0.5f) - 1;
            float v = tri * 0.7f + std::sin(kTwoPi * f * 0.5f * t) * 0.4f + saw(phase, dt) * 0.15f;
            out[i] = filter.process(v) * envelope(t, held, 0.005f, 0.2f, 0.6f, 0.06f);
        }
        break;
    case Instrument::Pad:
        filter.set(BiquadCoefficients::lowPass(fs, 1500, 0.7));
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs;
            phase += dt * 0.99596f;
            phase2 += dt;
            phase3 += dt * 1.00405f;
            phase -= std::floor(phase);
            phase2 -= std::floor(phase2);
            phase3 -= std::floor(phase3);
            float v = (saw(phase, dt) + saw(phase2, dt) + saw(phase3, dt)) / 3;
            out[i] = filter.process(v) * envelope(t, held, 0.35f, 1.0f, 0.85f, 0.6f);
        }
        break;
    case Instrument::Pluck: {
        std::size_t period = std::max<std::size_t>(2, static_cast<std::size_t>(fs / f + 0.5f));
        std::vector<float> line(period);
        float last = 0;
        for (float &s : line) {
            last = 0.5f * last + 0.5f * dice.white();
            s = last;
        }
        std::size_t at = 0;
        float damp = 0.996f;
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs;
            if (t > held) damp = 0.97f;
            std::size_t next = (at + 1) % period;
            float v = line[at];
            line[at] = damp * 0.5f * (line[at] + line[next]);
            at = next;
            out[i] = v;
        }
        break;
    }
    case Instrument::Bell:
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs;
            float index = 0.2f + 2.8f * std::exp(-t / 0.4f);
            out[i] = std::sin(kTwoPi * f * t + index * std::sin(kTwoPi * f * 3.5f * t)) * std::exp(-t / 1.1f) * std::min(1.0f, t * 1500);
        }
        break;
    case Instrument::Organ:
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs, w = kTwoPi * f * t;
            float v = std::sin(w) * 0.6f + std::sin(2 * w) * 0.35f + std::sin(3 * w) * 0.2f + std::sin(4 * w) * 0.12f + std::sin(6 * w) * 0.06f;
            out[i] = v * envelope(t, held, 0.01f, 0.3f, 0.8f, 0.08f);
        }
        break;
    case Instrument::Kick:
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs;
            phase += (48 + 110 * std::exp(-t * 30)) / fs;
            float click = t < 0.002f ? dice.white() * 0.5f : 0.0f;
            out[i] = std::sin(kTwoPi * phase) * std::exp(-t / 0.18f) + click;
        }
        break;
    case Instrument::Snare:
        filter.set(BiquadCoefficients::highPass(fs, 1500, 0.7));
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs;
            out[i] = filter.process(dice.white()) * std::exp(-t / 0.12f) * 0.8f + std::sin(kTwoPi * 185 * t) * std::exp(-t / 0.06f) * 0.5f;
        }
        break;
    case Instrument::Hat:
        filter.set(BiquadCoefficients::highPass(fs, 7000, 0.7));
        for (std::size_t i = 0; i < count; ++i) {
            float t = static_cast<float>(i) / fs;
            out[i] = filter.process(dice.white()) * std::exp(-t / 0.035f);
        }
        break;
    case Instrument::Drum:
        if (pitch < 48) {
            filter.set(BiquadCoefficients::lowPass(fs, 400, 0.7));
            for (std::size_t i = 0; i < count; ++i) {
                float t = static_cast<float>(i) / fs;
                phase += (80 + 40 * std::exp(-t * 20)) / fs;
                out[i] = std::sin(kTwoPi * phase) * std::exp(-t / 0.25f) + filter.process(dice.white()) * std::exp(-t / 0.03f) * 0.4f;
            }
        } else {
            filter.set(BiquadCoefficients::highPass(fs, 2500, 1.2));
            for (std::size_t i = 0; i < count; ++i) {
                float t = static_cast<float>(i) / fs;
                out[i] = filter.process(dice.white()) * std::exp(-t / 0.05f) * 0.7f + std::sin(kTwoPi * 420 * t) * std::exp(-t / 0.04f) * 0.4f;
            }
        }
        break;
    }
    for (float &s : out) s *= velocity;
    return out;
}

Samples render(const Song &song, int rate) {
    float beat = 60.0f / std::max(song.tempo, 1.0f);
    std::size_t total = framesOf(rate, seconds(song));
    Samples out(total, 0.0f);
    if (total == 0) return out;
    std::map<std::tuple<int, int, std::size_t>, Samples> cache;
    std::uint32_t seed = 11;
    for (const Track &track : song.tracks) {
        ++seed;
        for (const Note &note : track.notes) {
            float held = percussive(track.instrument) ? 0.0f : note.length * beat;
            auto key = std::make_tuple(static_cast<int>(track.instrument), note.pitch, framesOf(rate, held));
            auto found = cache.find(key);
            if (found == cache.end()) found = cache.emplace(key, instrument(track.instrument, note.pitch, held, 1, rate, seed)).first;
            const Samples &voice = found->second;
            std::size_t at = framesOf(rate, note.beat * beat) % total;
            float gain = track.volume * note.velocity;
            for (std::size_t i = 0; i < voice.size(); ++i) out[(at + i) % total] += voice[i] * gain;
        }
    }
    float most = 0;
    for (float s : out) most = std::max(most, std::fabs(s));
    if (most > 0.85f)
        for (float &s : out) s = 0.85f * std::tanh(s / most * 1.2f) / std::tanh(1.2f);
    return out;
}

}
