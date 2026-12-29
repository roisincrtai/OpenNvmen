#pragma once

#include "camera.hpp"
#include "light.hpp"
#include "mesh.hpp"
#include "rendering.hpp"
#include "waves.hpp"

#include <cstdint>
#include <vector>

namespace nvmen::render {

inline constexpr int kMaxWaves = 32;
inline constexpr int kMaxBodies = 16;
inline constexpr int kFrameFloats = kBaseFrameFloats + kRenderingFloats;
static_assert(kBaseFrameFloats == 124 + kMaxBodies * 4 + kMaxWaves * 8);
inline constexpr int kDrawFloats = 88;
inline constexpr int kPreviousModelOffset = 68;

struct Body {
    Vec2 position;
    float radius = 1;
    float strength = 0;
};

struct WaterLook {
    float level = 0;
    bool planarReflection = false;
    Vec3 scatter{0.002f, 0.013f, 0.026f};
    Vec3 subsurface{0.006f, 0.034f, 0.046f};
    Vec3 absorption{0.45f, 0.09f, 0.06f};
    float roughness = 0.06f;
    float ripple = 0;
    float rippleScale = 0.8f;
    float foam = 1;
    float shoreFoam = 0.6f;
    float refraction = 0.04f;
    float flow = 0.35f;
    float rain = 0;
    float rainStrength = 0.6f;
    float rainScale = 1;
    float rainRadius = 0;
    Vec2 rainCentre;
    float rainHeavy = 0;
    float gusts = 0;
    float gustScale = 0.012f;
    Vec2 wind{3, 1};
    int displacedWaves = 8;
    std::vector<procedural::Wave> waves;
    std::vector<Body> bodies;

    void setBody(int index, Vec2 position, float radius, float strength);
    void setImpact(int index, Vec2 position, float age, float strength);
};

struct View {
    Camera camera;
    int width = 1;
    int height = 1;
    ClipDepth depth = ClipDepth::ZeroToOne;
    float ySign = 1;
};

Mat4 lightViewProjection(const Environment &environment, const Camera &camera, ClipDepth depth);
void packFrame(const View &view, const Environment &environment, const WaterLook &water, float time, bool reflection, float *out);
inline constexpr int kCarryFloats = 20;
void packCarry(const Transform &now, const Transform &before, float *out);
void packDraw(const Material &material, const Transform &transform, const Camera &camera, float *out);
void packDraw(const Material &material, const Transform &transform, const Camera &camera, std::uint32_t maps, bool surfaceStream, float *out);
void setPreviousModel(const Transform &transform, float *draw);
Vec2 anchor(const Material &material, const Camera &camera);
bool overlaps(const Bounds3 &bounds, const Transform &transform, const Mat4 &viewProjection);
float highest(const Bounds3 &bounds, const Transform &transform);

}
