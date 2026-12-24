#pragma once

#include "math.hpp"

namespace numen::render {

struct Sun {
    float azimuth = 0;
    float elevation = 0.6f;
    Vec3 direction() const;
};

struct Atmosphere {
    float turbidity = 2.5f;
    float brightness = 1;
    float sunIntensity = 6;
    float discRadius = 0.0093f;
    float discBrightness = 60;
    float horizonSharpness = 5;
    float glow = 0.18f;
    float glowFocus = 0.8f;
    Vec3 tint{1, 1, 1};
};

struct Daylight {
    Vec3 sunRadiance;
    Vec3 zenith;
    Vec3 horizon;
    Vec3 ground;
};

struct Fog {
    float density = 0.00008f;
    float falloff = 0.0009f;
    float baseHeight = 0;
    float sunScatter = 0.6f;
};

struct Clouds {
    float coverage = 0.45f;
    float altitude = 1600;
    float scale = 1.0f / 2600;
    float shadow = 0.65f;
    Vec2 wind{14, 5};
    float density = 1;
    float brightness = 1;
};

struct Shadows {
    bool enabled = true;
    float radius = 500;
    float depth = 6000;
    float bias = 0.0015f;
    float normalOffset = 1.5f;
    int size = 2048;
};

struct Tone {
    float exposure = 1;
    float ambient = 1;
};

struct Environment {
    Sun sun;
    Atmosphere atmosphere;
    Fog fog;
    Clouds clouds;
    Shadows shadows;
    Tone tone;
};

float airMass(float elevation);
Vec3 transmittance(float elevation, float turbidity);
Daylight daylightFor(const Sun &sun, const Atmosphere &atmosphere);

Vec3 skyRadiance(const Environment &environment, Vec3 direction, bool disc);
float fogTransmittance(const Fog &fog, Vec3 eye, Vec3 point);
Vec3 toneMap(Vec3 colour);
float encodeSrgb(float linear);
Vec3 encodeSrgb(Vec3 linear);

}
