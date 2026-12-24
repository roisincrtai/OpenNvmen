#include "scenes.hpp"

#include "processor.hpp"

#include <algorithm>
#include <cmath>

namespace numen::light {

void buildCornell(World &world, const CornellOptions &options) {
    Material white;
    white.colour = {0.725f, 0.71f, 0.68f};
    white.roughness = 0.9f;
    white.specular = 0.2f;
    Material red = white;
    red.colour = {0.63f, 0.065f, 0.05f};
    Material green = white;
    green.colour = {0.14f, 0.45f, 0.091f};
    Material lamp;
    lamp.colour = {0.78f, 0.78f, 0.78f};
    lamp.emission = {17.0f, 12.0f, 4.0f};
    int w = world.addMaterial(white), r = world.addMaterial(red), g = world.addMaterial(green), l = world.addMaterial(lamp);
    auto u = [](int m) { return static_cast<std::uint32_t>(m); };
    Mesh room;
    append(room, quadMesh({-1, 0, 1}, {2, 0, 0}, {0, 0, -2}, u(w)));
    append(room, quadMesh({-1, 2, -1}, {2, 0, 0}, {0, 0, 2}, u(w)));
    append(room, quadMesh({-1, 0, -1}, {2, 0, 0}, {0, 2, 0}, u(w)));
    append(room, quadMesh({-1, 0, 1}, {0, 0, -2}, {0, 2, 0}, u(r)));
    append(room, quadMesh({1, 0, -1}, {0, 0, 2}, {0, 2, 0}, u(g)));
    world.addInstance(world.addMesh(room), Mat4{});
    world.addInstance(world.addMesh(quadMesh({-0.25f, 1.985f, -0.2f}, {0.5f, 0, 0}, {0, 0, 0.4f}, u(l))), Mat4{});
    int box = world.addMesh(boxMesh({-0.3f, 0, -0.3f}, {0.3f, 1, 0.3f}, u(w)));
    world.addInstance(box, Mat4::translation({-0.35f, 0, -0.35f}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, 0.3f)) * Mat4::scale({1, 1.2f, 1}));
    if (options.glass || options.metal) {
        Material glass;
        glass.colour = {1, 1, 1};
        glass.transmission = 1;
        glass.ior = 1.5f;
        glass.roughness = 0;
        Material metal;
        metal.colour = {0.95f, 0.75f, 0.45f};
        metal.metallic = 1;
        metal.roughness = 0.25f;
        int m = world.addMaterial(options.glass ? glass : metal);
        world.addInstance(world.addMesh(sphereMesh({0, 0, 0}, 0.32f, 48, 24, u(m))), Mat4::translation({0.4f, 0.32f, 0.3f}));
    } else {
        world.addInstance(box, Mat4::translation({0.35f, 0, 0.3f}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, -0.3f)) * Mat4::scale({1, 0.6f, 1}));
    }
    world.sky.zenith = {0, 0, 0};
    world.sky.horizon = {0, 0, 0};
    world.sky.ground = {0, 0, 0};
    world.sun.intensity = 0;
    world.points.clear();
    world.camera.position = {0, 1, 3.4f};
    world.camera.target = {0, 1, 0};
    world.camera.up = {0, 1, 0};
    world.camera.verticalFov = 0.75f;
}

}


