#include "orchestra.hpp"

#include "longlight.hpp"

#include "../resonance/instruments.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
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
using resonance::Saw;
using resonance::Voice;
using resonance::Vowel;
using resonance::Wander;
using Frames = std::int64_t;

constexpr int kRate = resonance::kRate;
constexpr float kStep = 1.0f / static_cast<float>(kRate);
constexpr int kChunk = 512;
constexpr int kControl = 16;
constexpr float kControlStep = kStep * kControl;
constexpr Frames kRing = 32768;
constexpr Frames kAhead = 19456;
constexpr double kBeats = 1.0 / (kBeat * kRate);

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
    std::int64_t id = -1;
};

class Part {
public:
    Part(Track track, int lane) : track_(track), lane_(lane) {}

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
        const int section = std::clamp(static_cast<int>(std::floor(beats / kSectionBeats)), 0, kSections - 1);
        if (section == section_) return;
        section_ = section;
        events_.clear();
        hint_ = 0;
        for (int s = std::max(section - 1, 0); s <= std::min(section + 1, kSections - 1); ++s) {
            const double from = static_cast<double>(s) * kSectionBeats;
            std::int64_t k = 0;
            std::vector<Event> page = written(s, track_, lane_);
            std::stable_sort(page.begin(), page.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
            for (const Event &e : page) events_.push_back({from + e.start, from + e.start + e.length, e.pitch, e.level, e.vowel, e.stroke, s * 4096ll + k++});
        }
        for (std::size_t k = 0; k + 1 < events_.size(); ++k)
            if (events_[k].pitch == events_[k + 1].pitch && events_[k].end > events_[k + 1].start - 0.05) events_[k].end = events_[k + 1].start - 0.10;
    }

    Track track_;
    int lane_;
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

struct BowStyle {
    float rise = 0.14f, fall = 0.2f, slide = 0.03f;
    float dark = 800, open = 4200;
    float vibrato = 0.18f, spread = 0.08f, rosin = 0.05f;
    float wander = 0.05f;
};

class Bow {
public:
    Bow(const BowStyle &style, std::uint32_t seed) : style_(style), dice_(seed), saw_(dice_.unit()), drift_(dice_.next(), 2.0f), arm_(dice_.next(), 9.0f) {
        late_ = style.spread > 0.04f ? dice_.range(-0.02f, 0.05f) : 0.0f;
        detune_ = dice_.gauss() * style.spread;
        rate_ = dice_.range(5.1f, 6.3f);
        depth_ = style.vibrato * dice_.range(0.7f, 1.25f);
        phase_ = dice_.unit() * kTurn;
        shake_ = dice_.unit();
        shakeRate_ = dice_.range(10.5f, 13.0f);
        up_ = ease(style.rise);
        down_ = ease(style.fall);
        stop_ = ease(std::min(style.fall, 0.2f));
        slip_ = ease(style.slide);
    }

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            const double beats = moment.beats + (i - late_ * kRate) * kBeats;
            const Timed *e = moment.resting ? nullptr : part.at(beats);
            const float goal = e && beats < e->end ? e->level : 0.0f;
            if (e && e->id != id_) {
                id_ = e->id;
                if (level_ < 0.02f) pitch_ = e->pitch;
                age_ = 0;
            }
            age_ += kControlStep;
            if (e) pitch_ += (e->pitch - pitch_) * slip_;
            const float before = level_;
            level_ += (goal - level_) * (goal > level_ ? up_ : moment.resting ? stop_ : down_);
            if (level_ < 1e-4f && goal == 0.0f) {
                level_ = 0;
                continue;
            }
            const Air air = airOf(moment.force);
            phase_ += kTurn * rate_ * kControlStep;
            if (phase_ > kTurn) phase_ -= kTurn;
            float shake = 1;
            if (e && e->stroke == Stroke::Tremolo) {
                shake_ += shakeRate_ * kControlStep;
                shake_ -= std::floor(shake_);
                shake = 0.35f + 0.9f * std::pow(std::sin(shake_ * 0.5f * kTurn), 2.0f);
            }
            tremble_ += (shake - tremble_) * 0.25f;
            const float next = pitched(pitch_ + detune_ + depth_ * smooth((age_ - 0.12f) / 0.5f) * std::sin(phase_) + style_.wander * drift_.step()) * kStep;
            if (hertz_ <= 0) hertz_ = next;
            string_.tune(style_.dark + style_.open * level_ * (0.35f + 0.65f * air.bright), 0.7f);
            const float slope = (next - hertz_) / kControl, gain = level_ * air.level * tremble_ * (1 + 0.12f * arm_.step());
            const float from = before == 0 ? 0 : gain_, grow = (gain - from) / kControl;
            float g = from;
            for (int k = 0; k < kControl; ++k) {
                hertz_ += slope;
                g += grow;
                string_.step(saw_.step(hertz_ * kRate) + dice_.white() * style_.rosin);
                out[i + k] += string_.low * g;
            }
            hertz_ = next;
            gain_ = gain;
        }
    }

