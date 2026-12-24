#include "../check.hpp"
#include "aurora.hpp"
#include "collision.hpp"
#include "flow.hpp"
#include "galaxy.hpp"
#include "inscription.hpp"
#include "lightning.hpp"
#include "meadow.hpp"
#include "particles.hpp"
#include "plants.hpp"
#include "volume.hpp"

#include <algorithm>
#include <cmath>
#include <set>

using namespace numen;
using namespace numen::effects;
using numen::testing::check;

namespace {

bool inside(const Bounds3 &b, Vec3 p, float slack) {
    return p.x >= b.lower.x - slack && p.y >= b.lower.y - slack && p.z >= b.lower.z - slack && p.x <= b.upper.x + slack &&
           p.y <= b.upper.y + slack && p.z <= b.upper.z + slack;
}

void motion() {
    Vec3 v{3, 12, -2}, g{0, -9.81f, 0};
    Vec3 closed = travel(v, g, {}, 0, 1.5f);
    check(near(closed, Vec3{4.5f, 18 - 0.5f * 9.81f * 2.25f, -3}, 1e-4f), "without drag a particle follows a parabola");
    Vec3 wind{4, 0, 1};
    float drag = 0.8f;
    Vec3 p, u = v;
    float dt = 1e-4f;
    for (int i = 0; i < 20000; ++i) {
        Vec3 a = g + (wind - u) * drag;
        u = u + a * dt;
        p = p + u * dt;
    }
    Vec3 exact = travel(v, g, wind, drag, 2);
    check(near(exact, p, 2e-2f), "with drag the closed form matches a fine integration");
    check(near(speedAfter(v, g, wind, drag, 2), u, 1e-2f), "the velocity after drag matches the integration");
    Vec3 slope = (travel(v, g, wind, drag, 1.001f) - travel(v, g, wind, drag, 0.999f)) * (1 / 0.002f);
    check(near(slope, speedAfter(v, g, wind, drag, 1), 2e-2f), "velocity is the slope of position");
    Vec3 terminal = speedAfter(v, g, wind, drag, 60);
    check(near(terminal, wind + g * (1 / drag), 1e-3f), "a dragged particle reaches the wind plus its terminal fall");
}

void emitters() {
    Emitter e;
    e.seed = 7;
    e.count = 4000;
    e.lifetime = 3;
    e.lifetimeSpread = 0.4f;
    e.speed = 8;
    e.spread = 0.4f;
    Particle a = particle(e, 17, 12.3f), b = particle(e, 17, 12.3f);
    check(a.alive == b.alive && near(a.position, b.position, 0) && a.size == b.size, "a particle depends only on its slot and the time");
    float share = static_cast<float>(alive(e, 20)) / static_cast<float>(e.count);
    check(std::fabs(share - 0.8f) < 0.03f, "a steady emitter keeps its slots alive for their mean life: " + std::to_string(share));
    check(near(rate(e), 4000.0f / 3, 1e-3f), "the rate is the slots over the period");
    check(!particle(e, -1, 1).alive && !particle(e, 4000, 1).alive, "slots outside the emitter are never alive");
    std::set<std::uint32_t> places;
    for (int slot = 0; slot < 200; ++slot) {
        Particle p = particle(e, slot, 5);
        if (p.alive) places.insert(static_cast<std::uint32_t>(std::lround(p.position.x * 1000)));
    }
    check(places.size() > 100, "particles of one emitter spread apart");

    e.gravity = {};
    e.speedSpread = 0;
    bool cone = true, ages = true;
    for (int slot = 0; slot < 1000; ++slot) {
        Particle p = particle(e, slot, 4);
        if (!p.alive) continue;
        float c = dot(normalize(p.velocity), e.direction);
        cone = cone && c >= std::cos(e.spread) - 1e-4f;
        ages = ages && p.age >= 0 && p.age < 1;
    }
    check(cone, "velocities stay inside the emitter's cone");
    check(ages, "ages run from 0 to 1 over a particle's life");

    Emitter box;
    box.shape = Shape::Box;
    box.origin = {10, 5, -3};
    box.extent = {2, 1, 4};
    box.speed = 0;
    box.gravity = {};
    box.count = 500;
    bool kept = true;
    for (int slot = 0; slot < box.count; ++slot) {
        Particle p = particle(box, slot, 2);
        if (!p.alive) continue;
        Vec3 d = p.position - box.origin;
        kept = kept && std::fabs(d.x) <= 2 && std::fabs(d.y) <= 1 && std::fabs(d.z) <= 4;
    }
    check(kept, "a box emitter starts its particles inside the box");
    Emitter disc = box;
    disc.shape = Shape::Disc;
    disc.extent = {6, 0, 0};
    bool round = true;
    for (int slot = 0; slot < disc.count; ++slot) {
        Particle p = particle(disc, slot, 2);
        if (p.alive) round = round && length(Vec2{p.position.x - 10, p.position.z + 3}) <= 6 + 1e-3f && near(p.position.y, 5, 1e-4f);
    }
    check(round, "a disc emitter starts its particles on the disc");

    Emitter burst;
    burst.once = true;
    burst.start = 10;
    burst.startSpread = 0.2f;
    burst.lifetime = 2;
    burst.lifetimeSpread = 0;
    burst.count = 300;
    check(alive(burst, 9.9f) == 0, "a burst shows nothing before it starts");
    check(alive(burst, 10.3f) == 300, "every particle of a burst is alive once it has started");
    check(alive(burst, 12.3f) == 0, "a burst is over after its lifetime");

    Emitter fountain;
    fountain.seed = 3;
    fountain.count = 600;
    fountain.lifetime = 4;
    fountain.speed = 30;
    fountain.speedSpread = 0.4f;
    fountain.spread = 0.5f;
    fountain.drag = 0.3f;
    fountain.wind = {5, 0, 0};
    fountain.turbulence = 2;
    fountain.sizeStart = 1;
    fountain.sizeEnd = 3;
    Bounds3 reached = reach(fountain);
    bool contained = true;
    for (float t = 0; t < 12; t += 0.37f) {
        for (int slot = 0; slot < fountain.count; slot += 3) {
            Particle p = particle(fountain, slot, t);
            if (p.alive) contained = contained && inside(reached, p.position, 0.01f);
        }
    }
    check(contained, "every particle stays inside the emitter's reach");

    Emitter fade;
    fade.colourStart = {1, 0.5f, 0.2f, 1};
    fade.colourEnd = {0.2f, 0.2f, 0.2f, 0};
    fade.brightness = 4;
    fade.lifetimeSpread = 0;
    fade.fadeIn = 0;
    fade.count = 2000;
    float early = 0, late = 0;
    int earlyCount = 0, lateCount = 0;
    for (int slot = 0; slot < fade.count; ++slot) {
        Particle p = particle(fade, slot, 3);
        if (!p.alive) continue;
        if (p.age < 0.1f) early += p.colour.w, ++earlyCount;
        if (p.age > 0.9f) late += p.colour.w, ++lateCount;
        if (p.age < 0.05f) check(p.colour.x > 3.5f, "brightness scales the colour");
    }
    check(earlyCount > 0 && lateCount > 0 && early / static_cast<float>(earlyCount) > 0.9f && late / static_cast<float>(lateCount) < 0.1f,
          "colour and opacity move from start to end over a life");

    Emitter trail;
    trail.count = 400;
    trail.lifetime = 0.8f;
    trail.lifetimeSpread = 0;
    trail.start = 20;
    trail.stop = 22.5f;
    trail.speed = 1;
    trail.gravity = {};
    trail.originVelocity = {0, 60, 5};
    trail.originGravity = {0, -9.81f, 0};
    check(alive(trail, 19.9f) == 0, "a windowed emitter shows nothing before its window");
    check(alive(trail, 21.5f) > 0, "a windowed emitter emits inside its window");
    check(alive(trail, 23.4f) == 0, "a windowed emitter stops after its window and its particles' life");
    bool follows = true, inReach = true;
    Bounds3 trailReach = reach(trail);
    for (int slot = 0; slot < trail.count; ++slot) {
        Particle p = particle(trail, slot, 22);
        if (!p.alive) continue;
        float bornAt = 22 - p.age * trail.lifetime;
        float since = bornAt - trail.start;
        Vec3 path = trail.originVelocity * since + trail.originGravity * (0.5f * since * since);
        follows = follows && length(p.position - path) < 1.0f;
        inReach = inReach && inside(trailReach, p.position, 0.01f);
    }
    check(follows, "a moving emitter leaves its particles along its path");
    check(inReach, "a moving emitter's particles stay inside its reach");
    Emitter ring;
    ring.once = true;
    ring.start = 1;
    ring.count = 300;
    ring.gravity = {};
    ring.spread = kPi / 2;
    ring.rim = true;
    ring.speedSpread = 0;
    bool flat = true;
    for (int slot = 0; slot < ring.count; ++slot) {
        Particle p = particle(ring, slot, 1.5f);
        if (p.alive) flat = flat && std::fabs(p.velocity.y) < 1e-3f;
    }
    check(flat, "a rim emitter throws its particles along the rim of its cone, here a flat ring");

    Emitter snow;
    snow.shape = Shape::Box;
    snow.extent = {100, 50, 100};
    snow.speed = 0.3f;
    snow.gravity = {0, -1, 0};
    snow.drag = 1;
    snow.wind = {2, 0, 0.5f};
    snow.lifetime = 30;
    snow.count = 3000;
    snow.wrap = {200, 100, 200};
    snow.centre = {1000, 50, -700};
    bool around = true;
    for (int slot = 0; slot < snow.count; slot += 7) {
        Particle p = particle(snow, slot, 11);
        if (!p.alive) continue;
        Vec3 d = p.position - snow.centre;
        around = around && std::fabs(d.x) <= 100 && std::fabs(d.y) <= 50 && std::fabs(d.z) <= 100;
    }
    check(around, "a wrapped emitter keeps its particles in a box around its centre");
    Emitter moved = snow;
    moved.centre = {1000 + 200, 50, -700};
    Particle same = particle(snow, 40, 11), shifted = particle(moved, 40, 11);
    check(same.alive && near(shifted.position, same.position + Vec3{200, 0, 0}, 1e-2f),
          "moving the centre of a wrapped emitter shows another copy of the same field");
    check(inside(reach(snow), snow.centre + Vec3{99, 49, -99}, 0), "a wrapped emitter reaches its whole box");

    float packed[kEmitterFloats];
    pack(fountain, packed);
    check(packed[7] == 600 && packed[28] == 4 && packed[44] == 3 && packed[48] == 0 && packed[59] >= 1e9f && near(packed[11], std::cos(0.5f)), "an emitter packs into its GPU constants");
}

void volumes() {
    float low = 1, high = -1, sum = 0, jump = 0;
    for (int i = 0; i < 20000; ++i) {
        Vec3 p{static_cast<float>(i) * 0.0731f - 300, static_cast<float>(i % 113) * 0.217f, static_cast<float>(i % 37) * 0.41f};
        float n = noise3(p);
        low = std::min(low, n);
        high = std::max(high, n);
        sum += n;
        jump = std::max(jump, std::fabs(noise3(p + Vec3{0.001f, 0, 0}) - n));
    }
    check(low >= -1 && high <= 1 && low < -0.8f && high > 0.8f, "3D noise fills [-1, 1]");
    check(std::fabs(sum / 20000) < 0.05f, "3D noise averages near zero");
    check(jump < 0.01f, "3D noise is continuous");
    check(noise3({1.3f, 2.7f, -4.1f}) == noise3({1.3f, 2.7f, -4.1f}), "3D noise is repeatable");
    float f = fbm3({3.3f, 1.1f, 0.2f}, 5);
    check(f >= -1 && f <= 1, "fractal 3D noise stays in range");

    Volume plume;
    plume.base = {100, 50, -200};
    plume.radius = 80;
    plume.height = 1200;
    plume.topRadius = 400;
    plume.density = 0.01f;
    check(radiusAt(plume, 0) < radiusAt(plume, 600) && radiusAt(plume, 600) < radiusAt(plume, 1000), "a plume widens as it rises");
    check(radiusAt(plume, 1200) < 1e-3f, "a plume closes at its top");
    Volume ball = plume;
    ball.form = Form::Ellipsoid;
    check(radiusAt(ball, 0) < 1e-3f && near(radiusAt(ball, 600), 80, 1e-3f), "an ellipsoid is widest at its middle");
    Volume tower = plume;
    tower.form = Form::Tower;
    tower.anvil = 1;
    check(radiusAt(tower, 1100) > radiusAt(tower, 500) * 2, "a tower spreads into an anvil at its top");

    check(coverage(plume, {100, 30, -200}) == 0 && coverage(plume, {100, 1300, -200}) == 0, "nothing lies below or above a volume");
    check(coverage(plume, {100, 600, -200}) > 0.99f, "a volume is full at its axis");
    check(coverage(plume, {100 + 1000, 600, -200}) == 0, "a volume is empty far from its axis");
    bool bounded = true, ranged = true;
    Bounds3 box = bounds(plume);
    for (int i = 0; i < 4000; ++i) {
        Vec3 p{100 + static_cast<float>(i % 41) * 25 - 500, 50 + static_cast<float>(i % 53) * 25, -200 + static_cast<float>(i % 47) * 25 - 575};
        float d = density(plume, p, 3);
        ranged = ranged && d >= 0 && d <= plume.density;
        if (d > 0) bounded = bounded && inside(box, p, 1e-3f);
    }
    check(ranged, "density stays between zero and the volume's density");
    check(bounded, "density lies inside the volume's bounds");
    float changed = 0;
    for (int i = 0; i < 50; ++i) {
        Vec3 p{100 + static_cast<float>(i) * 6, 600, -200};
        changed += std::fabs(density(plume, p, 1) - density(plume, p, 9));
    }
    check(changed > plume.density, "a volume billows over time");

    Volume bent = plume;
    bent.lean = {0.5f, 0, 0};
    check(coverage(bent, {100 + 300, 650, -200}) > 0.99f && coverage(bent, {100, 1100, -200}) < coverage(bent, {100 + 525, 1100, -200}),
          "a leaning volume bends downwind as it rises");
    Bounds3 bentBox = bounds(bent);
    check(bentBox.upper.x >= 100 + 0.5f * 1200 && bentBox.lower.x <= 100 - 300, "a leaning volume's bounds follow its lean");

    Ray through{{100, 600, -2000}, {0, 0, 1}};
    float near0 = 0, far0 = 0;
    check(enter(plume, through, near0, far0) && near0 > 0 && far0 > near0, "a ray through a volume enters and leaves its bounds");
    Ray away{{100, 600, -2000}, {0, 0, -1}};
    check(!enter(plume, away, near0, far0), "a ray away from a volume misses it");
    float t = transmittance(plume, through, 1e9f, 2, 96);
    check(t < 0.5f && t > 0, "light through the core of a volume is dimmed: " + std::to_string(t));
    Volume thick = plume;
    thick.density = 0.03f;
    check(transmittance(thick, through, 1e9f, 2, 96) < t, "a denser volume passes less light");
    check(transmittance(plume, through, near0 + 1, 2, 96) > 0.99f, "a ray that ends at the volume's edge is barely dimmed");
    check(transmittance(plume, away, 1e9f, 2, 96) == 1, "a ray that misses keeps all its light");

    float packed[kVolumeFloats];
    pack(plume, packed);
    check(packed[5] == 1200 && packed[9] == plume.density && packed[39] > 300 && packed[39] < 400, "a volume packs into its GPU constants");
}

void lightning() {
    BoltRecipe recipe;
    recipe.seed = 4;
    recipe.start = {0, 2000, 0};
    recipe.end = {300, 0, 100};
    Bolt a = bolt(recipe), b = bolt(recipe);
    check(a.segments.size() == b.segments.size() && near(a.segments[5].b, b.segments[5].b, 0), "a bolt depends only on its recipe");
    recipe.seed = 5;
    Bolt c = bolt(recipe);
    check(!near(a.segments[5].b, c.segments[5].b, 1e-3f), "another seed draws another bolt");
    std::vector<Segment> trunk;
    for (const Segment &s : a.segments)
        if (s.level == 0) trunk.push_back(s);
    check(trunk.size() == 128, "the trunk is subdivided seven times");
    check(near(trunk.front().a, recipe.start, 1e-4f) && near(trunk.back().b, recipe.end, 1e-4f), "the trunk runs from start to end");
    bool joined = true;
    for (std::size_t i = 1; i < trunk.size(); ++i) joined = joined && near(trunk[i].a, trunk[i - 1].b, 1e-4f);
    check(joined, "the trunk is one connected channel");
    float straight = length(recipe.end - recipe.start);
    check(a.length > straight * 1.05f && a.length < straight * 3, "the trunk zigzags: " + std::to_string(a.length / straight));
    check(a.segments.size() > trunk.size(), "a bolt has branches");
    BoltRecipe plain = recipe;
    plain.branching = 0;
    check(bolt(plain).segments.size() == 128, "with no branching there are no branches");
    render::MeshData mesh = boltMesh(a, {1, 1, 1});
    check(mesh.vertexCount() == a.segments.size() * 8 && mesh.triangleCount() == a.segments.size() * 4, "each segment becomes two crossed ribbons");

    check(flicker(0, 9) > 1 && flicker(1.4f, 9) < 0.05f, "a flash is bright at once and gone after a second");
    check(flicker(-0.1f, 9) == 0, "there is no flash before the strike");
    std::set<int> seen;
    float brightest = 0;
    for (float time = 0; time < 120; time += 0.01f) {
        Strike s = strike(11, time, 6, 0.6f);
        if (s.index >= 0) seen.insert(s.index);
        brightest = std::max(brightest, s.brightness);
        if (s.index >= 0) check(s.since >= 0 && s.since <= 1.5f, "a strike is reported only while it flashes");
    }
    check(seen.size() >= 18 && seen.size() <= 21, "strikes come at their interval: " + std::to_string(seen.size()));
    check(brightest > 1 && brightest <= 1.5f, "strikes flash brightly, within their limit");
    check(strike(11, 37.2f, 6, 0.6f).brightness == strike(11, 37.2f, 6, 0.6f).brightness, "a strike depends only on the time");
}

void flows() {
    procedural::Heightfield cone(129, 129, 10, {-640, -640});
    for (int row = 0; row < cone.rows; ++row)
        for (int column = 0; column < cone.columns; ++column) {
            Vec3 p = cone.position(column, row);
            float r = std::sqrt(p.x * p.x + p.z * p.z);
            cone.set(column, row, 400 - r * 0.6f + 3 * std::sin(p.x * 0.05f) * std::cos(p.z * 0.04f));
        }
    FlowRecipe recipe;
    recipe.start = {20, 10};
    recipe.step = 5;
    recipe.stopBelow = 120;
    auto path = downhill(cone, recipe);
    check(path.size() > 20, "a flow runs down the slope");
    float startRadius = length(Vec2{path.front().x, path.front().z}), endRadius = length(Vec2{path.back().x, path.back().z});
    check(endRadius > startRadius + 300, "a flow runs away from the summit");
    check(path.back().y < 125 && path.back().y > 100, "a flow stops where it reaches its stopping height: " + std::to_string(path.back().y));
    bool falling = true;
    for (std::size_t i = 4; i < path.size(); ++i) falling = falling && path[i].y < path[i - 4].y;
    check(falling, "a flow keeps going down");
    check(downhill(cone, recipe).size() == path.size(), "a flow depends only on its recipe");
    RibbonRecipe look;
    look.across = 4;
    look.lift = 0.5f;
    look.bulge = 1;
    render::MeshData mesh = ribbon(cone, path, look);
    check(mesh.vertexCount() == path.size() * 5 && mesh.triangleCount() == (path.size() - 1) * 8, "a ribbon has a row of vertices for each point");
    bool above = true, along = true;
    for (std::size_t i = 0; i < mesh.vertexCount(); ++i) {
        render::Vertex v = mesh.vertex(i);
        above = above && v.position.y >= cone.sample({v.position.x, v.position.z}) + 0.49f;
        if (i >= 5) along = along && v.depth >= mesh.vertex(i - 5).depth;
    }
    check(above, "a ribbon lies on the ground");
    check(along, "a ribbon's vertices carry their distance along the flow");
    check(near(mesh.vertex(mesh.vertexCount() - 1).depth, pathLength(path), 1e-2f), "the last row is at the flow's length");
}

}

