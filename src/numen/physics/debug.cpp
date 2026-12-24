#include "physics/bodies.hpp"

namespace numen::physics {

namespace {

constexpr std::uint32_t kStatic = 0x808080ffu;
constexpr std::uint32_t kKinematic = 0x6090e0ffu;
constexpr std::uint32_t kAwake = 0x60d070ffu;
constexpr std::uint32_t kAsleep = 0x406048ffu;
constexpr std::uint32_t kTrigger = 0xe0c040ffu;
constexpr std::uint32_t kContact = 0xe04040ffu;
constexpr std::uint32_t kImpulse = 0xffa020ffu;
constexpr std::uint32_t kJoint = 0xe0e040ffu;
constexpr std::uint32_t kBounds = 0xa040e0ffu;

struct Drawer {
    std::vector<DebugLine> &out;
    int segments;

    void line(Vec3 a, Vec3 b, std::uint32_t c) { out.push_back({a, b, c}); }

    void circle(const Pose &pose, Vec3 centre, Vec3 u, Vec3 v, float r, std::uint32_t c) {
        Vec3 last = pose.apply(centre + u * r);
        for (int i = 1; i <= segments; ++i) {
            float t = 2 * kPi * float(i) / float(segments);
            Vec3 next = pose.apply(centre + u * (r * std::cos(t)) + v * (r * std::sin(t)));
            line(last, next, c);
            last = next;
        }
    }

    void box(const Pose &pose, Vec3 h, std::uint32_t c) {
        Vec3 corner[8];
        for (int i = 0; i < 8; ++i) corner[i] = pose.apply({i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z});
        const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        for (const auto &e : edges) line(corner[e[0]], corner[e[1]], c);
    }

    void bounds(const Bounds3 &b, std::uint32_t c) {
        Vec3 centre = (b.lower + b.upper) * 0.5f, half = (b.upper - b.lower) * 0.5f;
        box({centre, {}}, half, c);
    }

    void triangle(const Pose &pose, const std::array<Vec3, 3> &t, std::uint32_t c) {
        Vec3 a = pose.apply(t[0]), b = pose.apply(t[1]), d = pose.apply(t[2]);
        line(a, b, c);
        line(b, d, c);
        line(d, a, c);
    }

