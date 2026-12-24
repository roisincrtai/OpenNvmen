#include "audio/spatial.hpp"

#include <algorithm>
#include <cmath>

namespace numen::audio {

float attenuation(Attenuation model, float distance, float minDistance, float maxDistance, float rolloff) {
    const float low = std::max(minDistance, 1e-4f);
    const float high = std::max(maxDistance, low);
    const float d = std::clamp(distance, low, high);
    switch (model) {
    case Attenuation::None: return 1.0f;
    case Attenuation::Inverse: return low / (low + rolloff * (d - low));
    case Attenuation::Linear:
        if (high <= low) return 1.0f;
        return std::clamp(1.0f - rolloff * (d - low) / (high - low), 0.0f, 1.0f);
    case Attenuation::Exponential: return std::pow(d / low, -rolloff);
    case Attenuation::Curve: return 1.0f;
    }
    return 1.0f;
}

PanGains equalPower(float pan) {
    const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * (kPi / 4.0f);
    if (pan <= -1.0f) return {1.0f, 0.0f};
    if (pan >= 1.0f) return {0.0f, 1.0f};
    return {std::cos(angle), std::sin(angle)};
}

float panOf(const Listener &listener, Vec3 position) {
    const Vec3 offset = position - listener.position;
    const float distance = length(offset);
    if (distance < 1e-6f) return 0.0f;
    const Vec3 right = normalize(cross(normalize(listener.forward), normalize(listener.up)));
    return std::clamp(dot(offset, right) / distance, -1.0f, 1.0f);
}

float dopplerPitch(const Listener &listener, const Emitter &emitter, float speedOfSound) {
    if (emitter.doppler <= 0.0f) return 1.0f;
    const Vec3 toListener = listener.position - emitter.position;
    const float distance = length(toListener);
    if (distance < 1e-6f) return 1.0f;
    const Vec3 direction = toListener / distance;
    const float limit = speedOfSound / emitter.doppler * 0.99f;
    const float listenerSpeed = std::min(dot(listener.velocity, direction), limit);
    const float emitterSpeed = std::min(dot(emitter.velocity, direction), limit);
    const float pitch = (speedOfSound - emitter.doppler * listenerSpeed) / (speedOfSound - emitter.doppler * emitterSpeed);
    return std::clamp(pitch, 0.125f, 8.0f);
}

float occlusionCutoff(float occlusion) {
    const float o = std::clamp(occlusion, 0.0f, 1.0f);
    if (o <= 0.0f) return 0.0f;
    return kOpenCutoff * std::pow(kClosedCutoff / kOpenCutoff, o);
}

Placement place(const Listener &listener, const Emitter &emitter, float speedOfSound) {
    Placement out;
    const Vec3 heard = heardFrom(emitter, listener.position);
    const float distance = length(heard - listener.position);
    out.heard = heard;
    out.distance = distance;
    out.gain = emitter.model == Attenuation::Curve ? curveGain(emitter, distance)
                                                   : attenuation(emitter.model, distance, emitter.minDistance, emitter.maxDistance, emitter.rolloff);
    out.gain *= coneGain(emitter, listener.position);
    out.spread = std::max(std::clamp(emitter.spread, 0.0f, 1.0f), spreadOf(emitter, listener.position));
    out.pan = spreadPan(panOf(listener, heard), out.spread);
    Emitter at = emitter;
    at.position = heard;
    out.pitch = dopplerPitch(listener, at, speedOfSound);
    out.cutoff = occlusionCutoff(emitter.occlusion);
    const float air = airCutoff(distance, emitter.air);
    if (air > 0.0f && (out.cutoff <= 0.0f || air < out.cutoff)) out.cutoff = air;
    if (emitter.delay) {
        const Vec3 toward = distance > 1e-6f ? (listener.position - heard) / distance : Vec3{};
        const float limit = 0.9f * speedOfSound;
        const float closing = std::clamp(dot(emitter.velocity, toward) * std::max(emitter.doppler, 0.0f), -limit, limit);
        out.delay = speedOfSound > 0.0f ? distance / (speedOfSound - closing) : 0.0f;
    }
    return out;
}

float zoneWeight(const ReverbZone &zone, Vec3 position) {
    const float d = length(position - zone.centre);
    if (d <= zone.inner) return 1.0f;
    if (d >= zone.outer || zone.outer <= zone.inner) return 0.0f;
    const float t = (zone.outer - d) / (zone.outer - zone.inner);
    return t * t * (3.0f - 2.0f * t);
}

ReverbSettings blendZones(std::span<const ReverbZone> zones, Vec3 position, const ReverbSettings &outside) {
    float total = 0.0f;
    ReverbSettings sum{0, 0, 0, 0, 0, 0, 0, 0};
    for (const auto &zone : zones) {
        const float w = zoneWeight(zone, position);
        if (w <= 0.0f) continue;
        total += w;
        sum.size += zone.settings.size * w;
        sum.decay += zone.settings.decay * w;
        sum.damping += zone.settings.damping * w;
        sum.preDelay += zone.settings.preDelay * w;
        sum.wet += zone.settings.wet * w;
        sum.diffusion += zone.settings.diffusion * w;
        sum.drift += zone.settings.drift * w;
        sum.lowCut += zone.settings.lowCut * w;
    }
    if (total <= 0.0f) return outside;
    const ReverbSettings mean{sum.size / total, sum.decay / total, sum.damping / total, sum.preDelay / total, sum.wet / total,
                              sum.diffusion / total, sum.drift / total, sum.lowCut / total};
    return ReverbSettings::lerp(outside, mean, std::min(total, 1.0f));
}

float curveGain(const Emitter &emitter, float distance) {
    const int count = std::clamp(emitter.curveCount, 0, kCurvePoints);
    if (count == 0) return 1.0f;
    if (distance <= emitter.curveDistance[0]) return std::max(emitter.curveGain[0], 0.0f);
    for (int i = 1; i < count; ++i) {
        const auto k = static_cast<std::size_t>(i);
        const float d0 = emitter.curveDistance[k - 1], d1 = emitter.curveDistance[k];
        if (distance <= d1) {
            const float t = d1 > d0 ? (distance - d0) / (d1 - d0) : 1.0f;
            return std::max(emitter.curveGain[k - 1] + (emitter.curveGain[k] - emitter.curveGain[k - 1]) * t, 0.0f);
        }
    }
    return std::max(emitter.curveGain[static_cast<std::size_t>(count - 1)], 0.0f);
}

float angleBetween(Vec3 a, Vec3 b) {
    const float la = length(a), lb = length(b);
    if (la < 1e-9f || lb < 1e-9f) return 0.0f;
    return std::acos(std::clamp(dot(a, b) / (la * lb), -1.0f, 1.0f));
}

float coneGain(const Emitter &emitter, Vec3 listener) {
    if (length(emitter.facing) < 1e-9f) return 1.0f;
    const float inner = std::clamp(emitter.innerAngle, 0.0f, 2.0f * kPi) * 0.5f;
    const float outer = std::clamp(std::max(emitter.outerAngle, emitter.innerAngle), 0.0f, 2.0f * kPi) * 0.5f;
    const float angle = angleBetween(emitter.facing, listener - emitter.position);
    if (angle <= inner) return 1.0f;
    if (angle >= outer || outer <= inner) return std::max(emitter.outerGain, 0.0f);
    const float t = (angle - inner) / (outer - inner);
    return 1.0f + (std::max(emitter.outerGain, 0.0f) - 1.0f) * t;
}

float airLoss(float distance, float frequency, float amount) {
    if (amount <= 0.0f || distance <= 0.0f) return 0.0f;
    return kAirAbsorption * amount * frequency * frequency * distance;
}

float airCutoff(float distance, float amount) {
    if (amount <= 0.0f || distance <= 0.0f) return 0.0f;
    const float f = std::sqrt(3.0f / (kAirAbsorption * amount * distance));
    if (f >= kOpenCutoff) return 0.0f;
    return std::max(f, 40.0f);
}

float arrival(float distance, float speedOfSound) { return speedOfSound > 0.0f ? std::max(distance, 0.0f) / speedOfSound : 0.0f; }

Vec3 nearestOnSegment(Vec3 a, Vec3 b, Vec3 point) {
    const Vec3 ab = b - a;
    const float span = dot(ab, ab);
    if (span < 1e-12f) return a;
    return a + ab * std::clamp(dot(point - a, ab) / span, 0.0f, 1.0f);
}

Vec3 nearestOnArea(Vec3 centre, Vec3 u, Vec3 v, Vec3 point) {
    const Vec3 d = point - centre;
    const float uu = dot(u, u), vv = dot(v, v);
    const float s = uu > 1e-12f ? std::clamp(dot(d, u) / uu, -1.0f, 1.0f) : 0.0f;
    const float t = vv > 1e-12f ? std::clamp(dot(d, v) / vv, -1.0f, 1.0f) : 0.0f;
    return centre + u * s + v * t;
}

Vec3 heardFrom(const Emitter &emitter, Vec3 listener) {
    switch (emitter.shape) {
    case Shape::Point: return emitter.position;
    case Shape::Line: return nearestOnSegment(emitter.position - emitter.extentU, emitter.position + emitter.extentU, listener);
    case Shape::Area: return nearestOnArea(emitter.position, emitter.extentU, emitter.extentV, listener);
    }
    return emitter.position;
}

float spreadOf(const Emitter &emitter, Vec3 listener) {
    switch (emitter.shape) {
    case Shape::Point: return 0.0f;
    case Shape::Line: {
        const Vec3 a = emitter.position - emitter.extentU - listener, b = emitter.position + emitter.extentU - listener;
        if (length(a) < 1e-6f || length(b) < 1e-6f) return 0.5f;
        return std::clamp(angleBetween(a, b) / kPi, 0.0f, 1.0f);
    }
    case Shape::Area: {
        const Vec3 c = emitter.position - listener, u = emitter.extentU, v = emitter.extentV;
        if (length(heardFrom(emitter, listener) - listener) < 1e-3f) return 1.0f;
        const float one = angleBetween(c + u + v, c - u - v), two = angleBetween(c + u - v, c - u + v);
        return std::clamp(std::max(one, two) / kPi, 0.0f, 1.0f);
    }
    }
    return 0.0f;
}

float spreadOfPath(std::span<const Vec3> points, Vec3 listener) {
    if (points.size() < 2) return 0.0f;
    Vec3 mean;
    for (Vec3 p : points) mean += normalize(p - listener);
    if (length(mean) < 1e-3f * static_cast<float>(points.size())) return 1.0f;
    float widest = 0.0f;
    for (Vec3 p : points) widest = std::max(widest, angleBetween(mean, p - listener));
    return std::clamp(2.0f * widest / kPi, 0.0f, 1.0f);
}

PanGains spreadPan(float pan, float spread) { return equalPower(std::clamp(pan, -1.0f, 1.0f) * (1.0f - std::clamp(spread, 0.0f, 1.0f))); }

int roomOf(std::span<const ReverbZone> zones, Vec3 position) {
    int best = -1;
    float weight = 0.0f;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        const ReverbZone &z = zones[i];
        if (z.room.x <= 0.0f && z.room.y <= 0.0f && z.room.z <= 0.0f) continue;
        const float w = zoneWeight(z, position);
        if (w > weight) {
            weight = w;
            best = static_cast<int>(i);
        }
    }
    return best;
}