void auroras() {
    Aurora a;
    a.centre = {500, -300};
    check(curtainAcross(a, 1, 2000, 10) == curtainAcross(a, 1, 2000, 10), "a curtain depends only on its place and the time");
    check(std::fabs(curtainAcross(a, 1, 2000, 10) - curtainAcross(a, 1, 2000, 40)) > 10, "curtains ripple over time");
    check(std::fabs(curtainAcross(a, 0, 2000, 10) - curtainAcross(a, 2, 2000, 10)) > 1000, "curtains hang apart");
    Vec2 along{std::cos(a.heading), std::sin(a.heading)}, across{-std::sin(a.heading), std::cos(a.heading)};
    const auto placeAt = [&](float side, float height) {
        float lowest = 1e30f;
        Vec2 best;
        for (int k = -4000; k <= 4000; ++k) {
            Vec2 at = a.centre + along * 30000 + across * (static_cast<float>(k) * 60);
            float d = std::fabs(sheetDistance(a, 1, {at.x, height, at.y}, 12) - side);
            if (d < lowest) {
                lowest = d;
                best = at;
            }
        }
        return best;
    };
    float lowH = a.bottom + (a.top - a.bottom) * 0.08f, highH = a.bottom + (a.top - a.bottom) * 0.75f;
    Vec2 xz = placeAt(0, lowH), upper = placeAt(0, highH);
    Vec3 onLow{xz.x, lowH, xz.y}, onHigh{upper.x, highH, upper.y};
    check(length(upper - xz) > 1000, "a curtain leans as it rises");
    check(sheetDistance(a, 1, onLow, 12) < 200, "a point placed on a curtain lies on its sheet");
    Vec3 low = emission(a, onLow, 12), high = emission(a, onHigh, 12);
    check(low.y > low.x && low.y > low.z && low.y > 0.01f, "the foot of a curtain glows green");
    check(high.x / std::max(high.y, 1e-6f) > low.x / std::max(low.y, 1e-6f), "a curtain turns red toward its top");
    check(emission(a, {xz.x, a.bottom - 10, xz.y}, 12) == Vec3{} && emission(a, {xz.x, a.top + 10, xz.y}, 12) == Vec3{}, "nothing glows outside the curtain's band");
    float brightest = 0, dimmest = 1e30f;
    for (int k = -400; k <= 400; ++k) {
        Vec2 at = xz + across * (static_cast<float>(k) * 500);
        bool clear = true, close = false;
        for (int i = 0; i < a.curtains; ++i) {
            float d = sheetDistance(a, i, {at.x, lowH, at.y}, 12);
            clear = clear && d > a.width * 5;
            close = close || d < a.width * 0.5f;
        }
        float light = emission(a, {at.x, lowH, at.y}, 12).y;
        if (close) brightest = std::max(brightest, light);
        if (clear) dimmest = std::min(dimmest, light);
    }
    check(dimmest < brightest * 0.05f, "the glow gathers in the sheets, with dark sky between them");
    Vec3 watcher{xz.x + across.x * 60000, 10, xz.y + across.y * 60000};
    Ray up{watcher, normalize(onLow - watcher)};
    Vec3 sky = radiance(a, up, 12);
    check(sky.y > 0, "looking up into the aurora sees it");
    check(radiance(a, {{0, 10, 0}, {0, -1, 0}}, 12) == Vec3{}, "looking down sees no aurora");
    check(!near(radiance(a, up, 12), radiance(a, up, 30), 1e-5f), "the aurora changes over time");
    float packed[kAuroraFloats];
    pack(a, packed);
    check(packed[3] == 3 && packed[4] == a.bottom && near(packed[21], a.low.y) && packed[32] == a.haze, "an aurora packs into its GPU constants");
}

