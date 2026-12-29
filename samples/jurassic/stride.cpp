#include "stride.hpp"

#include "jobs.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace jurassic {

namespace {

using nvmen::cross;
using nvmen::dot;
using nvmen::length;
using nvmen::lerp;
using nvmen::normalize;

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float mix(float a, float b, float t) { return a + (b - a) * t; }

Quat about(char axis, float angle) { return Quat::axisAngle(axis == 'x' ? Vec3{1, 0, 0} : axis == 'y' ? Vec3{0, 1, 0} : Vec3{0, 0, 1}, angle); }

Quat between(Vec3 a, Vec3 b) {
    const float c = dot(a, b);
    if (c > 0.99999f) return {};
    const Vec3 axis = cross(a, b);
    if (length(axis) < 1e-5f) return about('x', nvmen::kPi);
    return Quat::axisAngle(axis, std::acos(std::clamp(c, -1.0f, 1.0f)));
}

Quat align(Vec3 from, Vec3 poleFrom, Vec3 to, Vec3 poleTo) {
    const Quat first = between(from, to);
    const Vec3 a = first.rotate(poleFrom), flatA = a - to * dot(a, to), flatB = poleTo - to * dot(poleTo, to);
    if (length(flatA) < 1e-5f || length(flatB) < 1e-5f) return first;
    const Vec3 u = normalize(flatA), v = normalize(flatB);
    return Quat::axisAngle(to, std::atan2(dot(cross(u, v), to), dot(u, v))) * first;
}

}

Route::Route(const std::vector<Vec2> &points) {
    std::vector<Vec2> dense;
    const auto get = [&](int k) { return points[static_cast<std::size_t>(std::clamp(k, 0, static_cast<int>(points.size()) - 1))]; };
    for (int k = 0; k + 1 < static_cast<int>(points.size()); ++k) {
        const Vec2 a = get(k - 1), b = get(k), c = get(k + 1), d = get(k + 2);
        const int parts = std::max(8, static_cast<int>(nvmen::length(c - b) * 4));
        for (int i = 0; i < parts; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(parts), t2 = t * t, t3 = t2 * t;
            dense.push_back((b * 2.0f + (c - a) * t + (a * 2.0f - b * 5.0f + c * 4.0f - d) * t2 + (b * 3.0f - a - c * 3.0f + d) * t3) * 0.5f);
        }
    }
    dense.push_back(points.back());
    places_.push_back(dense.front());
    float carried = 0;
    for (std::size_t k = 1; k < dense.size(); ++k) {
        const float reach = nvmen::length(dense[k] - dense[k - 1]);
        float gone = step_ - carried;
        while (gone <= reach) {
            places_.push_back(dense[k - 1] + (dense[k] - dense[k - 1]) * (gone / reach));
            gone += step_;
        }
        carried = reach - (gone - step_);
    }
}

float Route::length() const { return step_ * static_cast<float>(places_.size() - 1); }

Vec2 Route::at(float distance) const {
    const float k = distance / step_;
    const auto last = static_cast<float>(places_.size() - 1);
    if (k <= 0) return places_[0] + (places_[1] - places_[0]) * k;
    if (k >= last) return places_.back() + (places_.back() - places_[places_.size() - 2]) * (k - last);
    const auto i = static_cast<std::size_t>(k);
    if (i + 1 >= places_.size()) return places_.back();
    return places_[i] + (places_[i + 1] - places_[i]) * (k - static_cast<float>(i));
}

float Route::heading(float distance) const {
    const Vec2 ahead = at(distance + 0.6f) - at(distance - 0.6f);
    return std::atan2(ahead.x, ahead.y);
}

float Route::nearest(Vec2 place) const {
    float best = 1e9f;
    std::size_t found = 0;
    for (std::size_t k = 0; k < places_.size(); ++k) {
        const float d = nvmen::length(places_[k] - place);
        if (d < best) {
            best = d;
            found = k;
        }
    }
    return step_ * static_cast<float>(found);
}

