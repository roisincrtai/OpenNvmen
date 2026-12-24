#include "texture.hpp"

#include "noise.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace numen::render {

namespace {

const std::array<float, 256> &srgbTable() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (int i = 0; i < 256; ++i) t[static_cast<std::size_t>(i)] = decodeSrgb(static_cast<float>(i) / 255.0f);
        return t;
    }();
    return table;
}

float encodeLinear(float linear) {
    float x = std::clamp(linear, 0.0f, 1.0f);
    return x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f;
}

std::uint8_t toByte(float unitValue) { return static_cast<std::uint8_t>(std::lround(std::clamp(unitValue, 0.0f, 1.0f) * 255.0f)); }

int wrap(int i, int n) {
    int r = i % n;
    return r < 0 ? r + n : r;
}

float fract(float x) { return x - std::floor(x); }

float smooth(float edge0, float edge1, float x) {
    float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

Vec3 mixed(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

float between(float a, float b, float t) { return a + (b - a) * t; }

float random(std::uint32_t a, std::uint32_t b, std::uint32_t seed) {
    return procedural::unit(procedural::hash(static_cast<std::int32_t>(a), static_cast<std::int32_t>(b), seed));
}

struct Cell {
    float f1 = 1e9f;
    float f2 = 1e9f;
    std::uint32_t id = 0;
};

Cell worley(float x, float y, int period, std::uint32_t seed, float jitter) {
    int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    Cell c;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = ix + dx, cy = iy + dy;
            int wx = wrap(cx, period), wy = wrap(cy, period);
            std::uint32_t h = procedural::hash(wx, wy, seed);
            float px = static_cast<float>(cx) + 0.5f + (procedural::unit(h) - 0.5f) * jitter;
            float py = static_cast<float>(cy) + 0.5f + (procedural::unit(procedural::hash(h)) - 0.5f) * jitter;
            float d = std::sqrt((px - x) * (px - x) + (py - y) * (py - y));
            if (d < c.f1) {
                c.f2 = c.f1;
                c.f1 = d;
                c.id = h;
            } else if (d < c.f2) {
                c.f2 = d;
            }
        }
    return c;
}

struct Canvas {
    int size;
    float metres;
    std::vector<Vec3> albedo;
    std::vector<float> height;
    std::vector<float> roughness;
    std::vector<float> metal;
    std::vector<float> occlusion;

    Canvas(int n, float tile)
        : size(n), metres(tile), albedo(static_cast<std::size_t>(n * n)), height(static_cast<std::size_t>(n * n)),
          roughness(static_cast<std::size_t>(n * n), 0.8f), metal(static_cast<std::size_t>(n * n), 0.0f),
          occlusion(static_cast<std::size_t>(n * n), 1.0f) {}

    template <class Paint>
    void each(Paint paint) {
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
                float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
                paint(static_cast<std::size_t>(y * size + x), u, v);
            }
    }
};

float fbm(float u, float v, int period, int octaves, std::uint32_t seed) { return periodicFbm(u * static_cast<float>(period), v * static_cast<float>(period), period, period, octaves, seed); }

float noise(float u, float v, int px, int py, std::uint32_t seed) {
    return periodicNoise(u * static_cast<float>(px), v * static_cast<float>(py), px, py, seed);
}

void bricks(Canvas &c, const SurfaceRecipe &r) {
    const int courses = 12, perRow = 4;
    const float length = c.metres / perRow, course = c.metres / courses, joint = 0.005f;
    c.each([&](std::size_t i, float u, float v) {
        int row = static_cast<int>(std::floor(v * courses));
        float shifted = fract(u + (row % 2 ? 0.5f / perRow : 0.0f));
        int column = static_cast<int>(std::floor(shifted * perRow));
        float bx = fract(shifted * perRow) * length, by = fract(v * courses) * course;
        float edge = std::min(std::min(bx, length - bx), std::min(by, course - by)) - joint;
        float chips = fbm(u, v, 24, 3, r.seed + 7) * 0.5f + 0.5f;
        edge -= chips * 0.006f * r.wear;
        float brick = smooth(0.0f, 0.0025f, edge);
        std::uint32_t id = static_cast<std::uint32_t>(row * perRow + column);
        float shade = 0.78f + 0.4f * random(id, 1, r.seed);
        float hue = random(id, 2, r.seed);
        Vec3 tone = mixed(r.base, Vec3{r.base.x * 0.75f, r.base.y * 0.6f, r.base.z * 0.55f}, hue * 0.6f);
        if (random(id, 3, r.seed) < 0.08f) tone = tone * 0.55f;
        float mottle = fbm(u, v, 16, 4, r.seed + 11);
        float grain = noise(u, v, 256, 256, r.seed + 13);
        Vec3 face = tone * shade * (1 + 0.18f * mottle + 0.06f * grain);
        Vec3 mortar = r.second * (0.9f + 0.12f * grain + 0.08f * mottle);
        float dirt = std::clamp(fbm(u, v, 4, 4, r.seed + 17) * 0.8f + 0.2f, 0.0f, 1.0f) * r.wear;
        Vec3 colour = mixed(mortar, face, brick) * (1 - 0.35f * dirt);
        c.albedo[i] = colour;
        c.height[i] = brick * (0.006f + 0.0008f * mottle) + 0.0006f * grain + (1 - brick) * 0.0008f * grain;
        c.roughness[i] = std::clamp(between(0.95f, r.roughness + 0.08f * mottle, brick), 0.3f, 1.0f);
    });
}

