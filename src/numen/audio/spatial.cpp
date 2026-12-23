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
    const float distance = length(emitter.position - listener.position);
    out.gain = attenuation(emitter.model, distance, emitter.minDistance, emitter.maxDistance, emitter.rolloff);
    out.pan = equalPower(panOf(listener, emitter.position));
    out.pitch = dopplerPitch(listener, emitter, speedOfSound);
    out.cutoff = occlusionCutoff(emitter.occlusion);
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
    ReverbSettings sum{0, 0, 0, 0, 0, 0};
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
    }
    if (total <= 0.0f) return outside;
    const ReverbSettings mean{sum.size / total, sum.decay / total, sum.damping / total, sum.preDelay / total, sum.wet / total,
                              sum.diffusion / total};
    return ReverbSettings::lerp(outside, mean, std::min(total, 1.0f));
}

}
