#include "art.hpp"
#include "paint.hpp"

namespace tidewick {

using namespace paint;

namespace {

constexpr float kTile = 128;

struct Texel {
    Rgba colour{0, 0, 0, 0};
    float height = 0;
    float shine = 0.05f;
    float gloss = 10;
    float wet = 0;
    float ao = 1;
};

Lighting neutral() {
    Lighting l;
    l.key = {-0.3f, 0.75f, 0.6f};
    l.keyColour = {0.62f, 0.62f, 0.62f, 1};
    l.ambient = {0.5f, 0.5f, 0.52f, 1};
    l.rimColour = {0.2f, 0.22f, 0.26f, 1};
    l.sky = {0.55f, 0.6f, 0.7f, 1};
    return l;
}

void relief(Pixels &px, const std::function<Texel(Vec2)> &f, float strength, const Lighting &light) {
    float e = 1.0f / px.scale();
    for (int y = 0; y < px.height(); ++y)
        for (int x = 0; x < px.width(); ++x) {
            Vec2 p = px.point(x, y);
            Texel t = f(p);
            if (t.colour.a <= 0) continue;
            float hx = f(p + v2(e, 0)).height, hy = f(p + v2(0, e)).height;
            Vec3 n = numen::normalize(v3(-(hx - t.height) / e * strength, -(hy - t.height) / e * strength, 1));
            Stuff s;
            s.colour = t.colour;
            s.shine = t.shine;
            s.gloss = t.gloss;
            s.wet = t.wet;
            s.grain = 0;
            Rgba c = shadeWith(s, n, p, light, t.ao);
            c.a = t.colour.a;
            px.normalNext(n);
            px.over(x, y, c);
        }
}

int frameOf(numen::render::Atlas &atlas, float w, float h, float density) {
    int f = atlas.add(int(std::lround(w * density)), int(std::lround(h * density)));
    return f < 0 ? atlas.white() : f;
}

void commit(numen::render::Atlas &atlas, int frame, const Pixels &px, bool extrude) {
    if (frame == atlas.white()) return;
    px.commit(atlas, frame);
    if (extrude) atlas.extrude(frame);
}

float wrapNoise(Vec2 p, float period, int octaves, std::uint32_t seed) { return wrapped(p, period, octaves, seed); }

Cells periodic(Vec2 p, int count, float jitter, std::uint32_t seed, float rowShift) {
    Cells out;
    int row = int(std::floor(p.y));
    for (int dy = -1; dy <= 1; ++dy) {
        int r = row + dy;
        float shift = (r & 1) ? rowShift : 0;
        int column = int(std::floor(p.x - shift));
        for (int dx = -1; dx <= 1; ++dx) {
            int c = column + dx;
            int w = ((c % count) + count) % count;
            float jx = (hash01(w, r, seed) - 0.5f) * jitter, jy = (hash01(w, r, seed + 7) - 0.5f) * jitter;
            Vec2 centre{float(c) + 0.5f + jx + shift, float(r) + 0.5f + jy};
            Vec2 d = p - centre;
            float dist = numen::length(d);
            if (dist < out.first) {
                out.second = out.first;
                out.first = dist;
                out.centre = centre;
                out.id = mash(std::uint32_t(w) * 73856093U ^ std::uint32_t(r + 1000) * 19349663U ^ seed);
            } else if (dist < out.second) {
                out.second = dist;
            }
        }
    }
    return out;
}

float idUnit(std::uint32_t id, std::uint32_t salt) { return float(mash(id ^ salt) >> 8) / 16777216.0f; }

struct Course {
    float bottom, top;
    std::vector<float> joints;
};

Texel ashlar(Vec2 p, const std::vector<Course> &courses, std::uint32_t seed, Rgba stoneA, Rgba stoneB, float joint, float wetness) {
    Texel t;
    for (const Course &c : courses) {
        if (p.y < c.bottom || p.y >= c.top) continue;
        float left = -10, right = 10;
        for (float j : c.joints) {
            for (float k : {-1.0f, 0.0f, 1.0f}) {
                float x = j + k;
                if (x <= p.x && x > left) left = x;
                if (x > p.x && x < right) right = x;
            }
        }
        float dx = std::min(p.x - left, right - p.x), dy = std::min(p.y - c.bottom, c.top - p.y);
        float d = std::min(dx, dy);
        float id = std::fmod(left + 10.0f, 1.0f) * 13.1f + c.bottom * 7.3f;
        std::uint32_t bid = mash(std::uint32_t(std::lround(id * 100)) ^ seed);
        float pick = idUnit(bid, 3);
        Rgba stone = mix(stoneA, stoneB, pick);
        float chisel = wrapNoise(p * 9.0f, 9.0f, 4, seed + 11);
        float pits = wrapNoise(p * 31.0f, 31.0f, 2, seed + 13);
        float edge = smooth(0.0f, joint * 2.2f, d);
        t.height = edge * (0.8f + 0.2f * chisel) - pits * 0.03f;
        float stain = wrapNoise(v2(p.x * 3, p.y * 1.4f), 3.0f, 4, seed + 17);
        stone = scale(stone, 0.78f + 0.4f * chisel);
        stone = mix(stone, hex(0x2c3028), smooth(0.55f, 0.85f, stain) * 0.55f);
        float streak = wrapNoise(v2(p.x * 22, p.y * 1.2f), 22.0f, 2, seed + 19);
        stone = scale(stone, 1 - 0.18f * smooth(0.6f, 0.9f, streak));
        if (d < joint) {
            float k = d / joint;
            stone = mix(hex(0x1a1c1e), stone, k * k);
            t.wet = wetness;
        } else {
            t.wet = wetness * 0.45f;
        }
        t.colour = stone;
        t.shine = 0.08f;
        t.gloss = 14;
        t.ao = 0.65f + 0.35f * edge;
        return t;
    }
    t.colour = hex(0x1c1e20);
    t.height = 0;
    t.wet = wetness;
    return t;
}

Texel cobbles(Vec2 p, float bandLow, std::uint32_t seed) {
    Texel t;
    float z = (p.y - bandLow) / (1 - bandLow);
    int row = z < 0.42f ? 0 : (z < 0.74f ? 1 : 2);
    float rl = row == 0 ? 0 : (row == 1 ? 0.42f : 0.74f), rh = row == 0 ? 0.42f : (row == 1 ? 0.74f : 1.0f);
    int count = row == 0 ? 5 : (row == 1 ? 6 : 8);
    float local = (z - rl) / (rh - rl);
    Cells c = periodic(v2(p.x * float(count), local * 0.999f + 0.0005f), count, 0.55f, seed + std::uint32_t(row) * 31, row == 1 ? 0.5f : 0.0f);
    float gap = c.second - c.first;
    float stoneMask = smooth(0.04f, 0.16f, gap);
    float dome = std::sqrt(std::max(0.0f, 1 - c.first * c.first * 1.6f));
    Rgba a = hex(0x6f6a62), b = hex(0x4c4f55), r = hex(0x7a6252);
    float pick = idUnit(c.id, 5);
    Rgba stone = pick < 0.45f ? mix(a, b, pick * 2) : mix(b, r, (pick - 0.45f) * 1.6f);
    float grit = wrapNoise(p * 40.0f, 40.0f, 3, seed + 41);
    stone = scale(stone, 0.8f + 0.35f * grit);
    float puddle = smooth(0.62f, 0.75f, wrapNoise(v2(p.x * 2.0f, z * 1.5f), 2.0f, 3, seed + 47));
    t.height = dome * stoneMask * (0.12f + 0.04f * float(2 - row)) + grit * 0.01f;
    Rgba water = hex(0x24282e);
    t.colour = mix(water, stone, stoneMask * (1 - puddle * 0.6f));
    t.wet = 0.55f + 0.45f * (1 - stoneMask) + puddle * 0.4f;
    t.shine = 0.12f;
    t.gloss = 30;
    t.ao = 0.55f + 0.45f * stoneMask;
    float shadeBack = 0.82f + 0.18f * (1 - z);
    t.colour = scale(t.colour, shadeBack);
    return t;
}

void paintCobble(numen::render::Atlas &atlas, TileFrames &tf) {
    const Lighting light = neutral();
    std::vector<Course> topCourses = {{0.5f, 0.74f, {0.1f, 0.62f}}, {0.0f, 0.5f, {0.0f, 0.55f}}, {-0.5f, 0.0f, {0.25f, 0.8f}}};
    std::vector<Course> innerCourses = {{0.5f, 1.0f, {0.25f, 0.8f}}, {0.0f, 0.5f, {0.0f, 0.55f}}};
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        std::uint32_t seed = 101;
        relief(px, [&](Vec2 p) {
            if (p.y >= 0.74f) {
                Texel t = cobbles(p, 0.74f, seed + std::uint32_t(k) * 1000);
                return t;
            }
            Texel t = ashlar(p, topCourses, seed, hex(0x5f5c57), hex(0x4a4c4f), 0.03f, 0.5f);
            float lip = smooth(0.74f, 0.66f, p.y);
            t.colour = scale(t.colour, 0.75f + 0.25f * lip);
            if (p.y > 0.68f) t.wet = 0.9f;
            float crack = ridge(v2(p.x * 4 + float(k) * 3, p.y * 4), 3, 900 + std::uint32_t(k));
            if (p.x > 0.15f && p.x < 0.85f && crack > 0.93f) t.colour = scale(t.colour, 0.55f);
            return t;
        }, 1.6f, light);
        tf.top[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.top[std::size_t(k)], px, true);
    }
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        std::vector<Course> courses = innerCourses;
        if (k % 3 == 2) courses = {{0.66f, 1.0f, {0.1f, 0.55f}}, {0.33f, 0.66f, {0.3f, 0.8f}}, {0.0f, 0.33f, {0.05f, 0.45f, 0.75f}}};
        for (Course &c : courses)
            for (float &j : c.joints) j = std::fmod(j + 0.21f * float(k) + 0.07f * float(int(c.bottom * 10) % 3), 1.0f);
        relief(px, [&](Vec2 p) {
            Texel t = ashlar(p, courses, 101 + std::uint32_t(k) * 13, hex(0x58564f), hex(0x44464a), 0.03f, 0.35f);
            float moss = wrapNoise(v2(p.x * 3 + float(k) * 7, p.y * 3), 3.0f, 4, 333 + std::uint32_t(k));
            if (moss > 0.66f && p.x > 0.1f && p.x < 0.9f) t.colour = mix(t.colour, hex(0x2f3a24), smooth(0.66f, 0.8f, moss) * 0.7f);
            return t;
        }, 1.6f, light);
        tf.inner[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.inner[std::size_t(k)], px, true);
    }
}

