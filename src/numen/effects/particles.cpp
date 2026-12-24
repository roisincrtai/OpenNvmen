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

#include "volume.hpp"

namespace numen::effects {

namespace {

constexpr float kDead = -1;

float smoothEdge(float a, float b, float x) {
    float t = std::clamp((x - a) / std::max(b - a, 1e-6f), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

Vec3 absolute(Vec3 v) { return {std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)}; }
Vec3 maximum(Vec3 v, float s) { return {std::max(v.x, s), std::max(v.y, s), std::max(v.z, s)}; }
float largest(Vec3 v) { return std::max(v.x, std::max(v.y, v.z)); }
float smallest(Vec3 v) { return std::min(v.x, std::min(v.y, v.z)); }
Vec4 put(Vec3 v, float w) { return {v.x, v.y, v.z, w}; }

float boxDistance(Vec3 p, Vec3 centre, Vec3 half) {
    Vec3 q = absolute(p - centre) - half;
    return length(maximum(q, 0)) + std::min(largest(q), 0.0f);
}

Vec3 boxNormal(Vec3 p, Vec3 centre, Vec3 half) {
    Vec3 rel = p - centre;
    Vec3 q = absolute(rel) - half;
    Vec3 sign{rel.x < 0 ? -1.0f : 1.0f, rel.y < 0 ? -1.0f : 1.0f, rel.z < 0 ? -1.0f : 1.0f};
    if (largest(q) > 0) {
        Vec3 out = maximum(q, 0) * sign;
        float l = length(out);
        return l > 1e-9f ? out / l : Vec3{0, 1, 0};
    }
    if (q.x >= q.y && q.x >= q.z) return {sign.x, 0, 0};
    if (q.y >= q.z) return {0, sign.y, 0};
    return {0, 0, sign.z};
}

void cellOf(const System &s, Vec3 p, int &x, int &y, int &z) {
    float size = cellFor(s);
    x = static_cast<int>(std::floor(p.x / size));
    y = static_cast<int>(std::floor(p.y / size));
    z = static_cast<int>(std::floor(p.z / size));
}

std::uint32_t hashCell(int x, int y, int z, int table) {
    std::uint32_t h = (static_cast<std::uint32_t>(x) * 73856093u) ^ (static_cast<std::uint32_t>(y) * 19349663u) ^ (static_cast<std::uint32_t>(z) * 83492791u);
    return mix(h) & static_cast<std::uint32_t>(table - 1);
}

Vec3 shapeOffset(const Emitter &e, float r3, float r4, float r5) {
    switch (e.shape) {
    case Shape::Point:
        return {};
    case Shape::Sphere: {
        float c = 1 - r3 * 2, s = std::sqrt(std::max(1 - c * c, 0.0f)), phi = 2 * kPi * r4;
        Vec3 d{s * std::cos(phi), s * std::sin(phi), c};
        return e.extent * d * std::cbrt(r5);
    }
    case Shape::Disc: {
        float radius = e.extent.x * std::sqrt(r3), angle = 2 * kPi * r4;
        return {radius * std::cos(angle), e.extent.y * (2 * r5 - 1), radius * std::sin(angle)};
    }
    case Shape::Box:
        return e.extent * Vec3{2 * r3 - 1, 2 * r4 - 1, 2 * r5 - 1};
    case Shape::Line:
        return e.extent * r3;
    }
    return {};
}

Vec3 cone(Vec3 axis, float cosSpread, float a, float b, bool rim) {
    Vec3 w = normalize(axis);
    Vec3 helper = std::fabs(w.y) < 0.99f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 u = normalize(cross(helper, w));
    Vec3 v = cross(w, u);
    float c = rim ? cosSpread : 1 - a * (1 - cosSpread);
    float s = std::sqrt(std::max(1 - c * c, 0.0f));
    float phi = 2 * kPi * b;
    return u * (s * std::cos(phi)) + v * (s * std::sin(phi)) + w * c;
}

Item born(const System &s, std::uint32_t slot, std::uint32_t cycle, float frac, float dt, Vec3 base, Vec3 axis, Vec3 inherited) {
    const Emitter &e = s.source;
    std::uint32_t seed = e.seed & 0xFFFFFFu;
    auto r = [&](std::uint32_t channel) { return random(seed, slot, cycle, channel); };
    Vec3 at = base + shapeOffset(e, r(3), r(4), r(5));
    Vec3 heading = cone(axis, std::cos(e.spread), r(6), r(7), e.rim);
    float speed = e.speed * (1 + e.speedSpread * (2 * r(8) - 1));
    Vec3 v = heading * speed + inherited;
    float life = e.lifetime * (1 - e.lifetimeSpread * r(2));
    float age = (1 - frac) * dt;
    Item item;
    item.a = put(at + v * age + e.gravity * (0.5f * age * age), age);
    item.b = put(v + e.gravity * age, life);
    float spin = s.spin * (1 + s.spinSpread * (2 * r(10) - 1)) * (r(11) < 0.5f ? -1.0f : 1.0f);
    item.c = {s.rotation * (2 * r(9) - 1), spin, static_cast<float>((slot ^ (cycle * 2654435761u)) & 0xFFFFFFu), 1 + e.sizeSpread * (2 * r(15) - 1)};
    item.d = {-1, -1, 0, 0};
    return item;
}

bool aliveItem(const Item &item) { return item.a.w >= 0; }

struct Contact {
    float depth = 1;
    Vec3 normal;
};

Contact touch(const Collider &c, Vec3 p, float radius) {
    Contact out;
    switch (c.kind) {
    case ColliderKind::Plane: {
        Vec3 n = normalize(c.normal);
        out.depth = dot(p - c.position, n) - radius;
        out.normal = n;
        break;
    }
    case ColliderKind::Sphere:
    case ColliderKind::InsideSphere: {
        Vec3 d = p - c.position;
        float l = length(d);
        Vec3 n = l > 1e-9f ? d / l : Vec3{0, 1, 0};
        if (c.kind == ColliderKind::Sphere) {
            out.depth = l - c.radius - radius;
            out.normal = n;
        } else {
            out.depth = c.radius - l - radius;
            out.normal = -n;
        }
        break;
    }
    case ColliderKind::Box:
        out.depth = boxDistance(p, c.position, c.extent) - radius;
        out.normal = boxNormal(p, c.position, c.extent);
        break;
    case ColliderKind::InsideBox:
        out.depth = -boxDistance(p, c.position, c.extent) - radius;
        out.normal = -boxNormal(p, c.position, c.extent);
        break;
    }
    return out;
}

float rayHit(const Collider &c, Vec3 eye, Vec3 dir) {
    if (c.kind == ColliderKind::Plane) {
        Vec3 n = normalize(c.normal);
        float den = dot(dir, n);
        if (std::fabs(den) < 1e-9f) return 1e9f;
        float t = dot(c.position - eye, n) / den;
        return t > 0 ? t : 1e9f;
    }
    if (c.kind == ColliderKind::Sphere) {
        Vec3 o = eye - c.position;
        float b = dot(o, dir), q = dot(o, o) - c.radius * c.radius, h = b * b - q;
        if (h < 0) return 1e9f;
        float t = -b - std::sqrt(h);
        return t > 0 ? t : 1e9f;
    }
    return 1e9f;
}

bool respond(const System &s, Item &item, Contact contact, std::uint32_t step) {
    if (contact.depth >= 0) return false;
    Vec3 p = item.a.xyz() - contact.normal * contact.depth;
    Vec3 v = item.b.xyz();
    float vn = dot(v, contact.normal);
    if (vn < 0) {
        Vec3 tangent = v - contact.normal * vn;
        float slip = std::max(1 - s.response.friction, 0.0f);
        v = tangent * slip - contact.normal * (vn * s.response.bounce);
    }
    std::uint32_t seed = s.source.seed & 0xFFFFFFu;
    if (s.response.stick > 0 && random(seed, static_cast<std::uint32_t>(item.c.z), step, 21) < s.response.stick) {
        v = {};
        item.d.z = 1;
    }
    item.a = put(p, item.a.w);
    item.b = put(v, item.b.w);
    item.d.y = static_cast<float>(step);
    if (s.response.kill) {
        item.a.w = kDead;
        item.d.x = static_cast<float>(step);
    }
    return true;
}

void collide(const System &s, Item &item, std::uint32_t step, const std::vector<Collider> &scene, Vec3 eye, bool depth) {
    int count = std::min(static_cast<int>(s.colliders.size()), kMaxColliders);
    for (int i = 0; i < count; ++i) {
        if (!aliveItem(item)) return;
        respond(s, item, touch(s.colliders[static_cast<std::size_t>(i)], item.a.xyz(), s.radius), step);
    }
    if (aliveItem(item) && item.a.y < s.source.floor + s.radius) {
        Contact floor;
        floor.depth = item.a.y - s.source.floor - s.radius;
        floor.normal = {0, 1, 0};
        respond(s, item, floor, step);
    }
    if (aliveItem(item) && s.grid.resolution > 1) {
        Vec3 p = item.a.xyz();
        Contact g;
        g.depth = s.grid.sample(p) - s.radius;
        if (g.depth < 0) {
            g.normal = normalize(s.grid.gradient(p));
            respond(s, item, g, step);
        }
    }
    if (aliveItem(item) && depth && s.depthCollision && !scene.empty()) {
        Vec3 p = item.a.xyz();
        Vec3 to = p - eye;
        float dist = length(to);
        if (dist < 1e-6f) return;
        Vec3 dir = to / dist;
        float hit = 1e9f;
        const Collider *nearest = nullptr;
        for (const Collider &c : scene) {
            float t = rayHit(c, eye, dir);
            if (t < hit) hit = t, nearest = &c;
        }
        if (nearest && dist > hit && dist < hit + s.depthThickness) {
            Vec3 surface = eye + dir * hit;
            Contact d;
            d.normal = touch(*nearest, surface, 0).normal;
            if (dot(d.normal, eye - surface) < 0) d.normal = -d.normal;
            d.depth = dot(p - surface, d.normal) - s.radius;
            respond(s, item, d, step);
        }
    }
}

Vec3 externalAcceleration(const System &s, Vec3 p, Vec3 v, float time) {
    Vec3 a = s.source.gravity;
    int count = std::min(static_cast<int>(s.fields.size()), kMaxFields);
    for (int i = 0; i < count; ++i) a += fieldAcceleration(s.fields[static_cast<std::size_t>(i)], p, v, time);
    if (s.source.turbulence > 0) a += curlNoise(p * s.source.turbulenceRate + Vec3{0, time * 0.3f, 0}) * s.source.turbulence;
    return a;
}

void integrate(const System &s, Item &item, Vec3 acc, float dt) {
    Vec3 v = item.b.xyz() + acc * dt;
    Vec3 wind = s.source.wind;
    if (s.source.drag > 0) v = wind + (v - wind) * std::exp(-s.source.drag * dt);
    item.b = put(v, item.b.w);
    item.a = put(item.a.xyz() + v * dt, item.a.w);
}

constexpr float kSortDead = 3.0e38f;

}

int powerOfTwo(int value) {
    int p = 1;
    while (p < value) p <<= 1;
    return p;
}

int keysFor(const System &s) { return powerOfTwo(std::max(s.capacity, 2)); }

int tableFor(const System &s) { return s.table > 0 ? powerOfTwo(s.table) : powerOfTwo(std::max(2 * s.capacity, 64)); }

float cellFor(const System &s) {
    if (s.cellSize > 0) return s.cellSize;
    switch (s.interaction) {
    case Interaction::Fluid:
        return s.fluid.radius;
    case Interaction::Flock:
        return s.flock.radius;
    default:
        return std::max(2 * std::max(s.source.sizeStart, s.source.sizeEnd), 1e-3f);
    }
}

float massFor(const System &s) {
    if (s.fluid.mass > 0) return s.fluid.mass;
    float spacing = s.fluid.radius * 0.5f;
    return s.fluid.density * spacing * spacing * spacing;
}

float spawnRate(const System &s) {
    if (s.sub.trigger != Trigger::None) return 0;
    if (s.rate >= 0) return s.rate;
    return s.source.lifetime > 0 ? static_cast<float>(s.source.count) / s.source.lifetime : 0;
}

bool needsGrid(const System &s) {
    return s.interaction == Interaction::Fluid || s.interaction == Interaction::Flock || s.shadow > 0;
}

int sortPasses(int keys) {
    int n = 0;
    for (int k = 2; k <= keys; k <<= 1)
        for (int j = k >> 1; j > 0; j >>= 1) ++n;
    return n;
}

Spawn advance(Schedule &schedule, const System &s, float dt) {
    Spawn out;
    ++schedule.step;
    schedule.time += dt;
    int capacity = std::max(s.capacity, 1);
    double want = schedule.carry + static_cast<double>(spawnRate(s)) * dt;
    auto whole = static_cast<std::int64_t>(std::floor(want));
    schedule.carry = want - static_cast<double>(whole);
    std::int64_t count = whole + schedule.burst;
    schedule.burst = 0;
    if (count > capacity) count = capacity;
    out.first = static_cast<int>(schedule.spawned % static_cast<std::uint64_t>(capacity));
    out.count = static_cast<int>(count);
    out.seedBase = static_cast<std::uint32_t>(schedule.spawned & 0xFFFFFFu);
    schedule.spawned += static_cast<std::uint64_t>(count);
    return out;
}

void packSystem(const System &s, const Schedule &schedule, const Spawn &spawn, float dt, float *out) {
    std::fill(out, out + kSystemRows * 4, 0.0f);
    pack(s.source, out);
    auto row = [&](int r, float x, float y, float z, float w) {
        out[r * 4] = x, out[r * 4 + 1] = y, out[r * 4 + 2] = z, out[r * 4 + 3] = w;
    };
    auto row3 = [&](int r, Vec3 v, float w) { row(r, v.x, v.y, v.z, w); };
    row(16, static_cast<float>(s.capacity), static_cast<float>(spawn.first), static_cast<float>(spawn.count), dt);
    row(17, static_cast<float>(schedule.time), static_cast<float>(schedule.step), static_cast<float>(s.interaction), static_cast<float>(keysFor(s)));
    Vec3 previous = schedule.started ? schedule.previous : s.source.origin;
    row3(18, previous, static_cast<float>(spawn.seedBase));
    int colourKeys = std::min({static_cast<int>(s.colours.size()), static_cast<int>(s.colourTimes.size()), kColourKeys});
    float times[4] = {-1, 2, 2, 2};
    for (int i = 0; i < colourKeys; ++i) times[i] = s.colourTimes[static_cast<std::size_t>(i)];
    row(19, times[0], times[1], times[2], times[3]);
    for (int i = 0; i < kColourKeys; ++i) {
        Vec4 c = colourKeys > 0 ? s.colours[static_cast<std::size_t>(std::min(i, colourKeys - 1))] : Vec4{};
        row(20 + i, c.x, c.y, c.z, c.w);
    }
    int sizeKeys = std::min({static_cast<int>(s.sizes.size()), static_cast<int>(s.sizeTimes.size()), 4});
    float sizes[4] = {0, 0, 0, 0}, sizeTimes[4] = {-1, 2, 2, 2};
    for (int i = 0; i < 4; ++i) sizes[i] = sizeKeys > 0 ? s.sizes[static_cast<std::size_t>(std::min(i, sizeKeys - 1))] : 0;
    for (int i = 0; i < sizeKeys; ++i) sizeTimes[i] = s.sizeTimes[static_cast<std::size_t>(i)];
    row(24, sizes[0], sizes[1], sizes[2], sizes[3]);
    row(25, sizeTimes[0], sizeTimes[1], sizeTimes[2], sizeTimes[3]);
    row(26, s.rotation, s.spin, s.spinSpread, s.shutter);
    row(27, s.response.bounce, s.response.friction, s.response.stick, s.response.kill ? 1.0f : 0.0f);
    int fields = std::min(static_cast<int>(s.fields.size()), kMaxFields);
    int colliders = std::min(static_cast<int>(s.colliders.size()), kMaxColliders);
    row(28, s.depthCollision ? 1.0f : 0.0f, s.depthThickness, static_cast<float>(fields), static_cast<float>(colliders));
    row(29, static_cast<float>(s.sub.trigger), static_cast<float>(std::max(s.sub.perParent, 1)), s.sub.inherit, s.sub.align ? 1.0f : 0.0f);
    row(30, s.grid.resolution > 1 ? 1.0f : 0.0f, static_cast<float>(s.grid.resolution), s.grid.voxel, s.radius);
    row3(31, s.grid.lower, 0);
    for (int i = 0; i < fields; ++i) {
        const ForceField &f = s.fields[static_cast<std::size_t>(i)];
        Vec3 axis = length(f.axis) > 1e-9f ? normalize(f.axis) : Vec3{0, 1, 0};
        row3(32 + i * 4, f.position, static_cast<float>(f.kind));
        row3(33 + i * 4, axis, f.strength);
        row(34 + i * 4, f.radius, f.falloff, f.scale, f.rate);
        row3(35 + i * 4, f.extent, 0);
    }
    for (int i = 0; i < colliders; ++i) {
        const Collider &c = s.colliders[static_cast<std::size_t>(i)];
        Vec3 shape = c.kind == ColliderKind::Plane ? normalize(c.normal) : c.extent;
        row3(56 + i * 2, c.position, static_cast<float>(c.kind));
        row3(57 + i * 2, shape, c.radius);
    }
    switch (s.interaction) {
    case Interaction::Fluid:
        row(72, s.fluid.radius, s.fluid.density, static_cast<float>(std::max(s.fluid.iterations, 1)), s.fluid.relaxation);
        row(73, massFor(s), s.fluid.viscosity, s.fluid.tension, s.fluid.maxSpeed);
        break;
    case Interaction::Gravity:
        row(72, s.gravity.constant, s.gravity.softening, s.gravity.mass, 0);
        break;
    case Interaction::Flock:
        row(72, s.flock.radius, s.flock.separation, s.flock.alignment, s.flock.cohesion);
        row(73, s.flock.minSpeed, s.flock.maxSpeed, s.flock.homing, s.flock.homeRadius);
        row3(74, s.flock.home, s.flock.spacing);
        break;
    case Interaction::None:
        break;
    }
    int lights = std::min(static_cast<int>(s.lights.size()), kMaxLights);
    row(75, s.source.blend == Blend::Alpha ? 1.0f : 0.0f, s.soft, s.source.lit ? 1.0f : 0.0f, s.shadow);
    row(76, static_cast<float>(s.sprite), s.sorted ? 1.0f : 0.0f, s.source.stretch, static_cast<float>(lights));
    for (int i = 0; i < lights; ++i) {
        const PointLight &l = s.lights[static_cast<std::size_t>(i)];
        row3(77 + i * 2, l.position, l.range);
        row3(78 + i * 2, l.colour * l.intensity, 0);
    }
    row(85, cellFor(s), static_cast<float>(tableFor(s)), static_cast<float>(s.sub.parent >= 0 ? 1 : 0), 0);
    bool surface = s.interaction == Interaction::Fluid && s.fluid.surface;
    row3(88, s.fluid.absorption, s.fluid.refraction);
    row3(89, s.fluid.tint, surface ? 1.0f : 0.0f);
    row(90, s.fluid.smoothing, 0, 0, 0);
}

void setPass(float *out, float j, float k, float parity) {
    out[kPassRow * 4] = j;
    out[kPassRow * 4 + 1] = k;
    out[kPassRow * 4 + 2] = parity;
    out[kPassRow * 4 + 3] = 0;
}

Vec4 colourAt(const System &s, float u) {
    int n = std::min({static_cast<int>(s.colours.size()), static_cast<int>(s.colourTimes.size()), kColourKeys});
    if (n == 0) {
        Vec4 c = s.source.colourStart * (1 - u) + s.source.colourEnd * u;
        if (s.source.fadeIn > 0) {
            float k = std::clamp(u / s.source.fadeIn, 0.0f, 1.0f);
            c.w *= k * k * (3 - 2 * k);
        }
        return c;
    }
    auto at = [&](int i) { return s.colours[static_cast<std::size_t>(std::min(i, n - 1))]; };
    auto time = [&](int i) { return i < n ? s.colourTimes[static_cast<std::size_t>(i)] : 2.0f; };
    if (u <= time(0)) return at(0);
    for (int i = 1; i < kColourKeys; ++i)
        if (u <= time(i)) {
            float t = (u - time(i - 1)) / std::max(time(i) - time(i - 1), 1e-5f);
            return at(i - 1) * (1 - t) + at(i) * t;
        }
    return at(kColourKeys - 1);
}

float sizeAt(const System &s, float u) {
    int n = std::min({static_cast<int>(s.sizes.size()), static_cast<int>(s.sizeTimes.size()), 4});
    if (n == 0) return s.source.sizeStart + (s.source.sizeEnd - s.source.sizeStart) * u;
    auto at = [&](int i) { return s.sizes[static_cast<std::size_t>(std::min(i, n - 1))]; };
    auto time = [&](int i) { return i < n ? s.sizeTimes[static_cast<std::size_t>(i)] : 2.0f; };
    if (u <= time(0)) return at(0);
    for (int i = 1; i < 4; ++i)
        if (u <= time(i)) {
            float t = (u - time(i - 1)) / std::max(time(i) - time(i - 1), 1e-5f);
            return at(i - 1) + (at(i) - at(i - 1)) * t;
        }
    return at(3);
}

std::uint32_t cellHash(const System &s, Vec3 p) {
    int x, y, z;
    cellOf(s, p, x, y, z);
    return hashCell(x, y, z, tableFor(s));
}

Vec3 curlNoise(Vec3 p) {
    const float e = 0.05f;
    Vec3 b{31.4f, 17.3f, 47.9f}, c{-21.7f, 53.1f, -11.3f};
    auto px = [&](Vec3 q) { return noise3(q); };
    auto py = [&](Vec3 q) { return noise3(q + b); };
    auto pz = [&](Vec3 q) { return noise3(q + c); };
    Vec3 dx{e, 0, 0}, dy{0, e, 0}, dz{0, 0, e};
    float dzdy = pz(p + dy) - pz(p - dy), dydz = py(p + dz) - py(p - dz);
    float dxdz = px(p + dz) - px(p - dz), dzdx = pz(p + dx) - pz(p - dx);
    float dydx = py(p + dx) - py(p - dx), dxdy = px(p + dy) - px(p - dy);
    return Vec3{dzdy - dydz, dxdz - dzdx, dydx - dxdy} * (1 / (2 * e));
}

Vec3 fieldAcceleration(const ForceField &f, Vec3 p, Vec3 v, float time) {
    bool bounded = f.radius < 1e8f;
    switch (f.kind) {
    case FieldKind::Attractor: {
        Vec3 d = f.position - p;
        float r2 = dot(d, d), r = std::sqrt(r2);
        if (bounded && r > f.radius) return {};
        float fade = bounded ? 1 - smoothEdge(0.8f * f.radius, f.radius, r) : 1;
        Vec3 dir = r > 1e-6f ? d / r : Vec3{};
        return dir * (f.strength * fade / std::pow(r2 + f.scale * f.scale, f.falloff * 0.5f));
    }
    case FieldKind::Vortex: {
        Vec3 axis = length(f.axis) > 1e-9f ? normalize(f.axis) : Vec3{0, 1, 0};
        Vec3 rel = p - f.position;
        Vec3 radial = rel - axis * dot(rel, axis);
        float r = length(radial);
        if (bounded && r > f.radius) return {};
        float fade = bounded ? 1 - smoothEdge(0.8f * f.radius, f.radius, r) : 1;
        Vec3 out = axis * f.rate;
        if (r > 1e-6f) {
            Vec3 outward = radial / r;
            out += cross(axis, outward) * f.strength - outward * (f.strength * f.scale);
        }
        return out * fade;
    }
    case FieldKind::Noise:
    case FieldKind::Wind: {
        float m = smallest(f.extent - absolute(p - f.position));
        if (m < 0) return {};
        float fade = bounded ? std::clamp(m / std::max(f.radius, 1e-3f), 0.0f, 1.0f) : 1;
        if (f.kind == FieldKind::Noise) return curlNoise(p * f.scale + Vec3{0, time * f.rate, 0}) * (f.strength * fade);
        Vec3 axis = length(f.axis) > 1e-9f ? normalize(f.axis) : Vec3{1, 0, 0};
        return (axis * f.strength - v) * (f.scale * fade);
    }
    case FieldKind::Drag: {
        float r = length(p - f.position);
        if (bounded && r > f.radius) return {};
        float fade = bounded ? 1 - smoothEdge(0.8f * f.radius, f.radius, r) : 1;
        return v * (-f.strength * fade);
    }
    }
    return {};
}

float kernelDensity(float r, float h) {
    if (r >= h) return 0;
    float x = h * h - r * r;
    return 315.0f / (64.0f * kPi * std::pow(h, 9.0f)) * x * x * x;
}

float kernelSlope(float r, float h) {
    if (r >= h) return 0;
    float x = h - r;
    return -45.0f / (kPi * std::pow(h, 6.0f)) * x * x;
}

float distance(const Solid &s, Vec3 p) {
    Vec3 q = p - s.centre;
    switch (s.kind) {
    case SolidKind::Sphere:
        return length(q) - s.size.x;
    case SolidKind::Box:
        return boxDistance(p, s.centre, s.size - Vec3{s.radius, s.radius, s.radius}) - s.radius;
    case SolidKind::Capsule: {
        float h = std::clamp(q.y, -s.size.y, s.size.y);
        return length(Vec3{q.x, q.y - h, q.z}) - s.radius;
    }
    case SolidKind::Torus: {
        float ring = std::sqrt(q.x * q.x + q.z * q.z) - s.size.x;
        return std::sqrt(ring * ring + q.y * q.y) - s.radius;
    }
    case SolidKind::Cylinder: {
        float dr = std::sqrt(q.x * q.x + q.z * q.z) - s.size.x, dy = std::fabs(q.y) - s.size.y;
        float er = std::max(dr, 0.0f), ey = std::max(dy, 0.0f);
        return std::min(std::max(dr, dy), 0.0f) + std::sqrt(er * er + ey * ey);
    }
    }
    return 1e9f;
}

float DistanceGrid::at(int x, int y, int z) const {
    int n = resolution;
    x = std::clamp(x, 0, n - 1), y = std::clamp(y, 0, n - 1), z = std::clamp(z, 0, n - 1);
    return values[static_cast<std::size_t>((z * n + y) * n + x)];
}

float DistanceGrid::sample(Vec3 p) const {
    if (resolution < 2) return 1e9f;
    Vec3 g = (p - lower) / voxel;
    float top = static_cast<float>(resolution - 1);
    Vec3 c{std::clamp(g.x, 0.0f, top), std::clamp(g.y, 0.0f, top), std::clamp(g.z, 0.0f, top)};
    Vec3 outside = g - c;
    int x = std::min(static_cast<int>(c.x), resolution - 2), y = std::min(static_cast<int>(c.y), resolution - 2), z = std::min(static_cast<int>(c.z), resolution - 2);
    float u = c.x - static_cast<float>(x), v = c.y - static_cast<float>(y), w = c.z - static_cast<float>(z);
    auto l = [](float a, float b, float t) { return a + (b - a) * t; };
    float d = l(l(l(at(x, y, z), at(x + 1, y, z), u), l(at(x, y + 1, z), at(x + 1, y + 1, z), u), v),
                l(l(at(x, y, z + 1), at(x + 1, y, z + 1), u), l(at(x, y + 1, z + 1), at(x + 1, y + 1, z + 1), u), v), w);
    return d + length(outside) * voxel;
}

Vec3 DistanceGrid::gradient(Vec3 p) const {
    float e = voxel * 0.5f;
    return Vec3{sample(p + Vec3{e, 0, 0}) - sample(p - Vec3{e, 0, 0}), sample(p + Vec3{0, e, 0}) - sample(p - Vec3{0, e, 0}),
                sample(p + Vec3{0, 0, e}) - sample(p - Vec3{0, 0, e})} *
           (1 / (2 * e));
}

void DistanceGrid::pack(float *out) const {
    for (int i = 0; i < items(); ++i) {
        out[i * 4] = values[static_cast<std::size_t>(i)];
        out[i * 4 + 1] = 0;
        out[i * 4 + 2] = 0;
        out[i * 4 + 3] = 0;
    }
}

DistanceGrid bake(const std::vector<Solid> &solids, Vec3 lower, Vec3 upper, int resolution, float smoothing) {
    DistanceGrid g;
    g.resolution = std::max(resolution, 2);
    g.lower = lower;
    g.voxel = std::max(largest(upper - lower), 1e-6f) / static_cast<float>(g.resolution - 1);
    int n = g.resolution;
    g.values.assign(static_cast<std::size_t>(n * n * n), 1e9f);
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                Vec3 p = lower + Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)} * g.voxel;
                float d = 1e9f;
                bool first = true;
                for (const Solid &s : solids) {
                    float e = distance(s, p);
                    if (s.carve) {
                        d = std::max(d, -e);
                        continue;
                    }
                    if (first || smoothing <= 0) {
                        d = std::min(d, e);
                    } else {
                        float h = std::clamp(0.5f + 0.5f * (e - d) / smoothing, 0.0f, 1.0f);
                        d = e + (d - e) * h - smoothing * h * (1 - h);
                    }
                    first = false;
                }
                g.values[static_cast<std::size_t>((z * n + y) * n + x)] = d;
            }
    return g;
}

