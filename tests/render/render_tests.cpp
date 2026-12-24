#include "../check.hpp"
#include "camera.hpp"
#include "frame.hpp"
#include "light.hpp"
#include "mesh.hpp"
#include "space.hpp"

#include <algorithm>
#include <cmath>

using namespace numen;
using namespace numen::render;
using numen::testing::check;

namespace {

Vec3 project(const Mat4 &m, Vec3 p) { return m.transformPoint(p); }

void cameras() {
    Camera c;
    c.position = {10, 5, 20};
    c.target = {10, 5, 0};
    c.nearPlane = 1;
    c.farPlane = 100;
    check(near(c.forward(), Vec3{0, 0, -1}) && near(c.right(), Vec3{1, 0, 0}) && near(c.trueUp(), Vec3{0, 1, 0}), "a camera's basis follows its target");
    for (ClipDepth depth : {ClipDepth::ZeroToOne, ClipDepth::MinusOneToOne}) {
        Mat4 vp = c.viewProjection(16.0f / 9, depth);
        Vec3 centre = project(vp, c.target);
        check(near(centre.x, 0) && near(centre.y, 0), "the target projects to the centre of the picture");
        float low = depth == ClipDepth::ZeroToOne ? 0.0f : -1.0f;
        check(near(project(vp, Vec3{10, 5, 19}).z, low, 1e-4f) && near(project(vp, Vec3{10, 5, -80}).z, 1, 1e-4f),
              "near and far planes map to the back end's depth range");
        Vec3 right = project(vp, Vec3{11, 5, 0});
        check(right.x > 0 && near(right.y, 0), "a point to the right lands right of centre");
    }
    Ray r = c.ray({0, 0}, 1.5f);
    check(near(r.direction, c.forward()), "the ray through the centre looks forward");
    Ray corner = c.ray({1, 1}, 1.5f);
    Vec3 back = project(c.viewProjection(1.5f, ClipDepth::ZeroToOne), corner.at(50));
    check(near(back.x, 1, 1e-3f) && near(back.y, 1, 1e-3f), "a corner ray projects back to the corner");
    Mat4 o = orthographic(10, 5, 1, 101, ClipDepth::ZeroToOne);
    Vec3 q = o.transformPoint({10, -5, -51});
    check(near(q.x, 1) && near(q.y, -1) && near(q.z, 0.5f, 1e-4f), "an orthographic box maps to clip space");
    Mat4 og = orthographic(10, 5, 1, 101, ClipDepth::MinusOneToOne);
    check(near(og.transformPoint({0, 0, -1}).z, -1, 1e-4f) && near(og.transformPoint({0, 0, -101}).z, 1, 1e-4f), "OpenGL depth runs from -1 to 1");
    check(near(mirror(2).transformPoint({1, 5, 3}), Vec3{1, -1, 3}) && near(mirror(Vec3{1, 5, 3}, 2), Vec3{1, -1, 3}), "a mirror reflects across its plane");
}

void paths() {
    CameraPath path;
    path.duration = 30;
    path.add({0, 0, 0}, {0, 0, -1}, 0.8f);
    path.add({10, 0, 0}, {10, 0, -1}, 0.8f);
    path.add({10, 0, 10}, {10, 0, 9}, 0.6f);
    Camera base;
    check(near(path.sample(0, base).position, Vec3{0, 0, 0}, 1e-4f), "a path starts at its first key");
    check(near(path.sample(10, base).position, Vec3{10, 0, 0}, 1e-4f), "a path passes through its keys at even times");
    check(near(path.sample(30, base).position, path.sample(0, base).position, 1e-4f), "a looping path returns to its start");
    check(near(path.sample(12.5f, base).position, path.sample(12.5f, base).position), "a path is the same each time it is sampled");
    Vec3 a = path.sample(4.99f, base).position, b = path.sample(5.01f, base).position;
    check(length(a - b) < 0.05f, "a path moves smoothly");
    path.loop = false;
    check(near(path.sample(100, base).position, Vec3{10, 0, 10}, 1e-4f), "an open path stops at its last key");
    CameraPath empty;
    check(near(empty.sample(3, base).position, base.position), "an empty path keeps the camera");
}

void light() {
    Sun sun;
    sun.elevation = 0.5f;
    sun.azimuth = 1;
    check(near(length(sun.direction()), 1) && near(sun.direction().y, std::sin(0.5f)), "the sun direction has its elevation");
    check(airMass(kPi / 2) < 1.01f && airMass(0) > 30, "air mass grows toward the horizon");
    Vec3 high = transmittance(1.2f, 2), low = transmittance(0.02f, 2);
    check(high.x > low.x && low.x > low.z * 3, "a low sun is dimmer and redder");
    Atmosphere air;
    Daylight noon = daylightFor(Sun{0, 1.1f}, air);
    check(noon.zenith.z > noon.zenith.y && noon.zenith.y > noon.zenith.x, "the zenith is blue");
    check(noon.sunRadiance.x > 4 && noon.sunRadiance.z > 3, "a high sun is bright and white");
    Daylight dusk = daylightFor(Sun{0, 0.03f}, air);
    check(dusk.sunRadiance.x > dusk.sunRadiance.z * 4, "the setting sun is red");
    check(dusk.zenith.z < noon.zenith.z, "the sky darkens at dusk");
    check(daylightFor(Sun{0, -0.3f}, air).sunRadiance.x < 1e-3f, "there is no sunlight at night");
    Environment env;
    env.sun = Sun{0, 0.4f};
    Vec3 up = skyRadiance(env, {0, 1, 0}, false), side = skyRadiance(env, {1, 0.02f, 0}, false);
    check(side.x > up.x && up.z / up.x > side.z / side.x, "the horizon is paler than the zenith");
    Vec3 atSun = skyRadiance(env, env.sun.direction(), true);
    check(atSun.x > 50, "the sun disc is far brighter than the sky");
    check(skyRadiance(env, {0, -1, 0}, false).y < side.y, "the ground below the horizon is darker");
    Fog fog;
    check(near(fogTransmittance(fog, {0, 10, 0}, {0, 10, 0}), 1), "fog has no effect at no distance");
    float t1 = fogTransmittance(fog, {0, 10, 0}, {1000, 10, 0}), t2 = fogTransmittance(fog, {0, 10, 0}, {5000, 10, 0});
    check(t1 < 1 && t2 < t1, "fog thickens with distance");
    check(fogTransmittance(fog, {0, 10, 0}, {0, 3000, 3000}) > fogTransmittance(fog, {0, 10, 0}, {0, 10, 4243}), "fog thins with height");
    check(near(toneMap({0, 0, 0}).x, 0, 1e-3f), "black stays black");
    check(toneMap({0.5f, 0.5f, 0.5f}).x < toneMap({1, 1, 1}).x && toneMap({100, 100, 100}).x <= 1, "tone mapping rises and saturates");
    check(near(encodeSrgb(0), 0) && near(encodeSrgb(1), 1, 1e-4f) && near(encodeSrgb(0.5f), 0.7354f, 1e-3f), "sRGB encoding");
}

bool indicesValid(const MeshData &m) {
    return std::all_of(m.indices.begin(), m.indices.end(), [&](std::uint32_t i) { return i < m.vertexCount(); });
}

void meshes() {
    MeshData p = plane({0, 0}, {10, 20}, 4, 8, {1, 0, 0}, 0.5f);
    check(p.vertexCount() == 45 && p.triangleCount() == 64, "a plane grid has its vertices and triangles");
    check(indicesValid(p), "plane indices are valid");
    check(near(p.bounds.extent(), Vec3{10, 0, 20}), "a plane spans its size");
    Vertex v = p.vertex(7);
    check(near(v.albedo, Vec3{1, 0, 0}) && near(v.roughness, 0.5f) && near(v.normal, Vec3{0, 1, 0}), "vertices keep their material values");
    std::vector<float> copy(p.vertices.size());
    copyVertices(p, copy.data());
    check(copy == p.vertices && kVertexFloats == 14, "vertices copy out in the shader layout");

    procedural::TerrainRecipe recipe;
    recipe.resolution = 33;
    recipe.size = 1000;
    procedural::Heightfield field = procedural::generate(recipe);
    MeshData t = terrain(field, normalize(Vec3{1, 1, 0}));
    check(t.vertexCount() == 33u * 33u && t.triangleCount() == 32u * 32u * 2u && indicesValid(t), "a terrain mesh has one vertex per node");
    bool lightOk = true;
    for (std::size_t i = 0; i < t.vertexCount(); ++i) {
        Vertex x = t.vertex(i);
        lightOk = lightOk && x.sunlight >= 0 && x.sunlight <= 1 && x.occlusion >= 0 && x.occlusion <= 1;
    }
    check(lightOk, "terrain vertices carry sunlight and occlusion in [0, 1]");
    std::vector<MeshData> tiles = terrainTiles(field, normalize(Vec3{1, 1, 0}), 4);
    std::size_t tileTriangles = 0;
    bool tilesValid = tiles.size() == 16;
    for (const MeshData &tile : tiles) {
        tileTriangles += tile.triangleCount();
        tilesValid = tilesValid && indicesValid(tile);
    }
    check(tilesValid && tileTriangles == t.triangleCount(), "terrain tiles cover the same triangles as one terrain mesh");
    check(near(tiles[5].vertex(0).position, tiles[4].vertex(8).position), "neighbouring tiles share their edge");
    std::vector<MeshData> coarse = terrainTiles(field, normalize(Vec3{1, 1, 0}), 4, 4, 5);
    bool coarseValid = coarse.size() == 16;
    for (std::size_t i = 0; i < coarse.size() && coarseValid; ++i) {
        coarseValid = indicesValid(coarse[i]) && coarse[i].triangleCount() == 4u * 4u * 2u && near(coarse[i].bounds.lower.x, tiles[i].bounds.lower.x) &&
                      near(coarse[i].bounds.upper.x, tiles[i].bounds.upper.x) && near(coarse[i].bounds.upper.z, tiles[i].bounds.upper.z);
    }
    check(coarseValid, "coarser terrain tiles cover the same ground with fewer triangles");
    check(near(coarse[0].vertex(0).position + Vec3{0, 5, 0}, tiles[0].vertex(0).position) && near(coarse[0].vertex(6).position, tiles[0].vertex(0).position),
          "a skirt hangs from the edge of a terrain tile");
    MeshData w = water(&field, 10, {0, 0}, {800, 800}, 16, 16, normalize(Vec3{1, 1, 0}));
    Vertex centre = w.vertex(8 * 17 + 8);
    check(near(centre.depth, 10 - field.sample({0, 0}), 1e-3f) && near(centre.position.y, 10), "a water vertex knows the depth beneath it");
    MeshData o = ocean(1, 5000, 64, 1.05f);
    check(indicesValid(o) && o.bounds.upper.x > 4990 && o.bounds.upper.x < 5001, "an ocean reaches its radius");
    check(o.vertexCount() < 64u * 400u, "ocean rings grow apart with distance");

    for (const MeshData &m : {box({1, 2, 3}, {1, 1, 1}, 0.5f), sphere(2, 16, 8, {1, 1, 1}, 0.5f), cylinder(1, 3, 12, {1, 1, 1}, 0.5f), cone(1, 2, 12, {1, 1, 1}, 0.5f)}) {
        bool unit = true;
        for (std::size_t i = 0; i < m.vertexCount(); ++i) unit = unit && near(length(m.vertex(i).normal), 1, 1e-4f);
        check(unit && indicesValid(m) && m.triangleCount() > 0, "primitive shapes have unit normals and valid indices");
    }
    check(near(box({1, 2, 3}, {1, 1, 1}, 0.5f).bounds.extent(), Vec3{1, 2, 3}), "a box has its size");
    check(near(sphere(2, 16, 8, {1, 1, 1}, 0.5f).bounds.upper.y, 2), "a sphere has its radius");
    MeshData joined = box({1, 1, 1}, {1, 1, 1}, 0.5f);
    Transform moved{{0, 10, 0}, Quat::axisAngle({0, 0, 1}, kPi / 2), {1, 1, 1}};
    append(joined, box({1, 1, 1}, {1, 1, 1}, 0.5f), moved);
    check(joined.vertexCount() == 48 && indicesValid(joined), "appending a part adds its vertices and indices");
    check(near(joined.vertex(24).position.y, 10, 0.6f) && near(joined.vertex(24).normal, Vec3{0, 1, 0}, 1e-4f), "an appended part is moved and turned");
}

void frames() {
    View view;
    view.camera.position = {1, 20, 3};
    view.camera.target = {1, 20, -10};
    view.width = 1280;
    view.height = 720;
    Environment env;
    WaterLook water;
    water.level = 5;
    water.planarReflection = true;
    water.waves.resize(40);
    water.displacedWaves = 50;
    water.setBody(1, {3, 4}, 2, 0.5f);
    water.setBody(16, {3, 4}, 2, 0.5f);
    std::vector<float> f(kFrameFloats, -1);
    packFrame(view, env, water, 7.5f, false, f.data());
    check(kBaseFrameFloats == 124 + kMaxBodies * 4 + kMaxWaves * 8 && kFrameFloats % 4 == 0 && kRenderingFloats % 4 == 0, "frame constants are whole vectors");
    check(f[16] == 1 && f[17] == 20 && f[18] == 3 && f[19] == 7.5f, "the eye and the time follow the matrix");
    check(f[60] == 1280 && f[61] == 720 && near(f[62], 1.0f / 1280), "the viewport is packed");
    check(f[64] == 5 && f[65] == 1 && f[66] == kMaxWaves && f[67] == kMaxWaves, "at most the supported number of waves is packed");
    check(f[122] == 2 && water.bodies.size() == 2, "bodies past the last supported are ignored");
    check(f[128] == 3 && f[129] == 4 && f[130] == 2 && f[131] == 0.5f, "a body is packed with its place, size and strength");
    WaterLook struck;
    struck.setImpact(0, {5, 6}, 0.5f, 0.8f);
    packFrame(view, env, struck, 7.5f, false, f.data());
    check(f[122] == 1 && f[124] == 5 && f[125] == 6 && f[126] == -0.5f && f[127] == 0.8f, "an impact is packed as a body whose size is minus its age");
    std::vector<float> m(kFrameFloats);
    packFrame(view, env, water, 7.5f, true, m.data());
    check(m[16] == 1 && near(m[17], -10) && m[31] == 1, "the reflection frame mirrors the eye across the water");
    Mat4 light = lightViewProjection(env, view.camera, ClipDepth::ZeroToOne);
    Vec3 inside = light.transformPoint(Vec3{1, 0, -200});
    check(std::fabs(inside.x) < 1 && std::fabs(inside.y) < 1 && inside.z > 0 && inside.z < 1, "the shadow box covers the ground ahead of the camera");

    Material material;
    material.shading = Shading::Water;
    material.followsCamera = true;
    material.snap = 4;
    Camera camera;
    camera.position = {9, 3, -7};
    check(anchor(material, camera) == Vec2{8, -8}, "a mesh that follows the camera snaps to its grid");
    std::vector<float> d(kDrawFloats);
    Transform t{{2, 3, 4}, Quat{}, {1, 1, 1}};
    packDraw(material, t, camera, d.data());
    check(d[12] == 2 && d[13] == 3 && d[14] == 4 && d[15] == 1, "the model matrix leads the draw constants");
    check(d[16] == 8 && d[17] == -8 && d[18] == 1 && d[19] == 2, "the draw knows its anchor, displacement and shading");

    Camera eye;
    eye.position = {0, 0, 0};
    eye.target = {0, 0, -1};
    Mat4 vp = eye.viewProjection(16.0f / 9, ClipDepth::ZeroToOne);
    Bounds3 ahead{{-1, -1, -12}, {1, 1, -10}}, behindEye{{-1, -1, 10}, {1, 1, 12}}, aside{{500, -1, -12}, {502, 1, -10}};
    check(overlaps(ahead, Transform{}, vp), "a box ahead of the camera is drawn");
    check(!overlaps(behindEye, Transform{}, vp), "a box behind the camera is skipped");
    check(!overlaps(aside, Transform{}, vp), "a box far to the side is skipped");
    check(overlaps(aside, Transform{{-501, 0, 0}, Quat{}, {1, 1, 1}}, vp), "a moved box is tested where it is");
    check(overlaps(Bounds3{{-1000, -1, -1000}, {1000, 1, 1000}}, Transform{}, vp), "a box around the camera is drawn");
}

}

