#pragma once

#include "math.hpp"

#include <cstdint>

namespace numen::effects {

inline constexpr int kAuroraFloats = 48;
inline constexpr int kMaxCurtains = 4;

struct Aurora {
    Vec2 centre;
    float heading = 0.3f;
    float bottom = 9000;
    float top = 26000;
    float reach = 70000;
    int curtains = 3;
    float spacing = 5000;
    float width = 260;
    float sway = 3200;
    float waviness = 1.0f / 9000;
    float fold = 900;
    float foldScale = 1.0f / 2600;
    float drift = 0.04f;
    float rayScale = 1.0f / 160;
    float raySpeed = 0.25f;
    float decay = 2.4f;
    float brightness = 1;
    float pulse = 0.35f;
    Vec3 low{0.12f, 1.0f, 0.35f};
    Vec3 high{0.75f, 0.12f, 0.45f};
    Vec3 fringe{0.9f, 0.2f, 0.55f};
    int steps = 40;
    std::uint32_t seed = 1;
};

float curtainAcross(const Aurora &aurora, int curtain, float along, float time);
float sheetDistance(const Aurora &aurora, int curtain, Vec3 p, float time);
Vec3 emission(const Aurora &aurora, Vec3 p, float time);
Vec3 radiance(const Aurora &aurora, const Ray &ray, float time);
void pack(const Aurora &aurora, float *out);

}
