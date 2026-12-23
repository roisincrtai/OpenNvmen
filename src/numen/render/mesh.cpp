#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace numen::render {

void MeshData::add(const Vertex &v) {
    const float values[kVertexFloats] = {v.position.x, v.position.y, v.position.z, v.normal.x, v.normal.y, v.normal.z,
                                         v.albedo.x, v.albedo.y, v.albedo.z, v.roughness, v.metalness, v.sunlight,
                                         v.occlusion, v.depth};
    vertices.insert(vertices.end(), values, values + kVertexFloats);
    bounds.include(v.position);
}

void MeshData::triangle(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    indices.push_back(a);
    indices.push_back(b);
    indices.push_back(c);
}

Vertex MeshData::vertex(std::size_t index) const {
    const float *f = vertices.data() + index * kVertexFloats;
    Vertex v;
    v.position = {f[0], f[1], f[2]};
    v.normal = {f[3], f[4], f[5]};
    v.albedo = {f[6], f[7], f[8]};
    v.roughness = f[9];
    v.metalness = f[10];
    v.sunlight = f[11];
    v.occlusion = f[12];
    v.depth = f[13];
    return v;
}

void copyVertices(const MeshData &mesh, float *out) { std::copy(mesh.vertices.begin(), mesh.vertices.end(), out); }
void copyIndices(const MeshData &mesh, std::uint32_t *out) { std::copy(mesh.indices.begin(), mesh.indices.end(), out); }

namespace {

void stitch(MeshData &mesh, int columns, int rows) {
    auto base = static_cast<std::uint32_t>(mesh.vertexCount()) - static_cast<std::uint32_t>((columns + 1) * (rows + 1));
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < columns; ++c) {
            auto i = base + static_cast<std::uint32_t>(r * (columns + 1) + c);
            auto w = static_cast<std::uint32_t>(columns + 1);
            mesh.triangle(i, i + w, i + 1);
            mesh.triangle(i + 1, i + w, i + w + 1);
        }
}

}

void append(MeshData &mesh, const MeshData &part, const Transform &transform) {
    auto base = static_cast<std::uint32_t>(mesh.vertexCount());
    Mat4 m = transform.matrix();
    for (std::size_t i = 0; i < part.vertexCount(); ++i) {
        Vertex v = part.vertex(i);
        v.position = m.transformPoint(v.position);
        v.normal = normalize(transform.rotation.rotate(v.normal * Vec3{1 / transform.scale.x, 1 / transform.scale.y, 1 / transform.scale.z}));
        mesh.add(v);
    }
    for (std::uint32_t index : part.indices) mesh.indices.push_back(base + index);
}

namespace {

Vertex solid(Vec3 position, Vec3 normal, Vec3 albedo, float roughness) {
    Vertex v;
    v.position = position;
    v.normal = normal;
    v.albedo = albedo;
    v.roughness = roughness;
    return v;
}

void quad(MeshData &mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal, Vec3 albedo, float roughness) {
    auto i = static_cast<std::uint32_t>(mesh.vertexCount());
    for (Vec3 p : {a, b, c, d}) mesh.add(solid(p, normal, albedo, roughness));
    mesh.triangle(i, i + 1, i + 2);
    mesh.triangle(i, i + 2, i + 3);
}

}

MeshData box(Vec3 size, Vec3 albedo, float roughness) {
    MeshData mesh;
    Vec3 h = size * 0.5f;
    quad(mesh, {h.x, -h.y, -h.z}, {h.x, h.y, -h.z}, {h.x, h.y, h.z}, {h.x, -h.y, h.z}, {1, 0, 0}, albedo, roughness);
    quad(mesh, {-h.x, -h.y, h.z}, {-h.x, h.y, h.z}, {-h.x, h.y, -h.z}, {-h.x, -h.y, -h.z}, {-1, 0, 0}, albedo, roughness);
    quad(mesh, {-h.x, h.y, -h.z}, {-h.x, h.y, h.z}, {h.x, h.y, h.z}, {h.x, h.y, -h.z}, {0, 1, 0}, albedo, roughness);
    quad(mesh, {-h.x, -h.y, h.z}, {-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z}, {h.x, -h.y, h.z}, {0, -1, 0}, albedo, roughness);
    quad(mesh, {-h.x, -h.y, h.z}, {h.x, -h.y, h.z}, {h.x, h.y, h.z}, {-h.x, h.y, h.z}, {0, 0, 1}, albedo, roughness);
    quad(mesh, {h.x, -h.y, -h.z}, {-h.x, -h.y, -h.z}, {-h.x, h.y, -h.z}, {h.x, h.y, -h.z}, {0, 0, -1}, albedo, roughness);
    return mesh;
}

