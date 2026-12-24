#include "rendering.hpp"

#include <algorithm>
#include <cmath>

namespace numen::render {

namespace {

void put(float *&out, float x, float y, float z, float w) {
    *out++ = x;
    *out++ = y;
    *out++ = z;
    *out++ = w;
}

void put(float *&out, const Mat4 &m) {
    for (float value : m.m) *out++ = value;
}

float halton(int index, int base) {
    float f = 1, r = 0;
    while (index > 0) {
        f /= static_cast<float>(base);
        r += f * static_cast<float>(index % base);
        index /= base;
    }
    return r;
}

float hable(float x, float a, float b, float c, float d, float e, float f) {
    return ((x * (a * x + c * b) + d * e) / (x * (a * x + b) + d * f)) - e / f;
}

}

Vec2 jitterFor(int frame) {
    int i = (frame % 8 + 8) % 8 + 1;
    return {halton(i, 2) - 0.5f, halton(i, 3) - 0.5f};
}

void advanceHistory(FrameHistory &history, const Camera &camera, int width, int height, ClipDepth depth, bool active, bool exact) {
    Mat4 viewProjection = camera.viewProjection(static_cast<float>(std::max(width, 1)) / static_cast<float>(std::max(height, 1)), depth);
    bool same = history.frame > 0 && history.width == width && history.height == height;
    bool running = active && !exact;
    history.previousViewProjection = same ? history.lastViewProjection : viewProjection;
    history.previousJitter = history.jitter;
    history.frame += 1;
    history.valid = running && same && history.wasActive;
    history.jitter = running ? jitterFor(history.frame) : Vec2{0, 0};
    history.lastViewProjection = viewProjection;
    history.width = width;
    history.height = height;
    history.wasActive = running;
}

Mat4 inverseViewProjection(const FrameHistory &history) { return history.lastViewProjection.inverse().value_or(Mat4{}); }

float cascadeDistance(const Environment &environment, const CascadeSettings &settings, const Camera &camera) {
    float d = settings.distance > 0 ? settings.distance : environment.shadows.radius * 1.6f;
    return std::clamp(d, camera.nearPlane * 4, camera.farPlane);
}

Cascades cascadesFor(const Environment &environment, const CascadeSettings &settings, const Camera &camera, float aspect, ClipDepth depth) {
    Cascades c;
    const Shadows &shadows = environment.shadows;
    if (!settings.enabled || !shadows.enabled || environment.sun.elevation <= 0) return c;
    c.count = std::clamp(settings.count, 1, kMaxCascades);
    c.tileSize = std::max(shadows.size / 2, 16);
    c.depthRange = shadows.depth - 1;
    c.fade = std::clamp(settings.blend, 0.0f, 0.5f);
    float n = std::max(camera.nearPlane, 0.05f), f = cascadeDistance(environment, settings, camera);
    float lambda = std::clamp(settings.split, 0.0f, 1.0f);
    for (int i = 0; i < c.count; ++i) {
        float t = static_cast<float>(i + 1) / static_cast<float>(c.count);
        float logarithmic = n * std::pow(f / n, t), uniform = n + (f - n) * t;
        c.splits[i] = lambda * logarithmic + (1 - lambda) * uniform;
    }
    c.splits[c.count - 1] = f;
    Vec3 toward = environment.sun.direction();
    if (toward.y < 0.02f) toward = normalize(Vec3{toward.x, 0.02f, toward.z});
    Vec3 up = std::fabs(toward.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    float tanY = std::tan(camera.verticalFov * 0.5f);
    float s2 = tanY * tanY * (1 + aspect * aspect);
    Vec3 forward = camera.forward();
    for (int i = 0; i < c.count; ++i) {
        float d0 = i == 0 ? n : c.splits[i - 1], d1 = c.splits[i];
        float centreDepth = std::min((d0 + d1) * (1 + s2) * 0.5f, d1);
        float radius = std::max(std::sqrt((d1 - centreDepth) * (d1 - centreDepth) + d1 * d1 * s2),
                                std::sqrt((d0 - centreDepth) * (d0 - centreDepth) + d0 * d0 * s2));
        radius = std::ceil(radius * 8) / 8;
        Vec3 centre = camera.position + forward * centreDepth;
        Mat4 look = Mat4::lookAt(centre + toward * (shadows.depth * 0.5f), centre, up);
        float texel = 2 * radius / static_cast<float>(c.tileSize);
        Vec3 origin = look.transformPoint(Vec3{});
        float sx = std::floor(origin.x / texel) * texel - origin.x;
        float sy = std::floor(origin.y / texel) * texel - origin.y;
        c.matrices[i] = orthographic(radius, radius, 1, shadows.depth, depth) * Mat4::translation({sx, sy, 0}) * look;
        c.texelWorld[i] = texel;
    }
    return c;
}

Mat4 cascadeMatrix(const Cascades &cascades, int index) { return cascades.matrices[std::clamp(index, 0, kMaxCascades - 1)]; }

void adoptCascade(Cascades &shown, const Cascades &fresh, int index) {
    int i = std::clamp(index, 0, kMaxCascades - 1);
    shown.count = fresh.count;
    shown.tileSize = fresh.tileSize;
    shown.depthRange = fresh.depthRange;
    shown.fade = fresh.fade;
    for (int k = 0; k < kMaxCascades; ++k) shown.splits[k] = fresh.splits[k];
    shown.matrices[i] = fresh.matrices[i];
    shown.texelWorld[i] = fresh.texelWorld[i];
}

float cascadeDrift(const Cascades &shown, const Cascades &fresh, int index) {
    int i = std::clamp(index, 0, kMaxCascades - 1);
    const Mat4 &a = shown.matrices[i];
    const Mat4 &b = fresh.matrices[i];
    float drift = 0;
    for (int k = 0; k < 16; ++k) {
        float x = a.m[static_cast<std::size_t>(k)], y = b.m[static_cast<std::size_t>(k)];
        bool moves = k == 12 || k == 13 || k == 14;
        float d = moves ? std::fabs(x - y) : 20 * std::fabs(x - y) / (std::max(std::fabs(x), std::fabs(y)) + 1e-6f);
        drift = std::max(drift, d);
    }
    return drift;
}

namespace {

Vec3 toYCoCg(Vec3 c) { return {0.25f * c.x + 0.5f * c.y + 0.25f * c.z, 0.5f * c.x - 0.5f * c.z, -0.25f * c.x + 0.5f * c.y - 0.25f * c.z}; }
Vec3 fromYCoCg(Vec3 c) { return {c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z}; }
float weightOf(Vec3 c) { return 1 / (1 + 0.1f * std::max(c.x, std::max(c.y, c.z))); }

}

Vec3 taaResolve(Vec3 history, const Vec3 neighbourhood[9], float blend, bool valid) {
    Vec3 current = neighbourhood[4];
    if (!valid) return current;
    Vec3 mean{0, 0, 0}, square{0, 0, 0};
    for (int i = 0; i < 9; ++i) {
        Vec3 y = toYCoCg(neighbourhood[i]);
        mean = mean + y;
        square = square + Vec3{y.x * y.x, y.y * y.y, y.z * y.z};
    }
    mean = mean * (1.0f / 9);
    square = square * (1.0f / 9);
    Vec3 extent{std::sqrt(std::max(square.x - mean.x * mean.x, 0.0f)) * 1.25f + 1e-5f, std::sqrt(std::max(square.y - mean.y * mean.y, 0.0f)) * 1.25f + 1e-5f,
                std::sqrt(std::max(square.z - mean.z * mean.z, 0.0f)) * 1.25f + 1e-5f};
    Vec3 offset = toYCoCg(history) - mean;
    float scale = std::max(std::fabs(offset.x) / extent.x, std::max(std::fabs(offset.y) / extent.y, std::fabs(offset.z) / extent.z));
    Vec3 clipped = fromYCoCg(scale > 1 ? mean + offset * (1 / scale) : mean + offset);
    float wh = (1 - blend) * weightOf(clipped), wc = blend * weightOf(current);
    return (clipped * wh + current * wc) * (1 / (wh + wc));
}

float exposureFor(float averageLuminance, const Exposure &exposure, float manual) {
    if (!exposure.automatic) return manual;
    float ev = std::log2(std::max(exposure.target, 1e-6f) / std::max(averageLuminance, 1e-6f)) + exposure.compensation;
    return std::exp2(std::clamp(ev, exposure.minimum, exposure.maximum));
}

Vec3 filmicCurve(Vec3 colour, const Filmic &filmic) {
    float a = 0.275f * filmic.shoulder, b = 0.3f * filmic.contrast, cc = 0.1f, d = 0.9f * filmic.toe, e = 0.01f, f = 0.3f;
    float white = hable(std::max(filmic.whitePoint, 1.0f), a, b, cc, d, e, f);
    auto map = [&](float x) { return std::clamp(hable(std::max(x, 0.0f) * 2, a, b, cc, d, e, f) / white, 0.0f, 1.0f); };
    Vec3 mapped{map(colour.x), map(colour.y), map(colour.z)};
    float luma = 0.2126f * mapped.x + 0.7152f * mapped.y + 0.0722f * mapped.z;
    Vec3 grey{luma, luma, luma};
    Vec3 out = grey + (mapped - grey) * filmic.saturation;
    return {std::clamp(out.x, 0.0f, 1.0f), std::clamp(out.y, 0.0f, 1.0f), std::clamp(out.z, 0.0f, 1.0f)};
}

void packRendering(const RenderingView &view, const Environment &environment, const Rendering &rendering, const Cascades &cascades,
                   const LightList &lights, const FrameHistory &history, float *frame) {
    const Camera &camera = view.camera;
    float aspect = static_cast<float>(std::max(view.width, 1)) / static_cast<float>(std::max(view.height, 1));
    Mat4 viewProjection = camera.viewProjection(aspect, view.depth);
    float *out = frame + kBaseFrameFloats;
    const ImageLighting &image = rendering.image;
    put(out, view.imageLighting ? 1.0f : 0.0f, image.diffuse, image.specular, view.environmentLevels);
    put(out, static_cast<float>(lights.count()), static_cast<float>(lights.columns()), static_cast<float>(lights.rows()), static_cast<float>(lights.slices()));
    float tanY = std::tan(camera.verticalFov * 0.5f);
    float spread = std::log(std::max(lights.farDepth() / std::max(lights.nearDepth(), 1e-4f), 1.0001f));
    put(out, lights.nearDepth(), lights.farDepth(), 1 / spread, tanY * aspect);
    put(out, cascades.splits[0], cascades.splits[1], cascades.splits[2], cascades.splits[3]);
    put(out, static_cast<float>(cascades.count), static_cast<float>(cascades.tileSize), static_cast<float>(cascades.tileSize * 2), cascades.fade);
    const CascadeSettings &cs = rendering.cascades;
    float angular = environment.atmosphere.discRadius * 2 * cs.lightSize;
    put(out, cs.soft ? 1.0f : 0.0f, angular, cs.maxPenumbra, cascades.depthRange);
    put(out, cascades.texelWorld[0], cascades.texelWorld[1], cascades.texelWorld[2], cascades.texelWorld[3]);
    const LocalShadowSettings &ls = rendering.localShadows;
    put(out, static_cast<float>(lights.shadowAtlasSize()), ls.bias, ls.normalOffset, static_cast<float>(lights.shadowTileCount()));
    for (int i = 0; i < kMaxCascades; ++i) put(out, cascades.matrices[i]);
    Vec2 jitterNdc{2 * history.jitter.x / static_cast<float>(std::max(view.width, 1)), 2 * history.jitter.y / static_cast<float>(std::max(view.height, 1))};
    Vec2 previousNdc{2 * history.previousJitter.x / static_cast<float>(std::max(view.width, 1)),
                     2 * history.previousJitter.y / static_cast<float>(std::max(view.height, 1))};
    put(out, jitterNdc.x, jitterNdc.y, previousNdc.x, previousNdc.y);
    put(out, history.valid ? history.previousViewProjection : viewProjection);
    put(out, viewProjection);
    const Post &post = rendering.post;
    put(out, view.exposure, post.curve == ToneCurve::Filmic ? 1.0f : 0.0f, history.wasActive ? static_cast<float>(history.frame % 64) : 0.0f, history.wasActive ? 1.0f : 0.0f);
    put(out, post.filmic.contrast, post.filmic.shoulder, post.filmic.toe, post.filmic.whitePoint);
    put(out, post.filmic.saturation, post.sharpen, post.taaBlend, post.antiAliasing == AntiAliasing::Fxaa ? 1.0f : 0.0f);
    const VolumetricFog &fog = rendering.volumetric;
    put(out, fog.enabled ? 1.0f : 0.0f, fog.density, fog.heightFalloff, fog.baseHeight);
    put(out, fog.anisotropy, fog.distance, fog.noise, static_cast<float>(fog.slices));
    put(out, fog.albedo.x, fog.albedo.y, fog.albedo.z, 0);
    put(out, fog.wind.x, fog.wind.y, 0, 0);
    const Occlusion &occlusion = post.occlusion;
    bool occluded = occlusion.enabled && !view.reflection;
    put(out, occluded ? static_cast<float>(std::clamp(occlusion.directions, 1, 8)) : 0.0f, std::max(occlusion.radius, 0.01f), std::max(occlusion.strength, 0.0f),
        static_cast<float>(std::clamp(occlusion.steps, 1, 16)));
    put(out, 0, 0, 0, 0);
    if (!view.reflection && (jitterNdc.x != 0 || jitterNdc.y != 0)) {
        Mat4 jittered = Mat4::translation({jitterNdc.x, jitterNdc.y, 0}) * viewProjection;
        for (int i = 0; i < 16; ++i) frame[i] = jittered.m[static_cast<std::size_t>(i)];
    }
}

}
