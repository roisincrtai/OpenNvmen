#include "orchestra.hpp"

#include "ensemble.hpp"
#include "sheet.hpp"

#include "../resonance/instruments.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <limits>
#include <mutex>
#include <thread>
#include <vector>

#if defined(__APPLE__)
#include <fenv.h>
#include <pthread.h>
#include <sys/qos.h>
#endif

namespace starfarer {

namespace {

using resonance::Dice;
using resonance::Filter;
using resonance::kTurn;
using resonance::Samples;
using resonance::Voice;
using resonance::Vowel;
using resonance::Wander;
using Frames = std::int64_t;

constexpr int kRate = resonance::kRate;
constexpr float kStep = 1.0f / static_cast<float>(kRate);
constexpr int kChunk = 512;
constexpr int kControl = 16;
constexpr float kControlStep = kStep * kControl;
constexpr Frames kRing = 131072;
constexpr Frames kAhead = 57344;
constexpr Frames kReply = 19456;
constexpr Frames kKept = std::numeric_limits<Frames>::max();

float smooth(float x) {
    const float t = std::clamp(x, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float pitched(float pitch) { return 440.0f * std::exp2((pitch - 69.0f) / 12.0f); }
float ease(float seconds) { return 1.0f - std::exp(-kControlStep / seconds); }

struct Timed {
    double start = 0, end = 0;
    float pitch = 60, level = 0;
    int vowel = 2;
    Stroke stroke = Stroke::None;
    Consonant consonant = Consonant::None;
    std::int64_t id = -1;
};

class Part {
public:
    Part(const Sheet &sheet, Track track, int lane) : sheet_(&sheet), track_(track), lane_(lane), beats_(1.0 / (sheet.beat() * kRate)) {}

    double beats() const { return beats_; }
    double beat() const { return sheet_->beat(); }

    const Timed *at(double beats) {
        load(beats);
        if (events_.empty()) return nullptr;
        while (hint_ > 0 && events_[hint_].start > beats) --hint_;
        while (hint_ + 1 < events_.size() && events_[hint_ + 1].start <= beats) ++hint_;
        return events_[hint_].start <= beats ? &events_[hint_] : nullptr;
    }

    const std::vector<Timed> &events(double beats) {
        load(beats);
        return events_;
    }

private:
    void load(double beats) {
        const int section = std::clamp(static_cast<int>(std::floor(beats / kSectionBeats)), 0, sheet_->sections() - 1);
        if (section == section_) return;
        section_ = section;
        events_.clear();
        hint_ = 0;
        for (int s = std::max(section - 1, 0); s <= std::min(section + 1, sheet_->sections() - 1); ++s) {
            const double from = static_cast<double>(s) * kSectionBeats;
            std::int64_t k = 0;
            std::vector<Event> page = sheet_->written(s, track_, lane_);
            std::stable_sort(page.begin(), page.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
            for (const Event &e : page) events_.push_back({from + e.start, from + e.start + e.length, e.pitch, e.level, e.vowel, e.stroke, e.consonant, s * 4096ll + k++});
        }
        for (std::size_t k = 0; k + 1 < events_.size(); ++k)
            if (events_[k].pitch == events_[k + 1].pitch && events_[k].end > events_[k + 1].start - 0.05) events_[k].end = events_[k + 1].start - 0.10;
    }

    const Sheet *sheet_;
    Track track_;
    int lane_;
    double beats_;
    int section_ = -1;
    std::size_t hint_ = 0;
    std::vector<Timed> events_;
};

struct Moment {
    double beats = 0;
    float force = 0;
    bool resting = false;
};

struct Air {
    float level = 0;
    float bright = 0;
};

Air airOf(float force) { return {0.20f + 0.80f * std::pow(force, 1.2f), force}; }

struct Grain {
    std::uint32_t state;
    explicit Grain(std::uint32_t seed) : state(seed | 1u) {}
    float white() {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(static_cast<std::int32_t>(state)) * 4.6566129e-10f;
    }
};

float wave(float turns) {
    const float t = turns - std::floor(turns + 0.5f), y = 8 * t - 16 * t * std::fabs(t);
    return 0.225f * (y * std::fabs(y) - y) + y;
}

float sawtooth(float phase, float step) {
    float y = 2 * phase - 1;
    if (phase < step) {
        const float t = phase / step;
        y -= t + t - t * t - 1;
    } else if (phase > 1 - step) {
        const float t = (phase - 1) / step;
        y -= t * t + t + t + 1;
    }
    return y;
}

struct Bank {
    static constexpr std::size_t kModes = 8;
    alignas(16) std::array<float, kModes> a1{}, a2{}, a3{}, gain{}, one{}, two{};

    void tune(std::size_t mode, float hertz, float q, float level) {
        const float g = std::tan(0.5f * kTurn * std::clamp(hertz, 20.0f, 0.45f * kRate) * kStep), k = 1 / std::max(q, 0.1f);
        a1[mode] = 1 / (1 + g * (g + k));
        a2[mode] = g * a1[mode];
        a3[mode] = g * a2[mode];
        gain[mode] = level * k;
    }

    float step(float x) {
        std::array<float, kModes> y;
        for (std::size_t m = 0; m < kModes; ++m) {
            const float v = x - two[m], band = a1[m] * one[m] + a2[m] * v, low = two[m] + a2[m] * one[m] + a3[m] * v;
            one[m] = 2 * band - one[m];
            two[m] = 2 * low - two[m];
            y[m] = band * gain[m];
        }
        return ((y[0] + y[1]) + (y[2] + y[3])) + ((y[4] + y[5]) + (y[6] + y[7]));
    }
};

struct Resonance {
    float hertz, q, level;
};

using Body = std::array<Resonance, 8>;

struct Phrase {
    float late = 0, up = 0.1f, down = 0.1f, slip = 0.1f, stop = 0.1f, scoop = 0, bounce = 0;
    float level = 0, before = 0, pitch = 60, age = 10, seconds = 1;
    const Timed *note = nullptr;
    bool fresh = false, joined = false;
    std::int64_t id = -1;

    void pace(float rise, float fall, float slide) {
        up = ease(rise);
        down = ease(fall);
        slip = ease(slide);
        stop = ease(std::min(fall, 0.2f));
    }

    bool step(Part &part, const Moment &moment, int i) {
        const double beats = moment.beats + (i - late * kRate) * part.beats();
        note = moment.resting ? nullptr : part.at(beats);
        float goal = note && beats < note->end ? note->level : 0.0f;
        fresh = note && note->id != id;
        if (fresh) {
            id = note->id;
            joined = level > 0.02f;
            if (!joined || bounce > 0) pitch = note->pitch + scoop;
            age = 0;
            seconds = static_cast<float>((note->end - note->start) * part.beat());
        }
        age += kControlStep;
        if (bounce > 0 && age > 0.012f) goal *= std::exp(-(age - 0.012f) / bounce);
        if (note) pitch += (note->pitch - pitch) * slip;
        before = level;
        level += (goal - level) * (goal > level ? up : moment.resting ? stop : down);
        if (level < 1e-4f && goal < 1e-4f) {
            level = 0;
            return false;
        }
        return true;
    }

    float swell(float amount) const { return seconds > 0.7f ? 1 + amount * (std::sin(0.5f * kTurn * std::clamp(age / seconds, 0.0f, 1.0f)) - 0.4f) : 1.0f; }
};

struct BowStyle {
    float rise = 0.12f, fall = 0.2f, slide = 0.03f;
    float dark = 900, open = 4200;
    float vibrato = 0.18f, spread = 0.08f, rosin = 0.10f;
    float bounce = 0, swell = 0.16f, dry = 0.30f;
};

constexpr Body kViolin{{{278, 7, 0.55f}, {458, 11, 0.62f}, {548, 11, 0.62f}, {870, 4, 0.40f}, {1210, 3, 0.26f}, {2050, 2.2f, 0.34f}, {2750, 1.8f, 0.52f}, {4300, 2, 0.20f}}};
constexpr Body kViola{{{222, 7, 0.60f}, {365, 10, 0.62f}, {440, 10, 0.55f}, {720, 4, 0.42f}, {1050, 3, 0.34f}, {1700, 2.2f, 0.30f}, {2300, 1.8f, 0.38f}, {3600, 2, 0.13f}}};
constexpr Body kCello{{{98, 6, 0.60f}, {182, 9, 0.62f}, {224, 9, 0.52f}, {400, 4, 0.44f}, {680, 3, 0.34f}, {1080, 2.4f, 0.28f}, {1900, 1.8f, 0.30f}, {2900, 2, 0.11f}}};
constexpr Body kContrabass{{{62, 5, 0.70f}, {104, 7, 0.62f}, {165, 7, 0.50f}, {290, 4, 0.40f}, {510, 3, 0.30f}, {820, 2.4f, 0.20f}, {1350, 2, 0.13f}, {2200, 2, 0.05f}}};
constexpr Body kNoBody{{{100, 1, 0}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}}};

class Bow {
public:
    Bow(const BowStyle &style, const Body &body, std::uint32_t seed) : style_(style), dice_(seed), grain_(dice_.next()), drift_(dice_.next(), 1.7f), arm_(dice_.next(), 7.0f) {
        const bool alone = style.spread == 0;
        line_.late = alone ? 0.0f : style.bounce > 0 ? dice_.range(-0.004f, 0.012f) : dice_.range(-0.02f, 0.045f);
        line_.pace(style.rise * dice_.range(0.8f, 1.25f), style.fall, style.slide * dice_.range(0.8f, 1.4f));
        line_.bounce = style.bounce;
        detune_ = dice_.gauss() * style.spread;
        rate_ = dice_.range(5.0f, 6.4f);
        depth_ = style.vibrato * dice_.range(0.7f, 1.3f);
        sway_ = dice_.unit();
        phase_ = dice_.unit();
        place_ = dice_.range(0.085f, 0.155f);
        shake_ = dice_.unit();
        shakeRate_ = dice_.range(10.5f, 13.5f);
        change_ = dice_.range(0.6f, 2.8f);
        const float size = alone ? 1.0f : 1 + 0.03f * dice_.gauss();
        for (std::size_t k = 0; k < body.size(); ++k) body_.tune(k, body[k].hertz * size * (1 + 0.012f * dice_.gauss()), body[k].q, body[k].level * dice_.range(0.8f, 1.2f));
    }

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            if (!line_.step(part, moment, i)) continue;
            const Air air = airOf(moment.force);
            if (line_.fresh) {
                if (line_.joined) turn_ = line_.seconds < 0.45f ? 0.30f : 0.22f;
                scratch_ = line_.joined ? 0.5f : 1.0f;
                change_ = dice_.range(1.5f, 3.2f);
            }
            change_ -= kControlStep;
            if (change_ < 0 && style_.bounce == 0) {
                change_ = dice_.range(1.5f, 3.2f);
                turn_ = 0.42f;
                scratch_ = 0.6f;
            }
            turn_ *= kTurnFall;
            scratch_ *= kScratchFall;
            sway_ += rate_ * (1 + 0.06f * drift_.step()) * kControlStep;
            sway_ -= std::floor(sway_);
            float shake = 1;
            if (line_.note && line_.note->stroke == Stroke::Tremolo) {
                shake_ += shakeRate_ * kControlStep;
                shake_ -= std::floor(shake_);
                const float y = std::sin(shake_ * 0.5f * kTurn);
                shake = 0.35f + 0.9f * y * y;
            }
            tremble_ += (shake - tremble_) * 0.25f;
            const float press = line_.level * (0.35f + 0.65f * air.bright), wide = depth_ * (0.75f + 0.5f * air.bright) * smooth((line_.age - 0.10f) / 0.45f);
            const float next = pitched(line_.pitch + detune_ + wide * wave(sway_) + 0.045f * drift_.step() - 0.12f * scratch_ * press) * kStep;
            if (step_ <= 0) step_ = next;
            string_.tune(style_.dark + style_.open * press * (1 + 0.12f * wave(sway_ + 0.2f)), 0.65f);
            const float slope = (next - step_) / kControl, gain = line_.level * air.level * tremble_ * (1 - turn_) * line_.swell(style_.swell) * (1 + 0.10f * arm_.step());
            const float from = line_.before == 0 ? 0 : gain_, grow = (gain - from) / kControl, hiss = style_.rosin * (0.5f + 0.5f * press) + 0.55f * style_.rosin * 4 * scratch_, edge = 0.55f + 0.3f * press;
            float g = from;
            for (int k = 0; k < kControl; ++k) {
                step_ += slope;
                g += grow;
                phase_ += step_;
                phase_ -= phase_ >= 1 ? 1.0f : 0.0f;
                const float other = phase_ + place_ - (phase_ + place_ >= 1 ? 1.0f : 0.0f);
                string_.step(sawtooth(phase_, step_) - edge * sawtooth(other, step_) + grain_.white() * hiss * (phase_ < place_ ? 1.6f : 0.5f));
                out[i + k] += (string_.low * style_.dry + body_.step(string_.low)) * g;
            }
            step_ = next;
            gain_ = gain;
        }
    }

private:
    static constexpr float kTurnFall = 0.99345f, kScratchFall = 0.98895f;
    BowStyle style_;
    Dice dice_;
    Grain grain_;
    Wander drift_, arm_;
    Filter string_;
    Bank body_;
    Phrase line_;
    float detune_, rate_, depth_, sway_, phase_, place_, shake_, shakeRate_, change_;
    float tremble_ = 1, turn_ = 0, scratch_ = 0, step_ = 0, gain_ = 0;
};

struct SingerStyle {
    Voice voice = Voice::Soprano;
    float tract = 1, vibrato = 0.25f, spread = 0.075f, breath = 0.06f;
    bool solo = false;
};

class Singer {
public:
    Singer(const SingerStyle &style, std::uint32_t seed) : style_(style), dice_(seed), grain_(dice_.next()), drift_(dice_.next(), 2.3f), swell_(dice_.next(), 0.6f), rough_(dice_.next(), 21.0f) {
        line_.late = style.solo ? 0.0f : dice_.range(-0.02f, 0.06f);
        line_.pace(style.solo ? 0.09f : dice_.range(0.09f, 0.18f), dice_.range(0.2f, 0.32f), style.solo ? 0.065f : dice_.range(0.035f, 0.055f));
        line_.scoop = -0.6f;
        detune_ = dice_.gauss() * style.spread;
        tract_ = style.tract * (style.solo ? 1.0f : dice_.range(0.95f, 1.05f));
        rate_ = dice_.range(4.8f, 5.9f);
        widest_ = style.vibrato * dice_.range(0.7f, 1.3f);
        sway_ = dice_.unit();
        phase_ = dice_.unit();
        air_.tune(2600, 0.7f);
        burst_.tune(dice_.range(3800.0f, 5600.0f), 1.1f);
        shape(1, pitched(60));
    }

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            if (!line_.step(part, moment, i)) continue;
            const Air air = airOf(moment.force);
            if (line_.fresh) {
                vowel_ = line_.note->vowel;
                switch (line_.note->consonant) {
                case Consonant::Hum: closed_ = line_.joined ? 0.7f : 1.0f; break;
                case Consonant::Tongue: dip_ = 0.55f; break;
                case Consonant::Bite:
                    dip_ = 0.95f;
                    bite_ = 1;
                    break;
                default: break;
                }
            }
            if (line_.age > 0.05f) closed_ *= 0.9925f;
            dip_ *= 0.9890f;
            bite_ *= 0.9860f;
            sway_ += rate_ * kControlStep;
            sway_ -= std::floor(sway_);
            const float sway = wave(sway_) * smooth((line_.age - 0.25f) / 0.8f);
            const float next = pitched(line_.pitch + detune_ + widest_ * sway + 0.055f * drift_.step() + 0.02f * rough_.step()) * kStep;
            if (step_ <= 0) step_ = next;
            if (++count_ % 3 == 0) shape(1 - std::exp(-3 * kControlStep / 0.10f), next * kRate);
            throat_.tune(850 + 3000 * line_.level * (0.45f + 0.55f * air.bright), 0.6f);
            const float slope = (next - step_) / kControl;
            const float gain = line_.level * air.level * (1 - dip_) * (1 - 0.3f * closed_) * line_.swell(style_.solo ? 0.24f : 0.16f) * (1 + 0.12f * swell_.step()) * (1 + (style_.solo ? 0.10f : 0.04f) * sway);
            const float from = line_.before == 0 ? 0 : gain_, grow = (gain - from) / kControl, breath = style_.breath * (1.3f - 0.6f * air.bright), spit = bite_ * 0.16f * line_.level * air.level;
            float g = from;
            for (int k = 0; k < kControl; ++k) {
                step_ += slope;
                g += grow;
                phase_ += step_;
                phase_ -= phase_ >= 1 ? 1.0f : 0.0f;
                const float white = grain_.white();
                throat_.step(sawtooth(phase_, step_));
                air_.step(white * (phase_ < 0.55f ? 1.0f : 0.35f));
                burst_.step(white);
                const float x = throat_.low + air_.high * breath;
                out[i + k] += (mouth_.step(x) + x * 0.02f) * g + burst_.band * spit;
            }
            step_ = next;
            gain_ = gain;
        }
    }

private:
    void shape(float soft, float hertz) {
        const resonance::Formants &goal = resonance::formants(style_.voice, static_cast<Vowel>(std::clamp(vowel_, 0, 2)));
        for (std::size_t k = 0; k < 5; ++k) {
            centre_[k] += (goal.hertz[k] * tract_ - centre_[k]) * soft;
            width_[k] += (goal.width[k] * 1.25f - width_[k]) * soft;
            gains_[k] += (std::pow(10.0f, goal.level[k] * 0.86f / 20) - gains_[k]) * soft;
            const float place = k == 0 ? std::max(centre_[0], hertz) : k == 1 ? std::max(centre_[1], hertz * 1.6f) : centre_[k];
            mouth_.tune(k, place, place / std::max(width_[k], 0.12f * hertz), gains_[k] * (k == 0 ? 1 - 0.5f * closed_ : 1 - 0.93f * closed_));
        }
        mouth_.tune(5, 260 * tract_, 2.5f, 0.45f * closed_);
    }