private:
    BowStyle style_;
    Dice dice_;
    Saw saw_;
    Wander drift_, arm_;
    Filter string_;
    float late_, detune_, rate_, depth_, phase_, shake_, shakeRate_, up_, down_, stop_, slip_;
    float tremble_ = 1, pitch_ = 60, level_ = 0, age_ = 0, hertz_ = 0, gain_ = 0;
    std::int64_t id_ = -1;
};

class Singer {
public:
    Singer(Voice voice, bool solo, std::uint32_t seed) : voice_(voice), solo_(solo), dice_(seed), saw_(dice_.unit()), drift_(dice_.next(), 2.3f), swell_(dice_.next(), 0.6f) {
        late_ = solo ? 0.0f : dice_.range(-0.02f, 0.075f);
        detune_ = solo ? 0.0f : dice_.gauss() * 0.075f;
        tract_ = solo ? 1.0f : dice_.range(0.95f, 1.05f);
        rate_ = dice_.range(4.8f, 5.9f);
        widest_ = solo ? 0.42f : dice_.range(0.16f, 0.34f);
        up_ = ease(solo ? 0.10f : dice_.range(0.11f, 0.2f));
        down_ = ease(dice_.range(0.2f, 0.32f));
        slip_ = ease(solo ? 0.06f : 0.045f);
        phase_ = dice_.unit() * kTurn;
        breath_.tune(3000, 0.7f);
    }

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            const double beats = moment.beats + (i - late_ * kRate) * kBeats;
            const Timed *e = moment.resting ? nullptr : part.at(beats);
            const float goal = e && beats < e->end ? e->level : 0.0f;
            if (e && e->id != id_) {
                id_ = e->id;
                vowel_ = e->vowel;
                if (level_ < 0.02f) pitch_ = e->pitch - 0.7f;
                age_ = 0;
            }
            age_ += kControlStep;
            if (e) pitch_ += (e->pitch - pitch_) * slip_;
            const float before = level_;
            level_ += (goal - level_) * (goal > level_ ? up_ : down_);
            if (level_ < 1e-4f && goal == 0.0f) {
                level_ = 0;
                continue;
            }
            const Air air = airOf(moment.force);
            phase_ += kTurn * rate_ * kControlStep;
            if (phase_ > kTurn) phase_ -= kTurn;
            const float sway = std::sin(phase_) * smooth((age_ - 0.25f) / 0.8f);
            const float next = pitched(pitch_ + detune_ + widest_ * sway + 0.06f * drift_.step());
            if (hertz_ <= 0) hertz_ = next;
            if (++turn_ % 3 == 0 || first_) {
                const resonance::Formants &goalShape = resonance::formants(voice_, static_cast<Vowel>(std::clamp(vowel_, 0, 2)));
                const float soft = first_ ? 1.0f : 1.0f - std::exp(-3 * kControlStep / 0.12f);
                for (std::size_t k = 0; k < mouth_.size(); ++k) {
                    centre_[k] += (goalShape.hertz[k] * tract_ - centre_[k]) * soft;
                    width_[k] += (goalShape.width[k] * 1.25f - width_[k]) * soft;
                    gains_[k] += (std::pow(10.0f, goalShape.level[k] * 0.86f / 20) - gains_[k]) * soft;
                    const float place = k == 0 ? std::max(centre_[0], next) : k == 1 ? std::max(centre_[1], next * 1.6f) : centre_[k];
                    mouth_[k].tune(place, place / std::max(width_[k], 0.12f * next));
                }
                throat_.tune(900 + 2700 * level_ * (0.5f + 0.5f * air.bright), 0.6f);
                first_ = false;
            }
            const float slope = (next - hertz_) / kControl, gain = level_ * air.level * (1 + 0.16f * swell_.step()) * (1 + (solo_ ? 0.10f : 0.04f) * sway);
            const float from = before == 0 ? 0 : gain_, grow = (gain - from) / kControl;
            float g = from;
            for (int k = 0; k < kControl; ++k) {
                hertz_ += slope;
                g += grow;
                throat_.step(saw_.step(hertz_));
                breath_.step(dice_.white());
                const float x = throat_.low + breath_.high * 0.05f;
                float y = 0;
                for (std::size_t m = 0; m < mouth_.size(); ++m) {
                    mouth_[m].step(x);
                    y += mouth_[m].peak * gains_[m];
                }
                out[i + k] += y * g;
            }
            hertz_ = next;
            gain_ = gain;
        }
    }