void paintWood(numen::render::Atlas &atlas, TileFrames &tf) {
    const Lighting light = neutral();
    auto grain = [](Vec2 p, std::uint32_t seed, Rgba base) {
        float g = wrapNoise(v2(p.x * 1.5f, p.y * 40.0f), 1.5f, 3, seed);
        float rings = std::sin((p.y * 60.0f + g * 9.0f)) * 0.5f + 0.5f;
        float weather = wrapNoise(p * 12.0f, 12.0f, 3, seed + 3);
        Rgba c = scale(base, 0.72f + 0.25f * rings * 0.6f + 0.3f * weather);
        return mix(c, hex(0x5a5e60), 0.25f * smooth(0.5f, 0.8f, weather));
    };
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) {
            Texel t;
            std::uint32_t seed = 200 + std::uint32_t(k) * 13;
            if (p.y > 0.86f) {
                float z = (p.y - 0.86f) / 0.14f;
                int board = int(z * 3.0f);
                float local = z * 3.0f - float(board);
                float joint = std::fabs(std::fmod(p.x + float(board) * 0.37f + 10, 1.0f) - 0.5f);
                t.colour = grain(v2(p.x + float(board) * 0.3f, p.y * 0.2f), seed + std::uint32_t(board), hex(0x6a5848));
                t.height = smooth(0.0f, 0.2f, local) * smooth(1.0f, 0.8f, local) * 0.06f;
                if (joint > 0.49f) t.height -= 0.03f;
                t.colour = scale(t.colour, 0.85f + 0.15f * (1 - z));
                t.wet = 0.7f;
                t.shine = 0.1f;
                t.gloss = 24;
                t.ao = 0.7f + 0.3f * smooth(0.0f, 0.3f, local);
            } else if (p.y > 0.5f) {
                float local = (p.y - 0.5f) / 0.36f;
                t.colour = grain(v2(p.x, p.y), seed + 50, hex(0x4e3f33));
                t.height = std::sin(local * 3.14159f) * 0.05f;
                float bolt = numen::length(v2(std::fmod(p.x + 10, 0.5f) - 0.25f, p.y - 0.68f));
                if (bolt < 0.035f) {
                    t.colour = hex(0x3a2c24);
                    t.height += (0.035f - bolt) * 1.2f;
                    t.shine = 0.3f;
                    t.gloss = 30;
                }
                float drip = wrapNoise(v2(p.x * 18.0f, p.y * 2.0f), 18.0f, 2, seed + 61);
                t.colour = scale(t.colour, 1 - 0.25f * smooth(0.55f, 0.8f, drip));
                t.wet = 0.5f;
                t.ao = 0.6f + 0.4f * std::sin(local * 3.14159f);
            } else {
                float post = std::fabs(p.x - 0.5f);
                bool onPost = post < 0.14f;
                float brace = std::fabs((p.x - 0.08f) - (0.5f - p.y) * 0.9f);
                bool onBrace = brace < 0.05f && p.y > 0.05f;
                if (!onPost && !onBrace) {
                    t.colour = {0, 0, 0, 0};
                    return t;
                }
                if (onPost) {
                    float round = std::sqrt(std::max(0.0f, 1 - (post / 0.14f) * (post / 0.14f)));
                    t.colour = grain(v2(p.x * 0.2f, p.y), seed + 70, hex(0x3f3329));
                    float barn = wrapNoise(v2(p.x * 20.0f, p.y * 14.0f), 20.0f, 3, seed + 71);
                    if (p.y < 0.3f && barn > 0.58f) t.colour = mix(t.colour, hex(0x8a8a80), smooth(0.58f, 0.7f, barn));
                    t.height = round * 0.14f;
                    t.ao = 0.5f + 0.5f * round;
                } else {
                    t.colour = grain(v2(p.x, p.y), seed + 80, hex(0x3a2e26));
                    t.height = (0.05f - brace) * 0.8f;
                    t.ao = 0.6f;
                }
                t.wet = 0.5f;
            }
            return t;
        }, 1.3f, light);
        tf.top[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.top[std::size_t(k)], px, false);
    }
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) {
            Texel t;
            float post = std::fabs(p.x - 0.5f);
            bool onPost = post < 0.14f;
            float brace = std::fabs(std::fmod(p.x + (k == 1 ? p.y : -p.y) * 0.95f + 10, 1.0f) - 0.5f);
            bool onBrace = brace < 0.045f && k != 2;
            if (!onPost && !onBrace) return t;
            if (onPost) {
                float round = std::sqrt(std::max(0.0f, 1 - (post / 0.14f) * (post / 0.14f)));
                float g = wrapNoise(v2(p.x * 3.0f, p.y * 30.0f), 3.0f, 3, 260);
                t.colour = scale(hex(0x3c3128), 0.75f + 0.4f * g);
                float barn = wrapNoise(v2(p.x * 20.0f, p.y * 14.0f), 20.0f, 3, 271 + std::uint32_t(k));
                t.colour = mix(t.colour, hex(0x2d3a2a), smooth(0.5f, 0.75f, barn) * 0.6f);
                t.height = round * 0.14f;
                t.ao = 0.5f + 0.5f * round;
            } else {
                float g = wrapNoise(v2(p.x * 3.0f, p.y * 30.0f), 3.0f, 3, 280);
                t.colour = scale(hex(0x352a22), 0.75f + 0.35f * g);
                t.height = (0.045f - brace) * 0.8f;
                t.ao = 0.55f;
            }
            t.wet = 0.45f;
            return t;
        }, 1.3f, light);
        tf.inner[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.inner[std::size_t(k)], px, false);
    }
}