void planks(Canvas &c, const SurfaceRecipe &r) {
    const int count = 8;
    c.each([&](std::size_t i, float u, float v) {
        int plank = static_cast<int>(std::floor(v * count));
        float joint = random(static_cast<std::uint32_t>(plank), 5, r.seed);
        float along = fract(u - joint);
        int segment = along < 0.5f ? 0 : 1;
        std::uint32_t id = static_cast<std::uint32_t>(plank * 2 + segment);
        float across = fract(v * count);
        float plankWidth = c.metres / count;
        float edgeV = std::min(across, 1 - across) * plankWidth;
        float edgeU = std::min(std::fabs(along), std::min(std::fabs(along - 0.5f), std::fabs(1 - along))) * c.metres;
        float gap = smooth(0.0005f, 0.0018f, std::min(edgeV, edgeU));
        float warp = noise(u, v, 3, 24, r.seed + id * 3 + 1) * 1.6f + noise(u, v, 6, 48, r.seed + 2) * 0.4f;
        float phase = random(id, 6, r.seed) * 40.0f;
        float rings = std::sin((across * 9.0f + warp + phase) * 2 * kPi) * 0.5f + 0.5f;
        rings = std::pow(rings, 2.5f);
        float fibre = noise(u, v, 2, 512, r.seed + 9) * 0.5f + noise(u, v, 4, 256, r.seed + 10) * 0.5f;
        float tint = 0.82f + 0.32f * random(id, 7, r.seed);
        Vec3 wood = mixed(r.base, r.second, rings * 0.75f + 0.12f * fibre) * tint * (1 + 0.08f * fibre);
        float knot = worley(u * 8, v * 8, 8, r.seed + id, 1).f1;
        if (random(id, 8, r.seed) < 0.35f) wood = wood * (0.6f + 0.4f * smooth(0.0f, 0.35f, knot));
        float wear = std::clamp(fbm(u, v, 6, 3, r.seed + 4) * 0.7f + 0.3f, 0.0f, 1.0f) * r.wear;
        c.albedo[i] = wood * gap * (1 - 0.18f * wear) + Vec3{0.02f, 0.015f, 0.01f} * (1 - gap);
        c.height[i] = gap * (0.003f + 0.00015f * fibre + 0.0002f * rings);
        c.roughness[i] = std::clamp(r.roughness + 0.12f * fibre + 0.2f * wear + (1 - gap) * 0.3f, 0.2f, 1.0f);
    });
}

void tiles(Canvas &c, const SurfaceRecipe &r) {
    const int count = 4;
    const float tile = c.metres / count, grout = 0.003f;
    c.each([&](std::size_t i, float u, float v) {
        int tx = static_cast<int>(std::floor(u * count)), ty = static_cast<int>(std::floor(v * count));
        float lx = fract(u * count) * tile, ly = fract(v * count) * tile;
        float edge = std::min(std::min(lx, tile - lx), std::min(ly, tile - ly)) - grout;
        float face = smooth(0.0f, 0.0015f, edge);
        std::uint32_t id = static_cast<std::uint32_t>(ty * count + tx);
        float mottle = fbm(u, v, 8, 5, r.seed + id);
        float speck = noise(u, v, 192, 192, r.seed + 3);
        Vec3 stone = mixed(r.base, r.second, std::clamp(0.5f + 0.6f * mottle, 0.0f, 1.0f)) * (0.9f + 0.2f * random(id, 1, r.seed));
        stone = stone * (1 + 0.05f * speck);
        Vec3 groutColour = Vec3{0.32f, 0.31f, 0.29f} * (0.9f + 0.1f * speck);
        float dirt = std::clamp(fbm(u, v, 4, 3, r.seed + 21) * 0.6f + 0.3f, 0.0f, 1.0f) * r.wear;
        c.albedo[i] = mixed(groutColour, stone, face) * (1 - 0.2f * dirt);
        c.height[i] = face * (0.004f + 0.0002f * mottle) + 0.0001f * speck;
        c.roughness[i] = std::clamp(face > 0.5f ? r.roughness + 0.1f * dirt + 0.04f * speck : 0.92f, 0.05f, 1.0f);
    });
}

void cobbles(Canvas &c, const SurfaceRecipe &r) {
    const int period = 10;
    c.each([&](std::size_t i, float u, float v) {
        float wobble = fbm(u, v, 8, 2, r.seed + 1) * 0.15f;
        Cell cell = worley(u * period + wobble, v * period - wobble, period, r.seed, 0.85f);
        float e = cell.f2 - cell.f1;
        float stone = smooth(0.03f, 0.22f, e);
        float dome = std::sqrt(std::clamp(e / 0.5f, 0.0f, 1.0f));
        float grain = fbm(u, v, 64, 3, r.seed + 5);
        float tone = random(cell.id, 1, r.seed);
        Vec3 rock = mixed(r.base, r.second, tone) * (0.85f + 0.15f * grain);
        Vec3 joint = Vec3{0.16f, 0.13f, 0.1f} * (0.8f + 0.3f * grain);
        float worn = std::clamp(dome * 1.2f - 0.3f, 0.0f, 1.0f);
        c.albedo[i] = mixed(joint, rock, stone) * (1 - 0.15f * r.wear * (1 - worn));
        c.height[i] = stone * (0.025f * dome + 0.001f * grain);
        c.roughness[i] = std::clamp(between(0.97f, r.roughness - 0.15f * worn * r.wear, stone), 0.3f, 1.0f);
    });
}

void concrete(Canvas &c, const SurfaceRecipe &r) {
    c.each([&](std::size_t i, float u, float v) {
        float stains = fbm(u, v, 4, 5, r.seed);
        float grain = noise(u, v, 256, 256, r.seed + 1) * 0.6f + noise(u, v, 128, 128, r.seed + 2) * 0.4f;
        Cell pore = worley(u * 48, v * 48, 48, r.seed + 3, 1);
        float pit = 1 - smooth(0.05f, 0.12f, pore.f1);
        float tone = std::clamp(0.5f + 0.5f * stains, 0.0f, 1.0f);
        Vec3 colour = mixed(r.base, r.second, tone * r.wear + 0.5f * (1 - r.wear)) * (1 + 0.07f * grain) * (1 - 0.4f * pit);
        c.albedo[i] = colour;
        c.height[i] = 0.0008f * stains + 0.0002f * grain - 0.0015f * pit;
        c.roughness[i] = std::clamp(r.roughness + 0.06f * grain - 0.08f * stains * r.wear, 0.4f, 1.0f);
    });
}

