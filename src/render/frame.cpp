#include "frame.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nvmen::render {

namespace {

void put(float *&out, Vec3 v, float w) {
    *out++ = v.x;
    *out++ = v.y;
    *out++ = v.z;
    *out++ = w;
}

void put(float *&out, float x, float y, float z, float w) {
    *out++ = x;
    *out++ = y;
    *out++ = z;
    *out++ = w;
}

void put(float *&out, const Mat4 &m) {
    for (float value : m.m) *out++ = value;
}

}

void WaterLook::setBody(int index, Vec2 position, float radius, float strength) {
    if (index < 0 || index >= kMaxBodies) return;
    if (bodies.size() <= static_cast<std::size_t>(index)) bodies.resize(static_cast<std::size_t>(index) + 1);
    bodies[static_cast<std::size_t>(index)] = {position, radius, strength};
}

void WaterLook::setImpact(int index, Vec2 position, float age, float strength) { setBody(index, position, -std::max(age, 0.0001f), strength); }

Mat4 lightViewProjection(const Environment &environment, const Camera &camera, ClipDepth depth) {
    const Shadows &shadows = environment.shadows;
    Vec3 toward = environment.sun.direction();
    if (toward.y < 0.02f) toward = normalize(Vec3{toward.x, 0.02f, toward.z});
    Vec3 flat = camera.forward();
    flat.y = 0;
    flat = length(flat) > 1e-4f ? normalize(flat) : Vec3{0, 0, -1};
    Vec3 focus = camera.position + flat * (shadows.radius * 0.6f);
    Vec3 up = std::fabs(toward.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
    Mat4 look = Mat4::lookAt(focus + toward * (shadows.depth * 0.5f), focus, up);
    float texel = 2 * shadows.radius / static_cast<float>(std::max(shadows.size, 1));
    Vec3 origin = look.transformPoint(Vec3{});
    float sx = std::floor(origin.x / texel) * texel - origin.x;
    float sy = std::floor(origin.y / texel) * texel - origin.y;
    Mat4 snap = Mat4::translation({sx, sy, 0});
    return orthographic(shadows.radius, shadows.radius, 1, shadows.depth, depth) * snap * look;
}

void packFrame(const View &view, const Environment &environment, const WaterLook &water, float time, bool reflection, float *out) {
    float *start = out;
    const Camera &camera = view.camera;
    float aspect = static_cast<float>(std::max(view.width, 1)) / static_cast<float>(std::max(view.height, 1));
    Mat4 viewProjection = camera.viewProjection(aspect, view.depth);
    Vec3 eye = camera.position, forward = camera.forward(), right = camera.right(), up = camera.trueUp();
    if (reflection) {
        viewProjection = viewProjection * mirror(water.level);
        eye = mirror(eye, water.level);
        forward.y = -forward.y;
        right.y = -right.y;
        up.y = -up.y;
    }
    Daylight light = daylightFor(environment.sun, environment.atmosphere);
    const Atmosphere &air = environment.atmosphere;
    const Fog &fog = environment.fog;
    put(out, viewProjection);
    put(out, eye, time);
    put(out, forward, std::tan(camera.verticalFov * 0.5f));
    put(out, right, aspect);
    put(out, up, reflection ? 1.0f : 0.0f);
    put(out, environment.sun.direction(), std::cos(air.discRadius));
    put(out, light.sunRadiance, air.discBrightness);
    put(out, light.zenith, air.horizonSharpness);
    put(out, light.horizon, air.glow);
    put(out, light.ground, air.glowFocus);
    put(out, fog.density, fog.falloff, fog.baseHeight, fog.sunScatter);
    put(out, environment.tone.exposure, environment.tone.ambient, view.ySign, camera.farPlane);
    put(out, static_cast<float>(view.width), static_cast<float>(view.height), 1.0f / static_cast<float>(std::max(view.width, 1)),
        1.0f / static_cast<float>(std::max(view.height, 1)));
    int total = std::min(static_cast<int>(water.waves.size()), kMaxWaves);
    int displaced = std::clamp(water.displacedWaves, 0, total);
    put(out, water.level, water.planarReflection ? 1.0f : 0.0f, static_cast<float>(displaced), static_cast<float>(total));
    put(out, water.scatter, water.refraction);
    put(out, water.subsurface, water.foam);
    put(out, water.absorption, water.shoreFoam);
    put(out, water.roughness, water.ripple, water.rippleScale, water.flow);
    const Clouds &clouds = environment.clouds;
    put(out, clouds.coverage, clouds.altitude, clouds.scale, clouds.shadow);
    put(out, clouds.wind.x, clouds.wind.y, clouds.density, clouds.brightness);
    const Shadows &shadows = environment.shadows;
    put(out, lightViewProjection(environment, camera, view.depth));
    bool zeroToOne = view.depth == ClipDepth::ZeroToOne;
    put(out, shadows.enabled && environment.sun.elevation > 0 ? 1.0f : 0.0f, zeroToOne ? 1.0f : 0.5f, zeroToOne ? 0.0f : 0.5f, static_cast<float>(std::max(shadows.size, 1)));
    put(out, shadows.bias, shadows.normalOffset * 2 * shadows.radius / static_cast<float>(std::max(shadows.size, 1)), shadows.normalOffset, 0);
    put(out, water.rain, water.rainStrength, water.gusts, water.gustScale);
    put(out, water.wind.x, water.wind.y, static_cast<float>(std::min(static_cast<int>(water.bodies.size()), kMaxBodies)), 0);
    for (int i = 0; i < kMaxBodies; ++i) {
        if (i < static_cast<int>(water.bodies.size())) {
            const Body &b = water.bodies[static_cast<std::size_t>(i)];
            put(out, b.position.x, b.position.y, b.radius, b.strength);
        } else {
            put(out, 0, 0, 1, 0);
        }
    }
    for (int i = 0; i < kMaxWaves; ++i) {
        if (i < total) {
            const procedural::Wave &w = water.waves[static_cast<std::size_t>(i)];
            Vec2 d = w.direction;
            float l = length(d);
            if (l > 0) d = d * (1 / l);
            put(out, d.x, d.y, w.number(), w.amplitude);
        } else {
            put(out, 1, 0, 1, 0);
        }
    }
    const float rain[5] = {water.rainScale, water.rainRadius, water.rainCentre.x, water.rainCentre.y, water.rainHeavy};
    for (int i = 0; i < kMaxWaves; ++i) {
        const float extra = i < 5 ? rain[i] : 0.0f;
        if (i < total) {
            const procedural::Wave &w = water.waves[static_cast<std::size_t>(i)];
            put(out, w.angularFrequency(), w.steepness, w.phase, extra);
        } else {
            put(out, 0, 0, 0, extra);
        }
    }
    while (out < start + kFrameFloats) *out++ = 0;
}

Vec2 anchor(const Material &material, const Camera &camera) {
    if (!material.followsCamera) return {};
    float snap = material.snap > 0 ? material.snap : 1;
    return {std::floor(camera.position.x / snap) * snap, std::floor(camera.position.z / snap) * snap};
}

void packCarry(const Transform &now, const Transform &before, float *out) {
    Quat turn = before.rotation * now.rotation.conjugate();
    auto ratio = [](float a, float b) { return std::abs(b) > 1e-12f ? a / b : 1.0f; };
    Vec3 grown{ratio(before.scale.x, now.scale.x), ratio(before.scale.y, now.scale.y), ratio(before.scale.z, now.scale.z)};
    Quat back = now.rotation.conjugate();
    Vec3 columns[3];
    for (int k = 0; k < 3; ++k) {
        Vec3 axis{k == 0 ? 1.0f : 0.0f, k == 1 ? 1.0f : 0.0f, k == 2 ? 1.0f : 0.0f};
        bool even = grown.x == 1 && grown.y == 1 && grown.z == 1;
        columns[k] = even ? turn.rotate(axis) : before.rotation.rotate(grown * back.rotate(axis));
    }
    put(out, now.position, 0);
    put(out, before.position, 0);
    put(out, columns[0].x, columns[1].x, columns[2].x, 0);
    put(out, columns[0].y, columns[1].y, columns[2].y, 0);
    put(out, columns[0].z, columns[1].z, columns[2].z, 0);
}

void packDraw(const Material &material, const Transform &transform, const Camera &camera, float *out) {
    packDraw(material, transform, camera, 0, false, out);
}

void packDraw(const Material &material, const Transform &transform, const Camera &camera, std::uint32_t maps, bool surfaceStream, float *out) {
    float *start = out;
    put(out, transform.matrix());
    Vec2 offset = anchor(material, camera);
    const TerrainPalette &p = material.palette;
    float kind = material.shading == Shading::Water ? 2.0f : material.shading == Shading::Terrain ? 1.0f : 0.0f;
    put(out, offset.x, offset.y, material.shading == Shading::Water ? 1.0f : 0.0f, kind);
    bool terrain = material.shading == Shading::Terrain;
    put(out, terrain ? p.detail : material.detail, terrain ? p.detailScale : material.detailScale, p.waterLevel, p.sandHeight);
    put(out, p.grass, p.snowLine);
    put(out, p.meadow, p.snowBlend);
    put(out, p.rock, p.rockSlope);
    put(out, p.snow, p.rockBlend);
    put(out, p.sand, p.snowSlope);
    const SurfaceLook &f = material.surface;
    put(out, maps & kMapAlbedo ? 1.0f : 0.0f, maps & kMapNormal ? 1.0f : 0.0f, maps & kMapOrm ? 1.0f : 0.0f, maps & kMapEmissive ? 1.0f : 0.0f);
    if (terrain) {
        put(out, p.layerTiles.x, p.layerTiles.y, p.layerTiles.z, p.layerTiles.w);
    } else {
        put(out, f.uvScale.x, f.uvScale.y, f.uvOffset.x, f.uvOffset.y);
    }
    put(out, f.normalScale, f.occlusionStrength, f.roughness, f.metalness);
    put(out, f.tint, surfaceStream ? 1.0f : 0.0f);
    put(out, f.emissive * f.emissiveIntensity, f.triplanarScale);
    put(out, terrain ? p.macro : f.triplanarSharpness, terrain ? p.layerFade : 0.0f, 0, terrain ? p.macroScale : 0.0f);
    put(out, transform.matrix());
    put(out, terrain ? 0.0f : std::clamp(f.clearCoat, 0.0f, 1.0f), std::clamp(f.clearCoatRoughness, 0.02f, 1.0f), f.clearCoatMask && (maps & kMapOrm) ? 1.0f : 0.0f, 0);
    while (out < start + kDrawFloats) *out++ = 0;
}

void setPreviousModel(const Transform &transform, float *draw) {
    float *out = draw + kPreviousModelOffset;
    put(out, transform.matrix());
}

float highest(const Bounds3 &bounds, const Transform &transform) {
    if (bounds.empty()) return std::numeric_limits<float>::max();
    Mat4 m = transform.matrix();
    float top = -std::numeric_limits<float>::max();
    for (int corner = 0; corner < 8; ++corner) {
        Vec4 p{corner & 1 ? bounds.upper.x : bounds.lower.x, corner & 2 ? bounds.upper.y : bounds.lower.y,
               corner & 4 ? bounds.upper.z : bounds.lower.z, 1};
        top = std::max(top, (m * p).y);
    }
    return top;
}

bool overlaps(const Bounds3 &bounds, const Transform &transform, const Mat4 &viewProjection) {
    if (bounds.empty()) return true;
    Mat4 m = viewProjection * transform.matrix();
    int left = 0, right = 0, below = 0, above = 0, behind = 0;
    for (int corner = 0; corner < 8; ++corner) {
        Vec4 p{corner & 1 ? bounds.upper.x : bounds.lower.x, corner & 2 ? bounds.upper.y : bounds.lower.y,
               corner & 4 ? bounds.upper.z : bounds.lower.z, 1};
        Vec4 c = m * p;
        left += c.x < -c.w;
        right += c.x > c.w;
        below += c.y < -c.w;
        above += c.y > c.w;
        behind += c.w <= 0;
    }
    return left < 8 && right < 8 && below < 8 && above < 8 && behind < 8;
}

}