bool keyLess(Vec4 a, Vec4 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); }

Vec4 bitonicPick(Vec4 mine, Vec4 other, int i, int j, int k) {
    int l = i ^ j;
    bool up = (i & k) == 0;
    bool smaller = up == (i < l);
    bool otherSmaller = keyLess(other, mine);
    return smaller == otherSmaller ? other : mine;
}

std::vector<Vec4> bitonic(std::vector<Vec4> keys) {
    int n = static_cast<int>(keys.size());
    std::vector<Vec4> next(keys.size());
    for (int k = 2; k <= n; k <<= 1)
        for (int j = k >> 1; j > 0; j >>= 1) {
            for (int i = 0; i < n; ++i)
                next[static_cast<std::size_t>(i)] = bitonicPick(keys[static_cast<std::size_t>(i)], keys[static_cast<std::size_t>(i ^ j)], i, j, k);
            std::swap(keys, next);
        }
    return keys;
}

Simulation::Simulation(const std::vector<System> &list) : systems(list) {
    std::size_t n = systems.size();
    schedules.resize(n);
    states.resize(n);
    sortedKeys.resize(n);
    cells.resize(n);
    gathered.resize(n);
    depthKeys.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        Item dead;
        dead.a.w = kDead;
        dead.d = {-1, -1, 0, 0};
        states[i].assign(static_cast<std::size_t>(std::max(systems[i].capacity, 1)), dead);
    }
}

