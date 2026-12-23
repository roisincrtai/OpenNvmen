#pragma once

#include "physics/algebra.hpp"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace numen::physics {

enum class ShapeType : std::uint8_t { Sphere, Box, Capsule, Hull, Mesh, Heightfield };

struct MassProperties {
    float mass = 0;
    float volume = 0;
    Vec3 centre;
    Mat3 inertia = Mat3::zero();
};

struct HullFace {
    Vec3 normal;
    float offset = 0;
    int first = 0;
    int count = 0;
};

class ConvexHull {
public:
    static std::shared_ptr<const ConvexHull> build(std::span<const Vec3> points, float tolerance = 1e-4f);

    const std::vector<Vec3> &vertices() const { return vertices_; }
    const std::vector<HullFace> &faces() const { return faces_; }
    const std::vector<int> &faceVertices() const { return faceVertices_; }
    Vec3 support(Vec3 direction) const;
    int supportingFace(Vec3 direction) const;
    float volume() const { return volume_; }
    Vec3 centroid() const { return centroid_; }
    const Mat3 &unitInertia() const { return unitInertia_; }
    const Bounds3 &bounds() const { return bounds_; }

private:
    std::vector<Vec3> vertices_;
    std::vector<HullFace> faces_;
    std::vector<int> faceVertices_;
    float volume_ = 0;
    Vec3 centroid_;
    Mat3 unitInertia_ = Mat3::zero();
    Bounds3 bounds_;
};

struct RayHit {
    float distance = 0;
    Vec3 point;
    Vec3 normal;
    int feature = -1;
};

using Triangle = std::array<std::uint32_t, 3>;

class TriangleMesh {
public:
    TriangleMesh(std::vector<Vec3> vertices, std::vector<Triangle> triangles);

    const std::vector<Vec3> &vertices() const { return vertices_; }
    const std::vector<Triangle> &triangles() const { return triangles_; }
    const Bounds3 &bounds() const { return nodes_.empty() ? empty_ : nodes_[0].bounds; }
    std::array<Vec3, 3> corners(int triangle) const;
    void overlapping(const Bounds3 &region, const std::function<void(int)> &visit) const;
    std::optional<RayHit> rayCast(Vec3 origin, Vec3 direction, float maxDistance) const;
    int depth() const { return depth_; }

private:
    struct Node {
        Bounds3 bounds;
        int left = -1, right = -1;
        int first = 0, count = 0;
    };
    int build(int first, int count, int level);

    std::vector<Vec3> vertices_;
    std::vector<Triangle> triangles_;
    std::vector<int> order_;
    std::vector<Node> nodes_;
    Bounds3 empty_;
    int depth_ = 0;
};

class Heightfield {
public:
    Heightfield(int columns, int rows, std::vector<float> heights, Vec3 scale);

    int columns() const { return columns_; }
    int rows() const { return rows_; }
    Vec3 scale() const { return scale_; }
    float sample(int column, int row) const { return heights_[std::size_t(row) * std::size_t(columns_) + std::size_t(column)] * scale_.y; }
    Vec3 point(int column, int row) const { return {float(column) * scale_.x, sample(column, row), float(row) * scale_.z}; }
    const Bounds3 &bounds() const { return bounds_; }
    std::array<Vec3, 3> corners(int triangle) const;
    int triangleCount() const { return (columns_ - 1) * (rows_ - 1) * 2; }
    void overlapping(const Bounds3 &region, const std::function<void(int)> &visit) const;
    std::optional<RayHit> rayCast(Vec3 origin, Vec3 direction, float maxDistance) const;
    std::optional<float> heightAt(float x, float z) const;

private:
    int columns_, rows_;
    std::vector<float> heights_;
    Vec3 scale_;
    Bounds3 bounds_;
};

class Shape {
public:
    static Shape sphere(float radius);
    static Shape box(Vec3 halfExtents);
    static Shape capsule(float halfHeight, float radius);
    static Shape hull(std::span<const Vec3> points);
    static Shape hull(std::shared_ptr<const ConvexHull> hull);
    static Shape mesh(std::vector<Vec3> vertices, std::vector<Triangle> triangles);
    static Shape mesh(std::shared_ptr<const TriangleMesh> mesh);
    static Shape heightfield(int columns, int rows, std::vector<float> heights, Vec3 scale);
    static Shape heightfield(std::shared_ptr<const Heightfield> field);

    ShapeType type() const { return type_; }
    bool convex() const { return type_ != ShapeType::Mesh && type_ != ShapeType::Heightfield; }
    float radius() const { return radius_; }
    Vec3 halfExtents() const { return halfExtents_; }
    float halfHeight() const { return halfHeight_; }
    const ConvexHull *hullData() const { return hull_.get(); }
    const TriangleMesh *meshData() const { return mesh_.get(); }
    const Heightfield *heightfieldData() const { return field_.get(); }

    float margin() const { return type_ == ShapeType::Sphere || type_ == ShapeType::Capsule ? radius_ : 0.0f; }
    Vec3 coreSupport(Vec3 direction) const;
    Vec3 support(Vec3 direction) const;
    Bounds3 localBounds() const;
    Bounds3 bounds(const Pose &pose) const { return transformedBounds(localBounds(), pose); }
    float innerRadius() const;
    MassProperties massProperties(float density) const;
    std::optional<RayHit> rayCast(const Pose &pose, Vec3 origin, Vec3 direction, float maxDistance) const;

private:
    ShapeType type_ = ShapeType::Sphere;
    float radius_ = 0.5f;
    float halfHeight_ = 0;
    Vec3 halfExtents_;
    std::shared_ptr<const ConvexHull> hull_;
    std::shared_ptr<const TriangleMesh> mesh_;
    std::shared_ptr<const Heightfield> field_;
};

std::optional<RayHit> raySphere(Vec3 centre, float radius, Vec3 origin, Vec3 direction, float maxDistance);
std::optional<RayHit> rayCapsule(Vec3 a, Vec3 b, float radius, Vec3 origin, Vec3 direction, float maxDistance);
std::optional<RayHit> rayBox(Vec3 halfExtents, Vec3 origin, Vec3 direction, float maxDistance);
std::optional<RayHit> rayTriangle(Vec3 a, Vec3 b, Vec3 c, Vec3 origin, Vec3 direction, float maxDistance);

}