    SingerStyle style_;
    Dice dice_;
    Grain grain_;
    Wander drift_, swell_, rough_;
    Bank mouth_;
    Filter throat_, air_, burst_;
    Phrase line_;
    std::array<float, 5> centre_{}, width_{}, gains_{};
    float detune_, tract_, rate_, widest_, sway_, phase_;
    float step_ = 0, gain_ = 0, closed_ = 0, dip_ = 0, bite_ = 0;
    int vowel_ = 2, count_ = 0;
};

struct BrassStyle {
    float open = 3300, drive = 1.8f, rise = 0.034f;
    float body = 480, bell = 1250;
};

constexpr BrassStyle kHorn{3300, 1.8f, 0.034f, 480, 1250};
constexpr BrassStyle kTrumpet{6200, 2.2f, 0.022f, 1150, 2500};
constexpr BrassStyle kTrombone{4000, 2.4f, 0.028f, 520, 1500};
constexpr BrassStyle kTuba{1900, 1.6f, 0.040f, 230, 620};

class Blower {
public:
    Blower(const BrassStyle &style, std::uint32_t seed) : style_(style), dice_(seed), grain_(dice_.next()), drift_(dice_.next(), 1.7f), lip_(dice_.next(), 31.0f) {
        line_.late = dice_.range(-0.012f, 0.030f);
        line_.pace(style.rise * dice_.range(0.85f, 1.2f), 0.11f, 0.010f);
        detune_ = dice_.gauss() * 0.05f;
        rate_ = dice_.range(4.4f, 5.4f);
        sway_ = dice_.unit();
        phase_ = dice_.unit();
        body_.tune(style.body * dice_.range(0.97f, 1.03f), 1.1f);
        bell_.tune(style.bell * dice_.range(0.97f, 1.03f), 1.4f);
    }

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            if (!line_.step(part, moment, i)) continue;
            const Air air = airOf(moment.force);
            if (line_.fresh) {
                bite_ = line_.joined && line_.seconds > 0.6f ? 0.6f : 1.0f;
                dip_ = line_.joined ? 0.45f : 0.0f;
            }
            bite_ *= 0.99630f;
            dip_ *= 0.98350f;
            sway_ += rate_ * kControlStep;
            sway_ -= std::floor(sway_);
            const float bend = detune_ - 0.45f * std::exp(-line_.age / 0.028f) * bite_ + 0.07f * smooth((line_.age - 0.4f) / 0.7f) * wave(sway_) + 0.05f * drift_.step() + 0.03f * lip_.step() * (0.3f + bite_);
            const float next = pitched(line_.pitch + bend) * kStep;
            if (step_ <= 0) step_ = next;
            const float effort = std::min(line_.level * line_.swell(0.18f) * (0.45f + 0.55f * air.bright), 1.0f);
            bore_.tune((230.0f + style_.open * std::pow(effort, 1.7f)) * (1.0f + 0.7f * bite_), 0.75f);
            const float push = 1.2f + style_.drive * effort, slope = (next - step_) / kControl, gain = line_.level * air.level * (1 - dip_) * line_.swell(0.18f);
            const float from = line_.before == 0 ? 0 : gain_, grow = (gain - from) / kControl;
            float g = from;
            for (int k = 0; k < kControl; ++k) {
                step_ += slope;
                g += grow;
                phase_ += step_;
                phase_ -= phase_ >= 1 ? 1.0f : 0.0f;
                bore_.step(sawtooth(phase_, step_) + grain_.white() * 0.05f * bite_);
                const float x = std::tanh(bore_.low * push);
                body_.step(x);
                bell_.step(x);
                out[i + k] += (x * 0.55f + body_.peak * 0.7f + bell_.peak * 0.5f) * g;
            }
            step_ = next;
            gain_ = gain;
        }
    }

