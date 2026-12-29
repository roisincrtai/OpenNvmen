#pragma once

#include "audio/dsp.hpp"
#include "math.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace nvmen::audio {

enum class Attenuation { None, Inverse, Linear, Exponential, Curve };
enum class Shape : std::uint8_t { Point, Line, Area };
enum class Rendering : std::uint8_t { Stereo, Binaural };

constexpr int kCurvePoints = 8;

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
    Shape shape = Shape::Point;
    Vec3 extentU;
    Vec3 extentV;
    float spread = 0.0f;
    bool delay = false;
    bool walls = true;
    float air = 0.0f;
    Vec3 facing;
    float innerAngle = 2.0f * kPi;
    float outerAngle = 2.0f * kPi;
    float outerGain = 1.0f;
    int curveCount = 0;
    std::array<float, kCurvePoints> curveDistance{};
    std::array<float, kCurvePoints> curveGain{};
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
    float distance = 0;
    float delay = 0;
    float spread = 0;
    Vec3 heard;
};

struct ReverbZone {
    Vec3 centre;
    float inner = 5;
    float outer = 10;
    ReverbSettings settings;
    Vec3 room;
    float reflectivity = 0.6f;
};

struct Reflection {
    float delay = 0;
    float gain = 0;
    Vec3 image;
};

constexpr int kReflections = 6;

constexpr float kSpeedOfSound = 343.3f;
constexpr float kOpenCutoff = 20000.0f;
constexpr float kClosedCutoff = 500.0f;
constexpr float kAirAbsorption = 1.5e-9f;

float attenuation(Attenuation model, float distance, float minDistance, float maxDistance, float rolloff);
PanGains equalPower(float pan);
float panOf(const Listener &listener, Vec3 position);
float dopplerPitch(const Listener &listener, const Emitter &emitter, float speedOfSound = kSpeedOfSound);
float occlusionCutoff(float occlusion);
Placement place(const Listener &listener, const Emitter &emitter, float speedOfSound = kSpeedOfSound);
float zoneWeight(const ReverbZone &zone, Vec3 position);
ReverbSettings blendZones(std::span<const ReverbZone> zones, Vec3 position, const ReverbSettings &outside);

float curveGain(const Emitter &emitter, float distance);
float coneGain(const Emitter &emitter, Vec3 listener);
float airCutoff(float distance, float amount);
float airLoss(float distance, float frequency, float amount);
float arrival(float distance, float speedOfSound = kSpeedOfSound);
Vec3 nearestOnSegment(Vec3 a, Vec3 b, Vec3 point);
Vec3 nearestOnArea(Vec3 centre, Vec3 u, Vec3 v, Vec3 point);
Vec3 heardFrom(const Emitter &emitter, Vec3 listener);
float angleBetween(Vec3 a, Vec3 b);
float spreadOf(const Emitter &emitter, Vec3 listener);
float spreadOfPath(std::span<const Vec3> points, Vec3 listener);
PanGains spreadPan(float pan, float spread);
int roomOf(std::span<const ReverbZone> zones, Vec3 position);
int reflections(const ReverbZone &zone, float weight, Vec3 listener, Vec3 source, float speedOfSound, std::array<Reflection, kReflections> &out);

}