void looks() {
    Look look;
    look.kind = LookKind::Ring;
    look.primary = {0.1f, 0.2f, 0.3f};
    look.emission = 4;
    look.point = {7, 8, 9};
    look.radius = 11;
    look.start = 2.5f;
    float packed[kLookFloats];
    packLook(look, packed);
    check(packed[0] == 0.1f && packed[1] == 0.2f && packed[2] == 0.3f && packed[3] == 4, "a look packs its main colour and emission first");
    check(packed[20] == 7 && packed[22] == 9 && packed[23] == 11, "a look packs its point and radius");
    check(packed[26] == 2.5f, "a look packs its start time");
    check(packed[30] == static_cast<float>(LookKind::Ring) && packed[31] == static_cast<float>(Blend::Alpha), "a look packs its kind and blend last");
    check(blendOf(LookKind::Star) == Blend::Opaque && blendOf(LookKind::Machine) == Blend::Opaque, "solid looks are opaque");
    check(blendOf(LookKind::Glow) == Blend::Additive && blendOf(LookKind::Streak) == Blend::Additive && blendOf(LookKind::Shield) == Blend::Additive,
          "light-giving looks add to the picture");
    check(blendOf(LookKind::Ring) == Blend::Alpha, "rings blend over what is behind them");
    check(billboarded(LookKind::Corona) && billboarded(LookKind::Particles) && !billboarded(LookKind::Streak), "only point-like looks face the camera");
    Material m;
    check(m.look.kind == LookKind::None, "a material has no look unless one is given");
}

