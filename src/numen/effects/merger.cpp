#include "merger.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>
#include <thread>

namespace numen::effects {

namespace {

constexpr std::size_t kLanes = 4;
constexpr std::size_t kLaneMinimum = 4096;

template <typename Work> void lanes(std::size_t count, Work work) {
    std::size_t used = count >= kLaneMinimum * 2 ? kLanes : 1;
    std::size_t share = (count + used - 1) / used;
    std::thread helpers[kLanes];
    for (std::size_t k = 1; k < used; ++k) helpers[k] = std::thread(work, k, std::min(count, k * share), std::min(count, (k + 1) * share));
    work(std::size_t{0}, std::size_t{0}, std::min(count, share));
    for (std::size_t k = 1; k < used; ++k) helpers[k].join();
}

}

Projected project(const Mat4 &viewProjection, Vec3 p) {
    Vec4 clip = viewProjection * Vec4{p.x, p.y, p.z, 1};
    Projected out;
    out.depth = clip.w;
    if (clip.w <= 1e-3f) return out;
    out.ndc = {clip.x / clip.w, clip.y / clip.w};
    out.visible = std::fabs(out.ndc.x) <= 1.05f && std::fabs(out.ndc.y) <= 1.05f;
    return out;
}

Merger::Merger(const Encounter &encounter, int stars) : encounter_(encounter), orbit_(trace(encounter)) {
    auto n = static_cast<std::size_t>(std::max(stars, 0));
    stars_.reserve(n);
    pulls_.reserve(n);
    tones_.reserve(n);
    Cores start = orbit_.at(0);
    for (std::size_t i = 0; i < n; ++i) {
        StarState s = initial(encounter_, static_cast<std::uint32_t>(i));
        stars_.push_back(s);
        pulls_.push_back(acceleration(encounter_, start, s.position));
        tones_.push_back(random(encounter_.seed & 0xFFFFFFu, static_cast<std::uint32_t>(i), 0, 90));
    }
}

void Merger::advanceTo(float t) {
    float h = orbit_.step;
    int target = static_cast<int>(std::floor(std::max(t, 0.0f) / h + 1e-4f));
    if (steps_ >= target) return;
    int from = steps_;
    lanes(stars_.size(), [&](std::size_t, std::size_t begin, std::size_t end) {
        for (int k = from; k < target; ++k) {
            Cores next = orbit_.at(static_cast<float>(k + 1) * h);
            for (std::size_t i = begin; i < end; ++i) {
                StarState &s = stars_[i];
                s.velocity = s.velocity + pulls_[i] * (h * 0.5f);
                s.position = s.position + s.velocity * h;
                pulls_[i] = acceleration(encounter_, next, s.position);
                s.velocity = s.velocity + pulls_[i] * (h * 0.5f);
            }
        }
    });
    steps_ = target;
}

Vec3 Merger::core(int which, float t) const {
    Cores c = orbit_.at(t);
    return which == 0 ? c.first : c.second;
}

float Merger::separation(float t) const { return effects::separation(orbit_, t); }

std::size_t Merger::loose(float reach) const {
    Cores c = orbit_.at(time());
    std::size_t count = 0;
    for (const StarState &s : stars_) {
        float a = length(s.position - c.first) / encounter_.first.diskRadius;
        float b = length(s.position - c.second) / encounter_.second.diskRadius;
        if (std::min(a, b) > reach) ++count;
    }
    return count;
}

std::size_t Merger::splat(render::SpriteBatch &batch, const render::Atlas &atlas, int frame, const Mat4 &viewProjection, float width, float height,
                          const MergerLook &look) const {
    Cores c = orbit_.at(time());
    float w = std::max(width, 1.0f), hgt = std::max(height, 1.0f);
    render::SpriteBatch parts[kLanes];
    std::size_t counts[kLanes] = {};
    lanes(stars_.size(), [&](std::size_t lane, std::size_t begin, std::size_t end) {
        render::SpriteBatch &out = parts[lane];
        out.reserve(end - begin);
        for (std::size_t i = begin; i < end; ++i) {
            const StarState &s = stars_[i];
            Projected p = project(viewProjection, s.position);
            if (!p.visible) continue;
            float raw = look.starPixels * look.reference / p.depth;
            float size = std::clamp(raw, look.minimumPixels, look.maximumPixels);
            float energy = look.brightness * std::min(1.0f, (raw * raw) / (size * size));
            const Body &own = s.galaxy == 0 ? encounter_.first : encounter_.second;
            Vec3 centre = s.galaxy == 0 ? c.first : c.second;
            float inner = std::exp(-length(s.position - centre) / (own.diskScale * 0.45f));
            float tone = tones_[i];
            Vec3 colour = s.gas ? look.youngColour : look.oldColour * (1 - 0.25f * tone) + Vec3{1, 1, 1} * (0.25f * tone);
            colour = colour * (1 - inner) + look.oldColour * inner;
            if (s.galaxy == 1) colour = colour * look.secondTint;
            float flare = burst(encounter_, c, s);
            colour = colour * (1 - flare) + look.burstColour * flare;
            energy *= 1 + look.coreBoost * inner + look.burstBoost * flare;
            float hx = size / w, hy = size / hgt;
            float a = std::min(energy, 1.0f), k = std::max(energy, 1.0f);
            out.rect(atlas, frame, {p.ndc.x - hx, p.ndc.y - hy}, {p.ndc.x + hx, p.ndc.y + hy}, {colour.x * k, colour.y * k, colour.z * k, a});
            ++counts[lane];
        }
    });
    std::size_t drawn = 0;
    for (std::size_t k = 0; k < kLanes; ++k) {
        batch.append(parts[k]);
        drawn += counts[k];
    }
    return drawn;
}

}