void rock(Canvas &c, const SurfaceRecipe &r) {
    c.each([&](std::size_t i, float u, float v) {
        float ridged = 0, amplitude = 0.5f;
        for (int o = 0; o < 6; ++o) {
            int p = 4 << o;
            float n = 1 - std::fabs(noise(u, v, p, p, r.seed + static_cast<std::uint32_t>(o)));
            ridged += n * n * amplitude;
            amplitude *= 0.5f;
        }
        Cell crack = worley(u * 6 + fbm(u, v, 4, 2, r.seed + 9) * 0.3f, v * 6, 6, r.seed + 7, 1);
        float split = 1 - smooth(0.0f, 0.06f, crack.f2 - crack.f1);
        float strata = std::sin((v * 14 + fbm(u, v, 4, 3, r.seed + 5) * 1.5f) * 2 * kPi) * 0.5f + 0.5f;
        float tone = std::clamp(0.4f * strata + 0.6f * ridged, 0.0f, 1.0f);
        float grain = noise(u, v, 256, 256, r.seed + 3);
        Vec3 colour = mixed(r.second, r.base, tone) * (0.9f + 0.1f * grain) * (1 - 0.55f * split);
        c.albedo[i] = colour;
        c.height[i] = 0.05f * ridged - 0.02f * split + 0.0005f * grain;
        c.roughness[i] = std::clamp(r.roughness + 0.08f * grain - 0.1f * ridged, 0.4f, 1.0f);
    });
}

void metal(Canvas &c, const SurfaceRecipe &r, bool rusty) {
    c.each([&](std::size_t i, float u, float v) {
        float brushed = noise(u, v, 2, 512, r.seed) * 0.6f + noise(u, v, 4, 1024, r.seed + 1) * 0.4f;
        float smudge = fbm(u, v, 4, 4, r.seed + 2);
        float scratch = 0;
        for (int k = 0; k < 3; ++k) {
            float line = std::fabs(fract(u * static_cast<float>(3 + k) + v * static_cast<float>(k + 1) + random(static_cast<std::uint32_t>(k), 1, r.seed)) - 0.5f);
            scratch = std::max(scratch, 1 - smooth(0.0f, 0.0015f, line));
        }
        scratch *= std::clamp(noise(u, v, 8, 8, r.seed + 4) * 2, 0.0f, 1.0f) * r.wear;
        Vec3 steel = r.base * (1 + 0.04f * brushed - 0.06f * smudge * r.wear);
        float rough = std::clamp(r.roughness + 0.08f * brushed + 0.1f * smudge * r.wear - 0.1f * scratch, 0.05f, 1.0f);
        float h = 0.00002f * brushed - 0.00004f * scratch;
        float metalness = 1;
        if (rusty) {
            float warp = fbm(u, v, 4, 3, r.seed + 5) * 0.35f;
            float patch = fbm(u + warp, v - warp, 4, 6, r.seed + 6) * 0.5f + 0.5f;
            float mask = smooth(0.62f - 0.4f * r.wear, 0.7f - 0.4f * r.wear, patch);
            float flake = noise(u, v, 128, 128, r.seed + 7) * 0.5f + 0.5f;
            Vec3 rust = mixed(r.second, r.second * Vec3{0.62f, 0.5f, 0.45f}, flake);
            steel = mixed(steel, rust, mask);
            rough = between(rough, 0.88f + 0.1f * flake, mask);
            metalness = 1 - mask;
            h += mask * (0.0004f + 0.0003f * flake);
        }
        c.albedo[i] = steel;
        c.height[i] = h;
        c.roughness[i] = rough;
        c.metal[i] = metalness;
    });
}

void sand(Canvas &c, const SurfaceRecipe &r) {
    c.each([&](std::size_t i, float u, float v) {
        float drift = fbm(u, v, 3, 3, r.seed) * 0.8f;
        float ripple = std::sin((u * 7 + v * 2 + drift) * 2 * kPi);
        ripple = ripple * 0.5f + 0.5f;
        ripple = std::pow(ripple, 1.6f);
        float grain = noise(u, v, 512, 512, r.seed + 1) * 0.6f + noise(u, v, 256, 256, r.seed + 2) * 0.4f;
        float tone = fbm(u, v, 6, 3, r.seed + 3) * 0.5f + 0.5f;
        c.albedo[i] = mixed(r.second, r.base, tone * 0.6f + 0.4f * ripple) * (1 + 0.12f * grain);
        c.height[i] = 0.012f * ripple + 0.0003f * grain;
        c.roughness[i] = std::clamp(r.roughness + 0.04f * grain, 0.6f, 1.0f);
    });
}

void marble(Canvas &c, const SurfaceRecipe &r) {
    c.each([&](std::size_t i, float u, float v) {
        float turbulence = fbm(u, v, 3, 6, r.seed) * 1.4f + fbm(u, v, 6, 4, r.seed + 1) * 0.5f;
        float s = std::fabs(std::sin((u * 2 + v * 3 + turbulence) * 2 * kPi));
        float vein = 1 - smooth(0.0f, 0.12f, s);
        float fine = 1 - smooth(0.0f, 0.05f, std::fabs(std::sin((u * 5 - v * 4 + turbulence * 2.2f) * 2 * kPi)));
        float cloud = fbm(u, v, 4, 4, r.seed + 2) * 0.5f + 0.5f;
        Vec3 colour = r.base * (0.92f + 0.08f * cloud);
        colour = mixed(colour, r.second, std::clamp(vein * 0.85f + fine * 0.35f, 0.0f, 1.0f));
        c.albedo[i] = colour;
        c.height[i] = 0.00005f * cloud;
        c.roughness[i] = std::clamp(r.roughness + 0.05f * cloud * r.wear + 0.04f * vein, 0.03f, 1.0f);
    });
}

void plaster(Canvas &c, const SurfaceRecipe &r) {
    c.each([&](std::size_t i, float u, float v) {
        float trowel = fbm(u, v, 3, 5, r.seed);
        float sweep = noise(u, v, 6, 3, r.seed + 1);
        float grain = noise(u, v, 256, 256, r.seed + 2);
        float stain = std::clamp(fbm(u, v, 2, 4, r.seed + 3) * 0.9f + 0.1f, 0.0f, 1.0f) * r.wear;
        c.albedo[i] = mixed(r.base, r.second, stain) * (1 + 0.05f * trowel + 0.03f * grain);
        c.height[i] = 0.0012f * trowel + 0.0006f * sweep + 0.00015f * grain;
        c.roughness[i] = std::clamp(r.roughness + 0.05f * grain - 0.1f * std::max(sweep, 0.0f), 0.4f, 1.0f);
    });
}