namespace numen::light {

namespace {

constexpr float kHalfX = 8.0f;
constexpr float kHalfZ = 6.0f;
constexpr float kRoof = 5.6f;
constexpr float kSlab = 0.4f;
constexpr float kOpenX = 3.0f;
constexpr float kOpenZ = 2.5f;
constexpr float kPoolX = 2.2f;
constexpr float kPoolZ = 1.7f;
constexpr float kPoolBottom = -0.42f;
constexpr float kWaterLevel = -0.07f;
constexpr float kCapital = 4.2f;
constexpr float kFresco = 0.05f;

float archTop(const Opening &o, float x) {
    float d = x - o.centre;
    return o.spring + std::sqrt(std::max(0.0f, o.halfWidth * o.halfWidth - d * d));
}

const Opening *openingAt(const std::vector<Opening> &openings, float x) {
    for (const Opening &o : openings)
        if (std::fabs(x - o.centre) < o.halfWidth) return &o;
    return nullptr;
}

float wave(float x, float z, float t) {
    float h = 0;
    const float drops[4][3] = {{-1.1f, 0.6f, 0.0f}, {1.2f, -0.7f, 1.7f}, {0.3f, 0.9f, 3.1f}, {-0.6f, -0.9f, 4.4f}};
    for (const auto &d : drops) {
        float dx = x - d[0], dz = z - d[1];
        float r = std::sqrt(dx * dx + dz * dz);
        float phase = std::fmod(t + d[2], 5.5f);
        float front = phase * 0.9f;
        float envelope = std::exp(-3.0f * (r - front) * (r - front)) * std::exp(-0.35f * phase);
        h += 0.016f * envelope * std::cos(14.0f * (r - front));
    }
    h += 0.003f * std::sin(x * 2.7f + t * 0.8f) * std::sin(z * 3.3f - t * 0.6f);
    return h;
}

enum Paint : int { Red, Ochre, Black, Cream, Green, Blue, PaintCount };

Paint fresco(float x, float y, float length) {
    if (y < 1.0f) {
        if (y > 0.55f && y < 0.85f) {
            int i = static_cast<int>(std::floor(x / kFresco)), r = static_cast<int>(std::floor((y - 0.55f) / kFresco));
            int k = ((i % 12) + 12) % 12;
            bool key = r == 0 || r == 5 || (r == 1 && k == 0) || (r == 4 && k == 6) || (r >= 1 && r <= 4 && (k == 3 || k == 9) && (r == 2 || r == 3)) ||
                       ((r == 2 || r == 3) && (k >= 3 && k <= 9) && (r == 2 ? k <= 5 : k >= 7));
            return key ? Ochre : Black;
        }
        return Black;
    }
    if (y < 4.2f) {
        float bay = 2.0f;
        float u = std::fmod(x + length * 0.5f + 1000 * bay, bay);
        if (u < 0.36f || u > bay - 0.04f) {
            float c = std::fabs(u - 0.16f);
            if (c < 0.03f) return Ochre;
            float leaf = std::fabs(std::fmod(y * 3.0f, 1.0f) - 0.5f);
            return c < 0.12f * (1 - 2 * leaf) && leaf < 0.3f ? Green : Black;
        }
        float px = u - 0.36f, py = y - 1.0f, w = bay - 0.4f, h = 3.2f;
        float edge = std::min(std::min(px, w - px), std::min(py, h - py));
        if (edge < 0.05f) return Black;
        if (edge > 0.12f && edge < 0.17f) return Ochre;
        float mx = px - w * 0.5f, my = py - h * 0.52f;
        float r = std::sqrt(mx * mx + my * my * 0.7f);
        if (r < 0.32f) return r < 0.26f ? Cream : Green;
        return Red;
    }
    if (y < 4.8f) {
        float garland = 4.5f - 0.14f * std::cos(2 * kPi * x / 1.0f);
        if (std::fabs(y - garland) < 0.05f) return Green;
        float bead = std::fmod(x + 1000.5f, 1.0f);
        if (std::fabs(bead - 0.5f) < 0.05f && std::fabs(y - 4.34f) < 0.05f) return Blue;
        if (y < 4.25f || y > 4.75f) return Red;
        return Ochre;
    }
    return y < 4.9f ? Red : Cream;
}

void frescoWall(Mesh &m, Vec3 origin, Vec3 along, Vec3 inward, float length, float top, const std::vector<Opening> &openings, const std::uint32_t *paints) {
    int columns = static_cast<int>(std::round(length / kFresco));
    int rows = static_cast<int>(std::round(top / kFresco));
    Vec3 up{0, 1, 0};
    Vec3 base = origin + inward * 0.012f;
    for (int r = 0; r < rows; ++r) {
        float y0 = static_cast<float>(r) * kFresco, y1 = y0 + kFresco, ym = y0 + 0.5f * kFresco;
        int start = 0;
        int current = -1;
        auto emit = [&](int from, int to, int paint) {
            if (paint < 0 || to <= from) return;
            float x0 = static_cast<float>(from) * kFresco, x1 = static_cast<float>(to) * kFresco;
            addQuad(m, base + along * x0 + up * y0, base + along * x1 + up * y0, base + along * x1 + up * y1, base + along * x0 + up * y1, inward,
                 paints[paint]);
        };
        for (int c = 0; c <= columns; ++c) {
            int paint = -1;
            if (c < columns) {
                float xm = (static_cast<float>(c) + 0.5f) * kFresco;
                const Opening *o = openingAt(openings, xm);
                bool hole = false;
                for (const Opening &q : openings)
                    if (std::fabs(xm - q.centre) < q.halfWidth + 0.06f && ym < archTop(q, std::clamp(xm, q.centre - q.halfWidth, q.centre + q.halfWidth)) + 0.06f)
                        hole = true;
                (void)o;
                paint = hole ? -1 : static_cast<int>(fresco(xm, ym, length));
            }
            if (paint != current) {
                emit(start, c, current);
                start = c;
                current = paint;
            }
        }
    }
}

Mat4 flameTransform(Vec3 at, double seconds, int index) {
    float t = static_cast<float>(seconds) + 1.7f * static_cast<float>(index);
    float flicker = 1.0f + 0.18f * std::sin(t * 9.1f) * std::sin(t * 5.3f + 1.0f) + 0.1f * std::sin(t * 15.7f);
    float sway = 0.12f * std::sin(t * 3.7f);
    return Mat4::translation(at) * Mat4::rotation(Quat::axisAngle({1, 0, 0.4f}, sway)) * Mat4::scale({1, flicker, 1});
}

const Vec3 kBraziers[4] = {{4.3f, 0, 3.4f}, {-4.3f, 0, 3.4f}, {4.3f, 0, -3.4f}, {-4.3f, 0, -3.4f}};
constexpr float kBrazierTop = 1.05f;

}

void addQuad(Mesh &m, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 n, std::uint32_t material) {
    if (dot(cross(b - a, c - a), n) < 0) std::swap(b, d);
    std::uint32_t first = static_cast<std::uint32_t>(m.positions.size());
    m.positions.insert(m.positions.end(), {a, b, c, d});
    m.normals.insert(m.normals.end(), {n, n, n, n});
    m.indices.insert(m.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    m.materials.push_back(material);
    m.materials.push_back(material);
}

Mesh transformedMesh(Mesh m, const Mat4 &x, bool smooth) {
    for (auto &p : m.positions) p = x.transformPoint(p);
    if (smooth) computeNormals(m);
    else
        for (auto &n : m.normals) n = normalize(x.transformDirection(n));
    return m;
}

Mesh torusMesh(float major, float minor, int around, int tube, std::uint32_t material) {
    Mesh m;
    for (int j = 0; j <= tube; ++j) {
        float v = 2 * kPi * static_cast<float>(j) / static_cast<float>(tube);
        for (int i = 0; i <= around; ++i) {
            float u = 2 * kPi * static_cast<float>(i) / static_cast<float>(around);
            Vec3 ring{std::cos(u), 0, std::sin(u)};
            Vec3 n = ring * std::cos(v) + Vec3{0, std::sin(v), 0};
            m.positions.push_back(ring * major + n * minor);
            m.normals.push_back(n);
        }
    }
    auto at = [&](int i, int j) { return static_cast<std::uint32_t>(j * (around + 1) + i); };
    for (int j = 0; j < tube; ++j)
        for (int i = 0; i < around; ++i) {
            m.indices.insert(m.indices.end(), {at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i + 1, j)});
            m.materials.push_back(material);
            m.materials.push_back(material);
        }
    return m;
}

Mesh cylinderMesh(Vec3 base, float bottomRadius, float topRadius, float height, int segments, std::uint32_t material, bool caps) {
    Mesh m;
    float slope = (bottomRadius - topRadius) / height;
    for (int i = 0; i <= segments; ++i) {
        float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(segments);
        Vec3 radial{std::cos(a), 0, std::sin(a)};
        Vec3 n = normalize(Vec3{radial.x, slope, radial.z});
        m.positions.push_back(base + radial * bottomRadius);
        m.normals.push_back(n);
        m.positions.push_back(base + Vec3{0, height, 0} + radial * topRadius);
        m.normals.push_back(n);
    }
    for (int i = 0; i < segments; ++i) {
        std::uint32_t a = static_cast<std::uint32_t>(2 * i), b = a + 1, c = a + 2, d = a + 3;
        m.indices.insert(m.indices.end(), {a, b, d, a, d, c});
        m.materials.push_back(material);
        m.materials.push_back(material);
    }
    if (caps) {
        for (int end = 0; end < 2; ++end) {
            float radius = end == 0 ? bottomRadius : topRadius;
            if (radius <= 0) continue;
            Vec3 n{0, end == 0 ? -1.0f : 1.0f, 0};
            Vec3 centre = base + Vec3{0, end == 0 ? 0.0f : height, 0};
            std::uint32_t first = static_cast<std::uint32_t>(m.positions.size());
            m.positions.push_back(centre);
            m.normals.push_back(n);
            for (int i = 0; i <= segments; ++i) {
                float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(segments);
                m.positions.push_back(centre + Vec3{std::cos(a), 0, std::sin(a)} * radius);
                m.normals.push_back(n);
            }
            for (int i = 0; i < segments; ++i) {
                std::uint32_t a = first + 1 + static_cast<std::uint32_t>(i), b = a + 1;
                if (end == 0) m.indices.insert(m.indices.end(), {first, a, b});
                else m.indices.insert(m.indices.end(), {first, b, a});
                m.materials.push_back(material);
            }
        }
    }
    return m;
}

Mesh flutedColumn(Vec3 base, float radius, float height, int flutes, std::uint32_t material) {
    Mesh m;
    int around = flutes * 6, up = 12;
    for (int j = 0; j <= up; ++j) {
        float v = static_cast<float>(j) / static_cast<float>(up);
        float entasis = 1.0f - 0.14f * v * v + 0.04f * std::sin(kPi * v);
        for (int i = 0; i <= around; ++i) {
            float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(around);
            float flute = 0.5f + 0.5f * std::cos(static_cast<float>(flutes) * a);
            float r = radius * entasis * (1.0f - 0.07f * std::pow(flute, 3.0f));
            m.positions.push_back(base + Vec3{std::cos(a) * r, v * height, std::sin(a) * r});
            m.normals.push_back({std::cos(a), 0, std::sin(a)});
        }
    }
    auto at = [&](int i, int j) { return static_cast<std::uint32_t>(j * (around + 1) + i); };
    for (int j = 0; j < up; ++j)
        for (int i = 0; i < around; ++i) {
            m.indices.insert(m.indices.end(), {at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i + 1, j)});
            m.materials.push_back(material);
            m.materials.push_back(material);
        }
    computeNormals(m);
    return m;
}