void plants() {
    PineRecipe recipe;
    recipe.seed = 3;
    render::MeshData tree = pine(recipe);
    check(tree.triangleCount() > 150 && tree.triangleCount() < 600, "a pine is a few hundred triangles: " + std::to_string(tree.triangleCount()));
    check(tree.bounds.upper.y <= recipe.height * 1.08f && tree.bounds.upper.y > recipe.height * 0.85f, "a pine reaches its height");
    check(tree.bounds.upper.x <= recipe.radius * 1.3f && tree.bounds.upper.x > recipe.radius * 0.6f, "a pine spreads to its radius");
    check(tree.bounds.lower.y >= -1e-3f, "a pine stands on the ground");
    render::MeshData same = pine(recipe);
    check(same.vertices == tree.vertices, "a pine depends only on its recipe");
    recipe.seed = 4;
    check(pine(recipe).vertices != tree.vertices, "another seed grows another pine");
    PineRecipe bare = recipe;
    bare.snow = 0;
    render::MeshData green = pine(bare);
    float whitest = 0;
    for (std::size_t i = 0; i < green.vertexCount(); ++i) whitest = std::max(whitest, green.vertex(i).albedo.x);
    float snowy = 0;
    for (std::size_t i = 0; i < tree.vertexCount(); ++i) snowy = std::max(snowy, tree.vertex(i).albedo.x);
    check(whitest < 0.15f && snowy > 0.5f, "snow whitens the branches");
    for (TreeKind kind : {TreeKind::Spruce, TreeKind::Fir, TreeKind::ScotsPine, TreeKind::Birch, TreeKind::Beech, TreeKind::Larch, TreeKind::Shrub, TreeKind::Snag}) {
        const std::string name = "tree kind " + std::to_string(static_cast<int>(kind));
        TreeRecipe recipe = treeRecipe(kind, 1);
        const render::MeshData close = effects::tree(recipe), again = effects::tree(recipe), other = effects::tree(treeRecipe(kind, 2));
        check(close.vertices == again.vertices, name + " depends only on its recipe");
        check(close.vertices != other.vertices, name + " grows differently from another seed");
        check(close.bounds.upper.y > recipe.height * 0.75f && close.bounds.upper.y < recipe.height * 1.35f, name + " reaches its height: " + std::to_string(close.bounds.upper.y / recipe.height));
        check(close.bounds.upper.x < recipe.spread * 2.2f + 1, name + " keeps to its spread");
        recipe.detail = 0.4f;
        const std::size_t middle = effects::tree(recipe).triangleCount();
        recipe.detail = 0.1f;
        const std::size_t distant = effects::tree(recipe).triangleCount();
        check(close.triangleCount() > middle && middle > distant && distant < 400, name + " grows simpler with distance");
        bool sound = true;
        for (std::size_t i = 0; i < close.vertexCount(); ++i) sound = sound && std::fabs(length(close.vertex(i).normal) - 1) < 1e-3f && std::isfinite(close.vertex(i).position.x);
        check(sound, name + " has sound vertices");
    }
    check(treeRecipe(TreeKind::Birch, 1, true).leaves.x > treeRecipe(TreeKind::Birch, 1).leaves.x * 2, "a birch turns gold in autumn");
}