float strideAt(const Beast &beast, float speed, float size) {
    const float walk = beast.stride * size, relative = speed / (beast.pace * std::sqrt(size));
    return relative > 1 ? walk * std::pow(relative, 0.62f) : walk * std::max(0.6f, std::pow(relative, 0.4f));
}

namespace {

float read(const std::vector<float> &values, float time) {
    const float k = std::max(time, 0.0f) * Track::kRate;
    const auto i = std::min(static_cast<std::size_t>(k), values.size() - 2);
    return mix(values[i], values[i + 1], std::min(k - static_cast<float>(i), 1.0f));
}

}

float Track::distance(float time) const { return read(gone, time); }
float Track::cycle(float time) const { return read(cycles, time); }

float Track::where(float cycle) const {
    if (cycle <= cycles.front()) return gone.front() + (cycle - cycles.front()) * pace;
    if (cycle >= cycles.back()) return gone.back() + (cycle - cycles.back()) * pace;
    const auto above = std::upper_bound(cycles.begin(), cycles.end(), cycle);
    const auto i = static_cast<std::size_t>(above - cycles.begin());
    const float span = cycles[i] - cycles[i - 1];
    return mix(gone[i - 1], gone[i], span > 1e-7f ? (cycle - cycles[i - 1]) / span : 0);
}

float Walker::where(float cycle) const { return track_ ? track_->where(cycle) : cycle * beast_->stride * size_; }

float Walker::contact(float cycle) const {
    const float walk = beast_->stride * size_, stride = std::max(where(cycle + 0.5f) - where(cycle - 0.5f), 0.1f);
    return std::clamp(beast_->duty * walk / stride, 0.18f, beast_->duty);
}

Walker::Walker(std::shared_ptr<const Beast> beast, Route route, const nvmen::procedural::Heightfield *ground, float size, std::uint32_t seed)
    : beast_(std::move(beast)), route_(std::move(route)), ground_(ground), size_(size), shift_(nvmen::procedural::unit(nvmen::procedural::hash(static_cast<int>(seed), 7, 3))),
      joints_(beast_->bones.size()), soles_(beast_->legs.size()) {}

float Walker::floor(Vec2 at) const { return ground_ ? ground_->sample(at) : 0; }

void Walker::put(int bone, Quat turn, Vec3 to) {
    const auto k = static_cast<std::size_t>(bone);
    joints_[k] = {turn, beast_->bones[k].head, to};
}

void Walker::put(int bone, Quat turn) {
    const auto k = static_cast<std::size_t>(bone);
    put(bone, turn, place(beast_->bones[k].parent, beast_->bones[k].head));
}

Vec3 Walker::place(int bone, Vec3 bind) const {
    const Joint &j = joints_[static_cast<std::size_t>(bone)];
    return j.to + j.turn.rotate((bind - j.from) * size_);
}

Vec3 Walker::print(const Leg &leg, float distance) const {
    const float along = distance + leg.ball.z * size_, heading = route_.heading(along);
    const Vec2 middle = route_.at(along);
    const float out = leg.ball.x * size_ * 0.86f;
    const Vec2 at{middle.x + std::cos(heading) * out, middle.y - std::sin(heading) * out};
    return {at.x, floor(at) + leg.ball.y * size_, at.y};
}