private:
    BrassStyle style_;
    Dice dice_;
    Grain grain_;
    Wander drift_, lip_;
    Filter bore_, body_, bell_;
    Phrase line_;
    float detune_, rate_, sway_, phase_;
    float bite_ = 0, dip_ = 0, step_ = 0, gain_ = 0;
};

constexpr float kStringMass = 2.2f, kBrassMass = 2, kChoirMass = 1;

struct MassStyle {
    Family family = Family::Violin;
    float level = 1;
    float rise = 0.34f, quick = 0.09f, fall = 0.42f;
    float open = 1.9f, swell = 0.22f;
    float bounce = 0;
};

class Mass {
public:
    Mass(const MassStyle &style, std::uint32_t seed) : style_(style), dice_(seed), breath_(dice_.next(), 0.37f), lean_(dice_.next(), 0.8f), shiver_(dice_.next(), 13.0f), flutter_(dice_.next(), 11.0f) {
        late_ = style.bounce > 0 ? dice_.range(0.0f, 0.010f) : dice_.range(0.0f, 0.035f);
        detune_ = dice_.gauss() * 0.03f;
    }

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            const double beats = moment.beats + (i - late_ * kRate) * part.beats();
            const Timed *note = moment.resting ? nullptr : part.at(beats);
            const bool sounding = note && beats < note->end;
            if (note && sounding && note->id != id_) begin(*note, part, moment);
            const Air air = airOf(moment.force);
            const float breath = breath_.step(), lean = lean_.step(), shiver = shiver_.step(), flutter = flutter_.step();
            for (Tone &tone : tones_) {
                const bool held = sounding && tone.id == note->id;
                tone.age += kControlStep;
                float goal = held ? tone.strength : 0;
                if (held && style_.bounce > 0) goal *= std::exp(-std::max(tone.age - 0.03f, 0.0f) / style_.bounce);
                const float u = std::clamp(tone.age / std::max(tone.seconds, 0.1f), 0.0f, 1.0f), arch = tone.seconds > 1.2f ? style_.swell * (std::sin(0.5f * kTurn * u) - 0.55f) : 0;
                tone.level += (goal - tone.level) * (goal > tone.level ? tone.up : moment.resting ? tone.stop : tone.down);
                const float press = std::clamp(tone.level * (1 + arch) * (0.25f + 0.85f * air.bright), 0.0f, 1.2f);
                const float layer = std::clamp(style_.open * press, 0.0f, 1.999f), blend = layer - std::floor(layer);
                const float gain = tone.level * air.level * (1 + arch) * (1 + 0.10f * breath) * style_.level;
                const float near = gain * (tone.trembling ? 0.55f + 0.75f * shiver : 1 + 0.14f * lean), far = gain * (tone.trembling ? 0.55f + 0.75f * flutter : 1 - 0.14f * lean);
                const std::size_t low = layer >= 1 ? 1 : 0;
                const double pace = tone.pace * (1 + 0.0009 * static_cast<double>(lean));
                const float stepNear = (near - tone.near) / kControl, stepFar = (far - tone.far) / kControl;
                for (int k = 0; k < kControl; ++k) {
                    tone.near += stepNear;
                    tone.far += stepFar;
                    tone.first += pace;
                    tone.second += pace * 1.00031;
                    out[i + k] += tone.colour->read(low, blend, tone.first) * tone.near + tone.colour->read(low, blend, tone.second) * tone.far;
                }
            }
            std::erase_if(tones_, [&](const Tone &tone) { return tone.level < 1e-4f && tone.age > 0.05f; });
        }
    }

    bool foresee(Part &part, double beats, double until) {
        for (const Timed &e : part.events(beats)) {
            if (e.end < beats) continue;
            if (e.start > until) break;
            if (e.id <= seen_) continue;
            seen_ = e.id;
            Colour::of(style_.family, e.pitch, e.vowel);
            return true;
        }
        return false;
    }

    void forget() { seen_ = -1; }

private:
    struct Tone {
        std::shared_ptr<const Colour> colour;
        std::int64_t id = -1;
        double first = 0, second = 0, pace = 1;
        float strength = 1, level = 0, age = 0, seconds = 1, up = 0.1f, down = 0.1f, stop = 0.1f, near = 0, far = 0;
        bool trembling = false;
    };

    void begin(const Timed &note, Part &part, const Moment &moment) {
        id_ = note.id;
        Tone tone;
        tone.colour = Colour::of(style_.family, note.pitch, note.vowel);
        tone.id = note.id;
        tone.first = Colour::kFrames * static_cast<double>(dice_.unit());
        tone.second = tone.first + Colour::kFrames * static_cast<double>(dice_.range(0.3f, 0.7f));
        tone.pace = std::exp2(static_cast<double>(note.pitch + detune_ - tone.colour->pitch()) / 12);
        tone.strength = note.level;
        tone.seconds = static_cast<float>((note.end - note.start) * part.beat());
        tone.trembling = note.stroke == Stroke::Tremolo;
        const float urge = std::clamp(1.3f * note.level * moment.force + (tone.seconds < 0.9f ? 0.5f : 0.0f), 0.0f, 1.0f), rise = style_.rise + (style_.quick - style_.rise) * urge;
        tone.up = ease(std::min(rise, 0.45f * tone.seconds) / 2);
        tone.down = ease(std::min(style_.fall, 0.5f * tone.seconds + 0.06f) / 2);
        tone.stop = ease(0.12f);
        tones_.push_back(std::move(tone));
    }

    MassStyle style_;
    Dice dice_;
    Wander breath_, lean_, shiver_, flutter_;
    std::vector<Tone> tones_;
    std::int64_t id_ = -1, seen_ = -1;
    float late_ = 0, detune_ = 0;
};

enum class Pipe { Flute, Oboe, Clarinet, Bassoon };

constexpr Body kFluteBore{{{800, 0.9f, 0.45f}, {1700, 1.2f, 0.25f}, {3200, 1.4f, 0.12f}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}}};
constexpr Body kOboeBore{{{620, 1.6f, 0.45f}, {1080, 2.6f, 0.95f}, {2850, 3.0f, 0.55f}, {4300, 2.5f, 0.12f}, {330, 1.4f, 0.25f}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}}};
constexpr Body kClarinetBore{{{420, 1.0f, 0.45f}, {1450, 1.3f, 0.34f}, {2300, 1.8f, 0.18f}, {3500, 2.0f, 0.08f}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}}};
constexpr Body kBassoonBore{{{260, 1.4f, 0.45f}, {480, 2.4f, 0.95f}, {1180, 2.4f, 0.34f}, {2200, 2.2f, 0.10f}, {140, 1.3f, 0.30f}, {100, 1, 0}, {100, 1, 0}, {100, 1, 0}}};