int Simulation::alive(int index) const {
    int count = 0;
    for (const Item &item : states[static_cast<std::size_t>(index)]) count += aliveItem(item) ? 1 : 0;
    return count;
}

void Simulation::update(int index, const Spawn &spawn, float dt, bool predict, bool move) {
    auto u = static_cast<std::size_t>(index);
    const System &s = systems[u];
    Schedule &sc = schedules[u];
    std::vector<Item> &items = states[u];
    int capacity = static_cast<int>(items.size());
    std::uint32_t step = sc.step;
    float time = static_cast<float>(sc.time);
    Vec3 previous = sc.started ? sc.previous : s.source.origin;
    bool child = s.sub.trigger != Trigger::None && s.sub.parent >= 0 && s.sub.parent < index;
    for (int i = 0; i < capacity; ++i) {
        Item &item = items[static_cast<std::size_t>(i)];
        bool spawned = false;
        if (child) {
            const std::vector<Item> &parents = states[static_cast<std::size_t>(s.sub.parent)];
            int per = std::max(s.sub.perParent, 1);
            int p = i / per;
            if (p < static_cast<int>(parents.size())) {
                const Item &parent = parents[static_cast<std::size_t>(p)];
                float event = s.sub.trigger == Trigger::Death ? parent.d.x : parent.d.y;
                if (event == static_cast<float>(step)) {
                    std::uint32_t seed = s.source.seed & 0xFFFFFFu;
                    float frac = random(seed, static_cast<std::uint32_t>(i), step, 17);
                    Vec3 pv = parent.b.xyz();
                    Vec3 axis = s.sub.align && length(pv) > 1e-4f ? normalize(pv) : s.source.direction;
                    item = born(s, static_cast<std::uint32_t>(i), step, frac, dt, parent.a.xyz(), axis, pv * s.sub.inherit);
                    spawned = true;
                }
            }
        } else if (spawn.count > 0) {
            int offset = ((i - spawn.first) % capacity + capacity) % capacity;
            if (offset < spawn.count) {
                float frac = (static_cast<float>(offset) + 0.5f) / static_cast<float>(spawn.count);
                Vec3 base = previous + (s.source.origin - previous) * frac;
                item = born(s, spawn.seedBase + static_cast<std::uint32_t>(offset), 0, frac, dt, base, s.source.direction, {});
                spawned = true;
            }
        }
        if (spawned) {
            if (predict) item.c = {item.a.x, item.a.y, item.a.z, item.c.w};
            if (move) collide(s, item, step, scene, eye, true);
            continue;
        }
        if (!aliveItem(item)) continue;
        float age = item.a.w + dt;
        if (age >= item.b.w) {
            item.a.w = kDead;
            item.d.x = static_cast<float>(step);
            continue;
        }
        item.a.w = age;
        if (!move) continue;
        if (!predict && item.d.z > 0.5f) continue;
        Vec3 acc = externalAcceleration(s, item.a.xyz(), item.b.xyz(), time);
        if (predict) item.c = {item.a.x, item.a.y, item.a.z, item.c.w};
        integrate(s, item, acc, dt);
        if (!predict) item.c.x += item.c.y * dt;
        collide(s, item, step, scene, eye, true);
    }
}