Mesh archedWall(Vec3 origin, Vec3 along, Vec3 out, float length, float bottom, float top, float thickness, const std::vector<Opening> &openings,
                std::uint32_t material) {
    Mesh m;
    Vec3 up{0, 1, 0};
    std::vector<float> xs{0, length};
    for (const Opening &o : openings)
        for (int k = 0; k <= 24; ++k) xs.push_back(o.centre - o.halfWidth * std::cos(kPi * static_cast<float>(k) / 24.0f));
    std::sort(xs.begin(), xs.end());
    xs.erase(std::unique(xs.begin(), xs.end(), [](float a, float b) { return std::fabs(a - b) < 1e-4f; }), xs.end());
    Vec3 back = out * thickness;
    auto at = [&](float x, float y) { return origin + along * x + up * y; };
    for (std::size_t i = 0; i + 1 < xs.size(); ++i) {
        float x0 = xs[i], x1 = xs[i + 1], xm = 0.5f * (x0 + x1);
        const Opening *o = openingAt(openings, xm);
        float lo0 = o ? archTop(*o, x0) : bottom, lo1 = o ? archTop(*o, x1) : bottom;
        addQuad(m, at(x0, lo0), at(x1, lo1), at(x1, top), at(x0, top), out * -1.0f, material);
        addQuad(m, at(x0, lo0) + back, at(x1, lo1) + back, at(x1, top) + back, at(x0, top) + back, out, material);
        addQuad(m, at(x0, top), at(x1, top), at(x1, top) + back, at(x0, top) + back, up, material);
        if (o) {
            Vec3 mid = at(xm, 0.5f * (lo0 + lo1));
            Vec3 n = normalize(at(o->centre, o->spring) - mid);
            addQuad(m, at(x0, lo0), at(x1, lo1), at(x1, lo1) + back, at(x0, lo0) + back, n, material);
        } else if (bottom > 0) {
            addQuad(m, at(x0, bottom), at(x1, bottom), at(x1, bottom) + back, at(x0, bottom) + back, up * -1.0f, material);
        }
    }
    for (const Opening &o : openings) {
        for (int side = -1; side <= 1; side += 2) {
            float x = o.centre + static_cast<float>(side) * o.halfWidth;
            Vec3 n = along * static_cast<float>(-side);
            addQuad(m, at(x, bottom), at(x, o.spring), at(x, o.spring) + back, at(x, bottom) + back, n, material);
        }
    }
    return m;
}

