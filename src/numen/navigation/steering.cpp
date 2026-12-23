#include "steering.hpp"

#include <algorithm>
#include <cmath>

namespace numen::navigation {

namespace {

Vec3 toward(Vec3 v, Vec3 fallback) {
    float l = length(v);
    return l > 1e-6f ? v / l : fallback;
}

float unitHash(std::uint32_t value) {
    std::uint32_t state = value * 747796405u + 2891336453u;
    std::uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    word = (word >> 22u) ^ word;
    return static_cast<float>(word >> 8) * (1.0f / 16777216.0f);
}

float smoothNoise(std::uint32_t seed, float t) {
    float i = std::floor(t);
    float f = t - i;
    auto k = static_cast<std::uint32_t>(static_cast<std::int32_t>(i));
    float a = unitHash(seed * 9781u + k), b = unitHash(seed * 9781u + k + 1u);
    float u = f * f * (3 - 2 * f);
    return (a + (b - a) * u) * 2 - 1;
}

}

Vec3 Agent::heading() const { return toward(velocity, Vec3{0, 0, -1}); }

Vec3 truncate(Vec3 v, float most) {
    float l = length(v);
    return l > most && l > 0 ? v * (most / l) : v;
}

Vec3 seek(const Agent &agent, Vec3 target) {
    Vec3 desired = toward(target - agent.position, agent.heading()) * agent.maxSpeed;
    return desired - agent.velocity;
}

Vec3 flee(const Agent &agent, Vec3 threat) {
    Vec3 desired = toward(agent.position - threat, -agent.heading()) * agent.maxSpeed;
    return desired - agent.velocity;
}

Vec3 arrive(const Agent &agent, Vec3 target, float slowing) {
    Vec3 offset = target - agent.position;
    float distance = length(offset);
    if (distance < 1e-5f) return agent.velocity * -1.0f;
    float speed = slowing > 0 ? std::min(agent.maxSpeed, agent.maxSpeed * distance / slowing) : agent.maxSpeed;
    return offset * (speed / distance) - agent.velocity;
}

Vec3 predict(const Agent &other, Vec3 from, float speed, float most) {
    float distance = length(other.position - from);
    float ahead = speed > 1e-4f ? std::min(distance / speed, most) : most;
    return other.position + other.velocity * ahead;
}

Vec3 pursue(const Agent &agent, const Agent &quarry, float most) {
    float closing = std::max(agent.speed(), agent.maxSpeed * 0.5f) + std::max(dot(quarry.velocity, toward(agent.position - quarry.position, Vec3{})), 0.0f);
    return seek(agent, predict(quarry, agent.position, closing, most));
}

Vec3 evade(const Agent &agent, const Agent &threat, float most) {
    return flee(agent, predict(threat, agent.position, std::max(threat.speed(), 1e-3f), most));
}

Vec3 wander(const Agent &agent, std::uint32_t seed, float time, float radius, float rate) {
    float t = time * rate;
    Vec3 jitter{smoothNoise(seed, t), smoothNoise(seed + 101u, t + 17.3f), smoothNoise(seed + 211u, t - 9.1f)};
    Vec3 ahead = agent.position + agent.heading() * (radius * 2) + toward(jitter, Vec3{0, 1, 0}) * radius;
    return seek(agent, ahead);
}

Vec3 separate(const Agent &agent, Vec3 neighbour, float radius) {
    Vec3 away = agent.position - neighbour;
    float distance = length(away);
    if (distance >= radius || distance < 1e-5f) return {};
    float push = (radius - distance) / radius;
    return away * (push * agent.maxForce / distance);
}

Vec3 contain(const Agent &agent, Vec3 centre, float radius, float margin) {
    Vec3 out = agent.position - centre;
    float distance = length(out);
    float edge = radius - margin;
    if (distance <= edge) return {};
    float weight = std::min((distance - edge) / std::max(margin, 1e-4f), 1.0f);
    return seek(agent, centre) * weight;
}

Vec3 avoid(const Agent &agent, Vec3 centre, float radius, float lookAhead) {
    Vec3 forward = agent.heading();
    Vec3 offset = centre - agent.position;
    float along = dot(offset, forward);
    if (along < 0 || along > lookAhead + radius) return {};
    Vec3 side = offset - forward * along;
    float clear = length(side);
    if (clear >= radius) return {};
    Vec3 away = clear > 1e-4f ? side * (-1 / clear) : toward(cross(forward, Vec3{0, 1, 0}), Vec3{1, 0, 0});
    float urgency = 1 - along / (lookAhead + radius);
    return away * (agent.maxForce * (0.5f + urgency) * (radius - clear) / radius * 2);
}

Frame frame(Vec3 forward, Vec3 up) {
    Frame f;
    f.forward = toward(forward, Vec3{0, 0, -1});
    Vec3 right = cross(f.forward, up);
    if (length(right) < 1e-4f) right = cross(f.forward, std::fabs(f.forward.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0});
    f.right = normalize(right);
    f.up = cross(f.right, f.forward);
    return f;
}

Quat orientation(Vec3 forward, Vec3 up) {
    Frame f = frame(forward, up);
    float m00 = f.right.x, m01 = f.up.x, m02 = -f.forward.x;
    float m10 = f.right.y, m11 = f.up.y, m12 = -f.forward.y;
    float m20 = f.right.z, m21 = f.up.z, m22 = -f.forward.z;
    float trace = m00 + m11 + m22;
    Quat q;
    if (trace > 0) {
        float s = std::sqrt(trace + 1) * 2;
        q = {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, 0.25f * s};
    } else if (m00 > m11 && m00 > m22) {
        float s = std::sqrt(1 + m00 - m11 - m22) * 2;
        q = {0.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s};
    } else if (m11 > m22) {
        float s = std::sqrt(1 + m11 - m00 - m22) * 2;
        q = {(m01 + m10) / s, 0.25f * s, (m12 + m21) / s, (m02 - m20) / s};
    } else {
        float s = std::sqrt(1 + m22 - m00 - m11) * 2;
        q = {(m02 + m20) / s, (m12 + m21) / s, 0.25f * s, (m10 - m01) / s};
    }
    return q.normalized();
}

Vec3 slot(const Agent &leader, Vec3 up, Vec3 offset) {
    Frame f = frame(leader.heading(), up);
    return leader.position + f.right * offset.x + f.up * offset.y - f.forward * offset.z;
}

Vec3 hold(const Agent &agent, const Agent &leader, Vec3 up, Vec3 offset, float slowing) {
    Vec3 gap = slot(leader, up, offset) - agent.position;
    Vec3 correction = truncate(gap * (agent.maxSpeed / std::max(slowing, 1e-4f)), agent.maxSpeed);
    return truncate(leader.velocity + correction, agent.maxSpeed) - agent.velocity;
}

bool threatened(const Agent &agent, const Agent &threat, float range, float cone) {
    Vec3 offset = agent.position - threat.position;
    float distance = length(offset);
    if (distance > range || distance < 1e-5f) return false;
    return dot(threat.heading(), offset / distance) > std::cos(cone);
}

bool inSights(const Agent &agent, Vec3 target, float range, float cone) {
    Vec3 offset = target - agent.position;
    float distance = length(offset);
    if (distance > range || distance < 1e-5f) return false;
    return dot(agent.heading(), offset / distance) > std::cos(cone);
}

Vec3 intercept(Vec3 shooter, Vec3 shooterVelocity, Vec3 target, Vec3 targetVelocity, float projectileSpeed) {
    Vec3 d = target - shooter;
    Vec3 v = targetVelocity - shooterVelocity;
    float a = dot(v, v) - projectileSpeed * projectileSpeed;
    float b = 2 * dot(d, v);
    float c = dot(d, d);
    float t = -1;
    if (std::fabs(a) < 1e-6f) {
        t = std::fabs(b) > 1e-6f ? -c / b : -1;
    } else {
        float disc = b * b - 4 * a * c;
        if (disc >= 0) {
            float root = std::sqrt(disc);
            float t1 = (-b - root) / (2 * a), t2 = (-b + root) / (2 * a);
            float low = std::min(t1, t2), high = std::max(t1, t2);
            t = low > 0 ? low : high;
        }
    }
    if (t <= 0) return target;
    return target + v * t;
}

void integrate(Agent &agent, Vec3 force, float seconds) {
    Vec3 acceleration = truncate(force, agent.maxForce) / std::max(agent.mass, 1e-4f);
    agent.velocity = truncate(agent.velocity + acceleration * seconds, agent.maxSpeed);
    agent.position = agent.position + agent.velocity * seconds;
}

Vec3 bank(Vec3 up, Vec3 velocity, Vec3 acceleration, float strength, float seconds) {
    Vec3 forward = toward(velocity, Vec3{0, 0, -1});
    Vec3 lateral = acceleration - forward * dot(acceleration, forward);
    Vec3 wanted = toward(Vec3{0, 1, 0} * 9.81f + lateral * strength, Vec3{0, 1, 0});
    float blend = std::min(seconds * 3, 1.0f);
    Vec3 mixed = up + (wanted - up) * blend;
    Vec3 flat = mixed - forward * dot(mixed, forward);
    return toward(flat, frame(forward, Vec3{0, 1, 0}).up);
}

}