void Simulation::buildGrid(int index) {
    auto u = static_cast<std::size_t>(index);
    const System &s = systems[u];
    const std::vector<Item> &items = states[u];
    int n = keysFor(s), table = tableFor(s);
    std::vector<Vec4> keys(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        bool live = i < static_cast<int>(items.size()) && aliveItem(items[static_cast<std::size_t>(i)]);
        float cell = live ? static_cast<float>(cellHash(s, items[static_cast<std::size_t>(i)].a.xyz())) : static_cast<float>(table);
        keys[static_cast<std::size_t>(i)] = {cell, static_cast<float>(i), 0, 0};
    }
    keys = bitonic(keys);
    std::vector<Vec4> ranges(static_cast<std::size_t>(table));
    for (int c = 0; c < table; ++c) {
        auto lo = std::lower_bound(keys.begin(), keys.end(), static_cast<float>(c), [](Vec4 k, float v) { return k.x < v; });
        auto hi = std::upper_bound(keys.begin(), keys.end(), static_cast<float>(c), [](float v, Vec4 k) { return v < k.x; });
        ranges[static_cast<std::size_t>(c)] = {static_cast<float>(lo - keys.begin()), static_cast<float>(hi - keys.begin()), 0, 0};
    }
    std::vector<Item> sorted(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        auto from = static_cast<int>(keys[static_cast<std::size_t>(i)].y);
        if (from < static_cast<int>(items.size())) {
            sorted[static_cast<std::size_t>(i)] = items[static_cast<std::size_t>(from)];
        } else {
            sorted[static_cast<std::size_t>(i)].a.w = kDead;
        }
    }
    sortedKeys[u] = std::move(keys);
    cells[u] = std::move(ranges);
    gathered[u] = std::move(sorted);
}

