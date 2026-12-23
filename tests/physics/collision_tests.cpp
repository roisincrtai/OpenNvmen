#include "../check.hpp"
#include "physics/physics.hpp"

#include <random>
#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

std::vector<Vec3> cubePoints(float h) {
    std::vector<Vec3> p;
    for (int i = 0; i < 8; ++i) p.push_back({i & 1 ? h : -h, i & 2 ? h : -h, i & 4 ? h : -h});
    return p;
}

Pose at(Vec3 p, Quat q = {}) { return {p, q}; }

void distances() {
    Shape sphere = Shape::sphere(0.5f), box = Shape::box({1, 1, 1});
    Distance d = gjk(Convex::of(sphere, at({3, 0, 0})), Convex::of(sphere, at({0, 4, 0})));
    check(near(d.distance, 5, 1e-4f), "core distance between two sphere centres");
    d = gjk(Convex::of(box, at({})), Convex::of(box, at({3, 0.5f, 0.25f})));
    check(near(d.distance, 1, 1e-4f) && near(d.pointA.x, 1, 1e-4f) && near(d.pointB.x, 2, 1e-4f), "distance and closest points between boxes");
    d = gjk(Convex::of(box, at({})), Convex::of(box, at({4, 4, 0})));
    check(near(d.distance, std::sqrt(8.0f), 1e-4f), "distance between box corners edge to edge");
    Shape capsule = Shape::capsule(1, 0.25f);
    d = gjk(Convex::of(capsule, at({0, 0, 0})), Convex::of(capsule, at({0, 0, 2}, Quat::axisAngle({0, 0, 1}, kPi / 2))));
    check(near(d.distance, 2, 1e-4f), "distance between crossed capsule segments");
    d = gjk(Convex::of(box, at({})), Convex::of(box, at({1.5f, 0, 0})));
    check(d.overlap, "overlapping boxes are reported as overlapping");
    Shape hull = Shape::hull(cubePoints(1));
    d = gjk(Convex::of(hull, at({})), Convex::of(hull, at({0, 0, 5}, Quat::axisAngle({1, 0, 0}, kPi / 4))));
    check(near(d.distance, 5 - 1 - std::sqrt(2.0f), 1e-4f), "distance from a cube face to a turned cube's edge");
    std::vector<Vec3> tetra{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    Shape t = Shape::hull(tetra);
    d = gjk(Convex::of(t, at({})), Convex::point({1, 1, 1}, 0));
    check(near(d.distance, (3.0f - 1.0f) / std::sqrt(3.0f), 1e-4f), "distance from a point to a tetrahedron's slanted face");
}

void nearlyCoplanar() {
    float theta = 25 * kPi / 180;
    Vec3 along{std::cos(theta), std::sin(theta), 0}, normal{-std::sin(theta), std::cos(theta), 0};
    Pose slab{Vec3{2, 0, 0} + along * 5 - normal * 0.5f, Quat::axisAngle({0, 0, 1}, theta)};
    Shape box = Shape::box({5, 0.5f, 3});
    Shape capsule = Shape::capsule(0.6f, 0.3f);
    float worst = 0;
    for (int i = 0; i <= 40; ++i) {
        float x = 3 + 0.05f * float(i);
        float gap = 0.01f + 0.005f * float(i % 7);
        Vec3 centre{x, std::tan(theta) * (x - 2) + 0.6f + 0.3f / std::cos(theta) + gap / std::cos(theta) - 0.3f, 0};
        Pose p{centre + Vec3{0, 0.3f, 0}, {}};
        Distance d = gjk(Convex::of(capsule, p), Convex::of(box, slab), true);
        worst = std::max(worst, std::fabs(d.distance - gap));
    }
    check(worst < 1e-3f, "GJK finds the gap between a capsule and a tilted box face even when its simplex turns flat: " + std::to_string(worst));
}

void penetrations() {
    Shape box = Shape::box({1, 1, 1});
    auto p = epa(Convex::of(box, at({})), Convex::of(box, at({1.8f, 0.3f, -0.2f})));
    check(p && near(p->depth, 0.2f, 1e-3f) && near(p->normal, Vec3{1, 0, 0}, 1e-3f), "EPA depth and normal for boxes overlapping along x");
    Shape sphere = Shape::sphere(1);
    p = epa(Convex::of(sphere, at({})), Convex::of(sphere, at({0, 1.5f, 0})));
    check(p && near(p->depth, 0.5f, 2e-3f) && near(p->normal, Vec3{0, 1, 0}, 1e-2f), "EPA depth for overlapping spheres");
    Shape hull = Shape::hull(cubePoints(1));
    p = epa(Convex::of(hull, at({})), Convex::of(hull, at({2.2f, 0, 0}, Quat::axisAngle({0, 0, 1}, kPi / 4))));
    check(p && near(p->depth, 1 - (2.2f - std::sqrt(2.0f)), 1e-3f) && near(p->normal, Vec3{1, 0, 0}, 1e-3f), "EPA depth of a turned cube's edge in a cube face");
    p = epa(Convex::of(Shape::sphere(0.5f), at({1.3f, 0.1f, 0})), Convex::of(hull, at({})));
    check(p && near(p->depth, 0.2f, 2e-3f) && near(p->normal, Vec3{-1, 0, 0}, 1e-2f), "EPA depth of a sphere sunk into a hull face");
    Shape capsule = Shape::capsule(1, 0.5f);
    p = epa(Convex::of(capsule, at({0, 1.4f, 0}, Quat::axisAngle({0, 0, 1}, kPi / 2))), Convex::of(box, at({})));
    check(p && near(p->depth, 0.1f, 2e-3f) && near(p->normal, Vec3{0, -1, 0}, 1e-2f), "EPA depth of a lying capsule sunk into a box top");
    p = epa(Convex::of(box, at({})), Convex::of(box, at({5, 0, 0})));
    check(!p, "no penetration for separate boxes");
    bool deepOk = true;
    std::mt19937 random(5);
    std::uniform_real_distribution<float> unit(-1, 1);
    for (int i = 0; i < 100; ++i) {
        Quat q = Quat::axisAngle({unit(random), unit(random), unit(random) + 0.01f}, unit(random) * kPi);
        Vec3 offset{unit(random), unit(random), unit(random)};
        auto r = epa(Convex::of(box, at({})), Convex::of(hull, at(offset, q)));
        if (!r) {
            deepOk = false;
            continue;
        }
        Pose moved = at(offset + r->normal * (r->depth + 1e-3f), q);
        if (gjk(Convex::of(box, at({})), Convex::of(hull, moved)).overlap) deepOk = false;
        Pose short_ = at(offset + r->normal * (r->depth * 0.97f - 1e-3f), q);
        if (r->depth > 0.05f && !gjk(Convex::of(box, at({})), Convex::of(hull, short_)).overlap) deepOk = false;
    }
    check(deepOk, "moving by the EPA depth along its normal just separates random overlapping pairs");
}

ContactSet contactOf(const Shape &a, Pose pa, const Shape &b, Pose pb, float margin = 0.02f) { return collide(a, pa, b, pb, margin); }

bool allNear(const ContactSet &s, float separation, Vec3 normal, float tolerance) {
    for (int i = 0; i < s.count; ++i) {
        const ContactPair &p = s.points[std::size_t(i)];
        if (!near(p.separation, separation, tolerance) || !near(p.normal, normal, 1e-3f)) return false;
    }
    return s.count > 0;
}

void manifolds() {
    Shape ground = Shape::box({5, 0.5f, 5}), box = Shape::box({0.5f, 0.5f, 0.5f});
    ContactSet s = contactOf(ground, at({0, -0.5f, 0}), box, at({0.3f, 0.49f, -0.2f}));
    check(s.count == 4 && allNear(s, -0.01f, {0, 1, 0}, 1e-4f), "a box resting on a box has four contact points at its depth");
    s = contactOf(box, at({0.3f, 0.49f, -0.2f}), ground, at({0, -0.5f, 0}));
    check(s.count == 4 && allNear(s, -0.01f, {0, -1, 0}, 1e-4f), "swapping the pair flips the normal");
    s = contactOf(ground, at({0, -0.5f, 0}), box, at({0, 0.51f, 0}));
    check(s.count == 4 && allNear(s, 0.01f, {0, 1, 0}, 1e-4f), "a box just above the ground gets speculative points");
    s = contactOf(ground, at({0, -0.5f, 0}), box, at({0, 0.6f, 0}));
    check(s.count == 0, "a box beyond the margin has no points");
    s = contactOf(ground, at({0, -0.5f, 0}), box, at({0, std::sqrt(0.5f) - 0.01f, 0}, Quat::axisAngle({0, 0, 1}, kPi / 4)));
    check(s.count == 2 && allNear(s, -0.01f, {0, 1, 0}, 1e-3f), "a box on its edge touches along two points");
    s = contactOf(Shape::sphere(0.5f), at({0, 0.45f, 0}), ground, at({0, -0.5f, 0}));
    check(s.count == 1 && allNear(s, -0.05f, {0, -1, 0}, 1e-5f), "a sphere on a box has one point");
    s = contactOf(Shape::sphere(0.5f), at({5.2f, 0.2f, 0}), ground, at({0, -0.5f, 0}));
    check(s.count == 1 && near(s.points[0].separation, std::sqrt(0.04f + 0.04f) - 0.5f, 1e-4f), "a sphere against a box edge");
    s = contactOf(Shape::sphere(0.5f), at({0, -0.3f, 0}), ground, at({0, -0.5f, 0}));
    check(s.count == 1 && near(s.points[0].separation, -0.8f, 1e-4f) && near(s.points[0].normal, Vec3{0, -1, 0}), "a sphere centred inside a box is pushed out through the nearest face");
    Shape capsule = Shape::capsule(0.5f, 0.25f);
    s = contactOf(capsule, at({0, 0.24f, 0}, Quat::axisAngle({0, 0, 1}, kPi / 2)), ground, at({0, -0.5f, 0}));
    check(s.count == 2 && allNear(s, -0.01f, {0, -1, 0}, 1e-4f), "a lying capsule touches the ground at two points");
    s = contactOf(capsule, at({0, 0.74f, 0}), ground, at({0, -0.5f, 0}));
    check(s.count == 1 && allNear(s, -0.01f, {0, -1, 0}, 1e-4f), "a standing capsule touches at one point");
    s = contactOf(capsule, at({0, 0, 0}, Quat::axisAngle({0, 0, 1}, kPi / 2)), capsule, at({0.2f, 0.45f, 0}, Quat::axisAngle({0, 0, 1}, kPi / 2)));
    check(s.count == 2 && allNear(s, -0.05f, {0, 1, 0}, 1e-4f), "parallel capsules touch at two points");
    s = contactOf(capsule, at({0, 0, 0}, Quat::axisAngle({0, 0, 1}, kPi / 2)), capsule, at({0, 0.45f, 0}, Quat::axisAngle({1, 0, 0}, kPi / 2)));
    check(s.count == 1 && allNear(s, -0.05f, {0, 1, 0}, 1e-4f), "crossed capsules touch at one point");

    Shape hull = Shape::hull(cubePoints(0.5f));
    s = contactOf(ground, at({0, -0.5f, 0}), hull, at({0.1f, 0.49f, 0}, Quat::axisAngle({0, 1, 0}, 0.3f)));
    check(s.count == 4 && allNear(s, -0.01f, {0, 1, 0}, 1e-3f), "a hull cube on a box has four points from face clipping");
    s = contactOf(hull, at({0, 0, 0}), hull, at({0.98f, 0.2f, 0}));
    check(s.count == 4 && allNear(s, -0.02f, {1, 0, 0}, 1e-3f), "two hull cubes side by side");
    std::vector<Vec3> prism{{-1, 0, -1}, {1, 0, -1}, {0, 0, 1}, {-1, 1, -1}, {1, 1, -1}, {0, 1, 1}};
    s = contactOf(ground, at({0, -0.5f, 0}), Shape::hull(prism), at({0, -0.005f, 0}));
    check(s.count == 3 && allNear(s, -0.005f, {0, 1, 0}, 1e-3f), "a triangular prism rests on three points");

    std::vector<Vec3> verts{{-5, 0, -5}, {5, 0, -5}, {5, 0, 5}, {-5, 0, 5}};
    std::vector<Triangle> tris{{0, 3, 2}, {0, 2, 1}};
    Shape mesh = Shape::mesh(verts, tris);
    s = contactOf(box, at({0, 0.49f, 0}), mesh, at({}));
    check(s.count == 4 && allNear(s, -0.01f, {0, -1, 0}, 1e-3f), "a box on a two-triangle mesh is reduced to four points");
    s = contactOf(mesh, at({}), box, at({0, 0.49f, 0}));
    check(s.count == 4 && allNear(s, -0.01f, {0, 1, 0}, 1e-3f), "mesh first gives the flipped normal");
    s = contactOf(Shape::sphere(0.5f), at({0.2f, 0.4f, 0.2f}), mesh, at({}));
    check(s.count == 1 && allNear(s, -0.1f, {0, -1, 0}, 1e-4f), "a sphere on a mesh crosses the inner edge with one point");
    s = contactOf(capsule, at({2, 0.24f, -2}, Quat::axisAngle({0, 0, 1}, kPi / 2)), mesh, at({}));
    check(s.count == 2 && allNear(s, -0.01f, {0, -1, 0}, 1e-3f), "a lying capsule on a mesh");
    std::vector<float> flat(std::size_t(10 * 10), 0.0f);
    Shape field = Shape::heightfield(10, 10, flat, {1, 1, 1});
    s = contactOf(box, at({4.3f, 0.48f, 4.6f}, Quat::axisAngle({0, 1, 0}, 0.4f)), field, at({}));
    check(s.count == 4 && allNear(s, -0.02f, {0, -1, 0}, 1e-3f), "a turned box on a heightfield has four points");
    s = contactOf(hull, at({4.3f, 0.48f, 4.6f}), field, at({}));
    check(s.count == 4 && allNear(s, -0.02f, {0, -1, 0}, 1e-3f), "a hull on a heightfield has four points");
    check(overlaps(Shape::sphere(1), at({}), box, at({1.2f, 0, 0})) && !overlaps(Shape::sphere(1), at({}), box, at({2.1f, 0, 0})), "overlap test");
}

void reduction() {
    std::vector<ContactPair> points;
    for (int i = 0; i < 12; ++i) {
        float a = float(i) * 2 * kPi / 12;
        points.push_back({{std::cos(a), 0, std::sin(a)}, {std::cos(a), 0, std::sin(a)}, {0, 1, 0}, i == 5 ? -0.3f : -0.1f, std::uint32_t(i)});
    }
    reduce(points, 4);
    bool deepest = false;
    for (const ContactPair &p : points) deepest = deepest || p.feature == 5;
    check(points.size() == 4 && deepest, "reduction keeps four points including the deepest");
    float area = length(cross(points[1].pointB - points[0].pointB, points[2].pointB - points[0].pointB)) * 0.5f +
                 length(cross(points[2].pointB - points[0].pointB, points[3].pointB - points[0].pointB)) * 0.5f;
    check(area > 1.7f, "the four points span most of the circle");
}

void casts() {
    Shape sphere = Shape::sphere(0.5f), box = Shape::box({1, 1, 1});
    auto c = cast(Convex::of(sphere, at({-5, 0, 0})), {10, 0, 0}, Convex::of(box, at({})));
    check(c && near(c->fraction, 0.35f, 1e-3f) && near(c->normal, Vec3{-1, 0, 0}, 1e-3f) && near(c->point.x, -1, 1e-3f), "a sphere swept into a box face");
    c = cast(Convex::of(sphere, at({-5, 3, 0})), {10, 0, 0}, Convex::of(box, at({})));
    check(!c, "a sweep that passes above misses");
    c = cast(Convex::of(box, at({0, 5, 0})), {0, -10, 0}, Convex::of(box, at({0.5f, 0, 0}, Quat::axisAngle({0, 1, 0}, 0.5f))));
    check(c && near(c->fraction, 0.3f, 1e-3f), "a box swept down onto a box");
    c = cast(Convex::of(sphere, at({0, 0, 0})), {10, 0, 0}, Convex::of(box, at({0.5f, 0, 0})));
    check(c && c->initialOverlap, "a sweep that starts inside reports the overlap");
    Shape capsule = Shape::capsule(0.5f, 0.25f);
    c = cast(Convex::of(capsule, at({0, 5, 0})), {0, -10, 0}, Convex::of(box, at({})));
    check(c && near(c->fraction, (5 - 1 - 0.75f) / 10, 1e-3f), "a capsule swept onto a box");
    std::vector<Vec3> verts{{-5, 0, -5}, {5, 0, -5}, {5, 0, 5}, {-5, 0, 5}};
    std::vector<Triangle> tris{{0, 3, 2}, {0, 2, 1}};
    auto mc = castShape(sphere, at({1, 3, 1}), {0, -6, 0}, Shape::mesh(verts, tris), at({}));
    check(mc && near(mc->fraction, 2.5f / 6, 1e-3f) && near(mc->normal, Vec3{0, 1, 0}, 1e-3f), "a sphere swept onto a mesh");
}

}

int main() {
    distances();
    nearlyCoplanar();
    penetrations();
    manifolds();
    reduction();
    casts();
    return numen::testing::finish("physics collision");
}
