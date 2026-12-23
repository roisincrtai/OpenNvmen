#include "../check.hpp"
#include "physics/physics.hpp"

#include <random>
#include <set>
#include <stdexcept>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

bool nearMat(const Mat3 &a, const Mat3 &b, float tolerance) {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            if (std::fabs(a.at(r, c) - b.at(r, c)) > tolerance) return false;
    return true;
}

std::vector<Vec3> cubePoints(Vec3 h, Vec3 offset = {}) {
    std::vector<Vec3> p;
    for (int i = 0; i < 8; ++i) p.push_back(offset + Vec3{i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z});
    return p;
}

void algebra() {
    Mat3 m{Vec3{2, 1, 0}, Vec3{0, 3, 1}, Vec3{1, 0, 4}};
    check(nearMat(m * m.inverse(), Mat3{}, 1e-5f), "a matrix times its inverse is the identity");
    Quat q = Quat::axisAngle({1, 2, 3}, 0.7f);
    check(near(Mat3::rotation(q) * Vec3{0.3f, -2, 5}, q.rotate({0.3f, -2, 5}), 1e-5f), "the rotation matrix matches the quaternion");
    Pose p{{1, 2, 3}, q};
    check(near(p.applyInverse(p.apply({4, 5, 6})), Vec3{4, 5, 6}, 1e-5f), "a pose and its inverse cancel");
    check(near((p.inverse() * p).position, Vec3{}, 1e-5f), "a pose composed with its inverse has no translation");
    Vec3 t1, t2;
    tangents(normalize(Vec3{0.2f, 0.9f, -0.4f}), t1, t2);
    check(near(dot(t1, t2), 0, 1e-6f) && near(length(t1), 1, 1e-6f) && near(length(t2), 1, 1e-6f), "tangents are orthonormal");
    Quat spun = integrateRotation(Quat{}, {0, 0, kPi}, 1.0f / 1000.0f);
    check(near(spun.rotate({1, 0, 0}).y, std::sin(kPi / 1000.0f), 1e-5f), "integrating a spin turns by angular speed times time");
    Bounds3 rotated = transformedBounds({{-1, -1, -1}, {1, 1, 1}}, Pose{{}, Quat::axisAngle({0, 0, 1}, kPi / 4)});
    check(near(rotated.upper.x, std::sqrt(2.0f), 1e-5f) && near(rotated.upper.z, 1, 1e-5f), "bounds of a turned box");
}