void Walker::stand(const Leg &leg, const Bearing &bearing, float live) {
    const Beast &b = *beast_;
    const float u = bearing.cycle + leg.phase + shift_, k = std::floor(u), f = u - k, duty = contact(k - leg.phase - shift_ + 0.4f);
    const auto planted = [&](float cycle) { return where(cycle - leg.phase - shift_ + contact(cycle - leg.phase - shift_ + 0.4f) * 0.5f); };
    const float hurry = std::clamp(bearing.speed / (b.pace * size_) - 1.3f, 0.0f, 1.5f);
    const float peak = (b.legs.size() > 2 ? 0.55f : 0.85f) * mix(0.25f, 1.0f, live);
    Vec3 ball = print(leg, planted(k));
    float pitch = 0, curl = 0, turned = route_.heading(planted(k) + leg.ball.z * size_);
    if (f < duty) {
        pitch = peak * 0.5f * smooth(0.62f, 1.0f, f / duty);
    } else {
        const float t = (f - duty) / (1 - duty), eased = smooth(0.0f, 1.0f, t);
        const Vec3 next = print(leg, planted(k + 1));
        ball = lerp(ball, next, eased);
        ball.y += b.lift * size_ * live * (1 + 0.8f * hurry) * std::pow(std::sin(nvmen::kPi * std::pow(t, 0.8f)), 1.2f);
        pitch = t < 0.3f ? peak * mix(0.5f, 1.0f, smooth(0.0f, 0.3f, t)) : peak * (1 - smooth(0.3f, 0.96f, t));
        curl = pitch * 0.9f * std::sin(nvmen::kPi * t);
        turned = mix(turned, turned + std::remainder(route_.heading(planted(k + 1) + leg.ball.z * size_) - turned, 2 * nvmen::kPi), eased);
    }
    const Quat yaw = about('y', turned), footing = yaw * about('x', pitch);
    Vec3 ankle = ball + footing.rotate((leg.ankle - leg.ball) * size_);
    const int parent = b.bones[static_cast<std::size_t>(leg.upper)].parent;
    const Vec3 hip = place(parent, leg.hip);
    const float upper = length(leg.knee - leg.hip) * size_, lower = length(leg.ankle - leg.knee) * size_, reach = (upper + lower) * 0.998f;
    Vec3 line = ankle - hip;
    float far = length(line);
    strain_ = std::max(strain_, far - reach);
    if (far > reach) {
        const Vec3 pull = line * ((reach - far) / far);
        ankle += pull;
        ball += pull;
        line = ankle - hip;
        far = reach;
    }
    const Vec3 axis = line / far, bound = normalize(leg.ankle - leg.hip), offset = leg.knee - leg.hip;
    const Vec3 bend = normalize(offset - bound * dot(offset, bound));
    const Quat facing = joints_[static_cast<std::size_t>(parent)].turn;
    Vec3 pole = slerp(facing, yaw, 0.5f).rotate(bend);
    pole = normalize(pole - axis * dot(pole, axis));
    const float c = std::clamp((upper * upper + far * far - lower * lower) / (2 * upper * far), -1.0f, 1.0f);
    const Vec3 knee = hip + axis * (upper * c) + pole * (upper * std::sqrt(1 - c * c));
    put(leg.upper, align(normalize(leg.knee - leg.hip), bend, normalize(knee - hip), pole), hip);
    put(leg.lower, align(normalize(leg.ankle - leg.knee), bend, normalize(ankle - knee), pole), knee);
    put(leg.foot, footing, ankle);
    put(leg.toes, yaw * about('x', curl), ball);
    soles_[static_cast<std::size_t>(&leg - b.legs.data())] = ball - Vec3{0, leg.ball.y * size_, 0};
}

