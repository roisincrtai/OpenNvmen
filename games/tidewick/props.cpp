#include "art.hpp"
#include "paint.hpp"

namespace tidewick {

using namespace paint;

namespace {

constexpr float kDensity = 64;

Lighting neutral() {
    Lighting l;
    l.key = {-0.35f, 0.7f, 0.62f};
    l.keyColour = {0.6f, 0.6f, 0.6f, 1};
    l.ambient = {0.5f, 0.5f, 0.52f, 1};
    l.rimColour = {0.22f, 0.25f, 0.3f, 1};
    l.sky = {0.55f, 0.6f, 0.7f, 1};
    return l;
}

int frameOf(numen::render::Atlas &atlas, float w, float h) {
    int f = atlas.add(int(std::lround(w * kDensity)), int(std::lround(h * kDensity)));
    return f < 0 ? atlas.white() : f;
}

int store(numen::render::Atlas &atlas, const Pixels &px, float w, float h) {
    int f = frameOf(atlas, w, h);
    if (f != atlas.white()) px.commit(atlas, f);
    return f;
}

Stuff stuff(Rgba c, float shine = 0.1f, float gloss = 16, float grain = 0.08f, float grainScale = 30, float wet = 0.4f, std::uint32_t seed = 1) {
    Stuff s;
    s.colour = c;
    s.shine = shine;
    s.gloss = gloss;
    s.grain = grain;
    s.grainScale = grainScale;
    s.wet = wet;
    s.seed = seed;
    return s;
}

struct Window {
    Vec2 low, high;
    bool lit;
    bool arch;
};

void surfaceFill(Pixels &px, Vec2 low, Vec2 high, const std::function<Rgba(Vec2, float &)> &colourHeight, const Lighting &light, float strength,
                 float wet) {
    float e = 1 / px.scale();
    px.region(low, high, [&](Vec2 p) {
        if (p.x < low.x || p.x > high.x || p.y < low.y || p.y > high.y) return Rgba{0, 0, 0, 0};
        float h0 = 0, hx = 0, hy = 0;
        Rgba c = colourHeight(p, h0);
        colourHeight(p + v2(e, 0), hx);
        colourHeight(p + v2(0, e), hy);
        if (c.a <= 0) return c;
        Vec3 n = numen::normalize(v3(-(hx - h0) / e * strength, -(hy - h0) / e * strength, 1));
        Stuff s = stuff(c, 0.08f, 18, 0, 1, wet);
        Rgba out = shadeWith(s, n, p, light);
        out.a = c.a;
        return out;
    });
}

Rgba brickAt(Vec2 p, float &h, std::uint32_t seed) {
    const float course = 0.12f;
    float row = std::floor(p.y / course);
    float local = p.y / course - row;
    float shift = std::fmod(row, 2.0f) == 0 ? 0 : 0.12f;
    float x = std::fmod(p.x + shift + 100, 0.24f) / 0.24f;
    int index = int(std::floor((p.x + shift + 100) / 0.24f));
    float tone = hash01(index, int(row), seed);
    Rgba c = mix(hex(0x5e3428), hex(0x7a4632), tone);
    float m = std::min(std::min(x, 1 - x) * 0.24f, std::min(local, 1 - local) * course);
    float soot = fbm(v2(p.x * 0.6f, p.y * 0.9f), 4, seed + 3);
    float tex = fbm(p * 30.0f, 2, seed + 5);
    c = scale(c, 0.8f + 0.3f * tex);
    c = mix(c, hex(0x1c1816), smooth(0.45f, 0.8f, soot) * 0.6f);
    float rain = fbm(v2(p.x * 14.0f, p.y * 0.5f), 2, seed + 7);
    c = scale(c, 1 - 0.2f * smooth(0.55f, 0.8f, rain));
    if (m < 0.011f) {
        h = 0;
        return mix(hex(0x55524c), hex(0x222120), smooth(0.45f, 0.8f, soot));
    }
    h = 0.02f + tex * 0.008f;
    return c;
}

Rgba renderAt(Vec2 p, float &h, std::uint32_t seed) {
    float big = fbm(p * 0.8f, 5, seed);
    float stain = fbm(v2(p.x * 6.0f, p.y * 0.35f), 3, seed + 3);
    float tex = fbm(p * 25.0f, 3, seed + 5);
    Rgba c = mix(hex(0x9a968a), hex(0x7c7a72), big);
    c = scale(c, 0.85f + 0.2f * tex);
    c = mix(c, hex(0x3a3c36), smooth(0.5f, 0.85f, stain) * 0.55f);
    float crack = ridge(p * 2.5f, 4, seed + 9);
    if (crack > 0.94f) c = scale(c, 0.6f);
    h = tex * 0.01f + big * 0.02f;
    return c;
}

Rgba boardsAt(Vec2 p, float &h, std::uint32_t seed) {
    const float board = 0.2f;
    float row = std::floor(p.y / board);
    float local = p.y / board - row;
    float grain = fbm(v2(p.x * 2.0f, p.y * 40.0f + row), 3, seed + std::uint32_t(row));
    Rgba c = scale(hex(0x2a2624), 0.7f + 0.5f * grain);
    float weather = fbm(p * 3.0f, 4, seed + 1);
    c = mix(c, hex(0x4a4a48), smooth(0.6f, 0.85f, weather) * 0.5f);
    h = local * 0.03f;
    if (local < 0.1f) {
        h = 0;
        c = scale(c, 0.5f);
    }
    return c;
}

Rgba slateAt(Vec2 p, float &h, std::uint32_t seed) {
    const float course = 0.16f;
    float row = std::floor(p.y / course);
    float local = p.y / course - row;
    float shift = std::fmod(row, 2.0f) == 0 ? 0 : 0.11f;
    float x = std::fmod(p.x + shift + 100, 0.22f) / 0.22f;
    int index = int(std::floor((p.x + shift + 100) / 0.22f));
    Rgba c = mix(hex(0x33373e), hex(0x45434a), hash01(index, int(row), seed));
    c = scale(c, 0.8f + 0.3f * fbm(p * 20.0f, 2, seed + 2));
    h = local * 0.03f;
    if (local < 0.1f || std::min(x, 1 - x) < 0.03f) c = scale(c, 0.6f);
    return c;
}

void windowPane(Pixels &px, const Window &w, const Lighting &light, std::uint32_t seed) {
    Vec2 low = w.low, high = w.high;
    draw(px, rectShape(low - v2(0.06f, 0.08f), high + v2(0.06f, 0.06f), 0.03f), stuff(hex(0x6a665c), 0.05f, 12, 0.1f, 20, 0.5f, seed), light, 0.08f, 0.5f);
    float midX = (low.x + high.x) * 0.5f;
    px.region(low, high, [&](Vec2 p) {
        if (p.x < low.x || p.x > high.x || p.y < low.y || p.y > high.y) return Rgba{0, 0, 0, 0};
        if (w.arch) {
            float r = (high.x - low.x) * 0.5f;
            Vec2 c{midX, high.y - r};
            if (p.y > c.y && numen::length(p - c) > r) return Rgba{0, 0, 0, 0};
        }
        float bars = std::min(std::fabs(p.x - midX), std::fabs(std::fmod(p.y - low.y + 10, (high.y - low.y) / 3.0f)));
        if (bars < 0.025f) return hex(0x2a2622);
        float sky = (p.y - low.y) / (high.y - low.y);
        float streak = fbm(v2(p.x * 20.0f, p.y * 2.0f), 2, seed + 3);
        Rgba glass = mix(hex(0x10151c), hex(0x3a4656), sky * 0.6f + streak * 0.25f);
        if (w.lit) glass = mix(glass, hex(0x4a3420), 0.6f);
        return glass;
    });
    draw(px, rectShape(v2(low.x - 0.1f, low.y - 0.12f), v2(high.x + 0.1f, low.y - 0.02f), 0.02f), stuff(hex(0x8a867a), 0.05f, 12, 0.08f, 20, 0.6f), light, 0.06f, 0.4f);
}

void windowGlow(Pixels &px, const Window &w, std::uint32_t seed) {
    if (!w.lit) return;
    Vec2 low = w.low, high = w.high;
    float midX = (low.x + high.x) * 0.5f;
    Dice dice(seed);
    float curtain = dice.range(0.1f, 0.35f);
    px.region(low - v2(0.3f, 0.3f), high + v2(0.3f, 0.3f), [&](Vec2 p) {
        Vec2 q{std::clamp(p.x, low.x, high.x), std::clamp(p.y, low.y, high.y)};
        float out = numen::length(p - q);
        if (out > 0) return Rgba{1.0f, 0.62f, 0.3f, 0.18f * std::pow(std::max(0.0f, 1 - out / 0.3f), 2.0f)};
        if (w.arch) {
            float r = (high.x - low.x) * 0.5f;
            Vec2 c{midX, high.y - r};
            if (p.y > c.y && numen::length(p - c) > r) return Rgba{0, 0, 0, 0};
        }
        float bars = std::min(std::fabs(p.x - midX), std::fabs(std::fmod(p.y - low.y + 10, (high.y - low.y) / 3.0f)));
        if (bars < 0.025f) return Rgba{0, 0, 0, 0};
        float u = (p.x - low.x) / (high.x - low.x), v = (p.y - low.y) / (high.y - low.y);
        float side = std::min(u, 1 - u);
        float drape = side < curtain ? 0.35f : 1.0f;
        float warm = 0.55f + 0.45f * (1 - v) + 0.1f * fbm(p * 8.0f, 2, seed);
        return Rgba{1.0f, 0.6f + 0.15f * warm, 0.28f + 0.1f * warm, 0.75f * warm * drape};
    });
}

void facade(numen::render::Atlas &atlas, Frames &frames, int type) {
    const float W = 5, H = 8;
    const Lighting light = neutral();
    Pixels body(int(W * kDensity), int(H * kDensity), kDensity);
    Pixels lit(int(W * kDensity), int(H * kDensity), kDensity);
    std::uint32_t seed = 1000 + std::uint32_t(type) * 77;
    float eave = type == 2 ? 5.6f : 6.4f;
    Vec2 wallLow{0.2f, 0}, wallHigh{4.8f, eave};
    if (type == 0) surfaceFill(body, wallLow, wallHigh, [&](Vec2 p, float &h) { return brickAt(p, h, seed); }, light, 1.4f, 0.4f);
    if (type == 1) surfaceFill(body, wallLow, wallHigh, [&](Vec2 p, float &h) { return renderAt(p, h, seed); }, light, 1.4f, 0.35f);
    if (type == 2) surfaceFill(body, wallLow, wallHigh, [&](Vec2 p, float &h) { return boardsAt(p, h, seed); }, light, 1.2f, 0.45f);
    std::vector<Vec2> roof;
    if (type == 0) roof = {{0.0f, eave}, {5.0f, eave}, {2.5f, 7.9f}};
    else if (type == 1) roof = {{0.0f, eave}, {5.0f, eave}, {4.4f, 7.6f}, {0.6f, 7.6f}};
    else roof = {{0.1f, eave}, {4.9f, eave}, {2.5f, 7.4f}};
    {
        Shape s = poly(roof, 0.05f);
        draw(body, s, [&](Vec2 p, Vec3 n) {
            float h = 0;
            Rgba c = type == 0 ? scale(slateAt(p, h, seed + 9), 0.95f) : slateAt(p, h, seed + 9);
            return shadeWith(stuff(c, 0.2f, 40, 0.05f, 30, 0.75f, seed), n, p, light);
        }, 0.12f, 0.5f);
        draw(body, rectShape(v2(0.0f, eave - 0.12f), v2(5.0f, eave + 0.04f), 0.02f), stuff(hex(0x2c2e30), 0.3f, 30, 0.05f, 20, 0.8f), light, 0.1f, 0.5f);
    }
    if (type == 1) {
        draw(body, rectShape(v2(3.3f, 7.0f), v2(4.0f, 8.0f), 0.03f), stuff(hex(0x6a3a2c), 0.05f, 10, 0.15f, 40, 0.4f), light, 0.08f, 0.4f);
        draw(body, rectShape(v2(3.2f, 7.85f), v2(4.1f, 7.98f), 0.02f), stuff(hex(0x5a5650), 0.05f, 10, 0.1f, 30, 0.5f), light, 0.04f, 0.3f);
    }
    std::vector<Window> windows;
    Dice dice(seed + 5);
    if (type == 0) {
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 3; ++col) {
                float x = 0.75f + float(col) * 1.35f, y = 2.6f + float(row) * 1.8f;
                windows.push_back({{x, y}, {x + 0.8f, y + 1.25f}, dice.unit() < 0.4f, true});
            }
    } else if (type == 1) {
        for (int row = 0; row < 2; ++row)
            for (int col = 0; col < 2; ++col) {
                if (row == 0 && col == 0) continue;
                float x = 0.85f + float(col) * 2.2f, y = 1.0f + float(row) * 2.6f;
                windows.push_back({{x, y}, {x + 0.95f, y + 1.5f}, dice.unit() < 0.5f, false});
            }
    } else {
        windows.push_back({{0.9f, 3.0f}, {1.6f, 3.8f}, dice.unit() < 0.6f, false});
        windows.push_back({{3.2f, 3.2f}, {3.9f, 4.0f}, dice.unit() < 0.4f, false});
        windows.push_back({{2.1f, 5.9f}, {2.9f, 6.6f}, dice.unit() < 0.7f, false});
    }
    for (std::size_t i = 0; i < windows.size(); ++i) {
        windowPane(body, windows[i], light, seed + std::uint32_t(i));
        windowGlow(lit, windows[i], seed + 50 + std::uint32_t(i));
    }
    if (type == 0) {
        Shape door = poly({{1.6f, 0}, {3.4f, 0}, {3.4f, 1.6f}, {2.5f, 2.2f}, {1.6f, 1.6f}}, 0.06f);
        draw(body, door, [&](Vec2 p, Vec3 n) {
            float g = fbm(v2(p.x * 3.0f, p.y * 30.0f), 3, seed + 21);
            float plank = std::fabs(std::fmod(p.x * 5.0f, 1.0f) - 0.5f);
            Rgba c = scale(hex(0x2e3a30), 0.7f + 0.4f * g);
            if (plank > 0.46f) c = scale(c, 0.5f);
            return shadeWith(stuff(c, 0.05f, 10, 0, 1, 0.4f), n, p, light);
        }, 0.12f, 0.6f);
        draw(body, limb(v2(2.5f, eave - 0.4f), v2(2.5f, eave + 0.9f), 0.09f, 0.09f), stuff(hex(0x3a2e24), 0.05f, 10, 0.2f, 40, 0.4f), light);
        draw(body, limb(v2(2.5f, eave + 0.7f), v2(3.6f, eave + 0.7f), 0.08f, 0.08f), stuff(hex(0x3a2e24), 0.05f, 10, 0.2f, 40, 0.4f), light);
    } else if (type == 1) {
        draw(body, rectShape(v2(0.8f, 0), v2(1.8f, 2.1f), 0.04f), stuff(hex(0x1e2c3a), 0.25f, 30, 0.05f, 30, 0.5f), light, 0.1f, 0.6f);
        draw(body, rectShape(v2(0.95f, 0.15f), v2(1.65f, 1.0f), 0.03f), stuff(hex(0x1a2633), 0.2f, 30, 0.05f, 30, 0.5f), light, 0.04f, 0.4f);
        draw(body, rectShape(v2(0.95f, 1.15f), v2(1.65f, 1.85f), 0.03f), stuff(hex(0x1a2633), 0.2f, 30, 0.05f, 30, 0.5f), light, 0.04f, 0.4f);
        draw(body, blob(v2(1.55f, 1.05f), v2(0.04f, 0.04f)), stuff(hex(0xa08040), 0.8f, 60, 0, 1, 0.5f), light);
        windowPane(body, {{0.95f, 2.2f}, {1.65f, 2.5f}, true, false}, light, seed + 90);
        windowGlow(lit, {{0.95f, 2.2f}, {1.65f, 2.5f}, true, false}, seed + 91);
    } else {
        draw(body, rectShape(v2(2.0f, 0), v2(3.0f, 2.2f), 0.04f), stuff(hex(0x3a2c22), 0.05f, 10, 0.25f, 40, 0.4f), light, 0.1f, 0.6f);
    }
    draw(body, limb(v2(4.65f, 0.1f), v2(4.65f, eave), 0.045f, 0.045f), stuff(hex(0x2a2c2e), 0.4f, 40, 0.05f, 20, 0.7f), light, 0.05f, 0.4f);
    body.darken(v2(0, 0), v2(W, 1.2f), [&](Vec2 p) { return 0.65f + 0.35f * smooth(0.0f, 1.2f, p.y); });
    frames.facade[std::size_t(type)] = store(atlas, body, W, H);
    frames.facadeLit[std::size_t(type)] = store(atlas, lit, W, H);
}

void lampPost(numen::render::Atlas &atlas, Frames &frames) {
    const float W = 0.8f, H = 3.6f;
    const Lighting light = neutral();
    Pixels px(int(W * kDensity), int(H * kDensity), kDensity);
    Stuff iron = stuff(hex(0x23282a), 0.45f, 40, 0.06f, 40, 0.8f, 31);
    draw(px, rectShape(v2(0.22f, 0), v2(0.58f, 0.32f), 0.05f), iron, light);
    draw(px, limb(v2(0.4f, 0.3f), v2(0.4f, 2.8f), 0.07f, 0.045f), iron, light);
    for (float y : {0.6f, 1.2f, 1.8f}) draw(px, blob(v2(0.4f, y), v2(0.09f, 0.035f)), iron, light, 0.03f, 0.3f);
    draw(px, limb(v2(0.12f, 2.62f), v2(0.68f, 2.62f), 0.025f, 0.025f), iron, light);
    draw(px, poly({{0.2f, 2.82f}, {0.6f, 2.82f}, {0.68f, 3.3f}, {0.12f, 3.3f}}, 0.02f), stuff(hex(0x2c3036), 0.9f, 90, 0, 1, 0.9f), light, 0.03f, 0.3f);
    for (float x : {0.2f, 0.4f, 0.6f}) draw(px, limb(v2(x, 2.82f), v2(x + (x - 0.4f) * 0.2f, 3.3f), 0.014f, 0.014f), iron, light, 0.0f);
    draw(px, poly({{0.06f, 3.3f}, {0.74f, 3.3f}, {0.4f, 3.52f}}, 0.03f), iron, light);
    draw(px, blob(v2(0.4f, 3.55f), v2(0.04f, 0.05f)), iron, light);
    frames.post = store(atlas, px, W, H);
    Pixels glowPx(int(W * kDensity), int(H * kDensity), kDensity);
    glowPx.region(v2(0.15f, 2.8f), v2(0.65f, 3.32f), [&](Vec2 p) {
        if (p.y < 2.82f || p.y > 3.3f) return Rgba{0, 0, 0, 0};
        float half = 0.2f + (p.y - 2.82f) / 0.48f * 0.08f;
        if (std::fabs(p.x - 0.4f) > half) return Rgba{0, 0, 0, 0};
        float d = numen::length(v2((p.x - 0.4f) / 0.12f, (p.y - 3.0f) / 0.16f));
        float core = std::exp(-d * d * 1.5f);
        return Rgba{1.0f, 0.75f + 0.2f * core, 0.42f + 0.4f * core, 0.45f + 0.55f * core};
    });
    frames.postLit = store(atlas, glowPx, W, H);
}

void beacon(numen::render::Atlas &atlas, Frames &frames) {
    const float W = 1.8f, H = 4.8f;
    const Lighting light = neutral();
    Pixels px(int(W * kDensity), int(H * kDensity), kDensity);
    Stuff iron = stuff(hex(0x262a2c), 0.45f, 40, 0.06f, 40, 0.8f, 41);
    draw(px, poly({{0.35f, 0}, {1.45f, 0}, {1.25f, 0.4f}, {0.55f, 0.4f}}, 0.05f), stuff(hex(0x5a5850), 0.05f, 12, 0.15f, 20, 0.6f), light);
    draw(px, limb(v2(0.9f, 0.35f), v2(0.9f, 3.6f), 0.11f, 0.08f), iron, light);
    draw(px, limb(v2(0.9f, 1.2f), v2(0.45f, 0.4f), 0.04f, 0.04f), iron, light);
    draw(px, limb(v2(0.9f, 1.2f), v2(1.35f, 0.4f), 0.04f, 0.04f), iron, light);
    draw(px, limb(v2(0.5f, 3.2f), v2(1.3f, 3.2f), 0.03f, 0.03f), iron, light);
    draw(px, poly({{0.45f, 3.6f}, {1.35f, 3.6f}, {1.45f, 4.35f}, {0.35f, 4.35f}}, 0.02f), stuff(hex(0x2a3038), 0.9f, 90, 0, 1, 0.9f), light, 0.03f, 0.3f);
    for (float x : {0.45f, 0.75f, 1.05f, 1.35f}) draw(px, limb(v2(x, 3.6f), v2(x + (x - 0.9f) * 0.2f, 4.35f), 0.02f, 0.02f), iron, light, 0.0f);
    draw(px, poly({{0.25f, 4.35f}, {1.55f, 4.35f}, {0.9f, 4.72f}}, 0.03f), iron, light);
    frames.beacon = store(atlas, px, W, H);
    Pixels glowPx(int(W * kDensity), int(H * kDensity), kDensity);
    glowPx.region(v2(0.35f, 3.55f), v2(1.45f, 4.4f), [&](Vec2 p) {
        if (p.y < 3.6f || p.y > 4.35f) return Rgba{0, 0, 0, 0};
        float half = 0.45f + (p.y - 3.6f) / 0.75f * 0.1f;
        if (std::fabs(p.x - 0.9f) > half) return Rgba{0, 0, 0, 0};
        float flame = fbm(v2(p.x * 6.0f, p.y * 3.0f), 3, 47);
        float d = numen::length(v2((p.x - 0.9f) / 0.3f, (p.y - 3.85f) / 0.35f));
        float core = std::exp(-d * d * 1.2f) * (0.7f + 0.5f * flame);
        return Rgba{1.0f, 0.7f + 0.25f * core, 0.35f + 0.45f * core, 0.4f + 0.6f * std::min(core, 1.0f)};
    });
    frames.beaconLit = store(atlas, glowPx, W, H);
}

void smallProps(numen::render::Atlas &atlas, Frames &frames) {
    const Lighting light = neutral();
    {
        Pixels px(int(0.6f * kDensity), int(0.8f * kDensity), kDensity);
        Stuff iron = stuff(hex(0x2a2c2c), 0.4f, 30, 0.12f, 30, 0.7f, 51);
        draw(px, limb(v2(0.3f, 0.05f), v2(0.3f, 0.55f), 0.2f, 0.17f), iron, light);
        draw(px, blob(v2(0.3f, 0.62f), v2(0.25f, 0.1f)), iron, light);
        frames.bollard = store(atlas, px, 0.6f, 0.8f);
    }
    {
        Pixels px(int(0.8f * kDensity), int(1.0f * kDensity), kDensity);
        draw(px, poly({{0.08f, 0.02f}, {0.72f, 0.02f}, {0.78f, 0.5f}, {0.72f, 0.98f}, {0.08f, 0.98f}, {0.02f, 0.5f}}, 0.25f), [&](Vec2 p, Vec3 n) {
            float g = fbm(v2(p.x * 8.0f, p.y * 2.0f), 3, 61);
            float stave = std::fabs(std::fmod(p.x * 7.0f, 1.0f) - 0.5f);
            Rgba c = scale(hex(0x5a4030), 0.65f + 0.45f * g);
            if (stave > 0.46f) c = scale(c, 0.6f);
            float hoop = std::min(std::fabs(p.y - 0.2f), std::fabs(p.y - 0.8f));
            if (hoop < 0.04f) c = hex(0x2a2a2a);
            return shadeWith(stuff(c, hoop < 0.04f ? 0.4f : 0.08f, 30, 0, 1, 0.6f), n, p, light);
        });
        frames.barrel = store(atlas, px, 0.8f, 1.0f);
    }
    {
        Pixels px(int(kDensity), int(kDensity), kDensity);
        draw(px, rectShape(v2(0.03f, 0.02f), v2(0.97f, 0.96f), 0.06f), [&](Vec2 p, Vec3 n) {
            float g = fbm(v2(p.x * 2.0f, p.y * 30.0f), 3, 71);
            float slat = std::fabs(std::fmod(p.y * 4.0f, 1.0f) - 0.5f);
            Rgba c = scale(hex(0x6a5644), 0.6f + 0.45f * g);
            if (slat > 0.46f) c = scale(c, 0.45f);
            float frame = std::min({p.x - 0.03f, 0.97f - p.x, p.y - 0.02f, 0.96f - p.y});
            if (frame < 0.1f) c = scale(hex(0x56442f), 0.7f + 0.3f * g);
            float diag = std::fabs((p.x - 0.03f) - (p.y - 0.02f));
            if (diag < 0.06f && frame > 0.08f) c = scale(hex(0x5a4834), 0.75f + 0.3f * g);
            return shadeWith(stuff(c, 0.05f, 12, 0, 1, 0.5f), n, p, light);
        });
        frames.crate = store(atlas, px, 1, 1);
    }
    {
        Pixels px(int(1.6f * kDensity), int(0.7f * kDensity), kDensity);
        Dice dice(81);
        for (int i = 0; i < 14; ++i) {
            Vec2 c{dice.range(0.2f, 1.4f), dice.range(0.1f, 0.35f)};
            draw(px, blob(c, v2(dice.range(0.15f, 0.3f), dice.range(0.08f, 0.16f)), dice.range(-0.5f, 0.5f)), [&](Vec2 p, Vec3 n) {
                float mesh = std::fabs(std::sin(p.x * 60.0f + p.y * 30.0f)) * std::fabs(std::sin(p.x * 60.0f - p.y * 30.0f));
                Rgba col = scale(hex(0x3a4a40), 0.6f + 0.5f * mesh);
                Rgba out = shadeWith(stuff(col, 0.05f, 10, 0.1f, 40, 0.6f), n, p, light);
                out.a = 0.75f + 0.25f * mesh;
                return out;
            }, 0.04f, 0.3f);
        }
        for (int i = 0; i < 3; ++i) {
            Vec2 c{0.35f + float(i) * 0.45f, 0.42f + dice.range(0.0f, 0.1f)};
            draw(px, blob(c, v2(0.09f, 0.09f)), stuff(hex(0xa04a2a), 0.4f, 40, 0.05f, 20, 0.7f), light);
        }
        frames.net = store(atlas, px, 1.6f, 0.7f);
    }
    {
        Pixels px(int(0.7f * kDensity), int(0.9f * kDensity), kDensity);
        Stuff iron = stuff(hex(0x34302c), 0.5f, 40, 0.1f, 30, 0.7f, 91);
        draw(px, rectShape(v2(0.05f, 0.62f), v2(0.65f, 0.86f), 0.04f), iron, light);
        draw(px, limb(v2(0.35f, 0.62f), v2(0.35f, 0.45f), 0.05f, 0.05f), iron, light);
        Shape ring = blob(v2(0.35f, 0.27f), v2(0.2f, 0.2f));
        draw(px, ring, [&](Vec2 p, Vec3 n) {
            float d = numen::length(p - v2(0.35f, 0.27f));
            if (d < 0.13f) return Rgba{0, 0, 0, 0};
            float t = (d - 0.13f) / 0.07f;
            Vec3 nn = numen::normalize(v3((p.x - 0.35f) / d * (t - 0.5f) * 2, (p.y - 0.27f) / d * (t - 0.5f) * 2, 0.8f));
            (void)n;
            return shadeWith(stuff(hex(0x4a4038), 0.7f, 50, 0.1f, 30, 0.8f), nn, p, light);
        });
        frames.ring = store(atlas, px, 0.7f, 0.9f);
    }
    {
        Pixels px(int(1.0f * kDensity), int(0.6f * kDensity), kDensity);
        for (float x : {0.25f, 0.7f}) {
            draw(px, limb(v2(x, 0.0f), v2(x, 0.48f), 0.13f, 0.1f), stuff(hex(0x8a5a40), 0.05f, 10, 0.12f, 30, 0.5f), light);
            draw(px, blob(v2(x, 0.5f), v2(0.12f, 0.04f)), stuff(hex(0x6a4434), 0.05f, 10, 0.1f, 30, 0.5f), light);
        }
        frames.pots = store(atlas, px, 1.0f, 0.6f);
    }
    {
        Pixels px(int(kDensity), int(kDensity), kDensity);
        Stuff iron = stuff(hex(0x22262a), 0.5f, 40, 0.05f, 30, 0.8f, 101);
        draw(px, limb(v2(0, 0.92f), v2(1, 0.92f), 0.035f, 0.035f), iron, light);
        draw(px, limb(v2(0, 0.2f), v2(1, 0.2f), 0.025f, 0.025f), iron, light);
        for (float x : {0.125f, 0.375f, 0.625f, 0.875f}) draw(px, limb(v2(x, 0.0f), v2(x, 0.92f), 0.02f, 0.02f), iron, light);
        frames.rail = store(atlas, px, 1, 1);
    }
    {
        Pixels px(int(kDensity), int(0.4f * kDensity), kDensity);
        Stuff iron = stuff(hex(0x2a2a28), 0.4f, 30, 0.1f, 30, 0.6f, 111);
        draw(px, rectShape(v2(0.05f, 0.0f), v2(0.95f, 0.22f), 0.03f), iron, light);
        for (int i = 0; i < 7; ++i) draw(px, rectShape(v2(0.12f + float(i) * 0.11f, 0.06f), v2(0.17f + float(i) * 0.11f, 0.2f), 0.01f), stuff(hex(0x0a0a0a), 0, 1, 0, 1, 0), light, 0.0f);
        frames.vent = store(atlas, px, 1, 0.4f);
    }
    {
        Pixels px(int(0.25f * kDensity), int(kDensity), kDensity);
        Stuff iron = stuff(hex(0x3a3a3a), 0.6f, 40, 0.1f, 30, 0.7f, 121);
        for (int i = 0; i < 4; ++i) {
            float y = 0.125f + float(i) * 0.25f;
            if (i % 2 == 0) {
                draw(px, blob(v2(0.125f, y), v2(0.07f, 0.15f)), [&](Vec2 p, Vec3 n) {
                    float d = numen::length(v2((p.x - 0.125f) / 0.07f, (p.y - y) / 0.15f));
                    if (d < 0.55f) return Rgba{0, 0, 0, 0};
                    return shadeWith(iron, n, p, light);
                }, 0.0f);
            } else {
                draw(px, limb(v2(0.125f, y - 0.13f), v2(0.125f, y + 0.13f), 0.025f, 0.025f), iron, light, 0.0f);
            }
        }
        frames.chain = store(atlas, px, 0.25f, 1);
    }
    {
        Pixels px(int(4 * kDensity), int(0.6f * kDensity), kDensity);
        Stuff iron = stuff(hex(0x3a3c3a), 0.45f, 40, 0.1f, 20, 0.6f, 131);
        draw(px, limb(v2(0.05f, 0.3f), v2(3.95f, 0.3f), 0.2f, 0.2f), [&](Vec2 p, Vec3 n) {
            float rust = fbm(p * 3.0f, 4, 133);
            Rgba c = mix(hex(0x3a3c3a), hex(0x6a4228), smooth(0.5f, 0.8f, rust));
            return shadeWith(stuff(c, 0.4f * (1 - rust), 40, 0.1f, 40, 0.6f), n, p, light);
        });
        for (float x : {0.15f, 2.0f, 3.85f}) draw(px, rectShape(v2(x - 0.07f, 0.04f), v2(x + 0.07f, 0.56f), 0.03f), iron, light);
        frames.pipe = store(atlas, px, 4, 0.6f);
    }
}

void boat(numen::render::Atlas &atlas, Frames &frames) {
    const float W = 8, H = 4;
    const Lighting light = neutral();
    Pixels px(int(W * kDensity), int(H * kDensity), kDensity);
    std::vector<Vec2> hull = {{0.2f, 1.6f}, {7.8f, 1.8f}, {7.2f, 0.6f}, {6.0f, 0.1f}, {1.6f, 0.1f}, {0.6f, 0.6f}};
    draw(px, poly(hull, 0.3f), [&](Vec2 p, Vec3 n) {
        float strake = std::fmod(p.y * 5.0f + p.x * 0.03f, 1.0f);
        float g = fbm(v2(p.x * 1.5f, p.y * 25.0f), 3, 141);
        Rgba paint = p.y > 1.2f ? hex(0x6a2a24) : hex(0x2a3a44);
        Rgba c = scale(paint, 0.7f + 0.35f * g);
        float wear = fbm(p * 2.5f, 4, 143);
        c = mix(c, hex(0x4a3a2e), smooth(0.6f, 0.85f, wear) * 0.6f);
        if (strake < 0.08f) c = scale(c, 0.6f);
        if (p.y < 0.5f) c = mix(c, hex(0x2a3020), 0.5f);
        return shadeWith(stuff(c, 0.2f, 30, 0, 1, 0.7f), n, p, light);
    }, 0.1f, 0.4f);
    draw(px, limb(v2(0.3f, 1.66f), v2(7.7f, 1.86f), 0.06f, 0.06f), stuff(hex(0x5a4a3a), 0.1f, 20, 0.15f, 30, 0.7f), light);
    for (float x : {1.4f, 3.0f, 5.0f, 6.6f}) draw(px, blob(v2(x, 1.35f), v2(0.16f, 0.2f)), stuff(hex(0x1a1a1a), 0.3f, 20, 0.1f, 20, 0.8f), light);
    draw(px, rectShape(v2(4.6f, 1.8f), v2(6.2f, 3.0f), 0.05f), [&](Vec2 p, Vec3 n) {
        float g = fbm(v2(p.x * 2.0f, p.y * 20.0f), 3, 151);
        Rgba c = scale(hex(0x8a8678), 0.7f + 0.35f * g);
        return shadeWith(stuff(c, 0.08f, 20, 0, 1, 0.6f), n, p, light);
    });
    draw(px, rectShape(v2(4.8f, 2.3f), v2(5.3f, 2.8f), 0.02f), stuff(hex(0x18202a), 0.8f, 80, 0, 1, 0.8f), light, 0.03f, 0.3f);
    draw(px, rectShape(v2(5.5f, 2.3f), v2(6.0f, 2.8f), 0.02f), stuff(hex(0x18202a), 0.8f, 80, 0, 1, 0.8f), light, 0.03f, 0.3f);
    draw(px, rectShape(v2(4.5f, 2.95f), v2(6.3f, 3.12f), 0.03f), stuff(hex(0x3a3a3a), 0.2f, 30, 0.05f, 20, 0.8f), light);
    draw(px, limb(v2(3.0f, 1.8f), v2(3.0f, 3.95f), 0.07f, 0.045f), stuff(hex(0x5a4a38), 0.1f, 20, 0.2f, 30, 0.6f), light);
    draw(px, limb(v2(3.0f, 3.5f), v2(1.4f, 2.0f), 0.025f, 0.02f), stuff(hex(0x5a4a38), 0.1f, 20, 0.1f, 30, 0.6f), light);
    frames.boat = store(atlas, px, W, H);
}

void industry(numen::render::Atlas &atlas, Frames &frames) {
    const Lighting light = neutral();
    {
        const float W = 6, H = 10;
        Pixels px(int(W * kDensity), int(H * kDensity), kDensity);
        auto girder = [&](Vec2 a, Vec2 b, float r) {
            draw(px, limb(a, b, r, r), [&](Vec2 p, Vec3 n) {
                float rust = fbm(p * 2.0f, 4, 161);
                Rgba c = mix(hex(0x5a3a2a), hex(0x3a3e3c), smooth(0.3f, 0.7f, rust));
                return shadeWith(stuff(c, 0.25f, 30, 0.12f, 30, 0.6f), n, p, light);
            }, 0.06f, 0.35f);
        };
        girder(v2(1.0f, 0), v2(1.4f, 8.6f), 0.1f);
        girder(v2(2.4f, 0), v2(2.0f, 8.6f), 0.1f);
        for (int i = 0; i < 8; ++i) {
            float y0 = float(i) * 1.05f, y1 = y0 + 1.05f;
            girder(v2(1.0f + 0.4f * y0 / 8.6f, y0), v2(2.4f - 0.4f * y1 / 8.6f, y1), 0.04f);
            girder(v2(1.0f + 0.4f * y0 / 8.6f, y0 + 0.02f), v2(2.4f - 0.4f * y0 / 8.6f, y0 + 0.02f), 0.035f);
        }
        draw(px, rectShape(v2(0.7f, 8.4f), v2(2.7f, 9.3f), 0.05f), stuff(hex(0x3a4040), 0.2f, 30, 0.12f, 20, 0.7f), light);
        girder(v2(0.2f, 9.2f), v2(5.9f, 9.5f), 0.12f);
        girder(v2(1.7f, 9.3f), v2(5.8f, 9.5f), 0.05f);
        for (int i = 0; i < 6; ++i) {
            float x0 = 1.7f + float(i) * 0.7f;
            girder(v2(x0, 9.32f + float(i) * 0.03f), v2(x0 + 0.7f, 9.5f), 0.025f);
        }
        draw(px, rectShape(v2(0.1f, 8.8f), v2(0.8f, 9.4f), 0.04f), stuff(hex(0x2a2a2a), 0.2f, 20, 0.1f, 20, 0.6f), light);
        frames.crane = store(atlas, px, W, H);
    }
    {
        Pixels px(int(0.8f * kDensity), int(1.0f * kDensity), kDensity);
        Stuff iron = stuff(hex(0x3a3634), 0.5f, 40, 0.12f, 30, 0.7f, 171);
        draw(px, rectShape(v2(0.15f, 0.7f), v2(0.65f, 0.95f), 0.05f), iron, light);
        draw(px, limb(v2(0.4f, 0.7f), v2(0.4f, 0.4f), 0.06f, 0.05f), iron, light);
        draw(px, blob(v2(0.4f, 0.24f), v2(0.17f, 0.17f)), [&](Vec2 p, Vec3 n) {
            float d = numen::length(p - v2(0.4f, 0.24f));
            if (d < 0.1f && p.y > 0.2f) return Rgba{0, 0, 0, 0};
            if (p.x > 0.45f && p.y > 0.24f) return Rgba{0, 0, 0, 0};
            return shadeWith(iron, n, p, light);
        });
        frames.hook = store(atlas, px, 0.8f, 1.0f);
    }
    {
        const float W = 3, H = 4;
        Pixels px(int(W * kDensity), int(H * kDensity), kDensity);
        Pixels lit(int(W * kDensity), int(H * kDensity), kDensity);
        draw(px, limb(v2(1.5f, 0.6f), v2(1.5f, 3.0f), 1.25f, 1.25f), [&](Vec2 p, Vec3 n) {
            float rust = fbm(p * 1.5f, 5, 181);
            float seam = std::fabs(std::fmod(p.y * 1.5f, 1.0f) - 0.5f);
            Rgba c = mix(hex(0x3c4240), hex(0x6a3e26), smooth(0.45f, 0.8f, rust));
            if (seam > 0.47f) c = scale(c, 0.55f);
            for (float x = 0.4f; x < 2.7f; x += 0.22f) {
                float d = numen::length(v2(p.x - x, std::fmod(p.y * 1.5f, 1.0f) / 1.5f - 0.04f));
                if (d < 0.025f) c = scale(c, 1.25f);
            }
            return shadeWith(stuff(c, 0.35f * (1 - rust), 40, 0.1f, 30, 0.55f), n, p, light);
        }, 0.1f, 0.4f);
        draw(px, rectShape(v2(0.4f, 0.0f), v2(2.6f, 0.45f), 0.04f), stuff(hex(0x3a3836), 0.2f, 30, 0.12f, 20, 0.6f), light);
        draw(px, rectShape(v2(1.1f, 0.9f), v2(1.9f, 1.6f), 0.05f), stuff(hex(0x1a1a1a), 0.4f, 40, 0.1f, 20, 0.5f), light);
        draw(px, limb(v2(2.3f, 3.6f), v2(2.3f, 4.0f), 0.18f, 0.18f), stuff(hex(0x2a2a2a), 0.3f, 30, 0.1f, 20, 0.6f), light);
        lit.region(v2(1.15f, 0.95f), v2(1.85f, 1.55f), [&](Vec2 p) {
            float f = fbm(p * 9.0f, 3, 189);
            float grate = std::fabs(std::fmod(p.x * 10.0f, 1.0f) - 0.5f) > 0.38f ? 0.3f : 1.0f;
            return Rgba{1.0f, 0.45f + 0.3f * f, 0.12f + 0.1f * f, (0.6f + 0.4f * f) * grate};
        });
        frames.tank = store(atlas, px, W, H);
        frames.tankLit = store(atlas, lit, W, H);
    }
    for (int k = 0; k < 2; ++k) {
        const float W = 4, H = 3;
        Pixels px(int(W * kDensity), int(H * kDensity), kDensity);
        Dice dice(191 + std::uint32_t(k));
        for (int i = 0; i < 6; ++i) {
            std::vector<Vec2> pts;
            Vec2 c{dice.range(0.6f, 3.4f), dice.range(0.3f, 1.2f)};
            float r = dice.range(0.5f, 1.1f);
            for (int j = 0; j < 9; ++j) {
                float a = float(j) / 9.0f * 6.283f;
                float rr = r * dice.range(0.75f, 1.15f);
                pts.push_back(v2(c.x + std::cos(a) * rr * 1.2f, std::max(0.0f, c.y + std::sin(a) * rr)));
            }
            draw(px, poly(pts, 0.35f), [&](Vec2 p, Vec3 n) {
                float big = fbm(p * 1.5f, 5, 193 + std::uint32_t(i));
                float fine = fbm(p * 18.0f, 3, 197);
                Rgba col = mix(hex(0x3a3a36), hex(0x56524a), big);
                col = scale(col, 0.75f + 0.35f * fine);
                if (p.y < 0.6f) col = mix(col, hex(0x2a3a20), smooth(0.6f, 0.1f, p.y) * 0.7f);
                return shadeWith(stuff(col, 0.15f, 30, 0, 1, 0.8f), n, p, light);
            }, 0.1f, 0.45f);
        }
        frames.rock[std::size_t(k)] = store(atlas, px, W, H);
    }
}

void tower(numen::render::Atlas &atlas, Frames &frames) {
    const float W = 5, H = 16;
    const Lighting light = neutral();
    Pixels px(int(W * kDensity), int(H * kDensity), kDensity);
    Pixels lit(int(W * kDensity), int(H * kDensity), kDensity);
    std::vector<Vec2> body = {{0.6f, 0}, {4.4f, 0}, {3.7f, 12.4f}, {1.3f, 12.4f}};
    draw(px, poly(body, 1.2f), [&](Vec2 p, Vec3 n) {
        float h = 0;
        Rgba c = renderAt(p * 0.8f, h, 201);
        c = mix(c, hex(0xc8c4b8), 0.35f);
        float course = std::fabs(std::fmod(p.y * 2.0f, 1.0f) - 0.5f);
        if (course > 0.47f) c = scale(c, 0.8f);
        float stain = fbm(v2(p.x * 5.0f, p.y * 0.3f), 3, 203);
        c = mix(c, hex(0x5a5a50), smooth(0.5f, 0.8f, stain) * 0.4f);
        return shadeWith(stuff(c, 0.06f, 16, 0.05f, 30, 0.5f), n, p, light);
    }, 0.1f, 0.4f);
    for (float y : {3.0f, 6.5f, 9.5f}) {
        float half = 1.9f - y / 12.4f * 0.7f;
        (void)half;
        draw(px, rectShape(v2(2.25f, y), v2(2.75f, y + 0.8f), 0.03f), stuff(hex(0x141a22), 0.7f, 60, 0, 1, 0.8f), light, 0.06f, 0.5f);
    }
    draw(px, rectShape(v2(0.9f, 12.4f), v2(4.1f, 12.75f), 0.05f), stuff(hex(0x2a2e30), 0.3f, 30, 0.05f, 20, 0.7f), light);
    for (float x = 1.0f; x <= 4.05f; x += 0.25f) draw(px, limb(v2(x, 12.75f), v2(x, 13.4f), 0.02f, 0.02f), stuff(hex(0x22262a), 0.5f, 40, 0, 1, 0.8f), light, 0.0f);
    draw(px, limb(v2(0.95f, 13.4f), v2(4.05f, 13.4f), 0.035f, 0.035f), stuff(hex(0x22262a), 0.5f, 40, 0, 1, 0.8f), light);
    draw(px, rectShape(v2(1.55f, 12.75f), v2(3.45f, 14.7f), 0.02f), stuff(hex(0x1c242c), 0.95f, 120, 0, 1, 0.9f), light, 0.04f, 0.3f);
    for (float x : {1.55f, 2.2f, 2.8f, 3.45f}) draw(px, limb(v2(x, 12.75f), v2(x, 14.7f), 0.03f, 0.03f), stuff(hex(0x2a2e30), 0.5f, 40, 0, 1, 0.8f), light, 0.0f);
    draw(px, poly({{1.35f, 14.7f}, {3.65f, 14.7f}, {3.1f, 15.4f}, {2.5f, 15.6f}, {1.9f, 15.4f}}, 0.25f), stuff(hex(0x2a3a34), 0.45f, 40, 0.08f, 20, 0.8f), light);
    draw(px, limb(v2(2.5f, 15.5f), v2(2.5f, 15.95f), 0.04f, 0.02f), stuff(hex(0x2a2a2a), 0.5f, 40, 0, 1, 0.8f), light);
    draw(px, rectShape(v2(1.9f, 0), v2(3.1f, 1.8f), 0.05f), stuff(hex(0x2a2018), 0.06f, 12, 0.2f, 30, 0.5f), light, 0.1f, 0.6f);
    lit.region(v2(1.55f, 12.75f), v2(3.45f, 14.7f), [&](Vec2 p) {
        float d = numen::length(v2((p.x - 2.5f) / 0.7f, (p.y - 13.7f) / 0.6f));
        float core = std::exp(-d * d * 1.3f);
        return Rgba{1.0f, 0.85f + 0.1f * core, 0.6f + 0.35f * core, 0.35f + 0.65f * core};
    });
    frames.tower = store(atlas, px, W, H);
    frames.towerLit = store(atlas, lit, W, H);
}

}

void paintProps(numen::render::Atlas &atlas, Frames &frames) {
    tower(atlas, frames);
    for (int t = 0; t < 3; ++t) facade(atlas, frames, t);
    industry(atlas, frames);
    boat(atlas, frames);
    lampPost(atlas, frames);
    beacon(atlas, frames);
    smallProps(atlas, frames);
}

}