MeshData sphere(float radius, int segments, int rings, Vec3 albedo, float roughness) {
    MeshData mesh;
    segments = std::max(segments, 3);
    rings = std::max(rings, 2);
    for (int r = 0; r <= rings; ++r) {
        float phi = kPi * static_cast<float>(r) / static_cast<float>(rings);
        for (int s = 0; s <= segments; ++s) {
            float theta = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
            Vec3 n{std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta)};
            mesh.add(solid(n * radius, n, albedo, roughness));
        }
    }
    auto w = static_cast<std::uint32_t>(segments + 1);
    for (std::uint32_t r = 0; r < static_cast<std::uint32_t>(rings); ++r)
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) {
            std::uint32_t i = r * w + s;
            mesh.triangle(i, i + 1, i + w);
            mesh.triangle(i + 1, i + w + 1, i + w);
        }
    return mesh;
}

namespace {

MeshData lathe(float bottom, float top, float height, int segments, Vec3 albedo, float roughness) {
    MeshData mesh;
    segments = std::max(segments, 3);
    float slope = (bottom - top) / height;
    for (int s = 0; s <= segments; ++s) {
        float theta = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
        float c = std::cos(theta), n = std::sin(theta);
        Vec3 normal = normalize(Vec3{c, slope, n});
        mesh.add(solid({bottom * c, 0, bottom * n}, normal, albedo, roughness));
        mesh.add(solid({top * c, height, top * n}, normal, albedo, roughness));
    }
    for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) {
        std::uint32_t i = s * 2;
        mesh.triangle(i, i + 1, i + 2);
        mesh.triangle(i + 1, i + 3, i + 2);
    }
    for (int cap = 0; cap < 2; ++cap) {
        float r = cap == 0 ? bottom : top;
        if (r <= 0) continue;
        float y = cap == 0 ? 0 : height;
        Vec3 normal{0, cap == 0 ? -1.0f : 1.0f, 0};
        auto centre = static_cast<std::uint32_t>(mesh.vertexCount());
        mesh.add(solid({0, y, 0}, normal, albedo, roughness));
        for (int s = 0; s <= segments; ++s) {
            float theta = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
            mesh.add(solid({r * std::cos(theta), y, r * std::sin(theta)}, normal, albedo, roughness));
        }
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) mesh.triangle(centre, centre + 1 + s, centre + 2 + s);
    }
    return mesh;
}

}

MeshData cylinder(float radius, float height, int segments, Vec3 albedo, float roughness) {
    return lathe(radius, radius, height, segments, albedo, roughness);
}

MeshData cone(float radius, float height, int segments, Vec3 albedo, float roughness) {
    return lathe(radius, 0, height, segments, albedo, roughness);
}

MeshData plane(Vec2 centre, Vec2 size, int columns, int rows, Vec3 albedo, float roughness) {
    MeshData mesh;
    columns = std::max(columns, 1);
    rows = std::max(rows, 1);
    Vec2 origin = centre - size * 0.5f;
    for (int r = 0; r <= rows; ++r)
        for (int c = 0; c <= columns; ++c) {
            Vertex v;
            v.position = {origin.x + size.x * static_cast<float>(c) / static_cast<float>(columns), 0,
                          origin.y + size.y * static_cast<float>(r) / static_cast<float>(rows)};
            v.albedo = albedo;
            v.roughness = roughness;
            mesh.add(v);
        }
    stitch(mesh, columns, rows);
    return mesh;
}

MeshData terrain(const procedural::Heightfield &field, Vec3 towardSun) {
    MeshData mesh;
    auto light = procedural::sunVisibility(field, towardSun);
    auto open = procedural::occlusion(field, field.spacing * 24);
    mesh.vertices.reserve(field.heights.size() * kVertexFloats);
    for (int r = 0; r < field.rows; ++r)
        for (int c = 0; c < field.columns; ++c) {
            std::size_t i = static_cast<std::size_t>(r) * static_cast<std::size_t>(field.columns) + static_cast<std::size_t>(c);
            Vertex v;
            v.position = field.position(c, r);
            v.normal = field.normal(c, r);
            v.albedo = {1, 1, 1};
            v.roughness = 0.85f;
            v.sunlight = light[i];
            v.occlusion = open[i];
            mesh.add(v);
        }
    stitch(mesh, field.columns - 1, field.rows - 1);
    return mesh;
}