private:
    Voice voice_;
    bool solo_;
    Dice dice_;
    Saw saw_;
    Wander drift_, swell_;
    std::array<Filter, 5> mouth_;
    std::array<float, 5> centre_{}, width_{}, gains_{};
    Filter throat_, breath_;
    float late_, detune_, tract_, rate_, widest_, up_, down_, slip_, phase_;
    float pitch_ = 60, level_ = 0, age_ = 0, hertz_ = 0, gain_ = 0;
    int vowel_ = 2, turn_ = 0;
    bool first_ = true;
    std::int64_t id_ = -1;
};

class Blower {
public:
    Blower(float brightness, std::uint32_t seed) : bright_(brightness), dice_(seed), saw_(dice_.unit()), drift_(dice_.next(), 1.7f), lip_(dice_.next(), 31.0f) {
        late_ = dice_.range(-0.012f, 0.03f);
        detune_ = dice_.gauss() * 0.05f;
        rate_ = dice_.range(4.4f, 5.4f);
        phase_ = dice_.unit() * kTurn;
        up_ = ease(0.034f);
        down_ = ease(0.11f);
        body_.tune(480, 1.1f);
        bell_.tune(1250, 1.4f);
    }

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            const double beats = moment.beats + (i - late_ * kRate) * kBeats;
            const Timed *e = moment.resting ? nullptr : part.at(beats);
            const float goal = e && beats < e->end ? e->level : 0.0f;
            if (e && e->id != id_) {
                id_ = e->id;
                pitch_ = e->pitch;
                age_ = 0;
                bite_ = 1;
                level_ *= 0.6f;
            }
            age_ += kControlStep;
            bite_ *= std::exp(-kControlStep / 0.09f);
            const float before = level_;
            level_ += (goal - level_) * (goal > level_ ? up_ : down_);
            if (level_ < 1e-4f && goal == 0.0f) {
                level_ = 0;
                continue;
            }
            const Air air = airOf(moment.force);
            phase_ += kTurn * rate_ * kControlStep;
            if (phase_ > kTurn) phase_ -= kTurn;
            const float bend = detune_ - 0.4f * std::exp(-age_ / 0.028f) + 0.07f * smooth((age_ - 0.4f) / 0.7f) * std::sin(phase_) + 0.05f * drift_.step() + 0.03f * lip_.step() * (0.3f + bite_);
            const float next = pitched(pitch_ + bend), bright = bright_ * (0.35f + 0.65f * air.bright);
            if (hertz_ <= 0) hertz_ = next;
            bore_.tune((230 + 3300 * bright * std::pow(level_, 1.7f)) * (1 + 0.7f * bite_), 0.75f);
            const float slope = (next - hertz_) / kControl, gain = level_ * air.level, drive = 1.2f + 1.8f * level_ * bright;
            const float from = before == 0 ? 0 : gain_, grow = (gain - from) / kControl;
            float g = from;
            for (int k = 0; k < kControl; ++k) {
                hertz_ += slope;
                g += grow;
                bore_.step(saw_.step(hertz_) + dice_.white() * 0.05f * bite_);
                const float x = std::tanh(bore_.low * drive);
                body_.step(x);
                bell_.step(x);
                out[i + k] += (x * 0.55f + body_.peak * 0.7f + bell_.peak * 0.5f) * g;
            }
            hertz_ = next;
            gain_ = gain;
        }
    }

private:
    float bright_;
    Dice dice_;
    Saw saw_;
    Wander drift_, lip_;
    Filter bore_, body_, bell_;
    float late_, detune_, rate_, phase_, up_, down_;
    float pitch_ = 60, level_ = 0, age_ = 10, bite_ = 0, hertz_ = 0, gain_ = 0;
    std::int64_t id_ = -1;
};