namespace {

template <typename Visit>
void neighbours(const System &s, Vec3 p, const std::vector<Vec4> &table, Visit visit) {
    int x, y, z;
    cellOf(s, p, x, y, z);
    int size = static_cast<int>(table.size());
    std::uint32_t seen[27];
    int count = 0;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                std::uint32_t h = hashCell(x + dx, y + dy, z + dz, size);
                bool repeat = false;
                for (int k = 0; k < count; ++k) repeat = repeat || seen[k] == h;
                if (repeat) continue;
                seen[count++] = h;
                Vec4 range = table[h];
                for (int j = static_cast<int>(range.x); j < static_cast<int>(range.y); ++j) visit(j);
            }
}

}

void Simulation::fluid(int index, float dt) {
    auto u = static_cast<std::size_t>(index);
    const System &s = systems[u];
    float h = s.fluid.radius, rho0 = s.fluid.density, m = massFor(s);
    std::vector<Item> current = gathered[u];
    const std::vector<Vec4> &table = cells[u];
    int n = static_cast<int>(current.size());
    std::uint32_t step = schedules[u].step;
    float wq = kernelDensity(0.2f * h, h);
    float push = 0.01f * h / ((m / rho0) * std::fabs(kernelSlope(0.2f * h, h)));
    for (int iteration = 0; iteration < std::max(s.fluid.iterations, 1); ++iteration) {
        for (int i = 0; i < n; ++i) {
            Item &me = current[static_cast<std::size_t>(i)];
            if (!aliveItem(me)) continue;
            Vec3 p = me.a.xyz();
            float rho = 0, sumGrad2 = 0;
            Vec3 gradI;
            neighbours(s, p, table, [&](int j) {
                const Item &o = current[static_cast<std::size_t>(j)];
                if (!aliveItem(o)) return;
                Vec3 d = p - o.a.xyz();
                float r = length(d);
                if (r >= h) return;
                rho += m * kernelDensity(r, h);
                if (r > 1e-6f) {
                    Vec3 g = d * (kernelSlope(r, h) / r * (m / rho0));
                    gradI += g;
                    sumGrad2 += dot(g, g);
                }
            });
            float constraint = std::max(rho / rho0 - 1, 0.0f);
            me.d.z = rho;
            me.d.w = -constraint / (sumGrad2 + dot(gradI, gradI) + s.fluid.relaxation);
        }
        std::vector<Item> next = current;
        for (int i = 0; i < n; ++i) {
            const Item &me = current[static_cast<std::size_t>(i)];
            if (!aliveItem(me)) continue;
            Vec3 p = me.a.xyz();
            Vec3 delta;
            neighbours(s, p, table, [&](int j) {
                const Item &o = current[static_cast<std::size_t>(j)];
                if (!aliveItem(o)) return;
                Vec3 d = p - o.a.xyz();
                float r = length(d);
                if (r >= h || r < 1e-6f) return;
                float ratio = kernelDensity(r, h) / wq;
                float corr = -s.fluid.tension * push * ratio * ratio * ratio * ratio;
                delta += d * ((me.d.w + o.d.w + corr) * kernelSlope(r, h) / r);
            });
            Item &out = next[static_cast<std::size_t>(i)];
            out.a = put(p + delta * (m / rho0), out.a.w);
            collide(s, out, step, scene, eye, false);
        }
        current = std::move(next);
    }
    std::vector<Item> &items = states[u];
    const std::vector<Vec4> &keys = sortedKeys[u];
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        Item &item = items[static_cast<std::size_t>(i)];
        if (!aliveItem(item)) continue;
        Vec4 range = table[cellHash(s, item.a.xyz())];
        int found = -1;
        for (int j = static_cast<int>(range.x); j < static_cast<int>(range.y); ++j)
            if (static_cast<int>(keys[static_cast<std::size_t>(j)].y) == i) found = j;
        if (found < 0) continue;
        const Item &solved = current[static_cast<std::size_t>(found)];
        Vec3 p = solved.a.xyz();
        Vec3 v = (p - item.c.xyz()) * (1 / dt);
        Vec3 blend;
        neighbours(s, p, table, [&](int j) {
            const Item &o = current[static_cast<std::size_t>(j)];
            if (!aliveItem(o) || j == found) return;
            float r = length(p - o.a.xyz());
            if (r >= h) return;
            float w = kernelDensity(r, h) * m / std::max(o.d.z, 1e-3f);
            blend += ((o.a.xyz() - o.c.xyz()) * (1 / dt) - v) * w;
        });
        v += blend * s.fluid.viscosity;
        float speed = length(v);
        if (speed > s.fluid.maxSpeed) v = v * (s.fluid.maxSpeed / speed);
        item.a = put(p, item.a.w);
        item.b = put(v, item.b.w);
        item.d.z = solved.d.z;
        item.d.w = solved.d.w;
    }
}