void massProperties() {
    float density = 1000;
    MassProperties sphere = Shape::sphere(0.5f).massProperties(density);
    float sphereMass = 4.0f / 3.0f * kPi * 0.125f * density;
    check(near(sphere.mass, sphereMass, 1e-2f), "sphere mass");
    check(near(sphere.inertia.at(0, 0), 0.4f * sphereMass * 0.25f, 1e-2f), "sphere inertia is two fifths m r squared");

    MassProperties box = Shape::box({1, 2, 3}).massProperties(1);
    check(near(box.mass, 48, 1e-4f), "box mass is its volume times density");
    check(near(box.inertia.at(0, 0), 48.0f / 12.0f * (16 + 36), 1e-3f) && near(box.inertia.at(1, 1), 48.0f / 12.0f * (4 + 36), 1e-3f) &&
              near(box.inertia.at(2, 2), 48.0f / 12.0f * (4 + 16), 1e-3f),
          "box inertia about each axis");

    MassProperties degenerate = Shape::capsule(0, 0.5f).massProperties(density);
    check(near(degenerate.mass, sphere.mass, 1e-2f) && nearMat(degenerate.inertia, sphere.inertia, 1e-3f), "a capsule of no length is a sphere");

    float r = 0.4f, h = 0.7f;
    MassProperties capsule = Shape::capsule(h, r).massProperties(1);
    double volume = 0, ix = 0, iy = 0;
    const int n = 120;
    double step = 2.0 * (h + r) / n;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
            for (int k = 0; k < n; ++k) {
                double x = -r + (i + 0.5) * (2.0 * r / n), y = -(h + r) + (j + 0.5) * step, z = -r + (k + 0.5) * (2.0 * r / n);
                double cy = std::clamp(y, double(-h), double(h));
                if (x * x + (y - cy) * (y - cy) + z * z > double(r) * r) continue;
                double dv = (2.0 * r / n) * step * (2.0 * r / n);
                volume += dv;
                ix += (y * y + z * z) * dv;
                iy += (x * x + z * z) * dv;
            }
    check(std::fabs(capsule.volume - volume) / volume < 0.01, "capsule volume against numeric integration");
    check(std::fabs(capsule.inertia.at(0, 0) - ix) / ix < 0.01, "capsule side inertia against numeric integration");
    check(std::fabs(capsule.inertia.at(1, 1) - iy) / iy < 0.01, "capsule axial inertia against numeric integration");

    auto points = cubePoints({1, 2, 3});
    MassProperties hull = Shape::hull(points).massProperties(1);
    check(near(hull.mass, box.mass, 1e-3f) && nearMat(hull.inertia, box.inertia, 1e-2f), "a hull of a box has the box's mass and inertia");
    MassProperties shifted = Shape::hull(cubePoints({1, 1, 1}, {3, -2, 5})).massProperties(1);
    check(near(shifted.centre, Vec3{3, -2, 5}, 1e-4f), "a hull's centre of mass follows its points");
    check(near(shifted.inertia.at(0, 0), 8.0f / 12.0f * 8.0f, 1e-3f), "a hull's inertia is about its own centre");

    std::vector<Vec3> ball;
    std::mt19937 random(7);
    std::normal_distribution<float> normal;
    for (int i = 0; i < 3000; ++i) ball.push_back(normalize(Vec3{normal(random), normal(random), normal(random)}));
    MassProperties round = Shape::hull(ball).massProperties(1);
    float exact = 4.0f / 3.0f * kPi;
    check(round.volume < exact && round.volume > exact * 0.98f, "a hull of many points on a sphere approaches the sphere's volume");
    check(std::fabs(round.inertia.at(0, 0) / round.mass - 0.4f) < 0.01f, "and its inertia approaches two fifths m r squared");
}

void quickhull() {
    std::vector<Vec3> points = cubePoints({1, 1, 1});
    std::mt19937 random(3);
    std::uniform_real_distribution<float> inside(-0.99f, 0.99f);
    for (int i = 0; i < 200; ++i) points.push_back({inside(random), inside(random), inside(random)});
    for (int i = 0; i < 20; ++i) points.push_back({1, inside(random), inside(random)});
    auto hull = ConvexHull::build(points);
    check(hull->vertices().size() == 8, "a cube with points inside and on its faces keeps eight corners");
    check(hull->faces().size() == 6, "coplanar triangles merge into six faces");
    bool quads = true;
    for (const HullFace &f : hull->faces()) quads = quads && f.count == 4;
    check(quads, "every cube face has four corners");
    check(near(hull->volume(), 8, 1e-4f), "cube hull volume");

    std::vector<Vec3> cloud;
    std::uniform_real_distribution<float> any(-1, 1);
    for (int i = 0; i < 500; ++i) cloud.push_back({any(random) * 2, any(random), any(random) * 0.5f});
    auto blob = ConvexHull::build(cloud);
    bool contained = true;
    for (Vec3 p : cloud)
        for (const HullFace &f : blob->faces())
            if (dot(f.normal, p) > f.offset + 1e-3f) contained = false;
    check(contained, "every input point lies inside the hull");
    int edgeCount = 0;
    for (const HullFace &f : blob->faces()) edgeCount += f.count;
    int euler = int(blob->vertices().size()) - edgeCount / 2 + int(blob->faces().size());
    check(edgeCount % 2 == 0 && euler == 2, "the hull is a closed polyhedron: V - E + F = 2");
    bool outward = true;
    for (const HullFace &f : blob->faces())
        if (dot(f.normal, blob->centroid()) > f.offset) outward = false;
    check(outward, "face normals point away from the centroid");
    bool faceVertices = true;
    for (const HullFace &f : blob->faces())
        for (int k = 0; k < f.count; ++k)
            if (std::fabs(dot(f.normal, blob->vertices()[std::size_t(blob->faceVertices()[std::size_t(f.first + k)])]) - f.offset) > 1e-3f)
                faceVertices = false;
    check(faceVertices, "each face's corners lie on its plane");

    bool threw = false;
    try {
        std::vector<Vec3> flat{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}, {0.5f, 0.5f, 0}};
        ConvexHull::build(flat);
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    check(threw, "points on one plane are refused");

    Vec3 s = hull->support({0.3f, -0.8f, 0.2f});
    check(s == Vec3{1, -1, 1}, "hull support picks the farthest corner");
    check(Shape::box({1, 2, 3}).support({-1, 1, -1}) == Vec3{-1, 2, -3}, "box support");
    check(near(Shape::capsule(1, 0.5f).support({0, 1, 0}), Vec3{0, 1.5f, 0}), "capsule support includes its radius");
}