void asphalt(Canvas &c, const SurfaceRecipe &r) {
    c.each([&](std::size_t i, float u, float v) {
        Cell stone = worley(u * 90, v * 90, 90, r.seed, 1);
        float aggregate = smooth(0.08f, 0.2f, stone.f2 - stone.f1);
        float bright = random(stone.id, 1, r.seed);
        float wear = std::clamp(fbm(u, v, 4, 4, r.seed + 1) * 0.7f + 0.4f, 0.0f, 1.0f) * r.wear;
        float grain = noise(u, v, 512, 512, r.seed + 2);
        Vec3 binder = r.base * (1 + 0.1f * grain);
        Vec3 chips = mixed(r.base, r.second, 0.3f + 0.7f * bright);
        c.albedo[i] = mixed(binder, chips, aggregate * (0.3f + 0.7f * wear));
        c.height[i] = 0.002f * aggregate * (0.5f + 0.5f * bright) + 0.0002f * grain;
        c.roughness[i] = std::clamp(r.roughness - 0.1f * aggregate * wear + 0.04f * grain, 0.5f, 1.0f);
    });
}

void grass(Canvas &c, const SurfaceRecipe &r) {
    Vec3 soil{0.09f, 0.065f, 0.04f};
    c.each([&](std::size_t i, float u, float v) {
        float clump = fbm(u, v, 4, 4, r.seed) * 0.5f + 0.5f;
        float along = noise(u, v, 384, 64, r.seed + 1) * 0.5f + 0.5f;
        float across = noise(u, v, 64, 384, r.seed + 2) * 0.5f + 0.5f;
        float blade = std::pow(std::max(along, across), 2.2f);
        float bare = smooth(0.32f, 0.12f, clump * 0.7f + 0.3f * (noise(u, v, 24, 24, r.seed + 3) * 0.5f + 0.5f)) * r.wear;
        float dry = std::clamp(fbm(u, v, 3, 3, r.seed + 4) * 0.8f + 0.3f, 0.0f, 1.0f);
        Vec3 leaf = mixed(r.base, r.second, dry * 0.6f + 0.25f * blade) * (0.7f + 0.55f * blade);
        c.albedo[i] = mixed(leaf, soil, bare * (1 - blade * 0.5f));
        c.height[i] = 0.008f * blade * (1 - bare) + 0.003f * clump;
        c.roughness[i] = std::clamp(r.roughness - 0.12f * blade, 0.55f, 1.0f);
        c.occlusion[i] = 0.55f + 0.45f * blade;
    });
}

void earth(Canvas &c, const SurfaceRecipe &r) {
    Vec3 stoneColour{0.2f, 0.19f, 0.17f};
    c.each([&](std::size_t i, float u, float v) {
        Cell stone = worley(u * 40, v * 40, 40, r.seed, 1);
        float kept = random(stone.id, 3, r.seed) > 0.6f ? 1.0f : 0.0f;
        float pebble = smooth(0.06f, 0.28f, stone.f2 - stone.f1) * kept;
        float shade = random(stone.id, 5, r.seed);
        float tone = fbm(u, v, 4, 5, r.seed + 1) * 0.5f + 0.5f;
        float grain = noise(u, v, 512, 512, r.seed + 2);
        float crack = 1 - smooth(0.0f, 0.04f, std::fabs(fbm(u, v, 6, 3, r.seed + 3))) * 1.0f;
        crack *= r.wear;
        Vec3 dirt = mixed(r.base, r.second, tone) * (1 + 0.12f * grain) * (1 - 0.35f * crack);
        c.albedo[i] = mixed(dirt, stoneColour * (0.7f + 0.6f * shade), pebble);
        c.height[i] = 0.005f * pebble + 0.002f * tone + 0.0003f * grain - 0.0015f * crack;
        c.roughness[i] = std::clamp(r.roughness + 0.04f * grain - 0.15f * pebble, 0.5f, 1.0f);
    });
}

void snow(Canvas &c, const SurfaceRecipe &r) {
    c.each([&](std::size_t i, float u, float v) {
        float drift = fbm(u, v, 3, 4, r.seed);
        float ripple = std::sin((u * 3 + v + drift * 0.6f) * 2 * kPi) * 0.5f + 0.5f;
        float grain = noise(u, v, 512, 512, r.seed + 1);
        float crust = fbm(u, v, 8, 3, r.seed + 2) * 0.5f + 0.5f;
        c.albedo[i] = mixed(r.second, r.base, 0.65f + 0.35f * ripple) * (1 + 0.02f * grain);
        c.height[i] = 0.004f * ripple + 0.0015f * drift + 0.0006f * crust + 0.0001f * grain;
        c.roughness[i] = std::clamp(r.roughness + 0.12f * grain - 0.1f * crust * r.wear, 0.3f, 1.0f);
    });
}

void ripstop(Canvas &c, const SurfaceRecipe &r) {
    const int threads = 64, grid = 16;
    c.each([&](std::size_t i, float u, float v) {
        float x = u * threads, y = v * threads;
        int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
        bool warpOver = ((ix + iy) & 1) == 0;
        float warp = std::sin(kPi * (x - std::floor(x)));
        float weft = std::sin(kPi * (y - std::floor(y)));
        bool heavy = ix % grid == 0 || iy % grid == 0;
        float top = warpOver ? warp : weft;
        float h = top * (heavy ? 1.7f : 1.0f);
        float fibre = noise(u, v, 512, 512, r.seed) * 0.5f + 0.5f;
        float fade = fbm(u, v, 2, 3, r.seed + 1) * r.wear;
        c.albedo[i] = r.base * (0.86f + 0.14f * top + 0.04f * fibre - 0.12f * fade) * (heavy ? 0.94f : 1.0f);
        c.height[i] = 0.00012f * h + 0.00001f * fibre;
        c.roughness[i] = std::clamp(r.roughness + 0.12f * (1 - top) + 0.05f * fade, 0.25f, 1.0f);
        c.occlusion[i] = 0.75f + 0.25f * top;
    });
}