void Walker::pose(const Bearing &bearing) {
    const Beast &b = *beast_;
    const bool four = b.legs.size() > 2;
    const float live = std::clamp(bearing.speed / (b.pace * size_ * 0.6f), 0.0f, 1.0f), stride = b.stride * size_;
    const float hurry = std::clamp(bearing.speed / (b.pace * size_) - 1.3f, 0.0f, 1.5f);
    const float beat = 2 * nvmen::kPi * (bearing.cycle + shift_), t = bearing.time + shift_ * 40;
    const float breath = std::sin(t * (four ? 0.75f : 1.15f)), idle = 1 - 0.7f * live;
    strain_ = 0;
    const Vec2 here = route_.at(bearing.distance);
    float ahead = 1.0f, tilt = 0;
    if (four) {
        for (const Leg &leg : b.legs)
            if (leg.front) ahead = leg.hip.z * size_;
        tilt = -std::atan2(floor(route_.at(bearing.distance + ahead)) - floor(here), ahead);
    }
    float base = 0;
    for (float z : {-0.4f, 0.0f, 0.4f}) base += floor(route_.at(bearing.distance + z * stride)) / 3;
    const float height = b.bones[static_cast<std::size_t>(b.hips)].head.y;
    const float bob = height * (four ? 0.006f : 0.016f) * live * (1 + 1.1f * hurry) * std::cos(2 * beat + 0.6f), sway = height * (four ? 0.011f : 0.018f) * live * std::sin(beat);
    const float drop = height * (0.012f + (four ? 0.032f : 0.02f) * live + 0.045f * hurry + 0.09f * bearing.crouch) - height * 0.0025f * breath;
    const float course = route_.heading(bearing.distance);
    const Vec3 across{std::cos(course), 0, -std::sin(course)};
    const float roll = (four ? 0.022f : 0.045f) * live * std::sin(beat) + 0.006f * std::sin(t * 0.31f) * idle, twist = (four ? 0.03f : 0.075f) * live * std::sin(beat + 0.5f);
    const Vec3 middle = Vec3{here.x, base + (height + bob - drop) * size_, here.y} + across * (sway * size_);
    put(b.hips, about('y', course + twist) * about('x', tilt + 0.05f * bearing.crouch) * about('z', roll), middle);
    const auto along = [&](int bone, float reach) { return route_.heading(bearing.distance + b.bones[static_cast<std::size_t>(bone)].head.z * size_ * reach); };
    const auto spine = static_cast<float>(b.spine.size());
    for (std::size_t k = 0; k < b.spine.size(); ++k) {
        const float s = static_cast<float>(k + 1) / spine;
        put(b.spine[k], about('y', along(b.spine[k], 1) + twist * (1 - 1.7f * s)) * about('x', tilt + 0.012f * breath * s - 0.05f * bearing.lean * s) * about('z', roll * (1 - 1.5f * s)));
    }
    const auto neck = static_cast<float>(b.neck.size());
    const float nod = (four ? 0.016f : 0.04f) * live * std::sin(2 * beat + 1.4f) + 0.018f * std::sin(t * 0.43f) * idle, wander = 0.05f * std::sin(t * 0.27f + 1) * idle;
    for (std::size_t k = 0; k < b.neck.size(); ++k) {
        const float s = static_cast<float>(k + 1) / neck;
        put(b.neck[k], about('y', along(b.neck[k], 1) - twist * 0.6f + (bearing.look * 0.72f + wander) * s) * about('x', tilt * (1 - s) + nod * s + bearing.bow * smooth(-0.25f, 0.8f, s) - 0.1f * bearing.lean * s) *
                           about('z', -0.12f * bearing.look * s));
    }
    put(b.head, about('y', along(b.neck.back(), 1) + bearing.look + wander * 1.4f) * about('x', nod * 0.4f + bearing.bow * (four ? 0.55f : 0.8f) - 0.16f * bearing.jaw * (four ? 0.3f : 1.0f)) * about('z', -0.16f * bearing.look));
    put(b.jaw, joints_[static_cast<std::size_t>(b.head)].turn * about('x', 0.62f * bearing.jaw + 0.02f + 0.012f * breath));
    const auto tail = static_cast<float>(b.tail.size());
    for (std::size_t k = 0; k < b.tail.size(); ++k) {
        const float s = static_cast<float>(k + 1) / tail;
        const float swing = (four ? 0.09f : 0.16f) * live * std::sin(beat - 0.8f - 2.6f * s) * s + 0.17f * s * idle * std::sin(t * 0.37f - 1.9f * s) + 0.5f * s * bearing.alarm * std::sin(t * 2.3f - 1.6f * s);
        const float lift = -(0.02f * live * std::sin(2 * beat - 2.2f * s) + 0.03f * std::sin(t * 0.29f - s) + 0.10f * bearing.alarm) * s + 0.6f * tilt * (1 - s);
        put(b.tail[k], about('y', along(b.tail[k], 1) + twist * (1 - s) + swing) * about('x', lift) * about('z', roll * (1 - s)));
    }
    for (std::size_t k = 0; k < b.bones.size(); ++k) {
        const std::string &name = b.bones[k].name;
        if (four || (name != "arm" && name != "forearm" && name != "hand")) continue;
        const float side = b.bones[k].head.x > 0 ? 1.0f : -1.0f;
        put(static_cast<int>(k), joints_[static_cast<std::size_t>(b.bones[k].parent)].turn * about('x', 0.07f * live * std::sin(beat + (side > 0 ? 0 : nvmen::kPi)) + 0.03f * breath));
    }
    for (const Leg &leg : b.legs) stand(leg, bearing, live);
}