void paintSlate(numen::render::Atlas &atlas, TileFrames &tf) {
    const Lighting light = neutral();
    auto slates = [](Vec2 p, std::uint32_t seed, float wet) {
        Texel t;
        const float course = 0.2f;
        float row = std::floor(p.y / course);
        float local = p.y / course - row;
        float shift = std::fmod(row, 2.0f) == 0 ? 0 : 0.125f;
        float x = std::fmod(p.x + shift + 10, 0.25f) / 0.25f;
        int index = int(std::floor((p.x + shift + 10) / 0.25f));
        std::uint32_t id = mash(std::uint32_t(index % 4) * 977u ^ std::uint32_t(int(row) + 50) * 131u ^ seed);
        float tone = idUnit(id, 1);
        Rgba c = mix(hex(0x3a3f47), hex(0x4d4a52), tone);
        float edge = std::min(x, 1 - x);
        float tex = wrapNoise(v2(p.x * 30.0f, p.y * 8.0f), 30.0f, 3, seed + 5);
        c = scale(c, 0.8f + 0.35f * tex);
        float lichen = wrapNoise(p * 6.0f, 6.0f, 4, seed + 9);
        c = mix(c, hex(0x6e6a44), smooth(0.7f, 0.82f, lichen) * 0.6f);
        t.height = local * 0.05f + (edge < 0.04f ? -0.02f : 0.0f);
        if (local < 0.08f) {
            t.height = 0.06f;
            c = scale(c, 0.7f);
        }
        t.colour = c;
        t.ao = (local < 0.15f ? 0.55f : 0.75f + 0.25f * local) * (edge < 0.04f ? 0.6f : 1.0f);
        t.wet = wet;
        t.shine = 0.15f;
        t.gloss = 40;
        return t;
    };
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) {
            if (p.y > 0.86f) {
                Texel t;
                float local = (p.y - 0.86f) / 0.14f;
                float lead = wrapNoise(v2(p.x * 8.0f, p.y * 3.0f), 8.0f, 3, 400 + std::uint32_t(k));
                t.colour = scale(hex(0x5c6066), 0.8f + 0.3f * lead);
                t.height = std::sin(local * 3.14159f) * 0.05f;
                float seam = std::fabs(std::fmod(p.x + 10, 0.5f) - 0.25f);
                if (seam < 0.012f) t.height += 0.02f;
                t.wet = 0.8f;
                t.shine = 0.25f;
                t.gloss = 50;
                t.ao = 0.75f + 0.25f * std::sin(local * 3.14159f);
                return t;
            }
            Texel t = slates(p, 410, 0.65f);
            if (p.y > 0.8f) t.ao *= 0.7f;
            return t;
        }, 1.4f, light);
        tf.top[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.top[std::size_t(k)], px, true);
    }
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) { return slates(p, 410, 0.55f); }, 1.4f, light);
        tf.inner[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.inner[std::size_t(k)], px, true);
    }
}