std::vector<MeshData> terrainTiles(const procedural::Heightfield &field, Vec3 towardSun, int tiles) {
    tiles = std::clamp(tiles, 1, std::max(std::min(field.columns, field.rows) - 1, 1));
    auto light = procedural::sunVisibility(field, towardSun);
    auto open = procedural::occlusion(field, field.spacing * 24);
    std::vector<MeshData> out;
    auto edge = [](int n, int tiles, int k) { return (n - 1) * k / tiles; };
    for (int tr = 0; tr < tiles; ++tr)
        for (int tc = 0; tc < tiles; ++tc) {
            int c0 = edge(field.columns, tiles, tc), c1 = edge(field.columns, tiles, tc + 1);
            int r0 = edge(field.rows, tiles, tr), r1 = edge(field.rows, tiles, tr + 1);
            MeshData mesh;
            mesh.vertices.reserve(static_cast<std::size_t>((c1 - c0 + 1) * (r1 - r0 + 1)) * kVertexFloats);
            for (int r = r0; r <= r1; ++r)
                for (int c = c0; c <= c1; ++c) {
                    std::size_t i = static_cast<std::size_t>(r) * static_cast<std::size_t>(field.columns) + static_cast<std::size_t>(c);
                    Vertex v;
                    v.position = field.position(c, r);
                    v.normal = field.normal(c, r);
                    v.albedo = {1, 1, 1};
                    v.roughness = 0.85f;
                    v.sunlight = light[i];
                    v.occlusion = open[i];
                    mesh.add(v);
                }
            stitch(mesh, c1 - c0, r1 - r0);
            out.push_back(std::move(mesh));
        }
    return out;
}

MeshData water(const procedural::Heightfield *floor, float level, Vec2 centre, Vec2 size, int columns, int rows, Vec3 towardSun) {
    MeshData mesh;
    columns = std::max(columns, 1);
    rows = std::max(rows, 1);
    Vec2 origin = centre - size * 0.5f;
    for (int r = 0; r <= rows; ++r)
        for (int c = 0; c <= columns; ++c) {
            Vertex v;
            v.position = {origin.x + size.x * static_cast<float>(c) / static_cast<float>(columns), level,
                          origin.y + size.y * static_cast<float>(r) / static_cast<float>(rows)};
            v.albedo = {1, 1, 1};
            v.roughness = 0.05f;
            if (floor) {
                Vec2 xz{v.position.x, v.position.z};
                v.depth = level - floor->sample(xz);
                v.sunlight = procedural::sunVisibility(*floor, v.position + Vec3{0, 0.3f, 0}, towardSun);
            } else {
                v.depth = 1000;
            }
            mesh.add(v);
        }
    stitch(mesh, columns, rows);
    return mesh;
}

MeshData ocean(float spacing, float radius, int segments, float growth) {
    MeshData mesh;
    segments = std::max(segments, 8);
    Vertex centre;
    centre.albedo = {1, 1, 1};
    centre.roughness = 0.05f;
    centre.depth = 1000;
    mesh.add(centre);
    float r = spacing;
    float step = spacing;
    int ring = 0;
    while (true) {
        for (int s = 0; s < segments; ++s) {
            float angle = 2 * kPi * (static_cast<float>(s) + (ring % 2 ? 0.5f : 0.0f)) / static_cast<float>(segments);
            Vertex v = centre;
            v.position = {r * std::cos(angle), 0, r * std::sin(angle)};
            mesh.add(v);
        }
        auto n = static_cast<std::uint32_t>(segments);
        if (ring == 0) {
            for (std::uint32_t s = 0; s < n; ++s) mesh.triangle(0, 1 + (s + 1) % n, 1 + s);
        } else {
            auto inner = 1 + static_cast<std::uint32_t>(ring - 1) * n, outer = inner + n;
            for (std::uint32_t s = 0; s < n; ++s) {
                std::uint32_t a = inner + s, b = inner + (s + 1) % n, c = outer + s, d = outer + (s + 1) % n;
                if (ring % 2) {
                    mesh.triangle(a, b, c);
                    mesh.triangle(b, d, c);
                } else {
                    mesh.triangle(a, d, c);
                    mesh.triangle(a, b, d);
                }
            }
        }
        if (r >= radius) break;
        ++ring;
        float around = 2 * kPi * r / static_cast<float>(segments);
        step = std::max(step, std::min(around, step * growth));
        r = std::min(r + step, radius);
    }
    return mesh;
}

}
