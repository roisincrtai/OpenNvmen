#include "animation/clip.hpp"

#include <algorithm>
#include <cmath>

namespace numen::animation {

namespace {

struct Segment {
    std::size_t k0 = 0, k1 = 0;
    float u = 0, dt = 0;
};

Segment locate(const std::vector<float> &times, std::size_t count, float t) {
    if (count <= 1 || t <= times.front()) return {};
    if (t >= times[count - 1]) return {count - 1, count - 1, 0, 0};
    auto it = std::upper_bound(times.begin(), times.begin() + static_cast<std::ptrdiff_t>(count), t);
    std::size_t k1 = static_cast<std::size_t>(it - times.begin());
    std::size_t k0 = k1 - 1;
    float dt = times[k1] - times[k0];
    return {k0, k1, dt > 0 ? (t - times[k0]) / dt : 0, dt};
}

float add(float a, float b) { return a + b; }
Vec3 add(Vec3 a, Vec3 b) { return a + b; }
Quat add(Quat a, Quat b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
float scaled(float a, float s) { return a * s; }
Vec3 scaled(Vec3 a, float s) { return a * s; }
Quat scaled(Quat a, float s) { return {a.x * s, a.y * s, a.z * s, a.w * s}; }
float mix(float a, float b, float t) { return a + (b - a) * t; }
Vec3 mix(Vec3 a, Vec3 b, float t) { return lerp(a, b, t); }
Quat mix(Quat a, Quat b, float t) { return quatSlerp(a, b, t); }
float finish(float v) { return v; }
Vec3 finish(Vec3 v) { return v; }
Quat finish(Quat q) { return q.normalized(); }

template <class T> T hermite(T v0, T b0, T v1, T a1, float u, float dt) {
    float u2 = u * u, u3 = u2 * u;
    float h00 = 2 * u3 - 3 * u2 + 1, h10 = u3 - 2 * u2 + u, h01 = -2 * u3 + 3 * u2, h11 = u3 - u2;
    return add(add(scaled(v0, h00), scaled(b0, h10 * dt)), add(scaled(v1, h01), scaled(a1, h11 * dt)));
}

template <class T> T sampleKeys(const Keys<T> &keys, float t) {
    bool cubic = keys.interpolation == Interpolation::CubicSpline;
    std::size_t count = std::min(keys.times.size(), keys.values.size() / (cubic ? 3 : 1));
    if (count == 0) return T{};
    Segment s = locate(keys.times, count, t);
    auto value = [&](std::size_t k) { return cubic ? keys.values[3 * k + 1] : keys.values[k]; };
    if (s.k0 == s.k1 || keys.interpolation == Interpolation::Step) return value(s.k0);
    if (keys.interpolation == Interpolation::Linear) return finish(mix(value(s.k0), value(s.k1), s.u));
    return finish(hermite(value(s.k0), keys.values[3 * s.k0 + 2], value(s.k1), keys.values[3 * s.k1], s.u, s.dt));
}

}

Vec3 sample(const Keys<Vec3> &keys, float time) { return sampleKeys(keys, time); }
Quat sample(const Keys<Quat> &keys, float time) {
    if (keys.empty()) return {};
    return sampleKeys(keys, time);
}
float sample(const Keys<float> &keys, float time) { return sampleKeys(keys, time); }

void sample(const WeightKeys &keys, float t, std::vector<float> &weights) {
    std::size_t n = keys.targets;
    weights.assign(n, 0);
    if (n == 0) return;
    bool cubic = keys.interpolation == Interpolation::CubicSpline;
    std::size_t stride = n * (cubic ? 3 : 1);
    std::size_t count = std::min(keys.times.size(), keys.values.size() / stride);
    if (count == 0) return;
    Segment s = locate(keys.times, count, t);
    auto value = [&](std::size_t k, std::size_t i) { return keys.values[k * stride + (cubic ? n : 0) + i]; };
    for (std::size_t i = 0; i < n; ++i) {
        if (s.k0 == s.k1 || keys.interpolation == Interpolation::Step) {
            weights[i] = value(s.k0, i);
        } else if (keys.interpolation == Interpolation::Linear) {
            weights[i] = mix(value(s.k0, i), value(s.k1, i), s.u);
        } else {
            float b0 = keys.values[s.k0 * stride + 2 * n + i];
            float a1 = keys.values[s.k1 * stride + i];
            weights[i] = hermite(value(s.k0, i), b0, value(s.k1, i), a1, s.u, s.dt);
        }
    }
}

void Clip::fitDuration() {
    float end = 0;
    for (const JointTrack &t : tracks) end = std::max({end, t.translation.end(), t.rotation.end(), t.scale.end()});
    if (!weights.times.empty()) end = std::max(end, weights.times.back());
    for (const ClipEvent &e : events) end = std::max(end, e.time);
    duration = end;
}

const JointTrack *Clip::track(int joint) const {
    for (const JointTrack &t : tracks)
        if (t.joint == joint) return &t;
    return nullptr;
}

float clipTime(const Clip &clip, float time, bool loop) {
    if (clip.duration <= 0) return 0;
    if (!loop) return std::clamp(time, 0.0f, clip.duration);
    float t = std::fmod(time, clip.duration);
    return t < 0 ? t + clip.duration : t;
}

void sampleClip(const Clip &clip, float time, bool loop, Pose &pose) {
    float t = clipTime(clip, time, loop);
    for (const JointTrack &track : clip.tracks) {
        if (track.joint < 0 || static_cast<std::size_t>(track.joint) >= pose.size()) continue;
        Transform &target = pose[static_cast<std::size_t>(track.joint)];
        if (!track.translation.empty()) target.position = sample(track.translation, t);
        if (!track.rotation.empty()) target.rotation = sample(track.rotation, t);
        if (!track.scale.empty()) target.scale = sample(track.scale, t);
    }
}

void sampleWeights(const Clip &clip, float time, bool loop, std::vector<float> &weights) {
    sample(clip.weights, clipTime(clip, time, loop), weights);
}

void clipEvents(const Clip &clip, float from, float to, bool loop, std::vector<const ClipEvent *> &out) {
    if (!(from < to) || clip.events.empty()) return;
    if (!loop || clip.duration <= 0) {
        for (const ClipEvent &e : clip.events) {
            bool inside = e.time >= from && e.time < to;
            bool atEnd = e.time == clip.duration && from < clip.duration && to >= clip.duration;
            if (inside || atEnd) out.push_back(&e);
        }
        return;
    }
    long long first = static_cast<long long>(std::floor(from / clip.duration));
    long long last = static_cast<long long>(std::floor(to / clip.duration));
    for (long long k = first; k <= last; ++k) {
        for (const ClipEvent &e : clip.events) {
            float t = static_cast<float>(k) * clip.duration + e.time;
            if (t >= from && t < to) out.push_back(&e);
        }
    }
}

RootMotion rootMotion(const Clip &clip, int rootJoint, float from, float to, bool loop) {
    RootMotion motion;
    const JointTrack *track = clip.track(rootJoint);
    if (!track || clip.duration <= 0) return motion;
    float d = clip.duration;
    long long cycles = 0;
    float a, b;
    if (loop) {
        long long fa = static_cast<long long>(std::floor(from / d));
        long long fb = static_cast<long long>(std::floor(to / d));
        cycles = fb - fa;
        a = from - static_cast<float>(fa) * d;
        b = to - static_cast<float>(fb) * d;
    } else {
        a = std::clamp(from, 0.0f, d);
        b = std::clamp(to, 0.0f, d);
    }
    if (!track->translation.empty()) {
        Vec3 lap = sample(track->translation, d) - sample(track->translation, 0);
        motion.translation = sample(track->translation, b) - sample(track->translation, a) + lap * static_cast<float>(cycles);
    }
    if (!track->rotation.empty()) {
        Quat qa = sample(track->rotation, a), qb = sample(track->rotation, b);
        Quat q0 = sample(track->rotation, 0), qd = sample(track->rotation, d);
        if (cycles == 0) {
            motion.rotation = (qb * quatInverse(qa)).normalized();
        } else {
            Quat lap = qd * quatInverse(q0);
            Quat r = qd * quatInverse(qa);
            for (long long k = 1; k < cycles; ++k) r = lap * r;
            motion.rotation = (qb * quatInverse(q0) * r).normalized();
        }
    }
    return motion;
}

void stripRootMotion(const Clip &clip, int rootJoint, Pose &pose, bool keepVertical) {
    const JointTrack *track = clip.track(rootJoint);
    if (!track || track->translation.empty() || rootJoint < 0 || static_cast<std::size_t>(rootJoint) >= pose.size()) return;
    Vec3 start = sample(track->translation, 0);
    Vec3 &p = pose[static_cast<std::size_t>(rootJoint)].position;
    p.x = start.x;
    p.z = start.z;
    if (!keepVertical) p.y = start.y;
}

}