int reflections(const ReverbZone &zone, float weight, Vec3 listener, Vec3 source, float speedOfSound, std::array<Reflection, kReflections> &out) {
    if (weight <= 0.0f || speedOfSound <= 0.0f) return 0;
    const float direct = std::max(length(source - listener), 1.0f);
    const float reflect = std::clamp(zone.reflectivity, 0.0f, 1.0f) * std::min(weight, 1.0f);
    const std::array<float, 3> centre{zone.centre.x, zone.centre.y, zone.centre.z};
    const std::array<float, 3> half{zone.room.x, zone.room.y, zone.room.z};
    const std::array<float, 3> from{source.x, source.y, source.z};
    int count = 0;
    for (int axis = 0; axis < 3; ++axis) {
        const auto a = static_cast<std::size_t>(axis);
        if (half[a] <= 0.0f) continue;
        for (float side : {-1.0f, 1.0f}) {
            const float wall = centre[a] + side * half[a];
            std::array<float, 3> image = from;
            image[a] = 2.0f * wall - from[a];
            const Vec3 at{image[0], image[1], image[2]};
            const float path = std::max(length(at - listener), direct);
            Reflection &r = out[static_cast<std::size_t>(count++)];
            r.image = at;
            r.delay = path / speedOfSound;
            r.gain = reflect * direct / path;
        }
    }
    return count;
}

}