void spaces() {
    Space space;
    space.enabled = true;
    space.light.point = true;
    space.light.position = {0, 0, -100};
    Sun sun;
    check(near(lightDirection(space, sun, {0, 0, 0}), Vec3{0, 0, -1}), "a point star lights from where it is");
    space.light.point = false;
    check(near(lightDirection(space, sun, {5, 5, 5}), sun.direction()), "a far star lights along the sun's direction");
    space.light.point = true;
    Camera camera;
    camera.position = {0, 0, 0};
    camera.target = {0, 0, -1};
    FlareSource ahead = flareSource(space, sun, camera, 16.0f / 9);
    check(near(ahead.ndc.x, 0, 1e-4f) && near(ahead.ndc.y, 0, 1e-4f) && ahead.facing == 1, "a star straight ahead flares at the centre");
    camera.target = {0, 0, 1};
    check(flareSource(space, sun, camera, 16.0f / 9).facing == 0, "a star behind the camera gives no flare");
    float packed[kSpaceFloats];
    camera.target = {0, 0, -1};
    space.bloom.enabled = true;
    packSpace(space, sun, camera, 1280, 720, packed);
    check(packed[0] == 1 && packed[27] == 1 && packed[32] == 1, "space packs that it is on, that its star is a point and that bloom is on");
    check(near(packed[43], 1280.0f / 720), "space packs the picture's aspect");
    check(bloomLevels(space.bloom, 1280, 720) == 5, "bloom uses its five levels at 1280x720");
    check(bloomLevels(space.bloom, 20, 20) < 5, "bloom stops before its levels become too small");
    Extent first = bloomExtent(1280, 720, 0), third = bloomExtent(1280, 720, 2);
    check(first.width == 640 && first.height == 360 && third.width == 160 && third.height == 90, "each bloom level halves the one before");
    check(bloomResponse(space.bloom, 0.3f) == 0, "dim light does not bloom");
    check(bloomResponse(space.bloom, 20) > 0.9f, "bright light blooms almost in full");
    float last = 0;
    bool rising = true;
    for (int i = 0; i < 100; ++i) {
        float b = static_cast<float>(i) * 0.05f;
        float r = bloomResponse(space.bloom, b) * b;
        rising = rising && r + 1e-6f >= last;
        last = r;
    }
    check(rising, "brighter light never blooms less");
}