void fleece(Canvas &c, const SurfaceRecipe &r) {
    c.each([&](std::size_t i, float u, float v) {
        float pile = fbm(u, v, 24, 4, r.seed) * 0.5f + 0.5f;
        float tuft = noise(u, v, 96, 96, r.seed + 1) * 0.5f + 0.5f;
        float pill = smooth(0.78f, 0.9f, noise(u, v, 40, 40, r.seed + 2) * 0.5f + 0.5f) * r.wear;
        float fibre = noise(u, v, 512, 512, r.seed + 3) * 0.5f + 0.5f;
        float h = pile * 0.6f + tuft * 0.4f;
        c.albedo[i] = mixed(r.base, r.second, 0.3f * pill) * (0.8f + 0.25f * h + 0.05f * fibre);
        c.height[i] = 0.0006f * h + 0.0004f * pill + 0.00005f * fibre;
        c.roughness[i] = std::clamp(r.roughness + 0.05f * fibre, 0.7f, 1.0f);
        c.occlusion[i] = 0.7f + 0.3f * h;
    });
}

float tileMetres(SurfaceKind kind) {
    switch (kind) {
    case SurfaceKind::Bricks: return 0.9f;
    case SurfaceKind::Planks: return 1.2f;
    case SurfaceKind::Tiles: return 1.2f;
    case SurfaceKind::Cobbles: return 1.2f;
    case SurfaceKind::Concrete: return 2.0f;
    case SurfaceKind::Rock: return 2.0f;
    case SurfaceKind::Metal: return 0.5f;
    case SurfaceKind::Rust: return 1.0f;
    case SurfaceKind::Sand: return 2.0f;
    case SurfaceKind::Marble: return 1.2f;
    case SurfaceKind::Plaster: return 2.0f;
    case SurfaceKind::Asphalt: return 1.0f;
    case SurfaceKind::Grass: return 1.5f;
    case SurfaceKind::Earth: return 1.5f;
    case SurfaceKind::Snow: return 3.0f;
    case SurfaceKind::Ripstop: return 0.04f;
    case SurfaceKind::Fleece: return 0.1f;
    }
    return 1;
}

std::vector<std::uint8_t> encodeColours(const std::vector<Vec3> &colours) {
    std::vector<std::uint8_t> out(colours.size() * 4);
    for (std::size_t i = 0; i < colours.size(); ++i) {
        out[i * 4] = toByte(encodeLinear(colours[i].x));
        out[i * 4 + 1] = toByte(encodeLinear(colours[i].y));
        out[i * 4 + 2] = toByte(encodeLinear(colours[i].z));
        out[i * 4 + 3] = 255;
    }
    return out;
}

}

float decodeSrgb(float encoded) {
    float x = std::clamp(encoded, 0.0f, 1.0f);
    return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

int mipCount(int width, int height) {
    int n = 1, largest = std::max(width, height);
    while (largest > 1) {
        largest /= 2;
        ++n;
    }
    return n;
}

int TextureData::levelWidth(int level) const { return std::max(width >> level, 1); }
int TextureData::levelHeight(int level) const { return std::max(height >> level, 1); }

const std::uint8_t *TextureData::levelBytes(int level) const {
    if (level < 0 || level >= levelCount()) return nullptr;
    return levels[static_cast<std::size_t>(level)].data();
}

std::size_t TextureData::levelSize(int level) const {
    if (level < 0 || level >= levelCount()) return 0;
    return levels[static_cast<std::size_t>(level)].size();
}

Vec4 TextureData::texel(int level, int x, int y) const {
    if (level < 0 || level >= levelCount()) return {};
    int w = levelWidth(level), h = levelHeight(level);
    x = wrap(x, w);
    y = wrap(y, h);
    const std::uint8_t *p = levels[static_cast<std::size_t>(level)].data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
    if (encoding == Encoding::Srgb) {
        const auto &t = srgbTable();
        return {t[p[0]], t[p[1]], t[p[2]], static_cast<float>(p[3]) / 255.0f};
    }
    return {static_cast<float>(p[0]) / 255.0f, static_cast<float>(p[1]) / 255.0f, static_cast<float>(p[2]) / 255.0f, static_cast<float>(p[3]) / 255.0f};
}

Vec4 TextureData::average(int level) const {
    if (level < 0 || level >= levelCount()) return {};
    int w = levelWidth(level), h = levelHeight(level);
    Vec4 sum;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) sum = sum + texel(level, x, y);
    return sum * (1.0f / static_cast<float>(w * h));
}

void buildMips(TextureData &texture) {
    if (texture.width <= 0 || texture.height <= 0 || texture.levels.empty()) return;
    texture.levels.resize(1);
    int count = mipCount(texture.width, texture.height);
    const auto &table = srgbTable();
    for (int level = 1; level < count; ++level) {
        const std::vector<std::uint8_t> &from = texture.levels[static_cast<std::size_t>(level - 1)];
        int fw = texture.levelWidth(level - 1), fh = texture.levelHeight(level - 1);
        int w = texture.levelWidth(level), h = texture.levelHeight(level);
        std::vector<std::uint8_t> to(static_cast<std::size_t>(w * h * 4));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                float sum[4] = {0, 0, 0, 0};
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) {
                        int sx = std::min(x * 2 + dx, fw - 1), sy = std::min(y * 2 + dy, fh - 1);
                        const std::uint8_t *p = from.data() + (static_cast<std::size_t>(sy) * static_cast<std::size_t>(fw) + static_cast<std::size_t>(sx)) * 4;
                        for (int k = 0; k < 4; ++k) {
                            float value = static_cast<float>(p[k]) / 255.0f;
                            if (texture.encoding == Encoding::Srgb && k < 3) value = table[p[k]];
                            if (texture.encoding == Encoding::Normal && k < 3) value = value * 2 - 1;
                            sum[k] += value * 0.25f;
                        }
                    }
                std::uint8_t *q = to.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
                if (texture.encoding == Encoding::Normal) {
                    float l = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
                    if (l < 1e-6f) {
                        sum[0] = 0;
                        sum[1] = 0;
                        sum[2] = 1;
                        l = 1;
                    }
                    for (int k = 0; k < 3; ++k) q[k] = toByte(sum[k] / l * 0.5f + 0.5f);
                } else if (texture.encoding == Encoding::Srgb) {
                    for (int k = 0; k < 3; ++k) q[k] = toByte(encodeLinear(sum[k]));
                } else {
                    for (int k = 0; k < 3; ++k) q[k] = toByte(sum[k]);
                }
                q[3] = toByte(sum[3]);
            }
        texture.levels.push_back(std::move(to));
    }
}

