#include "merger.hpp"
#include "jobs.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace numen::effects {

namespace {

constexpr std::size_t kGrain = 2048;
constexpr std::size_t kQuadFloats = static_cast<std::size_t>(render::kSpriteFloats) * render::kSpriteVertices;

template <typename Body> void chunks(std::size_t count, Body &&body) {
    if (count <= kGrain) {
        body(std::size_t{0}, count);
        return;
    }
    JobSystem::engine().parallelFor(0, count, kGrain, body);
}

float *corner(float *out, float x, float y, float u, float v, const float colour[4]) {
    out[0] = x;
    out[1] = y;
    out[2] = u;
    out[3] = v;
    std::memcpy(out + 4, colour, 4 * sizeof(float));
    return out + render::kSpriteFloats;
}

float *box(float *out, const render::AtlasFrame &f, Vec2 low, Vec2 high, procedural::Rgba c) {
    float a = std::clamp(c.a, 0.0f, 1.0f);
    const float colour[4] = {c.r * a, c.g * a, c.b * a, a};
    out = corner(out, low.x, low.y, f.u0, f.v1, colour);
    out = corner(out, high.x, low.y, f.u1, f.v1, colour);
    out = corner(out, high.x, high.y, f.u1, f.v0, colour);
    out = corner(out, low.x, low.y, f.u0, f.v1, colour);
    out = corner(out, high.x, high.y, f.u1, f.v0, colour);
    return corner(out, low.x, high.y, f.u0, f.v0, colour);
}

}

struct Merger::State {
    Encounter encounter;
    Orbit orbit;
    std::vector<StarState> stars;
    std::vector<Vec3> pulls;
    std::vector<float> tones;
    mutable std::vector<std::size_t> counts;
    int steps = 0;
};

Projected project(const Mat4 &viewProjection, Vec3 p) {
    Vec4 clip = viewProjection * Vec4{p.x, p.y, p.z, 1};
    Projected out;
    out.depth = clip.w;
    if (clip.w <= 1e-3f) return out;
    out.ndc = {clip.x / clip.w, clip.y / clip.w};
    out.visible = std::fabs(out.ndc.x) <= 1.05f && std::fabs(out.ndc.y) <= 1.05f;
    return out;
}

Merger::Merger() : state_(std::make_shared<State>()) {}

Merger::Merger(const Encounter &encounter, int stars) : state_(std::make_shared<State>()) {
    State &s = *state_;
    s.encounter = encounter;
    s.orbit = trace(encounter);
    auto n = static_cast<std::size_t>(std::max(stars, 0));
    s.stars.resize(n);
    s.pulls.resize(n);
    s.tones.resize(n);
    Cores start = s.orbit.at(0);
    std::uint32_t seed = encounter.seed & 0xFFFFFFu;
    chunks(n, [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            s.stars[i] = initial(s.encounter, static_cast<std::uint32_t>(i));
            s.pulls[i] = acceleration(s.encounter, start, s.stars[i].position);
            s.tones[i] = random(seed, static_cast<std::uint32_t>(i), 0, 90);
        }
    });
}

float Merger::time() const { return static_cast<float>(state_->steps) * state_->orbit.step; }
int Merger::steps() const { return state_->steps; }
std::size_t Merger::stars() const { return state_->stars.size(); }
Vec3 Merger::star(std::size_t i) const { return state_->stars[i].position; }
int Merger::galaxy(std::size_t i) const { return state_->stars[i].galaxy; }
float Merger::duration() const { return state_->encounter.duration; }
float Merger::period() const { return state_->encounter.period; }

