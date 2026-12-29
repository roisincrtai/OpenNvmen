#include "../check.hpp"
#include "noise.hpp"
#include "terrain.hpp"
#include "waves.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

using namespace nvmen;
using namespace nvmen::procedural;
using nvmen::testing::check;

namespace {

void hashing() {
    check(hash(1u) == hash(1u), "a hash is repeatable");
    check(hash(1u) != hash(2u), "nearby values hash apart");
    check(hash(3, 4, 7u) != hash(4, 3, 7u), "a lattice hash tells x from y");
    check(hash(3, 4, 7u) != hash(3, 4, 8u), "a lattice hash depends on the seed");
    float low = 1, high = 0;
    for (std::uint32_t i = 0; i < 10000; ++i) {
        float u = unit(hash(i));
        low = std::min(low, u);
        high = std::max(high, u);
    }
    check(low >= 0 && high < 1 && low < 0.01f && high > 0.99f, "unit values fill [0, 1)");
}

void noise() {
    Noise a(5), b(5), c(6);
    bool same = true, differ = false, inRange = true;
    float low = 10, high = -10, valueLow = 10, valueHigh = -10;
    for (int i = 0; i < 4000; ++i) {
        Vec2 p{static_cast<float>(i) * 0.137f - 200, static_cast<float>(i % 97) * 0.311f - 15};
        float n = a.gradient(p).value;
        same = same && n == b.gradient(p).value;
        differ = differ || std::fabs(n - c.gradient(p).value) > 1e-3f;
        low = std::min(low, n);
        high = std::max(high, n);
        float v = a.value(p);
        valueLow = std::min(valueLow, v);
        valueHigh = std::max(valueHigh, v);
        inRange = inRange && std::fabs(n) <= 1.0001f && std::fabs(v) <= 1.0001f;
    }
    check(same, "the same seed gives the same noise");
    check(differ, "another seed gives other noise");
    check(inRange, "gradient and value noise stay within [-1, 1]");
    check(low < -0.5f && high > 0.5f, "gradient noise uses its range");
    check(valueLow < -0.6f && valueHigh > 0.6f, "value noise uses its range");
    check(a.gradient({3, 7}).value == 0 && a.gradient({-12, 40}).value == 0, "gradient noise is zero on the lattice");
    float jump = 0;
    for (int i = 0; i < 1000; ++i) {
        Vec2 p{static_cast<float>(i) * 0.0173f, 1.3f};
        jump = std::max(jump, std::fabs(a.gradient(p + Vec2{0.001f, 0}).value - a.gradient(p).value));
    }
    check(jump < 0.01f, "gradient noise is continuous");
    float worst = 0;
    for (int i = 0; i < 200; ++i) {
        Vec2 p{static_cast<float>(i) * 0.731f - 50, static_cast<float>(i) * 0.193f + 3};
        NoiseSample s = a.gradient(p);
        float h = 1e-3f;
        float dx = (a.gradient(p + Vec2{h, 0}).value - a.gradient(p - Vec2{h, 0}).value) / (2 * h);
        float dy = (a.gradient(p + Vec2{0, h}).value - a.gradient(p - Vec2{0, h}).value) / (2 * h);
        worst = std::max(worst, std::max(std::fabs(dx - s.derivative.x), std::fabs(dy - s.derivative.y)));
    }
    check(worst < 0.02f, "the analytic derivative matches finite differences: " + std::to_string(worst));
}

void fractals() {
    Noise n(9);
    Fractal f{7, 0.01f, 2, 0.5f};
    float fLow = 10, fHigh = -10, rLow = 10, rHigh = -10, eLow = 10, eHigh = -10;
    for (int i = 0; i < 5000; ++i) {
        Vec2 p{static_cast<float>(i % 71) * 13.7f, static_cast<float>(i / 71) * 11.3f};
        float a = n.fbm(p, f), r = n.ridged(p, f), e = n.eroded(p, f);
        fLow = std::min(fLow, a);
        fHigh = std::max(fHigh, a);
        rLow = std::min(rLow, r);
        rHigh = std::max(rHigh, r);
        eLow = std::min(eLow, e);
        eHigh = std::max(eHigh, e);
    }
    check(fLow >= -1 && fHigh <= 1 && fHigh - fLow > 0.6f, "fbm stays within [-1, 1] and varies");
    check(rLow >= 0 && rHigh <= 1 && rHigh > 0.5f, "ridged noise stays within [0, 1] and reaches its ridges");
    check(eLow >= -1 && eHigh <= 1 && eHigh - eLow > 0.4f, "eroded noise stays within [-1, 1] and varies");
    Fractal one{1, 0.01f, 2, 0.5f};
    Vec2 p{123, 456};
    check(near(n.fbm(p, one), n.gradient(p * 0.01f, 0).value), "one octave of fbm is gradient noise");
    Vec2 w = n.warp(p, f, 0);
    check(w == p, "a warp of strength zero leaves points in place");
    check(!(n.warp(p, f, 50) == p), "a warp moves points");
}

void terrain() {
    TerrainRecipe recipe;
    recipe.seed = 3;
    recipe.resolution = 65;
    recipe.size = 2000;
    Heightfield field = generate(recipe);
    check(field.columns == 65 && field.rows == 65 && field.heights.size() == 65u * 65u, "a heightfield has the asked resolution");
    check(near(field.spacing, 2000.0f / 64), "nodes are evenly spaced");
    check(near(field.size().x, 2000) && near(field.origin.x, -1000), "the field is centred on the recipe's centre");
    Heightfield again = generate(recipe);
    check(field.heights == again.heights, "the same recipe makes the same terrain");
    recipe.seed = 4;
    check(generate(recipe).heights != field.heights, "another seed makes other terrain");
    Bounds3 b = field.bounds();
    check(b.upper.y - b.lower.y > 100, "the terrain has relief: " + std::to_string(b.upper.y - b.lower.y));
    check(near(field.sample(Vec2{field.position(10, 20).x, field.position(10, 20).z}), field.at(10, 20), 1e-3f), "sampling at a node gives its height");
    Vec2 mid = Vec2{field.position(10, 20).x, field.position(10, 20).z} + Vec2{field.spacing * 0.5f, 0};
    check(near(field.sample(mid), (field.at(10, 20) + field.at(11, 20)) * 0.5f, 1e-3f), "sampling between nodes interpolates");
    check(field.at(-5, 1000) == field.at(0, 64), "reads outside the field clamp to its edge");
    bool unit = true, up = true;
    for (int r = 0; r < field.rows; r += 7)
        for (int c = 0; c < field.columns; c += 7) {
            Vec3 n = field.normal(c, r);
            unit = unit && near(length(n), 1, 1e-4f);
            up = up && n.y > 0;
        }
    check(unit && up, "normals are unit length and face up");
    Heightfield ramp(3, 3, 1, {0, 0});
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) ramp.set(c, r, static_cast<float>(c));
    check(near(ramp.normal(1, 1), normalize(Vec3{-1, 1, 0})), "a 45 degree slope has a 45 degree normal");