void paintBrick(numen::render::Atlas &atlas, TileFrames &tf) {
    const Lighting light = neutral();
    auto bricks = [](Vec2 p, std::uint32_t seed, float soot) {
        Texel t;
        const float course = 0.125f;
        float row = std::floor(p.y / course);
        float local = p.y / course - row;
        float shift = std::fmod(row, 2.0f) == 0 ? 0 : 0.125f;
        float x = std::fmod(p.x + shift + 10, 0.25f) / 0.25f;
        int index = int(std::floor((p.x + shift + 10) / 0.25f));
        std::uint32_t id = mash(std::uint32_t(index % 4) * 541u ^ std::uint32_t(int(row) + 50) * 769u ^ seed);
        float tone = idUnit(id, 2);
        Rgba c = mix(hex(0x6e3a2c), hex(0x8a5038), tone);
        if (idUnit(id, 9) > 0.85f) c = hex(0x4a2e28);
        float tex = wrapNoise(p * 36.0f, 36.0f, 3, seed + 3);
        c = scale(c, 0.78f + 0.35f * tex);
        float mortarX = std::min(x, 1 - x) * 0.25f, mortarY = std::min(local, 1 - local) * course;
        float m = std::min(mortarX, mortarY);
        float s = wrapNoise(v2(p.x * 2.0f, p.y * 3.0f), 2.0f, 4, seed + 7);
        c = mix(c, hex(0x1e1a18), smooth(0.4f, 0.8f, s) * soot);
        if (m < 0.012f) {
            c = mix(hex(0x6a665e), hex(0x2a2826), soot * 0.6f);
            t.height = 0;
        } else {
            t.height = 0.03f + tex * 0.01f;
        }
        t.colour = c;
        t.ao = m < 0.012f ? 0.6f : 0.9f;
        t.wet = 0.45f;
        t.shine = 0.06f;
        t.gloss = 16;
        return t;
    };
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) {
            if (p.y > 0.88f) {
                Texel t;
                float cap = wrapNoise(p * 10.0f, 10.0f, 3, 500 + std::uint32_t(k));
                t.colour = scale(hex(0x5a5650), 0.8f + 0.3f * cap);
                t.height = 0.08f * smooth(0.88f, 0.92f, p.y);
                t.wet = 0.8f;
                t.shine = 0.1f;
                t.gloss = 30;
                t.ao = 0.8f;
                return t;
            }
            Texel t = bricks(p, 510, 0.5f);
            if (p.y > 0.82f) t.ao *= 0.6f;
            return t;
        }, 1.5f, light);
        tf.top[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.top[std::size_t(k)], px, true);
    }
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) { return bricks(p, 510, 0.35f + 0.25f * float(k)); }, 1.5f, light);
        tf.inner[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.inner[std::size_t(k)], px, true);
    }
}

