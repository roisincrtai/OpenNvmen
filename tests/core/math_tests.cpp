#include "../check.hpp"
#include "math.hpp"

using namespace numen;
using numen::testing::check;

namespace {

bool nearMatrix(const Mat4 &a, const Mat4 &b, float tolerance = 1e-4f) {
    for (int i = 0; i < 16; ++i)
        if (!near(a.m[i], b.m[i], tolerance)) return false;
    return true;
}

void vectors() {
    Vec3 a{1, 2, 3}, b{4, 5, 6};
    check(a + b == Vec3{5, 7, 9}, "vectors add");
    check(b - a == Vec3{3, 3, 3}, "vectors subtract");
    check(dot(a, b) == 32, "dot product");
    check(cross(Vec3{1, 0, 0}, Vec3{0, 1, 0}) == Vec3{0, 0, 1}, "x cross y is z");
    check(near(length(Vec3{3, 4, 0}), 5), "length");
    check(near(length(normalize(Vec3{7, -2, 5})), 1), "normalize gives unit length");
    check(normalize(Vec3{}) == Vec3{}, "normalize of zero stays zero");
    check(lerp(a, b, 0.5f) == Vec3{2.5f, 3.5f, 4.5f}, "lerp halfway");
    static_assert(dot(Vec2{1, 2}, Vec2{3, 4}) == 11);
}

void quaternions() {
    Quat q = Quat::axisAngle({0, 0, 1}, kPi / 2);
    check(near(q.rotate({1, 0, 0}), Vec3{0, 1, 0}), "a quarter turn about z takes x to y");
    Quat twice = q * q;
    check(near(twice.rotate({1, 0, 0}), Vec3{-1, 0, 0}), "two quarter turns make a half turn");
    check(near((q * q.conjugate()).w, 1), "a unit quaternion times its conjugate is identity");
    Quat third = Quat::axisAngle({0, 0, 1}, 2 * kPi / 3);
    Quat half = slerp(Quat{}, third, 0.5f);
    check(near(half.rotate({1, 0, 0}), Vec3{0.5f, std::sqrt(3.0f) / 2, 0}, 1e-4f), "slerp halfway to a third of a turn is a sixth");
    check(near(slerp(q, q, 0.3f).rotate({1, 0, 0}), Vec3{0, 1, 0}, 1e-4f), "slerp between equal rotations");
}

void matrices() {
    Mat4 t = Mat4::translation({1, 2, 3});
    check(t.transformPoint({0, 0, 0}) == Vec3{1, 2, 3}, "translation moves points");
    check(t.transformDirection({1, 0, 0}) == Vec3{1, 0, 0}, "translation leaves directions");
    Mat4 r = Mat4::rotation(Quat::axisAngle({0, 1, 0}, kPi / 2));
    check(near(r.transformPoint({1, 0, 0}), Vec3{0, 0, -1}), "rotation matrix matches the quaternion");
    Mat4 s = Mat4::scale({2, 3, 4});
    Mat4 all = t * r * s;
    auto inverse = all.inverse();
    check(inverse.has_value(), "a transform has an inverse");
    if (inverse) check(nearMatrix(all * *inverse, Mat4::identity()), "a matrix times its inverse is identity");
    check(!Mat4::scale({1, 0, 1}).inverse().has_value(), "a flat matrix has no inverse");
    check(nearMatrix(all.transposed().transposed(), all), "transpose twice");
    Transform parent{{1, 0, 0}, Quat::axisAngle({0, 0, 1}, kPi / 2), {2, 2, 2}};
    Transform child{{1, 0, 0}, Quat{}, {1, 1, 1}};
    check(near((parent * child).position, parent.matrix().transformPoint(child.position)), "composed transforms match matrices");
    check(nearMatrix((parent * child).matrix(), parent.matrix() * child.matrix()), "composed transform matrix");
}

void projection() {
    Mat4 view = Mat4::lookAt({0, 0, 5}, {0, 0, 0}, {0, 1, 0});
    check(near(view.transformPoint({0, 0, 0}), Vec3{0, 0, -5}), "look-at puts the target in front");
    Mat4 metal = Mat4::perspective(kPi / 2, 1, 1, 100, ClipDepth::ZeroToOne);
    check(near(metal.transformPoint({0, 0, -1}).z, 0), "the near plane maps to depth 0");
    check(near(metal.transformPoint({0, 0, -100}).z, 1, 1e-4f), "the far plane maps to depth 1");
    Mat4 gl = Mat4::perspective(kPi / 2, 1, 1, 100, ClipDepth::MinusOneToOne);
    check(near(gl.transformPoint({0, 0, -1}).z, -1), "OpenGL near plane maps to -1");
    check(near(gl.transformPoint({0, 0, -100}).z, 1, 1e-4f), "OpenGL far plane maps to 1");
    check(near(metal.transformPoint({1, 0, -1}).x, 1), "a 90 degree view reaches the edge at 45 degrees");
}

void bounds() {
    Bounds3 box;
    check(box.empty(), "a new box is empty");
    box.include(Vec3{-1, -1, -1});
    box.include(Vec3{1, 2, 3});
    check(!box.empty() && box.contains({0, 0, 0}) && !box.contains({0, 3, 0}), "a box holds what it includes");
    check(box.centre() == Vec3{0, 0.5f, 1}, "box centre");
    Bounds3 other;
    other.include(Vec3{0.5f, 0.5f, 0.5f});
    other.include(Vec3{5, 5, 5});
    check(box.overlaps(other), "overlapping boxes");
    auto hit = box.hit({{-5, 0, 0}, {1, 0, 0}});
    check(hit && near(*hit, 4), "a ray hits the box face");
    check(!box.hit({{-5, 5, 0}, {1, 0, 0}}), "a ray above the box misses");
    check(!box.hit({{-5, 0, 0}, {-1, 0, 0}}), "a ray pointing away misses");
}

}

int main() {
    vectors();
    quaternions();
    matrices();
    projection();
    bounds();
    return numen::testing::finish("math");
}
