#include "ensemble.hpp"

#include "../resonance/instruments.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <deque>
#include <mutex>
#include <numbers>
#include <tuple>

namespace starfarer {

namespace {

constexpr std::size_t kFrames = Colour::kFrames;
constexpr float kRate = static_cast<float>(resonance::kRate);
constexpr float kBin = kRate / static_cast<float>(kFrames);
constexpr float kHighest = 15000;

struct Peak {
    float hertz, width, decibels;
};

struct Nature {
    std::array<float, Colour::kLayers> open;
    float steep;
    float slope;
    float cents;
    float air;
    float airFrom;
    std::array<Peak, 6> body;
};

constexpr std::array<Nature, 14> kNatures{{
    {{1300, 2500, 5200}, 1.6f, 0.92f, 35, 0.032f, 2500, {{{285, 0.20f, 5}, {470, 0.16f, 6}, {560, 0.16f, 5}, {1000, 0.45f, 2}, {2500, 0.42f, 7}, {1550, 0.20f, -4}}}},
    {{1000, 1900, 4000}, 1.6f, 0.95f, 34, 0.029f, 2000, {{{225, 0.20f, 6}, {370, 0.18f, 5}, {620, 0.30f, 3}, {1150, 0.40f, 4}, {2200, 0.45f, 3}, {1600, 0.20f, -4}}}},
    {{720, 1500, 3300}, 1.6f, 0.98f, 31, 0.026f, 1500, {{{110, 0.25f, 5}, {190, 0.20f, 6}, {300, 0.25f, 4}, {620, 0.40f, 3}, {1500, 0.50f, 4}, {950, 0.18f, -3}}}},
    {{360, 760, 1700}, 1.7f, 1.00f, 24, 0.019f, 900, {{{62, 0.25f, 5}, {105, 0.22f, 6}, {180, 0.25f, 4}, {400, 0.40f, 2}, {800, 0.50f, 2}, {1500, 0.40f, -3}}}},
    {{420, 900, 2300}, 2.6f, 0.45f, 14, 0.010f, 900, {{{340, 0.45f, 5}, {720, 0.40f, 2}, {1250, 0.35f, 2}, {2300, 0.35f, 0}, {180, 0.30f, 1}, {3500, 0.30f, -4}}}},
    {{1300, 2600, 5600}, 2.4f, 0.35f, 14, 0.010f, 2000, {{{1200, 0.50f, 5}, {2300, 0.40f, 3}, {3500, 0.30f, 1}, {600, 0.40f, 1}, {5000, 0.30f, -3}, {8000, 0.40f, -6}}}},
    {{520, 1200, 3300}, 2.4f, 0.40f, 14, 0.010f, 1200, {{{500, 0.50f, 5}, {1100, 0.40f, 3}, {1900, 0.35f, 2}, {250, 0.40f, 2}, {3200, 0.30f, -2}, {6000, 0.40f, -6}}}},
    {{240, 520, 1300}, 2.5f, 0.45f, 12, 0.010f, 600, {{{120, 0.40f, 4}, {230, 0.40f, 5}, {430, 0.40f, 3}, {850, 0.40f, 1}, {1500, 0.30f, -3}, {3000, 0.40f, -6}}}},
    {{1500, 2400, 3600}, 1.2f, 1.00f, 40, 0.048f, 2800, {}},
    {{1300, 2200, 3300}, 1.2f, 1.00f, 40, 0.045f, 2600, {}},
    {{1100, 1900, 3200}, 1.2f, 0.95f, 36, 0.036f, 2300, {}},
    {{900, 1700, 2900}, 1.2f, 0.95f, 34, 0.033f, 2000, {}},
    {{1100, 1700, 2400}, 1.3f, 1.05f, 49, 0.072f, 2400, {}},
    {{120, 210, 380}, 1.8f, 1.10f, 10, 0, 1000, {}},
}};

float bodyAt(const Nature &nature, float hertz) {
    float sum = 0;
    for (const Peak &p : nature.body) {
        if (p.hertz <= 0) continue;
        const float x = std::log2(hertz / p.hertz) / p.width;
        sum += p.decibels * std::exp(-0.5f * x * x);
    }
    return std::pow(10.0f, sum / 20);
}

float mouthAt(const resonance::Formants &mouth, float hertz, float tract) {
    float sum = 0.004f;
    for (std::size_t k = 0; k < mouth.hertz.size(); ++k) {
        const float centre = mouth.hertz[k] * tract, wide = mouth.width[k] * 1.8f + 0.04f * centre, x = (hertz - centre) / wide;
        sum += std::pow(10.0f, 0.75f * mouth.level[k] / 20) / std::sqrt(1 + x * x * (1 + 0.15f * x * x));
    }
    return sum;
}

std::uint32_t scattered(std::uint32_t x) {
    x = (x ^ (x >> 16)) * 0x45d9f3bu;
    x = (x ^ (x >> 16)) * 0x45d9f3bu;
    return x ^ (x >> 16);
}

using Waves = std::vector<std::complex<float>>;

void inverse(Waves &x) {
    static const Waves turns = [] {
        Waves out(kFrames / 2);
        for (std::size_t k = 0; k < out.size(); ++k) {
            const double a = 2 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(kFrames);
            out[k] = {static_cast<float>(std::cos(a)), static_cast<float>(std::sin(a))};
        }
        return out;
    }();
    for (std::size_t i = 1, j = 0; i < kFrames; ++i) {
        std::size_t bit = kFrames >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (std::size_t span = 1; span < kFrames; span <<= 1) {
        const std::size_t stride = kFrames / 2 / span;
        for (std::size_t from = 0; from < kFrames; from += 2 * span)
            for (std::size_t k = 0; k < span; ++k) {
                const std::complex<float> w = turns[k * stride], b = x[from + span + k];
                const std::complex<float> turned{b.real() * w.real() - b.imag() * w.imag(), b.real() * w.imag() + b.imag() * w.real()};
                x[from + span + k] = x[from + k] - turned;
                x[from + k] += turned;
            }
    }
}

}

Colour::Colour(Family family, int pitch, int vowel) : pitch_(static_cast<float>(pitch)) {
    const Nature &nature = kNatures[static_cast<std::size_t>(family)];
    const float hertz = 440.0f * std::exp2((pitch_ - 69) / 12);
    const bool sung = family >= Family::Soprano && family <= Family::Distant;
    const auto voice = family == Family::Distant ? resonance::Voice::Soprano : static_cast<resonance::Voice>(std::clamp(static_cast<int>(family) - static_cast<int>(Family::Soprano), 0, 3));
    const resonance::Formants *mouth = sung ? &resonance::formants(voice, static_cast<resonance::Vowel>(std::clamp(vowel, 0, 2))) : nullptr;
    const auto shapeAt = [&](float at) { return mouth ? mouthAt(*mouth, at, family == Family::Distant ? 1.10f : 1.0f) : bodyAt(nature, at); };
    std::vector<float> phases(kFrames / 2);
    const std::uint32_t seed = scattered(static_cast<std::uint32_t>(family) * 131u + static_cast<std::uint32_t>(pitch) * 7919u + static_cast<std::uint32_t>(vowel) * 104729u);
    for (std::size_t k = 0; k < phases.size(); ++k) phases[k] = static_cast<float>(scattered(static_cast<std::uint32_t>(k) + seed)) * (2 * std::numbers::pi_v<float> / 4294967296.0f);
    std::array<std::vector<float>, kLayers> sounds;
    std::vector<float> power(kFrames / 2);
    Waves waves(kFrames);
    float loudest = 0, even = 0;
    for (std::size_t layer = 0; layer < kLayers; ++layer) {
        std::fill(power.begin(), power.end(), 0.0f);
        const float open = std::max(nature.open[layer], hertz * 1.1f);
        for (int k = 1; static_cast<float>(k) * hertz < kHighest; ++k) {
            const float at = static_cast<float>(k) * hertz, x = at / open;
            const float strength = std::pow(static_cast<float>(k), -nature.slope) / (1 + std::pow(x, 2 * nature.steep)) * shapeAt(at);
            const float wide = std::max(at * (std::exp2(nature.cents / 1200) - 1), 0.45f) / kBin;
            const float centre = at / kBin, reach = 4 * wide, total = strength * strength / (wide * 2.5066f);
            const auto from = static_cast<std::size_t>(std::max(1.0f, centre - reach)), to = std::min(static_cast<std::size_t>(centre + reach) + 1, power.size() - 1);
            for (std::size_t bin = from; bin <= to; ++bin) {
                const float d = (static_cast<float>(bin) - centre) / wide;
                power[bin] += total * std::exp(-0.5f * d * d);
            }
        }
        if (nature.air > 0) {
            const float air = nature.air * (0.6f + 0.5f * static_cast<float>(layer)), each = air * air / (3000 / kBin);
            for (std::size_t bin = static_cast<std::size_t>(300 / kBin); bin < static_cast<std::size_t>(12000 / kBin); ++bin) {
                const float at = static_cast<float>(bin) * kBin, x = std::log2(at / nature.airFrom);
                power[bin] += each * std::exp(-0.5f * x * x / 0.8f);
            }
        }
        std::fill(waves.begin(), waves.end(), std::complex<float>{});
        for (std::size_t bin = 1; bin < power.size(); ++bin) {
            if (power[bin] <= 0) continue;
            const float size = std::sqrt(power[bin]);
            waves[bin] = {size * std::cos(phases[bin]), size * std::sin(phases[bin])};
        }
        inverse(waves);
        sounds[layer].resize(kFrames);
        double sum = 0;
        for (std::size_t i = 0; i < kFrames; ++i) {
            const float y = waves[i].real();
            sounds[layer][i] = y;
            sum += static_cast<double>(y) * y;
            loudest = std::max(loudest, std::fabs(y));
        }
        if (layer == 1) even = static_cast<float>(std::sqrt(sum / static_cast<double>(kFrames)));
    }
    const float whole = 32000 / std::max(loudest, 1e-9f);
    scale_ = 0.2f / std::max(even, 1e-9f) / whole;
    for (std::size_t layer = 0; layer < kLayers; ++layer) {
        layers_[layer].resize(kFrames);
        for (std::size_t i = 0; i < kFrames; ++i) layers_[layer][i] = static_cast<std::int16_t>(std::lround(sounds[layer][i] * whole));
    }
}

std::shared_ptr<const Colour> Colour::of(Family family, float pitch, int vowel) {
    struct Kept {
        std::tuple<Family, int, int> key;
        std::shared_ptr<std::once_flag> made;
        std::shared_ptr<std::shared_ptr<const Colour>> colour;
    };
    constexpr std::size_t kMost = 96;
    static std::mutex lock;
    static std::deque<Kept> kept;
    const int anchor = static_cast<int>(std::lround(pitch / kApart)) * kApart;
    const std::tuple key{family, anchor, family >= Family::Soprano && family <= Family::Distant ? std::clamp(vowel, 0, 2) : 0};
    Kept found;
    {
        std::lock_guard guard(lock);
        const auto at = std::ranges::find(kept, key, &Kept::key);
        if (at != kept.end()) {
            found = *at;
            kept.erase(at);
        } else {
            found = {key, std::make_shared<std::once_flag>(), std::make_shared<std::shared_ptr<const Colour>>()};
        }
        kept.push_front(found);
        if (kept.size() > kMost) kept.pop_back();
    }
    std::call_once(*found.made, [&] { *found.colour = std::make_shared<Colour>(family, anchor, std::get<2>(key)); });
    return *found.colour;
}

}