void shapes() {
    MeshData ball = icosphere(3, 3, {1, 1, 1}, 0.5f);
    check(ball.vertexCount() == 10 * 64 + 2 && ball.triangleCount() == 20 * 64, "an icosphere splits each face in four per level");
    bool round = true;
    for (std::size_t i = 0; i < ball.vertexCount(); ++i) {
        Vertex v = ball.vertex(i);
        round = round && near(length(v.position), 3, 1e-4f) && near(length(v.normal), 1, 1e-4f);
    }
    check(round, "an icosphere's points lie on its radius with unit normals");
    MeshData a = rock(2, 3, 5, 0.3f, {1, 1, 1}, 0.9f), b = rock(2, 3, 5, 0.3f, {1, 1, 1}, 0.9f), c = rock(2, 3, 6, 0.3f, {1, 1, 1}, 0.9f);
    check(a.vertices == b.vertices && a.vertices != c.vertices, "a rock depends only on its seed");
    float low = 1e9f, high = 0;
    for (std::size_t i = 0; i < a.vertexCount(); ++i) {
        float r = length(a.vertex(i).position);
        low = std::min(low, r);
        high = std::max(high, r);
    }
    check(low > 0.8f && high < 4 && high - low > 0.2f, "a rock is lumpy around its radius");
    MeshData ring = annulus(5, 9, 64, {1, 1, 1});
    bool inside = true;
    for (std::size_t i = 0; i < ring.vertexCount(); ++i) {
        Vec3 p = ring.vertex(i).position;
        float r = length(p);
        inside = inside && r > 4.999f && r < 9.001f && p.y == 0;
    }
    check(inside && ring.triangleCount() == 128, "an annulus lies flat between its radii");
    MeshData cog = gear(4, 1, 0.5f, 12, {1, 1, 1}, 0.4f);
    float reach = 0, hole = 1e9f;
    for (std::size_t i = 0; i < cog.vertexCount(); ++i) {
        Vec3 p = cog.vertex(i).position;
        float r = std::sqrt(p.x * p.x + p.z * p.z);
        reach = std::max(reach, r);
        hole = std::min(hole, r);
    }
    check(near(reach, 4, 1e-3f) && near(hole, 1, 1e-3f), "a gear's teeth reach its outer radius around its hole");
    MeshData pipe = tube({{0, 0, 0}, {0, 1, 0}, {0, 2, 0}, {1, 3, 0}}, 0.2f, 8, {1, 1, 1}, 0.5f);
    check(pipe.vertexCount() == 4 * 9 && pipe.triangleCount() == 3 * 16, "a tube rings each point of its path");
    check(pipe.vertex(0).depth == 0 && near(pipe.vertex(pipe.vertexCount() - 1).depth, 1), "a tube marks how far along each ring lies");
    MeshData loop = arc({-5, 0, 0}, {5, 0, 0}, {0, 8, 0}, 16, 0.5f, 6, {1, 1, 1});
    float top = 0;
    for (std::size_t i = 0; i < loop.vertexCount(); ++i) top = std::max(top, loop.vertex(i).position.y);
    check(top > 3.5f && top < 5, "an arc rises toward its lift");
    MeshData dome = cap(10, {0, 1, 0}, 0.3f, 6, 24, {1, 1, 1}, 0.5f);
    bool onSphere = true;
    for (std::size_t i = 0; i < dome.vertexCount(); ++i) {
        Vec3 p = dome.vertex(i).position;
        onSphere = onSphere && near(length(p), 10, 1e-3f) && p.y >= 10 * std::cos(0.3f) - 1e-3f;
    }
    check(onSphere, "a cap covers its angle of the sphere");
}