class Pipes {
public:
    explicit Pipes(std::uint32_t seed) : dice_(seed) {}

    void render(Part &part, const Moment &moment, float *out) {
        for (int i = 0; i < kChunk; i += kControl) {
            const double beats = moment.beats + i * kBeats;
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
        const float base = pitched(pitch);
        for (std::size_t k = 0; k < slot.partials.size(); ++k) {
            Partial &p = slot.partials[k];
            const float f = base * ratios[k % 7] * (k < 7 ? 1.0f : 1.0018f) * (1 + 0.0006f * dice_.gauss());
            p.amp = f < 9000 && f > 24 ? amps[k % 7] * (k < 7 ? 0.6f : 0.4f) : 0.0f;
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
    {"Violins", {-6.5f, 0.2f, -4.5f, 0.63f, 7}, 0.087f},
    {"Second violins", {-3.6f, 0.2f, -7.5f, 0.44f, 7}, 0.107f},
    {"Violas", {3.2f, 0.2f, -7.5f, 0.31f, 7}, 0.105f},
    {"Cellos", {6.5f, 0, -4.6f, 0.38f, 7}, 0.113f},
    {"Basses", {9.5f, 0, -6.5f, 0.55f, 7}, 0.158f},
    {"Horns", {-7.5f, 1, -12, 1.22f, 7}, 0.081f},
    {"Trumpets and trombones", {8, 1, -12.5f, 1.10f, 7}, 0.076f},
    {"Sopranos", {-11, 3.4f, 2.5f, 1.53f, 7}, 0.171f},
    {"Altos", {11, 3.4f, 2.5f, 1.14f, 7}, 0.266f},
    {"Tenors and basses", {1.5f, 3.6f, 9, 0.72f, 7}, 0.333f},
    {"Solo soprano", {-1.2f, 0.8f, -4.2f, 0.7f, 7}, 1.0f},
    {"Solo cello", {2.4f, 0.1f, -3.2f, 0.4f, 7}, 0.55f},
    {"Piano", {-8.5f, 0.2f, -2, 0.55f, 7}, 0.6f},
    {"Harp", {9.5f, 0.4f, -1.5f, 0.20f, 7}, 0.448f},
    {"Great drums left", {-6, 1, -15, 1.57f, 7}, 0.316f},
    {"Great drums right", {6, 1, -15, 1.50f, 7}, 0.353f},
    {"Timpani", {0.5f, 1.2f, -14, 2.19f, 7}, 0.139f},
    {"Side drums", {3.8f, 1.2f, -13.5f, 0.83f, 7}, 0.667f},
    {"Bells", {-4, 5, -6, 0.27f, 7}, 0.706f},
    {"Organ left", {-13, 7, -20, 1.35f, 7}, 0.158f},
    {"Organ right", {13, 7, -20, 1.10f, 7}, 0.222f},
    {"Running strings left", {-8.5f, 0, -6.5f, 0.49f, 7}, 0.667f},
    {"Running strings right", {8, 0, -7.5f, 0.48f, 7}, 0.800f},
    {"The deep", {0, -1, -9, 0.39f, 7}, 0.143f},
    {"Gongs and great brass", {0, 2, -17, 1.39f, 7}, 0.634f},
}};

bool struck(Track t) {
    switch (t) {
    case Track::Piano:
    case Track::Harp:
    case Track::DrumsLeft:
    case Track::DrumsRight:
    case Track::Timpani:
    case Track::High:
    case Track::Bells:
    case Track::PulseLeft:
    case Track::PulseRight:
    case Track::Metal: return true;
    default: return false;
    }
}

class Desk {
public:
    explicit Desk(Track track) : track_(track), seed_(static_cast<std::uint32_t>(track) * 9973u + 71u) {
        const int lanes = lanesOf(track);
        for (int k = 0; k < lanes; ++k) parts_.emplace_back(track, k);
        const auto seats = [&](std::initializer_list<int> counts, const auto &make) {
            std::size_t lane = 0;
            for (int count : counts) {
                for (int k = 0; k < count; ++k) make(lane);
                ++lane;
            }
        };
        const auto bows = [&](std::initializer_list<int> counts, const BowStyle &style) {
            seats(counts, [&](std::size_t lane) { bows_.push_back({lane, Bow(style, fresh())}); });
        };
        const auto voices = [&](std::initializer_list<int> counts, std::initializer_list<Voice> kinds) {
            seats(counts, [&](std::size_t lane) { singers_.push_back({lane, Singer(*(kinds.begin() + static_cast<std::ptrdiff_t>(lane)), false, fresh())}); });
        };
        const auto winds = [&](std::initializer_list<int> counts, float bright) {
            seats(counts, [&](std::size_t lane) { blowers_.push_back({lane, Blower(bright, fresh())}); });
        };
        switch (track) {
        case Track::Violins: bows({7, 4}, {0.13f, 0.2f, 0.03f, 1100, 5200, 0.19f, 0.08f, 0.05f, 0.05f}); break;
        case Track::SecondViolins: bows({5, 3}, {0.14f, 0.2f, 0.03f, 950, 4400, 0.17f, 0.08f, 0.05f, 0.05f}); break;
        case Track::Violas: bows({4, 3}, {0.15f, 0.22f, 0.03f, 750, 3400, 0.15f, 0.08f, 0.05f, 0.05f}); break;
        case Track::Cellos: bows({5, 3}, {0.14f, 0.22f, 0.035f, 600, 2800, 0.16f, 0.07f, 0.05f, 0.05f}); break;
        case Track::Basses: bows({4}, {0.16f, 0.26f, 0.04f, 380, 1500, 0.07f, 0.06f, 0.05f, 0.04f}); break;
        case Track::SoloCello: bows({1}, {0.09f, 0.16f, 0.045f, 800, 3600, 0.30f, 0.0f, 0.07f, 0.03f}); break;
        case Track::Deep: bows({6}, {0.7f, 0.9f, 0.12f, 130, 300, 0.0f, 0.06f, 0.0f, 0.05f}); break;
        case Track::Horns: winds({4, 2, 2}, 0.75f); break;
        case Track::Brass: winds({3, 3, 3}, 1.0f); break;
        case Track::Sopranos: voices({6, 4}, {Voice::Soprano, Voice::Soprano}); break;
        case Track::Altos: voices({4, 4}, {Voice::Alto, Voice::Alto}); break;
        case Track::Men: voices({4, 4, 3}, {Voice::Tenor, Voice::Bass, Voice::Bass}); break;
        case Track::SoloVoice: singers_.push_back({0, Singer(Voice::Soprano, true, fresh())}); break;
        case Track::OrganLeft:
        case Track::OrganRight:
            for (int k = 0; k < lanes; ++k) pipes_.push_back({static_cast<std::size_t>(k), Pipes(fresh())});
            break;
        default: break;
        }
        wooden_ = !bows_.empty() && track != Track::Deep;
        const bool low = track == Track::Cellos || track == Track::Basses || track == Track::SoloCello;
        const std::array<float, 4> places = low ? std::array<float, 4>{110, 230, 520, 1600} : std::array<float, 4>{280, 460, 1150, 2900};
        for (std::size_t k = 0; k < wood_.size(); ++k) wood_[k].tune(places[k], 2.0f);
    }

    void render(Frames song, bool resting, float *out) {
        std::fill(out, out + kChunk, 0.0f);
        if (song != expected_ || (resting && !resting_)) release();
        const bool jumped = song != expected_ || (!resting && resting_);
        expected_ = resting ? song : song + kChunk;
        resting_ = resting;
        const double seconds = static_cast<double>(song) / kRate;
        const Moment moment{static_cast<double>(song) * kBeats, forceAt(seconds), resting || song < 0 || song >= static_cast<Frames>(kLengthSeconds * kRate)};
        for (auto &[lane, player] : bows_) player.render(parts_[lane], moment, out);
        for (auto &[lane, player] : singers_) player.render(parts_[lane], moment, out);
        for (auto &[lane, player] : blowers_) player.render(parts_[lane], moment, out);
        for (auto &[lane, player] : pipes_) player.render(parts_[lane], moment, out);
        if (wooden_) {
            constexpr std::array<float, 4> gains{0.5f, 0.5f, 0.4f, 0.45f};
            for (int i = 0; i < kChunk; ++i) {
                const float x = out[i] + 1e-12f;
                float y = x * 0.6f;
                for (std::size_t k = 0; k < wood_.size(); ++k) {
                    wood_[k].step(x);
                    y += wood_[k].peak * gains[k];
                }
                out[i] = y;
            }
        }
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
    }

    bool prepareAhead(Frames song) { return struck(track_) && !resting_ && song == expected_ && prepare(song + kRate); }

private:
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
            const double beats = static_cast<double>(cursor_ + 1) * kBeats;
            const Timed *due = nullptr;
            Frames at = until;
            for (const Timed &e : parts_[0].events(beats)) {
                const Frames start = static_cast<Frames>(std::llround(e.start / kBeats));
                if (start < cursor_ + 1 || (start == cursor_ + 1 && e.id <= last_)) continue;
                due = &e;
                at = start;
                break;
            }
            const Frames edge = static_cast<Frames>((std::floor(beats / kSectionBeats) + 1) * kSectionBeats / kBeats);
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
        const float force = forceAt(static_cast<double>(at) / kRate), hard = std::clamp(e.level * (0.45f + 0.55f * force), 0.05f, 1.0f);
        const std::uint32_t seed = fresh();
        const int pitch = static_cast<int>(std::lround(e.pitch));
        const float seconds = static_cast<float>((e.end - e.start) * kBeat);
        b.gain = e.level * airOf(force).level;
        switch (track_) {
        case Track::Piano: b.samples = hammered(e.pitch, hard, seed); break;
        case Track::Harp: b.samples = plucked(e.pitch, hard, seed); break;
        case Track::Timpani: b.samples = kettled(e.pitch, hard, seed); break;
        case Track::Bells: b.samples = resonance::bell(resonance::hertz(pitch), std::max(seconds * 1.4f, 1.2f), seed); break;
        case Track::PulseLeft:
        case Track::PulseRight: b.samples = resonance::bowed(pitch, seconds, seed); break;
        default:
            switch (e.stroke) {
            case Stroke::Taiko: b.samples = resonance::taiko(e.pitch, hard, seed); break;
            case Stroke::Colossus: b.samples = resonance::colossus(seed); break;
            case Stroke::Snare: b.samples = resonance::snare(seed); break;
            case Stroke::Shime: b.samples = resonance::shime(seed); break;
            case Stroke::Rise: b.samples = resonance::rise(seconds, seed); break;
            case Stroke::Tamtam: b.samples = resonance::tamtam(7, seed); break;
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

    Track track_;
    std::uint32_t seed_;
    std::vector<Part> parts_;
    std::vector<std::pair<std::size_t, Bow>> bows_;
    std::vector<std::pair<std::size_t, Singer>> singers_;
    std::vector<std::pair<std::size_t, Blower>> blowers_;
    std::vector<std::pair<std::size_t, Pipes>> pipes_;
    std::array<Filter, 4> wood_;
    bool wooden_ = false;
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
    explicit Lane(Track track) : desk(track), ring(static_cast<std::size_t>(kRing), 0.0f) {}

    Desk desk;
    std::vector<float> ring;
    std::atomic<Frames> wrote{0}, read{0};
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

    State() {
        for (int k = 0; k < kTracks; ++k) lanes.push_back(std::make_unique<Lane>(static_cast<Track>(k)));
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
        t.chunk = claimed;
        t.resting = resting;
        t.song = relative ? song + claimed * kChunk - lanes[0]->read.load(std::memory_order_relaxed) : song;
        if (plan.back().chunk == t.chunk) plan.back() = t;
        else plan.push_back(t);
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
        const Frames chunk = wrote / kChunk;
        Turn turn;
        {
            std::lock_guard lock(planning);
            turn = turnAt(chunk);
            claimed = std::max(claimed, chunk + 1);
        }
        std::array<float, kChunk> made;
        lane.desk.render(turn.at(wrote), turn.resting, made.data());
        for (int i = 0; i < kChunk; ++i) lane.ring[static_cast<std::size_t>((wrote + i) % kRing)] = made[static_cast<std::size_t>(i)];
        lane.wrote.store(wrote + kChunk, std::memory_order_release);
        return true;
    }

    bool work() {
        Lane *neediest = nullptr;
        Frames least = kAhead;
        for (auto &lane : lanes) {
            const Frames fill = lane->wrote.load(std::memory_order_relaxed) - lane->read.load(std::memory_order_relaxed);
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

Orchestra::Orchestra(int workers, double startSeconds) : state_(std::make_shared<State>()), life_(state_.get(), [state = state_](void *) { state->dismissed = true; }) {
    state_->plan.front().song = static_cast<Frames>(std::llround(startSeconds * kRate));
    state_->workers = std::clamp(workers, 0, 8);
    state_->begun = ticks();
    for (int k = 0; k < state_->workers; ++k)
        std::thread([state = state_, k] {
#if defined(__APPLE__)
            pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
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
