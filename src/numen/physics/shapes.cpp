#include "physics/shapes.hpp"

#include <stdexcept>

namespace numen::physics {

Shape Shape::sphere(float radius) {
    if (!(radius > 0)) throw std::invalid_argument("a sphere needs a positive radius");
    Shape s;
    s.type_ = ShapeType::Sphere;
    s.radius_ = radius;
    return s;
}

Shape Shape::box(Vec3 halfExtents) {
    if (!(halfExtents.x > 0 && halfExtents.y > 0 && halfExtents.z > 0)) throw std::invalid_argument("a box needs positive half extents");
    Shape s;
    s.type_ = ShapeType::Box;
    s.radius_ = 0;
    s.halfExtents_ = halfExtents;
    return s;
}

Shape Shape::capsule(float halfHeight, float radius) {
    if (!(radius > 0) || !(halfHeight >= 0)) throw std::invalid_argument("a capsule needs a positive radius and a half height of zero or more");
    Shape s;
    s.type_ = ShapeType::Capsule;
    s.radius_ = radius;
    s.halfHeight_ = halfHeight;
    return s;
}

Shape Shape::hull(std::span<const Vec3> points) { return hull(ConvexHull::build(points)); }

Shape Shape::hull(std::shared_ptr<const ConvexHull> hull) {
    if (!hull) throw std::invalid_argument("a hull shape needs a hull");
    Shape s;
    s.type_ = ShapeType::Hull;
    s.radius_ = 0;
    s.hull_ = std::move(hull);
    return s;
}

Shape Shape::mesh(std::vector<Vec3> vertices, std::vector<Triangle> triangles) {
    return mesh(std::make_shared<const TriangleMesh>(std::move(vertices), std::move(triangles)));
}

Shape Shape::mesh(std::shared_ptr<const TriangleMesh> mesh) {
    if (!mesh) throw std::invalid_argument("a mesh shape needs a mesh");
    Shape s;
    s.type_ = ShapeType::Mesh;
    s.radius_ = 0;
    s.mesh_ = std::move(mesh);
    return s;
}

Shape Shape::heightfield(int columns, int rows, std::vector<float> heights, Vec3 scale) {
    return heightfield(std::make_shared<const Heightfield>(columns, rows, std::move(heights), scale));
}

Shape Shape::heightfield(std::shared_ptr<const Heightfield> field) {
    if (!field) throw std::invalid_argument("a heightfield shape needs a heightfield");
    Shape s;
    s.type_ = ShapeType::Heightfield;
    s.radius_ = 0;
    s.field_ = std::move(field);
    return s;
}

Compound::Compound(std::vector<CompoundChild> children) : children_(std::move(children)) {
    if (children_.empty()) throw std::invalid_argument("a compound needs at least one child");
    for (CompoundChild &c : children_) {
        if (c.shape.type() == ShapeType::Compound) throw std::invalid_argument("a compound cannot hold another compound");
        c.pose.rotation = c.pose.rotation.normalized();
        if (!c.shape.convex()) solid_ = false;
        Bounds3 b = c.shape.bounds(c.pose);
        childBounds_.push_back(b);
        bounds_.include(b);
    }
}

Shape Shape::compound(std::vector<CompoundChild> children) { return compound(std::make_shared<const Compound>(std::move(children))); }

Shape Shape::compound(std::shared_ptr<const Compound> compound) {
    if (!compound) throw std::invalid_argument("a compound shape needs a compound");
    Shape s;
    s.type_ = ShapeType::Compound;
    s.radius_ = 0;
    s.compound_ = std::move(compound);
    return s;
}

bool Shape::solid() const { return convex() || (type_ == ShapeType::Compound && compound_->solid()); }

Vec3 Shape::coreSupport(Vec3 d) const {
    switch (type_) {
    case ShapeType::Sphere: return {};
    case ShapeType::Capsule: return {0, d.y >= 0 ? halfHeight_ : -halfHeight_, 0};
    case ShapeType::Box:
        return {d.x >= 0 ? halfExtents_.x : -halfExtents_.x, d.y >= 0 ? halfExtents_.y : -halfExtents_.y,
                d.z >= 0 ? halfExtents_.z : -halfExtents_.z};
    case ShapeType::Hull: return hull_->support(d);
    case ShapeType::Compound: {
        Vec3 best;
        float most = -INFINITY;
        for (const CompoundChild &c : compound_->children()) {
            Vec3 p = c.pose.apply(c.shape.support(c.pose.rotateInverse(d)));
            if (dot(p, d) > most) {
                most = dot(p, d);
                best = p;
            }
        }
        return best;
    }
    case ShapeType::Mesh:
    case ShapeType::Heightfield: break;
    }
    Bounds3 b = localBounds();
    return {d.x >= 0 ? b.upper.x : b.lower.x, d.y >= 0 ? b.upper.y : b.lower.y, d.z >= 0 ? b.upper.z : b.lower.z};
}

Vec3 Shape::support(Vec3 d) const {
    Vec3 core = coreSupport(d);
    float m = margin();
    return m > 0 ? core + direction(d, Vec3{1, 0, 0}) * m : core;
}

Bounds3 Shape::localBounds() const {
    switch (type_) {
    case ShapeType::Sphere: return {Vec3{-radius_, -radius_, -radius_}, Vec3{radius_, radius_, radius_}};
    case ShapeType::Box: return {-halfExtents_, halfExtents_};
    case ShapeType::Capsule:
        return {Vec3{-radius_, -radius_ - halfHeight_, -radius_}, Vec3{radius_, radius_ + halfHeight_, radius_}};
    case ShapeType::Hull: return hull_->bounds();
    case ShapeType::Mesh: return mesh_->bounds();
    case ShapeType::Heightfield: return field_->bounds();
    case ShapeType::Compound: return compound_->bounds();
    }
    return {};
}

float Shape::innerRadius() const {
    switch (type_) {
    case ShapeType::Sphere:
    case ShapeType::Capsule: return radius_;
    case ShapeType::Box: return smallest(halfExtents_);
    case ShapeType::Hull: {
        float r = INFINITY;
        for (const HullFace &f : hull_->faces()) r = std::min(r, f.offset - dot(f.normal, hull_->centroid()));
        return std::max(r, 0.0f);
    }
    case ShapeType::Compound: {
        float r = INFINITY;
        for (const CompoundChild &c : compound_->children()) r = std::min(r, c.shape.innerRadius());
        return r == INFINITY ? 0.0f : r;
    }
    case ShapeType::Mesh:
    case ShapeType::Heightfield: return 0;
    }
    return 0;
}

MassProperties Shape::massProperties(float density) const {
    MassProperties p;
    switch (type_) {
    case ShapeType::Sphere: {
        p.volume = 4.0f / 3.0f * kPi * radius_ * radius_ * radius_;
        p.mass = p.volume * density;
        float i = 0.4f * p.mass * radius_ * radius_;
        p.inertia = Mat3::diagonal({i, i, i});
        break;
    }
    case ShapeType::Box: {
        Vec3 h = halfExtents_;
        p.volume = 8.0f * h.x * h.y * h.z;
        p.mass = p.volume * density;
        float k = p.mass / 3.0f;
        p.inertia = Mat3::diagonal({k * (h.y * h.y + h.z * h.z), k * (h.x * h.x + h.z * h.z), k * (h.x * h.x + h.y * h.y)});
        break;
    }
    case ShapeType::Capsule: {
        float r = radius_, h = halfHeight_;
        float cylinderVolume = kPi * r * r * 2.0f * h;
        float sphereVolume = 4.0f / 3.0f * kPi * r * r * r;
        float mc = cylinderVolume * density, ms = sphereVolume * density;
        p.volume = cylinderVolume + sphereVolume;
        p.mass = mc + ms;
        float axial = mc * r * r * 0.5f + ms * 0.4f * r * r;
        float side = mc * (r * r * 0.25f + (2.0f * h) * (2.0f * h) / 12.0f) + ms * (0.4f * r * r + h * h + 0.75f * h * r);
        p.inertia = Mat3::diagonal({side, axial, side});
        break;
    }
    case ShapeType::Hull:
        p.volume = hull_->volume();
        p.mass = p.volume * density;
        p.centre = hull_->centroid();
        p.inertia = hull_->unitInertia() * density;
        break;
    case ShapeType::Compound: {
        std::vector<MassProperties> parts;
        Vec3 weighted;
        for (const CompoundChild &c : compound_->children()) {
            MassProperties q = c.shape.massProperties(density);
            q.centre = c.pose.apply(q.centre);
            q.inertia = rotateTensor(q.inertia, c.pose.rotation);
            p.mass += q.mass;
            p.volume += q.volume;
            weighted += q.centre * q.mass;
            parts.push_back(q);
        }
        if (!(p.mass > 0)) break;
        p.centre = weighted / p.mass;
        for (const MassProperties &q : parts) {
            Vec3 r = q.centre - p.centre;
            p.inertia = p.inertia + q.inertia + (Mat3::diagonal(Vec3{1, 1, 1} * squared(r)) - Mat3::outer(r, r)) * q.mass;
        }
        break;
    }
    case ShapeType::Mesh:
    case ShapeType::Heightfield: break;
    }
    return p;
}

std::optional<RayHit> raySphere(Vec3 centre, float radius, Vec3 origin, Vec3 dir, float maxDistance) {
    Vec3 m = origin - centre;
    float c = squared(m) - radius * radius;
    if (c <= 0) return RayHit{0, origin, -dir, 0};
    float b = dot(m, dir);
    if (b > 0) return std::nullopt;
    float disc = b * b - c;
    if (disc < 0) return std::nullopt;
    float t = -b - std::sqrt(disc);
    if (t < 0) t = 0;
    if (t > maxDistance) return std::nullopt;
    Vec3 p = origin + dir * t;
    return RayHit{t, p, direction(p - centre, -dir), 0};
}

std::optional<RayHit> rayCapsule(Vec3 a, Vec3 b, float radius, Vec3 origin, Vec3 dir, float maxDistance) {
    Vec3 axis = b - a;
    float length2 = squared(axis);
    float s = length2 > 0 ? std::clamp(dot(origin - a, axis) / length2, 0.0f, 1.0f) : 0.0f;
    if (squared(origin - (a + axis * s)) <= radius * radius) return RayHit{0, origin, -dir, 0};
    std::optional<RayHit> best;
    auto consider = [&](std::optional<RayHit> h) {
        if (h && (!best || h->distance < best->distance)) best = h;
    };
    if (length2 > 0) {
        float length = std::sqrt(length2);
        Vec3 u = axis / length;
        Vec3 m = origin - a;
        Vec3 mp = m - u * dot(m, u);
        Vec3 np = dir - u * dot(dir, u);
        float A = squared(np), B = dot(mp, np), C = squared(mp) - radius * radius;
        if (A > 1e-12f) {
            float disc = B * B - A * C;
            if (disc >= 0) {
                float t = (-B - std::sqrt(disc)) / A;
                if (t >= 0 && t <= maxDistance) {
                    float along = dot(m + dir * t, u);
                    if (along >= 0 && along <= length) {
                        Vec3 p = origin + dir * t;
                        consider(RayHit{t, p, direction(mp + np * t, -dir), 0});
                    }
                }
            }
        }
    }
    consider(raySphere(a, radius, origin, dir, maxDistance));
    consider(raySphere(b, radius, origin, dir, maxDistance));
    return best;
}

std::optional<RayHit> rayBox(Vec3 h, Vec3 origin, Vec3 dir, float maxDistance) {
    float tEnter = 0, tExit = maxDistance;
    int axisEnter = -1;
    float signEnter = 0;
    for (int axis = 0; axis < 3; ++axis) {
        float o = component(origin, axis), d = component(dir, axis), e = component(h, axis);
        if (std::fabs(d) < 1e-12f) {
            if (o < -e || o > e) return std::nullopt;
            continue;
        }
        float inv = 1.0f / d;
        float t0 = (-e - o) * inv, t1 = (e - o) * inv;
        float sign = -1;
        if (t0 > t1) {
            std::swap(t0, t1);
            sign = 1;
        }
        if (t0 > tEnter) {
            tEnter = t0;
            axisEnter = axis;
            signEnter = sign;
        }
        tExit = std::min(tExit, t1);
        if (tEnter > tExit) return std::nullopt;
    }
    if (axisEnter < 0) return RayHit{0, origin, -dir, 0};
    Vec3 n;
    setComponent(n, axisEnter, signEnter);
    return RayHit{tEnter, origin + dir * tEnter, n, axisEnter};
}

std::optional<RayHit> rayTriangle(Vec3 a, Vec3 b, Vec3 c, Vec3 origin, Vec3 dir, float maxDistance) {
    Vec3 e1 = b - a, e2 = c - a;
    Vec3 p = cross(dir, e2);
    float det = dot(e1, p);
    if (std::fabs(det) < 1e-12f) return std::nullopt;
    float inv = 1.0f / det;
    Vec3 s = origin - a;
    float u = dot(s, p) * inv;
    if (u < 0 || u > 1) return std::nullopt;
    Vec3 q = cross(s, e1);
    float v = dot(dir, q) * inv;
    if (v < 0 || u + v > 1) return std::nullopt;
    float t = dot(e2, q) * inv;
    if (t < 0 || t > maxDistance) return std::nullopt;
    Vec3 n = normalize(cross(e1, e2));
    if (dot(n, dir) > 0) n = -n;
    return RayHit{t, origin + dir * t, n, 0};
}

namespace {

std::optional<RayHit> rayHull(const ConvexHull &hull, Vec3 origin, Vec3 dir, float maxDistance) {
    float tEnter = 0, tExit = maxDistance;
    int entering = -1;
    const auto &faces = hull.faces();
    for (int i = 0; i < int(faces.size()); ++i) {
        const HullFace &f = faces[std::size_t(i)];
        float denom = dot(f.normal, dir);
        float dist = f.offset - dot(f.normal, origin);
        if (std::fabs(denom) < 1e-12f) {
            if (dist < 0) return std::nullopt;
            continue;
        }
        float t = dist / denom;
        if (denom < 0) {
            if (t > tEnter) {
                tEnter = t;
                entering = i;
            }
        } else {
            tExit = std::min(tExit, t);
        }
        if (tEnter > tExit) return std::nullopt;
    }
    if (entering < 0) return RayHit{0, origin, -dir, 0};
    return RayHit{tEnter, origin + dir * tEnter, faces[std::size_t(entering)].normal, entering};
}

}

std::optional<RayHit> Shape::rayCast(const Pose &pose, Vec3 origin, Vec3 dir, float maxDistance) const {
    Vec3 o = pose.applyInverse(origin);
    Vec3 d = pose.rotateInverse(dir);
    std::optional<RayHit> hit;
    switch (type_) {
    case ShapeType::Sphere: hit = raySphere({}, radius_, o, d, maxDistance); break;
    case ShapeType::Box: hit = rayBox(halfExtents_, o, d, maxDistance); break;
    case ShapeType::Capsule: hit = rayCapsule({0, -halfHeight_, 0}, {0, halfHeight_, 0}, radius_, o, d, maxDistance); break;
    case ShapeType::Hull: hit = rayHull(*hull_, o, d, maxDistance); break;
    case ShapeType::Mesh: hit = mesh_->rayCast(o, d, maxDistance); break;
    case ShapeType::Heightfield: hit = field_->rayCast(o, d, maxDistance); break;
    case ShapeType::Compound: {
        float limit = maxDistance;
        Vec3 inverse = reciprocal(d);
        for (std::size_t i = 0; i < compound_->size(); ++i) {
            if (!slabs(compound_->childBounds(i), o, inverse, limit)) continue;
            const CompoundChild &c = compound_->children()[i];
            auto h = c.shape.rayCast(c.pose, o, d, limit);
            if (h && (!hit || h->distance < hit->distance)) {
                hit = h;
                hit->feature = int(i);
                limit = h->distance;
            }
        }
        break;
    }
    }
    if (!hit) return std::nullopt;
    hit->point = pose.apply(hit->point);
    hit->normal = pose.rotate(hit->normal);
    return hit;
}

}