void meshes() {
    std::vector<Vec3> vertices;
    std::vector<Triangle> triangles;
    const int n = 20;
    for (int z = 0; z <= n; ++z)
        for (int x = 0; x <= n; ++x) vertices.push_back({float(x), std::sin(float(x) * 0.3f) * std::cos(float(z) * 0.2f), float(z)});
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            std::uint32_t a = std::uint32_t(z * (n + 1) + x);
            triangles.push_back({a, a + std::uint32_t(n + 1), a + std::uint32_t(n + 2)});
            triangles.push_back({a, a + std::uint32_t(n + 2), a + 1});
        }
    TriangleMesh mesh(vertices, triangles);
    check(mesh.depth() <= 12, "the mesh tree is balanced");
    Bounds3 region{{4.2f, -2, 7.5f}, {6.1f, 2, 9.9f}};
    std::set<int> found, expected;
    mesh.overlapping(region, [&](int t) { found.insert(t); });
    for (int t = 0; t < int(triangles.size()); ++t) {
        auto c = mesh.corners(t);
        Bounds3 b;
        for (Vec3 p : c) b.include(p);
        if (b.overlaps(region)) expected.insert(t);
    }
    check(found == expected, "mesh overlap finds exactly the triangles whose bounds touch the region");

    std::vector<float> heights(std::size_t(16 * 12));
    for (int z = 0; z < 12; ++z)
        for (int x = 0; x < 16; ++x) heights[std::size_t(z * 16 + x)] = float(x + z) * 0.1f;
    Heightfield field(16, 12, heights, {2, 3, 0.5f});
    check(near(field.bounds().upper.x, 30) && near(field.bounds().upper.z, 5.5f) && near(field.bounds().upper.y, 7.8f, 1e-4f), "heightfield bounds");
    auto h = field.heightAt(3, 1.25f);
    check(h && near(*h, (1.5f + 2.5f) * 0.3f, 1e-4f), "heightfield interpolates a plane exactly");
    check(!field.heightAt(-1, 0), "no height outside the field");
    bool up = true;
    for (int t = 0; t < field.triangleCount(); ++t) {
        auto c = field.corners(t);
        if (cross(c[1] - c[0], c[2] - c[0]).y <= 0) up = false;
    }
    check(up, "heightfield triangles face up");

    bool threw = false;
    try {
        Shape::box({1, 0, 1});
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    check(threw, "a flat box is refused");
}

}

int main() {
    algebra();
    massProperties();
    quickhull();
    meshes();
    return numen::testing::finish("physics shapes");
}