void Simulation::gravityStep(int index, float dt) {
    auto u = static_cast<std::size_t>(index);
    const System &s = systems[u];
    std::vector<Item> copy = states[u];
    std::vector<Item> &items = states[u];
    float eps2 = s.gravity.softening * s.gravity.softening;
    float gm = s.gravity.constant * s.gravity.mass;
    float time = static_cast<float>(schedules[u].time);
    for (std::size_t i = 0; i < items.size(); ++i) {
        Item &item = items[i];
        if (!aliveItem(item)) continue;
        Vec3 p = copy[i].a.xyz();
        Vec3 acc = externalAcceleration(s, p, item.b.xyz(), time);
        for (std::size_t j = 0; j < copy.size(); ++j) {
            if (j == i || !aliveItem(copy[j])) continue;
            Vec3 d = copy[j].a.xyz() - p;
            float r2 = dot(d, d) + eps2;
            acc += d * (gm / (r2 * std::sqrt(r2)));
        }
        Vec3 v = item.b.xyz() + acc * dt;
        item.b = put(v, item.b.w);
        item.a = put(p + v * dt, item.a.w);
        collide(s, item, schedules[u].step, scene, eye, true);
    }
}

void Simulation::flockStep(int index, float dt) {
    auto u = static_cast<std::size_t>(index);
    const System &s = systems[u];
    const FlockSettings &f = s.flock;
    const std::vector<Item> &sorted = gathered[u];
    const std::vector<Vec4> &table = cells[u];
    std::vector<Item> &items = states[u];
    float time = static_cast<float>(schedules[u].time);
    for (Item &item : items) {
        if (!aliveItem(item)) continue;
        Vec3 p = item.a.xyz(), v = item.b.xyz();
        Vec3 apart, heading, centre;
        int count = 0;
        neighbours(s, p, table, [&](int j) {
            const Item &o = sorted[static_cast<std::size_t>(j)];
            if (!aliveItem(o)) return;
            Vec3 d = o.a.xyz() - p;
            float r2 = dot(d, d);
            if (r2 < 1e-12f || r2 > f.radius * f.radius) return;
            if (r2 < f.spacing * f.spacing) apart = apart - d * (1 / r2);
            heading += o.b.xyz();
            centre += o.a.xyz();
            ++count;
        });
        Vec3 acc = apart * f.separation;
        if (count > 0) {
            float k = 1 / static_cast<float>(count);
            acc += (heading * k - v) * f.alignment + (centre * k - p) * f.cohesion;
        }
        Vec3 home = f.home - p;
        float away = length(home);
        if (away > f.homeRadius) acc += home * (f.homing / away);
        acc += externalAcceleration(s, p, v, time) - s.source.gravity;
        v += acc * dt;
        float speed = length(v);
        if (speed > f.maxSpeed) v = v * (f.maxSpeed / speed);
        if (speed < f.minSpeed && speed > 1e-6f) v = v * (f.minSpeed / speed);
        item.b = put(v, item.b.w);
        item.a = put(p + v * dt, item.a.w);
        collide(s, item, schedules[u].step, scene, eye, true);
    }
}

