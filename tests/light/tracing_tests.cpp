#include "../check.hpp"
#include "light/mirror.hpp"
#include "light/processor.hpp"

#include <cmath>
#include <cstdio>

using namespace numen;
using namespace numen::light;
using numen::testing::check;

namespace {

constexpr int kSize = 33;

struct Stage {
    World world;
    int ground = 0;
    int wall = 0;
    int box = -1;
    int wallInstance = -1;
    int boxInstance = -1;
};

Stage stage(Vec3 groundColour, Vec3 wallColour, float groundRoughness, float groundMetal) {
    Stage s;
    Material g;
    g.colour = groundColour;
    g.roughness = groundRoughness;
    g.metallic = groundMetal;
    Material w;
    w.colour = wallColour;
    w.roughness = 0.9f;
    s.ground = s.world.addMaterial(g);
    s.wall = s.world.addMaterial(w);
    int plane = s.world.addMesh(quadMesh({-20, 0, 23}, {40, 0, 0}, {0, 0, -40}, static_cast<std::uint32_t>(s.ground)));
    s.world.addInstance(plane, Mat4::translation({0, 0, 0}));
    int wall = s.world.addMesh(boxMesh({0.2f, 0, -4}, {0.6f, 4, 4}, static_cast<std::uint32_t>(s.wall)));
    s.wallInstance = s.world.addInstance(wall, Mat4::translation({0, 0, 0}));
    s.world.setVisible(s.wallInstance, false);
    int box = s.world.addMesh(boxMesh({0.5f, 0.5f, -0.5f}, {1.5f, 1.5f, 0.5f}, static_cast<std::uint32_t>(s.wall)));
    s.boxInstance = s.world.addInstance(box, Mat4::translation({0, 0, 0}));
    s.world.setVisible(s.boxInstance, false);
    s.world.sun.direction = normalize(Vec3{1, 1, 0});
    s.world.sun.colour = {1, 1, 1};
    s.world.sun.intensity = 3;
    s.world.sun.angularRadius = 0.01f;
    s.world.sky.zenith = {0.2f, 0.3f, 0.6f};
    s.world.sky.horizon = {0.5f, 0.6f, 0.7f};
    s.world.sky.ground = {0.3f, 0.3f, 0.3f};
    s.world.camera.position = {-6, 3, 0};
    s.world.camera.target = {0, 0, 0};
    s.world.camera.verticalFov = 0.3f;
    s.world.settings.width = kSize;
    s.world.settings.height = kSize;
    s.world.settings.shadows = true;
    s.world.settings.occlusion = true;
    s.world.settings.indirect = true;
    s.world.settings.reflections = true;
    s.world.settings.occlusionRadius = 1.5f;
    return s;
}

struct Mean {
    Vec4 shade{0, 0, 0, 0};
    Vec4 indirect{0, 0, 0, 0};
    Vec4 reflection{0, 0, 0, 0};
    Vec4 weights{0, 0, 0, 0};
    bool surface = false;
};

Mean average(World &world, int frames) {
    world.commit();
    Mean m;
    for (int f = 0; f < frames; ++f) {
        TraceSample t = traceSample(world, kSize / 2, kSize / 2, static_cast<std::uint32_t>(f));
        m.shade = m.shade + t.shade * (1.0f / static_cast<float>(frames));
        m.indirect = m.indirect + t.indirect * (1.0f / static_cast<float>(frames));
        m.reflection = m.reflection + t.reflection * (1.0f / static_cast<float>(frames));
        m.weights = m.weights + t.weights * (1.0f / static_cast<float>(frames));
        m.surface = t.surface;
    }
    return m;
}

void shadows() {
    Stage s = stage({0.6f, 0.6f, 0.6f}, {0.6f, 0.6f, 0.6f}, 0.9f, 0);
    Mean open = average(s.world, 64);
    check(open.surface, "the middle pixel sees the ground");
    std::printf("  sun visibility on open ground %.3f\n", open.shade.x);
    check(open.shade.x > 0.98f, "open ground sees the sun");
    s.world.setVisible(s.boxInstance, true);
    Mean shut = average(s.world, 64);
    std::printf("  sun visibility under the box %.3f\n", shut.shade.x);
    check(shut.shade.x < 0.05f, "a box between the ground and the sun shadows it");
    s.world.settings.softness = 40;
    Mean soft = average(s.world, 256);
    std::printf("  sun visibility under the box with a wide sun %.3f\n", soft.shade.x);
    check(soft.shade.x > shut.shade.x + 0.02f && soft.shade.x < 0.95f, "a wider sun lets light around the edge of the box");
}

void locals() {
    Stage s = stage({0.6f, 0.6f, 0.6f}, {0.6f, 0.6f, 0.6f}, 0.9f, 0);
    s.world.sun.intensity = 0;
    LocalLight bulb;
    bulb.kind = LocalKind::Point;
    bulb.position = {2, 2, 0};
    bulb.radiance = {20, 20, 20};
    bulb.radius = 0.05f;
    s.world.locals = {bulb};
    Mean open = average(s.world, 32);
    std::printf("  lamp visibility on open ground %.3f\n", open.shade.y);
    check(open.shade.y > 0.98f, "open ground sees the lamp");
    s.world.setVisible(s.boxInstance, true);
    Mean shut = average(s.world, 32);
    std::printf("  lamp visibility behind the box %.3f\n", shut.shade.y);
    check(shut.shade.y < 0.05f, "a box between the ground and the lamp shadows it");
    s.world.locals[0].shadows = false;
    Mean through = average(s.world, 8);
    check(through.shade.y > 0.98f, "a lamp that casts no shadows lights through the box");
    LocalLight far = bulb;
    far.position = {-30, 2, 30};
    far.radiance = {0.001f, 0.001f, 0.001f};
    s.world.locals = {bulb, far};
    s.world.locals[0].shadows = true;
    Mean two = average(s.world, 64);
    std::printf("  visibility of the near lamp of two behind the box %.3f\n", two.shade.y);
    check(two.shade.y < 0.1f, "picking among lamps follows their light, so the bright shadowed lamp rules");
}

void occlusion() {
    Stage s = stage({0.6f, 0.6f, 0.6f}, {0.6f, 0.6f, 0.6f}, 0.9f, 0);
    Mean open = average(s.world, 64);
    std::printf("  occlusion on open ground %.3f\n", open.shade.z);
    check(open.shade.z > 0.99f, "open ground is not occluded");
    s.world.setVisible(s.wallInstance, true);
    Mean corner = average(s.world, 256);
    std::printf("  occlusion beside a wall %.3f\n", corner.shade.z);
    check(corner.shade.z < 0.9f && corner.shade.z > 0.3f, "ground beside a wall is partly occluded");
}

void bleeding() {
    Stage grey = stage({0.8f, 0.8f, 0.8f}, {0.8f, 0.8f, 0.8f}, 0.9f, 0);
    grey.world.setVisible(grey.wallInstance, true);
    Mean a = average(grey.world, 256);
    Stage red = stage({0.8f, 0.8f, 0.8f}, {0.9f, 0.05f, 0.05f}, 0.9f, 0);
    red.world.setVisible(red.wallInstance, true);
    Mean b = average(red.world, 256);
    std::printf("  indirect beside a grey wall %.3f %.3f %.3f, beside a red wall %.3f %.3f %.3f\n", a.indirect.x, a.indirect.y, a.indirect.z, b.indirect.x,
                b.indirect.y, b.indirect.z);
    check(a.indirect.x > 0 && a.indirect.y > 0, "the ground gathers light from the sky and the wall");
    check(b.indirect.x / std::max(b.indirect.y, 1e-6f) > 1.15f * (a.indirect.x / std::max(a.indirect.y, 1e-6f)), "a red wall bleeds red onto the ground");
}

void reflections() {
    Stage rough = stage({0.9f, 0.9f, 0.9f}, {0.6f, 0.6f, 0.6f}, 0.9f, 0);
    Mean r = average(rough.world, 4);
    check(r.weights.x < 0.01f, "a rough floor takes no traced reflection");
    Stage polished = stage({0.9f, 0.9f, 0.9f}, {0.9f, 0.05f, 0.05f}, 0.05f, 1);
    Mean p = average(polished.world, 16);
    std::printf("  reflection weight on a polished floor %.3f, colour %.3f %.3f %.3f\n", p.weights.x, p.reflection.x, p.reflection.y, p.reflection.z);
    check(p.weights.x > 0.99f, "a polished floor takes the traced reflection");
    check(p.reflection.z > p.reflection.x, "a polished floor in the open reflects the blue sky");
    polished.world.setVisible(polished.wallInstance, true);
    polished.world.camera.position = {-6, 1.2f, 0};
    polished.world.camera.target = {-2, 0, 0};
    Mean w = average(polished.world, 16);
    std::printf("  reflection towards a red wall %.3f %.3f %.3f\n", w.reflection.x, w.reflection.y, w.reflection.z);
    check(w.reflection.x > 2 * w.reflection.y, "a polished floor facing a red wall reflects red");
}

void mirror() {
    Mirror m;
    render::Camera camera;
    camera.position = {0, 2, 8};
    camera.target = {0, 0, 0};
    render::Environment environment;
    environment.sun.elevation = 0.7f;
    m.start(camera, environment, 64, 32);
    render::MeshData cube = render::box({1, 1, 1}, {0.8f, 0.2f, 0.1f}, 0.4f);
    render::Material plain;
    check(m.wants(1, 0, plain), "a new mesh is wanted");
    m.build(1, 0, cube, plain, nullptr, nullptr, nullptr);
    Transform at;
    at.position = {0, 0.5f, 0};
    m.place(1, at, true, true);
    render::Material water;
    water.shading = render::Shading::Water;
    render::MeshData sheet = render::plane({0, 0}, {10, 10}, 4, 4, {1, 1, 1}, 0.1f);
    m.build(2, 0, sheet, water, nullptr, nullptr, nullptr);
    m.place(2, Transform(), true, false);
    LocalLight lamp;
    lamp.position = {1, 2, 1};
    m.addLight(lamp);
    m.finish();
    World w = m.world();
    check(w.meshCount() == 2 && w.instanceCount() == 2, "the mirror holds one mesh and one instance for each scene mesh");
    check(!m.wants(1, 0, plain), "an unchanged mesh is not wanted again");
    render::Material tinted = plain;
    tinted.surface.tint = {0.5f, 1, 1};
    check(m.wants(1, 0, tinted) && m.wants(1, 1, plain), "a new revision or a new tint is wanted");
    const Mesh &mirrored = w.mesh(0);
    check(mirrored.triangles() == cube.triangleCount(), "the mirror keeps every triangle");
    check(std::fabs(mirrored.colours[0].x - 0.8f) < 1e-4f && std::fabs(mirrored.colours[0].y - 0.2f) < 1e-4f, "vertex albedo becomes the vertex tint");
    check(std::fabs(w.material(static_cast<int>(mirrored.materials[0])).roughness - 0.4f) < 0.02f, "vertex roughness picks the material");
    check(w.material(static_cast<int>(w.mesh(1).materials[0])).transmission > 0.5f, "water becomes a clear material");
    const Packed &p = w.packed();
    check(p.localCount == 1, "scene lights become traced lights");
    int waterInstance = m.instanceOf(2);
    Vec4 flags{0, 0, 0, 0};
    for (std::size_t k = 0; k < p.instanceCount; ++k)
        if (static_cast<int>(p.instances[k * kInstanceTexels + 9].w) == waterInstance) flags = p.instances[k * kInstanceTexels + 10];
    check(flags.y == 2 && flags.z == 1, "water lets shadow rays through and stays out of the guide raster");
    check(std::fabs(w.transform(m.instanceOf(1)).at(1, 3) - 0.5f) < 1e-5f, "the scene transform moves the mirrored instance");
    check(std::fabs(w.sun.direction.y - std::sin(0.7f)) < 1e-4f, "the scene sun becomes the traced sun");
    m.start(camera, environment, 64, 32);
    m.place(1, at, true, true);
    m.finish();
    check(m.world().packedInstanceCount() == 1, "a scene mesh that is gone is hidden");
    float roughness = 0;
    render::TerrainPalette palette;
    Vec3 snow = terrainColour(palette, {0, 2000, 0}, {0, 1, 0}, roughness);
    Vec3 grass = terrainColour(palette, {0, 100, 0}, {0, 1, 0}, roughness);
    check(snow.x > 0.7f && grass.y < 0.3f, "terrain takes snow high up and grass low down");
}

}

int main() {
    shadows();
    locals();
    occlusion();
    bleeding();
    reflections();
    mirror();
    return numen::testing::finish("numen.light.tracing");
}