void inscriptions() {
    check(romanised("Open Numen \xC2\xA9") == "OPEN NVMEN @", "a Roman spells with V for U, in capitals");
    check(romanised("juwel") == "IVVVEL", "J becomes I and W becomes VV");
    InscriptionRecipe recipe;
    recipe.height = 100;
    int drawn = 0;
    bool inside = true, lit = true;
    for (char c = 'A'; c <= 'Z'; ++c) {
        const std::string text(1, c);
        const std::vector<Facet> facets = inscribe(text, recipe);
        const float width = inscribedWidth(text, recipe);
        drawn += !facets.empty();
        for (const Facet &f : facets) {
            lit &= f.light > 0 && f.light <= 1.001f;
            for (Vec2 p : f.outline) inside &= p.x > -12 && p.x < width + (c == 'Q' ? 40 : 12) && p.y > (c == 'Q' ? -30 : -8) && p.y < 108;
        }
    }
    check(drawn == 26, "every letter has a shape");
    check(inside, "letters stay on their line");
    check(lit, "every face of a cut has light between none and full");
    const float one = inscribedWidth("NVMEN", recipe);
    recipe.height = 200;
    check(near(inscribedWidth("NVMEN", recipe), one * 2, 0.01f), "an inscription scales with its height");
    check(inscribe(" ", recipe).empty() && inscribedWidth("", recipe) == 0, "a space cuts nothing");
}

