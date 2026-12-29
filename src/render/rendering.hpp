#pragma once

#include "camera.hpp"
#include "light.hpp"
#include "lights.hpp"

#include <cstdint>

namespace nvmen::render {

inline constexpr int kBaseFrameFloats = 188 + 32 * 8;
inline constexpr int kRenderingFloats = 168;
inline constexpr int kMaxCascades = 4;

struct ImageLighting {
    bool enabled = true;
    float diffuse = 1;
    float specular = 1;
    int size = 128;
};

struct CascadeSettings {
    bool enabled = true;
    int count = 4;
    float distance = 0;
    float split = 0.8f;
    float blend = 0.12f;
    bool soft = true;
    float lightSize = 1;
    float maxPenumbra = 10;
    bool everyFrame = false;
};

enum class AntiAliasing : std::uint8_t { None, Fxaa, Taa };
enum class ToneCurve : std::uint8_t { Aces, Filmic };

struct Exposure {
    bool automatic = false;
    float compensation = 0;
    float minimum = -4;
    float maximum = 6;
    float speedUp = 3;
    float speedDown = 1;
    float target = 0.18f;
    float lowPercent = 0.5f;
    float highPercent = 0.95f;
};

struct Filmic {
    float contrast = 1;
    float shoulder = 0.8f;
    float toe = 0.22f;
    float whitePoint = 11;
    float saturation = 1;
};

struct Occlusion {
    bool enabled = false;
    float radius = 1.2f;
    float strength = 1;
    int directions = 4;
    int steps = 4;
};

struct Reflections {
    bool enabled = false;
    float strength = 1;
    float thickness = 0.4f;
    int steps = 48;
    float maxDistance = 120;
    float roughnessCutoff = 0.6f;
};

struct DepthOfField {
    bool enabled = false;
    float focusDistance = 20;
    float aperture = 2.8f;
    float focalLength = 0.05f;
    float maxBlur = 12;
};

struct MotionBlur {
    bool enabled = false;
    float shutter = 0.5f;
    int samples = 10;
    float maxBlur = 24;
};

struct Post {
    AntiAliasing antiAliasing = AntiAliasing::Taa;
    int multisamples = 1;
    float taaBlend = 0.1f;
    float sharpen = 0.25f;
    ToneCurve curve = ToneCurve::Aces;
    Filmic filmic;
    Exposure exposure;
    Occlusion occlusion;
    Reflections reflections;
    DepthOfField depthOfField;
    MotionBlur motionBlur;
};

struct VolumetricFog {
    bool enabled = false;
    float density = 0.02f;
    float heightFalloff = 0.08f;
    float baseHeight = 0;
    float anisotropy = 0.6f;
    Vec3 albedo{0.9f, 0.92f, 0.95f};
    float noise = 0.5f;
    float distance = 160;
    int slices = 64;
    Vec2 wind{1.5f, 0.4f};
};

struct Rendering {
    ImageLighting image;
    CascadeSettings cascades;
    ClusterSettings clusters;
    LocalShadowSettings localShadows;
    Post post;
    VolumetricFog volumetric;
};

struct Cascades {
    int count = 0;
    int tileSize = 0;
    float splits[kMaxCascades] = {0, 0, 0, 0};
    float texelWorld[kMaxCascades] = {0, 0, 0, 0};
    Mat4 matrices[kMaxCascades];
    float depthRange = 1;
    float fade = 0;
};

struct FrameHistory {
    Mat4 previousViewProjection;
    Mat4 lastViewProjection;
    Vec2 jitter;
    Vec2 previousJitter;
    bool valid = false;
    bool wasActive = false;
    int frame = 0;
    int width = 0;
    int height = 0;
};

void advanceHistory(FrameHistory &history, const Camera &camera, int width, int height, ClipDepth depth, bool active, bool exact);
Mat4 inverseViewProjection(const FrameHistory &history);

Vec2 jitterFor(int frame);
float cascadeDistance(const Environment &environment, const CascadeSettings &settings, const Camera &camera);
Cascades cascadesFor(const Environment &environment, const CascadeSettings &settings, const Camera &camera, float aspect, ClipDepth depth);
Mat4 cascadeMatrix(const Cascades &cascades, int index);
void adoptCascade(Cascades &shown, const Cascades &fresh, int index);
float cascadeDrift(const Cascades &shown, const Cascades &fresh, int index);
Vec3 taaResolve(Vec3 history, const Vec3 neighbourhood[9], float blend, bool valid);
float exposureFor(float averageLuminance, const Exposure &exposure, float manual);
Vec3 filmicCurve(Vec3 colour, const Filmic &filmic);

struct RenderingView {
    Camera camera;
    int width = 1;
    int height = 1;
    ClipDepth depth = ClipDepth::ZeroToOne;
    bool reflection = false;
    bool imageLighting = false;
    float environmentLevels = 1;
    float exposure = 1;
};

void packRendering(const RenderingView &view, const Environment &environment, const Rendering &rendering, const Cascades &cascades,
                   const LightList &lights, const FrameHistory &history, float *frame);

}