void paintMetal(numen::render::Atlas &atlas, TileFrames &tf) {
    const Lighting light = neutral();
    auto plate = [](Vec2 p, std::uint32_t seed, float wet) {
        Texel t;
        float px = std::fmod(p.x + 10, 0.5f), py = std::fmod(p.y + 10, 0.5f);
        float seam = std::min({px, 0.5f - px, py, 0.5f - py});
        float rust = wrapNoise(p * 5.0f, 5.0f, 5, seed);
        float streaks = wrapNoise(v2(p.x * 26.0f, p.y * 1.5f), 26.0f, 3, seed + 2);
        Rgba paint = hex(0x3c4a48);
        Rgba iron = hex(0x6a4630);
        float r = smooth(0.52f, 0.75f, rust + streaks * 0.25f * smooth(0.3f, 0.0f, py));
        Rgba c = mix(paint, iron, r);
        float tex = wrapNoise(p * 50.0f, 50.0f, 2, seed + 4);
        c = scale(c, 0.8f + 0.3f * tex);
        t.height = seam < 0.02f ? -0.02f : 0.0f;
        t.height += tex * 0.006f * r;
        for (float rx : {0.06f, 0.25f, 0.44f})
            for (float ry : {0.06f, 0.44f}) {
                float d = numen::length(v2(px - rx, py - ry));
                if (d < 0.025f) {
                    t.height += std::sqrt(0.025f * 0.025f - d * d) * 1.4f;
                    c = scale(c, 1.05f);
                }
            }
        t.colour = c;
        t.shine = 0.35f * (1 - r);
        t.gloss = 45;
        t.wet = wet * (1 - r * 0.5f);
        t.ao = seam < 0.02f ? 0.6f : 1.0f;
        return t;
    };
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) {
            if (p.y > 0.9f) {
                Texel t;
                t.colour = scale(hex(0x46504e), 0.9f + 0.2f * wrapNoise(p * 20.0f, 20.0f, 2, 600));
                t.height = 0.05f * smooth(0.9f, 0.95f, p.y);
                t.shine = 0.5f;
                t.gloss = 60;
                t.wet = 0.8f;
                return t;
            }
            Texel t = plate(p, 610 + std::uint32_t(k), 0.6f);
            if (p.y > 0.84f) t.ao *= 0.65f;
            return t;
        }, 1.2f, light);
        tf.top[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.top[std::size_t(k)], px, true);
    }
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) { return plate(p, 610 + std::uint32_t(k), 0.4f); }, 1.2f, light);
        tf.inner[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.inner[std::size_t(k)], px, true);
    }
}

