#include "aurora.hpp"
#include "volume.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

namespace {

float smoothstep(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

struct Frame {
    Vec2 along;
    Vec2 across;
};

Frame frameOf(const Aurora &a) { return {{std::cos(a.heading), std::sin(a.heading)}, {-std::sin(a.heading), std::cos(a.heading)}}; }

float bell(float x) { return std::tanh(1.2f * x); }

Vec3 colourAt(const Aurora &a, float h, float tall, float power) {
    float green = smoothstep(-0.004f, 0.05f, h) * std::exp(-std::max(h, 0.0f) * a.decay / tall);
    float red = smoothstep(0.12f, 0.5f, h) * smoothstep(1.0f, 0.6f, h) * 0.045f * tall;
    float violet = smoothstep(-0.012f, 0.006f, h) * std::exp(-std::max(h, 0.0f) / 0.022f) * 0.55f * power;
    float blue = green * h * 0.9f;
    return a.low * green + a.high * red + a.fringe * (violet + blue);
}

struct Glow {
    float strength;
    float tall;
};

Glow glowOf(const Aurora &a, int i, float along, float time) {
    float k = static_cast<float>(i);
    float run = time * 5200 * (i % 2 == 0 ? 1.0f : -0.7f);
    float fine = 0.5f + 0.5f * noise3({(along + run) * a.rayScale, time * a.raySpeed, k * 3.7f});
    float broad = 0.5f + 0.5f * noise3({(along + run * 1.6f) * a.rayScale * 0.21f, time * a.raySpeed * 0.5f, k * 3.7f + 9.1f});
    float patch = 0.5f + 0.5f * noise3({(along - run * 2.4f) / 170000.0f + k * 2.9f, time * 0.09f, k * 7.3f});
    float activity = 0.12f + 1.2f * smoothstep(0.32f, 0.72f, patch);
    float rays = 0.42f + 0.95f * fine * fine * (0.35f + broad) + 0.35f * broad;
    float surge = 1 + a.pulse * std::sin(time * 1.3f - along / 42000.0f + k * 0.9f);
    float ends = smoothstep(a.reach, a.reach * 0.45f, std::fabs(along));
    return {rays * activity * surge * ends * a.brightness, 0.45f + 1.5f * broad * (0.4f + 0.6f * fine)};
}

float amount(float s0, float s1, float length, float width) {
    float change = s1 - s0;
    if (std::fabs(change) < width * 0.02f) {
        float m = (s0 + s1) * 0.5f / width;
        return length * std::exp(-m * m) / (width * 1.7725f);
    }
    return 0.5f * (bell(s1 / width) - bell(s0 / width)) * length / change;
}

}

float curtainAcross(const Aurora &a, int i, float along, float time) {
    float k = static_cast<float>(i);
    float base = (k - static_cast<float>(a.curtains - 1) * 0.5f) * a.spacing;
    return base + a.sway * std::sin(along * a.waviness + time * a.drift * 1.4f + k * 1.7f) + a.fold * 0.4f * std::sin(along * a.waviness * 2.7f - time * a.drift * 2.3f + k * 2.3f);
}

Vec2 folded(const Aurora &a, Vec2 q, float h, float time) {
    float t = time * a.drift, up = std::max(h, 0.0f), lift = a.bend * a.fold * up;
    float u = q.x * a.foldScale, v = q.y * a.foldScale;
    float bx = noise3({u * 0.8f + 5.2f, v * 0.8f, t * 1.3f + up * 1.9f}), by = noise3({u * 0.8f - 8.6f, v * 0.8f + 3.3f, t * 1.3f + up * 1.9f + 7.0f});
    q = {q.x + lift * (0.8f + 1.7f * bx), q.y + lift * (1.2f * by - 0.5f)};
    u = q.x * a.foldScale;
    v = q.y * a.foldScale;
    float x = noise3({u + t * 0.5f, v, t}), y = noise3({u + 19.3f + t * 0.5f, v - 7.7f, t + 4.1f});
    float z = noise3({u * 2.7f + x * 1.4f - t * 0.9f, v * 2.7f + y * 1.4f, t * 1.9f + 11.0f});
    return {q.x + a.fold * (x * 1.6f + z * 0.5f), q.y + a.fold * (y * 1.6f - z * 0.55f)};
}

float sheetDistance(const Aurora &a, int i, Vec3 p, float time) {
    Frame f = frameOf(a);
    Vec2 q{p.x - a.centre.x, p.z - a.centre.y};
    Vec2 w = folded(a, {dot(q, f.along), dot(q, f.across)}, (p.y - a.bottom) / std::max(a.top - a.bottom, 1.0f), time);
    return std::fabs(w.y - curtainAcross(a, i, w.x, time));
}

Vec3 emission(const Aurora &a, Vec3 p, float time) {
    float h = (p.y - a.bottom) / std::max(a.top - a.bottom, 1.0f);
    if (h < 0 || h > 1) return {};
    Frame f = frameOf(a);
    Vec2 q{p.x - a.centre.x, p.z - a.centre.y};
    Vec2 w = folded(a, {dot(q, f.along), dot(q, f.across)}, (p.y - a.bottom) / std::max(a.top - a.bottom, 1.0f), time);
    Vec3 total;
    for (int i = 0; i < std::min(a.curtains, kMaxCurtains); ++i) {
        float side = w.y - curtainAcross(a, i, w.x, time);
        float d = side / std::max(a.width, 1.0f), e = side / std::max(a.haze, 1.0f);
        Glow g = glowOf(a, i, w.x, time);
        total += colourAt(a, h, g.tall, g.strength) * (g.strength * (std::exp(-d * d) + 0.02f * std::exp(-e * e)));
    }
    return total;
}

Vec3 radiance(const Aurora &a, const Ray &ray, float time) {
    if (ray.direction.y <= 0.002f) return {};
    float t0 = std::max((a.bottom - ray.origin.y) / ray.direction.y, 0.0f);
    float t1 = (a.top - ray.origin.y) / ray.direction.y;
    if (t1 <= t0) return {};
    float flat = std::sqrt(ray.direction.x * ray.direction.x + ray.direction.z * ray.direction.z);
    if (flat > 1e-4f) t1 = std::min(t1, t0 + 2.5f * a.reach / flat);
    Frame f = frameOf(a);
    Vec3 total;
    int steps = std::max(a.steps, 2), curtains = std::min(a.curtains, kMaxCurtains);
    float before[kMaxCurtains] = {}, beforeT = t0, beforeX = 0;
    for (int s = 0; s <= steps; ++s) {
        float u = static_cast<float>(s) / static_cast<float>(steps);
        float t = t0 + (t1 - t0) * u * (0.35f + 0.65f * u);
        Vec3 p = ray.at(t);
        Vec2 q{p.x - a.centre.x, p.z - a.centre.y};
        Vec2 w = folded(a, {dot(q, f.along), dot(q, f.across)}, (p.y - a.bottom) / std::max(a.top - a.bottom, 1.0f), time);
        for (int i = 0; i < curtains; ++i) {
            float side = w.y - curtainAcross(a, i, w.x, time);
            if (s > 0) {
                float core = amount(before[i], side, t - beforeT, a.width), soft = amount(before[i], side, t - beforeT, a.haze);
                if (core + soft > 0.004f) {
                    float span = t - beforeT, change = side - before[i], chord = change / span;
                    float cut = std::fabs(change) > a.width * 0.02f ? std::clamp(-before[i] / change, -1.0f, 2.0f) : 0.5f;
                    float along = beforeX + (w.x - beforeX) * cut;
                    if (core > 0.004f && std::fabs(change) > a.width * 0.02f) {
                        float slope = chord, last = 0, lastCut = cut;
                        for (int k = 0; k < 3; ++k) {
                            Vec3 at = ray.at(beforeT + span * cut);
                            Vec2 r{at.x - a.centre.x, at.z - a.centre.y};
                            Vec2 bent = folded(a, {dot(r, f.along), dot(r, f.across)}, (at.y - a.bottom) / std::max(a.top - a.bottom, 1.0f), time);
                            float here = bent.y - curtainAcross(a, i, bent.x, time);
                            if (k > 0 && std::fabs(cut - lastCut) > 1e-4f) slope = chord * std::clamp((here - last) / ((cut - lastCut) * change), 0.4f, 2.5f);
                            along = bent.x;
                            last = here;
                            lastCut = cut;
                            if (k < 2) cut = std::clamp(cut - here / (slope * span), -1.0f, 2.0f);
                        }
                        core = 0.5f * std::fabs(bell(side / a.width) - bell(before[i] / a.width)) / std::fabs(slope);
                    }
                    Glow g = glowOf(a, i, along, time);
                    float h = (ray.origin.y + ray.direction.y * (beforeT + span * cut) - a.bottom) / std::max(a.top - a.bottom, 1.0f);
                    total += colourAt(a, h, g.tall, g.strength) * (g.strength * (std::min(core, 5.0f) + soft * 0.28f));
                }
            }
            before[i] = side;
        }
        beforeT = t;
        beforeX = w.x;
    }
    return total * smoothstep(0.0f, 0.16f, ray.direction.y);
}

void pack(const Aurora &a, float *out) {
    const float values[kAuroraFloats] = {
        a.centre.x, a.centre.y, a.heading, static_cast<float>(std::min(a.curtains, kMaxCurtains)),
        a.bottom, a.top, a.reach, a.spacing,
        a.width, a.sway, a.waviness, a.fold,
        a.foldScale, a.drift, a.rayScale, a.raySpeed,
        a.decay, a.brightness, a.pulse, static_cast<float>(a.steps),
        a.low.x, a.low.y, a.low.z, 0,
        a.high.x, a.high.y, a.high.z, 0,
        a.fringe.x, a.fringe.y, a.fringe.z, static_cast<float>(a.seed & 0xFFFFFFu),
        a.haze, a.bend, 0, 0,
    };
    std::fill(out, out + kAuroraFloats, 0.0f);
    std::copy(values, values + 36, out);
}

}