    TerrainRecipe lake = recipe;
    lake.basins.push_back({{0, 0}, 400, -30, 0.35f});
    Heightfield bowl = generate(lake);
    check(bowl.sample({0, 0}) < -20, "a basin sinks the terrain at its centre: " + std::to_string(bowl.sample({0, 0})));
    check(near(bowl.sample({900, 900}), generate(recipe).sample({900, 900}), 1e-2f), "a basin leaves far terrain alone");
}

void shadows() {
    Heightfield wall(64, 64, 1, {0, 0});
    for (int r = 0; r < 64; ++r)
        for (int c = 0; c < 64; ++c) wall.set(c, r, c >= 40 && c <= 44 ? 30.0f : 0.0f);
    Vec3 sun = normalize(Vec3{1, 0.5f, 0});
    check(sunVisibility(wall, Vec3{30, 0.5f, 32}, sun) < 0.05f, "a point behind a wall is in its shadow");
    check(sunVisibility(wall, Vec3{50, 0.5f, 32}, sun) > 0.95f, "a point beyond the wall is lit");
    check(sunVisibility(wall, Vec3{30, 0.5f, 32}, normalize(Vec3{-1, 0.5f, 0})) > 0.95f, "the same point is lit when the sun is on its side");
    check(sunVisibility(wall, Vec3{30, 0.5f, 32}, Vec3{1, -0.2f, 0}) == 0, "nothing is lit by a sun below the horizon");
    auto all = sunVisibility(wall, sun);
    check(all.size() == wall.heights.size(), "visibility is given for every node");
    bool same = true;
    for (int r = 0; r < wall.rows; r += 5)
        for (int c = 0; c < wall.columns; c += 3) same = same && all[static_cast<std::size_t>(r * wall.columns + c)] == sunVisibility(wall, wall.position(c, r) + Vec3{0, 0.5f, 0}, sun);
    check(same, "the visibility of the whole field is that of each of its points");
    Heightfield wide(701, 701, 2.5f, {0, 0});
    for (int r = 0; r < wide.rows; ++r)
        for (int c = 0; c < wide.columns; ++c) wide.set(c, r, 20 * std::sin(static_cast<float>(c) * 0.05f) * std::cos(static_cast<float>(r) * 0.04f));
    const auto from = std::chrono::steady_clock::now();
    sunVisibility(wide, sun);
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    check(took < 5, "half a million nodes are lit within seconds: " + std::to_string(took));
    auto open = occlusion(wall, 16);
    check(open[static_cast<std::size_t>(32 * 64 + 39)] < open[static_cast<std::size_t>(32 * 64 + 10)], "a foot of a wall is more occluded than open ground");
    check(open[static_cast<std::size_t>(32 * 64 + 42)] > 0.95f, "the top of a wall is open");
    Heightfield pit(65, 65, 1, {0, 0});
    for (int r = 0; r < 65; ++r)
        for (int c = 0; c < 65; ++c) pit.set(c, r, std::sqrt(static_cast<float>((c - 32) * (c - 32) + (r - 32) * (r - 32))));
    float floor = occlusion(pit, 16)[static_cast<std::size_t>(32 * 65 + 32)];
    check(std::fabs(floor - 0.5f) < 0.05f, "the floor of a pit with a 45 degree horizon all round sees half the sky light, as a cosine-weighted sky: " + std::to_string(floor));
}