void paintRock(numen::render::Atlas &atlas, TileFrames &tf) {
    const Lighting light = neutral();
    auto rock = [](Vec2 p, std::uint32_t seed) {
        Texel t;
        float big = wrapNoise(p * 2.0f, 2.0f, 5, seed);
        float crack = ridge(v2(std::fmod(p.x + 10, 1.0f) * 3.0f, p.y * 3.0f), 4, seed + 3);
        float edgeBlend = smooth(0.0f, 0.12f, std::min(std::fmod(p.x + 10, 1.0f), 1 - std::fmod(p.x + 10, 1.0f)));
        crack *= edgeBlend;
        float fine = wrapNoise(p * 24.0f, 24.0f, 3, seed + 5);
        Rgba c = mix(hex(0x4a4842), hex(0x5e5a52), big);
        c = scale(c, 0.75f + 0.35f * fine);
        float lichen = wrapNoise(p * 7.0f, 7.0f, 4, seed + 7);
        c = mix(c, hex(0x8a8a5a), smooth(0.72f, 0.82f, lichen) * 0.5f);
        c = mix(c, hex(0x22221e), smooth(0.8f, 0.95f, crack));
        t.height = big * 0.3f + fine * 0.03f - smooth(0.8f, 0.95f, crack) * 0.08f;
        t.colour = c;
        t.wet = 0.4f + 0.4f * smooth(0.6f, 0.9f, wrapNoise(v2(p.x * 10.0f, p.y * 1.0f), 10.0f, 2, seed + 9));
        t.shine = 0.08f;
        t.gloss = 20;
        t.ao = 1 - smooth(0.8f, 0.95f, crack) * 0.5f;
        return t;
    };
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) {
            Texel t = rock(p, 700);
            float top = 0.86f + 0.05f * wrapNoise(v2(p.x * 4.0f, float(k)), 4.0f, 3, 710 + std::uint32_t(k));
            if (p.y > top) {
                float tuft = wrapNoise(v2(p.x * 30.0f, p.y * 4.0f), 30.0f, 2, 720 + std::uint32_t(k));
                if (tuft > 0.45f) {
                    t.colour = mix(hex(0x2e3524), hex(0x4a5232), tuft);
                    t.height = 0.1f + tuft * 0.05f;
                    t.ao = 0.7f;
                    t.wet = 0.5f;
                } else if (p.y > top + 0.05f) {
                    t.colour = {0, 0, 0, 0};
                }
            }
            return t;
        }, 1.0f, light);
        tf.top[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.top[std::size_t(k)], px, true);
    }
    for (int k = 0; k < 6; ++k) {
        Pixels px(int(kTile), int(kTile), kTile);
        relief(px, [&](Vec2 p) { return rock(p, 700 + std::uint32_t(k) * 0); }, 1.0f, light);
        tf.inner[std::size_t(k)] = frameOf(atlas, 1, 1, kTile);
        commit(atlas, tf.inner[std::size_t(k)], px, true);
    }
}

