#include "art.hpp"
#include "paint.hpp"

namespace tidewick {

using namespace paint;

namespace {

struct Building {
    float x0, x1, base, top;
    int roof;
    Rgba wall;
    float lit;
    int chimneys;
    std::uint32_t seed;
};

int frameOf(numen::render::Atlas &atlas, float w, float h, float density) {
    int f = atlas.add(int(std::lround(w * density)), int(std::lround(h * density)));
    return f < 0 ? atlas.white() : f;
}

float roofAt(const Building &b, float x) {
    float w = b.x1 - b.x0, u = (x - b.x0) / w;
    if (b.roof == 1) return b.top + (0.5f - std::fabs(u - 0.5f)) * w * 0.55f;
    if (b.roof == 2) return b.top + std::max(0.0f, 0.35f - std::fabs(u - 0.5f)) * w * 0.9f;
    return b.top;
}

void building(Pixels &px, const Building &b, float period) {
    float w = b.x1 - b.x0;
    float peak = b.top + w * 0.6f + 1.2f;
    for (float shift : {-period, 0.0f, period}) {
        Building s = b;
        s.x0 += shift;
        s.x1 += shift;
        if (s.x1 < 0 || s.x0 > px.unitsWide()) continue;
        Dice dice(b.seed);
        std::vector<std::pair<float, float>> chimneys;
        for (int c = 0; c < b.chimneys; ++c) chimneys.push_back({s.x0 + dice.range(0.15f, 0.85f) * w, dice.range(0.35f, 0.7f)});
        float cols = std::max(1.0f, std::floor(w / 0.9f));
        float rows = std::max(1.0f, std::floor((b.top - b.base) / 1.1f));
        px.region(v2(s.x0, b.base), v2(s.x1, peak), [&](Vec2 p) {
            float roof = roofAt(s, p.x);
            bool chimney = false;
            for (auto &c : chimneys)
                if (std::fabs(p.x - c.first) < 0.16f && p.y < roofAt(s, c.first) + c.second + 0.25f && p.y > roof - 0.1f) chimney = true;
            if (p.y > roof && !chimney) return Rgba{0, 0, 0, 0};
            float tex = fbm(p * 3.0f, 3, b.seed);
            int kind = int(b.seed % 3u);
            Rgba c = scale(b.wall, 0.8f + 0.35f * tex);
            if (p.y <= b.top && !chimney) {
                if (kind == 0) {
                    float row = p.y / 0.085f;
                    float ri = std::floor(row);
                    float col = p.x / 0.21f + (int(ri) & 1 ? 0.5f : 0.0f);
                    float fu = col - std::floor(col), fv = row - ri;
                    float tone = hash01(int(std::floor(col)), int(ri), b.seed + 3);
                    c = scale(mix(b.wall, Rgba{b.wall.r * 1.25f, b.wall.g * 0.85f, b.wall.b * 0.75f, 1}, tone * 0.6f), 0.78f + 0.34f * tex);
                    if (fu < 0.09f || fv < 0.14f) c = scale(mix(b.wall, Rgba{0.5f, 0.5f, 0.48f, 1}, 0.35f), 0.72f);
                } else if (kind == 1) {
                    float row = p.y / 0.32f;
                    float ri = std::floor(row);
                    float width = 0.55f + 0.4f * hash01(int(ri), 7, b.seed + 5);
                    float col = p.x / width + hash01(int(ri), 3, b.seed + 6);
                    float fu = col - std::floor(col), fv = row - ri;
                    float tone = hash01(int(std::floor(col)), int(ri), b.seed + 4);
                    c = scale(b.wall, 0.82f + 0.3f * tone + 0.2f * (tex - 0.5f));
                    if (fu < 0.04f || fv < 0.07f) c = scale(c, 0.6f);
                } else {
                    float boards = p.x / 0.17f;
                    float fu = boards - std::floor(boards);
                    float grain = fbm(v2(p.x * 40.0f, p.y * 2.0f), 3, b.seed + 8);
                    c = scale(b.wall, 0.7f + 0.45f * grain * (0.7f + 0.3f * hash01(int(std::floor(boards)), 1, b.seed)));
                    if (fu < 0.08f) c = scale(c, 0.55f);
                }
                float streak = fbm(v2(p.x * 14.0f, p.y * 0.7f), 3, b.seed + 15);
                float underEave = 1 - smooth(0.0f, 2.4f, b.top - p.y);
                c = scale(c, 1 - 0.32f * smooth(0.5f, 0.78f, streak) * (0.45f + 0.55f * underEave));
                float rise = clamp01((p.y - b.base) / 0.7f);
                float moss = smooth(0.48f, 0.72f, fbm(p * 7.0f, 3, b.seed + 17)) * (1 - rise);
                c = mix(c, Rgba{0.16f, 0.2f, 0.1f, 1}, moss * 0.65f);
                float sheen = 0.05f + 0.1f * smooth(0.55f, 0.9f, fbm(v2(p.x * 3.0f, p.y * 9.0f), 2, b.seed + 19));
                c = mix(c, Rgba{0.42f, 0.48f, 0.58f, 1}, sheen);
            } else if (!chimney) {
                float row = (roof - p.y) / 0.11f;
                float fv = row - std::floor(row);
                float slate = hash01(int(std::floor(p.x / 0.16f + float(int(row) & 1) * 0.5f)), int(row), b.seed + 21);
                c = scale(Rgba{0.2f, 0.22f, 0.26f, 1}, 0.75f + 0.35f * slate);
                if (fv < 0.12f) c = mix(c, Rgba{0.5f, 0.56f, 0.66f, 1}, 0.35f);
                if (fv > 0.88f) c = scale(c, 0.6f);
            }
            if (p.y > b.top - 0.05f && p.y <= b.top + 0.04f && !chimney) c = scale(c, 0.55f);
            if (chimney) c = scale(b.wall, 0.7f + 0.3f * tex);
            if (p.y < b.top - 0.3f && p.y > b.base + 0.4f && !chimney) {
                float u = (p.x - s.x0) / w * cols, v = (p.y - b.base) / (b.top - b.base) * rows;
                float fu = u - std::floor(u), fv = v - std::floor(v);
                float on = hash01(int(std::floor(u)), int(std::floor(v)), b.seed + 9);
                bool lit = on < b.lit;
                float warm = 0.7f + 0.3f * hash01(int(std::floor(u)), int(std::floor(v)), b.seed + 11);
                if (fu > 0.32f && fu < 0.68f && fv > 0.25f && fv < 0.72f) {
                    bool bar = std::fabs(fu - 0.5f) < 0.03f || std::fabs(fv - 0.52f) < 0.035f;
                    if (lit && !bar) {
                        float inner = 1 - 0.35f * smooth(0.0f, 0.18f, std::fabs(fu - 0.5f) + std::fabs(fv - 0.48f) * 0.5f);
                        return Rgba{1.0f * warm * inner, 0.66f * warm * inner, 0.32f * warm * inner, 1};
                    }
                    if (bar) return scale(c, 0.35f);
                    return mix(scale(c, 0.35f), Rgba{0.3f, 0.36f, 0.46f, 1}, 0.25f * (1 - fv));
                }
                if (fu > 0.28f && fu < 0.72f && fv > 0.19f && fv < 0.25f) c = mix(c, Rgba{0.55f, 0.55f, 0.52f, 1}, 0.4f);
                if (lit) {
                    float dx = std::max(0.0f, std::fabs(fu - 0.5f) - 0.18f), dy = std::max(0.0f, std::max(0.25f - fv, fv - 0.72f));
                    float spill = std::exp(-(dx * dx + dy * dy) * 60.0f) * 0.55f * warm;
                    c = Rgba{c.r + spill * 0.5f, c.g + spill * 0.3f, c.b + spill * 0.12f, c.a};
                }
            }
            return c;
        });
    }
}

void haze(Pixels &px, Rgba fogColour, float amount, float lowMist) {
    for (int y = 0; y < px.height(); ++y)
        for (int x = 0; x < px.width(); ++x) {
            Rgba &c = px.at(x, y);
            if (c.a <= 0) continue;
            Vec2 p = px.point(x, y);
            float emissive = std::max(0.0f, c.r - c.b * 1.6f);
            float mist = amount + lowMist * smooth(px.unitsHigh() * 0.45f, 0.0f, p.y);
            mist = clamp01(mist) * (1 - emissive * 0.5f);
            c.r = mixf(c.r, fogColour.r, mist);
            c.g = mixf(c.g, fogColour.g, mist);
            c.b = mixf(c.b, fogColour.b, mist);
        }
}

void sea(Pixels &px, float horizon, Rgba deep, Rgba near, float roughness, std::uint32_t seed, const std::vector<float> &lights) {
    float period = px.unitsWide();
    px.region(v2(0, 0), v2(period, horizon), [&](Vec2 p) {
        if (p.y > horizon) return Rgba{0, 0, 0, 0};
        float depth = (horizon - p.y) / horizon;
        float wave = wrapped(v2(p.x * 1.2f / (0.3f + depth), p.y * 9.0f / (0.3f + depth)), period * 1.2f / (0.3f + depth), 4, seed);
        float crest = smooth(0.62f, 0.8f, wrapped(v2(p.x * 0.5f, p.y * 3.0f), period * 0.5f, 5, seed + 3)) * roughness * depth;
        Rgba c = mix(deep, near, depth);
        c = scale(c, 0.75f + 0.45f * wave);
        c = mix(c, hex(0x8a96a0), crest * 0.5f);
        float sheen = smooth(0.3f, 0.0f, horizon - p.y) * 0.4f;
        c = mix(c, hex(0x56606c), sheen);
        for (float lx : lights) {
            for (float k : {-1.0f, 0.0f, 1.0f}) {
                float dx = std::fabs(p.x - lx - k * period);
                float spread = 0.08f + depth * 0.5f;
                if (dx < spread) {
                    float shimmer = smooth(0.45f, 0.75f, wave);
                    float a = (1 - dx / spread) * shimmer * (1 - depth * 0.6f);
                    c = mix(c, Rgba{1.0f, 0.7f, 0.38f, 1}, a * 0.8f);
                }
            }
        }
        return c;
    });
}

void ridgeLand(Pixels &px, float base, float height, float rough, Rgba colour, std::uint32_t seed, float period) {
    px.fill([&](Vec2 p) {
        float n = wrapped(v2(p.x * 0.08f, 0.5f), period * 0.08f, 5, seed);
        float r = wrapped(v2(p.x * 0.6f, 1.5f), period * 0.6f, 3, seed + 5);
        float top = base + height * n + rough * r;
        if (p.y > top) return Rgba{0, 0, 0, 0};
        float tex = fbm(p * 2.0f, 4, seed + 7);
        Rgba c = scale(colour, 0.8f + 0.35f * tex);
        float edge = smooth(top - 0.3f, top, p.y);
        c = add(c, scale(Rgba{0.2f, 0.24f, 0.3f, 0}, edge * 0.6f));
        return c;
    });
}

void lighthouseFar(Pixels &px, Vec2 at, float scaleK, Rgba colour) {
    px.region(at - v2(1.2f * scaleK, 0), at + v2(1.2f * scaleK, 6.5f * scaleK), [&](Vec2 p) {
        Vec2 q = (p - at) * (1.0f / scaleK);
        float half = 0.55f - q.y * 0.04f;
        if (q.y < 0 || q.y > 6.2f) return Rgba{0, 0, 0, 0};
        if (q.y < 5.0f && std::fabs(q.x) > half) return Rgba{0, 0, 0, 0};
        if (q.y >= 5.0f && q.y < 5.15f && std::fabs(q.x) > 0.6f) return Rgba{0, 0, 0, 0};
        if (q.y >= 5.15f && q.y < 5.8f && std::fabs(q.x) > 0.32f) return Rgba{0, 0, 0, 0};
        if (q.y >= 5.8f && std::fabs(q.x) > 0.36f * (6.2f - q.y) / 0.4f) return Rgba{0, 0, 0, 0};
        Rgba c = colour;
        if (q.y > 5.15f && q.y < 5.8f) c = scale(colour, 0.6f);
        float shade = 0.75f + 0.3f * (q.x / half * -0.5f + 0.5f);
        return scale(c, shade);
    });
}

void clouds(Pixels &px, std::uint32_t seed, Vec2 moon, float storm) {
    float period = px.unitsWide();
    px.fill([&](Vec2 p) {
        float t = p.y / px.unitsHigh();
        Rgba top = hex(0x121a28), mid = hex(0x27324a), low = hex(0x46506a);
        Rgba c = t > 0.5f ? mix(mid, top, (t - 0.5f) * 2) : mix(low, mid, t * 2);
        c = mix(c, hex(0x4a3a32), smooth(0.25f, 0.0f, t) * 0.5f);
        float big = wrapped(v2(p.x * 0.09f, p.y * 0.16f), period * 0.09f, 6, seed);
        float detail = wrapped(v2(p.x * 0.35f, p.y * 0.6f), period * 0.35f, 5, seed + 3);
        float mass = smooth(0.42f - storm * 0.12f, 0.72f, big + (detail - 0.5f) * 0.35f);
        float toMoon = numen::length(v2((p.x - moon.x) * 0.6f, p.y - moon.y));
        float moonLight = std::exp(-toMoon * toMoon * 0.012f);
        Rgba cloudDark = hex(0x1c2230), cloudLit = hex(0x9aa6ba);
        float edgeLight = smooth(0.55f, 0.2f, mass) * moonLight;
        Rgba cloud = mix(cloudDark, cloudLit, edgeLight * 0.9f + detail * 0.12f);
        c = mix(c, cloud, mass);
        if (toMoon < 0.9f) {
            float disc = smooth(0.9f, 0.8f, toMoon) * (1 - mass * 0.85f);
            c = mix(c, hex(0xd8dce0), disc);
        }
        c = add(c, scale(hex(0x8a96aa), moonLight * 0.22f * (1 - mass * 0.5f)));
        float silver = smooth(0.62f, 0.35f, mass) * smooth(0.05f, 0.4f, mass) * (0.35f + 0.65f * moonLight);
        c = add(c, scale(hex(0xb4bccb), silver * 0.35f));
        float shafts = wrapped(v2(p.x * 1.6f, 0.3f), period * 1.6f, 3, seed + 9);
        c = mix(c, hex(0x2a2e36), smooth(0.55f, 0.8f, shafts) * smooth(0.6f, 0.1f, t) * storm * 0.5f);
        return c;
    });
}

std::vector<Building> street(Dice &dice, float x0, float x1, float base, float minH, float maxH, Rgba wall, float lit, float gapChance, float wMin, float wMax) {
    std::vector<Building> out;
    float x = x0;
    while (x < x1) {
        float w = dice.range(wMin, wMax);
        if (dice.unit() > gapChance) {
            Building b;
            b.x0 = x;
            b.x1 = x + w;
            b.base = base;
            b.top = base + dice.range(minH, maxH);
            b.roof = dice.below(3);
            b.wall = scale(wall, dice.range(0.8f, 1.15f));
            b.lit = lit * dice.range(0.5f, 1.3f);
            b.chimneys = dice.below(3);
            b.seed = std::uint32_t(dice.unit() * 1e6f) + 1;
            out.push_back(b);
        }
        x += w + dice.range(-0.1f, 0.25f);
    }
    return out;
}

void masts(Pixels &px, Dice &dice, int count, float base, Rgba colour) {
    for (int i = 0; i < count; ++i) {
        float x = dice.range(0, px.unitsWide()), h = dice.range(3.0f, 6.0f);
        draw(px, limb(v2(x, base), v2(x + dice.range(-0.1f, 0.1f), base + h), 0.06f, 0.035f), [&](Vec2, Vec3) { return colour; }, 0.0f);
        float yard = base + h * 0.75f;
        draw(px, limb(v2(x - 0.8f, yard), v2(x + 0.8f, yard + 0.05f), 0.025f, 0.025f), [&](Vec2, Vec3) { return colour; }, 0.0f);
        draw(px, limb(v2(x, base + h), v2(x + 2.2f, base + 0.4f), 0.012f, 0.012f), [&](Vec2, Vec3) { return fade(colour, 0.8f); }, 0.0f);
        draw(px, poly({{x - 1.8f, base + 0.6f}, {x + 1.8f, base + 0.6f}, {x + 1.4f, base - 0.3f}, {x - 1.4f, base - 0.3f}}, 0.1f), [&](Vec2, Vec3) { return colour; }, 0.0f);
    }
}

void paintStrips(numen::render::Atlas &atlas, Frames &frames, int level) {
    std::uint32_t seed = 5000 + std::uint32_t(level) * 101;
    Dice dice(seed);
    float storm = 0.5f + 0.12f * float(level);
    {
        const float density = 32;
        Pixels px(int(kSkyWide * density), int(kSkyHigh * density), density);
        clouds(px, seed, v2(40.0f + float(level) * 4.0f, 12.5f - float(level) * 0.4f), storm);
        frames.sky = frameOf(atlas, kSkyWide, kSkyHigh, density);
        px.commit(atlas, frames.sky);
        atlas.extrude(frames.sky);
    }
    Rgba fogFar = hex(0x4a5466), fogMid = hex(0x363e4e);
    {
        const float density = 2048.0f / kFarWide;
        Pixels px(int(kFarWide * density), int(kFarHigh * density), density);
        float horizon = 5.0f;
        std::vector<float> lightsX;
        if (level == 0) {
            ridgeLand(px, horizon, 2.6f, 0.4f, hex(0x1c2026), seed + 1, kFarWide);
            lighthouseFar(px, v2(70.0f, horizon + 2.4f), 0.55f, hex(0x6a6e72));
            Building b{0, 0, 0, 0, 0, {}, 0, 0, 0};
            (void)b;
            for (int i = 0; i < 40; ++i) {
                float x = dice.range(0, kFarWide), y = horizon + dice.range(0.1f, 1.4f);
                if (dice.unit() < 0.5f) lightsX.push_back(x);
                glow(px, v2(x, y), 0.18f, Rgba{1.0f, 0.72f, 0.4f, 0.9f}, 1.5f);
            }
        } else if (level == 1) {
            ridgeLand(px, horizon, 1.4f, 0.3f, hex(0x1a1e24), seed + 1, kFarWide);
            lighthouseFar(px, v2(30.0f, horizon + 1.2f), 0.6f, hex(0x6a6e72));
            for (int i = 0; i < 50; ++i) {
                float x = dice.range(0, kFarWide), y = horizon + dice.range(0.1f, 1.0f);
                lightsX.push_back(x);
                glow(px, v2(x, y), 0.16f, Rgba{1.0f, 0.72f, 0.4f, 0.85f}, 1.5f);
            }
        } else if (level == 2) {
            for (auto &b : street(dice, 0, kFarWide, horizon, 1.5f, 4.0f, hex(0x22262c), 0.12f, 0.2f, 2.0f, 5.0f)) building(px, b, kFarWide);
            for (int i = 0; i < 9; ++i) {
                float x = dice.range(0, kFarWide), h = dice.range(5.0f, 9.0f);
                draw(px, rectShape(v2(x - 0.3f, horizon), v2(x + 0.3f, horizon + h), 0.05f), [&](Vec2, Vec3) { return hex(0x262a30); }, 0.0f);
                glow(px, v2(x, horizon + h - 0.2f), 0.25f, Rgba{1.0f, 0.3f, 0.2f, 0.9f}, 1.5f);
                lightsX.push_back(x);
            }
        } else if (level == 3) {
            horizon = 6.0f;
            for (int i = 0; i < 7; ++i) {
                float x = dice.range(0, kFarWide), w = dice.range(0.8f, 2.4f), h = dice.range(1.5f, 4.5f);
                draw(px, poly({{x - w, horizon - 0.5f}, {x + w, horizon - 0.5f}, {x + w * 0.6f, horizon + h}, {x - w * 0.5f, horizon + h * 0.9f}}, 0.3f),
                     [&](Vec2, Vec3) { return hex(0x23272c); }, 0.0f);
            }
            lighthouseFar(px, v2(48.0f, horizon + 2.8f), 0.9f, hex(0x8a8e90));
            ridgeLand(px, horizon - 1.0f, 3.5f, 0.6f, hex(0x1a1d22), seed + 3, kFarWide);
        } else {
            horizon = 7.0f;
            for (int i = 0; i < 30; ++i) {
                float x = dice.range(0, kFarWide), y = horizon + dice.range(0.05f, 0.4f);
                lightsX.push_back(x);
                glow(px, v2(x, y), 0.12f, Rgba{1.0f, 0.72f, 0.4f, 0.8f}, 1.5f);
            }
        }
        sea(px, horizon, hex(0x161c24), hex(0x0e1218), 0.6f + 0.2f * float(level), seed + 21, lightsX);
        haze(px, fogFar, 0.35f, 0.25f);
        frames.far = frameOf(atlas, kFarWide, kFarHigh, density);
        px.commit(atlas, frames.far);
    }
    {
        const float density = 2048.0f / kMidWide;
        Pixels px(int(kMidWide * density), int(kMidHigh * density), density);
        if (level == 0) {
            ridgeLand(px, 3.0f, 5.0f, 0.6f, hex(0x14181c), seed + 31, kMidWide);
            for (int tier = 0; tier < 3; ++tier) {
                float base = 3.0f + float(tier) * 2.2f;
                for (auto &b : street(dice, 0, kMidWide, base, 1.5f, 3.0f, hex(0x262a2e), 0.3f, 0.25f, 1.6f, 3.2f)) building(px, b, kMidWide);
            }
            draw(px, poly({{30.0f, 9.0f}, {31.4f, 9.0f}, {30.7f, 14.5f}}, 0.1f), [&](Vec2, Vec3) { return hex(0x1e2226); }, 0.0f);
        } else if (level == 1) {
            for (int tier = 0; tier < 2; ++tier) {
                float base = 2.0f + float(tier) * 2.5f;
                for (auto &b : street(dice, 0, kMidWide, base, 2.0f, 3.5f, hex(0x2a2e34), 0.25f, 0.1f, 2.0f, 3.5f)) building(px, b, kMidWide);
            }
        } else if (level == 2) {
            for (auto &b : street(dice, 0, kMidWide, 1.0f, 3.0f, 6.5f, hex(0x2a2a2a), 0.18f, 0.15f, 3.0f, 7.0f)) building(px, b, kMidWide);
            for (int i = 0; i < 6; ++i) {
                float x = dice.range(0, kMidWide);
                for (int k = 0; k < 5; ++k) draw(px, limb(v2(x + float(k) * 0.8f, 4.0f), v2(x + float(k) * 0.8f + 0.8f, 9.0f), 0.05f, 0.05f), [&](Vec2, Vec3) { return hex(0x1e2024); }, 0.0f);
                draw(px, limb(v2(x, 9.0f), v2(x + 7.0f, 9.3f), 0.12f, 0.12f), [&](Vec2, Vec3) { return hex(0x1e2024); }, 0.0f);
            }
        } else if (level == 3) {
            ridgeLand(px, 2.0f, 4.0f, 1.2f, hex(0x181b1e), seed + 33, kMidWide);
            for (int i = 0; i < 30; ++i) {
                float x = dice.range(0, kMidWide);
                draw(px, limb(v2(x, 2.0f), v2(x + dice.range(-0.1f, 0.1f), 3.0f), 0.04f, 0.03f), [&](Vec2, Vec3) { return hex(0x1a1c1e); }, 0.0f);
            }
        } else {
            ridgeLand(px, 1.0f, 2.0f, 0.8f, hex(0x16181c), seed + 35, kMidWide);
        }
        float shoreSea = level >= 3 ? 1.6f : 1.2f;
        sea(px, shoreSea, hex(0x12161c), hex(0x0c0f14), 0.8f, seed + 41, {});
        haze(px, fogMid, 0.2f, 0.25f);
        frames.mid = frameOf(atlas, kMidWide, kMidHigh, density);
        px.commit(atlas, frames.mid);
    }
    {
        const float density = 2040.0f / kNearWide;
        Pixels px(int(kNearWide * density), int(kNearHigh * density), density);
        Rgba dark = hex(0x0e1014);
        if (level == 0) {
            for (auto &b : street(dice, 0, kNearWide, 0.0f, 4.0f, 7.0f, hex(0x16181c), 0.12f, 0.35f, 3.0f, 6.0f)) building(px, b, kNearWide);
            masts(px, dice, 7, 1.0f, dark);
        } else if (level == 1) {
            for (auto &b : street(dice, 0, kNearWide, 0.0f, 2.0f, 4.0f, hex(0x14161a), 0.1f, 0.2f, 2.5f, 5.0f)) building(px, b, kNearWide);
        } else if (level == 2) {
            for (int i = 0; i < 8; ++i) {
                float x = dice.range(0, kNearWide), r = dice.range(1.0f, 2.2f), h = dice.range(3.0f, 6.0f);
                draw(px, rectShape(v2(x - r, 0), v2(x + r, h), 0.3f), [&](Vec2 p, Vec3) {
                    float band = std::fabs(std::fmod(p.y * 1.2f, 1.0f) - 0.5f);
                    return band > 0.46f ? hex(0x0a0b0d) : hex(0x15171a);
                }, 0.0f);
                draw(px, blob(v2(x, h), v2(r, r * 0.3f)), [&](Vec2, Vec3) { return hex(0x15171a); }, 0.0f);
            }
            for (int i = 0; i < 5; ++i) {
                float y = dice.range(2.0f, 7.0f);
                draw(px, limb(v2(0, y), v2(kNearWide, y + dice.range(-0.5f, 0.5f)), 0.12f, 0.12f), [&](Vec2, Vec3) { return hex(0x101214); }, 0.0f);
            }
        } else {
            px.fill([&](Vec2 p) {
                float n = wrapped(v2(p.x * 0.25f, 0.5f), kNearWide * 0.25f, 5, seed + 51);
                float top = 0.5f + 2.5f * n * n + (level == 4 ? 0.0f : 1.0f);
                if (p.y > top) return Rgba{0, 0, 0, 0};
                float tex = fbm(p * 3.0f, 4, seed + 53);
                Rgba c = scale(hex(0x15171a), 0.8f + 0.4f * tex);
                if (p.y > top - 0.15f) c = add(c, Rgba{0.08f, 0.09f, 0.11f, 0});
                return c;
            });
        }
        haze(px, hex(0x101318), 0.08f, 0.1f);
        frames.near = frameOf(atlas, kNearWide, kNearHigh, density);
        px.commit(atlas, frames.near);
    }
}

}

void paintScenery(numen::render::Atlas &atlas, Frames &frames, int level) { paintStrips(atlas, frames, std::clamp(level, 0, 4)); }

}
