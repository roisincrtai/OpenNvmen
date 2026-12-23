#pragma once

#include "audio/dsp.hpp"
#include "math.hpp"

#include <span>

namespace numen::audio {

enum class Attenuation { None, Inverse, Linear, Exponential };

struct Listener {
    Vec3 position;
    Vec3 velocity;
    Vec3 forward{0, 0, -1};
    Vec3 up{0, 1, 0};
};

struct Emitter {
    bool enabled = false;
    Vec3 position;
    Vec3 velocity;
    Attenuation model = Attenuation::Inverse;
    float minDistance = 1.0f;
    float maxDistance = 100.0f;
    float rolloff = 1.0f;
    float occlusion = 0.0f;
    float doppler = 1.0f;
};

struct PanGains {
    float left = 0;
    float right = 0;
};

struct Placement {
    float gain = 1;
    PanGains pan;
    float pitch = 1;
    float cutoff = 0;
};

struct ReverbZone {
    Vec3 centre;
    float inner = 5;
    float outer = 10;
    ReverbSettings settings;
};

constexpr float kSpeedOfSound = 343.3f;
constexpr float kOpenCutoff = 20000.0f;
constexpr float kClosedCutoff = 500.0f;

float attenuation(Attenuation model, float distance, float minDistance, float maxDistance, float rolloff);
PanGains equalPower(float pan);
float panOf(const Listener &listener, Vec3 position);
float dopplerPitch(const Listener &listener, const Emitter &emitter, float speedOfSound = kSpeedOfSound);
float occlusionCutoff(float occlusion);
Placement place(const Listener &listener, const Emitter &emitter, float speedOfSound = kSpeedOfSound);
float zoneWeight(const ReverbZone &zone, Vec3 position);
ReverbSettings blendZones(std::span<const ReverbZone> zones, Vec3 position, const ReverbSettings &outside);

}
