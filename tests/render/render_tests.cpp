#include "../check.hpp"
#include "camera.hpp"
#include "frame.hpp"
#include "light.hpp"
#include "mesh.hpp"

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
    water.setBody(9, {3, 4}, 2, 0.5f);
    std::vector<float> f(kFrameFloats, -1);
    packFrame(view, env, water, 7.5f, false, f.data());
    check(kFrameFloats == 140 + kMaxWaves * 8 && kFrameFloats % 4 == 0, "frame constants are whole vectors");
    check(f[16] == 1 && f[17] == 20 && f[18] == 3 && f[19] == 7.5f, "the eye and the time follow the matrix");
    check(f[60] == 1280 && f[61] == 720 && near(f[62], 1.0f / 1280), "the viewport is packed");
    check(f[64] == 5 && f[65] == 1 && f[66] == kMaxWaves && f[67] == kMaxWaves, "at most the supported number of waves is packed");
    check(f[122] == 2 && water.bodies.size() == 2, "bodies past the last supported are ignored");
    check(f[128] == 3 && f[129] == 4 && f[130] == 2 && f[131] == 0.5f, "a body is packed with its place, size and strength");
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

int main() {
    cameras();
    paths();
    light();
    meshes();
    frames();
    return numen::testing::finish("render");
}