    void shape(const Shape &s, const Pose &pose, std::uint32_t c) {
        switch (s.type()) {
        case ShapeType::Sphere: {
            float r = s.radius();
            circle(pose, {}, {1, 0, 0}, {0, 1, 0}, r, c);
            circle(pose, {}, {0, 1, 0}, {0, 0, 1}, r, c);
            circle(pose, {}, {0, 0, 1}, {1, 0, 0}, r, c);
            break;
        }
        case ShapeType::Box: box(pose, s.halfExtents(), c); break;
        case ShapeType::Capsule: {
            float r = s.radius(), h = s.halfHeight();
            for (float y : {-h, h}) circle(pose, {0, y, 0}, {1, 0, 0}, {0, 0, 1}, r, c);
            for (Vec3 side : {Vec3{r, 0, 0}, Vec3{-r, 0, 0}, Vec3{0, 0, r}, Vec3{0, 0, -r}}) line(pose.apply(side + Vec3{0, -h, 0}), pose.apply(side + Vec3{0, h, 0}), c);
            int arc = std::max(2, segments / 2);
            for (float sign : {-1.0f, 1.0f}) {
                for (Vec3 u : {Vec3{1, 0, 0}, Vec3{0, 0, 1}}) {
                    Vec3 last = pose.apply(Vec3{0, sign * h, 0} + u * r);
                    for (int i = 1; i <= arc; ++i) {
                        float t = kPi * float(i) / float(arc);
                        Vec3 next = pose.apply(Vec3{0, sign * h, 0} + u * (r * std::cos(t)) + Vec3{0, sign * r * std::sin(t), 0});
                        line(last, next, c);
                        last = next;
                    }
                }
            }
            break;
        }
        case ShapeType::Hull: {
            const ConvexHull *hull = s.hullData();
            const auto &v = hull->vertices();
            const auto &fv = hull->faceVertices();
            for (const HullFace &f : hull->faces())
                for (int i = 0; i < f.count; ++i) {
                    int a = fv[std::size_t(f.first + i)], b = fv[std::size_t(f.first + (i + 1) % f.count)];
                    if (a < b) line(pose.apply(v[std::size_t(a)]), pose.apply(v[std::size_t(b)]), c);
                }
            break;
        }
        case ShapeType::Mesh: {
            const TriangleMesh *mesh = s.meshData();
            for (std::size_t i = 0; i < mesh->triangles().size(); ++i) triangle(pose, mesh->corners(int(i)), c);
            break;
        }
        case ShapeType::Heightfield: {
            const Heightfield *field = s.heightfieldData();
            for (int i = 0; i < field->triangleCount(); ++i) triangle(pose, field->corners(i), c);
            break;
        }
        case ShapeType::Compound:
            for (const CompoundChild &child : s.compoundData()->children()) shape(child.shape, pose * child.pose, c);
            break;
        }
    }
};

}

void World::debugLines(std::vector<DebugLine> &out, const DebugDrawSettings &settings) const {
    Drawer draw{out, std::max(3, settings.circleSegments)};
    for (const BodyData &b : bodies_) {
        if (!b.alive) continue;
        std::uint32_t colour = b.trigger ? kTrigger : b.type == BodyType::Static ? kStatic : b.type == BodyType::Kinematic ? kKinematic : b.awake ? kAwake : kAsleep;
        if (settings.bodies) draw.shape(b.shape, b.pose, colour);
        if (settings.bounds) draw.bounds(b.bounds, kBounds);
    }
    if (settings.contacts)
        for (const Pair &p : pairs_) {
            if (!p.touching || p.trigger) continue;
            const BodyData &a = bodies_[p.a], &b = bodies_[p.b];
            for (int k = 0; k < p.count; ++k) {
                const Pair::Point &c = p.points[std::size_t(k)];
                Vec3 at = (a.pose.apply(c.localA) + b.pose.apply(c.localB)) * 0.5f;
                draw.line(at, at + c.normal * settings.normalLength, kContact);
                if (c.normalImpulse > 0 && substep_ > 0) {
                    float force = c.normalImpulse / substep_;
                    float weight = std::max(length(settings_.gravity), 1e-3f);
                    draw.line(at, at + c.normal * (settings.normalLength * std::min(4.0f, force / (weight * std::max(a.mass + b.mass, 1e-3f)))), kImpulse);
                }
            }
        }
    if (settings.joints)
        for (const JointData &j : joints_) {
            if (!j.alive) continue;
            const BodyData &a = bodies_[j.a], &b = bodies_[j.b];
            Vec3 pa = a.pose.apply(j.localAnchorA), pb = b.pose.apply(j.localAnchorB);
            draw.line(a.centre, pa, kJoint);
            draw.line(pa, pb, kJoint);
            draw.line(pb, b.centre, kJoint);
            Quat frame = (a.pose.rotation * j.frameA).normalized();
            if (j.type == JointType::ConeTwist || j.type == JointType::SixDof) {
                draw.line(pa, pa + frame.rotate({settings.axisLength, 0, 0}), 0xff4040ffu);
                draw.line(pa, pa + frame.rotate({0, settings.axisLength, 0}), 0x40ff40ffu);
                draw.line(pa, pa + frame.rotate({0, 0, settings.axisLength}), 0x4060ffffu);
            } else if (j.type == JointType::Hinge || j.type == JointType::Slider) {
                Vec3 axis = a.pose.rotation.rotate(j.localAxisA);
                draw.line(pa - axis * settings.axisLength, pa + axis * settings.axisLength, 0xff8040ffu);
            }
        }
}

}