void Merger::advanceTo(float t) {
    State &s = *state_;
    float h = s.orbit.step;
    if (h <= 0) return;
    int target = static_cast<int>(std::floor(std::max(t, 0.0f) / h + 1e-4f));
    if (s.steps >= target) return;
    int from = s.steps;
    chunks(s.stars.size(), [&](std::size_t begin, std::size_t end) {
        for (int k = from; k < target; ++k) {
            Cores next = s.orbit.at(static_cast<float>(k + 1) * h);
            for (std::size_t i = begin; i < end; ++i) {
                StarState &star = s.stars[i];
                star.velocity = star.velocity + s.pulls[i] * (h * 0.5f);
                star.position = star.position + star.velocity * h;
                s.pulls[i] = acceleration(s.encounter, next, star.position);
                star.velocity = star.velocity + s.pulls[i] * (h * 0.5f);
            }
        }
    });
    s.steps = target;
}

Vec3 Merger::core(int which, float t) const {
    Cores c = state_->orbit.at(t);
    return which == 0 ? c.first : c.second;
}

float Merger::separation(float t) const { return effects::separation(state_->orbit, t); }

std::size_t Merger::loose(float reach) const {
    const State &s = *state_;
    Cores c = s.orbit.at(time());
    std::size_t count = 0;
    for (const StarState &star : s.stars) {
        float a = length(star.position - c.first) / s.encounter.first.diskRadius;
        float b = length(star.position - c.second) / s.encounter.second.diskRadius;
        if (std::min(a, b) > reach) ++count;
    }
    return count;
}

std::size_t Merger::splat(render::SpriteBatch &batch, const render::Atlas &atlas, int frame, const Mat4 &viewProjection, float width, float height,
                          const MergerLook &look) const {
    const State &s = *state_;
    std::size_t n = s.stars.size();
    if (n == 0) return 0;
    Cores c = s.orbit.at(time());
    float w = std::max(width, 1.0f), hgt = std::max(height, 1.0f);
    const render::AtlasFrame &f = atlas.frame(frame);
    std::size_t first = batch.quads();
    float *base = batch.extend(n);
    s.counts.assign((n + kGrain - 1) / kGrain, 0);
    chunks(n, [&](std::size_t begin, std::size_t end) {
        float *out = base + begin * kQuadFloats;
        std::size_t drawn = 0;
        for (std::size_t i = begin; i < end; ++i) {
            const StarState &star = s.stars[i];
            Projected p = project(viewProjection, star.position);
            if (!p.visible) continue;
            float raw = look.starPixels * look.reference / p.depth;
            float size = std::clamp(raw, look.minimumPixels, look.maximumPixels);
            float energy = look.brightness * std::min(1.0f, (raw * raw) / (size * size));
            const Body &own = star.galaxy == 0 ? s.encounter.first : s.encounter.second;
            Vec3 centre = star.galaxy == 0 ? c.first : c.second;
            float inner = std::exp(-length(star.position - centre) / (own.diskScale * 0.45f));
            float tone = s.tones[i];
            Vec3 colour = star.gas ? look.youngColour : look.oldColour * (1 - 0.25f * tone) + Vec3{1, 1, 1} * (0.25f * tone);
            colour = colour * (1 - inner) + look.oldColour * inner;
            if (star.galaxy == 1) colour = colour * look.secondTint;
            float flare = burst(s.encounter, c, star);
            colour = colour * (1 - flare) + look.burstColour * flare;
            energy *= 1 + look.coreBoost * inner + look.burstBoost * flare;
            float hx = size / w, hy = size / hgt;
            float a = std::min(energy, 1.0f), k = std::max(energy, 1.0f);
            out = box(out, f, {p.ndc.x - hx, p.ndc.y - hy}, {p.ndc.x + hx, p.ndc.y + hy}, {colour.x * k, colour.y * k, colour.z * k, a});
            ++drawn;
        }
        s.counts[begin / kGrain] = drawn;
    });
    std::size_t drawn = 0;
    for (std::size_t chunk = 0; chunk < s.counts.size(); ++chunk) {
        const float *from = base + chunk * kGrain * kQuadFloats;
        float *to = base + drawn * kQuadFloats;
        if (from != to && s.counts[chunk] > 0) std::memmove(to, from, s.counts[chunk] * kQuadFloats * sizeof(float));
        drawn += s.counts[chunk];
    }
    batch.keep(first + drawn);
    return drawn;
}

}