void galaxies() {
    Galaxy g;
    g.seed = 8;
    Star a = star(g, 1234, 50), b = star(g, 1234, 50);
    check(near(a.position, b.position, 0), "a star depends only on its number and the time");
    check(!near(star(g, 1234, 50).position, star(g, 1234, 450).position, 1e-2f), "stars move along their orbits");
    float inner = 0, outer = 0;
    int bulge = 0, beyond = 0;
    float highest = 0;
    for (std::uint32_t id = 0; id < 20000; ++id) {
        Star s = star(g, id, 10);
        float r = std::sqrt(s.position.x * s.position.x + s.position.z * s.position.z);
        if (r < g.diskScale) ++inner;
        else ++outer;
        if (r < g.coreRadius) ++bulge;
        if (r > g.radius * 1.2f) ++beyond;
        if (r > g.coreRadius * 2.5f) highest = std::max(highest, std::fabs(s.position.y));
    }
    check(inner > outer, "stars crowd toward the centre");
    check(beyond == 0, "no star leaves the galaxy's edge");
    check(highest < g.thickness * 4, "the disk is thin: " + std::to_string(highest));
    check(bulge > 2000, "a bulge gathers at the core");
    float r = 6000;
    float on = armDensity(g, {r * std::cos(orbitAngle(g, r)), 0, r * std::sin(orbitAngle(g, r))});
    float off = armDensity(g, {r * std::cos(orbitAngle(g, r) + kPi / 2), 0, r * std::sin(orbitAngle(g, r) + kPi / 2)});
    check(on > off * 5, "two arms wind out from the core");
    check(angularSpeed(g, 2000) > angularSpeed(g, 8000), "inner stars orbit faster");
    float laneOn = dust(g, {r * std::cos(orbitAngle(g, r) - g.lag), 0, r * std::sin(orbitAngle(g, r) - g.lag)});
    float laneAbove = dust(g, {r * std::cos(orbitAngle(g, r) - g.lag), 600, r * std::sin(orbitAngle(g, r) - g.lag)});
    check(laneOn > 0 && laneAbove < laneOn * 0.1f, "dust lies in thin lanes in the plane");
    float packed[kGalaxyFloats];
    pack(g, packed);
    check(packed[1] == 1000000 && packed[2] == g.radius, "a galaxy packs into its GPU constants");
}

