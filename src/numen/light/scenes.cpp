#include "scenes.hpp"

#include <algorithm>
#include <cmath>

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

namespace numen::light {

namespace {

constexpr float kPoolX = 2.0f;
constexpr float kPoolZ = 1.5f;
constexpr float kWaterLevel = -0.12f;
constexpr Vec3 kPivot{2.6f, 3.4f, -0.6f};
constexpr float kChain = 1.6f;

float waveHeight(float x, float z, float t) {
    float h = 0;
    const float sources[3][2] = {{-1.2f, 0.6f}, {1.1f, -0.7f}, {0.3f, 0.9f}};
    for (int i = 0; i < 3; ++i) {
        float dx = x - sources[i][0], dz = z - sources[i][1];
        float r = std::sqrt(dx * dx + dz * dz);
        h += 0.012f * std::sin(r * (11.0f + 2.0f * static_cast<float>(i)) - t * (2.6f + 0.4f * static_cast<float>(i))) / (1.0f + 1.5f * r);
    }
    h += 0.008f * std::sin(x * 3.1f + z * 1.7f - t * 1.3f) + 0.006f * std::sin(-x * 2.3f + z * 4.1f - t * 1.9f);
    return h;
}

Mat4 lampTransform(double seconds) {
    float angle = 0.55f * static_cast<float>(std::sin(seconds * 1.25));
    float twist = 0.25f * static_cast<float>(std::sin(seconds * 0.7));
    return Mat4::translation(kPivot) * Mat4::rotation(Quat::axisAngle({0, 0, 1}, angle) * Quat::axisAngle({1, 0, 0}, twist));
}

}

Mesh cylinderMesh(Vec3 base, float bottomRadius, float topRadius, float height, int segments, std::uint32_t material, bool caps) {
    Mesh m;
    float slope = (bottomRadius - topRadius) / height;
    for (int i = 0; i <= segments; ++i) {
        float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(segments);
        Vec3 radial{std::cos(a), 0, std::sin(a)};
        Vec3 n = normalize(Vec3{radial.x, slope, radial.z});
        m.positions.push_back(base + radial * bottomRadius);
        m.normals.push_back(n);
        m.positions.push_back(base + Vec3{0, height, 0} + radial * topRadius);
        m.normals.push_back(n);
    }
    for (int i = 0; i < segments; ++i) {
        std::uint32_t a = static_cast<std::uint32_t>(2 * i), b = a + 1, c = a + 2, d = a + 3;
        m.indices.insert(m.indices.end(), {a, b, d, a, d, c});
        m.materials.push_back(material);
        m.materials.push_back(material);
    }
    if (caps) {
        for (int end = 0; end < 2; ++end) {
            float radius = end == 0 ? bottomRadius : topRadius;
            if (radius <= 0) continue;
            Vec3 n{0, end == 0 ? -1.0f : 1.0f, 0};
            Vec3 centre = base + Vec3{0, end == 0 ? 0.0f : height, 0};
            std::uint32_t first = static_cast<std::uint32_t>(m.positions.size());
            m.positions.push_back(centre);
            m.normals.push_back(n);
            for (int i = 0; i <= segments; ++i) {
                float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(segments);
                m.positions.push_back(centre + Vec3{std::cos(a), 0, std::sin(a)} * radius);
                m.normals.push_back(n);
            }
            for (int i = 0; i < segments; ++i) {
                std::uint32_t a = first + 1 + static_cast<std::uint32_t>(i), b = a + 1;
                if (end == 0) m.indices.insert(m.indices.end(), {first, a, b});
                else m.indices.insert(m.indices.end(), {first, b, a});
                m.materials.push_back(material);
            }
        }
    }
    return m;
}

Mesh torusMesh(float major, float minor, int around, int tube, std::uint32_t material) {
    Mesh m;
    for (int j = 0; j <= tube; ++j) {
        float v = 2 * kPi * static_cast<float>(j) / static_cast<float>(tube);
        for (int i = 0; i <= around; ++i) {
            float u = 2 * kPi * static_cast<float>(i) / static_cast<float>(around);
            Vec3 ring{std::cos(u), 0, std::sin(u)};
            Vec3 n = ring * std::cos(v) + Vec3{0, std::sin(v), 0};
            m.positions.push_back(ring * major + n * minor);
            m.normals.push_back(n);
        }
    }
    auto at = [&](int i, int j) { return static_cast<std::uint32_t>(j * (around + 1) + i); };
    for (int j = 0; j < tube; ++j)
        for (int i = 0; i < around; ++i) {
            m.indices.insert(m.indices.end(), {at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i + 1, j)});
            m.materials.push_back(material);
            m.materials.push_back(material);
        }
    return m;
}