void Walker::skin(nvmen::render::MeshData &soft, nvmen::render::MeshData &hard) const {
    wear(beast_->skin, soft);
    wear(beast_->hard, hard);
}

void Walker::wear(const Skinned &from, nvmen::render::MeshData &out) const {
    struct Turned {
        float m[12];
    };
    std::vector<Turned> turned(joints_.size());
    for (std::size_t k = 0; k < joints_.size(); ++k) {
        const Joint &j = joints_[k];
        const Vec3 x = j.turn.rotate({1, 0, 0}), y = j.turn.rotate({0, 1, 0}), z = j.turn.rotate({0, 0, 1}), to = j.to - j.turn.rotate(j.from * size_);
        turned[k] = {{x.x, y.x, z.x, to.x, x.y, y.y, z.y, to.y, x.z, y.z, z.z, to.z}};
    }
    const nvmen::render::MeshData &rest = from.mesh;
    if (out.vertices.size() != rest.vertices.size()) out = rest;
    const bool surfaced = rest.hasSurface();
    const std::size_t count = rest.vertexCount();
    nvmen::JobSystem::engine().parallelFor(0, count, 4096, [&](std::size_t first, std::size_t last) {
        for (std::size_t i = first; i < last; ++i) {
            const Weights &w = from.weights[i];
            float m[12] = {};
            for (std::size_t k = 0; k < 4; ++k) {
                if (w.amounts[k] <= 0) break;
                const float *t = turned[w.bones[k]].m;
                for (int e = 0; e < 12; ++e) m[e] += w.amounts[k] * t[e];
            }
            const float *in = rest.vertices.data() + i * nvmen::render::kVertexFloats;
            float *to = out.vertices.data() + i * nvmen::render::kVertexFloats;
            const float px = in[0] * size_, py = in[1] * size_, pz = in[2] * size_;
            to[0] = m[0] * px + m[1] * py + m[2] * pz + m[3];
            to[1] = m[4] * px + m[5] * py + m[6] * pz + m[7];
            to[2] = m[8] * px + m[9] * py + m[10] * pz + m[11];
            const auto direct = [&m](const float *a, float *b) {
                const float x = m[0] * a[0] + m[1] * a[1] + m[2] * a[2], y = m[4] * a[0] + m[5] * a[1] + m[6] * a[2], z = m[8] * a[0] + m[9] * a[1] + m[10] * a[2];
                const float scale = 1 / std::sqrt(std::max(x * x + y * y + z * z, 1e-12f));
                b[0] = x * scale;
                b[1] = y * scale;
                b[2] = z * scale;
            };
            direct(in + 3, to + 3);
            if (surfaced) direct(rest.surface.data() + i * nvmen::render::kSurfaceFloats + 2, out.surface.data() + i * nvmen::render::kSurfaceFloats + 2);
        }
    });
    nvmen::Bounds3 box;
    for (std::size_t i = 0; i < count; i += 7) box.include(Vec3{out.vertices[i * nvmen::render::kVertexFloats], out.vertices[i * nvmen::render::kVertexFloats + 1], out.vertices[i * nvmen::render::kVertexFloats + 2]});
    const Vec3 pad{0.2f, 0.2f, 0.2f};
    out.bounds.lower = box.lower - pad;
    out.bounds.upper = box.upper + pad;
}

std::vector<Step> Walker::footfalls(float before, float after) const {
    std::vector<Step> out;
    const Beast &b = *beast_;
    for (std::size_t k = 0; k < b.legs.size(); ++k) {
        const float was = std::floor(before + b.legs[k].phase + shift_), now = std::floor(after + b.legs[k].phase + shift_);
        if (now > was && now - was < 3) out.push_back({static_cast<int>(k), print(b.legs[k], where(now - b.legs[k].phase - shift_ + contact(now - b.legs[k].phase - shift_ + 0.4f) * 0.5f))});
    }
    return out;
}

}
