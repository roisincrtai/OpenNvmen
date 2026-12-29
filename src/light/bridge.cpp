#include "bridge.hpp"

#include "shaders/layout.shade"
#include "processor.hpp"
#include "scenes.hpp"

namespace nvmen::light {

namespace {
double lastMilliseconds = 0;
std::uint64_t lastRays = 0;
}

std::vector<float> referenceFrames(World &world, int frames) {
    Processor processor;
    lastMilliseconds = 0;
    lastRays = 0;
    for (int f = 0; f < frames; ++f) {
        if (f > 0) {
            world.advance();
            world.commit();
        }
        processor.render(world);
        lastMilliseconds += processor.milliseconds();
        lastRays += processor.rays();
    }
    std::vector<float> out;
    out.reserve(processor.output().size() * 4);
    for (const Vec4 &v : processor.output()) out.insert(out.end(), {v.x, v.y, v.z, v.w});
    return out;
}

Block nodesOf(const World &world) { return world.nodeBlock(); }
int nodeFloats() { return static_cast<int>(NODE_TEXELS) * 4; }
Block trianglesOf(const World &world) { return world.triangleBlock(); }
Block normalsOf(const World &world) { return world.normalBlock(); }
Block instancesOf(const World &world) { return world.instanceBlock(); }
Block materialsOf(const World &world) { return world.materialBlock(); }
Block lightsOf(const World &world) { return world.lightBlock(); }
Block frameOf(const World &world) { return world.frameBlock(); }
Block localsOf(const World &world) { return world.localBlock(); }
Block opennessOf(const World &world) { return world.opennessBlock(); }

double referenceMilliseconds() { return lastMilliseconds; }
std::uint64_t referenceRays() { return lastRays; }

std::vector<float> traceBatch(const World &world, const float *rays, std::size_t count) {
    std::vector<Ray> list(count);
    std::vector<float> tMax(count), any(count);
    for (std::size_t i = 0; i < count; ++i) {
        const float *r = rays + 8 * i;
        list[i] = {{r[0], r[1], r[2]}, {r[4], r[5], r[6]}};
        tMax[i] = r[3];
        any[i] = r[7];
    }
    std::vector<TraceHit> hits(count);
    std::vector<float> out(count * 8, 0.0f);
    for (std::size_t i = 0; i < count; ++i) {
        if (any[i] > 0.5f) {
            bool blocked = anyHit(world.packed(), list[i], tMax[i]);
            out[8 * i] = blocked ? 1.0f : 0.0f;
            out[8 * i + 1] = blocked ? 0.0f : -1.0f;
            out[8 * i + 2] = -1;
            continue;
        }
        TraceHit h = closestHit(world.packed(), list[i], tMax[i]);
        out[8 * i] = h.hit() ? h.t : tMax[i];
        out[8 * i + 1] = static_cast<float>(h.triangle);
        out[8 * i + 2] = static_cast<float>(h.instance);
        out[8 * i + 4] = h.u;
        out[8 * i + 5] = h.v;
    }
    return out;
}

World palaceWorld(int width, int height, double seconds) {
    World world;
    Palace scene = buildPalace(world);
    animatePalace(world, scene, seconds);
    world.settings.width = width;
    world.settings.height = height;
    world.commit();
    return world;
}

World pharaohWorld(int width, int height, double seconds) {
    World world;
    Pharaoh scene = buildPharaoh(world);
    animatePharaoh(world, scene, seconds);
    world.settings.width = width;
    world.settings.height = height;
    world.commit();
    return world;
}

Show makeShow(Showcase kind) {
    Show show;
    show.kind = kind;
    if (kind == Showcase::Palace) show.palace = buildPalace(show.world);
    else show.pharaoh = buildPharaoh(show.world);
    return show;
}

void animateShow(Show &show, double seconds) {
    if (show.kind == Showcase::Palace) animatePalace(show.world, show.palace, seconds);
    else animatePharaoh(show.world, show.pharaoh, seconds);
}

World scatterWorld(std::uint32_t seed) {
    World world;
    world.addMaterial({});
    std::uint32_t state = seed * 2654435761u + 1;
    auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / 16777216.0f;
    };
    Mesh soup;
    for (int i = 0; i < 400; ++i) {
        Vec3 c{next() * 2 - 1, next() * 2 - 1, next() * 2 - 1};
        for (int k = 0; k < 3; ++k) {
            soup.positions.push_back(c + Vec3{next() - 0.5f, next() - 0.5f, next() - 0.5f} * 0.5f);
            soup.normals.push_back({0, 1, 0});
            soup.indices.push_back(static_cast<std::uint32_t>(soup.positions.size() - 1));
        }
        soup.materials.push_back(0);
    }
    int meshes[3] = {world.addMesh(soup), world.addMesh(sphereMesh({0, 0, 0}, 0.8f, 32, 16, 0)), world.addMesh(boxMesh({-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}, 0))};
    for (int i = 0; i < 60; ++i) {
        Vec3 axis = normalize(Vec3{next() - 0.5f, next() - 0.5f, next() - 0.5f + 0.01f});
        Mat4 x = Mat4::translation({next() * 12 - 6, next() * 12 - 6, next() * 12 - 6}) * Mat4::rotation(Quat::axisAngle(axis, next() * 6.28f)) *
                 Mat4::scale({0.5f + next(), 0.5f + next(), 0.5f + next()});
        world.addInstance(meshes[i % 3], x);
    }
    return world;
}

World cornellWorld(bool glass, int width, int height) {
    World world;
    buildCornell(world, {glass, false});
    world.settings.width = width;
    world.settings.height = height;
    return world;
}

}
