#include "../check.hpp"
#include "light/bvh.hpp"
#include "light/processor.hpp"
#include "light/world.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>

using namespace numen;
using namespace numen::light;
using numen::testing::check;

namespace {

struct Brute {
    float t = INFINITY;
    int triangle = -1;
};

bool mollerTrumbore(Vec3 o, Vec3 d, Vec3 a, Vec3 b, Vec3 c, float &t) {
    Vec3 e1 = b - a, e2 = c - a, p = cross(d, e2);
    float det = dot(e1, p);
    if (std::fabs(det) < 1e-14f) return false;
    float inv = 1 / det;
    Vec3 q = o - a;
    float u = dot(q, p) * inv;
    if (u < 0 || u > 1) return false;
    Vec3 r = cross(q, e1);
    float v = dot(d, r) * inv;
    if (v < 0 || u + v > 1) return false;
    t = dot(e2, r) * inv;
    return t > 0;
}

struct WorldTriangle {
    Vec3 a, b, c;
    int instance;
    int triangle;
};

Mesh soup(std::mt19937 &random, int count, float spread, float size) {
    std::uniform_real_distribution<float> where(-spread, spread), small(-size, size);
    Mesh m;
    for (int i = 0; i < count; ++i) {
        Vec3 centre{where(random), where(random), where(random)};
        for (int k = 0; k < 3; ++k) {
            m.positions.push_back(centre + Vec3{small(random), small(random), small(random)});
            m.normals.push_back({0, 1, 0});
            m.indices.push_back(static_cast<std::uint32_t>(m.positions.size() - 1));
        }
        m.materials.push_back(0);
    }
    return m;
}

Ray randomRay(std::mt19937 &random, float spread) {
    std::uniform_real_distribution<float> where(-spread, spread), unit(-1, 1);
    Vec3 d;
    do d = {unit(random), unit(random), unit(random)};
    while (dot(d, d) > 1 || dot(d, d) < 1e-4f);
    return {{where(random), where(random), where(random)}, normalize(d)};
}

double since(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

std::vector<Bounds3> boundsOf(const Mesh &m) {
    std::vector<Bounds3> out;
    for (std::size_t t = 0; t < m.triangles(); ++t)
        out.push_back(triangleBounds(m.positions[m.indices[3 * t]], m.positions[m.indices[3 * t + 1]], m.positions[m.indices[3 * t + 2]]));
    return out;
}

struct Agreement {
    int rays = 0, hitAgree = 0, sameTriangle = 0, sameT = 0, anyAgree = 0;
};

Agreement compare(const World &world, const std::vector<WorldTriangle> &triangles, std::mt19937 &random, int rays, float spread) {
    Agreement a;
    const Packed &p = world.packed();
    for (int i = 0; i < rays; ++i) {
        Ray ray = randomRay(random, spread);
        Brute best;
        for (std::size_t k = 0; k < triangles.size(); ++k) {
            float t;
            if (mollerTrumbore(ray.origin, ray.direction, triangles[k].a, triangles[k].b, triangles[k].c, t) && t < best.t) {
                best.t = t;
                best.triangle = static_cast<int>(k);
            }
        }
        TraceHit hit = closestHit(p, ray);
        ++a.rays;
        if (hit.hit() == (best.triangle >= 0)) ++a.hitAgree;
        if (hit.hit() && best.triangle >= 0) {
            int instance = static_cast<int>(p.instances[hit.instance * kInstanceTexels + 9].w);
            int mesh = -1;
            for (int m = 0; m < world.meshCount(); ++m) {
                MeshRange r = world.range(m);
                if (static_cast<std::uint32_t>(hit.triangle) >= r.firstTriangle && static_cast<std::uint32_t>(hit.triangle) < r.firstTriangle + r.triangleCount) mesh = m;
            }
            int original = static_cast<int>(world.bottom(mesh).order[hit.triangle - static_cast<int>(world.range(mesh).firstTriangle)]);
            if (triangles[best.triangle].instance == instance && triangles[best.triangle].triangle == original) ++a.sameTriangle;
            if (std::fabs(hit.t - best.t) <= 1e-3f * std::max(1.0f, best.t)) ++a.sameT;
        } else if (!hit.hit() && best.triangle < 0) {
            ++a.sameTriangle;
            ++a.sameT;
        }
        if (anyHit(p, ray) == (best.triangle >= 0)) ++a.anyAgree;
    }
    return a;
}

std::vector<WorldTriangle> flatten(const World &world, const std::vector<int> &meshOf) {
    std::vector<WorldTriangle> out;
    for (int i = 0; i < world.instanceCount(); ++i) {
        const Mesh &m = world.mesh(meshOf[i]);
        Mat4 x = world.transform(i);
        for (std::size_t t = 0; t < m.triangles(); ++t)
            out.push_back({x.transformPoint(m.positions[m.indices[3 * t]]), x.transformPoint(m.positions[m.indices[3 * t + 1]]),
                           x.transformPoint(m.positions[m.indices[3 * t + 2]]), i, static_cast<int>(t)});
    }
    return out;
}

void report(const std::string &what, const Agreement &a) {
    std::printf("  %-34s %d rays: hit %d, triangle %d, distance %d, any %d\n", what.c_str(), a.rays, a.hitAgree, a.sameTriangle, a.sameT, a.anyAgree);
    check(a.hitAgree == a.rays, what + ": every ray agrees with brute force on hit or miss");
    check(a.sameT == a.rays, what + ": every hit distance equals brute force");
    check(a.sameTriangle >= a.rays - a.rays / 1000, what + ": the same triangle as brute force (ties aside)");
    check(a.anyAgree == a.rays, what + ": any-hit agrees with brute force");
}

}

int main() {
    std::mt19937 random(7);

    for (int count : {1, 7, 300, 5000, 40000}) {
        World world;
        world.addMaterial({});
        world.addMesh(soup(random, count, 4, 0.6f));
        world.addInstance(0, Mat4{});
        world.commit();
        check(world.bottom(0).valid(boundsOf(world.mesh(0)), true), "the BVH of " + std::to_string(count) + " triangles is valid and tight");
        report("soup of " + std::to_string(count), compare(world, flatten(world, {0}), random, count > 5000 ? 400 : 1500, 5));
    }

    {
        World world;
        world.addMaterial({});
        std::vector<int> meshOf;
        int a = world.addMesh(soup(random, 800, 1, 0.3f));
        int b = world.addMesh(sphereMesh({0, 0, 0}, 1, 24, 12, 0));
        int c = world.addMesh(boxMesh({-1, -1, -1}, {1, 1, 1}, 0));
        std::uniform_real_distribution<float> where(-6, 6), angle(0, 6.28f), scale(0.4f, 1.6f);
        for (int i = 0; i < 40; ++i) {
            int mesh = i % 3 == 0 ? a : i % 3 == 1 ? b : c;
            Mat4 x = Mat4::translation({where(random), where(random), where(random)}) *
                     Mat4::rotation(Quat::axisAngle(normalize(Vec3{where(random), where(random), 1}), angle(random))) *
                     Mat4::scale({scale(random), scale(random), scale(random)});
            world.addInstance(mesh, x);
            meshOf.push_back(mesh);
        }
        world.commit();
        check(world.packed().instanceCount == 40 && world.top().nodes.size() == 79, "the top level holds every instance");
        report("two levels, 40 instances", compare(world, flatten(world, meshOf), random, 3000, 7));
        for (int i = 0; i < 40; i += 3) world.setTransform(i, Mat4::translation({where(random), where(random), where(random)}) * world.transform(i));
        world.setVisible(5, false);
        world.commit();
        auto triangles = flatten(world, meshOf);
        std::vector<WorldTriangle> shown;
        for (const auto &t : triangles)
            if (t.instance != 5) shown.push_back(t);
        report("two levels after moving instances", compare(world, shown, random, 3000, 7));
    }

    {
        Mesh grid = gridMesh({-4, 0, -4}, {8, 0, 0}, {0, 0, 8}, 120, 120, 0);
        World world;
        world.addMaterial({});
        world.addMesh(grid);
        world.addInstance(0, Mat4{});
        world.commit();
        double total = 0;
        for (int frame = 0; frame < 5; ++frame) {
            std::vector<Vec3> moved = grid.positions;
            for (auto &p : moved) p.y = 0.6f * std::sin(p.x * 1.7f + static_cast<float>(frame)) * std::cos(p.z * 1.3f - 0.5f * static_cast<float>(frame));
            Mesh changed = grid;
            changed.positions = moved;
            computeNormals(changed);
            auto start = std::chrono::steady_clock::now();
            world.updateMesh(0, changed.positions, changed.normals);
            world.commit();
            total += since(start);
            check(world.bottom(0).valid(boundsOf(world.mesh(0)), true), "the refitted BVH is valid and tight at frame " + std::to_string(frame));
        }
        std::printf("  refit and repack of %zu triangles: %.2f ms a frame\n", grid.triangles(), total / 5);
        check(total / 5 < 20, "refit of a 28800-triangle surface within 20 ms");
        report("refitted wave surface", compare(world, flatten(world, {0}), random, 1500, 4));
        Bvh fresh = Bvh::build(boundsOf(world.mesh(0)));
        float refitted = world.bottom(0).cost(), rebuilt = fresh.cost();
        std::printf("  SAH cost refitted %.2f, rebuilt %.2f\n", refitted, rebuilt);
        check(refitted < rebuilt * 2.5f, "a refitted tree stays within 2.5 times the cost of a rebuilt one");
    }

    {
        Mesh m = soup(random, 20000, 10, 0.3f);
        auto bounds = boundsOf(m);
        BuildOptions binned, sweep, median, serial;
        sweep.split = Split::Sweep;
        median.split = Split::Median;
        serial.parallel = false;
        Bvh b = Bvh::build(bounds, binned), s = Bvh::build(bounds, sweep), d = Bvh::build(bounds, median), q = Bvh::build(bounds, serial);
        std::printf("  SAH cost of 20000 triangles: binned %.2f, sweep %.2f, median %.2f, depth %d\n", b.cost(), s.cost(), d.cost(), b.depth());
        check(b.valid(bounds, true) && s.valid(bounds, true) && d.valid(bounds, true), "every split method builds a valid tree");
        check(b.cost() <= s.cost() * 1.1f, "the binned SAH tree is within 10% of the full sweep");
        check(b.cost() < d.cost(), "the binned SAH tree is cheaper than the median split");
        check(b.cost() >= 1.0f && b.cost() <= 20000.0f, "the SAH cost lies between one intersection and all of them");
        check(b.nodes.size() == q.nodes.size() && b.order == q.order && std::fabs(b.cost() - q.cost()) < 1e-3f * q.cost(), "the parallel build makes the same tree as the serial one");
        check(b.depth() < 64, "the tree is shallower than the traversal stack allows");
    }

    {
        Mesh big = soup(random, 1000000, 50, 0.2f);
        auto bounds = boundsOf(big);
        auto start = std::chrono::steady_clock::now();
        Bvh b = Bvh::build(bounds);
        double parallel = since(start);
        BuildOptions serial;
        serial.parallel = false;
        start = std::chrono::steady_clock::now();
        Bvh s = Bvh::build(bounds, serial);
        double one = since(start);
        start = std::chrono::steady_clock::now();
        b.refit(bounds);
        double refit = since(start);
        std::printf("  1M triangles: parallel build %.1f ms, one thread %.1f ms, refit %.1f ms, %zu nodes\n", parallel, one, refit, b.nodes.size());
        check(b.valid(bounds, true), "the million-triangle tree is valid");
        check(parallel < 4000, "a million triangles build within 4 s");
        check(parallel < one, "the parallel build is faster than one thread");
        check(refit < 100, "a million triangles refit within 100 ms");
    }

    return numen::testing::finish("light.bvh");
}