Lighthouse buildLighthouse(World &world) {
    Lighthouse scene;
    auto material = [&](Vec3 colour, float roughness, float metallic = 0, Vec3 emission = {}, float transmission = 0, float ior = 1.5f) {
        Material m;
        m.colour = colour;
        m.roughness = roughness;
        m.metallic = metallic;
        m.emission = emission;
        m.transmission = transmission;
        m.ior = ior;
        return static_cast<std::uint32_t>(world.addMaterial(m));
    };
    std::uint32_t stoneA = material({0.56f, 0.52f, 0.46f}, 0.75f), stoneB = material({0.40f, 0.37f, 0.33f}, 0.6f);
    std::uint32_t plaster = material({0.78f, 0.72f, 0.62f}, 0.9f), tile = material({0.12f, 0.42f, 0.52f}, 0.3f);
    std::uint32_t copper = material({0.95f, 0.64f, 0.54f}, 0.22f, 1), chrome = material({0.92f, 0.92f, 0.94f}, 0.06f, 1);
    std::uint32_t gold = material({1.0f, 0.78f, 0.34f}, 0.35f, 1), iron = material({0.12f, 0.12f, 0.13f}, 0.45f, 1);
    std::uint32_t white = material({0.86f, 0.86f, 0.83f}, 0.6f), red = material({0.62f, 0.07f, 0.05f}, 0.5f);
    std::uint32_t bulb = material({1, 1, 1}, 0.5f, 0, {14.0f, 10.0f, 5.5f});
    std::uint32_t beacon = material({1, 1, 1}, 0.5f, 0, {30.0f, 26.0f, 16.0f});
    Material waterMaterial;
    waterMaterial.colour = {0.82f, 0.95f, 0.97f};
    waterMaterial.roughness = 0;
    waterMaterial.transmission = 1;
    waterMaterial.ior = 1.33f;
    waterMaterial.caustics = 1;
    std::uint32_t water = static_cast<std::uint32_t>(world.addMaterial(waterMaterial));
    std::uint32_t glass = material({0.96f, 0.99f, 1.0f}, 0, 0, {}, 1, 1.5f);

    Mesh ground;
    for (int z = -6; z < 6; ++z)
        for (int x = -6; x < 6; ++x) {
            if (x >= -2 && x < 2 && z >= -2 && z < 1) continue;
            append(ground, quadMesh({static_cast<float>(x), 0, static_cast<float>(z) + 1}, {1, 0, 0}, {0, 0, -1}, (x + z) % 2 == 0 ? stoneA : stoneB));
        }
    float px = kPoolX, pz = kPoolZ, bottom = -0.7f;
    append(ground, quadMesh({-px, bottom, pz - 0.5f}, {2 * px, 0, 0}, {0, 0, -2 * pz}, tile));
    append(ground, quadMesh({-px, bottom, -pz - 0.5f}, {2 * px, 0, 0}, {0, -bottom, 0}, tile));
    append(ground, quadMesh({px, bottom, pz - 0.5f}, {-2 * px, 0, 0}, {0, -bottom, 0}, tile));
    append(ground, quadMesh({-px, bottom, pz - 0.5f}, {0, 0, -2 * pz}, {0, -bottom, 0}, tile));
    append(ground, quadMesh({px, bottom, -pz - 0.5f}, {0, 0, 2 * pz}, {0, -bottom, 0}, tile));
    append(ground, boxMesh({-px - 0.25f, 0, -pz - 0.75f}, {px + 0.25f, 0.14f, -pz - 0.5f}, stoneB));
    append(ground, boxMesh({-px - 0.25f, 0, pz - 0.5f}, {px + 0.25f, 0.14f, pz - 0.25f}, stoneB));
    append(ground, boxMesh({-px - 0.25f, 0, -pz - 0.5f}, {-px, 0.14f, pz - 0.5f}, stoneB));
    append(ground, boxMesh({px, 0, -pz - 0.5f}, {px + 0.25f, 0.14f, pz - 0.5f}, stoneB));
    append(ground, boxMesh({-6, 0, -6.4f}, {6, 2.6f, -6}, plaster));
    append(ground, boxMesh({-6.4f, 0, -6.4f}, {-6, 2.6f, 6}, plaster));
    append(ground, boxMesh({6, 0, -6.4f}, {6.4f, 2.6f, 6}, plaster));
    for (int i = 0; i < 7; ++i) {
        float x = -4.5f + 1.5f * static_cast<float>(i);
        append(ground, boxMesh({x - 0.3f, 2.6f, -6.4f}, {x + 0.3f, 3.0f, -6}, plaster));
    }
    append(ground, cylinderMesh({-1.6f, 0.14f, 1.6f}, 0.32f, 0.28f, 0.7f, 32, stoneA));
    append(ground, cylinderMesh({1.7f, 0.14f, 1.5f}, 0.3f, 0.3f, 0.45f, 32, stoneB));
    append(ground, sphereMesh({1.7f, 1.05f, 1.5f}, 0.45f, 64, 32, copper));
    append(ground, cylinderMesh(kPivot + Vec3{-0.1f, 0, 0}, 0.06f, 0.06f, 0.2f, 12, iron));
    append(ground, boxMesh({kPivot.x - 3.2f, kPivot.y + 0.05f, kPivot.z - 0.05f}, {kPivot.x + 0.1f, kPivot.y + 0.15f, kPivot.z + 0.05f}, iron));
    append(ground, boxMesh({kPivot.x - 3.3f, 0, kPivot.z - 0.08f}, {kPivot.x - 3.1f, kPivot.y + 0.15f, kPivot.z + 0.08f}, iron));
    for (int i = 0; i < 4; ++i) {
        float x = i % 2 == 0 ? -px - 0.12f : px + 0.12f, z = i < 2 ? -pz - 0.62f : pz - 0.38f;
        append(ground, cylinderMesh({x, 0.14f, z}, 0.11f, 0.11f, 1.9f, 32, chrome));
        append(ground, sphereMesh({x, 2.12f, z}, 0.16f, 32, 16, gold));
    }
    Vec3 tower{-3.4f, 0, -8.5f};
    for (int i = 0; i < 6; ++i) {
        float r0 = 0.95f - 0.07f * static_cast<float>(i), r1 = 0.95f - 0.07f * static_cast<float>(i + 1);
        append(ground, cylinderMesh(tower + Vec3{0, 1.2f * static_cast<float>(i), 0}, r0, r1, 1.2f, 48, i % 2 == 0 ? white : red, false));
    }
    append(ground, cylinderMesh(tower + Vec3{0, 7.2f, 0}, 0.75f, 0.75f, 0.12f, 48, iron));
    append(ground, cylinderMesh(tower + Vec3{0, 7.32f, 0}, 0.22f, 0.22f, 0.6f, 24, beacon));
    append(ground, cylinderMesh(tower + Vec3{0, 7.32f, 0}, 0.48f, 0.48f, 0.7f, 32, glass, false));
    append(ground, cylinderMesh(tower + Vec3{0, 8.02f, 0}, 0.62f, 0.0f, 0.55f, 32, red));
    world.addInstance(world.addMesh(ground), Mat4{});

    scene.water = world.addMesh(gridMesh({-px, kWaterLevel, pz - 0.5f}, {2 * px, 0, 0}, {0, 0, -2 * pz}, scene.width, scene.depth, water));
    scene.waterInstance = world.addInstance(scene.water, Mat4{});

    Mesh knot = torusMesh(0.42f, 0.15f, 96, 32, glass);
    scene.glass = world.addInstance(world.addMesh(knot), Mat4::translation({-1.6f, 1.45f, 1.6f}));

    Mesh lamp = sphereMesh({0, -kChain, 0}, 0.13f, 32, 16, bulb);
    append(lamp, cylinderMesh({0, -kChain + 0.12f, 0}, 0.24f, 0.05f, 0.18f, 24, iron));
    append(lamp, cylinderMesh({0, -kChain + 0.28f, 0}, 0.012f, 0.012f, kChain - 0.28f, 8, iron, false));
    scene.lamp = world.addInstance(world.addMesh(lamp), lampTransform(0));

    world.sky.zenith = {0.22f, 0.42f, 0.85f};
    world.sky.horizon = {0.72f, 0.80f, 0.92f};
    world.sky.ground = {0.30f, 0.27f, 0.24f};
    world.sky.intensity = 0.9f;
    world.sun.intensity = 3.2f;
    world.sun.angularRadius = 0.03f;
    world.sun.colour = {1.0f, 0.93f, 0.82f};
    world.camera.position = {0.6f, 2.5f, 6.4f};
    world.camera.target = {0, 0.7f, -0.6f};
    world.camera.verticalFov = 0.85f;
    world.settings.exposure = 0.9f;
    animateLighthouse(world, scene, 0);
    return scene;
}

