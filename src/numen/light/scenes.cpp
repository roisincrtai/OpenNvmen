#include "scenes.hpp"

namespace numen::light {

void buildCornell(World &world, const CornellOptions &options) {
    Material white;
    white.colour = {0.725f, 0.71f, 0.68f};
    white.roughness = 0.9f;
    white.specular = 0.2f;
    Material red = white;
    red.colour = {0.63f, 0.065f, 0.05f};
    Material green = white;
    green.colour = {0.14f, 0.45f, 0.091f};
    Material lamp;
    lamp.colour = {0.78f, 0.78f, 0.78f};
    lamp.emission = {17.0f, 12.0f, 4.0f};
    int w = world.addMaterial(white), r = world.addMaterial(red), g = world.addMaterial(green), l = world.addMaterial(lamp);
    auto u = [](int m) { return static_cast<std::uint32_t>(m); };
    Mesh room;
    append(room, quadMesh({-1, 0, 1}, {2, 0, 0}, {0, 0, -2}, u(w)));
    append(room, quadMesh({-1, 2, -1}, {2, 0, 0}, {0, 0, 2}, u(w)));
    append(room, quadMesh({-1, 0, -1}, {2, 0, 0}, {0, 2, 0}, u(w)));
    append(room, quadMesh({-1, 0, 1}, {0, 0, -2}, {0, 2, 0}, u(r)));
    append(room, quadMesh({1, 0, -1}, {0, 0, 2}, {0, 2, 0}, u(g)));
    world.addInstance(world.addMesh(room), Mat4{});
    world.addInstance(world.addMesh(quadMesh({-0.25f, 1.985f, -0.2f}, {0.5f, 0, 0}, {0, 0, 0.4f}, u(l))), Mat4{});
    int box = world.addMesh(boxMesh({-0.3f, 0, -0.3f}, {0.3f, 1, 0.3f}, u(w)));
    world.addInstance(box, Mat4::translation({-0.35f, 0, -0.35f}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, 0.3f)) * Mat4::scale({1, 1.2f, 1}));
    if (options.glass || options.metal) {
        Material glass;
        glass.colour = {1, 1, 1};
        glass.transmission = 1;
        glass.ior = 1.5f;
        glass.roughness = 0;
        Material metal;
        metal.colour = {0.95f, 0.75f, 0.45f};
        metal.metallic = 1;
        metal.roughness = 0.25f;
        int m = world.addMaterial(options.glass ? glass : metal);
        world.addInstance(world.addMesh(sphereMesh({0, 0, 0}, 0.32f, 48, 24, u(m))), Mat4::translation({0.4f, 0.32f, 0.3f}));
    } else {
        world.addInstance(box, Mat4::translation({0.35f, 0, 0.3f}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, -0.3f)) * Mat4::scale({1, 0.6f, 1}));
    }
    world.sky.zenith = {0, 0, 0};
    world.sky.horizon = {0, 0, 0};
    world.sky.ground = {0, 0, 0};
    world.sun.intensity = 0;
    world.points.clear();
    world.camera.position = {0, 1, 3.4f};
    world.camera.target = {0, 1, 0};
    world.camera.up = {0, 1, 0};
    world.camera.verticalFov = 0.75f;
}

}