void waves() {
    Wave w;
    w.wavelength = 20;
    check(near(w.number(), 2 * kPi / 20), "the wave number is two pi over the wavelength");
    check(near(w.angularFrequency(), std::sqrt(kGravity * w.number())), "deep water waves follow the dispersion relation");
    check(near(w.speed(), std::sqrt(kGravity * 20 / (2 * kPi)), 1e-4f), "the phase speed is the square root of g over k");
    check(near(w.period(), std::sqrt(2 * kPi * 20 / kGravity), 1e-4f), "the period follows from the wavelength");

    std::vector<Wave> one{w};
    one[0].amplitude = 0.5f;
    one[0].steepness = 0;
    WaveSample s = gerstner(one, {0, 0}, 0);
    check(near(s.displacement.y, 0) && near(s.displacement.x, 0), "a sine wave with phase zero starts at the mean level");
    WaveSample quarter = gerstner(one, {5, 0}, 0);
    check(near(quarter.displacement.y, 0.5f, 1e-4f), "a quarter wavelength on, the wave is at its crest");
    WaveSample later = gerstner(one, {5, 0}, w.period());
    check(near(later.displacement.y, quarter.displacement.y, 1e-3f), "a wave repeats after one period");
    WaveSample moved = gerstner(one, Vec2{5, 0} + Vec2{w.speed() * 1.3f, 0}, 1.3f);
    check(near(moved.displacement.y, quarter.displacement.y, 1e-3f), "a crest travels at the phase speed");

    Sea sea;
    sea.seed = 4;
    sea.windSpeed = 10;
    sea.count = 24;
    std::vector<Wave> set = windWaves(sea);
    check(set.size() == 24, "a sea has the asked number of waves");
    check(windWaves(sea).size() == set.size() && windWaves(sea)[5].phase == set[5].phase, "the same sea is made again from its seed");
    bool falling = true;
    for (std::size_t i = 1; i < set.size(); ++i) falling = falling && set[i].wavelength < set[i - 1].wavelength * 1.2f;
    check(falling, "waves are ordered from long to short");
    check(choppiness(set) <= sea.choppiness + 1e-4f, "crests never loop over: total choppiness is limited");
    float height = 0;
    for (const Wave &x : set) height += x.amplitude * x.amplitude;
    float hs = 4 * std::sqrt(height * 0.5f);
    check(hs > significantHeight(10) * 0.5f && hs < significantHeight(10) * 2, "the sea's wave height fits its wind: " + std::to_string(hs));
    check(near(peakWavelength(10), 2 * kPi * 100 / (0.877f * 0.877f * kGravity), 0.1f), "the peak wavelength of a full sea grows with the wind squared");
    check(peakWavelength(3.2f, 2000) < peakWavelength(3.2f) * 0.5f && peakWavelength(3.2f, 2000) > 1 && significantHeight(3.2f, 2000) < significantHeight(3.2f),
          "a lake's short fetch gives shorter and lower waves than the open sea");
    int left = 0, right = 0;
    for (std::size_t i = 0; i < 4; ++i) (set[i].direction.y * std::cos(sea.windAngle) - set[i].direction.x * std::sin(sea.windAngle) > 0 ? left : right)++;
    check(left == 2 && right == 2, "the longest waves come from both sides of the wind");

    float worst = 0, lowest = 10;
    for (int i = 0; i < 300; ++i) {
        Vec2 p{static_cast<float>(i) * 1.37f, static_cast<float>(i % 17) * 2.1f};
        float t = static_cast<float>(i) * 0.05f;
        WaveSample a = gerstner(set, p, t);
        float h = 0.01f;
        Vec3 px = Vec3{p.x + h, 0, p.y} + gerstner(set, p + Vec2{h, 0}, t).displacement;
        Vec3 mx = Vec3{p.x - h, 0, p.y} + gerstner(set, p - Vec2{h, 0}, t).displacement;
        Vec3 pz = Vec3{p.x, 0, p.y + h} + gerstner(set, p + Vec2{0, h}, t).displacement;
        Vec3 mz = Vec3{p.x, 0, p.y - h} + gerstner(set, p - Vec2{0, h}, t).displacement;
        Vec3 n = normalize(cross(pz - mz, px - mx));
        worst = std::max(worst, length(n - a.normal));
        lowest = std::min(lowest, a.jacobian);
        check(near(length(a.normal), 1, 1e-4f), "a wave normal is unit length");
    }
    check(worst < 0.03f, "the analytic normal matches the displaced surface: " + std::to_string(worst));
    check(lowest > 0, "the surface never folds over itself: lowest jacobian " + std::to_string(lowest));
    std::vector<Wave> steep = set;
    for (Wave &x : steep) x.steepness = 5;
    limitChoppiness(steep, 0.7f);
    check(near(choppiness(steep), 0.7f, 1e-4f), "limiting choppiness scales steepness down to the limit");
}

}