class Reed {
public:
    Reed(Pipe pipe, std::uint32_t seed) : pipe_(pipe), dice_(seed), grain_(dice_.next()), drift_(dice_.next(), 1.9f), breath_(dice_.next(), 4.0f) {
        line_.late = dice_.range(-0.012f, 0.025f);
        line_.pace(pipe == Pipe::Flute ? 0.045f : pipe == Pipe::Clarinet ? 0.050f : 0.030f, pipe == Pipe::Clarinet ? 0.09f : 0.07f, 0.007f);
        detune_ = dice_.gauss() * 0.05f;
        rate_ = dice_.range(4.7f, 5.6f);
        sway_ = dice_.unit();
        phase_ = dice_.unit();
        const Body &bore = pipe == Pipe::Flute ? kFluteBore : pipe == Pipe::Oboe ? kOboeBore : pipe == Pipe::Clarinet ? kClarinetBore : kBassoonBore;
        for (std::size_t k = 0; k < bore.size(); ++k) bore_.tune(k, bore[k].hertz * dice_.range(0.97f, 1.03f), bore[k].q, bore[k].level);
    }

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            if (!line_.step(part, moment, i)) continue;
            const Air air = airOf(moment.force);
            if (line_.fresh) {
                chiff_ = line_.joined ? 0.35f : 1.0f;
                dip_ = line_.joined ? 0.35f : 0.0f;
            }
            chiff_ *= 0.9905f;
            dip_ *= 0.9780f;
            sway_ += rate_ * kControlStep;
            sway_ -= std::floor(sway_);
            const float sway = wave(sway_) * smooth((line_.age - 0.18f) / 0.6f), bend = pipe_ == Pipe::Clarinet ? 0.01f : pipe_ == Pipe::Flute ? 0.07f : pipe_ == Pipe::Oboe ? 0.13f : 0.08f;
            if (line_.note && line_.note->stroke == Stroke::Trill) {
                trill_ += 11.5f * kControlStep;
                trill_ -= std::floor(trill_);
                flutter_ += ((trill_ < 0.5f ? 0.0f : 2.0f) - flutter_) * 0.2f;
            } else flutter_ *= 0.8f;
            const float next = pitched(line_.pitch + flutter_ + detune_ + bend * sway + 0.035f * drift_.step() - 0.15f * chiff_) * kStep;
            if (step_ <= 0) step_ = next;
            const float effort = std::min(line_.level * line_.swell(0.22f) * (0.4f + 0.6f * air.bright) * (1 + 0.10f * breath_.step()), 1.0f);
            const float gain = line_.level * air.level * (1 - dip_) * line_.swell(0.22f) * (1 + (pipe_ == Pipe::Flute ? 0.16f : pipe_ == Pipe::Clarinet ? 0.01f : 0.07f) * sway);
            const float slope = (next - step_) / kControl, from = line_.before == 0 ? 0 : gain_, grow = (gain - from) / kControl, hertz = next * kRate;
            jet_.tune(hertz * (pipe_ == Pipe::Flute ? 2.0f : 3.0f), 1.4f);
            float g = from;
            const auto blow = [&](const auto &sound) {
                for (int k = 0; k < kControl; ++k) {
                    step_ += slope;
                    g += grow;
                    phase_ += step_;
                    phase_ -= phase_ >= 1 ? 1.0f : 0.0f;
                    jet_.step(grain_.white());
                    const float x = sound(phase_);
                    out[i + k] += (bore_.step(x) + x * 0.12f) * g;
                }
            };
            switch (pipe_) {
            case Pipe::Flute: {
                const float second = 0.10f + 0.42f * effort + 0.2f * chiff_, third = 0.03f + 0.20f * effort + 0.25f * chiff_, hiss = 0.10f + 0.10f * effort + 0.9f * chiff_;
                blow([&](float p) {
                    const float jet = wave(p);
                    return jet + second * wave(2 * p + 0.12f) + third * wave(3 * p + 0.3f) + 0.05f * effort * wave(4 * p) + jet_.band * hiss * (1 + 0.7f * jet);
                });
                break;
            }
            case Pipe::Clarinet: {
                const float push = 1.1f + 3.0f * effort, lean = 0.05f + 0.22f * effort * smooth((hertz - 220) / 500), hiss = 0.03f + 0.25f * chiff_;
                blow([&](float p) {
                    const float bore = wave(p), y = bore * push + lean, reed = y / std::sqrt(1 + y * y);
                    return reed * 0.9f + jet_.band * hiss * (1 - 0.6f * bore);
                });
                break;
            }
            default: {
                const float beat = (pipe_ == Pipe::Oboe ? 5.0f : 7.0f) + (pipe_ == Pipe::Oboe ? 15.0f : 18.0f) * effort, rest = 1 / std::sqrt(kTurn * beat), hiss = 0.03f + 0.3f * chiff_, loud = 1.1f + 0.05f * beat;
                blow([&](float p) {
                    const float shut = std::exp(beat * (wave(p + 0.25f) - 1));
                    return (shut - rest) * loud + jet_.band * hiss * (0.3f + shut);
                });
            }
            }
            step_ = next;
            gain_ = gain;
        }
    }

private:
    Pipe pipe_;
    Dice dice_;
    Grain grain_;
    Wander drift_, breath_;
    Filter jet_;
    Bank bore_;
    Phrase line_;
    float detune_, rate_, sway_, phase_;
    float trill_ = 0, flutter_ = 0, chiff_ = 0, dip_ = 0, step_ = 0, gain_ = 0;
};

class Pipes {
public:
    Pipes(bool pedal, std::uint32_t seed) : pedal_(pedal), dice_(seed) {}

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            const double beats = moment.beats + i * part.beats();
            const Timed *e = moment.resting ? nullptr : part.at(beats);
            const bool sounding = e && beats < e->end;
            if (sounding && e->id != id_) {
                if (!(id_ >= 0 && slots_[now_].pitch == e->pitch && slots_[now_].goal > 0)) {
                    slots_[now_].goal = 0;
                    now_ = 1 - now_;
                    speak(slots_[now_], e->pitch, e->level);
                }
                id_ = e->id;
            }
            if (!sounding) {
                slots_[now_].goal = 0;
                id_ = -1;
            }
            const float air = airOf(moment.force).level;
            for (Slot &s : slots_) {
                const float before = s.level;
                s.level += (s.goal - s.level) * ease(s.goal > s.level ? 0.05f : 0.13f);
                if (s.level < 1e-4f && s.goal == 0) {
                    s.level = 0;
                    continue;
                }
                const float grow = (s.level - before) / kControl;
                for (Partial &p : s.partials) {
                    if (p.amp == 0) continue;
                    float x = p.x, y = p.y, g = before;
                    for (int k = 0; k < kControl; ++k) {
                        g += grow;
                        out[i + k] += y * p.amp * g * air;
                        const float nx = x * p.c - y * p.s;
                        y = x * p.s + y * p.c;
                        x = nx;
                    }
                    const float fix = 1.5f - 0.5f * (x * x + y * y);
                    p.x = x * fix;
                    p.y = y * fix;
                }
            }
        }
    }

private:
    struct Partial {
        float x = 1, y = 0, c = 1, s = 0, amp = 0;
    };
    struct Slot {
        std::array<Partial, 14> partials;
        float pitch = 0, level = 0, goal = 0;
    };

    void speak(Slot &slot, float pitch, float level) {
        constexpr std::array<float, 7> ratios{0.5f, 1, 2, 3, 4, 6, 8};
        const float full = std::clamp(level, 0.0f, 1.0f);
        const std::array<float, 7> amps{0.35f, 1.0f, 0.62f, 0.26f * full, 0.42f * full, 0.2f * full, 0.24f * full * full};
        const float base = pitched(pitch) * (pedal_ ? 0.5f : 1.0f);
        for (std::size_t k = 0; k < slot.partials.size(); ++k) {
            Partial &p = slot.partials[k];
            const float f = base * ratios[k % 7] * (k < 7 ? 1.0f : 1.0018f) * (1 + 0.0006f * dice_.gauss());
            p.amp = f < 9000 && f > 22 ? amps[k % 7] * (k < 7 ? 0.6f : 0.4f) : 0.0f;
            const float w = kTurn * f * kStep, phase = dice_.unit() * kTurn;
            p.c = std::cos(w);
            p.s = std::sin(w);
            p.x = std::cos(phase);
            p.y = std::sin(phase);
        }
        slot.pitch = pitch;
        slot.level = 0;
        slot.goal = level;
    }

    bool pedal_;
    Dice dice_;
    std::array<Slot, 2> slots_;
    std::size_t now_ = 0;
    std::int64_t id_ = -1;
};

void ring(Samples &out, float frequency, float level, float decay, float phase) {
    if (frequency > 0.42f * kRate || level <= 0) return;
    const auto last = std::min(out.size(), static_cast<std::size_t>(decay * 6.5f * kRate));
    const double w = static_cast<double>(kTurn) * frequency / kRate, fall = std::exp(-1.0 / (static_cast<double>(decay) * kRate)), twice = 2 * std::cos(w) * fall, square = fall * fall;
    double b = level * std::sin(phase - w) / fall, a = level * std::sin(phase);
    for (std::size_t i = 0; i < last; ++i) {
        out[i] += static_cast<float>(a);
        const double next = twice * a - square * b;
        b = a;
        a = next;
    }
}

Samples hammered(float pitch, float force, std::uint32_t seed) {
    Dice dice(seed);
    const float f = pitched(pitch), longest = std::clamp(5.2f - (pitch - 40) * 0.055f, 1.2f, 5.2f);
    Samples out(static_cast<std::size_t>(std::min(longest * 1.3f, 5.5f) * kRate), 0.0f);
    const float stiff = 0.00012f * std::exp2((pitch - 60) / 14), tilt = 1.75f - 0.75f * force;
    for (int n = 1; n <= 18; ++n) {
        const float order = static_cast<float>(n), at = f * order * std::sqrt(1 + stiff * order * order);
        const float level = std::pow(order, -tilt) * (0.25f + std::fabs(std::sin(order * 0.5f * kTurn / 8.2f)));
        const float decay = longest * 0.42f / (1 + 0.32f * (order - 1));
        ring(out, at * 0.99982f, level * 0.55f, decay * 0.45f, 0.3f);
        ring(out, at * (1.0002f + 0.0002f * dice.unit()), level * 0.35f, decay, 0.3f + dice.unit());
    }
    Filter felt;
    felt.tune(700 + 1500 * force, 0.8f);
    float a = 0.30f * force;
    const float fall = std::exp(-kStep / 0.012f);
    for (std::size_t i = 0; i < static_cast<std::size_t>(0.09f * kRate) && i < out.size(); ++i) {
        felt.step(dice.white());
        out[i] += felt.low * a;
        a *= fall;
    }
    resonance::fadeEnds(out, 0.0012f, 0.12f);
    return out;
}

