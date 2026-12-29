#include "mesh.hpp"

#include <algorithm>
#include <cmath>

namespace nvmen::render {

void MeshData::add(const Vertex &v) {
    const float values[kVertexFloats] = {v.position.x, v.position.y, v.position.z, v.normal.x, v.normal.y, v.normal.z,
                                         v.albedo.x, v.albedo.y, v.albedo.z, v.roughness, v.metalness, v.sunlight,
                                         v.occlusion, v.depth};
    bool carries = !surface.empty() || v.tangent.w != 0 || v.uv.x != 0 || v.uv.y != 0;
    if (carries) surface.resize(vertexCount() * kSurfaceFloats, 0.0f);
    vertices.insert(vertices.end(), values, values + kVertexFloats);
    if (carries) {
        const float extra[kSurfaceFloats] = {v.uv.x, v.uv.y, v.tangent.x, v.tangent.y, v.tangent.z, v.tangent.w};
        surface.insert(surface.end(), extra, extra + kSurfaceFloats);
    }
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
    if (hasSurface()) {
        const float *e = surface.data() + index * kSurfaceFloats;
        v.uv = {e[0], e[1]};
        v.tangent = {e[2], e[3], e[4], e[5]};
    }
    return v;
}

void copyVertices(const MeshData &mesh, float *out) { std::copy(mesh.vertices.begin(), mesh.vertices.end(), out); }
void copySurface(const MeshData &mesh, float *out) { std::copy(mesh.surface.begin(), mesh.surface.end(), out); }
void copyIndices(const MeshData &mesh, std::uint32_t *out) { std::copy(mesh.indices.begin(), mesh.indices.end(), out); }

namespace {

Vec3 position(const MeshData &mesh, std::size_t i) {
    const float *f = mesh.vertices.data() + i * kVertexFloats;
    return {f[0], f[1], f[2]};
}

Vec3 normalOf(const MeshData &mesh, std::size_t i) {
    const float *f = mesh.vertices.data() + i * kVertexFloats + 3;
    return {f[0], f[1], f[2]};
}

Vec3 perpendicular(Vec3 n) {
    Vec3 axis = std::fabs(n.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
    return normalize(axis - n * dot(n, axis));
}

}

void computeTangents(MeshData &mesh) {
    std::size_t count = mesh.vertexCount();
    if (count == 0) return;
    if (!mesh.hasSurface()) mesh.surface.assign(count * kSurfaceFloats, 0.0f);
    std::vector<Vec3> along(count), across(count);
    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        std::uint32_t k[3] = {mesh.indices[t], mesh.indices[t + 1], mesh.indices[t + 2]};
        if (k[0] >= count || k[1] >= count || k[2] >= count) continue;
        Vec3 p0 = position(mesh, k[0]), p1 = position(mesh, k[1]), p2 = position(mesh, k[2]);
        const float *u0 = mesh.surface.data() + k[0] * kSurfaceFloats;
        const float *u1 = mesh.surface.data() + k[1] * kSurfaceFloats;
        const float *u2 = mesh.surface.data() + k[2] * kSurfaceFloats;
        Vec3 e1 = p1 - p0, e2 = p2 - p0;
        float s1 = u1[0] - u0[0], t1 = u1[1] - u0[1], s2 = u2[0] - u0[0], t2 = u2[1] - u0[1];
        float det = s1 * t2 - s2 * t1;
        if (std::fabs(det) < 1e-12f) continue;
        float r = 1 / det;
        Vec3 sdir = (e1 * t2 - e2 * t1) * r;
        Vec3 tdir = (e2 * s1 - e1 * s2) * r;
        for (std::uint32_t i : k) {
            along[i] += sdir;
            across[i] += tdir;
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        Vec3 n = normalOf(mesh, i);
        float nl = length(n);
        n = nl > 0 ? n / nl : Vec3{0, 1, 0};
        Vec3 t = along[i] - n * dot(n, along[i]);
        float tl = length(t);
        t = tl > 1e-8f ? t / tl : perpendicular(n);
        float w = dot(cross(n, t), across[i]) < 0 ? -1.0f : 1.0f;
        float *e = mesh.surface.data() + i * kSurfaceFloats;
        e[2] = t.x;
        e[3] = t.y;
        e[4] = t.z;
        e[5] = w;
    }
}

void projectSurface(MeshData &mesh, Projection projection, float tilesPerMetre) {
    std::size_t count = mesh.vertexCount();
    if (count == 0) return;
    mesh.surface.assign(count * kSurfaceFloats, 0.0f);
    Vec3 centre = mesh.bounds.empty() ? Vec3{} : mesh.bounds.centre();
    float reach = mesh.bounds.empty() ? 1.0f : std::max(length(mesh.bounds.extent()) * 0.5f, 1e-3f);
    for (std::size_t i = 0; i < count; ++i) {
        Vec3 p = position(mesh, i), n = normalOf(mesh, i);
        Vec2 uv;
        switch (projection) {
        case Projection::Planar:
            uv = {p.x, p.z};
            break;
        case Projection::Box: {
            float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
            if (ax >= ay && ax >= az) uv = {n.x >= 0 ? -p.z : p.z, -p.y};
            else if (ay >= az) uv = {p.x, n.y >= 0 ? p.z : -p.z};
            else uv = {n.z >= 0 ? p.x : -p.x, -p.y};
            break;
        }
        case Projection::Cylindrical: {
            Vec3 d = p - centre;
            float radius = std::max(std::sqrt(d.x * d.x + d.z * d.z), 1e-3f);
            uv = {std::atan2(d.z, d.x) * radius, -p.y};
            break;
        }
        case Projection::Spherical: {
            Vec3 d = normalize(p - centre);
            uv = {std::atan2(d.z, d.x) * reach, std::acos(std::clamp(d.y, -1.0f, 1.0f)) * reach};
            break;
        }
        }
        float *e = mesh.surface.data() + i * kSurfaceFloats;
        e[0] = uv.x * tilesPerMetre;
        e[1] = uv.y * tilesPerMetre;
    }
    computeTangents(mesh);
}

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
        if (v.tangent.w != 0) {
            Vec3 t = normalize(transform.rotation.rotate(Vec3{v.tangent.x, v.tangent.y, v.tangent.z} * transform.scale));
            float flip = transform.scale.x * transform.scale.y * transform.scale.z < 0 ? -1.0f : 1.0f;
            v.tangent = {t.x, t.y, t.z, v.tangent.w * flip};
        }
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

Vertex surfaced(Vec3 position, Vec3 normal, Vec3 albedo, float roughness, Vec2 uv, Vec3 tangent) {
    Vertex v = solid(position, normal, albedo, roughness);
    v.uv = uv;
    v.tangent = {tangent.x, tangent.y, tangent.z, 1};
    return v;
}

void quad(MeshData &mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 normal, Vec3 albedo, float roughness) {
    auto i = static_cast<std::uint32_t>(mesh.vertexCount());
    Vec3 across = d - a, upward = b - a;
    float width = length(across), height = length(upward);
    Vec3 tangent = width > 0 ? across / width : Vec3{1, 0, 0};
    Vec3 bitangent = cross(normal, tangent);
    float sign = dot(bitangent, upward) >= 0 ? 1.0f : -1.0f;
    const Vec2 uvs[4] = {{0, height}, {0, 0}, {width, 0}, {width, height}};
    const Vec3 corners[4] = {a, b, c, d};
    for (int k = 0; k < 4; ++k) {
        Vertex v = surfaced(corners[k], normal, albedo, roughness, uvs[k], tangent);
        v.tangent.w = -sign;
        mesh.add(v);
    }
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
            Vec3 tangent{-std::sin(theta), 0, std::cos(theta)};
            Vertex v = surfaced(n * radius, n, albedo, roughness, {theta * radius, phi * radius}, tangent);
            v.tangent.w = 1;
            mesh.add(v);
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
        Vec3 tangent{-n, 0, c};
        float around = theta * std::max(bottom, top);
        float side = std::sqrt(height * height + (bottom - top) * (bottom - top));
        mesh.add(surfaced({bottom * c, 0, bottom * n}, normal, albedo, roughness, {around, side}, tangent));
        mesh.add(surfaced({top * c, height, top * n}, normal, albedo, roughness, {around, 0}, tangent));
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
        mesh.add(surfaced({0, y, 0}, normal, albedo, roughness, {0, 0}, {1, 0, 0}));
        for (int s = 0; s <= segments; ++s) {
            float theta = 2 * kPi * static_cast<float>(s) / static_cast<float>(segments);
            Vec3 at{r * std::cos(theta), y, r * std::sin(theta)};
            mesh.add(surfaced(at, normal, albedo, roughness, {at.x, cap == 0 ? at.z : -at.z}, {1, 0, 0}));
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
            v.uv = {v.position.x - origin.x, v.position.z - origin.y};
            v.tangent = {1, 0, 0, -1};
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

std::vector<MeshData> terrainTiles(const procedural::Heightfield &field, Vec3 towardSun, int tiles) { return terrainTiles(field, towardSun, tiles, 1, 0); }

std::vector<MeshData> terrainTiles(const procedural::Heightfield &field, Vec3 towardSun, int tiles, int step, float skirt) {
    step = std::max(step, 1);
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
            const int across = (c1 - c0 + step - 1) / step, down = (r1 - r0 + step - 1) / step, rim = skirt > 0 ? 1 : 0;
            mesh.vertices.reserve(static_cast<std::size_t>((across + 1 + rim * 2) * (down + 1 + rim * 2)) * kVertexFloats);
            for (int b = -rim; b <= down + rim; ++b)
                for (int a = -rim; a <= across + rim; ++a) {
                    const int c = std::clamp(c0 + a * step, c0, c1), r = std::clamp(r0 + b * step, r0, r1);
                    std::size_t i = static_cast<std::size_t>(r) * static_cast<std::size_t>(field.columns) + static_cast<std::size_t>(c);
                    Vertex v;
                    v.position = field.position(c, r);
                    if (a < 0 || b < 0 || a > across || b > down) v.position.y -= skirt;
                    v.normal = field.normal(c, r);
                    v.albedo = {1, 1, 1};
                    v.roughness = 0.85f;
                    v.sunlight = light[i];
                    v.occlusion = open[i];
                    mesh.add(v);
                }
            stitch(mesh, across + rim * 2, down + rim * 2);
            out.push_back(std::move(mesh));
        }
    return out;
}

MeshData water(const procedural::Heightfield *floor, float level, Vec2 centre, Vec2 size, int columns, int rows, Vec3 towardSun) {
    MeshData mesh;
    columns = std::max(columns, 1);
    rows = std::max(rows, 1);
    Vec2 origin = centre - size * 0.5f;
    const float top = floor ? floor->bounds().upper.y : 0;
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
                v.sunlight = procedural::sunVisibility(*floor, v.position + Vec3{0, 0.3f, 0}, towardSun, 0.06f, top);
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