void meadows() {
    Meadow m;
    m.seed = 6;
    float low = 1e9f, high = -1e9f;
    for (int i = 0; i < 400; ++i) {
        float h = meadowHeight(m, {static_cast<float>(i) * 13.1f, static_cast<float>(i % 17) * 29.3f});
        low = std::min(low, h);
        high = std::max(high, h);
    }
    check(high - low > m.amplitude * 0.5f && high - low < m.amplitude * 5, "the plain rolls gently: " + std::to_string(high - low));
    check(std::fabs(meadowHeight(m, {10, 10}) - meadowHeight(m, {10.05f, 10})) < 0.05f, "the plain is smooth");
    check(meadowNormal(m, {30, -20}).y > 0.8f, "the plain is mostly level");
    Blade a = blade(m, 120, -40, 5), b = blade(m, 120, -40, 5);
    check(near(a.root, b.root, 0) && a.height == b.height, "a blade depends only on its cell and the time");
    check(a.root.x >= 120 * m.spacing && a.root.x < 121 * m.spacing && a.root.z >= -40 * m.spacing && a.root.z < -39 * m.spacing, "a blade grows inside its cell");
    check(near(a.root.y, meadowHeight(m, {a.root.x, a.root.z}), 1e-4f), "a blade stands on the ground");
    check(a.height > m.bladeHeight * 0.5f && a.height < m.bladeHeight * 1.5f, "blades vary around their height");
    float downwind = 0;
    for (int i = 0; i < 400; ++i) {
        Blade s = blade(m, i, i * 3, 9);
        downwind += s.bend.x * m.wind.x + s.bend.z * m.wind.y;
    }
    check(downwind > 0, "blades bend with the wind");
    check(!near(blade(m, 7, 7, 1).bend, blade(m, 7, 7, 3).bend, 1e-4f), "gusts move the blades over time");
    check(gustAt(m, {0, 0}, 0) != gustAt(m, {0, 0}, 4), "gusts sweep across the plain");
    render::MeshData ground = meadowGround(m, {0, 0}, 200, 50, {0.1f, 0.1f, 0.05f});
    check(ground.vertexCount() == 51 * 51 && ground.triangleCount() == 50 * 50 * 2, "the ground is a grid on the plain");
    float packed[kMeadowFloats];
    pack(m, packed);
    check(packed[0] == 6 && packed[5] == m.spacing, "a meadow packs into its GPU constants");
}