Samples plucked(float pitch, float force, std::uint32_t seed) {
    Dice dice(seed);
    const float f = pitched(pitch), longest = std::clamp(3.2f - (pitch - 48) * 0.035f, 0.9f, 3.2f);
    Samples out(static_cast<std::size_t>(longest * kRate), 0.0f);
    for (int n = 1; n <= 16; ++n) {
        const float order = static_cast<float>(n);
        const float level = std::fabs(std::sin(order * 0.5f * kTurn * 0.31f)) * std::pow(order, -1.55f + 0.35f * force);
        ring(out, f * order * (1 + 0.00003f * order * order), level, longest * 0.30f / (1 + 0.20f * (order - 1)), 0.2f * dice.unit());
    }
    Filter nail;
    nail.tune(2400, 1.0f);
    float a = 0.22f * force;
    const float fall = std::exp(-kStep / 0.004f);
    for (std::size_t i = 0; i < static_cast<std::size_t>(0.03f * kRate); ++i) {
        nail.step(dice.white());
        out[i] += nail.band * a;
        a *= fall;
    }
    resonance::fadeEnds(out, 0.0008f, 0.15f);
    return out;
}

Samples kettled(float pitch, float force, std::uint32_t seed) {
    Dice dice(seed);
    const float f = pitched(pitch);
    Samples out(static_cast<std::size_t>(3.2f * kRate), 0.0f);
    constexpr std::array<std::array<float, 3>, 8> modes{{{1.0f, 1.0f, 0.62f}, {1.504f, 0.62f, 0.50f}, {1.742f, 0.24f, 0.20f}, {2.0f, 0.42f, 0.40f}, {2.245f, 0.16f, 0.16f}, {2.494f, 0.24f, 0.26f}, {2.979f, 0.14f, 0.18f}, {0.85f, 0.30f, 0.07f}}};
    for (const auto &m : modes) ring(out, f * m[0] * dice.range(0.998f, 1.002f), m[1] * (m[0] < 1.1f ? 1 : 0.5f + 0.5f * force), m[2] * 1.25f, dice.unit() * 0.5f);
    Filter head;
    head.tune(260 + 900 * force, 0.8f);
    float a = 0.9f * force;
    const float fall = std::exp(-kStep / 0.022f);
    for (std::size_t i = 0; i < static_cast<std::size_t>(0.2f * kRate); ++i) {
        head.step(dice.white());
        out[i] += head.low * a;
        a *= fall;
    }
    resonance::fadeEnds(out, 0.0008f, 0.4f);
    return out;
}

Samples tubed(float pitch, float force, std::uint32_t seed) {
    Dice dice(seed);
    const float f = pitched(pitch);
    Samples out(static_cast<std::size_t>(6.0f * kRate), 0.0f);
    constexpr std::array<std::array<float, 3>, 8> modes{{{1.0f, 0.10f, 1.6f}, {2.0f, 1.0f, 2.4f}, {3.01f, 0.75f, 1.9f}, {4.17f, 0.55f, 1.3f}, {5.43f, 0.36f, 0.9f}, {6.79f, 0.22f, 0.6f}, {8.21f, 0.14f, 0.4f}, {9.76f, 0.08f, 0.25f}}};
    for (const auto &m : modes) {
        const float level = m[1] * (m[0] > 4 ? 0.4f + 0.6f * force : 1.0f);
        ring(out, f * m[0], level * 0.6f, m[2] * 0.75f, dice.unit() * kTurn);
        ring(out, f * m[0] * dice.range(1.0004f, 1.0012f), level * 0.4f, m[2] * 0.75f, dice.unit() * kTurn);
    }
    resonance::fadeEnds(out, 0.0015f, 0.6f);
    return out;
}

Samples tined(float pitch, float force, std::uint32_t seed) {
    Dice dice(seed);
    const float f = pitched(pitch), longest = std::clamp(2.6f - (pitch - 72) * 0.04f, 0.8f, 2.6f);
    Samples out(static_cast<std::size_t>(longest * kRate), 0.0f);
    ring(out, f, 0.8f, longest * 0.30f, 0);
    ring(out, f * 1.0009f, 0.25f, longest * 0.34f, dice.unit() * kTurn);
    ring(out, f * 2.0f, 0.10f, longest * 0.16f, dice.unit());
    ring(out, f * 3.93f, 0.16f * (0.4f + force), longest * 0.08f, dice.unit());
    ring(out, f * 6.7f, 0.07f * (0.3f + force), 0.05f, dice.unit());
    Filter felt;
    felt.tune(1100, 1.2f);
    float a = 0.16f * (0.4f + force);
    for (std::size_t i = 0; i < static_cast<std::size_t>(0.05f * kRate); ++i) {
        felt.step(dice.white());
        out[i] += felt.band * a;
        a *= 0.9975f;
    }
    resonance::fadeEnds(out, 0.0012f, 0.2f);
    return out;
}

Samples boomed(float force, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(static_cast<std::size_t>(2.6f * kRate), 0.0f);
    float phase = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kStep;
        phase += (43 + 22 * force * std::exp(-t / 0.045f)) * kStep;
        phase -= std::floor(phase);
        out[i] = wave(phase) * std::exp(-t / 0.62f);
    }
    ring(out, dice.range(76.0f, 82.0f), 0.42f, 0.34f, 0.3f);
    ring(out, dice.range(112.0f, 121.0f), 0.24f, 0.24f, 0.7f);
    ring(out, dice.range(158.0f, 170.0f), 0.13f, 0.16f, 1.1f);
    Filter felt;
    felt.tune(150 + 500 * force, 0.7f);
    float a = 1.1f * force;
    for (std::size_t i = 0; i < static_cast<std::size_t>(0.3f * kRate); ++i) {
        felt.step(dice.white());
        out[i] += felt.low * a;
        a *= 0.99935f;
    }
    resonance::fadeEnds(out, 0.002f, 0.4f);
    return out;
}

Samples crashed(float force, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(static_cast<std::size_t>(5.5f * kRate), 0.0f);
    for (int k = 0; k < 64; ++k) {
        const float u = (static_cast<float>(k) + dice.unit()) / 64, f = 320 * std::pow(30.0f, std::pow(u, 0.8f));
        ring(out, f, 0.075f * dice.range(0.4f, 1.2f), (1.7f - 1.35f * u) * dice.range(0.7f, 1.2f), dice.unit() * kTurn);
    }
    Grain grain(dice.next());
    Filter wash, sizzle;
    wash.tune(4200, 0.6f);
    sizzle.tune(7200, 0.7f);
    float a = 0, b = 1;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float x = grain.white();
        wash.step(x);
        sizzle.step(x);
        a += ((i < 1200 ? 1.0f : 0.0f) - a) * (i < 1200 ? 0.004f : 0.0000165f);
        b *= 0.99990f;
        out[i] = out[i] * std::min(static_cast<float>(i) / 500, 1.0f) + wash.band * a * 0.55f + sizzle.high * b * 0.35f * force;
    }
    resonance::fadeEnds(out, 0.001f, 1.0f);
    return out;
}

Samples rolled(float seconds, std::uint32_t seed) {
    Dice dice(seed);
    Samples out(static_cast<std::size_t>((seconds + 1.6f) * kRate), 0.0f);
    std::array<Bank, 3> plate;
    for (std::size_t p = 0; p < plate.size(); ++p)
        for (std::size_t m = 0; m < Bank::kModes; ++m) {
            const float u = (static_cast<float>(p * Bank::kModes + m) + dice.unit()) / 24;
            plate[p].tune(m, 420 * std::pow(20.0f, u), 30 + 40 * dice.unit(), 0.9f * (1.1f - 0.6f * u));
        }
    Grain grain(dice.next());
    Filter open, thin;
    thin.tune(6500, 0.7f);
    float beat = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) * kStep, u = std::min(t / seconds, 1.0f), fall = t > seconds ? std::exp(-(t - seconds) / 0.28f) : 1.0f, env = (0.06f + 0.94f * u * u * u) * std::min(t / 0.4f, 1.0f) * fall;
        if (i % 32 == 0) {
            open.tune(900 + 9500 * u * u, 0.6f);
            beat += (13 + 5 * u) * 32 * kStep;
        }
        const float x = grain.white() * (0.75f + 0.25f * wave(beat));
        open.step(x);
        thin.step(x);
        out[i] = ((plate[0].step(open.low) + plate[1].step(open.low) + plate[2].step(open.low)) * 0.8f + thin.high * 0.22f * u * u) * env;
    }
    resonance::fadeEnds(out, 0.01f, 0.3f);
    return out;
}

struct Blow {
    Frames start = 0;
    float gain = 1;
    float fade = 1, fall = 0;
    std::size_t next = 0;
    Samples samples;
};

struct Balance {
    const char *name;
    Seat seat;
    float trim;
};

