#include "../check.hpp"
#include "camera.hpp"
#include "merger.hpp"

#include <cmath>

using namespace numen;
using namespace numen::effects;
using numen::testing::check;

namespace {

Encounter meeting() {
    Encounter e;
    e.seed = 5;
    e.gasShare = 0.22f;
    e.friction = 0.05f;
    e.duration = 170;
    e.period = 200;
    e.first.position = {-26000, 0, -12000};
    e.first.velocity = {380, 0, 0};
    e.first.spin = normalize(Vec3{0.1f, 1, 0.15f});
    e.first.diskRadius = 9500;
    e.second.position = {26000, 2000, 12000};
    e.second.velocity = {-380, 0, 0};
    e.second.spin = normalize(Vec3{0.8f, 0.6f, -0.3f});
    e.second.diskRadius = 8500;
    e.second.mass = 0.8f;
    e.second.haloMass = 3.2f;
    return e;
}

void build() {
    Merger m(meeting(), 3000);
    check(m.stars() == 3000, "a merger holds the stars it was asked for");
    std::size_t first = 0;
    for (std::size_t i = 0; i < m.stars(); ++i) first += m.galaxy(i) == 0 ? 1 : 0;
    check(first > 1200 && first < 1800, "the stars are shared between the two galaxies: " + std::to_string(first));
    check(m.loose(1.2f) == 0, "at the start every star lies in its own disc");
    check(m.time() == 0 && m.steps() == 0, "a merger starts at time zero");
}

void chunks() {
    Merger a(meeting(), 400), b(meeting(), 400);
    for (int k = 1; k <= 240; ++k) a.advanceTo(static_cast<float>(k) / 120);
    b.advanceTo(2);
    float worst = 0;
    for (std::size_t i = 0; i < a.stars(); ++i) worst = std::max(worst, length(a.star(i) - b.star(i)));
    check(a.steps() == b.steps() && worst == 0, "small and large time steps reach the same stars: " + std::to_string(worst));
    a.advanceTo(1);
    check(a.steps() == b.steps(), "time never runs backwards");
}

void tails() {
    Encounter e = meeting();
    Merger m(e, 2000);
    float start = m.separation(0);
    float closest = start, when = 0;
    for (float t = 0; t < e.duration; t += 0.5f) {
        float s = m.separation(t);
        if (s < closest) closest = s, when = t;
    }
    check(closest < start * 0.4f, "the cores fall together: closest " + std::to_string(closest) + " of " + std::to_string(start));
    m.advanceTo(when + 35);
    std::size_t loose = m.loose(1.6f);
    check(loose > m.stars() / 20, "after the first passage tidal tails throw stars far out of both discs: " + std::to_string(loose));
    check(m.separation(e.duration) < start * 0.1f, "dynamical friction merges the cores by the end: " + std::to_string(m.separation(e.duration)));
}

void splats() {
    Merger m(meeting(), 2000);
    render::Atlas atlas(64, 64);
    int dot = atlas.add(8, 8);
    render::Camera camera;
    camera.position = {0, 42000, 76000};
    camera.target = {0, 0, 0};
    camera.nearPlane = 20;
    camera.farPlane = 400000;
    camera.verticalFov = 0.8f;
    Mat4 vp = camera.viewProjection(16.0f / 9, ClipDepth::ZeroToOne);
    render::SpriteBatch batch;
    std::size_t drawn = m.splat(batch, atlas, dot, vp, 2560, 1440, MergerLook{});
    check(drawn > 1500 && drawn <= m.stars() && batch.quads() == drawn, "most stars are in view and each is one quad: " + std::to_string(drawn));
    Projected ahead = project(vp, {0, 0, 0});
    check(ahead.visible && std::fabs(ahead.ndc.x) < 1e-3f && ahead.ndc.y < 0.2f && ahead.ndc.y > -0.2f, "the point looked at is in the middle of the view");
    Projected behind = project(vp, {0, 60000, 160000});
    check(!behind.visible, "a point behind the camera is not drawn");
    const float *v = batch.data();
    bool lit = true;
    float brightest = 0;
    for (std::size_t i = 0; i < batch.quads(); ++i) {
        const float *c = v + i * render::kSpriteFloats * render::kSpriteVertices + 4;
        if (!(c[3] > 0 && c[3] <= 1) || c[0] < 0 || c[1] < 0 || c[2] < 0) lit = false;
        brightest = std::max(brightest, c[0] + c[1] + c[2]);
    }
    check(lit, "every star adds light with an opacity between 0 and 1");
    check(brightest > 1.5f, "stars near the cores shine brighter than the disc: " + std::to_string(brightest));
}

}

int main() {
    build();
    chunks();
    tails();
    splats();
    return numen::testing::finish("effects merger");
}
