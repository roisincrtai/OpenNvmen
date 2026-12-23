#include "physics/shapes.hpp"

#include <algorithm>
#include <numeric>
#include <stdexcept>

namespace numen::physics {

TriangleMesh::TriangleMesh(std::vector<Vec3> vertices, std::vector<Triangle> triangles)
    : vertices_(std::move(vertices)), triangles_(std::move(triangles)) {
    if (triangles_.empty()) throw std::invalid_argument("a triangle mesh needs at least one triangle");
    for (const Triangle &t : triangles_)
        for (std::uint32_t i : t)
            if (i >= vertices_.size()) throw std::invalid_argument("a triangle refers to a vertex that does not exist");
    order_.resize(triangles_.size());
    std::iota(order_.begin(), order_.end(), 0);
    nodes_.reserve(triangles_.size() * 2);
    build(0, int(triangles_.size()), 1);
}

std::array<Vec3, 3> TriangleMesh::corners(int triangle) const {
    const Triangle &t = triangles_[std::size_t(triangle)];
    return {vertices_[t[0]], vertices_[t[1]], vertices_[t[2]]};
}

int TriangleMesh::build(int first, int count, int level) {
    depth_ = std::max(depth_, level);
    int index = int(nodes_.size());
    nodes_.push_back({});
    Bounds3 bounds, centres;
    for (int i = first; i < first + count; ++i) {
        auto c = corners(order_[std::size_t(i)]);
        for (Vec3 p : c) bounds.include(p);
        centres.include((c[0] + c[1] + c[2]) / 3.0f);
    }
    nodes_[std::size_t(index)].bounds = bounds;
    if (count <= 4) {
        nodes_[std::size_t(index)].first = first;
        nodes_[std::size_t(index)].count = count;
        return index;
    }
    Vec3 e = centres.extent();
    int axis = e.x >= e.y && e.x >= e.z ? 0 : e.y >= e.z ? 1 : 2;
    int half = count / 2;
    auto key = [&](int t) {
        auto c = corners(t);
        return component(c[0] + c[1] + c[2], axis);
    };
    std::nth_element(order_.begin() + first, order_.begin() + first + half, order_.begin() + first + count,
                     [&](int a, int b) { return key(a) < key(b) || (key(a) == key(b) && a < b); });
    int left = build(first, half, level + 1);
    int right = build(first + half, count - half, level + 1);
    nodes_[std::size_t(index)].left = left;
    nodes_[std::size_t(index)].right = right;
    return index;
}

void TriangleMesh::overlapping(const Bounds3 &region, const std::function<void(int)> &visit) const {
    int stack[128];
    int top = 0;
    stack[top++] = 0;
    while (top > 0) {
        const Node &node = nodes_[std::size_t(stack[--top])];
        if (!node.bounds.overlaps(region)) continue;
        if (node.left < 0) {
            for (int i = node.first; i < node.first + node.count; ++i) {
                int t = order_[std::size_t(i)];
                auto c = corners(t);
                if (joined(boundsOf(c[0], c[1]), boundsOf(c[2], c[2])).overlaps(region)) visit(t);
            }
            continue;
        }
        stack[top++] = node.left;
        stack[top++] = node.right;
    }
}

std::optional<RayHit> TriangleMesh::rayCast(Vec3 origin, Vec3 dir, float maxDistance) const {
    Vec3 inverse = reciprocal(dir);
    std::optional<RayHit> best;
    float limit = maxDistance;
    int stack[128];
    int top = 0;
    stack[top++] = 0;
    while (top > 0) {
        const Node &node = nodes_[std::size_t(stack[--top])];
        if (!slabs(node.bounds, origin, inverse, limit)) continue;
        if (node.left < 0) {
            for (int i = node.first; i < node.first + node.count; ++i) {
                int t = order_[std::size_t(i)];
                auto c = corners(t);
                if (auto hit = rayTriangle(c[0], c[1], c[2], origin, dir, limit)) {
                    hit->feature = t;
                    best = hit;
                    limit = hit->distance;
                }
            }
            continue;
        }
        stack[top++] = node.left;
        stack[top++] = node.right;
    }
    return best;
}

Heightfield::Heightfield(int columns, int rows, std::vector<float> heights, Vec3 scale)
    : columns_(columns), rows_(rows), heights_(std::move(heights)), scale_(scale) {
    if (columns < 2 || rows < 2) throw std::invalid_argument("a heightfield needs at least two columns and two rows");
    if (heights_.size() != std::size_t(columns) * std::size_t(rows)) throw std::invalid_argument("a heightfield needs one height per sample");
    if (!(scale.x > 0 && scale.y > 0 && scale.z > 0)) throw std::invalid_argument("a heightfield needs a positive scale");
    float low = INFINITY, high = -INFINITY;
    for (float h : heights_) {
        low = std::min(low, h);
        high = std::max(high, h);
    }
    bounds_ = {Vec3{0, low * scale.y, 0}, Vec3{float(columns - 1) * scale.x, high * scale.y, float(rows - 1) * scale.z}};
}

std::array<Vec3, 3> Heightfield::corners(int triangle) const {
    int cell = triangle / 2;
    int cx = cell % (columns_ - 1), cz = cell / (columns_ - 1);
    Vec3 p00 = point(cx, cz), p10 = point(cx + 1, cz), p01 = point(cx, cz + 1), p11 = point(cx + 1, cz + 1);
    if (triangle % 2 == 0) return {p00, p01, p11};
    return {p00, p11, p10};
}

void Heightfield::overlapping(const Bounds3 &region, const std::function<void(int)> &visit) const {
    if (!region.overlaps(bounds_)) return;
    int x0 = std::clamp(int(std::floor(region.lower.x / scale_.x)), 0, columns_ - 2);
    int x1 = std::clamp(int(std::floor(region.upper.x / scale_.x)), 0, columns_ - 2);
    int z0 = std::clamp(int(std::floor(region.lower.z / scale_.z)), 0, rows_ - 2);
    int z1 = std::clamp(int(std::floor(region.upper.z / scale_.z)), 0, rows_ - 2);
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            float a = sample(x, z), b = sample(x + 1, z), c = sample(x, z + 1), d = sample(x + 1, z + 1);
            float low = std::min(std::min(a, b), std::min(c, d)), high = std::max(std::max(a, b), std::max(c, d));
            if (high < region.lower.y || low > region.upper.y) continue;
            int cell = z * (columns_ - 1) + x;
            visit(cell * 2);
            visit(cell * 2 + 1);
        }
    }
}