void Simulation::shadowStep(int index) {
    auto u = static_cast<std::size_t>(index);
    const System &s = systems[u];
    const std::vector<Vec4> &table = cells[u];
    float size = cellFor(s);
    Vec3 toward = normalize(sun);
    for (Item &item : states[u]) {
        if (!aliveItem(item)) continue;
        float depth = 0;
        for (int k = 1; k <= 8; ++k) {
            Vec4 range = table[cellHash(s, item.a.xyz() + toward * (size * static_cast<float>(k)))];
            depth += range.y - range.x;
        }
        item.d.w = depth * s.shadow;
    }
}

void Simulation::sortDepth(int index) {
    auto u = static_cast<std::size_t>(index);
    const System &s = systems[u];
    const std::vector<Item> &items = states[u];
    int n = keysFor(s);
    std::vector<Vec4> keys(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        bool live = i < static_cast<int>(items.size()) && aliveItem(items[static_cast<std::size_t>(i)]);
        Vec3 d = live ? items[static_cast<std::size_t>(i)].a.xyz() - eye : Vec3{};
        keys[static_cast<std::size_t>(i)] = {live ? -dot(d, d) : kSortDead, static_cast<float>(i), 0, 0};
    }
    depthKeys[u] = bitonic(keys);
}

std::vector<int> Simulation::drawOrder(int index) const {
    std::vector<int> out;
    for (Vec4 k : depthKeys[static_cast<std::size_t>(index)])
        if (k.x < kSortDead) out.push_back(static_cast<int>(k.y));
    return out;
}

void Simulation::step(float dt) {
    for (std::size_t i = 0; i < systems.size(); ++i) {
        int index = static_cast<int>(i);
        const System &s = systems[i];
        Spawn spawn = advance(schedules[i], s, dt);
        switch (s.interaction) {
        case Interaction::None:
            update(index, spawn, dt, false, true);
            if (s.shadow > 0) {
                buildGrid(index);
                shadowStep(index);
            }
            break;
        case Interaction::Fluid:
            update(index, spawn, dt, true, true);
            buildGrid(index);
            fluid(index, dt);
            break;
        case Interaction::Gravity:
            update(index, spawn, dt, false, false);
            gravityStep(index, dt);
            break;
        case Interaction::Flock:
            update(index, spawn, dt, false, false);
            buildGrid(index);
            flockStep(index, dt);
            break;
        }
        if (s.sorted) sortDepth(index);
        schedules[i].previous = s.source.origin;
        schedules[i].started = true;
    }
    clock += dt;
}

}