void sprites() {
    MeshData glow = billboard(3, {1, 0.5f, 0.2f});
    check(glow.vertexCount() == 4 && glow.vertex(2).normal.z == 3 && glow.vertex(0).normal.x == -1, "a billboard keeps its corners and size");
    check(near(glow.bounds.upper, Vec3{3, 3, 3}), "a billboard's bounds hold its size");
    MeshData burst = numen::render::sprites(50, 3, 1, {1, 1, 1});
    check(burst.vertexCount() == 200 && burst.triangleCount() == 100, "a sprite cloud has a quad for each sprite");
    check(burst.bounds.empty(), "a sprite cloud is never culled, because it moves on the GPU");
    bool reach = true;
    for (std::size_t i = 0; i < burst.vertexCount(); ++i) {
        float l = length(burst.vertex(i).position);
        reach = reach && l <= 1.0001f && l >= 0.2499f;
    }
    check(reach, "each sprite's direction carries its share of the burst's reach");
    MeshData bolts;
    addStreak(bolts, {0, 0, 0}, {0, 0, -10}, 0.3f, {1, 0.2f, 0.1f}, 5);
    addStreak(bolts, {1, 0, 0}, {1, 0, -10}, 0.3f, {1, 0.2f, 0.1f}, 5);
    check(bolts.vertexCount() == 8 && bolts.triangleCount() == 4, "streaks add a quad each");
    Vertex tail = bolts.vertex(0), head = bolts.vertex(2);
    check(tail.roughness == -1 && head.roughness == 1 && tail.occlusion == 0 && head.occlusion == 1 && near(tail.normal, Vec3{0, 0, -1}),
          "a streak marks its side, how far along each corner lies and its direction");
    MeshData trail;
    addRibbon(trail, {{0, 0, 0}, {0, 0, -1}, {0, 0, -2}, {0, 0, -3}}, 0.5f, {1, 1, 1}, 2);
    check(trail.vertexCount() == 8 && trail.triangleCount() == 6, "a ribbon joins its points");
    check(trail.vertex(0).sunlight < trail.vertex(7).sunlight, "a ribbon brightens toward its head");
    clearMesh(trail);
    check(trail.vertexCount() == 0 && trail.indexCount() == 0 && trail.bounds.empty(), "a cleared mesh is empty");
}

int main() {
    cameras();
    paths();
    light();
    meshes();
    frames();
    looks();
    spaces();
    shapes();
    sprites();
    return numen::testing::finish("render");
}