std::optional<RayHit> Heightfield::rayCast(Vec3 origin, Vec3 dir, float maxDistance) const {
    Bounds3 box = expanded(bounds_, 1e-4f);
    auto entry = slabs(box, origin, reciprocal(dir), maxDistance);
    if (!entry) return std::nullopt;
    float t = *entry;
    Vec3 start = origin + dir * t;
    int cx = std::clamp(int(std::floor(start.x / scale_.x)), 0, columns_ - 2);
    int cz = std::clamp(int(std::floor(start.z / scale_.z)), 0, rows_ - 2);
    int stepX = dir.x > 0 ? 1 : -1, stepZ = dir.z > 0 ? 1 : -1;
    float nextX = std::fabs(dir.x) > 1e-12f ? ((float(cx + (stepX > 0 ? 1 : 0)) * scale_.x) - origin.x) / dir.x : INFINITY;
    float nextZ = std::fabs(dir.z) > 1e-12f ? ((float(cz + (stepZ > 0 ? 1 : 0)) * scale_.z) - origin.z) / dir.z : INFINITY;
    float deltaX = std::fabs(dir.x) > 1e-12f ? scale_.x / std::fabs(dir.x) : INFINITY;
    float deltaZ = std::fabs(dir.z) > 1e-12f ? scale_.z / std::fabs(dir.z) : INFINITY;
    for (int guard = 0; guard < (columns_ + rows_) * 2 + 4; ++guard) {
        int cell = cz * (columns_ - 1) + cx;
        std::optional<RayHit> best;
        for (int k = 0; k < 2; ++k) {
            auto c = corners(cell * 2 + k);
            if (auto hit = rayTriangle(c[0], c[1], c[2], origin, dir, best ? best->distance : maxDistance)) {
                hit->feature = cell * 2 + k;
                best = hit;
            }
        }
        if (best) return best;
        if (nextX < nextZ) {
            if (nextX > maxDistance) break;
            cx += stepX;
            nextX += deltaX;
        } else {
            if (nextZ > maxDistance) break;
            cz += stepZ;
            nextZ += deltaZ;
        }
        if (cx < 0 || cz < 0 || cx > columns_ - 2 || cz > rows_ - 2) break;
    }
    return std::nullopt;
}

std::optional<float> Heightfield::heightAt(float x, float z) const {
    float fx = x / scale_.x, fz = z / scale_.z;
    if (fx < 0 || fz < 0 || fx > float(columns_ - 1) || fz > float(rows_ - 1)) return std::nullopt;
    int cx = std::min(int(fx), columns_ - 2), cz = std::min(int(fz), rows_ - 2);
    float u = fx - float(cx), v = fz - float(cz);
    float h00 = sample(cx, cz), h10 = sample(cx + 1, cz), h01 = sample(cx, cz + 1), h11 = sample(cx + 1, cz + 1);
    if (v >= u) return h00 + (h11 - h01) * u + (h01 - h00) * v;
    return h00 + (h10 - h00) * u + (h11 - h10) * v;
}

}