constexpr std::array<Balance, kTracks> kBalance{{
    {"First violins, front desks", {-7, 0.3f, -5, 0.400f, 7}, 0.0920f},
    {"First violins, middle desks", {-10, 0.4f, -3, 0.514f, 7}, 0.0910f},
    {"First violins, back desks", {-12, 0.6f, -7, 0.412f, 7}, 0.1310f},
    {"Second violins, front desks", {7, 0.3f, -5, 0.316f, 7}, 0.1010f},
    {"Second violins, back desks", {11, 0.5f, -6, 0.370f, 7}, 0.1290f},
    {"Violas, front desks", {6, 0.2f, -5, 0.413f, 7}, 0.0847f},
    {"Violas, back desks", {11, 0.3f, -4, 0.420f, 7}, 0.1180f},
    {"Cellos, front desks", {-6, 0, -5, 0.513f, 7}, 0.1040f},
    {"Cellos, back desks", {-10, 0, -4, 0.466f, 7}, 0.1560f},
    {"Basses, front desks", {-12, 0, -10, 0.746f, 7}, 0.2060f},
    {"Basses, back desks", {12, 0, -10, 0.735f, 7}, 0.2200f},
    {"First horn", {-14, 2, -3, 0.428f, 7}, 0.1055f},
    {"Second horn", {-14, 2, -7, 0.476f, 7}, 0.1028f},
    {"Third horn", {14, 2, -7, 0.546f, 7}, 0.1097f},
    {"Fourth horn", {14, 2, -3, 0.569f, 7}, 0.1131f},
    {"First trumpet", {-9, 3, -8, 0.374f, 7}, 0.1333f},
    {"Second trumpet", {9, 3, -8, 0.340f, 7}, 0.1627f},
    {"Third trumpet", {3, 3, -13, 0.413f, 7}, 0.2280f},
    {"First trombone", {-12, 2, -6, 0.576f, 7}, 0.0943f},
    {"Second trombone", {12, 2, -6, 0.570f, 7}, 0.1159f},
    {"Bass trombone", {13, 1.5f, -8, 0.694f, 7}, 0.1490f},
    {"Tuba", {-13, 1, -8, 0.591f, 7}, 0.2133f},
    {"Flutes", {-6, 1, -6, 0.351f, 7}, 0.0616f},
    {"Oboe and cor anglais", {6, 1, -6, 0.310f, 7}, 0.2009f},
    {"Clarinets", {-8, 1, -6, 0.341f, 7}, 0.1171f},
    {"Bassoons", {8, 1, -6, 0.487f, 7}, 0.1284f},
    {"Sopranos left", {-13, 4, -3, 0.516f, 7}, 0.1320f},
    {"Sopranos right", {13, 4, -3, 0.421f, 7}, 0.1500f},
    {"Altos left", {-13, 4, 4, 0.621f, 7}, 0.1890f},
    {"Altos right", {13, 4, 4, 0.549f, 7}, 0.2050f},
    {"Tenors left", {-12, 4, 7, 0.461f, 7}, 0.2750f},
    {"Tenors right", {12, 4, 7, 0.516f, 7}, 0.2440f},
    {"Bass voices left", {-10, 4, 10, 0.772f, 7}, 0.4030f},
    {"Bass voices right", {10, 4, 10, 0.900f, 7}, 0.3440f},
    {"Far choir", {24, 7, -9, 1.298f, 7}, 0.1560f},
    {"Solo soprano", {-5.0f, 1.2f, -2.6f, 0.603f, 7}, 0.9307f},
    {"Solo violin", {-3, 0.3f, -3.2f, 0.490f, 7}, 0.5433f},
    {"Solo cello", {4.2f, 0.1f, -2.6f, 0.576f, 7}, 0.8590f},
    {"Piano", {-8.5f, 0.2f, -2, 0.827f, 7}, 0.9720f},
    {"Harp", {9.5f, 0.4f, -1.5f, 0.589f, 7}, 0.1970f},
    {"Celesta", {-10, 0.6f, -0.5f, 0.836f, 7}, 0.4080f},
    {"Tubular bells", {-12, 3, -12, 1.068f, 7}, 0.3200f},
    {"Organ left", {-13, 7, -20, 0.540f, 7}, 0.2190f},
    {"Organ right", {13, 7, -20, 0.538f, 7}, 0.2320f},
    {"Organ pedal", {0, 6, -24, 1.552f, 7}, 0.3030f},
    {"Timpani", {0.5f, 1.2f, -14, 2.270f, 7}, 0.1620f},
    {"War drum front left", {-12, 1, -6, 2.073f, 7}, 0.6555f},
    {"War drum front right", {12, 1, -6, 1.652f, 7}, 0.8085f},
    {"War drum rear left", {-12, 1, 7, 2.187f, 7}, 0.5800f},
    {"War drum rear right", {12, 1, 7, 2.273f, 7}, 0.5020f},
    {"Bass drum", {-1.8f, 1, -16, 3.030f, 7}, 0.8141f},
    {"Side drum", {9, 1.5f, -7, 0.619f, 7}, 0.4490f},
    {"Cymbals", {-9, 3, -7, 0.901f, 7}, 0.4450f},
    {"Tamtam", {10, 2, -8, 0.638f, 7}, 1.0400f},
    {"Running strings left", {-13, 0.5f, -2, 1.843f, 7}, 0.1370f},
    {"Running strings centre", {0, 0, -7, 1.265f, 7}, 0.1410f},
    {"Running strings right", {13, 0.5f, -2, 1.578f, 7}, 0.2710f},
    {"The deep", {0, -1, -9, 1.248f, 7}, 0.0970f},
    {"Great brass", {0, 2, -15, 1.395f, 7}, 0.8620f},
    {"The rising", {0, 6, -12, 0.682f, 7}, 0.9750f},
}};

class Desk {
public:
    Desk(std::shared_ptr<const Sheet> sheet, Track track) : sheet_(std::move(sheet)), beats_(1.0 / (sheet_->beat() * kRate)), track_(track), seed_(static_cast<std::uint32_t>(track) * 9973u + 71u) {
        if (const float edge = sheet_->softens(track); edge > 0) soft_ = 1 - std::exp(-2 * 3.14159265f * edge / kRate);
        const int lanes = lanesOf(track);
        for (int k = 0; k < lanes; ++k) parts_.emplace_back(*sheet_, track, k);
        const auto bows = [&](int count, const BowStyle &style, const Body &body) {
            for (int k = 0; k < count; ++k) bows_.push_back({0, Bow(style, body, fresh())});
        };
        const auto mass = [&](const MassStyle &style) { masses_.push_back({0, Mass(style, fresh())}); };
        const auto voices = [&](int count, const SingerStyle &style) {
            for (int k = 0; k < count; ++k) singers_.push_back({0, Singer(style, fresh())});
        };
        const auto brass = [&](int count, const BrassStyle &style) {
            for (int k = 0; k < count; ++k) blowers_.push_back({0, Blower(style, fresh())});
        };
        const auto winds = [&](std::initializer_list<int> counts, Pipe pipe) {
            std::size_t lane = 0;
            for (int count : counts) {
                for (int k = 0; k < count; ++k) reeds_.push_back({lane, Reed(pipe, fresh())});
                ++lane;
            }
        };
        const BowStyle violins{0.11f, 0.20f, 0.030f, 1000, 5600, 0.20f, 0.08f, 0.10f}, violas{0.13f, 0.22f, 0.030f, 800, 4000, 0.17f, 0.08f, 0.10f}, cellos{0.13f, 0.22f, 0.036f, 600, 3300, 0.17f, 0.07f, 0.10f}, basses{0.15f, 0.26f, 0.040f, 380, 1900, 0.08f, 0.06f, 0.10f};
        const BowStyle leaping{0.004f, 0.040f, 0.004f, 1300, 4600, 0, 0.07f, 0.16f, 0.105f, 0, 0.35f}, leapingLow{0.005f, 0.050f, 0.004f, 700, 2900, 0, 0.06f, 0.16f, 0.130f, 0, 0.35f};
        switch (track) {
        case Track::ViolinsFront:
        case Track::ViolinsMiddle:
        case Track::ViolinsBack:
        case Track::SecondsFront:
        case Track::SecondsBack:
            bows(5, violins, kViolin);
            mass({.family = Family::Violin, .level = kStringMass});
            break;
        case Track::ViolasFront:
        case Track::ViolasBack:
            bows(4, violas, kViola);
            mass({.family = Family::Viola, .level = kStringMass});
            break;
        case Track::CellosFront:
        case Track::CellosBack:
            bows(4, cellos, kCello);
            mass({.family = Family::Cello, .level = kStringMass});
            break;
        case Track::BassesFront:
        case Track::BassesBack:
            bows(3, basses, kContrabass);
            mass({.family = Family::Contrabass, .level = kStringMass});
            break;
        case Track::SoloViolin: bows(1, {0.08f, 0.17f, 0.040f, 1000, 4600, 0.30f, 0, 0.11f, 0, 0.30f}, kViolin); break;
        case Track::SoloCello: bows(1, {0.09f, 0.18f, 0.048f, 700, 3400, 0.30f, 0, 0.11f, 0, 0.30f}, kCello); break;
        case Track::PulseLeft: bows(6, leaping, kViolin); break;
        case Track::PulseCentre: bows(5, leapingLow, kCello); break;
        case Track::PulseRight: bows(6, leaping, kViola); break;
        case Track::Deep: bows(5, {0.7f, 0.9f, 0.12f, 130, 320, 0, 0.06f, 0, 0, 0, 1}, kNoBody); break;
        case Track::HornOne:
        case Track::HornTwo:
        case Track::HornThree:
        case Track::HornFour:
            brass(3, kHorn);
            mass({.family = Family::Horn, .level = 1.8f * kBrassMass, .rise = 0.14f, .quick = 0.05f, .fall = 0.26f});
            break;
        case Track::TrumpetOne:
        case Track::TrumpetTwo: brass(2, kTrumpet); break;
        case Track::TrumpetThree: brass(1, kTrumpet); break;
        case Track::TromboneOne:
        case Track::TromboneTwo:
        case Track::BassTrombone:
            brass(2, kTrombone);
            mass({.family = Family::Trombone, .level = kBrassMass, .rise = 0.12f, .quick = 0.05f, .fall = 0.26f});
            break;
        case Track::Tuba:
            brass(2, kTuba);
            mass({.family = Family::Tuba, .level = 0.6f * kBrassMass, .rise = 0.12f, .quick = 0.05f, .fall = 0.26f});
            break;
        case Track::Flutes: winds({2, 1}, Pipe::Flute); break;
        case Track::Oboe: winds({1}, Pipe::Oboe); break;
        case Track::Clarinets: winds({1, 1}, Pipe::Clarinet); break;
        case Track::Bassoons: winds({1, 1}, Pipe::Bassoon); break;
        case Track::SopranosLeft:
        case Track::SopranosRight:
            voices(8, {Voice::Soprano, 1, 0.25f});
            mass({.family = Family::Soprano, .level = 3 * kChoirMass, .rise = 0.30f, .quick = 0.12f, .fall = 0.36f});
            break;
        case Track::AltosLeft:
        case Track::AltosRight:
            voices(7, {Voice::Alto, 1, 0.24f});
            mass({.family = Family::Alto, .level = 1.4f * kChoirMass, .rise = 0.30f, .quick = 0.12f, .fall = 0.36f});
            break;
        case Track::TenorsLeft:
        case Track::TenorsRight:
            voices(7, {Voice::Tenor, 1, 0.24f});
            mass({.family = Family::Tenor, .level = 1.3f * kChoirMass, .rise = 0.30f, .quick = 0.12f, .fall = 0.36f});
            break;
        case Track::BassVoicesLeft:
        case Track::BassVoicesRight:
            voices(7, {Voice::Bass, 1, 0.20f});
            mass({.family = Family::BassVoice, .level = 0.7f * kChoirMass, .rise = 0.30f, .quick = 0.12f, .fall = 0.36f});
            break;
        case Track::FarChoir:
            voices(6, {Voice::Soprano, 1.13f, 0.07f, 0.06f, 0.10f});
            mass({.family = Family::Distant, .level = 1, .rise = 0.60f, .quick = 0.30f, .fall = 0.80f});
            break;
        case Track::SoloVoice: voices(1, {Voice::Soprano, 1, 0.40f, 0, 0.07f, true}); break;
        case Track::OrganLeft:
        case Track::OrganRight:
        case Track::OrganPedal:
            for (int k = 0; k < lanes; ++k) pipes_.push_back({static_cast<std::size_t>(k), Pipes(track == Track::OrganPedal, fresh())});
            break;
        default: break;
        }
    }

