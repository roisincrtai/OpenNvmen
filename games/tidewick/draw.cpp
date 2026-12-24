#include "world.hpp"

#include <algorithm>
#include <cctype>

namespace tidewick {

namespace {

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
float smoothStep(float a, float b, float x) {
    float t = clamp01((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}

Rgba times(Rgba c, float k) { return Rgba{c.r * k, c.g * k, c.b * k, c.a}; }
Rgba tinted(Rgba light, Rgba base) { return Rgba{light.r * base.r, light.g * base.g, light.b * base.b, base.a}; }
using numen::procedural::withAlpha;

void put(float *&w, Vec2 p, float u, float v, Rgba c) {
    float a = clamp01(c.a);
    w[0] = p.x;
    w[1] = p.y;
    w[2] = u;
    w[3] = v;
    w[4] = c.r * a;
    w[5] = c.g * a;
    w[6] = c.b * a;
    w[7] = a;
    w += rnd::kSpriteFloats;
}

void litRect(rnd::SpriteBatch &batch, const rnd::Atlas &atlas, int frame, Vec2 low, Vec2 high, Rgba c00, Rgba c10, Rgba c11, Rgba c01, bool flip = false) {
    const rnd::AtlasFrame &f = atlas.frame(frame);
    float u0 = flip ? f.u1 : f.u0, u1 = flip ? f.u0 : f.u1;
    float *w = batch.extend(1);
    put(w, low, u0, f.v1, c00);
    put(w, Vec2{high.x, low.y}, u1, f.v1, c10);
    put(w, high, u1, f.v0, c11);
    put(w, low, u0, f.v1, c00);
    put(w, high, u1, f.v0, c11);
    put(w, Vec2{low.x, high.y}, u0, f.v0, c01);
}

void sprite(rnd::SpriteBatch &batch, const rnd::Atlas &atlas, int frame, Vec2 at, Vec2 size, Vec2 pivot, Rgba colour, float rotation = 0, bool flipX = false, bool flipY = false) {
    rnd::Sprite s;
    s.frame = frame;
    s.position = at;
    s.size = size;
    s.pivot = pivot;
    s.colour = colour;
    s.rotation = rotation;
    s.flipX = flipX;
    s.flipY = flipY;
    batch.add(atlas, s);
}

const float kFarHorizon[5] = {5, 5, 5, 6, 7};

}

void World::draw(int layer, float aspectNow, rnd::SpriteBatch &batch) {
    aspect = aspectNow;
    struct Defer {
        bool &flag;
        ~Defer() { flag = false; }
    } defer{deferring};
    deferring = gpuLit(layer);
    bool gpu = deferring;
    const rnd::Atlas &A = actors;
    const rnd::Atlas &P = props;
    const rnd::Atlas &T = tiles;
    const rnd::Atlas &S = *scenery;
    const std::vector<Light> list = lights();
    Vec2 low = camera.viewLow(aspect), high = camera.viewHigh(aspect);
    auto visible = [&](Vec2 a, Vec2 b) { return b.x > low.x - 1 && a.x < high.x + 1 && b.y > low.y - 1 && a.y < high.y + 1; };
    float cy0 = start.y + camera.follow.lookUp;
    float seaLevel = plan.boss ? 5.1f : float(std::max(plan.water, 0));
    float horizon = std::max(seaLevel + 0.5f, cy0 - 4.2f);
    float dawn = phase == Phase::Ending ? clamp01(endingClock / 10.0f) : 0.0f;
    float backWater = plan.boss ? 4.4f : float(plan.water);

    auto strip = [&](int frame, float wide, float tall, Vec2 parallax, float bottomWorld, Rgba colour) {
        Vec2 l = camera.viewLow(aspect, parallax), h = camera.viewHigh(aspect, parallax);
        float bottom = bottomWorld - cy0 + cy0 * parallax.y;
        int k0 = int(std::floor(l.x / wide)), k1 = int(std::floor(h.x / wide));
        for (int k = k0; k <= k1; ++k) batch.rect(S, frame, Vec2{float(k) * wide, bottom}, Vec2{float(k + 1) * wide, bottom + tall}, colour);
    };

    auto haze = [&](Vec2 parallax, float alpha, float height) {
        Vec2 l = camera.viewLow(aspect, parallax), h = camera.viewHigh(aspect, parallax);
        float base = horizon - cy0 + cy0 * parallax.y;
        float k = 1 + flash * 1.2f;
        Rgba mist{(0.2f + 0.2f * dawn) * k, (0.23f + 0.14f * dawn) * k, (0.3f + 0.08f * dawn) * k, alpha * (0.7f + 0.3f * plan.fogDensity)};
        batch.gradient(S, Vec2{l.x - 1, l.y - 1}, Vec2{h.x + 1, base}, mist, mist);
        batch.gradient(S, Vec2{l.x - 1, base}, Vec2{h.x + 1, base + height}, mist, withAlpha(mist, 0));
    };

    switch (layer) {
    case SkyLayer: {
        Vec2 p{0.03f, 0.03f};
        Vec2 l = camera.viewLow(aspect, p), h = camera.viewHigh(aspect, p);
        Rgba top{0.05f + 0.3f * dawn, 0.06f + 0.22f * dawn, 0.09f + 0.2f * dawn, 1};
        Rgba bottom{0.09f + 0.45f * dawn, 0.1f + 0.3f * dawn, 0.13f + 0.18f * dawn, 1};
        batch.gradient(S, l - Vec2{1, 1}, h + Vec2{1, 1}, bottom, top);
        float k = 1 - 0.15f * dawn;
        strip(frames.sky, kSkyWide, kSkyHigh, p, cy0 - 7.5f, Rgba{k + 0.3f * dawn, k + 0.15f * dawn, k, 1});
        break;
    }
    case CloudFlashLayer: {
        Vec2 p{0.03f, 0.03f};
        if (flash > 0.01f) strip(frames.sky, kSkyWide, kSkyHigh, p, cy0 - 7.5f, Rgba{flash * 0.55f, flash * 0.6f, flash * 0.78f, 1});
        if (dawn > 0) {
            Vec2 l = camera.viewLow(aspect, p), h = camera.viewHigh(aspect, p);
            batch.gradient(S, l, Vec2{h.x, l.y + (h.y - l.y) * 0.6f}, Rgba{0.35f * dawn, 0.16f * dawn, 0.05f * dawn, 1}, Rgba{0, 0, 0, 1});
        }
        break;
    }
    case BoltLayer: {
        if (bolt.points.size() < 2 || flash < 0.02f) break;
        float k = flash;
        auto segment = [&](std::size_t from, std::size_t to, float width) {
            for (std::size_t i = from; i + 1 < to; ++i) {
                batch.line(A, frames.white, bolt.points[i], bolt.points[i + 1], width * 5, Rgba{0.25f * k, 0.3f * k, 0.55f * k, 1});
                batch.line(A, frames.white, bolt.points[i], bolt.points[i + 1], width, Rgba{0.9f * k, 0.92f * k, 1.0f * k, 1});
            }
        };
        std::size_t trunk = bolt.branches.empty() ? bolt.points.size() : bolt.branches.front().first;
        segment(0, trunk, 0.09f);
        for (auto &b : bolt.branches) segment(b.first, b.second, 0.045f);
        sprite(batch, A, frames.glow, bolt.points.front(), Vec2{12, 8}, Vec2{0.5f, 0.5f}, Rgba{0.25f * k, 0.28f * k, 0.4f * k, 1});
        break;
    }
    case FarLayer: {
        float f = 1.3f + flash * 0.9f;
        strip(frames.far, kFarWide, kFarHigh, Vec2{0.1f, 0.1f}, horizon - kFarHorizon[std::clamp(level, 0, 4)], Rgba{f + 0.2f * dawn, f + 0.1f * dawn, f, 1});
        haze(Vec2{0.1f, 0.1f}, 0.42f, 5.5f);
        drawRain(batch, Vec2{0.1f, 0.1f}, 220, 0.3f, 0.01f, 0.09f * plan.rain, 11);
        break;
    }
    case MidLayer: {
        float f = 1.22f + flash * 0.7f;
        strip(frames.mid, kMidWide, kMidHigh, Vec2{0.25f, 0.25f}, horizon - 1.2f, Rgba{f + 0.15f * dawn, f + 0.08f * dawn, f, 1});
        haze(Vec2{0.25f, 0.25f}, 0.3f, 4.5f);
        drawRain(batch, Vec2{0.25f, 0.25f}, 180, 0.42f, 0.013f, 0.12f * plan.rain, 23);
        break;
    }
    case NearLayer: {
        float f = 1.12f + flash * 0.5f;
        strip(frames.near, kNearWide, kNearHigh, Vec2{0.5f, 0.5f}, horizon - 2.0f, Rgba{f + 0.1f * dawn, f + 0.05f * dawn, f, 1});
        haze(Vec2{0.5f, 0.5f}, 0.18f, 3.5f);
        drawRain(batch, Vec2{0.5f, 0.5f}, 150, 0.55f, 0.016f, 0.15f * plan.rain, 37);
        break;
    }
    case HazeLayer: {
        for (const Fog &f : fog) {
            if (f.depth != 0) continue;
            Vec2 size{f.size, f.size * 0.45f};
            Rgba c = tinted(lightAt(f.position, list), Rgba{0.55f, 0.6f, 0.68f, f.alpha});
            sprite(batch, A, frames.fog, f.position, size, Vec2{0.5f, 0.5f}, c);
        }
        Rgba mist = tinted(lightAt(camera.centre, list), Rgba{0.5f, 0.56f, 0.64f, 0.22f * plan.fogDensity});
        batch.gradient(A, Vec2{low.x - 1, horizon - 0.5f}, Vec2{high.x + 1, horizon + 2.5f}, mist, withAlpha(mist, 0));
        break;
    }
    case BackLayer: {
        for (const Decor &d : decor) {
            Vec2 size{1, 1};
            int frame = -1;
            Vec2 at = d.position;
            float rotation = 0;
            switch (d.prop) {
            case Prop::Facade0:
            case Prop::Facade1:
            case Prop::Facade2:
                frame = frames.facade[std::size_t(int(d.prop) - int(Prop::Facade0))];
                size = {5, 8};
                break;
            case Prop::Boat:
                frame = frames.boat;
                size = {8, 4};
                at.y += std::sin(clock * 0.9f + d.phase) * 0.12f * (0.5f + plan.storm);
                rotation = std::sin(clock * 0.7f + d.phase) * 0.03f * (0.5f + plan.storm);
                break;
            case Prop::Barrel: frame = frames.barrel; size = {0.8f, 1}; break;
            case Prop::Net: frame = frames.net; size = {1.6f, 0.7f}; break;
            case Prop::Bollard: frame = frames.bollard; size = {0.6f, 0.8f}; break;
            case Prop::Tank: frame = frames.tank; size = {3, 4}; break;
            case Prop::Crane: frame = frames.crane; size = {6, 10}; break;
            case Prop::Pipe: frame = frames.pipe; size = {4, 0.6f}; break;
            case Prop::Pots: frame = frames.pots; size = {1, 0.6f}; at.x -= 0.5f; break;
            case Prop::Rail: frame = frames.rail; size = {1, 1}; break;
            case Prop::Tower: frame = frames.tower; size = {5, 16}; break;
            case Prop::Rock0: frame = frames.rock[0]; size = {4, 3}; break;
            case Prop::Rock1: frame = frames.rock[1]; size = {4, 3}; break;
            case Prop::Chain: frame = frames.chain; size = {0.25f, 1}; break;
            }
            if (frame < 0 || !visible(at, at + size)) continue;
            bool back = d.prop == Prop::Facade0 || d.prop == Prop::Facade1 || d.prop == Prop::Facade2 || d.prop == Prop::Tower;
            float k = back ? 0.82f : 1.0f;
            if (rotation != 0) {
                sprite(batch, P, frame, at + Vec2{size.x * 0.5f, 0}, size, Vec2{0.5f, 0}, times(lightAt(at + size * 0.5f, list), k), rotation);
            } else {
                litRect(batch, P, frame, at, at + size, times(lightAt(at, list), k), times(lightAt(Vec2{at.x + size.x, at.y}, list), k), times(lightAt(at + size, list), k),
                        times(lightAt(Vec2{at.x, at.y + size.y}, list), k));
            }
            if (d.prop == Prop::Crane) {
                Vec2 jib = at + Vec2{5.6f, 9.25f};
                float swing = std::sin(clock * 0.8f + d.phase) * 0.12f + wind * 0.04f;
                Vec2 dir{std::sin(swing), -std::cos(swing)};
                for (int i = 0; i < 4; ++i) {
                    Vec2 c = jib + dir * (float(i) + 0.5f);
                    sprite(batch, P, frames.chain, c, Vec2{0.25f, 1.02f}, Vec2{0.5f, 0.5f}, lightAt(c, list), swing);
                }
                Vec2 hookAt = jib + dir * 4.0f;
                sprite(batch, P, frames.hook, hookAt, Vec2{0.8f, 1}, Vec2{0.5f, 1}, lightAt(hookAt, list), swing);
            }
        }
        for (Vec2 c : crates) {
            if (!visible(c, c + Vec2{1, 1})) continue;
            litRect(batch, P, frames.crate, c, c + Vec2{1, 1}, lightAt(c, list), lightAt(c + Vec2{1, 0}, list), lightAt(c + Vec2{1, 1}, list), lightAt(c + Vec2{0, 1}, list));
        }
        for (const Vent &v : vents) {
            Vec2 a = v.position - Vec2{0.5f, 0}, b = v.position + Vec2{0.5f, 0.4f};
            if (visible(a, b)) litRect(batch, P, frames.vent, a, b, lightAt(a, list), lightAt(Vec2{b.x, a.y}, list), lightAt(b, list), lightAt(Vec2{a.x, b.y}, list));
        }
        for (const Lamp &l : lamps) {
            Vec2 a = l.position - Vec2{0.4f, 0}, b = l.position + Vec2{0.4f, 3.6f};
            if (visible(a, b)) litRect(batch, P, frames.post, a, b, lightAt(a, list), lightAt(Vec2{b.x, a.y}, list), lightAt(b, list), lightAt(Vec2{a.x, b.y}, list));
        }
        for (const Ring &r : rings) {
            Vec2 a = r.position - Vec2{0.35f, 0.5f};
            if (visible(a, a + Vec2{0.7f, 0.9f})) sprite(batch, P, frames.ring, a, Vec2{0.7f, 0.9f}, Vec2{0, 0}, lightAt(r.position, list));
        }
        if (!plan.boss) {
            Vec2 a = goal - Vec2{0.9f, 0}, b = goal + Vec2{0.9f, 4.8f};
            if (visible(a, b)) litRect(batch, P, frames.beacon, a, b, lightAt(a, list), lightAt(Vec2{b.x, a.y}, list), lightAt(b, list), lightAt(Vec2{a.x, b.y}, list));
        }
        break;
    }
    case BackLitLayer: {
        for (const Decor &d : decor) {
            float flicker = 0.85f + 0.15f * std::sin(clock * 2.3f + d.phase) * std::sin(clock * 5.1f + d.phase * 3);
            Vec2 at = d.position;
            if (d.prop == Prop::Facade0 || d.prop == Prop::Facade1 || d.prop == Prop::Facade2) {
                if (!visible(at, at + Vec2{5, 8})) continue;
                float k = 0.75f * flicker * (1 - 0.5f * dawn);
                batch.rect(P, frames.facadeLit[std::size_t(int(d.prop) - int(Prop::Facade0))], at, at + Vec2{5, 8}, Rgba{k, k * 0.92f, k * 0.8f, 1});
            } else if (d.prop == Prop::Tank) {
                if (!visible(at, at + Vec2{3, 4})) continue;
                float k = 0.8f + 0.2f * std::sin(clock * 9 + d.phase);
                batch.rect(P, frames.tankLit, at, at + Vec2{3, 4}, Rgba{k, k, k, 1});
            } else if (d.prop == Prop::Tower) {
                float k = phase == Phase::Ending ? std::min(1.0f, endingClock / 1.5f) : 0.08f + 0.04f * std::sin(clock * 3);
                batch.rect(P, frames.towerLit, at, at + Vec2{5, 16}, Rgba{k, k, k, 1});
            }
        }
        for (const Lamp &l : lamps) {
            if (!l.lit) continue;
            Vec2 a = l.position - Vec2{0.4f, 0};
            float k = (0.9f + 0.1f * std::sin(clock * 13 + l.phase)) * (1 + l.flare);
            batch.rect(P, frames.postLit, a, a + Vec2{0.8f, 3.6f}, Rgba{k, k, k, 1});
        }
        if (!plan.boss && phase == Phase::Cleared && timer > 0.5f) {
            float k = std::min(1.0f, (timer - 0.5f) * 2) * (0.85f + 0.15f * std::sin(clock * 17));
            batch.rect(P, frames.beaconLit, goal - Vec2{0.9f, 0}, goal + Vec2{0.9f, 4.8f}, Rgba{k, k, k, 1});
        }
        break;
    }
    case WaterLayer: {
        if (backWater > -50) {
            Rgba deep{0.025f, 0.035f, 0.045f, 1};
            for (float x = std::floor(low.x) - 1; x < high.x + 1; x += 0.5f) {
                float y0 = plan.boss ? backWater + 0.05f * std::sin(x * 0.9f - clock) : waterY(x);
                float y1 = plan.boss ? backWater + 0.05f * std::sin((x + 0.5f) * 0.9f - clock) : waterY(x + 0.5f);
                Rgba s0 = tinted(lightAt(Vec2{x, y0}, list), Rgba{0.13f, 0.16f, 0.19f, 1});
                Rgba s1 = tinted(lightAt(Vec2{x + 0.5f, y1}, list), Rgba{0.13f, 0.16f, 0.19f, 1});
                float bottom = std::min(low.y, y0) - 1;
                litRect(batch, A, frames.white, Vec2{x, bottom}, Vec2{x + 0.5f, std::max(y0, y1)}, deep, deep, s1, s0);
            }
        }
        if (boss.present || boss.state == "sinking") {
            Rgba c = lightAt(boss.hull + Vec2{4.5f, 4}, list);
            if (boss.hurt > 0) c = Rgba{c.r + boss.hurt * 0.6f, c.g, c.b, 1};
            sprite(batch, A, frames.stack, boss.hull + Vec2{5.2f, 4.8f}, Vec2{1.2f, 3}, Vec2{0.5f, 0}, c, std::sin(clock * 0.9f) * 0.02f);
            batch.rect(A, frames.hull, boss.hull, boss.hull + Vec2{9, 6}, c);
        }
        break;
    }
    case DeepGlowLayer: {
        if (boss.present) {
            float k = 0.8f + 0.2f * std::sin(clock * 7) + boss.hurt * 0.5f;
            batch.rect(A, frames.hullGlow, boss.hull, boss.hull + Vec2{9, 6}, Rgba{k, k, k, 1});
            sprite(batch, A, frames.glow, boss.hull + Vec2{1.6f, 2.3f}, Vec2{5, 4}, Vec2{0.5f, 0.5f}, Rgba{0.5f * k, 0.18f * k, 0.05f * k, 1});
            Vec2 top = boss.hull + Vec2{5.2f, 7.8f};
            sprite(batch, A, frames.glow, top, Vec2{1.4f, 1.4f}, Vec2{0.5f, 0.5f}, Rgba{0.45f, 0.15f, 0.05f, 1});
        }
        if (backWater > -50) {
            for (const Light &l : list) {
                float surface = plan.boss ? backWater : waterY(l.position.x);
                float height = l.position.y - surface;
                if (height < 0 || height > 14) continue;
                float k = l.strength * 0.22f / (1 + height * 0.15f);
                for (int i = 0; i < 7; ++i) {
                    float y = surface - 0.15f - float(i) * 0.32f;
                    float wobble = std::sin(clock * 2.1f + float(i) * 1.7f + l.position.x) * 0.18f;
                    float w = (0.9f + 0.4f * std::sin(clock * 3.3f + float(i) * 2.3f)) * (1 - float(i) * 0.09f);
                    sprite(batch, A, frames.soft, Vec2{l.position.x + wobble, y}, Vec2{w, 0.16f}, Vec2{0.5f, 0.5f}, times(l.colour, k * (1 - float(i) * 0.12f)));
                }
            }
        }
        break;
    }
    case TileLayerIndex: {
        int c0 = std::max(0, int(std::floor(low.x)) - 1), c1 = std::min(plan.columns - 1, int(std::floor(high.x)) + 1);
        int r0 = std::max(0, int(std::floor(low.y)) - 1), r1 = std::min(plan.rows - 1, int(std::floor(high.y)) + 1);
        int W = c1 - c0 + 2, H = r1 - r0 + 2;
        std::vector<Rgba> corner(std::size_t(W * H));
        for (int r = 0; r < H; ++r)
            for (int c = 0; c < W; ++c) corner[std::size_t(r * W + c)] = lightAt(Vec2{float(c0 + c), float(r0 + r)}, list);
        auto at = [&](int c, int r) { return corner[std::size_t((r - r0) * W + (c - c0))]; };
        for (int r = r0; r <= r1; ++r) {
            for (int c = c0; c <= c1; ++c) {
                phys::Cell cell = grid.at(c, r);
                char ch = plan.at(c, r);
                Vec2 a{float(c), float(r)}, b{float(c + 1), float(r + 1)};
                if (cell == phys::Cell::Solid && ch != 'k') {
                    std::size_t k = std::size_t(r * plan.columns + c);
                    const TileFrames &tf = frames.tiles[std::size_t(material[k])];
                    bool top = !solidAt(c, r + 1);
                    int frame = top ? tf.top[std::size_t(variant[k])] : tf.inner[std::size_t(variant[k])];
                    std::uint32_t hc = std::uint32_t(c) * 73856093u ^ std::uint32_t(r) * 19349663u;
                    hc ^= hc >> 13;
                    hc *= 0x5bd1e995u;
                    hc ^= hc >> 15;
                    float stone = float(hc & 0xffff) / 65535.0f, hue = float((hc >> 16) & 0xff) / 255.0f - 0.5f;
                    float patch = 0.5f + 0.5f * std::sin(float(c) * 0.37f + float(r) * 1.3f) * std::sin(float(c) * 0.11f + 2.1f);
                    float shade = (0.84f + 0.26f * stone) * (1 - 0.16f * patch);
                    float occlusion = (1 - 0.1f * float(std::min(depth[k], 5))) * shade;
                    float occBelow = (1 - 0.1f * float(std::min(depth[k] + 1, 5))) * shade;
                    Rgba tone{1 + 0.1f * hue, 1, 1 - 0.1f * hue, 1};
                    if (r < plan.water) {
                        occlusion *= 0.55f;
                        occBelow *= 0.55f;
                    }
                    litRect(batch, T, frame, a, b, tinted(times(at(c, r), occBelow), tone), tinted(times(at(c + 1, r), occBelow), tone), tinted(times(at(c + 1, r + 1), occlusion), tone),
                            tinted(times(at(c, r + 1), occlusion), tone));
                    Rgba edge = times(at(c, r), occlusion);
                    if (!solidAt(c - 1, r)) batch.rect(T, tf.left, a, Vec2{a.x + 0.1875f, b.y}, edge);
                    if (!solidAt(c + 1, r)) batch.rect(T, tf.right, Vec2{b.x - 0.1875f, a.y}, b, edge);
                    if (!solidAt(c, r - 1) && r > 0) batch.rect(T, tf.under, a, Vec2{b.x, a.y + 0.1875f}, edge);
                } else if (cell == phys::Cell::OneWay && ch != 'h') {
                    std::size_t k = std::size_t(r * plan.columns + c);
                    int frame = material[k] == Metal ? frames.grating : frames.plank;
                    Vec2 pa{a.x, b.y - 0.4f};
                    litRect(batch, T, frame, pa, b, at(c, r), at(c + 1, r), at(c + 1, r + 1), at(c, r + 1));
                }
            }
        }
        for (std::size_t i = 0; i < hidden.size(); ++i) {
            if (reveal[i] < 0.02f) continue;
            Vec2 a{hidden[i].x, hidden[i].y + 0.6f}, b{hidden[i].x + 1, hidden[i].y + 1};
            if (!visible(a, b)) continue;
            float shimmer = 0.85f + 0.15f * std::sin(clock * 4 + hidden[i].x);
            Rgba c{0.85f * shimmer, 0.95f * shimmer, 1.0f * shimmer, reveal[i]};
            batch.rect(T, frames.ghost, a, b, c);
        }
        break;
    }
    case ActorLayer: {
        auto shadow = [&](Vec2 p, float width) {
            float s = surfaceBelow(p.x, p.y + 0.05f);
            if (s < -50) return;
            float h = p.y - s;
            if (h < -0.1f || h > 6) return;
            float a = 0.55f * (1 - h / 6);
            sprite(batch, A, frames.shadow, Vec2{p.x, s - 0.05f}, Vec2{width * (1 + h * 0.08f), 0.3f}, Vec2{0.5f, 0.5f}, Rgba{1, 1, 1, a});
        };
        for (const Vial &v : vials) {
            if (v.taken) continue;
            Vec2 p = v.position + Vec2{0, std::sin(clock * 2.2f + v.phase) * 0.06f};
            if (!visible(p, p)) continue;
            sprite(batch, A, frames.vial, p, Vec2{0.4f, 0.6f}, Vec2{0.5f, 0.5f}, lightAt(p, list), std::sin(clock * 1.7f + v.phase) * 0.12f);
        }
        if (!powerTaken) {
            int frame = plan.power == Power::Coat ? frames.coat : (plan.power == Power::Hook ? frames.grapnel : frames.lantern);
            Vec2 size = plan.power == Power::Coat ? Vec2{1, 1.2f} : (plan.power == Power::Hook ? Vec2{1, 1} : Vec2{0.7f, 1});
            Vec2 p = powerAt + Vec2{0, std::sin(clock * 1.8f) * 0.1f};
            sprite(batch, A, frame, p, size, Vec2{0.5f, 0.5f}, lightAt(p, list));
        }
        for (const Enemy &e : enemies) {
            if (!e.alive && e.gone > 2.5f) continue;
            Vec2 p = e.body.position;
            if (!visible(p - Vec2{2, 2}, p + Vec2{2, 2})) continue;
            Rgba c = lightAt(p + Vec2{0, 0.5f}, list);
            if (e.hurt > 0 && std::fmod(e.hurt, 0.2f) < 0.1f) c = Rgba{c.r + 0.5f, c.g + 0.15f, c.b, 1};
            if (!e.alive) c.a = clamp01(1 - e.gone / 2.5f);
            switch (e.kind) {
            case Kind::Crab: {
                if (e.alive) shadow(p, 1.5f);
                int frame = !e.alive ? frames.crabDead : (e.squash > 0 ? frames.crabUp : frames.crab[std::size_t(int(e.anim * 3) % int(frames.crab.size()))]);
                sprite(batch, A, frame, p, Vec2{1.8f, 1.2f}, Vec2{0.5f, 0.02f}, c, e.alive ? 0 : e.angle, false, !e.alive);
                break;
            }
            case Kind::Whelk: {
                if (e.alive) shadow(p, 1.6f);
                int frame = frames.whelk[std::size_t(int(e.anim * 6) % int(frames.whelk.size()))];
                sprite(batch, A, frame, p, Vec2{1.8f, 2.0f}, Vec2{0.5f, 0.02f}, c, e.alive ? 0 : e.angle, e.dir < 0);
                break;
            }
            case Kind::Moth: {
                int frame = frames.moth[std::size_t(int(e.anim) % int(frames.moth.size()))];
                sprite(batch, A, frame, p, Vec2{1.6f, 1.2f}, Vec2{0.5f, 0.5f}, c, e.alive ? e.body.velocity.x * -0.05f : e.angle, e.dir < 0);
                break;
            }
            case Kind::Eel: {
                if (!e.active && e.alive) break;
                int frame = frames.eel[std::size_t(int(e.anim) % int(frames.eel.size()))];
                bool left = e.body.velocity.x < 0;
                sprite(batch, A, frame, p, Vec2{2.4f, 0.8f}, Vec2{0.5f, 0.5f}, c, e.angle, false, left);
                break;
            }
            }
        }
        if (boss.present || boss.state == "sinking") {
            Vec2 shoulder = boss.hull + Vec2{6.0f, 4.6f};
            Vec2 elbow = shoulder + Vec2{std::cos(boss.armAngle), std::sin(boss.armAngle)} * 5.5f;
            Rgba c = lightAt(elbow, list);
            if (boss.hurt > 0) c = Rgba{c.r + boss.hurt * 0.6f, c.g + boss.hurt * 0.1f, c.b, 1};
            sprite(batch, A, frames.arm, shoulder, Vec2{6.0f, 1.1f}, Vec2{0.06f, 0.5f}, c, boss.armAngle);
            sprite(batch, A, frames.forearm, elbow, Vec2{5.4f, 1.0f}, Vec2{0.05f, 0.5f}, c, boss.foreAngle);
            Rgba cc = lightAt(boss.claw, list);
            if (boss.hurt > 0) cc = Rgba{cc.r + boss.hurt * 0.6f, cc.g + boss.hurt * 0.1f, cc.b, 1};
            if (boss.stuck) shadow(boss.claw - Vec2{0, 2.1f}, 3.0f);
            sprite(batch, A, frames.claw, boss.claw, Vec2{3, 2.4f}, Vec2{0.5f, 0.92f}, cc);
        }
        bool showHero = phase == Phase::Playing || phase == Phase::Paused || phase == Phase::Dying || phase == Phase::Cleared;
        auto castShadows = [&](Vec2 foot, float height, float width) {
            float s = surfaceBelow(foot.x, foot.y + 0.05f);
            if (s < -50 || foot.y - s > 0.4f) return;
            for (const Light &l : list) {
                if (!l.shadows) continue;
                float above = l.position.y - s;
                float dx = foot.x - l.position.x;
                if (above <= height + 0.2f || std::fabs(dx) > l.radius) continue;
                float reach = std::min(dx * height / (above - height), 5.0f * (dx < 0 ? -1.0f : 1.0f));
                float k = l.strength * (1 - std::fabs(dx) / l.radius) * visibility(l.position, foot + Vec2{0, 0.3f});
                if (k < 0.03f) continue;
                Vec2 centre{foot.x + reach * 0.5f, s - 0.04f};
                sprite(batch, A, frames.shadow, centre, Vec2{std::fabs(reach) + width, 0.26f}, Vec2{0.5f, 0.5f}, Rgba{1, 1, 1, std::min(0.6f, 0.45f * k)});
            }
        };
        if (showHero) {
            Vec2 p = hero.body.position;
            if (rope.active || rope.flying) {
                Vec2 hand = grip() + Vec2{hero.facingRight ? 0.12f : -0.12f, 0.2f};
                Vec2 end = rope.flying ? hand + (rope.anchor - hand) * clamp01(rope.throwTime / 0.12f) : rope.anchor;
                Vec2 mid = (hand + end) * 0.5f + Vec2{0, rope.flying ? -0.3f : -0.04f};
                Rgba rc = tinted(lightAt(mid, list), Rgba{0.42f, 0.33f, 0.22f, 1});
                batch.line(A, frames.white, hand, mid, 0.05f, rc);
                batch.line(A, frames.white, mid, end, 0.05f, rc);
            }
            if (phase != Phase::Dying) {
                shadow(p, 1.0f);
                if (!gpu) castShadows(p, 1.75f, 0.5f);
            }
        }
        for (const Enemy &e : enemies) {
            if (gpu || !e.alive || e.kind == Kind::Eel || e.kind == Kind::Moth) continue;
            if (!visible(e.body.position - Vec2{2, 2}, e.body.position + Vec2{2, 2})) continue;
            castShadows(e.body.position, e.kind == Kind::Whelk ? 1.9f : 0.7f, e.kind == Kind::Whelk ? 0.9f : 1.0f);
        }
        for (Vec2 c : crates) {
            int cx = int(c.x), cy = int(c.y);
            if (gpu || plan.at(cx, cy - 1) == 'k' || !visible(c, c + Vec2{1, 1})) continue;
            int stack = 1;
            while (plan.at(cx, cy + stack) == 'k') ++stack;
            castShadows(Vec2{c.x + 0.5f, c.y}, float(stack), 0.9f);
        }
        for (const Lamp &l : lamps) {
            if (!l.lit) continue;
            Vec2 head = l.position + Vec2{0, 3.05f};
            if (!visible(head, head)) continue;
            for (int m = 0; m < 4; ++m) {
                float fm = float(m);
                Vec2 at = head + Vec2{std::sin(clock * (2.3f + fm * 0.7f) + l.phase + fm * 1.9f) * (0.35f + 0.12f * fm), 0.15f + std::cos(clock * (3.1f + fm * 0.5f) + fm) * 0.3f};
                float flutter = 0.6f + 0.4f * std::sin(clock * 40 + fm * 3);
                sprite(batch, A, frames.dot, at, Vec2{0.07f, 0.05f * flutter + 0.02f}, Vec2{0.5f, 0.5f}, Rgba{1.0f, 0.86f, 0.62f, 0.85f});
            }
        }
        for (const Drip &d : drips) {
            Vec2 tail = d.position - d.velocity * 0.012f;
            Rgba lc = lightAt(d.position, list);
            batch.line(A, frames.white, tail, d.position, 0.025f, Rgba{0.3f + 0.6f * lc.r, 0.32f + 0.6f * lc.g, 0.36f + 0.6f * lc.b, 0.55f});
        }
        drawParticles(batch, steam, list, true);
        drawParticles(batch, spray, list, true);
        break;
    }
    case HeroLayer: {
        bool showHero = phase == Phase::Playing || phase == Phase::Paused || phase == Phase::Dying || phase == Phase::Cleared;
        if (!showHero || heroHidden) break;
        const rnd::Atlas &H = cast;
        Vec2 p = hero.body.position;
        float rotation = 0;
        if (phase == Phase::Dying && event != "drowned") rotation = timer * 2.0f * (hero.facingRight ? 1.0f : -1.0f);
        if (rope.active) {
            Vec2 r = rope.anchor - grip();
            rotation = std::atan2(r.x, r.y) * -0.3f;
        }
        float alpha = 1;
        if (invulnerable > 0 && phase == Phase::Playing && std::fmod(invulnerable, 0.16f) < 0.08f) alpha = 0.45f;
        if (phase == Phase::Dying && event == "drowned") alpha = clamp01(1 - timer / 1.2f);
        Vec2 size{1.8f * squashX, 2.1f * squashY};
        Vec2 pivot{0.5f, 0.12f / 2.1f};
        auto lit = [&](int frame, float a) {
            std::size_t before = batch.quads();
            bool flip = !hero.facingRight;
            if (flip && frame >= 0 && std::size_t(frame) < frames.mirror.size() && frames.mirror[std::size_t(frame)] > 0) {
                frame = frames.mirror[std::size_t(frame)];
                flip = false;
            }
            sprite(batch, H, frame, p, size, pivot, Rgba{1, 1, 1, a}, rotation, flip);
            float *w = batch.writable() + before * rnd::kSpriteFloats * rnd::kSpriteVertices;
            for (int v = 0; v < rnd::kSpriteVertices; ++v) {
                float *q = w + v * rnd::kSpriteFloats;
                Vec2 at{q[0], q[1]};
                Rgba c = lightAt(p + (at - p) * 0.8f + Vec2{0, 0.15f}, list);
                float va = q[7];
                q[4] = c.r * va;
                q[5] = c.g * va;
                q[6] = c.b * va;
            }
        };
        lit(heroFrame, alpha);
        if (heroBlend > 0.01f && heroPrev != heroFrame) lit(heroPrev, alpha * heroBlend * 0.85f);
        break;
    }
    case CastShadowLayer: {
        bool showHero = phase == Phase::Playing || phase == Phase::Paused || phase == Phase::Cleared;
        if (!showHero || gpuLighting) break;
        Vec2 centre = hero.body.position + Vec2{0, 1};
        for (const Light &l : list) {
            if (!l.shadows) continue;
            Vec2 d = centre - l.position;
            float dist = numen::length(d);
            if (dist > l.radius || dist < 0.3f) continue;
            Vec2 at = hero.body.position + d * 0.45f;
            bool wall = false;
            for (const Decor &dc : decor) {
                bool back = dc.prop == Prop::Facade0 || dc.prop == Prop::Facade1 || dc.prop == Prop::Facade2 || dc.prop == Prop::Tower || dc.prop == Prop::Tank;
                Vec2 size = dc.prop == Prop::Tower ? Vec2{5, 16} : (dc.prop == Prop::Tank ? Vec2{3, 4} : Vec2{5, 8});
                if (back && at.x > dc.position.x && at.x < dc.position.x + size.x && at.y + 1 > dc.position.y && at.y + 1 < dc.position.y + size.y) wall = true;
            }
            if (!wall) continue;
            float k = l.strength * (1 - dist / l.radius) * visibility(l.position, centre);
            if (k < 0.05f) continue;
            sprite(batch, cast, heroFrame, at, Vec2{1.8f * 1.35f, 2.1f * 1.35f}, Vec2{0.5f, 0.12f / 2.1f}, Rgba{0.02f, 0.02f, 0.03f, std::min(0.45f, 0.32f * k)}, 0, !hero.facingRight);
        }
        break;
    }
    case FrontWaterLayer: {
        if (plan.water > 0) {
            int c0 = std::max(0, int(std::floor(low.x)) - 1), c1 = std::min(plan.columns - 1, int(std::floor(high.x)) + 1);
            for (int c = c0; c <= c1; ++c) {
                if (grid.at(c, plan.water - 1) != phys::Cell::Hazard) continue;
                for (int half = 0; half < 2; ++half) {
                    float x = float(c) + float(half) * 0.5f;
                    float y0 = waterY(x), y1 = waterY(x + 0.5f);
                    Rgba s0 = tinted(lightAt(Vec2{x, y0}, list), Rgba{0.16f, 0.2f, 0.23f, 0.8f});
                    Rgba s1 = tinted(lightAt(Vec2{x + 0.5f, y1}, list), Rgba{0.16f, 0.2f, 0.23f, 0.8f});
                    Rgba deep{0.02f, 0.03f, 0.04f, 0.96f};
                    float bottom = std::min(low.y, std::min(y0, y1)) - 1;
                    litRect(batch, A, frames.white, Vec2{x, bottom}, Vec2{x + 0.5f, std::max(y0, y1)}, deep, deep, s1, s0);
                    Rgba foam = tinted(lightAt(Vec2{x, y0}, list), Rgba{0.6f, 0.65f, 0.7f, 0.35f + 0.25f * plan.storm});
                    batch.line(A, frames.white, Vec2{x, y0}, Vec2{x + 0.5f, y1}, 0.05f, foam);
                    float crest = std::sin(x * 0.55f - clock * 1.3f);
                    if (crest > 0.7f) {
                        Vec2 at{x + 0.25f, (y0 + y1) * 0.5f + 0.03f};
                        sprite(batch, A, frames.soft, at, Vec2{0.6f, 0.12f}, Vec2{0.5f, 0.5f}, withAlpha(foam, 0.3f * (crest - 0.7f) / 0.3f * (0.5f + plan.storm)));
                    }
                }
            }
        }
        for (const Fog &f : fog) {
            if (f.depth != 1) continue;
            Rgba c = tinted(lightAt(f.position, list), Rgba{0.6f, 0.65f, 0.72f, f.alpha});
            sprite(batch, A, frames.fog, f.position, Vec2{f.size * 1.4f, f.size * 0.35f}, Vec2{0.5f, 0.5f}, c);
        }
        break;
    }
    case GlowLayer: {
        for (const Light &l : list) {
            float r = l.radius;
            sprite(batch, A, frames.glow, l.position, Vec2{r * 1.3f, r * 1.3f}, Vec2{0.5f, 0.5f}, times(l.colour, l.strength * 0.16f));
            sprite(batch, A, frames.glow, l.position, Vec2{r * 0.32f, r * 0.32f}, Vec2{0.5f, 0.5f}, times(l.colour, l.strength * 0.35f));
            float s = surfaceBelow(l.position.x, l.position.y);
            float h = l.position.y - s;
            if (s > -50 && h > 0.3f && h < 6) {
                float k = l.strength * 0.4f * (1 - h / 6);
                sprite(batch, A, frames.soft, Vec2{l.position.x, s - 0.08f}, Vec2{r * 0.8f, 0.22f}, Vec2{0.5f, 0.5f}, times(l.colour, k));
            }
            if (s > -50 && h > 0.3f && h < 7 && s >= float(plan.water)) {
                float k = l.strength * (1 - h / 7);
                for (int i = 0; i < 6; ++i) {
                    float t = (float(i) + 0.5f) / 6;
                    float fi = float(i);
                    float shimmer = 0.55f + 0.45f * std::sin(clock * 3.1f + fi * 1.7f + l.position.x * 2.3f);
                    Vec2 at{l.position.x + 0.06f * std::sin(clock * 2.0f + fi * 2.1f), s - 0.06f - t * 0.85f};
                    sprite(batch, A, frames.soft, at, Vec2{0.16f + 0.14f * t, 0.16f}, Vec2{0.5f, 0.5f}, times(l.colour, k * 0.26f * shimmer * (1 - t * 0.65f)));
                }
            }
        }
        for (const Vial &v : vials) {
            if (v.taken) continue;
            Vec2 p = v.position + Vec2{0, std::sin(clock * 2.2f + v.phase) * 0.06f};
            if (!visible(p, p)) continue;
            sprite(batch, A, frames.glow, p, Vec2{0.9f, 0.9f}, Vec2{0.5f, 0.5f}, Rgba{0.35f, 0.22f, 0.08f, 1});
        }
        if (!powerTaken) sprite(batch, A, frames.glow, powerAt, Vec2{2.2f, 2.2f}, Vec2{0.5f, 0.5f}, Rgba{0.3f, 0.26f, 0.16f, 1});
        for (const Enemy &e : enemies) {
            if (!e.alive) continue;
            if (e.kind == Kind::Whelk) {
                Vec2 port = e.body.position + Vec2{e.dir * 0.22f, 1.3f};
                float k = 0.7f + 0.3f * std::sin(clock * 6 + e.home.x);
                sprite(batch, A, frames.whelkPort, port, Vec2{0.5f, 0.5f}, Vec2{0.5f, 0.5f}, Rgba{k, k, k, 1});
                sprite(batch, A, frames.glow, port, Vec2{1.8f, 1.8f}, Vec2{0.5f, 0.5f}, Rgba{0.3f * k, 0.12f * k, 0.03f * k, 1});
            } else if (e.kind == Kind::Moth) {
                sprite(batch, A, frames.glow, e.body.position, Vec2{1.2f, 1.2f}, Vec2{0.5f, 0.5f}, Rgba{0.06f, 0.1f, 0.12f, 1});
            }
        }
        if (boss.present && boss.stuck) {
            float k = 0.6f + 0.4f * std::sin(clock * 10);
            sprite(batch, A, frames.furnace, boss.claw + Vec2{0, 0.15f}, Vec2{0.9f, 0.9f}, Vec2{0.5f, 0.5f}, Rgba{k, k, k, 1});
        }
        if (phase == Phase::Ending) {
            Vec2 lamp = goal + Vec2{0, 13.7f};
            float k = std::min(1.0f, endingClock / 1.5f);
            float sweep = endingClock * 0.9f;
            float reach = 40;
            Vec2 dir{std::cos(sweep), 0.08f * std::sin(sweep * 0.5f)};
            if (dir.x < 0) dir.x *= 0.3f;
            Vec2 end = lamp + Vec2{std::copysign(reach, dir.x) * std::fabs(std::cos(sweep)), dir.y * reach};
            batch.line(A, frames.white, lamp, end, 2.2f, Rgba{0.18f * k, 0.16f * k, 0.12f * k, 1});
            batch.line(A, frames.white, lamp, lamp + (end - lamp) * 0.5f, 0.9f, Rgba{0.22f * k, 0.2f * k, 0.15f * k, 1});
            sprite(batch, A, frames.glow, lamp, Vec2{4, 4}, Vec2{0.5f, 0.5f}, Rgba{0.9f * k, 0.8f * k, 0.6f * k, 1});
        }
        drawParticles(batch, embers, list, false);
        break;
    }
    case RainLayer: {
        for (const Streak &s : streaks) {
            float speed = std::max(numen::length(s.velocity), 0.01f);
            Vec2 tail = s.position - s.velocity * (s.length / speed);
            Rgba l = lightAt(s.position, list);
            float a = s.depth == 2 ? 0.28f : (s.depth == 0 ? 0.16f : 0.22f);
            if (phase == Phase::Ending) a *= std::max(0.0f, 1 - endingClock / 8);
            Rgba c{0.25f + 0.55f * l.r, 0.27f + 0.55f * l.g, 0.3f + 0.55f * l.b, a};
            float w = s.depth == 2 ? 0.032f : (s.depth == 0 ? 0.014f : 0.02f);
            batch.line(A, frames.white, tail, s.position, w, c);
        }
        break;
    }
    case FlashLayer: {
        float w = hudWidth();
        if (flash > 0.01f) batch.rect(A, frames.white, Vec2{0, 0}, Vec2{w, 9}, Rgba{0.22f * flash, 0.24f * flash, 0.3f * flash, 1});
        if (phase == Phase::Ending) {
            float k = clamp01(endingClock / 10.0f) * 0.16f;
            batch.gradient(A, Vec2{0, 0}, Vec2{w, 5}, Rgba{k, k * 0.6f, k * 0.3f, 1}, Rgba{0, 0, 0, 1});
        }
        break;
    }
    case ShadeLayer: {
        float w = hudWidth();
        Rgba dark{0.0f, 0.0f, 0.02f, 0.55f}, clear{0, 0, 0.02f, 0};
        batch.gradient(A, Vec2{0, 0}, Vec2{w, 2.2f}, dark, clear);
        batch.gradient(A, Vec2{0, 7.2f}, Vec2{w, 9}, clear, withAlpha(dark, 0.4f));
        float fade = 0;
        if (phase == Phase::Paused || phase == Phase::Over) fade = 0.55f;
        if (phase == Phase::Dying) fade = smoothStep(0.9f, 1.55f, timer);
        if (phase == Phase::Cleared) fade = smoothStep(2.6f, 3.5f, timer);
        if (phase == Phase::Title) fade = std::max(0.25f, 1 - titleClock / 1.5f);
        if (phase == Phase::Playing && levelTime < 0.6f) fade = 1 - levelTime / 0.6f;
        if (fade > 0) batch.rect(A, frames.white, Vec2{0, 0}, Vec2{w, 9}, Rgba{0, 0, 0.01f, fade});
        break;
    }
    case HudLayer: drawHud(batch); break;
    default: break;
    }
}

float World::text(rnd::SpriteBatch &batch, const std::string &words, Vec2 at, float height, Rgba colour, float align) const {
    float advance = height * 0.6f, space = height * 0.42f;
    float width = 0;
    for (char ch : words) width += ch == ' ' ? space : advance;
    float x = at.x - width * align;
    for (char ch : words) {
        if (ch == ' ') {
            x += space;
            continue;
        }
        char key = ch == 'x' ? 'x' : char(std::toupper(static_cast<unsigned char>(ch)));
        int frame = frames.font[std::size_t(key & 127)];
        if (frame > 0) batch.rect(actors, frame, Vec2{x, at.y}, Vec2{x + height * 0.5f / 0.75f, at.y + height}, colour);
        x += advance;
    }
    return width;
}

void World::drawHud(rnd::SpriteBatch &batch) {
    const rnd::Atlas &A = actors;
    float w = hudWidth();
    Rgba ink{1.0f, 0.95f, 0.85f, 1};
    Rgba dim{0.75f, 0.72f, 0.66f, 0.85f};
    Rgba warm{1.0f, 0.78f, 0.45f, 1};
    auto menuItems = [&]() {
        for (std::size_t i = 0; i < items.size(); ++i) {
            const MenuItem &m = items[i];
            bool on = int(i) == menu;
            if (on) {
                batch.rect(A, frames.white, m.low, m.high, Rgba{0.95f, 0.7f, 0.35f, 0.14f});
                sprite(batch, A, frames.glow, Vec2{m.low.x - 0.25f, (m.low.y + m.high.y) * 0.5f}, Vec2{1.0f, 1.0f}, Vec2{0.5f, 0.5f}, Rgba{1.0f, 0.7f, 0.3f, 0.5f});
                sprite(batch, A, frames.lampIcon, Vec2{m.low.x - 0.25f, (m.low.y + m.high.y) * 0.5f}, Vec2{0.4f, 0.48f}, Vec2{0.5f, 0.5f}, Rgba{1, 1, 1, 1});
            }
            text(batch, m.text, Vec2{w / 2, m.low.y + 0.12f}, 0.42f, on ? warm : dim, 0.5f);
        }
    };
    if (pointerSeen && !items.empty()) sprite(batch, A, frames.spark, pointer, Vec2{0.3f, 0.3f}, Vec2{0.5f, 0.5f}, Rgba{1.0f, 0.85f, 0.6f, 0.9f});
    switch (phase) {
    case Phase::Title: {
        float k = clamp01(titleClock / 1.2f);
        batch.rect(A, frames.logo, Vec2{w / 2 - 4, 5.6f}, Vec2{w / 2 + 4, 7.2f}, Rgba{1, 1, 1, k});
        text(batch, "A LAMPLIGHTER'S NIGHT IN THE STORM", Vec2{w / 2, 5.1f}, 0.3f, withAlpha(dim, k), 0.5f);
        menuItems();
        text(batch, "ARROWS MOVE  SPACE JUMP  SHIFT RUN  X GRAPNEL  P PAUSE", Vec2{w / 2, 0.35f}, 0.24f, withAlpha(dim, 0.7f * k), 0.5f);
        break;
    }
    case Phase::Ending: {
        float k = clamp01((endingClock - 1.0f) / 2.0f);
        text(batch, "THE LIGHT OF TIDEWICK BURNS AGAIN", Vec2{w / 2, 7.4f}, 0.46f, withAlpha(warm, k), 0.5f);
        text(batch, "SCORE " + std::to_string(score), Vec2{w / 2, 6.3f}, 0.36f, withAlpha(ink, k), 0.5f);
        text(batch, "OIL VIALS " + std::to_string(collected) + "   STOMPS " + std::to_string(stomps) + "   FALLS " + std::to_string(deaths), Vec2{w / 2, 5.6f}, 0.3f, withAlpha(dim, k), 0.5f);
        int minutes = int(totalTime / 60), seconds = int(totalTime) % 60;
        text(batch, "NIGHT'S WORK " + std::to_string(minutes) + ":" + (seconds < 10 ? "0" : "") + std::to_string(seconds), Vec2{w / 2, 5.0f}, 0.3f, withAlpha(dim, k), 0.5f);
        if (endingClock > 2.0f) menuItems();
        break;
    }
    default: {
        sprite(batch, A, frames.lampIcon, Vec2{0.45f, 8.35f}, Vec2{0.42f, 0.5f}, Vec2{0.5f, 0.5f}, Rgba{1, 1, 1, 1});
        text(batch, "x" + std::to_string(std::max(lives, 0)), Vec2{0.75f, 8.12f}, 0.42f, ink, 0);
        sprite(batch, A, frames.vial, Vec2{2.15f, 8.35f}, Vec2{0.32f, 0.48f}, Vec2{0.5f, 0.5f}, Rgba{1, 1, 1, 1});
        text(batch, std::to_string(collected), Vec2{2.45f, 8.12f}, 0.42f, ink, 0);
        std::string digits = std::to_string(score);
        while (digits.size() < 6) digits = "0" + digits;
        text(batch, digits, Vec2{w - 0.3f, 8.12f}, 0.42f, ink, 1);
        float x = 0.4f;
        if (hasCoat) {
            sprite(batch, A, frames.coat, Vec2{x, 7.55f}, Vec2{0.42f, 0.5f}, Vec2{0.5f, 0.5f}, Rgba{1, 1, 1, gliding ? 1.0f : 0.75f});
            x += 0.55f;
        }
        if (hasHook) {
            sprite(batch, A, frames.grapnel, Vec2{x, 7.55f}, Vec2{0.45f, 0.45f}, Vec2{0.5f, 0.5f}, Rgba{1, 1, 1, rope.active ? 1.0f : 0.75f});
            x += 0.55f;
        }
        if (hasLantern) sprite(batch, A, frames.lantern, Vec2{x, 7.55f}, Vec2{0.33f, 0.47f}, Vec2{0.5f, 0.5f}, Rgba{1, 1, 1, 0.85f});
        text(batch, "NIGHT " + std::to_string(level + 1), Vec2{w - 0.3f, 7.55f}, 0.26f, dim, 1);
        if (plan.boss && boss.state != "waiting" && !boss.defeated) {
            text(batch, "DREDGEMAW", Vec2{w / 2, 8.3f}, 0.3f, dim, 0.5f);
            for (int i = 0; i < 4; ++i) {
                Vec2 c{w / 2 - 0.9f + float(i) * 0.6f, 8.0f};
                bool alive = i < boss.health;
                sprite(batch, A, frames.furnace, c, Vec2{0.42f, 0.42f}, Vec2{0.5f, 0.5f}, alive ? Rgba{1, 1, 1, 1} : Rgba{0.25f, 0.22f, 0.2f, 0.6f});
            }
        }
        if (bannerTime > 0 && phase != Phase::Over) {
            float k = clamp01(bannerTime * 1.5f);
            text(batch, banner, Vec2{w / 2, 6.2f}, 0.4f, withAlpha(warm, k), 0.5f);
        }
        if (phase == Phase::Paused) {
            text(batch, "PAUSED", Vec2{w / 2, 5.6f}, 0.6f, ink, 0.5f);
            menuItems();
        }
        if (phase == Phase::Over) {
            text(batch, "THE STORM HAS WON THIS NIGHT", Vec2{w / 2, 5.6f}, 0.48f, warm, 0.5f);
            text(batch, "SCORE " + std::to_string(score), Vec2{w / 2, 4.9f}, 0.32f, dim, 0.5f);
            menuItems();
        }
        break;
    }
    }
}

void World::drawParticles(rnd::SpriteBatch &batch, const rnd::Particles2D &system, const std::vector<Light> &list, bool lit) const {
    for (const rnd::Particle &p : system.particles()) {
        float t = clamp01(p.age / std::max(p.life, 1e-4f));
        Rgba c{p.colour.r + (p.endColour.r - p.colour.r) * t, p.colour.g + (p.endColour.g - p.colour.g) * t, p.colour.b + (p.endColour.b - p.colour.b) * t,
               p.colour.a + (p.endColour.a - p.colour.a) * t};
        if (c.a <= 0.003f) continue;
        if (lit) {
            Rgba l = lightAt(p.position, list);
            c = Rgba{c.r * (0.25f + 0.85f * l.r), c.g * (0.25f + 0.85f * l.g), c.b * (0.25f + 0.85f * l.b), c.a};
        }
        float size = p.size + (p.endSize - p.size) * t;
        sprite(batch, actors, p.frame, p.position, Vec2{size, size}, Vec2{0.5f, 0.5f}, c, p.rotation);
    }
}

void World::drawRain(rnd::SpriteBatch &batch, Vec2 parallax, int count, float length, float width, float alpha, std::uint32_t seed) const {
    if (alpha <= 0.002f || !scenery) return;
    float calm = phase == Phase::Ending ? std::max(0.0f, 1 - endingClock / 8) : 1.0f;
    Vec2 l = camera.viewLow(aspect, parallax), h = camera.viewHigh(aspect, parallax);
    float wide = h.x - l.x + 2, high = h.y - l.y + 2;
    float speed = 14 * (0.4f + parallax.x);
    Vec2 slant{wind * 0.35f, -1};
    float k = 1 + flash * 1.5f;
    Rgba c{0.5f * k, 0.55f * k, 0.62f * k, alpha * calm};
    auto hash = [](std::uint32_t x) {
        x ^= x >> 16;
        x *= 0x7feb352du;
        x ^= x >> 15;
        x *= 0x846ca68bu;
        x ^= x >> 16;
        return float(x & 0xffffff) / 16777216.0f;
    };
    for (int i = 0; i < count; ++i) {
        std::uint32_t key = std::uint32_t(i) * 2654435761u + seed;
        float hx = hash(key), hy = hash(key + 1), hv = 0.8f + 0.4f * hash(key + 2);
        float y = h.y + 1 - std::fmod(hy * high + clock * speed * hv, high);
        float x = l.x - 1 + std::fmod(hx * wide + (h.y + 1 - y) * wind * 0.35f + 100 * wide, wide);
        Vec2 a{x, y};
        batch.line(*scenery, 0, a, a + slant * length, width, c);
    }
}

std::array<float, 6> World::view(int layer, float aspectNow) const {
    switch (layer) {
    case SkyLayer:
    case CloudFlashLayer: return camera.transform(aspectNow, Vec2{0.03f, 0.03f});
    case BoltLayer: return camera.transform(aspectNow, Vec2{0.08f, 0.05f});
    case FarLayer: return camera.transform(aspectNow, Vec2{0.1f, 0.1f});
    case MidLayer: return camera.transform(aspectNow, Vec2{0.25f, 0.25f});
    case NearLayer: return camera.transform(aspectNow, Vec2{0.5f, 0.5f});
    case FlashLayer:
    case ShadeLayer:
    case HudLayer: {
        float w = 9 * aspectNow;
        return {2 / w, 0, -1, 0, 2.0f / 9.0f, -1};
    }
    default: return camera.transform(aspectNow);
    }
}

}