Mesh bowlMesh(Vec3 centre, float radius, float depth, int segments, std::uint32_t material) {
    Mesh m;
    int rings = 8;
    for (int j = 0; j <= rings; ++j) {
        float v = static_cast<float>(j) / static_cast<float>(rings);
        float r = radius * std::sin(0.5f * kPi * (0.25f + 0.75f * v));
        float y = -depth * std::cos(0.5f * kPi * v);
        for (int i = 0; i <= segments; ++i) {
            float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(segments);
            m.positions.push_back(centre + Vec3{std::cos(a) * r, y, std::sin(a) * r});
            m.normals.push_back({0, -1, 0});
        }
    }
    auto at = [&](int i, int j) { return static_cast<std::uint32_t>(j * (segments + 1) + i); };
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < segments; ++i) {
            m.indices.insert(m.indices.end(), {at(i, j), at(i + 1, j + 1), at(i, j + 1), at(i, j), at(i + 1, j), at(i + 1, j + 1)});
            m.materials.push_back(material);
            m.materials.push_back(material);
        }
    computeNormals(m);
    append(m, transformedMesh(torusMesh(radius * std::sin(0.5f * kPi), 0.03f, segments, 8, material), Mat4::translation(centre), false));
    return m;
}

Palace buildPalace(World &world) {
    Palace scene;
    auto material = [&](Vec3 colour, float roughness, float metallic = 0, Vec3 emission = {}, float specular = 0.5f) {
        Material m;
        m.colour = colour;
        m.roughness = roughness;
        m.metallic = metallic;
        m.emission = emission;
        m.specular = specular;
        return static_cast<std::uint32_t>(world.addMaterial(m));
    };
    std::uint32_t carrara = material({0.86f, 0.84f, 0.80f}, 0.06f, 0, {}, 0.6f);
    std::uint32_t verde = material({0.10f, 0.22f, 0.16f}, 0.05f, 0, {}, 0.6f);
    std::uint32_t rosso = material({0.42f, 0.10f, 0.07f}, 0.07f, 0, {}, 0.6f);
    std::uint32_t giallo = material({0.78f, 0.60f, 0.30f}, 0.08f, 0, {}, 0.6f);
    std::uint32_t columnMarble = material({0.88f, 0.86f, 0.82f}, 0.18f, 0, {}, 0.5f);
    std::uint32_t plaster = material({0.80f, 0.74f, 0.64f}, 0.85f);
    std::uint32_t ceiling = material({0.42f, 0.16f, 0.10f}, 0.8f);
    std::uint32_t beam = material({0.30f, 0.19f, 0.11f}, 0.6f);
    std::uint32_t gilt = material({1.0f, 0.77f, 0.36f}, 0.22f, 1);
    std::uint32_t bronze = material({0.82f, 0.50f, 0.28f}, 0.32f, 1);
    std::uint32_t mosaic = material({0.08f, 0.30f, 0.38f}, 0.25f);
    std::uint32_t mosaicLight = material({0.55f, 0.75f, 0.72f}, 0.25f);
    std::uint32_t ground = material({0.52f, 0.46f, 0.36f}, 0.9f);
    std::uint32_t cypress = material({0.10f, 0.20f, 0.09f}, 0.8f);
    std::uint32_t tile = material({0.55f, 0.24f, 0.14f}, 0.7f);
    std::uint32_t paints[PaintCount] = {
        material({0.56f, 0.10f, 0.06f}, 0.75f), material({0.80f, 0.58f, 0.20f}, 0.75f), material({0.035f, 0.03f, 0.03f}, 0.5f),
        material({0.86f, 0.80f, 0.66f}, 0.8f), material({0.14f, 0.36f, 0.20f}, 0.75f), material({0.14f, 0.28f, 0.55f}, 0.75f)};
    Material waterMaterial;
    waterMaterial.colour = {0.86f, 0.96f, 0.95f};
    waterMaterial.roughness = 0;
    waterMaterial.transmission = 1;
    waterMaterial.ior = 1.33f;
    waterMaterial.caustics = 1;
    std::uint32_t water = static_cast<std::uint32_t>(world.addMaterial(waterMaterial));

    Mesh hall;
    for (int z = -6; z < 6; ++z)
        for (int x = -8; x < 8; ++x) {
            float fx = static_cast<float>(x), fz = static_cast<float>(z);
            if (fx + 1 > -kPoolX - 0.3f && fx < kPoolX + 0.3f && fz + 1 > -kPoolZ - 0.3f && fz < kPoolZ + 0.3f) {
                for (int k = 0; k < 4; ++k) {
                    float sx = fx + 0.5f * static_cast<float>(k % 2), sz = fz + 0.5f * static_cast<float>(k / 2);
                    bool pool = sx + 0.5f > -kPoolX - 0.25f && sx < kPoolX + 0.25f && sz + 0.5f > -kPoolZ - 0.25f && sz < kPoolZ + 0.25f;
                    if (pool) continue;
                    addQuad(hall, {sx, 0, sz}, {sx + 0.5f, 0, sz}, {sx + 0.5f, 0, sz + 0.5f}, {sx, 0, sz + 0.5f}, {0, 1, 0}, (k % 3 == 0) ? giallo : carrara);
                }
                continue;
            }
            bool border = x == -8 || x == 7 || z == -6 || z == 5;
            bool ring = std::abs(2 * x + 1) <= 9 && std::abs(2 * z + 1) <= 7 && (std::abs(2 * x + 1) == 9 || std::abs(2 * z + 1) == 7);
            std::uint32_t floor = border ? rosso : ring ? verde : ((x + z) % 2 == 0 ? carrara : giallo);
            addQuad(hall, {fx, 0, fz}, {fx + 1, 0, fz}, {fx + 1, 0, fz + 1}, {fx, 0, fz + 1}, {0, 1, 0}, floor);
            if (!border && !ring) {
                float c = 0.5f, r = 0.2f;
                addQuad(hall, {fx + c - r, 0.002f, fz + c}, {fx + c, 0.002f, fz + c - r}, {fx + c + r, 0.002f, fz + c}, {fx + c, 0.002f, fz + c + r}, {0, 1, 0},
                     (x + z) % 2 == 0 ? rosso : verde);
            }
        }
    float rx = kPoolX + 0.25f, rz = kPoolZ + 0.25f;
    append(hall, boxMesh({-rx, -0.02f, -rz}, {rx, 0.07f, -kPoolZ}, carrara));
    append(hall, boxMesh({-rx, -0.02f, kPoolZ}, {rx, 0.07f, rz}, carrara));
    append(hall, boxMesh({-rx, -0.02f, -kPoolZ}, {-kPoolX, 0.07f, kPoolZ}, carrara));
    append(hall, boxMesh({kPoolX, -0.02f, -kPoolZ}, {rx, 0.07f, kPoolZ}, carrara));
    for (int z = 0; z < 17; ++z)
        for (int x = 0; x < 22; ++x) {
            float x0 = -kPoolX + 0.2f * static_cast<float>(x), z0 = -kPoolZ + 0.2f * static_cast<float>(z);
            bool light = (x + z) % 4 == 0 || (std::abs(x - 11) + std::abs(z - 8)) % 5 == 0;
            addQuad(hall, {x0, kPoolBottom, z0}, {x0 + 0.2f, kPoolBottom, z0}, {x0 + 0.2f, kPoolBottom, z0 + 0.2f}, {x0, kPoolBottom, z0 + 0.2f}, {0, 1, 0},
                 light ? mosaicLight : mosaic);
        }
    addQuad(hall, {-kPoolX, kPoolBottom, -kPoolZ}, {kPoolX, kPoolBottom, -kPoolZ}, {kPoolX, 0, -kPoolZ}, {-kPoolX, 0, -kPoolZ}, {0, 0, 1}, mosaic);
    addQuad(hall, {-kPoolX, kPoolBottom, kPoolZ}, {kPoolX, kPoolBottom, kPoolZ}, {kPoolX, 0, kPoolZ}, {-kPoolX, 0, kPoolZ}, {0, 0, -1}, mosaic);
    addQuad(hall, {-kPoolX, kPoolBottom, -kPoolZ}, {-kPoolX, kPoolBottom, kPoolZ}, {-kPoolX, 0, kPoolZ}, {-kPoolX, 0, -kPoolZ}, {1, 0, 0}, mosaic);
    addQuad(hall, {kPoolX, kPoolBottom, -kPoolZ}, {kPoolX, kPoolBottom, kPoolZ}, {kPoolX, 0, kPoolZ}, {kPoolX, 0, -kPoolZ}, {-1, 0, 0}, mosaic);

    std::vector<Opening> back{{8.0f, 1.7f, 3.0f}, {3.0f, 0.55f, 2.0f}, {13.0f, 0.55f, 2.0f}};
    std::vector<Opening> front{{8.0f, 0.95f, 2.4f}};
    std::vector<Opening> sides{{3.0f, 0.6f, 2.1f}, {9.0f, 0.6f, 2.1f}};
    float wall = 0.45f, height = kRoof;
    append(hall, archedWall({-kHalfX, 0, -kHalfZ}, {1, 0, 0}, {0, 0, -1}, 2 * kHalfX, 0, height, wall, back, plaster));
    append(hall, archedWall({-kHalfX, 0, kHalfZ}, {1, 0, 0}, {0, 0, 1}, 2 * kHalfX, 0, height, wall, front, plaster));
    append(hall, archedWall({-kHalfX, 0, -kHalfZ}, {0, 0, 1}, {-1, 0, 0}, 2 * kHalfZ, 0, height, wall, sides, plaster));
    append(hall, archedWall({kHalfX, 0, -kHalfZ}, {0, 0, 1}, {1, 0, 0}, 2 * kHalfZ, 0, height, wall, sides, plaster));
    frescoWall(hall, {-kHalfX, 0, -kHalfZ}, {1, 0, 0}, {0, 0, 1}, 2 * kHalfX, height, back, paints);
    frescoWall(hall, {-kHalfX, 0, kHalfZ}, {1, 0, 0}, {0, 0, -1}, 2 * kHalfX, height, front, paints);
    frescoWall(hall, {-kHalfX, 0, -kHalfZ}, {0, 0, 1}, {1, 0, 0}, 2 * kHalfZ, height, sides, paints);
    frescoWall(hall, {kHalfX, 0, -kHalfZ}, {0, 0, 1}, {-1, 0, 0}, 2 * kHalfZ, height, sides, paints);

    float top = kRoof + kSlab;
    append(hall, boxMesh({-kHalfX - wall, kRoof, -kHalfZ - wall}, {kHalfX + wall, top, -kOpenZ - 0.25f}, ceiling));
    append(hall, boxMesh({-kHalfX - wall, kRoof, kOpenZ + 0.25f}, {kHalfX + wall, top, kHalfZ + wall}, ceiling));
    append(hall, boxMesh({-kHalfX - wall, kRoof, -kOpenZ - 0.25f}, {-kOpenX - 0.25f, top, kOpenZ + 0.25f}, ceiling));
    append(hall, boxMesh({kOpenX + 0.25f, kRoof, -kOpenZ - 0.25f}, {kHalfX + wall, top, kOpenZ + 0.25f}, ceiling));
    for (int i = -7; i <= 7; i += 2) {
        float x = static_cast<float>(i);
        if (std::fabs(x) < kOpenX + 0.3f) {
            append(hall, boxMesh({x - 0.1f, kRoof - 0.22f, -kHalfZ}, {x + 0.1f, kRoof, -kOpenZ - 0.25f}, beam));
            append(hall, boxMesh({x - 0.1f, kRoof - 0.22f, kOpenZ + 0.25f}, {x + 0.1f, kRoof, kHalfZ}, beam));
        } else {
            append(hall, boxMesh({x - 0.1f, kRoof - 0.22f, -kHalfZ}, {x + 0.1f, kRoof, kHalfZ}, beam));
        }
    }
    for (int side = -1; side <= 1; side += 2) {
        float s = static_cast<float>(side);
        Mesh roof;
        float z0 = s * (kOpenZ + 0.25f), z1 = s * (kHalfZ + wall + 0.3f);
        addQuad(roof, {-kHalfX - wall - 0.3f, top, z0}, {kHalfX + wall + 0.3f, top, z0}, {kHalfX + wall + 0.3f, top + 1.1f, z1}, {-kHalfX - wall - 0.3f, top + 1.1f, z1},
             {0, 1, 0}, tile);
        append(hall, roof);
        append(hall, boxMesh({-kOpenX - 0.25f, top, s > 0 ? kOpenZ + 0.1f : -kOpenZ - 0.4f}, {kOpenX + 0.25f, top + 0.18f, s > 0 ? kOpenZ + 0.4f : -kOpenZ - 0.1f}, tile));
    }

    std::vector<Vec3> columnSpots;
    for (int i = 0; i < 4; ++i) {
        float x = -kOpenX + 2.0f * static_cast<float>(i);
        columnSpots.push_back({x, 0, -kOpenZ});
        columnSpots.push_back({x, 0, kOpenZ});
    }
    for (float z : {-kOpenZ / 3, kOpenZ / 3}) {
        columnSpots.push_back({-kOpenX, 0, z * 2});
        columnSpots.push_back({kOpenX, 0, z * 2});
    }
    Mesh column;
    append(column, boxMesh({-0.42f, 0, -0.42f}, {0.42f, 0.22f, 0.42f}, columnMarble));
    append(column, transformedMesh(torusMesh(0.31f, 0.07f, 40, 10, columnMarble), Mat4::translation({0, 0.29f, 0}), false));
    append(column, transformedMesh(torusMesh(0.29f, 0.05f, 40, 10, columnMarble), Mat4::translation({0, 0.39f, 0}), false));
    append(column, flutedColumn({0, 0.36f, 0}, 0.29f, 3.3f, 20, columnMarble));
    append(column, transformedMesh(torusMesh(0.26f, 0.035f, 40, 8, gilt), Mat4::translation({0, 3.66f, 0}), false));
    append(column, cylinderMesh({0, 3.66f, 0}, 0.25f, 0.38f, 0.42f, 40, columnMarble));
    for (int row = 0; row < 2; ++row)
        for (int k = 0; k < 8; ++k) {
            float a = 2 * kPi * (static_cast<float>(k) + 0.5f * static_cast<float>(row)) / 8.0f;
            float y = 3.78f + 0.17f * static_cast<float>(row);
            float r = 0.27f + 0.05f * static_cast<float>(row);
            Mat4 leaf = Mat4::translation({std::cos(a) * r, y, std::sin(a) * r}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, -a)) *
                        Mat4::rotation(Quat::axisAngle({0, 0, 1}, -0.35f)) * Mat4::scale({0.05f, 0.16f, 0.09f});
            append(column, transformedMesh(sphereMesh({0, 0, 0}, 1, 12, 8, columnMarble), leaf));
        }
    for (int k = 0; k < 4; ++k) {
        float a = kPi * 0.25f + kPi * 0.5f * static_cast<float>(k);
        Mat4 volute = Mat4::translation({std::cos(a) * 0.37f, 4.03f, std::sin(a) * 0.37f}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, -a)) *
                      Mat4::rotation(Quat::axisAngle({1, 0, 0}, kPi * 0.5f));
        append(column, transformedMesh(torusMesh(0.06f, 0.025f, 16, 8, gilt), volute, false));
    }
    append(column, boxMesh({-0.44f, 4.08f, -0.44f}, {0.44f, kCapital, 0.44f}, columnMarble));
    int columnMesh = world.addMesh(column);
    for (Vec3 at : columnSpots) world.addInstance(columnMesh, Mat4::translation(at));

    float arcade = 0.5f;
    std::vector<Opening> longArches{{1.0f, 0.62f, 4.42f}, {3.0f, 0.62f, 4.42f}, {5.0f, 0.62f, 4.42f}};
    float span = 2 * kOpenZ / 3;
    std::vector<Opening> shortArches{{span * 0.5f, 0.38f, 4.5f}, {span * 1.5f, 0.38f, 4.5f}, {span * 2.5f, 0.38f, 4.5f}};
    append(hall, archedWall({-kOpenX, kCapital, -kOpenZ - arcade * 0.5f}, {1, 0, 0}, {0, 0, 1}, 2 * kOpenX, kCapital, kRoof, arcade, longArches, plaster));
    append(hall, archedWall({-kOpenX, kCapital, kOpenZ - arcade * 0.5f}, {1, 0, 0}, {0, 0, 1}, 2 * kOpenX, kCapital, kRoof, arcade, longArches, plaster));
    append(hall, archedWall({-kOpenX - arcade * 0.5f, kCapital, -kOpenZ}, {0, 0, 1}, {1, 0, 0}, 2 * kOpenZ, kCapital, kRoof, arcade, shortArches, plaster));
    append(hall, archedWall({kOpenX - arcade * 0.5f, kCapital, -kOpenZ}, {0, 0, 1}, {1, 0, 0}, 2 * kOpenZ, kCapital, kRoof, arcade, shortArches, plaster));

    append(hall, quadMesh({-40, -0.01f, 40}, {80, 0, 0}, {0, 0, -80}, ground));
    for (int i = 0; i < 9; ++i) {
        float x = -9.0f + 2.25f * static_cast<float>(i), z = -10.5f - 1.2f * static_cast<float>(i % 3);
        float h = 4.5f + 1.3f * static_cast<float>((i * 7) % 4);
        append(hall, cylinderMesh({x, 0, z}, 0.65f, 0.0f, h, 18, cypress));
        append(hall, cylinderMesh({x, 0, z}, 0.12f, 0.12f, 0.4f, 8, beam));
    }
    world.addInstance(world.addMesh(hall), Mat4{});

    scene.water = world.addMesh(gridMesh({-kPoolX, kWaterLevel, kPoolZ}, {2 * kPoolX, 0, 0}, {0, 0, -2 * kPoolZ}, scene.columns, scene.rows, water));
    world.addInstance(scene.water, Mat4{});

    Mesh brazier;
    for (int k = 0; k < 3; ++k) {
        float a = 2 * kPi * static_cast<float>(k) / 3.0f;
        Vec3 foot{std::cos(a) * 0.34f, 0, std::sin(a) * 0.34f}, head{std::cos(a) * 0.2f, kBrazierTop - 0.2f, std::sin(a) * 0.2f};
        Vec3 d = head - foot;
        float length = std::sqrt(dot(d, d));
        Vec3 axis = cross(Vec3{0, 1, 0}, d * (1 / length));
        float angle = std::acos(std::clamp(d.y / length, -1.0f, 1.0f));
        append(brazier, transformedMesh(cylinderMesh({0, 0, 0}, 0.028f, 0.022f, length, 10, bronze), Mat4::translation(foot) * Mat4::rotation(Quat::axisAngle(axis, angle)), false));
        append(brazier, sphereMesh(foot, 0.05f, 10, 6, bronze));
    }
    append(brazier, transformedMesh(torusMesh(0.21f, 0.025f, 32, 8, bronze), Mat4::translation({0, kBrazierTop - 0.2f, 0}), false));
    append(brazier, bowlMesh({0, kBrazierTop, 0}, 0.36f, 0.2f, 40, bronze));
    int brazierMesh = world.addMesh(brazier);
    Mesh flame = cylinderMesh({0, 0, 0}, 0.11f, 0.0f, 0.42f, 12, 0, false);
    Material flameMaterial;
    flameMaterial.colour = {1, 1, 1};
    flameMaterial.emission = {28.0f, 12.0f, 3.0f};
    scene.flameMaterial = world.addMaterial(flameMaterial);
    for (auto &m : flame.materials) m = static_cast<std::uint32_t>(scene.flameMaterial);
    int flameMesh = world.addMesh(flame);
    for (int b = 0; b < 4; ++b) {
        world.addInstance(brazierMesh, Mat4::translation(kBraziers[b]));
        Material ember;
        ember.colour = {0.2f, 0.05f, 0.02f};
        ember.roughness = 0.9f;
        ember.emission = {9.0f, 2.6f, 0.5f};
        int emberMaterial = world.addMaterial(ember);
        scene.emberMaterials.push_back(emberMaterial);
        Mesh coals = transformedMesh(sphereMesh({0, 0, 0}, 1, 24, 10, static_cast<std::uint32_t>(emberMaterial)), Mat4::scale({0.3f, 0.07f, 0.3f}));
        scene.embers.push_back(world.addInstance(world.addMesh(coals), Mat4::translation(kBraziers[b] + Vec3{0, kBrazierTop - 0.06f, 0})));
        for (int f = 0; f < 3; ++f) {
            float a = 2 * kPi * static_cast<float>(f) / 3.0f + static_cast<float>(b);
            Vec3 at = kBraziers[b] + Vec3{std::cos(a) * 0.1f, kBrazierTop - 0.03f, std::sin(a) * 0.1f};
            scene.flames.push_back(world.addInstance(flameMesh, flameTransform(at, 0, b * 3 + f)));
        }
    }

    world.sky.zenith = {0.20f, 0.40f, 0.85f};
    world.sky.horizon = {0.70f, 0.78f, 0.90f};
    world.sky.ground = {0.32f, 0.28f, 0.22f};
    world.sky.intensity = 1.0f;
    world.sun.intensity = 3.0f;
    world.sun.angularRadius = 0.035f;
    world.camera.verticalFov = 1.0f;
    world.settings.exposure = 1.5f;
    world.settings.indirectLimit = 4.0f;
    animatePalace(world, scene, 0);
    bakeOpenness(world);
    return scene;
}