    void render(Frames song, bool resting, float *out) {
        std::fill(out, out + kChunk, 0.0f);
        if (song != expected_ || (resting && !resting_)) {
            release();
            for (auto &[lane, player] : masses_) player.forget();
        }
        const bool jumped = song != expected_ || (!resting && resting_);
        expected_ = resting ? song : song + kChunk;
        resting_ = resting;
        const double seconds = static_cast<double>(song) / kRate;
        const Moment moment{static_cast<double>(song) * beats_, sheet_->forceAt(seconds), resting || song < 0 || song >= static_cast<Frames>(sheet_->length() * kRate)};
        for (auto &[lane, player] : masses_) player.render(parts_[lane], moment, out);
        for (auto &[lane, player] : bows_) player.render(parts_[lane], moment, out);
        for (auto &[lane, player] : singers_) player.render(parts_[lane], moment, out);
        for (auto &[lane, player] : blowers_) player.render(parts_[lane], moment, out);
        for (auto &[lane, player] : pipes_) player.render(parts_[lane], moment, out);
        for (auto &[lane, player] : reeds_) player.render(parts_[lane], moment, out);
        if (struck(track_)) {
            if (jumped) {
                cursor_ = song - 1;
                last_ = -1;
            }
            if (!moment.resting) while (prepare(song + kChunk)) {}
            strike(song, out);
        }
        const float trim = kBalance[static_cast<std::size_t>(track_)].trim;
        for (int i = 0; i < kChunk; ++i) out[i] *= trim;
        if (soft_ > 0)
            for (int i = 0; i < kChunk; ++i) {
                first_ += soft_ * (out[i] - first_);
                second_ += soft_ * (first_ - second_);
                out[i] = second_;
            }
    }

    bool prepareAhead(Frames song) {
        if (resting_ || song != expected_) return false;
        const double from = static_cast<double>(song) * beats_, until = from + 3 * kRate * beats_;
        for (auto &[lane, player] : masses_)
            if (player.foresee(parts_[lane], from, until)) return true;
        return struck(track_) && prepare(song + kRate);
    }

private:
    float soft_ = 0, first_ = 0, second_ = 0;

    std::uint32_t fresh() {
        seed_ = seed_ * 1664525u + 1013904223u;
        return seed_ ^ (seed_ >> 15);
    }

    void release() {
        for (Blow &b : blows_) b.fall = 1.0f / (0.2f * kRate);
        std::erase_if(blows_, [&](const Blow &b) { return b.next == 0; });
    }

    bool prepare(Frames until) {
        for (;;) {
            if (until - 1 <= cursor_) return false;
            const double beats = static_cast<double>(cursor_ + 1) * beats_;
            const Timed *due = nullptr;
            Frames at = until;
            for (const Timed &e : parts_[0].events(beats)) {
                const Frames start = static_cast<Frames>(std::llround(e.start / beats_));
                if (start < cursor_ + 1 || (start == cursor_ + 1 && e.id <= last_)) continue;
                due = &e;
                at = start;
                break;
            }
            const Frames edge = static_cast<Frames>((std::floor(beats / kSectionBeats) + 1) * kSectionBeats / beats_);
            if (!due || at >= until) {
                if (due || until <= edge) return false;
                cursor_ = edge;
                continue;
            }
            const Timed e = *due;
            cursor_ = at - 1;
            last_ = e.id;
            blows_.push_back(blow(e, at));
            return true;
        }
    }

    Blow blow(const Timed &e, Frames at) {
        Blow b;
        b.start = at;
        const float force = sheet_->forceAt(static_cast<double>(at) / kRate), hard = std::clamp(e.level * (0.45f + 0.55f * force), 0.05f, 1.0f);
        const std::uint32_t seed = fresh();
        const int pitch = static_cast<int>(std::lround(e.pitch));
        const float seconds = static_cast<float>((e.end - e.start) * sheet_->beat());
        b.gain = e.level * airOf(force).level;
        switch (track_) {
        case Track::Piano: b.samples = hammered(e.pitch, hard, seed); break;
        case Track::Harp: b.samples = plucked(e.pitch, hard, seed); break;
        case Track::Timpani: b.samples = kettled(e.pitch, hard, seed); break;
        case Track::Celesta: b.samples = tined(e.pitch, hard, seed); break;
        case Track::TubularBells: b.samples = tubed(e.pitch, hard, seed); break;
        default:
            switch (e.stroke) {
            case Stroke::Taiko: b.samples = resonance::taiko(e.pitch, hard, seed); break;
            case Stroke::Colossus: b.samples = resonance::colossus(seed); break;
            case Stroke::BassDrum: b.samples = boomed(hard, seed); break;
            case Stroke::Snare: b.samples = resonance::snare(seed); break;
            case Stroke::Shime: b.samples = resonance::shime(seed); break;
            case Stroke::Roll: b.samples = rolled(seconds, seed); break;
            case Stroke::Crash: b.samples = crashed(hard, seed); break;
            case Stroke::Tamtam: b.samples = resonance::tamtam(7, seed); break;
            case Stroke::Rise: b.samples = resonance::rise(seconds, seed); break;
            case Stroke::Braam: b.samples = resonance::braam(pitch, seconds, seed); break;
            default: break;
            }
        }
        return b;
    }

    void strike(Frames song, float *out) {
        for (Blow &b : blows_) {
            Frames i = 0;
            if (b.next == 0 && b.fall == 0) {
                if (b.start >= song + kChunk) continue;
                i = std::max<Frames>(b.start - song, 0);
            }
            for (; i < kChunk && b.next < b.samples.size(); ++i) {
                if (b.fall > 0 && (b.fade -= b.fall) <= 0) {
                    b.next = b.samples.size();
                    break;
                }
                out[i] += b.samples[b.next++] * b.gain * b.fade;
            }
        }
        std::erase_if(blows_, [](const Blow &b) { return b.next >= b.samples.size(); });
    }

    std::shared_ptr<const Sheet> sheet_;
    double beats_;
    Track track_;
    std::uint32_t seed_;
    std::vector<Part> parts_;
    std::vector<std::pair<std::size_t, Mass>> masses_;
    std::vector<std::pair<std::size_t, Bow>> bows_;
    std::vector<std::pair<std::size_t, Singer>> singers_;
    std::vector<std::pair<std::size_t, Blower>> blowers_;
    std::vector<std::pair<std::size_t, Pipes>> pipes_;
    std::vector<std::pair<std::size_t, Reed>> reeds_;
    std::vector<Blow> blows_;
    Frames cursor_ = -1, expected_ = 0;
    std::int64_t last_ = -1;
    bool resting_ = false;
};

struct Turn {
    Frames chunk = 0;
    Frames song = 0;
    bool resting = false;

    Frames at(Frames frame) const { return resting ? song : song + frame - chunk * kChunk; }
};

std::int64_t ticks() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

struct Lane {
    Lane(const std::shared_ptr<const Sheet> &sheet, Track track) : desk(sheet, track), ring(static_cast<std::size_t>(kRing), 0.0f) {}

    Desk desk;
    std::vector<float> ring;
    std::atomic<Frames> wrote{0}, read{0}, renewed{kKept};
    std::atomic<bool> busy{false};
};

}

struct Orchestra::State {
    std::vector<std::unique_ptr<Lane>> lanes;
    mutable std::mutex planning;
    std::vector<Turn> plan{Turn{}};
    Frames claimed = 0;
    std::atomic<std::int64_t> followed{0}, working{0}, begun{0};
    std::atomic<int> late{0};
    std::atomic<bool> dismissed{false};
    int workers = 0;

    explicit State(const std::shared_ptr<const Sheet> &sheet) {
        for (int k = 0; k < kTracks; ++k) lanes.push_back(std::make_unique<Lane>(sheet, static_cast<Track>(k)));
    }

    Turn turnAt(Frames chunk) const {
        Turn out = plan.front();
        for (const Turn &t : plan)
            if (t.chunk <= chunk) out = t;
        return out;
    }

    bool started() const { return lanes[0]->read.load(std::memory_order_relaxed) > 0; }

    void add(Frames song, bool resting, bool relative) {
        Turn t;
        t.chunk = std::min(claimed, (lanes[0]->read.load(std::memory_order_relaxed) + kReply) / kChunk + 1);
        t.resting = resting;
        t.song = relative ? song + t.chunk * kChunk - lanes[0]->read.load(std::memory_order_relaxed) : song;
        std::erase_if(plan, [&](const Turn &old) { return old.chunk >= t.chunk; });
        plan.push_back(t);
        claimed = t.chunk;
        for (auto &lane : lanes) lane->renewed.store(t.chunk * kChunk, std::memory_order_release);
        Frames oldest = claimed;
        for (const auto &lane : lanes) oldest = std::min(oldest, std::min(lane->wrote.load(), lane->read.load()) / kChunk);
        while (plan.size() > 1 && plan[1].chunk <= oldest) plan.erase(plan.begin());
    }