void solidNoise() {
    Noise a(9), b(9), c(10);
    bool same = true, differ = false, inRange = true;
    float low = 10, high = -10, valueLow = 10, valueHigh = -10;
    for (int i = 0; i < 4000; ++i) {
        Vec3 p{static_cast<float>(i) * 0.137f - 200, static_cast<float>(i % 97) * 0.311f - 15, static_cast<float>(i % 31) * 0.71f + 4};
        float n = a.solid(p);
        same = same && n == b.solid(p) && a.solidValue(p) == b.solidValue(p);
        differ = differ || std::fabs(n - c.solid(p)) > 1e-3f;
        low = std::min(low, n);
        high = std::max(high, n);
        float v = a.solidValue(p);
        valueLow = std::min(valueLow, v);
        valueHigh = std::max(valueHigh, v);
        inRange = inRange && std::fabs(n) <= 1 && std::fabs(v) <= 1.0001f;
    }
    check(same, "the same seed gives the same solid noise");
    check(differ, "another seed gives other solid noise");
    check(inRange, "solid gradient and value noise stay within [-1, 1]");
    check(low < -0.4f && high > 0.4f, "solid gradient noise uses its range");
    check(valueLow < -0.6f && valueHigh > 0.6f, "solid value noise uses its range");
    check(a.solid(Vec3{3, 7, -2}) == 0 && a.solid(Vec3{-12, 40, 5}) == 0, "solid gradient noise is zero on the lattice");
    float jump = 0;
    for (int i = 0; i < 1000; ++i) {
        Vec3 p{static_cast<float>(i) * 0.0173f, 1.3f, -0.4f};
        jump = std::max(jump, std::fabs(a.solid(p + Vec3{0, 0, 0.001f}) - a.solid(p)));
        jump = std::max(jump, std::fabs(a.solidValue(p + Vec3{0.001f, 0, 0}) - a.solidValue(p)));
    }
    check(jump < 0.01f, "solid noise is continuous");
    Fractal f;
    f.octaves = 5;
    f.frequency = 0.5f;
    float spreadLow = 10, spreadHigh = -10, ridgeLow = 10, ridgeHigh = -10;
    for (int i = 0; i < 3000; ++i) {
        Vec3 p{std::sin(static_cast<float>(i)) * 40, std::cos(static_cast<float>(i) * 1.3f) * 40, static_cast<float>(i) * 0.05f};
        float n = a.solidFbm(p, f), r = a.solidRidged(p, f);
        spreadLow = std::min(spreadLow, n);
        spreadHigh = std::max(spreadHigh, n);
        ridgeLow = std::min(ridgeLow, r);
        ridgeHigh = std::max(ridgeHigh, r);
    }
    check(spreadLow >= -1 && spreadHigh <= 1 && spreadHigh - spreadLow > 0.6f, "solid fractal noise spreads within [-1, 1]");
    check(ridgeLow >= 0 && ridgeHigh <= 1 && ridgeHigh > 0.5f, "solid ridged noise stays within [0, 1]");
    float sphereSeam = 0;
    for (int i = 0; i < 360; ++i) {
        float angle = static_cast<float>(i) * kPi / 180;
        Vec3 p{std::cos(angle) * 3, 0.2f, std::sin(angle) * 3};
        Vec3 q{std::cos(angle + 0.001f) * 3, 0.2f, std::sin(angle + 0.001f) * 3};
        sphereSeam = std::max(sphereSeam, std::fabs(a.solidFbm(p, f) - a.solidFbm(q, f)));
    }
    check(sphereSeam < 0.01f, "solid noise on a sphere has no seam");
    float nearest = 10, farthest = 0;
    for (int i = 0; i < 2000; ++i) {
        Vec3 p{static_cast<float>(i) * 0.091f, static_cast<float>(i % 13) * 0.37f, static_cast<float>(i % 7) * 0.53f};
        float d = a.cells(p);
        nearest = std::min(nearest, d);
        farthest = std::max(farthest, d);
    }
    check(nearest >= 0 && nearest < 0.1f && farthest < 1.8f && farthest > 0.5f, "cell noise measures the distance to the nearest cell site");
    check(hash(1, 2, 3, 4u) != hash(1, 2, 4, 4u) && hash(1, 2, 3, 4u) == hash(1, 2, 3, 4u), "a solid lattice hash tells z apart and repeats");
}

int main() {
    hashing();
    noise();
    solidNoise();
    fractals();
    terrain();
    shadows();
    waves();
    return nvmen::testing::finish("procedural");
}