void animateLighthouse(World &world, const Lighthouse &scene, double seconds) {
    float t = static_cast<float>(seconds);
    const Mesh &grid = world.mesh(scene.water);
    std::vector<Vec3> positions = grid.positions;
    for (auto &p : positions) p.y = kWaterLevel + waveHeight(p.x, p.z, t);
    Mesh moved = grid;
    moved.positions = positions;
    computeNormals(moved);
    world.updateMesh(scene.water, moved.positions, moved.normals);
    world.setTransform(scene.glass, Mat4::translation({-1.6f, 1.45f + 0.08f * std::sin(t * 0.9f), 1.6f}) *
                                        Mat4::rotation(Quat::axisAngle({0, 1, 0}, t * 0.6f) * Quat::axisAngle({1, 0, 0.3f}, 1.1f + 0.4f * std::sin(t * 0.5f))));
    world.setTransform(scene.lamp, lampTransform(seconds));
    float azimuth = 0.9f + 0.05f * t, elevation = 0.55f + 0.25f * std::sin(t * 0.08f);
    world.sun.direction = {std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth)};
    float warm = 1.0f - std::max(0.0f, std::min(1.0f, (elevation - 0.15f) * 2.0f));
    world.sun.colour = {1.0f, 0.93f - 0.25f * warm, 0.82f - 0.45f * warm};
    world.camera.position = {0.6f + 0.5f * std::sin(t * 0.15f), 2.5f + 0.1f * std::sin(t * 0.21f), 6.4f};
}

}