    bool produce(Lane &lane) {
        Frames wrote = lane.wrote.load(std::memory_order_relaxed);
        const Frames read = lane.read.load(std::memory_order_acquire);
        if (wrote < read) {
            const Frames from = (read + 4 * kChunk) / kChunk * kChunk;
            for (Frames i = std::max(wrote, read); i < from; ++i) lane.ring[static_cast<std::size_t>(i % kRing)] = 0;
            wrote = from;
        }
        const Frames renewed = lane.renewed.exchange(kKept, std::memory_order_acq_rel);
        const bool again = renewed < wrote;
        if (again) wrote = std::max(renewed, (read + 4 * kChunk) / kChunk * kChunk);
        const Frames chunk = wrote / kChunk;
        Turn turn;
        {
            std::lock_guard lock(planning);
            turn = turnAt(chunk);
            claimed = std::max(claimed, chunk + 1);
        }
        std::array<float, kChunk> made;
        lane.desk.render(turn.at(wrote), turn.resting, made.data());
        for (int i = 0; i < kChunk; ++i) {
            float &kept = lane.ring[static_cast<std::size_t>((wrote + i) % kRing)];
            const float fresh = again ? static_cast<float>(i + 1) / kChunk : 1.0f;
            kept += (made[static_cast<std::size_t>(i)] - kept) * fresh;
        }
        lane.wrote.store(wrote + kChunk, std::memory_order_release);
        return true;
    }

    bool work() {
        Lane *neediest = nullptr;
        Frames least = kAhead;
        for (auto &lane : lanes) {
            const Frames fill = std::min(lane->wrote.load(std::memory_order_relaxed), lane->renewed.load(std::memory_order_relaxed)) - lane->read.load(std::memory_order_relaxed);
            if (fill < least && !lane->busy.load(std::memory_order_relaxed)) {
                least = fill;
                neediest = lane.get();
            }
        }
        if (neediest) {
            if (neediest->busy.exchange(true, std::memory_order_acquire)) return true;
            produce(*neediest);
            neediest->busy.store(false, std::memory_order_release);
            return true;
        }
        for (auto &lane : lanes) {
            if (lane->busy.exchange(true, std::memory_order_acquire)) continue;
            Turn turn;
            const Frames wrote = lane->wrote.load(std::memory_order_relaxed);
            {
                std::lock_guard lock(planning);
                turn = turnAt(wrote / kChunk);
            }
            const bool did = !turn.resting && lane->desk.prepareAhead(turn.at(wrote));
            lane->busy.store(false, std::memory_order_release);
            if (did) return true;
        }
        return false;
    }

    void watch() {
        const std::int64_t last = followed.load(std::memory_order_relaxed);
        if (last == 0 || ticks() - last < 600'000'000) return;
        std::lock_guard lock(planning);
        if (!plan.back().resting && started()) add(plan.back().at(lanes[0]->read.load()), true, false);
    }
};

namespace {

class Player final : public nvmen::audio::Generator {
public:
    Player(std::shared_ptr<Orchestra::State> state, std::size_t track) : state_(std::move(state)), lane_(*state_->lanes[track]) {}

    void render(float *mono, int frames, int sampleRate) override {
        const Frames read = lane_.read.load(std::memory_order_relaxed), wrote = lane_.wrote.load(std::memory_order_acquire);
        if (sampleRate == kRate) {
            const Frames have = std::clamp<Frames>(wrote - read, 0, frames);
            for (Frames i = 0; i < have; ++i) mono[i] = lane_.ring[static_cast<std::size_t>((read + i) % kRing)];
            for (Frames i = have; i < frames; ++i) mono[i] = 0;
            if (have < frames) state_->late.fetch_add(1, std::memory_order_relaxed);
            lane_.read.store(read + frames, std::memory_order_release);
            return;
        }
        const double step = static_cast<double>(kRate) / sampleRate;
        bool short_ = false;
        for (int i = 0; i < frames; ++i) {
            const Frames whole = read + static_cast<Frames>(part_);
            const float f = static_cast<float>(part_ - std::floor(part_));
            if (whole + 1 < wrote) {
                const float a = lane_.ring[static_cast<std::size_t>(whole % kRing)], b = lane_.ring[static_cast<std::size_t>((whole + 1) % kRing)];
                mono[i] = a + (b - a) * f;
            } else {
                mono[i] = 0;
                short_ = true;
            }
            part_ += step;
        }
        const double whole = std::floor(part_);
        part_ -= whole;
        if (short_) state_->late.fetch_add(1, std::memory_order_relaxed);
        lane_.read.store(read + static_cast<Frames>(whole), std::memory_order_release);
    }

private:
    std::shared_ptr<Orchestra::State> state_;
    Lane &lane_;
    double part_ = 0;
};

}

Orchestra::Orchestra(std::shared_ptr<const Sheet> sheet, int workers, double startSeconds) : state_(std::make_shared<State>(sheet)), life_(state_.get(), [state = state_](void *) { state->dismissed = true; }) {
    state_->plan.front().song = static_cast<Frames>(std::llround(startSeconds * kRate));
    state_->workers = std::clamp(workers, 0, 8);
    state_->begun = ticks();
    for (int k = 0; k < state_->workers; ++k)
        std::thread([state = state_, k] {
#if defined(__APPLE__)
            pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
            fesetenv(FE_DFL_DISABLE_DENORMS_ENV);
#endif
            while (!state->dismissed.load(std::memory_order_relaxed)) {
                const std::int64_t from = ticks();
                const bool did = state->work();
                if (did) state->working.fetch_add(ticks() - from, std::memory_order_relaxed);
                if (k == 0) state->watch();
                if (!did) std::this_thread::sleep_for(std::chrono::milliseconds(3));
            }
        }).detach();
}

int Orchestra::tracks() const { return kTracks; }

std::shared_ptr<nvmen::audio::Generator> Orchestra::player(int track) const {
    if (track < 0 || track >= kTracks) return nullptr;
    return std::make_shared<Player>(state_, static_cast<std::size_t>(track));
}

Seat Orchestra::seatOf(int track) const { return kBalance[static_cast<std::size_t>(std::clamp(track, 0, kTracks - 1))].seat; }
bool Orchestra::wanders(int track) {
    switch (static_cast<Track>(track)) {
    case Track::Celesta:
    case Track::SoloVoice:
    case Track::SoloViolin:
    case Track::FarChoir:
    case Track::Rise: return true;
    default: return false;
    }
}

Seat Orchestra::seatAt(int track, double seconds) const {
    Seat out = seatOf(track);
    const float t = static_cast<float>(std::fmod(seconds, 3600.0));
    const auto circle = [&](float period, float phase, float radius, float height) {
        const float a = 2 * 3.14159265f * (t / period + phase);
        out.x = radius * std::sin(a);
        out.y = height;
        out.z = -radius * std::cos(a);
    };
    switch (static_cast<Track>(track)) {
    case Track::Celesta: circle(32, 0.25f, 8, 1.5f); break;
    case Track::SoloVoice:
        out.x = 5.5f * std::sin(2 * 3.14159265f * t / 38);
        out.z = -3.6f - 0.8f * std::cos(2 * 3.14159265f * t / 19);
        break;
    case Track::SoloViolin:
        out.x = -5.5f * std::sin(2 * 3.14159265f * t / 38);
        out.z = -3.2f;
        break;
    case Track::FarChoir: circle(76, 0, 13, 7); break;
    case Track::Rise: circle(19, 0.5f, 11, 4); break;
    default: break;
    }
    return out;
}

const char *Orchestra::nameOf(int track) const { return kBalance[static_cast<std::size_t>(std::clamp(track, 0, kTracks - 1))].name; }

bool Orchestra::ready() const {
    for (const auto &lane : state_->lanes)
        if (lane->wrote.load() - lane->read.load() < kAhead - 2 * kChunk) return false;
    return true;
}

void Orchestra::follow(double songSeconds, bool playing) {
    State &s = *state_;
    s.followed.store(ticks(), std::memory_order_relaxed);
    std::lock_guard lock(s.planning);
    const Turn &last = s.plan.back();
    const Frames read = s.lanes[0]->read.load(std::memory_order_relaxed), goal = static_cast<Frames>(std::llround(songSeconds * kRate));
    if (!playing) {
        if (!last.resting && s.started()) s.add(goal, true, false);
        return;
    }
    if (last.resting || std::llabs(last.at(read) - goal) > static_cast<Frames>(0.12 * kRate)) s.add(goal, false, true);
}

double Orchestra::position() const {
    std::lock_guard lock(state_->planning);
    const Frames read = state_->lanes[0]->read.load(std::memory_order_relaxed);
    return static_cast<double>(state_->turnAt(read / kChunk).at(read)) / kRate;
}

float Orchestra::loadOf() const {
    const std::int64_t whole = (ticks() - state_->begun.exchange(ticks())) * std::max(state_->workers, 1), used = state_->working.exchange(0);
    return whole > 0 ? static_cast<float>(static_cast<double>(used) / static_cast<double>(whole)) : 0.0f;
}

int Orchestra::late() const { return state_->late.load(std::memory_order_relaxed); }

void Orchestra::jump(double songSeconds) {
    std::lock_guard lock(state_->planning);
    state_->add(static_cast<Frames>(std::llround(songSeconds * kRate)), false, false);
}

void Orchestra::perform(int track, float *mono, int frames) {
    if (track < 0 || track >= kTracks) return;
    Lane &lane = *state_->lanes[static_cast<std::size_t>(track)];
    Player player(state_, static_cast<std::size_t>(track));
    for (int done = 0; done < frames;) {
        const int count = std::min(frames - done, kChunk);
        while (lane.wrote.load() - lane.read.load() < count) state_->produce(lane);
        player.render(mono + done, count, kRate);
        done += count;
    }
}

}