void paintEdges(numen::render::Atlas &atlas, TileFrames &tf, Rgba highlight) {
    for (int side = 0; side < 3; ++side) {
        Pixels px(side < 2 ? 24 : int(kTile), side < 2 ? int(kTile) : 24, kTile);
        px.fill([&](Vec2 p) {
            if (side == 0) {
                float k = 1 - p.x / px.unitsWide();
                return Rgba{highlight.r, highlight.g, highlight.b, 0.35f * k * k};
            }
            if (side == 1) {
                float k = p.x / px.unitsWide();
                return Rgba{0, 0, 0, 0.55f * k * k};
            }
            float k = 1 - p.y / px.unitsHigh();
            return Rgba{0, 0, 0, 0.6f * k};
        });
        int f = side < 2 ? frameOf(atlas, 24.0f / kTile, 1, kTile) : frameOf(atlas, 1, 24.0f / kTile, kTile);
        commit(atlas, f, px, true);
        if (side == 0) tf.left = f;
        else if (side == 1) tf.right = f;
        else tf.under = f;
    }
}

}

void paintTiles(numen::render::Atlas &atlas, Frames &frames) {
    frames.white = atlas.white();
    paintCobble(atlas, frames.tiles[Cobble]);
    paintWood(atlas, frames.tiles[Wood]);
    paintSlate(atlas, frames.tiles[Slate]);
    paintBrick(atlas, frames.tiles[Brick]);
    paintMetal(atlas, frames.tiles[Metal]);
    paintRock(atlas, frames.tiles[Rock]);
    paintEdges(atlas, frames.tiles[Cobble], hex(0xc8c4b8));
    paintEdges(atlas, frames.tiles[Wood], hex(0xa08a70));
    paintEdges(atlas, frames.tiles[Slate], hex(0x9aa0aa));
    paintEdges(atlas, frames.tiles[Brick], hex(0xc0907a));
    paintEdges(atlas, frames.tiles[Metal], hex(0xa0b0b0));
    paintEdges(atlas, frames.tiles[Rock], hex(0xb0aca0));
    const Lighting light = neutral();
    {
        Pixels px(int(kTile), int(kTile * 0.4f), kTile);
        relief(px, [&](Vec2 p) {
            Texel t;
            if (p.y > 0.28f) {
                float g = wrapNoise(v2(p.x * 1.5f, p.y * 50.0f), 1.5f, 3, 801);
                t.colour = scale(hex(0x6e5a44), 0.75f + 0.35f * g);
                t.height = smooth(0.28f, 0.31f, p.y) * 0.04f;
                t.wet = 0.6f;
                t.shine = 0.1f;
                t.gloss = 24;
                if (p.y > 0.37f) t.colour = scale(t.colour, 0.85f);
                return t;
            }
            float bx = std::min(std::fabs(p.x - 0.18f), std::fabs(p.x - 0.82f));
            if (bx < 0.03f && p.y > 0.02f) {
                t.colour = hex(0x2c2c2e);
                t.height = (0.03f - bx);
                t.shine = 0.3f;
                t.gloss = 30;
                t.wet = 0.5f;
                return t;
            }
            float strut = std::fabs((p.x - 0.18f) - (0.28f - p.y) * 0.6f);
            float strut2 = std::fabs((0.82f - p.x) - (0.28f - p.y) * 0.6f);
            if ((strut < 0.018f || strut2 < 0.018f) && p.y > 0.04f) {
                t.colour = hex(0x2a2a2c);
                t.height = 0.01f;
                t.wet = 0.5f;
                return t;
            }
            return t;
        }, 1.3f, light);
        frames.plank = frameOf(atlas, 1, 0.4f, kTile);
        commit(atlas, frames.plank, px, false);
    }
    {
        Pixels px(int(kTile), int(kTile * 0.4f), kTile);
        relief(px, [&](Vec2 p) {
            Texel t;
            if (p.y > 0.26f) {
                float gx = std::fmod(p.x * 10.0f + 10, 1.0f);
                bool bar = gx < 0.3f || p.y > 0.36f || p.y < 0.29f;
                if (!bar) return t;
                float rust = wrapNoise(p * 8.0f, 8.0f, 3, 811);
                t.colour = mix(hex(0x3c4446), hex(0x6a4834), smooth(0.5f, 0.8f, rust));
                t.height = 0.02f;
                t.shine = 0.4f;
                t.gloss = 50;
                t.wet = 0.6f;
                return t;
            }
            float bx = std::min(std::fabs(p.x - 0.25f), std::fabs(p.x - 0.75f));
            float strut = std::fabs((p.x - 0.25f) - (0.26f - p.y) * 0.8f);
            if ((bx < 0.025f || strut < 0.016f) && p.y > 0.02f) {
                t.colour = hex(0x2e3234);
                t.height = 0.02f;
                t.shine = 0.4f;
                t.gloss = 40;
                t.wet = 0.5f;
            }
            return t;
        }, 1.3f, light);
        frames.grating = frameOf(atlas, 1, 0.4f, kTile);
        commit(atlas, frames.grating, px, false);
    }
    {
        Pixels px(int(kTile), int(kTile * 0.4f), kTile);
        px.fill([&](Vec2 p) {
            if (p.y < 0.26f || p.y > 0.38f) return Rgba{0, 0, 0, 0};
            float g = wrapNoise(v2(p.x * 1.5f, p.y * 50.0f), 1.5f, 3, 821);
            float edge = smooth(0.26f, 0.29f, p.y) * smooth(0.38f, 0.35f, p.y);
            return Rgba{0.62f + 0.2f * g, 0.78f + 0.12f * g, 0.86f, 0.85f * edge};
        });
        frames.ghost = frameOf(atlas, 1, 0.4f, kTile);
        commit(atlas, frames.ghost, px, false);
    }
}

}
