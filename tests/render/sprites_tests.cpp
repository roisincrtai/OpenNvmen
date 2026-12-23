#include "../check.hpp"
#include "sprites.hpp"

#include <cmath>
#include <string>

using namespace numen;
using namespace numen::render;
using numen::procedural::Drawing;
using numen::procedural::Rgba;
using numen::testing::check;

namespace {

Vec2 mapped(const std::array<float, 6> &m, Vec2 p) { return {m[0] * p.x + m[1] * p.y + m[2], m[3] * p.x + m[4] * p.y + m[5]}; }

void atlases() {
    Atlas atlas(64, 64, 1);
    check(atlas.frames() == 1 && atlas.white() == 0, "an atlas starts with a white frame");
    Rgba w = atlas.image().at(atlas.frame(0).x + 1, atlas.frame(0).y + 1);
    check(w.r == 1 && w.a == 1, "the white frame is white");
    int a = atlas.add(20, 10);
    int b = atlas.add(20, 10);
    const AtlasFrame &fa = atlas.frame(a), &fb = atlas.frame(b);
    check(a == 1 && b == 2 && fb.x >= fa.x + fa.width + 2, "frames are packed side by side with padding");
    check(std::fabs(fa.u0 - fa.x / 64.0f) < 1e-6f && std::fabs(fa.v1 - (fa.y + fa.height) / 64.0f) < 1e-6f, "a frame knows its texture coordinates");
    int c = atlas.add(40, 30);
    check(c > 0 && atlas.frame(c).y >= fa.y + fa.height, "a frame that does not fit on the shelf starts a new one");
    check(atlas.add(80, 10) == -1 && atlas.add(40, 40) == -1, "a frame that cannot fit is refused");
    auto painter = atlas.painter(a, 10);
    painter.circle({1, 0.5f}, 0.4f, Rgba{1, 0, 0, 1});
    Rgba centre = atlas.image().at(fa.x + 10, fa.y + 5);
    check(centre.r > 0.99f && centre.g < 0.01f, "a painter draws into its frame");
    check(atlas.image().at(fb.x + 10, fb.y + 5).a == 0, "drawing stays inside its frame");
    check(atlas.bytes().size() == 64u * 64u * 4u, "an atlas gives its pixels for upload");
    atlas.extrude(a);
    check(atlas.image().at(fa.x - 1, fa.y + 5).a == atlas.image().at(fa.x, fa.y + 5).a, "extruding copies a frame's edge into its padding");
    Drawing d;
    d.origin = {0, 1};
    d.circle({0.5f, 0.5f}, 0.3f, Rgba{0, 1, 0, 1});
    atlas.paint(b, 10, d);
    check(atlas.image().at(fb.x + 5, fb.y + 5).g > 0.99f, "an atlas paints a drawing into a frame");
}

void batches() {
    Atlas atlas(32, 32);
    SpriteBatch batch;
    Sprite s;
    s.frame = atlas.white();
    s.position = {10, 5};
    s.size = {2, 4};
    s.pivot = {0.5f, 0};
    s.colour = {1, 0.5f, 0, 0.5f};
    batch.add(atlas, s);
    check(batch.quads() == 1 && batch.floats() == 6u * kSpriteFloats, "a sprite is one quad of six vertices");
    const auto &v = batch.vertices();
    check(v[0] == 9 && v[1] == 5 && v[2 * kSpriteFloats] == 11 && v[2 * kSpriteFloats + 1] == 9, "a sprite sits on its pivot");
    check(std::fabs(v[4] - 0.5f) < 1e-6f && std::fabs(v[5] - 0.25f) < 1e-6f && v[7] == 0.5f, "colours are premultiplied by alpha");
    batch.clear();
    s.rotation = 3.14159265f / 2;
    s.pivot = {0.5f, 0.5f};
    s.size = {2, 2};
    batch.add(atlas, s);
    check(std::fabs(batch.vertices()[0] - 11) < 1e-4f && std::fabs(batch.vertices()[1] - 4) < 1e-4f, "a sprite turns around its pivot");
    batch.clear();
    s.rotation = 0;
    s.flipX = true;
    batch.add(atlas, s);
    const AtlasFrame &f = atlas.frame(s.frame);
    check(batch.vertices()[2] == f.u1, "a flipped sprite swaps its texture coordinates");
    batch.gradient(atlas, {0, 0}, {1, 1}, {0, 0, 0, 1}, {1, 1, 1, 1});
    batch.line(atlas, atlas.white(), {0, 0}, {3, 0}, 0.5f, {1, 1, 1, 1});
    check(batch.quads() == 3, "gradients and lines are quads too");
    SpriteBatch boxes;
    boxes.reserve(4);
    boxes.rect(atlas, atlas.white(), {-1, -0.5f}, {2, 0.5f}, {1, 0.5f, 0.25f, 0.5f});
    const std::vector<float> &r = boxes.vertices();
    check(boxes.quads() == 1 && r[0] == -1 && r[1] == -0.5f && r[16] == 2 && r[17] == 0.5f, "a rect spans its two corners");
    check(r[4] == 0.5f && r[5] == 0.25f && r[6] == 0.125f && r[7] == 0.5f, "a rect's colour is premultiplied by its opacity");
    SpriteBatch joined;
    joined.append(boxes);
    joined.append(boxes);
    check(joined.quads() == 2 && joined.vertices()[0] == -1, "batches append in order");
    float *room = joined.extend(3);
    check(joined.quads() == 5 && room == joined.writable() + 2 * kSpriteFloats * kSpriteVertices, "extend makes room for quads after the ones drawn");
    room[0] = 7;
    joined.keep(3);
    check(joined.quads() == 3 && joined.vertices()[2 * kSpriteFloats * kSpriteVertices] == 7, "keep trims a batch to its first quads");
    joined.keep(10);
    check(joined.quads() == 3, "keep never grows a batch");
}

void cameras() {
    Camera2D camera;
    camera.height = 10;
    camera.snap({20, 3}, 16.0f / 9);
    auto m = camera.transform(16.0f / 9);
    Vec2 c = mapped(m, camera.centre);
    check(std::fabs(c.x) < 1e-5f && std::fabs(c.y) < 1e-5f, "the camera centre is the middle of the picture");
    Vec2 top = mapped(m, camera.centre + Vec2{0, 5});
    check(std::fabs(top.y - 1) < 1e-5f, "the camera shows its height");
    auto far = camera.transform(16.0f / 9, {0.5f, 0.5f});
    Vec2 seen = mapped(far, camera.centre * 0.5f);
    check(std::fabs(seen.x) < 1e-5f, "a parallax layer moves at its share of the camera's speed");
    Vec2 start = camera.centre;
    for (int i = 0; i < 120; ++i) camera.track({30, 3}, {8, 0}, true, 1.0f / 120, 16.0f / 9);
    check(camera.centre.x > start.x && camera.centre.x < 30 + camera.follow.lookAhead + 0.01f, "the camera follows the target smoothly");
    float wasAhead = camera.ahead();
    check(wasAhead > 0.5f, "the camera looks ahead in the direction of travel: " + std::to_string(wasAhead));
    for (int i = 0; i < 600; ++i) camera.track({30, 3}, {0, 0}, true, 1.0f / 120, 16.0f / 9);
    check(std::fabs(camera.centre.x - 30) < 0.7f && camera.ahead() < wasAhead, "the camera settles on a target that stops");
    float y = camera.centre.y;
    for (int i = 0; i < 30; ++i) camera.track({30, 4}, {0, 6}, false, 1.0f / 120, 16.0f / 9);
    check(std::fabs(camera.centre.y - y) < 0.2f, "a short jump does not drag the camera up and down");
    camera.low = {0, 0};
    camera.high = {40, 20};
    camera.snap({1, 1}, 16.0f / 9);
    check(camera.viewLow(16.0f / 9).x >= -1e-4f && camera.viewLow(16.0f / 9).y >= -1e-4f, "the camera stays inside the level");
    Vec2 before = camera.shown();
    camera.shake(1);
    camera.settle(0.01f);
    Vec2 shaken = camera.shown();
    check(length(shaken - before) > 0.0f, "a shake moves the view");
    for (int i = 0; i < 200; ++i) camera.settle(0.01f);
    check(length(camera.shown() - camera.centre) < 1e-4f, "a shake dies away");
    Camera2D first = camera, second = camera;
    first.shake(0.8f);
    first.settle(0.013f);
    first.snap({5, 5}, 16.0f / 9);
    second.snap({5, 5}, 16.0f / 9);
    first.shake(0.5f);
    second.shake(0.5f);
    first.settle(0.02f);
    second.settle(0.02f);
    check(length(first.shown() - second.shown()) < 1e-6f, "a snap stills the camera, so a shake after it plays the same every time");
}

void tiles() {
    Atlas atlas(32, 32);
    TileLayer layer(100, 20, 1);
    for (int c = 0; c < 100; ++c) layer.set(c, 0, atlas.white());
    layer.set(5, 3, atlas.white());
    check(layer.at(5, 3) == atlas.white() && layer.at(6, 3) == -1 && layer.at(-1, 0) == -1, "a tile layer stores its frames");
    SpriteBatch batch;
    std::size_t drawn = layer.draw(batch, atlas, {2, -1}, {12, 6});
    check(drawn == 12 && batch.quads() == 12, "only tiles inside the view are drawn: " + std::to_string(drawn));
}

void particles() {
    Particles2D system(16, 7);
    Burst b;
    b.count = 10;
    b.position = {1, 1};
    b.velocity = {0, 3};
    b.gravity = 10;
    b.life = 0.5f;
    b.lifeSpread = 0;
    system.burst(b);
    check(system.live() == 10, "a burst makes its particles");
    system.update(0.1f);
    bool rose = true;
    for (const Particle &p : system.particles()) rose = rose && p.position.y > 1;
    check(rose, "particles move with their velocity");
    system.burst(b);
    check(system.live() == 16, "a full system drops its oldest particles");
    SpriteBatch batch;
    Atlas atlas(16, 16);
    check(system.draw(batch, atlas) == 16 && batch.quads() == 16, "each particle draws one sprite");
    system.update(0.45f);
    check(system.live() == 10, "particles end when their life runs out");
    system.update(0.2f);
    check(system.live() == 0, "every particle ends");
    Particles2D a(8, 3), c(8, 3);
    a.burst(b);
    c.burst(b);
    check(a.particles()[3].velocity.x == c.particles()[3].velocity.x, "the same seed makes the same particles");
}

}

int main() {
    atlases();
    batches();
    cameras();
    tiles();
    particles();
    return numen::testing::finish("render sprites");
}