void collisions() {
    Body lone;
    check(enclosedMass(lone, 1e9f) > lone.mass + lone.haloMass * 0.99f && enclosedMass(lone, 100) < enclosedMass(lone, 5000), "mass gathers outward to the whole galaxy and its halo");
    Encounter e;
    e.duration = 150;
    e.friction = 0.05f;
    e.first.position = {-26000, 0, -12000};
    e.first.velocity = {380, 0, 0};
    e.second.position = {26000, 2000, 12000};
    e.second.velocity = {-380, 0, 0};
    e.second.spin = normalize(Vec3{0.8f, 0.6f, -0.3f});
    Orbit orbit = trace(e);
    check(orbit.samples.size() >= 9000, "the cores' orbit is traced for the whole run");
    check(near(orbit.at(0).first, e.first.position, 1e-2f), "the orbit starts where the galaxies start");
    float closest = 1e9f, widest = 0, closestAt = 0;
    for (float t = 0; t < 70; t += 0.5f) {
        float d = separation(orbit, t);
        if (d < closest) closest = d, closestAt = t;
    }
    for (float t = closestAt; t < closestAt + 40; t += 0.5f) widest = std::max(widest, separation(orbit, t));
    check(closest > 5000 && closest < 16000, "the galaxies pass close at first: " + std::to_string(closest));
    check(widest > closest * 1.4f, "they swing apart after the first passage: " + std::to_string(widest));
    check(separation(orbit, 149) < 3000, "the cores spiral in and merge: " + std::to_string(separation(orbit, 149)));
    Vec3 momentum = orbit.at(100).firstVelocity * enclosedMass(e.first, 1e9f) + orbit.at(100).secondVelocity * enclosedMass(e.second, 1e9f);
    check(length(momentum) < 1e-2f * 380 * enclosedMass(e.first, 1e9f), "the pair keeps its total momentum");
    Cores c = orbit.at(0);
    Vec3 inward = acceleration(e, c, e.first.position + Vec3{6000, 0, 0});
    check(inward.x < 0, "gravity pulls toward the nearer core");
    StarState s = initial(e, 77), again = initial(e, 77);
    check(near(s.position, again.position, 0), "a star starts from its number alone");
    int gas = 0, second = 0;
    float flatness = 0;
    for (std::uint32_t id = 0; id < 4000; ++id) {
        StarState t = initial(e, id);
        gas += t.gas ? 1 : 0;
        second += t.galaxy;
        if (t.galaxy == 0) flatness = std::max(flatness, std::fabs(t.position.y - e.first.position.y));
    }
    check(std::abs(gas - 1000) < 120 && std::abs(second - 2000) < 150, "stars split between the galaxies, a share of them gas");
    check(flatness <= e.first.thickness + 1e-3f, "each galaxy starts as a thin disk");
    Encounter calm = e;
    calm.second.position = {1e7f, 0, 0};
    calm.second.velocity = {};
    calm.first.velocity = {};
    calm.friction = 0;
    calm.duration = 20;
    Orbit still = trace(calm);
    StarState circling = initial(calm, 5);
    while (circling.galaxy != 0) circling = initial(calm, static_cast<std::uint32_t>(circling.position.x) % 997 + 11);
    float r0 = length(circling.position - calm.first.position);
    advance(calm, still, circling, 0, 600);
    float r1 = length(circling.position - calm.first.position);
    check(std::fabs(r1 - r0) < r0 * 0.03f, "a lone disk's stars keep circling at their radius: " + std::to_string(r0) + " then " + std::to_string(r1));
    StarState gasStar;
    gasStar.gas = true;
    gasStar.galaxy = 0;
    Cores close{{0, 0, 0}, {6000, 0, 0}, {}, {}};
    gasStar.position = {6000, 0, 0};
    check(burst(e, close, gasStar) > 0.8f, "gas inside the other galaxy during a passage bursts into new stars");
    Cores far{{0, 0, 0}, {60000, 0, 0}, {}, {}};
    check(burst(e, far, gasStar) < 0.05f, "there is no burst while the galaxies are apart");
    check(stepsBetween(e, 0, 1) == 60 && stepsBetween(e, 2.5f, 3) == 30, "steps fall on a fixed grid of the encounter's step");
    StepBlock block = stepBlock(e, orbit, 600, 100000, 0.5f, 12);
    check(block.first == 600 && block.last > 600 && block.last - 600 == stepsPerBlock(e, 0.5f), "a step block covers as many steps as its samples allow");
    check(static_cast<int>(block.rows.size()) == kEncounterRows * 4 && block.rows[17] <= kEncounterSamples, "a step block fits its GPU block");
    float worst = 0;
    for (int k = block.first; k <= block.last; k += 7) {
        float t = static_cast<float>(k) * e.step;
        worst = std::max(worst, length(corePosition(block, 0, t) - orbit.at(t).first));
        worst = std::max(worst, length(corePosition(block, 1, t) - orbit.at(t).second));
    }
    check(worst < 25, "cores between the block's samples follow the traced orbit: " + std::to_string(worst));
    StepBlock a = stepBlock(e, orbit, 0, 90, 0.5f, 1), b = stepBlock(e, orbit, 60, 150, 0.5f, 1);
    check(near(corePosition(a, 0, 1.2f), corePosition(b, 0, 1.2f), 1e-3f), "blocks that share a time give the same cores, whatever their range");

    float packed[kEncounterFloats];
    pack(e, c, 3, packed);
    check(packed[0] == c.first.x && packed[20] == e.gravity && packed[23] == 3 && packed[32] == e.first.position.x && packed[52] == e.second.spin.x, "an encounter packs into its GPU constants");
}

int main() {
    collisions();
    meadows();
    galaxies();
    inscriptions();
    plants();
    auroras();
    motion();
    emitters();
    volumes();
    lightning();
    flows();
    return numen::testing::finish("effects");
}