TextureData makeTexture(int width, int height, Encoding encoding, const std::vector<std::uint8_t> &rgba) {
    TextureData t;
    if (width <= 0 || height <= 0 || rgba.size() < static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4) return t;
    t.width = width;
    t.height = height;
    t.encoding = encoding;
    t.levels.emplace_back(rgba.begin(), rgba.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4));
    buildMips(t);
    return t;
}

TextureData textureFromBytes(int width, int height, Encoding encoding, const std::uint8_t *rgba) {
    if (!rgba || width <= 0 || height <= 0) return {};
    std::vector<std::uint8_t> copy(rgba, rgba + static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    return makeTexture(width, height, encoding, copy);
}

TextureData solidTexture(Vec4 value, Encoding encoding) {
    auto channel = [&](float c) { return toByte(encoding == Encoding::Srgb ? encodeLinear(c) : c); };
    std::vector<std::uint8_t> px = {channel(value.x), channel(value.y), channel(value.z), toByte(value.w)};
    return makeTexture(1, 1, encoding, px);
}

float HeightMap::at(int x, int y) const {
    if (width <= 0 || height <= 0) return 0;
    return values[static_cast<std::size_t>(wrap(y, height)) * static_cast<std::size_t>(width) + static_cast<std::size_t>(wrap(x, width))];
}

TextureData normalsFromHeight(const HeightMap &height, float strength) {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(height.width * height.height * 4));
    float step = 2 * std::max(height.texelMetres, 1e-9f);
    for (int y = 0; y < height.height; ++y)
        for (int x = 0; x < height.width; ++x) {
            float du = (height.at(x + 1, y) - height.at(x - 1, y)) / step * strength;
            float dv = (height.at(x, y + 1) - height.at(x, y - 1)) / step * strength;
            Vec3 n = normalize(Vec3{-du, dv, 1});
            std::uint8_t *q = out.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(height.width) + static_cast<std::size_t>(x)) * 4;
            q[0] = toByte(n.x * 0.5f + 0.5f);
            q[1] = toByte(n.y * 0.5f + 0.5f);
            q[2] = toByte(n.z * 0.5f + 0.5f);
            q[3] = 255;
        }
    return makeTexture(height.width, height.height, Encoding::Normal, out);
}

std::vector<float> cavity(const HeightMap &height, int radius, float depth) {
    int w = height.width, h = height.height;
    if (w <= 0 || h <= 0 || height.values.size() < static_cast<std::size_t>(w * h)) return {};
    std::vector<float> across(static_cast<std::size_t>(w * h)), blurred(static_cast<std::size_t>(w * h)), out(static_cast<std::size_t>(w * h), 1.0f);
    radius = std::max(radius, 1);
    float weight = 1.0f / static_cast<float>(2 * radius + 1);
    for (int y = 0; y < h; ++y) {
        float sum = 0;
        for (int k = -radius; k <= radius; ++k) sum += height.at(k, y);
        for (int x = 0; x < w; ++x) {
            across[static_cast<std::size_t>(y * w + x)] = sum * weight;
            sum += height.at(x + radius + 1, y) - height.at(x - radius, y);
        }
    }
    for (int x = 0; x < w; ++x) {
        float sum = 0;
        for (int k = -radius; k <= radius; ++k) sum += across[static_cast<std::size_t>(wrap(k, h) * w + x)];
        for (int y = 0; y < h; ++y) {
            blurred[static_cast<std::size_t>(y * w + x)] = sum * weight;
            sum += across[static_cast<std::size_t>(wrap(y + radius + 1, h) * w + x)] - across[static_cast<std::size_t>(wrap(y - radius, h) * w + x)];
        }
    }
    for (int i = 0; i < w * h; ++i) {
        float below = blurred[static_cast<std::size_t>(i)] - height.values[static_cast<std::size_t>(i)];
        out[static_cast<std::size_t>(i)] = std::clamp(1 - std::max(below, 0.0f) / std::max(depth, 1e-9f), 0.2f, 1.0f);
    }
    return out;
}

float periodicNoise(float x, float y, int periodX, int periodY, std::uint32_t seed) {
    periodX = std::max(periodX, 1);
    periodY = std::max(periodY, 1);
    int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy);
    auto corner = [&](int cx, int cy, float dx, float dy) {
        std::uint32_t h = procedural::hash(wrap(cx, periodX), wrap(cy, periodY), seed);
        float angle = procedural::unit(h) * 2 * kPi;
        return std::cos(angle) * dx + std::sin(angle) * dy;
    };
    float a = corner(ix, iy, fx, fy), b = corner(ix + 1, iy, fx - 1, fy);
    float c = corner(ix, iy + 1, fx, fy - 1), d = corner(ix + 1, iy + 1, fx - 1, fy - 1);
    float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    float value = (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
    return std::clamp(value * 1.414f, -1.0f, 1.0f);
}

float periodicFbm(float x, float y, int periodX, int periodY, int octaves, std::uint32_t seed) {
    float sum = 0, amplitude = 0.5f, norm = 0;
    for (int o = 0; o < octaves; ++o) {
        int scale = 1 << o;
        sum += periodicNoise(x * static_cast<float>(scale), y * static_cast<float>(scale), periodX * scale, periodY * scale, seed + static_cast<std::uint32_t>(o) * 101u) * amplitude;
        norm += amplitude;
        amplitude *= 0.5f;
    }
    return norm > 0 ? sum / norm : 0;
}