void animatePalace(World &world, const Palace &scene, double seconds, bool cameraWalk) {
    float t = static_cast<float>(seconds);
    Mesh moved = world.mesh(scene.water);
    for (auto &p : moved.positions) p.y = kWaterLevel + wave(p.x, p.z, t);
    computeNormals(moved);
    world.updateMesh(scene.water, moved.positions, moved.normals);
    for (std::size_t b = 0; b < scene.embers.size(); ++b) {
        float glow = 1.0f + 0.25f * std::sin(t * 2.3f + 1.9f * static_cast<float>(b)) * std::sin(t * 3.1f + static_cast<float>(b));
        Material ember = world.material(scene.emberMaterials[b]);
        ember.emission = Vec3{9.0f, 2.6f, 0.5f} * glow;
        world.setMaterial(scene.emberMaterials[b], ember);
    }
    for (std::size_t f = 0; f < scene.flames.size(); ++f) {
        int b = static_cast<int>(f / 3);
        float a = 2 * kPi * static_cast<float>(f % 3) / 3.0f + static_cast<float>(b);
        Vec3 at = kBraziers[b] + Vec3{std::cos(a) * 0.1f, kBrazierTop - 0.03f, std::sin(a) * 0.1f};
        world.setTransform(scene.flames[f], flameTransform(at, seconds, static_cast<int>(f)));
    }
    float azimuth = 0.7f + 0.025f * t, elevation = 1.0f + 0.18f * std::sin(t * 0.045f);
    world.sun.direction = {std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth)};
    float warm = std::clamp(1.2f - elevation, 0.0f, 1.0f);
    world.sun.colour = {1.0f, 0.94f - 0.2f * warm, 0.84f - 0.35f * warm};
    if (cameraWalk) {
        float sway = std::sin(t * 0.05f), reach = 0.5f - 0.5f * std::cos(t * 0.031f);
        world.camera.position = {2.4f * sway, 1.62f + 0.04f * std::sin(t * 0.9f), 5.1f - 1.0f * reach};
        world.camera.target = {-0.9f * sway, 1.45f + 0.25f * reach, -3.0f};
    }
}

}
