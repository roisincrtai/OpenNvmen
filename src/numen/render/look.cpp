#include "look.hpp"

namespace numen::render {

namespace {

void put(float *&out, Vec3 v, float w) {
    *out++ = v.x;
    *out++ = v.y;
    *out++ = v.z;
    *out++ = w;
}

}

Blend blendOf(LookKind kind) {
    switch (kind) {
    case LookKind::Corona:
    case LookKind::Glow:
    case LookKind::Plasma:
    case LookKind::Atmosphere:
    case LookKind::Particles:
    case LookKind::Streak:
    case LookKind::Shield:
        return Blend::Additive;
    case LookKind::Ring:
        return Blend::Alpha;
    default:
        return Blend::Opaque;
    }
}

bool billboarded(LookKind kind) { return kind == LookKind::Corona || kind == LookKind::Glow || kind == LookKind::Particles; }

void packLook(const Look &look, float *out) {
    float *start = out;
    put(out, look.primary, look.emission);
    put(out, look.secondary, look.scale);
    put(out, look.accent, look.seed);
    put(out, look.glow, look.density);
    put(out, look.haze, look.hazeDensity);
    put(out, look.point, look.radius);
    put(out, Vec3{look.speed, look.pulse, look.start}, look.life);
    put(out, Vec3{look.reach, look.detail, static_cast<float>(look.kind)}, static_cast<float>(blendOf(look.kind)));
    while (out < start + kLookFloats) *out++ = 0;
}

}
