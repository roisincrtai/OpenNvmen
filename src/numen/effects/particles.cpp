#include "particles.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

namespace {

float unitOf(std::uint32_t bits) { return static_cast<float>(bits >> 8) * (1.0f / 16777216.0f); }

float smooth(float edge, float x) {
    if (edge <= 0) return 1;
    float t = std::clamp(x / edge, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

Vec3 coneDirection(Vec3 axis, float cosSpread, float a, float b, bool rim = false) {
    Vec3 w = normalize(axis);
    Vec3 helper = std::fabs(w.y) < 0.99f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 u = normalize(cross(helper, w));
    Vec3 v = cross(w, u);
    float c = rim ? cosSpread : 1 - a * (1 - cosSpread);
    float s = std::sqrt(std::max(1 - c * c, 0.0f));
    float phi = 2 * kPi * b;
    return u * (s * std::cos(phi)) + v * (s * std::sin(phi)) + w * c;
}

std::uint32_t seedOf(const Emitter &emitter) { return emitter.seed & 0xFFFFFFu; }

}

std::uint32_t mix(std::uint32_t value) {
    std::uint32_t state = value * 747796405u + 2891336453u;
    std::uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

float random(std::uint32_t seed, std::uint32_t slot, std::uint32_t cycle, std::uint32_t channel) {
    return unitOf(mix(mix(mix(seed * 2654435769u + channel) ^ slot) ^ (cycle * 2246822519u)));
}

Vec3 travel(Vec3 velocity, Vec3 acceleration, Vec3 wind, float drag, float seconds) {
    if (drag < 1e-4f) return velocity * seconds + acceleration * (0.5f * seconds * seconds);
    Vec3 terminal = wind + acceleration * (1 / drag);
    float decay = (1 - std::exp(-drag * seconds)) / drag;
    return terminal * seconds + (velocity - terminal) * decay;
}

Vec3 speedAfter(Vec3 velocity, Vec3 acceleration, Vec3 wind, float drag, float seconds) {
    if (drag < 1e-4f) return velocity + acceleration * seconds;
    Vec3 terminal = wind + acceleration * (1 / drag);
    return terminal + (velocity - terminal) * std::exp(-drag * seconds);
}

Vec3 wrapped(const Emitter &e, Vec3 position) {
    auto fold = [](float value, float centre, float size) {
        if (size <= 0) return value;
        float shifted = value - centre + size * 0.5f;
        return shifted - std::floor(shifted / size) * size + centre - size * 0.5f;
    };
    return {fold(position.x, e.centre.x, e.wrap.x), fold(position.y, e.centre.y, e.wrap.y), fold(position.z, e.centre.z, e.wrap.z)};
}

Particle particle(const Emitter &e, int slot, float time) {
    Particle p;
    if (slot < 0 || slot >= e.count || e.lifetime <= 0) return p;
    std::uint32_t seed = seedOf(e);
    auto s = static_cast<std::uint32_t>(slot);
    float period = e.lifetime;
    float born;
    std::uint32_t cycle = 0;
    if (e.once) {
        born = e.start + e.startSpread * random(seed, s, 0, 1);
    } else {
        float phase = random(seed, s, 0, 0) * period;
        float n = std::floor((time - e.start + phase) / period);
        cycle = static_cast<std::uint32_t>(static_cast<std::int32_t>(n));
        born = e.start - phase + n * period;
    }
    if (born >= e.stop || (e.stop < 1e9f && born < e.start)) return p;
    float age = time - born;
    float life = period * (1 - e.lifetimeSpread * random(seed, s, cycle, 2));
    if (age < 0 || age >= life) return p;
    float r3 = random(seed, s, cycle, 3), r4 = random(seed, s, cycle, 4), r5 = random(seed, s, cycle, 5);
    float since = born - e.start;
    Vec3 at = e.origin + e.originVelocity * since + e.originGravity * (0.5f * since * since);
    switch (e.shape) {
    case Shape::Point:
        break;
    case Shape::Sphere: {
        Vec3 d = coneDirection({0, 1, 0}, -1, r3, r4);
        at = at + e.extent * d * std::cbrt(r5);
        break;
    }
    case Shape::Disc: {
        float radius = e.extent.x * std::sqrt(r3), angle = 2 * kPi * r4;
        at = at + Vec3{radius * std::cos(angle), e.extent.y * (2 * r5 - 1), radius * std::sin(angle)};
        break;
    }
    case Shape::Box:
        at = at + e.extent * Vec3{2 * r3 - 1, 2 * r4 - 1, 2 * r5 - 1};
        break;
    case Shape::Line:
        at = at + e.extent * r3;
        break;
    }
    float cosSpread = std::cos(e.spread);
    Vec3 heading = coneDirection(e.direction, cosSpread, random(seed, s, cycle, 6), random(seed, s, cycle, 7), e.rim);
    float speed = e.speed * (1 + e.speedSpread * (2 * random(seed, s, cycle, 8) - 1));
    Vec3 v0 = heading * speed;
    Vec3 position = at + travel(v0, e.gravity, e.wind, e.drag, age);
    Vec3 velocity = speedAfter(v0, e.gravity, e.wind, e.drag, age);
    if (e.turbulence > 0) {
        Vec3 offset, push;
        for (int axis = 0; axis < 3; ++axis) {
            float w = e.turbulenceRate * (0.5f + random(seed, s, cycle, 9 + static_cast<std::uint32_t>(axis)));
            float phase = 2 * kPi * random(seed, s, cycle, 12 + static_cast<std::uint32_t>(axis));
            float d = e.turbulence * (std::sin(w * age + phase) - std::sin(phase)) / w;
            float dv = e.turbulence * std::cos(w * age + phase);
            if (axis == 0) offset.x = d, push.x = dv;
            if (axis == 1) offset.y = d, push.y = dv;
            if (axis == 2) offset.z = d, push.z = dv;
        }
        position = position + offset;
        velocity = velocity + push;
    }
    position = wrapped(e, position);
    if (position.y < e.floor) {
        position.y = e.floor;
        velocity = {velocity.x * 0.2f, 0, velocity.z * 0.2f};
    }
    float u = age / life;
    p.alive = true;
    p.position = position;
    p.velocity = velocity;
    p.age = u;
    p.size = (e.sizeStart + (e.sizeEnd - e.sizeStart) * u) * (1 + e.sizeSpread * (2 * random(seed, s, cycle, 15) - 1));
    Vec4 c = e.colourStart * (1 - u) + e.colourEnd * u;
    float alpha = c.w * smooth(e.fadeIn, u);
    if (e.flicker > 0) alpha *= 1 - e.flicker * (0.5f + 0.5f * std::sin(time * 17 + 2 * kPi * random(seed, s, cycle, 16)));
    p.colour = {c.x * e.brightness, c.y * e.brightness, c.z * e.brightness, alpha};
    return p;
}

int alive(const Emitter &emitter, float time) {
    int count = 0;
    for (int slot = 0; slot < emitter.count; ++slot) count += particle(emitter, slot, time).alive ? 1 : 0;
    return count;
}

float rate(const Emitter &emitter) {
    if (emitter.once || emitter.lifetime <= 0) return 0;
    return static_cast<float>(emitter.count) / emitter.lifetime;
}

Bounds3 reach(const Emitter &e) {
    Bounds3 bounds;
    if (e.wrap.x > 0 || e.wrap.y > 0 || e.wrap.z > 0) {
        float grow = std::max(e.sizeStart, e.sizeEnd) * (1 + e.sizeSpread);
        Vec3 half = e.wrap * 0.5f + Vec3{grow, grow, grow};
        bounds.include(e.centre - half);
        bounds.include(e.centre + half);
        if (e.wrap.x > 0 && e.wrap.y > 0 && e.wrap.z > 0) return bounds;
        bounds = Bounds3();
    }
    float fastest = e.speed * (1 + e.speedSpread);
    float t = e.lifetime;
    Vec3 corner = e.extent;
    if (e.shape == Shape::Line) {
        bounds.include(e.origin);
        bounds.include(e.origin + e.extent);
        corner = {0, 0, 0};
    } else if (e.shape == Shape::Disc) {
        corner = {e.extent.x, e.extent.y, e.extent.x};
    } else if (e.shape == Shape::Point) {
        corner = {0, 0, 0};
    }
    Bounds3 start;
    if (bounds.empty()) {
        start.include(e.origin - corner);
        start.include(e.origin + corner);
    } else {
        start = bounds;
    }
    float window = e.once ? e.startSpread : (e.stop < 1e9f ? e.stop - e.start : 0);
    for (int i = 1; i <= 16 && window > 0; ++i) {
        float since = window * static_cast<float>(i) / 16;
        Vec3 shift = e.originVelocity * since + e.originGravity * (0.5f * since * since);
        start.include(e.origin - corner + shift);
        start.include(e.origin + corner + shift);
    }
    Bounds3 out = start;
    int steps = 16;
    for (int i = 0; i <= steps; ++i) {
        float a = t * static_cast<float>(i) / static_cast<float>(steps);
        for (int dx = -1; dx <= 1; dx += 2)
            for (int dy = -1; dy <= 1; dy += 2)
                for (int dz = -1; dz <= 1; dz += 2) {
                    Vec3 v{fastest * static_cast<float>(dx), fastest * static_cast<float>(dy), fastest * static_cast<float>(dz)};
                    Vec3 moved = travel(v, e.gravity, e.wind, e.drag, a);
                    out.include(start.lower + moved);
                    out.include(start.upper + moved);
                    Vec3 still = travel({0, 0, 0}, e.gravity, e.wind, e.drag, a);
                    out.include(start.lower + still);
                    out.include(start.upper + still);
                }
    }
    float wobble = e.turbulence > 0 ? 2 * e.turbulence / (0.5f * std::max(e.turbulenceRate, 1e-3f)) : 0;
    float grow = std::max(e.sizeStart, e.sizeEnd) * (1 + e.sizeSpread) + wobble;
    out.lower = out.lower - Vec3{grow, grow, grow};
    out.upper = out.upper + Vec3{grow, grow, grow};
    if (out.lower.y < e.floor) out.lower.y = e.floor - grow;
    return out;
}

void pack(const Emitter &e, float *out) {
    const float values[kEmitterFloats] = {
        e.origin.x, e.origin.y, e.origin.z, static_cast<float>(e.shape),
        e.extent.x, e.extent.y, e.extent.z, static_cast<float>(e.count),
        e.direction.x, e.direction.y, e.direction.z, std::cos(e.spread),
        e.gravity.x, e.gravity.y, e.gravity.z, e.drag,
        e.wind.x, e.wind.y, e.wind.z, e.turbulence,
        e.colourStart.x, e.colourStart.y, e.colourStart.z, e.colourStart.w,
        e.colourEnd.x, e.colourEnd.y, e.colourEnd.z, e.colourEnd.w,
        e.lifetime, e.lifetimeSpread, e.start, e.startSpread,
        e.speed, e.speedSpread, e.turbulenceRate, e.once ? 1.0f : 0.0f,
        e.sizeStart, e.sizeEnd, e.sizeSpread, e.brightness,
        e.fadeIn, e.stretch, e.flicker, e.floor,
        static_cast<float>(seedOf(e)), e.blend == Blend::Alpha ? 1.0f : 0.0f, e.lit ? 1.0f : 0.0f, 0,
        e.wrap.x, e.wrap.y, e.wrap.z, 0,
        e.centre.x, e.centre.y, e.centre.z, 0,
        e.originVelocity.x, e.originVelocity.y, e.originVelocity.z, std::min(e.stop, 1e9f),
        e.originGravity.x, e.originGravity.y, e.originGravity.z, e.rim ? 1.0f : 0.0f,
    };
    std::copy(values, values + kEmitterFloats, out);
}

}