SurfaceRecipe surfaceRecipe(SurfaceKind kind, std::uint32_t seed) {
    SurfaceRecipe r;
    r.kind = kind;
    r.seed = seed;
    auto linear = [](float r, float g, float b) { return Vec3{decodeSrgb(r), decodeSrgb(g), decodeSrgb(b)}; };
    switch (kind) {
    case SurfaceKind::Bricks:
        r.base = linear(0.58f, 0.27f, 0.19f);
        r.second = linear(0.66f, 0.63f, 0.58f);
        r.roughness = 0.82f;
        break;
    case SurfaceKind::Planks:
        r.base = linear(0.55f, 0.36f, 0.2f);
        r.second = linear(0.33f, 0.19f, 0.09f);
        r.roughness = 0.5f;
        r.wear = 0.3f;
        break;
    case SurfaceKind::Tiles:
        r.base = linear(0.78f, 0.75f, 0.7f);
        r.second = linear(0.62f, 0.58f, 0.52f);
        r.roughness = 0.28f;
        r.wear = 0.3f;
        break;
    case SurfaceKind::Cobbles:
        r.base = linear(0.52f, 0.5f, 0.47f);
        r.second = linear(0.4f, 0.36f, 0.32f);
        r.roughness = 0.75f;
        r.wear = 0.6f;
        break;
    case SurfaceKind::Concrete:
        r.base = linear(0.6f, 0.59f, 0.56f);
        r.second = linear(0.46f, 0.45f, 0.43f);
        r.roughness = 0.88f;
        r.wear = 0.5f;
        break;
    case SurfaceKind::Rock:
        r.base = linear(0.55f, 0.52f, 0.48f);
        r.second = linear(0.3f, 0.28f, 0.26f);
        r.roughness = 0.85f;
        break;
    case SurfaceKind::Metal:
        r.base = Vec3{0.56f, 0.57f, 0.58f};
        r.second = Vec3{0.56f, 0.57f, 0.58f};
        r.roughness = 0.3f;
        r.wear = 0.3f;
        break;
    case SurfaceKind::Rust:
        r.base = Vec3{0.56f, 0.57f, 0.58f};
        r.second = linear(0.45f, 0.21f, 0.09f);
        r.roughness = 0.35f;
        r.wear = 0.5f;
        break;
    case SurfaceKind::Sand:
        r.base = linear(0.8f, 0.7f, 0.53f);
        r.second = linear(0.66f, 0.55f, 0.4f);
        r.roughness = 0.94f;
        break;
    case SurfaceKind::Marble:
        r.base = linear(0.9f, 0.89f, 0.86f);
        r.second = linear(0.42f, 0.42f, 0.44f);
        r.roughness = 0.12f;
        r.wear = 0.2f;
        break;
    case SurfaceKind::Plaster:
        r.base = linear(0.84f, 0.8f, 0.72f);
        r.second = linear(0.66f, 0.6f, 0.5f);
        r.roughness = 0.9f;
        r.wear = 0.35f;
        break;
    case SurfaceKind::Asphalt:
        r.base = linear(0.1f, 0.1f, 0.1f);
        r.second = linear(0.36f, 0.35f, 0.33f);
        r.roughness = 0.9f;
        r.wear = 0.5f;
        break;
    case SurfaceKind::Grass:
        r.base = linear(0.3f, 0.4f, 0.13f);
        r.second = linear(0.52f, 0.48f, 0.25f);
        r.roughness = 0.9f;
        r.wear = 0.5f;
        break;
    case SurfaceKind::Earth:
        r.base = linear(0.42f, 0.32f, 0.22f);
        r.second = linear(0.3f, 0.22f, 0.15f);
        r.roughness = 0.92f;
        r.wear = 0.5f;
        break;
    case SurfaceKind::Snow:
        r.base = linear(0.96f, 0.97f, 0.99f);
        r.second = linear(0.82f, 0.86f, 0.93f);
        r.roughness = 0.55f;
        r.wear = 0.5f;
        break;
    case SurfaceKind::Ripstop:
        r.base = linear(0.75f, 0.2f, 0.12f);
        r.second = r.base;
        r.roughness = 0.5f;
        r.wear = 0.3f;
        break;
    case SurfaceKind::Fleece:
        r.base = linear(0.3f, 0.36f, 0.42f);
        r.second = linear(0.42f, 0.46f, 0.5f);
        r.roughness = 0.92f;
        r.wear = 0.4f;
        break;
    }
    return r;
}

SurfaceMaps computeSurface(const SurfaceRecipe &recipe) {
    int size = std::clamp(recipe.size, 8, 4096);
    SurfaceMaps maps;
    maps.metresPerTile = tileMetres(recipe.kind);
    Canvas c(size, maps.metresPerTile);
    switch (recipe.kind) {
    case SurfaceKind::Bricks: bricks(c, recipe); break;
    case SurfaceKind::Planks: planks(c, recipe); break;
    case SurfaceKind::Tiles: tiles(c, recipe); break;
    case SurfaceKind::Cobbles: cobbles(c, recipe); break;
    case SurfaceKind::Concrete: concrete(c, recipe); break;
    case SurfaceKind::Rock: rock(c, recipe); break;
    case SurfaceKind::Metal: metal(c, recipe, false); break;
    case SurfaceKind::Rust: metal(c, recipe, true); break;
    case SurfaceKind::Sand: sand(c, recipe); break;
    case SurfaceKind::Marble: marble(c, recipe); break;
    case SurfaceKind::Plaster: plaster(c, recipe); break;
    case SurfaceKind::Asphalt: asphalt(c, recipe); break;
    case SurfaceKind::Grass: grass(c, recipe); break;
    case SurfaceKind::Earth: earth(c, recipe); break;
    case SurfaceKind::Snow: snow(c, recipe); break;
    case SurfaceKind::Ripstop: ripstop(c, recipe); break;
    case SurfaceKind::Fleece: fleece(c, recipe); break;
    }
    HeightMap height;
    height.width = size;
    height.height = size;
    height.texelMetres = maps.metresPerTile / static_cast<float>(size);
    height.values = c.height;
    float lowest = *std::min_element(c.height.begin(), c.height.end()), highest = *std::max_element(c.height.begin(), c.height.end());
    std::vector<float> open = cavity(height, std::max(size / 64, 2), std::max((highest - lowest) * 0.6f, 1e-5f));
    maps.albedo = makeTexture(size, size, Encoding::Srgb, encodeColours(c.albedo));
    maps.normal = normalsFromHeight(height, 1);
    std::vector<std::uint8_t> orm(static_cast<std::size_t>(size * size * 4));
    for (std::size_t i = 0; i < c.height.size(); ++i) {
        orm[i * 4] = toByte(open[i] * c.occlusion[i]);
        orm[i * 4 + 1] = toByte(c.roughness[i]);
        orm[i * 4 + 2] = toByte(c.metal[i]);
        orm[i * 4 + 3] = 255;
    }
    maps.orm = makeTexture(size, size, Encoding::Linear, orm);
    return maps;
}

