#pragma once

#include "math.hpp"

#include <cstdint>

namespace numen::effects {

inline constexpr int kAuroraFloats = 48;
inline constexpr int kMaxCurtains = 4;

struct Aurora {
    Vec2 centre;
    float heading = 0.3f;
    float bottom = 95000;
    float top = 330000;
    float reach = 900000;
    int curtains = 3;
    float spacing = 74000;
    float width = 2600;
    float haze = 17000;
    float sway = 46000;
    float waviness = 1.0f / 88000;
    float fold = 21000;
    float foldScale = 1.0f / 52000;
    float drift = 0.045f;
    float rayScale = 1.0f / 3400;
    float raySpeed = 0.35f;
    float decay = 7.5f;
    float brightness = 1;
    float pulse = 0.35f;
    Vec3 low{0.2f, 1.0f, 0.3f};
    Vec3 high{0.85f, 0.08f, 0.2f};
    Vec3 fringe{0.62f, 0.16f, 0.85f};
    int steps = 110;
    std::uint32_t seed = 1;
};

float curtainAcross(const Aurora &aurora, int curtain, float along, float time);
Vec2 folded(const Aurora &aurora, Vec2 place, float time);
float sheetDistance(const Aurora &aurora, int curtain, Vec3 p, float time);
Vec3 emission(const Aurora &aurora, Vec3 p, float time);
Vec3 radiance(const Aurora &aurora, const Ray &ray, float time);
void pack(const Aurora &aurora, float *out);

}