float tilesPerMetre(const SurfaceMaps &maps) { return maps.metresPerTile > 0 ? 1 / maps.metresPerTile : 1; }

namespace {

int levelOfWidth(const TextureData &t, int size) {
    for (int l = 0; l < t.levelCount(); ++l)
        if (t.levelWidth(l) == size && t.levelHeight(l) == size) return l;
    return -1;
}

void placeTile(std::vector<std::uint8_t> &atlas, int size, int tile, const TextureData &source, std::array<std::uint8_t, 4> neutral, Vec3 colour) {
    int margin = size / 4, cell = size + margin * 2;
    int ox = (tile % 2) * cell, oy = (tile / 2) * cell, stride = cell * 2;
    int level = source.empty() ? -1 : levelOfWidth(source, size);
    bool recolour = colour.x >= 0 && level >= 0 && source.encoding == Encoding::Srgb;
    Vec3 scale{1, 1, 1};
    if (recolour) {
        double sum[3] = {0, 0, 0};
        const std::uint8_t *bytes = source.levelBytes(level);
        for (int i = 0; i < size * size; ++i)
            for (int k = 0; k < 3; ++k) sum[k] += decodeSrgb(static_cast<float>(bytes[i * 4 + k]) / 255.0f);
        double count = static_cast<double>(size) * size;
        scale = {colour.x / static_cast<float>(std::max(sum[0] / count, 1e-4)), colour.y / static_cast<float>(std::max(sum[1] / count, 1e-4)),
                 colour.z / static_cast<float>(std::max(sum[2] / count, 1e-4))};
    }
    for (int row = 0; row < cell; ++row)
        for (int column = 0; column < cell; ++column) {
            int x = (column + size - margin) % size, y = (row + size - margin) % size;
            std::size_t to = (static_cast<std::size_t>(oy + row) * static_cast<std::size_t>(stride) + static_cast<std::size_t>(ox + column)) * 4;
            if (level < 0) {
                for (int k = 0; k < 4; ++k) atlas[to + static_cast<std::size_t>(k)] = neutral[static_cast<std::size_t>(k)];
                continue;
            }
            const std::uint8_t *from = source.levelBytes(level) + (static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x)) * 4;
            if (recolour) {
                float c[3] = {scale.x, scale.y, scale.z};
                for (int k = 0; k < 3; ++k)
                    atlas[to + static_cast<std::size_t>(k)] = toByte(encodeLinear(std::clamp(decodeSrgb(static_cast<float>(from[k]) / 255.0f) * c[k], 0.0f, 1.0f)));
                atlas[to + 3] = 255;
            } else {
                for (int k = 0; k < 4; ++k) atlas[to + static_cast<std::size_t>(k)] = from[k];
            }
        }
}

}

SurfaceMaps terrainAtlas(const SurfaceMaps &rock, const SurfaceMaps &ground, const SurfaceMaps &shore, const SurfaceMaps &snow,
                         Vec3 rockColour, Vec3 groundColour, Vec3 shoreColour, Vec3 snowColour) {
    const SurfaceMaps *layers[4] = {&rock, &ground, &shore, &snow};
    Vec3 colours[4] = {rockColour, groundColour, shoreColour, snowColour};
    int size = 4096;
    for (const SurfaceMaps *m : layers)
        for (const TextureData *t : {&m->albedo, &m->normal, &m->orm})
            if (!t->empty()) size = std::min(size, std::min(t->width, t->height));
    int power = 8;
    while (power * 2 <= size) power *= 2;
    size = power;
    int width = (size + size / 4 * 2) * 2;
    std::size_t bytes = static_cast<std::size_t>(width) * static_cast<std::size_t>(width) * 4;
    std::vector<std::uint8_t> albedo(bytes), normal(bytes), orm(bytes);
    for (int i = 0; i < 4; ++i) {
        Vec3 c = colours[i];
        std::array<std::uint8_t, 4> plain{toByte(encodeLinear(std::clamp(c.x, 0.0f, 1.0f))), toByte(encodeLinear(std::clamp(c.y, 0.0f, 1.0f))),
                                          toByte(encodeLinear(std::clamp(c.z, 0.0f, 1.0f))), 255};
        if (c.x < 0) plain = {128, 128, 128, 255};
        placeTile(albedo, size, i, layers[i]->albedo, plain, c);
        placeTile(normal, size, i, layers[i]->normal, {128, 128, 255, 255}, Vec3{-1, -1, -1});
        placeTile(orm, size, i, layers[i]->orm, {255, 230, 0, 255}, Vec3{-1, -1, -1});
    }
    SurfaceMaps out;
    out.albedo = makeTexture(width, width, Encoding::Srgb, albedo);
    out.normal = makeTexture(width, width, Encoding::Normal, normal);
    out.orm = makeTexture(width, width, Encoding::Linear, orm);
    out.metresPerTile = 1;
    return out;
}

}
