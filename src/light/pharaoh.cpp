#include "scenes.hpp"

#include "processor.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

namespace numen::light {

namespace {

constexpr float kTerrace = 2.4f;
constexpr float kHallFront = -7.0f;
constexpr float kHallBack = -40.0f;
constexpr float kHallSide = 16.0f;
constexpr float kAisleRoof = kTerrace + 10.8f;
constexpr float kNaveRoof = kTerrace + 14.0f;
constexpr float kCell = 0.06f;
constexpr float kPoolInner = 0.6f;
constexpr float kPoolOuter = 2.0f;
constexpr float kPoolNear = -13.5f;
constexpr float kPoolFar = -33.5f;
constexpr float kWater = kTerrace - 0.08f;
const float kRows[6] = {-11.0f, -16.0f, -21.0f, -26.0f, -31.0f, -36.0f};

using Pattern = std::function<int(float, float)>;

std::uint32_t hashOf(int a, int b) {
    std::uint32_t h = static_cast<std::uint32_t>(a) * 73856093u ^ static_cast<std::uint32_t>(b) * 19349663u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return h;
}

float noise(float x, float z) {
    return std::sin(x * 0.071f + 1.3f) * std::cos(z * 0.053f) + 0.5f * std::sin(x * 0.17f - z * 0.11f + 0.7f) +
           0.25f * std::sin(x * 0.41f + z * 0.37f);
}

Mesh frustum(Vec3 base, float w0, float d0, float w1, float d1, float height, float lean, std::uint32_t material) {
    Mesh m;
    Vec3 b[4] = {base + Vec3{-w0, 0, -d0}, base + Vec3{w0, 0, -d0}, base + Vec3{w0, 0, d0}, base + Vec3{-w0, 0, d0}};
    Vec3 top = base + Vec3{0, height, -lean};
    Vec3 t[4] = {top + Vec3{-w1, 0, -d1}, top + Vec3{w1, 0, -d1}, top + Vec3{w1, 0, d1}, top + Vec3{-w1, 0, d1}};
    for (int i = 0; i < 4; ++i) {
        int j = (i + 1) % 4;
        Vec3 n = normalize(cross(b[j] - b[i], t[i] - b[i]));
        Vec3 centre = (b[i] + b[j] + t[i] + t[j]) * 0.25f;
        Vec3 middle = (base + top) * 0.5f;
        if (dot(n, centre - middle) < 0) n = n * -1.0f;
        addQuad(m, b[i], b[j], t[j], t[i], n, material);
    }
    addQuad(m, t[0], t[1], t[2], t[3], {0, 1, 0}, material);
    addQuad(m, b[0], b[1], b[2], b[3], {0, -1, 0}, material);
    return m;
}

void paint(Mesh &m, Vec3 origin, Vec3 along, Vec3 up, Vec3 out, float width, float height, float cell, float raise, const Pattern &pattern,
           const std::vector<std::uint32_t> &palette) {
    int columns = static_cast<int>(std::round(width / cell)), rows = static_cast<int>(std::round(height / cell));
    float lift = raise > 0 ? raise : 0.012f;
    for (int r = 0; r < rows; ++r) {
        float y0 = static_cast<float>(r) * cell, y1 = y0 + cell, ym = y0 + 0.5f * cell;
        int start = 0, current = -1;
        auto emit = [&](int from, int to, int paintIndex) {
            if (paintIndex < 0 || to <= from) return;
            float x0 = static_cast<float>(from) * cell, x1 = static_cast<float>(to) * cell;
            std::uint32_t material = palette[static_cast<std::size_t>(paintIndex)];
            Vec3 a = origin + along * x0 + up * y0, b = origin + along * x1 + up * y0, c = origin + along * x1 + up * y1, d = origin + along * x0 + up * y1;
            Vec3 o = out * lift;
            addQuad(m, a + o, b + o, c + o, d + o, out, material);
            if (raise > 0) {
                addQuad(m, a, b, b + o, a + o, up * -1.0f, material);
                addQuad(m, d, c, c + o, d + o, up, material);
                addQuad(m, a, d, d + o, a + o, along * -1.0f, material);
                addQuad(m, b, c, c + o, b + o, along, material);
            }
        };
        for (int c = 0; c <= columns; ++c) {
            int value = c < columns ? pattern((static_cast<float>(c) + 0.5f) * cell, ym) : -1;
            if (value != current) {
                emit(start, c, current);
                start = c;
                current = value;
            }
        }
    }
}

enum Paint : int { Background, Skin, Linen, Wig, Collar, Staff, Red, Blue, Green, Black, Ochre, PaintCount };

int figure(float fx, float fy) {
    if (fy < 0 || fy > 1) return -1;
    if (fy < 0.04f && fx > -0.1f && fx < 0.12f) return Skin;
    if (fy < 0.45f) {
        if (std::fabs(fx - 0.05f) < 0.032f) return Skin;
        if (std::fabs(fx + 0.06f - (0.45f - fy) * 0.18f) < 0.032f) return Skin;
    }
    if (fx > -0.25f && fx < -0.225f && fy < 0.95f) return Staff;
    if (fy >= 0.42f && fy < 0.58f && std::fabs(fx) < 0.07f + (0.58f - fy) * 0.4f) return Linen;
    if (fy >= 0.76f && fy < 0.82f && std::fabs(fx) < 0.115f) return Collar;
    if (fy >= 0.58f && fy < 0.80f && std::fabs(fx) < 0.06f + (fy - 0.58f) * 0.25f) return Skin;
    if (fx > 0.1f && fx < 0.135f && fy > 0.5f && fy < 0.78f) return Skin;
    if (fx > -0.25f && fx < -0.08f && fy > 0.65f && fy < 0.70f) return Skin;
    if (fy >= 0.80f && fy < 0.86f && std::fabs(fx) < 0.03f) return Skin;
    float hx = (fx - 0.01f) / 0.055f, hy = (fy - 0.91f) / 0.06f;
    if (hx * hx + hy * hy < 1) return fx < -0.005f && fy > 0.89f ? Wig : Skin;
    if (fy > 0.86f && fy < 1.0f && fx > -0.075f && fx < 0.0f) return Wig;
    return -1;
}

int glyph(float x, float y, std::uint32_t h) {
    float dx = x - 0.5f, dy = y - 0.5f;
    switch (h % 5) {
    case 0: return dx * dx + dy * dy < 0.09f ? Red : -1;
    case 1: return std::fabs(dy - 0.1f * std::sin(x * 25.0f)) < 0.07f ? Blue : -1;
    case 2: return (std::fabs(dx) < 0.07f && y > 0.15f && y < 0.8f) || (y > 0.7f && y < 0.9f && dx > 0 && dx < 0.2f) ? Green : -1;
    case 3: {
        float e = (dx / 0.4f) * (dx / 0.4f) + (dy / 0.2f) * (dy / 0.2f);
        return (e > 0.55f && e < 1) || dx * dx + dy * dy < 0.012f ? Black : -1;
    }
    default: {
        float bx = (x - 0.45f) / 0.25f, by = (y - 0.45f) / 0.18f;
        float hx = x - 0.7f, hy = y - 0.68f;
        return bx * bx + by * by < 1 || hx * hx + hy * hy < 0.01f || (std::fabs(x - 0.45f) < 0.04f && y < 0.3f) ? Black : -1;
    }
    }
}

int hallWall(float u, float y) {
    if (y < 0.9f) return Red;
    if (y < 1.0f) return Black;
    if (y > 8.8f) {
        float lu = std::fmod(u, 0.45f);
        int k = static_cast<int>(u / 0.45f);
        float off = (lu - 0.225f) / 0.16f;
        if (std::fabs(off) < 1 && y < 9.9f + 0.25f * std::sqrt(std::max(0.0f, 1 - off * off))) {
            if (std::fabs(off) < 0.3f) return Green;
            return k % 2 == 0 ? Red : Blue;
        }
        return y > 10.4f ? Ochre : Background;
    }
    float local = y - 1.0f;
    int band = static_cast<int>(local / 2.6f);
    float within = local - static_cast<float>(band) * 2.6f;
    if (within > 2.4f) {
        int stripe = static_cast<int>((within - 2.4f) / 0.05f);
        const int colours[4] = {Blue, Red, Green, Ochre};
        return colours[stripe % 4];
    }
    float lu = std::fmod(u, 1.8f);
    if (lu > 1.35f && lu < 1.65f) {
        int row = static_cast<int>(within / 0.3f);
        int column = static_cast<int>(u / 1.8f);
        int g = glyph((lu - 1.35f) / 0.3f, (within - static_cast<float>(row) * 0.3f) / 0.3f, hashOf(column * 7 + band, row));
        return g >= 0 ? g : Background;
    }
    int f = figure((lu - 0.7f) / 2.2f * ((static_cast<int>(u / 1.8f) % 2 == 0) ? 1.0f : -1.0f), within / 2.2f);
    return f >= 0 ? f : Background;
}

int stars(float u, float v) {
    float cu = std::fmod(u, 0.7f) - 0.35f, cv = std::fmod(v, 0.7f) - 0.35f;
    if ((static_cast<int>(u / 0.7f) + static_cast<int>(v / 0.7f)) % 2 == 1) {
        cu = std::fmod(u + 0.35f, 0.7f) - 0.35f;
    }
    float a = std::fabs(cu), b = std::fabs(cv);
    bool star = (a < 0.03f && b < 0.12f) || (b < 0.03f && a < 0.12f) || a + b < 0.07f;
    return star ? Ochre : Blue;
}

Mesh papyrusColumn(float radius, float height, bool open, const std::uint32_t *paints, std::uint32_t stone) {
    Mesh m;
    int around = 64, stems = 8;
    float capital = open ? 0.22f : 0.16f;
    float shaft = height * (1 - capital);
    std::vector<float> ys;
    int rings = 28;
    for (int j = 0; j <= rings; ++j) ys.push_back(height * static_cast<float>(j) / static_cast<float>(rings));
    auto radiusAt = [&](float y, float a) {
        float lobe = 0.86f + 0.14f * std::fabs(std::cos(static_cast<float>(stems) * a * 0.5f));
        float r = radius;
        if (y < 0.06f * height) r *= 0.82f + 0.18f * (y / (0.06f * height));
        if (y > shaft) {
            float k = (y - shaft) / (height - shaft);
            r *= open ? 1.0f + 0.85f * std::sin(k * kPi * 0.5f) : 1.0f + 0.35f * std::sin(k * kPi) - 0.25f * k * k;
            lobe = 0.93f + 0.07f * std::fabs(std::cos(static_cast<float>(stems * 2) * a * 0.5f));
        }
        return r * lobe;
    };
    for (int j = 0; j <= rings; ++j)
        for (int i = 0; i <= around; ++i) {
            float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(around);
            float r = radiusAt(ys[static_cast<std::size_t>(j)], a);
            m.positions.push_back({std::cos(a) * r, ys[static_cast<std::size_t>(j)], std::sin(a) * r});
            m.normals.push_back({std::cos(a), 0, std::sin(a)});
        }
    auto at = [&](int i, int j) { return static_cast<std::uint32_t>(j * (around + 1) + i); };
    for (int j = 0; j < rings; ++j) {
        float y = 0.5f * (ys[static_cast<std::size_t>(j)] + ys[static_cast<std::size_t>(j + 1)]);
        for (int i = 0; i < around; ++i) {
            std::uint32_t material = stone;
            float k = (y - shaft) / (height - shaft);
            if (y > shaft) {
                int petal = (i * 2 / (around / stems)) % 3;
                material = k < 0.15f ? paints[Ochre] : petal == 0 ? paints[Green] : petal == 1 ? paints[Blue] : paints[Red];
                if (k > 0.85f) material = paints[Ochre];
            } else if (y > shaft - 1.2f) {
                int band = static_cast<int>((shaft - y) / 0.2f);
                material = band % 2 == 0 ? paints[Blue] : paints[Red];
            } else if (y > shaft - 4.0f) {
                material = (i / 4) % 2 == 0 ? paints[Background] : stone;
            }
            m.indices.insert(m.indices.end(), {at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i + 1, j)});
            m.materials.push_back(material);
            m.materials.push_back(material);
        }
    }
    computeNormals(m);
    float top = radiusAt(height, 0) * (open ? 0.75f : 0.8f);
    append(m, boxMesh({-top, height, -top}, {top, height + 0.7f, top}, stone));
    return m;
}

Mesh seatedColossus(std::uint32_t stone, std::uint32_t paint) {
    Mesh m;
    append(m, boxMesh({-1.8f, 0, -2.4f}, {1.8f, 3.6f, 1.6f}, stone));
    append(m, boxMesh({-1.8f, 3.6f, -2.4f}, {1.8f, 6.0f, -1.6f}, stone));
    for (int side = -1; side <= 1; side += 2) {
        float x = 0.62f * static_cast<float>(side);
        append(m, boxMesh({x - 0.52f, 0, 1.6f}, {x + 0.52f, 3.4f, 2.5f}, stone));
        append(m, boxMesh({x - 0.55f, 0, 2.5f}, {x + 0.55f, 0.35f, 3.4f}, stone));
        append(m, boxMesh({x - 0.56f, 3.3f, -1.0f}, {x + 0.56f, 4.2f, 2.6f}, stone));
        append(m, boxMesh({1.15f * static_cast<float>(side) - 0.3f, 4.2f, 0.4f}, {1.15f * static_cast<float>(side) + 0.3f, 4.6f, 2.5f}, stone));
        append(m, boxMesh({1.15f * static_cast<float>(side) - 0.28f, 4.4f, -0.6f}, {1.15f * static_cast<float>(side) + 0.28f, 7.0f, 0.4f}, stone));
    }
    append(m, frustum({0, 4.2f, -0.3f}, 0.95f, 0.75f, 1.35f, 0.6f, 3.2f, 0.0f, stone));
    append(m, boxMesh({-1.0f, 5.6f, 0.25f}, {1.0f, 6.9f, 0.4f}, paint));
    append(m, transformedMesh(sphereMesh({0, 0, 0}, 1, 24, 14, stone), Mat4::translation({0, 8.3f, 0.05f}) * Mat4::scale({0.62f, 0.78f, 0.7f})));
    append(m, frustum({0, 7.35f, -0.25f}, 1.05f, 0.45f, 0.62f, 0.55f, 1.6f, 0.0f, paint));
    append(m, boxMesh({-0.13f, 7.15f, 0.55f}, {0.13f, 7.75f, 0.75f}, stone));
    append(m, cylinderMesh({0, 8.9f, -0.05f}, 0.6f, 0.38f, 1.3f, 24, stone));
    append(m, cylinderMesh({0, 10.2f, -0.05f}, 0.3f, 0.12f, 0.8f, 16, stone));
    return m;
}

Mesh standingColossus(std::uint32_t stone, std::uint32_t paint) {
    Mesh m;
    append(m, boxMesh({-0.6f, 0, -0.25f}, {-0.05f, 0.4f, 1.1f}, stone));
    append(m, boxMesh({0.05f, 0, -0.9f}, {0.6f, 0.4f, 0.45f}, stone));
    append(m, transformedMesh(cylinderMesh({0, 0, 0}, 0.3f, 0.36f, 4.4f, 16, stone), Mat4::translation({-0.32f, 0.3f, 0.45f}) *
                                                                                        Mat4::rotation(Quat::axisAngle({1, 0, 0}, -0.12f)), false));
    append(m, cylinderMesh({0.32f, 0.3f, -0.25f}, 0.3f, 0.36f, 4.4f, 16, stone));
    append(m, frustum({0, 4.4f, 0}, 0.85f, 0.45f, 0.6f, 0.4f, 1.6f, 0.0f, paint));
    append(m, frustum({0, 6.0f, 0}, 0.62f, 0.42f, 0.95f, 0.45f, 2.6f, 0.0f, stone));
    for (int side = -1; side <= 1; side += 2) {
        float x = 1.08f * static_cast<float>(side);
        append(m, cylinderMesh({x, 6.0f, 0}, 0.22f, 0.27f, 2.5f, 14, stone));
        append(m, sphereMesh({x, 5.95f, 0.05f}, 0.27f, 12, 8, stone));
    }
    append(m, boxMesh({-0.9f, 8.0f, -0.4f}, {0.9f, 8.25f, 0.42f}, paint));
    append(m, transformedMesh(sphereMesh({0, 0, 0}, 1, 24, 14, stone), Mat4::translation({0, 9.05f, 0.05f}) * Mat4::scale({0.46f, 0.58f, 0.52f})));
    append(m, frustum({0, 8.25f, -0.2f}, 0.78f, 0.35f, 0.46f, 0.42f, 1.2f, 0.0f, paint));
    append(m, cylinderMesh({0, 9.5f, -0.02f}, 0.46f, 0.28f, 1.0f, 20, stone));
    append(m, cylinderMesh({0, 10.5f, -0.02f}, 0.22f, 0.08f, 0.6f, 12, stone));
    return m;
}

Mesh palmTrunk(std::uint32_t bark, std::uint32_t scar) {
    Mesh m;
    int rings = 48, around = 12;
    for (int j = 0; j <= rings; ++j) {
        float t = static_cast<float>(j) / static_cast<float>(rings);
        float y = 8.4f * t;
        float bend = 2.42f * t * t;
        float r = (0.27f - 0.1f * t) * (1.0f + 0.07f * std::fabs(std::sin(t * 60.0f)));
        for (int i = 0; i <= around; ++i) {
            float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(around);
            m.positions.push_back({bend + std::cos(a) * r, y, std::sin(a) * r});
            m.normals.push_back({std::cos(a), 0, std::sin(a)});
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < around; ++i) {
            auto at = [&](int x, int y) { return static_cast<std::uint32_t>(y * (around + 1) + x); };
            m.indices.insert(m.indices.end(), {at(i, j), at(i, j + 1), at(i + 1, j + 1), at(i, j), at(i + 1, j + 1), at(i + 1, j)});
            std::uint32_t material = j % 3 == 0 ? scar : bark;
            m.materials.push_back(material);
            m.materials.push_back(material);
        }
    computeNormals(m);
    return m;
}

Mesh palmCrown(std::uint32_t frond, std::uint32_t bark) {
    Mesh m;
    append(m, sphereMesh({0, 0, 0}, 0.38f, 12, 8, bark));
    for (int f = 0; f < 11; ++f) {
        float a = 2 * kPi * static_cast<float>(f) / 11.0f + 0.3f * static_cast<float>(f % 2);
        float droop = 0.55f + 0.25f * static_cast<float>(f % 3);
        Vec3 dir{std::cos(a), 0, std::sin(a)};
        Vec3 side = cross(Vec3{0, 1, 0}, dir);
        int segments = 12;
        float length = 3.2f + 0.4f * static_cast<float>(f % 2);
        std::uint32_t first = static_cast<std::uint32_t>(m.positions.size());
        for (int s = 0; s <= segments; ++s) {
            float t = static_cast<float>(s) / static_cast<float>(segments);
            float reach = length * t;
            float rise = 1.1f * t - droop * 2.4f * t * t;
            Vec3 spine = dir * reach + Vec3{0, rise, 0};
            float w = 0.55f * std::sin(kPi * std::min(1.0f, t * 1.15f)) + 0.02f;
            Vec3 lift{0, -0.12f * w, 0};
            m.positions.insert(m.positions.end(), {spine + side * -w + lift, spine + Vec3{0, 0.04f, 0}, spine + side * w + lift});
            m.normals.insert(m.normals.end(), 3, Vec3{0, 1, 0});
        }
        for (int s = 0; s < segments; ++s) {
            std::uint32_t r = first + static_cast<std::uint32_t>(s * 3), n = r + 3;
            m.indices.insert(m.indices.end(), {r, n, n + 1, r, n + 1, r + 1, r + 1, n + 1, n + 2, r + 1, n + 2, r + 2});
            for (int k = 0; k < 4; ++k) m.materials.push_back(frond);
        }
    }
    computeNormals(m);
    return m;
}

Mesh walker(std::uint32_t robe, std::uint32_t skin, std::uint32_t cloth) {
    Mesh m;
    append(m, cylinderMesh({0, 0, 0}, 0.27f, 0.17f, 1.4f, 14, robe));
    append(m, transformedMesh(sphereMesh({0, 0, 0}, 1, 12, 8, robe), Mat4::translation({0, 1.38f, 0}) * Mat4::scale({0.24f, 0.12f, 0.15f})));
    append(m, sphereMesh({0, 1.6f, 0.02f}, 0.11f, 12, 8, skin));
    append(m, frustum({0, 1.52f, -0.04f}, 0.14f, 0.12f, 0.1f, 0.1f, 0.22f, 0.0f, cloth));
    return m;
}

Vec3 catmull(Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 + (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) * 0.5f;
}

struct Key {
    float time;
    Vec3 position;
    Vec3 target;
};

const Key kWalk[] = {
    {0, {7.0f, 1.7f, 72.0f}, {0, 9.0f, 0}},
    {26, {3.5f, 1.7f, 34.0f}, {0, 10.0f, 0}},
    {40, {0.6f, 1.75f, 17.0f}, {0, 8.0f, -4.0f}},
    {50, {0, kTerrace + 1.7f, 6.0f}, {0, kTerrace + 4.0f, -10.0f}},
    {58, {0, kTerrace + 1.7f, -1.5f}, {0, kTerrace + 3.0f, -20.0f}},
    {66, {0, kTerrace + 1.7f, -9.0f}, {0.8f, kTerrace + 3.2f, -26.0f}},
    {84, {0, kTerrace + 1.7f, -19.0f}, {-0.6f, kTerrace + 3.4f, -40.0f}},
    {100, {0, kTerrace + 1.8f, -27.0f}, {0, kTerrace + 3.0f, -40.0f}},
    {116, {0, kTerrace + 2.0f, -31.0f}, {0, kTerrace + 2.6f, -40.0f}},
};
constexpr float kWalkLength = 124.0f;

void walkCamera(World &world, float seconds) {
    float t = std::fmod(seconds, kWalkLength);
    constexpr int count = sizeof(kWalk) / sizeof(kWalk[0]);
    if (t >= kWalk[count - 1].time) {
        world.camera.position = kWalk[count - 1].position;
        world.camera.target = kWalk[count - 1].target;
        return;
    }
    int k = 0;
    while (k + 1 < count && kWalk[k + 1].time <= t) ++k;
    float u = (t - kWalk[k].time) / (kWalk[k + 1].time - kWalk[k].time);
    u = u * u * (3 - 2 * u) * 0.5f + u * 0.5f;
    const Key &a = kWalk[std::max(k - 1, 0)], &b = kWalk[k], &c = kWalk[k + 1], &d = kWalk[std::min(k + 2, count - 1)];
    world.camera.position = catmull(a.position, b.position, c.position, d.position, u);
    world.camera.target = catmull(a.target, b.target, c.target, d.target, u);
}

Mat4 flameAt(Vec3 at, double seconds, int index) {
    float t = static_cast<float>(seconds) + 1.3f * static_cast<float>(index);
    float flicker = 1.0f + 0.2f * std::sin(t * 8.7f) * std::sin(t * 5.1f + 0.4f) + 0.08f * std::sin(t * 17.0f);
    return Mat4::translation(at) * Mat4::rotation(Quat::axisAngle({1, 0, 0.5f}, 0.1f * std::sin(t * 3.3f))) * Mat4::scale({1, flicker, 1});
}

}

Pharaoh buildPharaoh(World &world) {
    Pharaoh scene;
    auto material = [&](Vec3 colour, float roughness, float metallic = 0, Vec3 emission = {}, float specular = 0.5f) {
        Material m;
        m.colour = colour;
        m.roughness = roughness;
        m.metallic = metallic;
        m.emission = emission;
        m.specular = specular;
        return static_cast<std::uint32_t>(world.addMaterial(m));
    };
    std::uint32_t sand = material({0.80f, 0.62f, 0.40f}, 0.95f);
    std::uint32_t tones[4] = {material({0.80f, 0.64f, 0.44f}, 0.85f), material({0.74f, 0.57f, 0.38f}, 0.85f), material({0.85f, 0.70f, 0.50f}, 0.85f),
                              material({0.70f, 0.54f, 0.36f}, 0.85f)};
    std::uint32_t relief = material({0.88f, 0.74f, 0.54f}, 0.8f);
    std::uint32_t granite = material({0.09f, 0.085f, 0.08f}, 0.06f, 0, {}, 0.6f);
    std::uint32_t redGranite = material({0.30f, 0.14f, 0.10f}, 0.07f, 0, {}, 0.6f);
    std::uint32_t gold = material({1.0f, 0.78f, 0.34f}, 0.16f, 1);
    std::uint32_t lapis = material({0.06f, 0.12f, 0.46f}, 0.1f, 0, {}, 0.7f);
    std::uint32_t bark = material({0.36f, 0.27f, 0.17f}, 0.9f);
    std::uint32_t scar = material({0.24f, 0.18f, 0.11f}, 0.95f);
    std::uint32_t alabaster = material({0.86f, 0.80f, 0.68f}, 0.05f, 0, {}, 0.6f);
    std::uint32_t frond = material({0.22f, 0.36f, 0.11f}, 0.7f);
    std::uint32_t mountain = material({0.86f, 0.64f, 0.50f}, 1.0f);
    std::uint32_t linen = material({0.86f, 0.83f, 0.75f}, 0.9f);
    std::uint32_t indigo = material({0.18f, 0.28f, 0.52f}, 0.9f);
    std::uint32_t wood = material({0.30f, 0.20f, 0.12f}, 0.7f);
    std::uint32_t clay = material({0.48f, 0.26f, 0.15f}, 0.8f);
    std::uint32_t pad = material({0.12f, 0.38f, 0.14f}, 0.5f);
    std::uint32_t lotus = material({0.95f, 0.62f, 0.72f}, 0.6f);
    std::uint32_t mote = material({0.95f, 0.88f, 0.74f}, 1.0f);
    std::vector<std::uint32_t> paints(PaintCount);
    paints[Background] = material({0.82f, 0.71f, 0.52f}, 0.85f);
    paints[Skin] = material({0.58f, 0.27f, 0.13f}, 0.8f);
    paints[Linen] = material({0.88f, 0.85f, 0.76f}, 0.8f);
    paints[Wig] = material({0.06f, 0.08f, 0.18f}, 0.7f);
    paints[Collar] = material({0.90f, 0.66f, 0.22f}, 0.5f);
    paints[Staff] = material({0.70f, 0.50f, 0.20f}, 0.7f);
    paints[Red] = material({0.56f, 0.18f, 0.09f}, 0.8f);
    paints[Blue] = material({0.10f, 0.24f, 0.58f}, 0.75f);
    paints[Green] = material({0.16f, 0.44f, 0.32f}, 0.75f);
    paints[Black] = material({0.04f, 0.035f, 0.03f}, 0.7f);
    paints[Ochre] = material({0.84f, 0.60f, 0.22f}, 0.7f);
    Material waterMaterial;
    waterMaterial.colour = {0.80f, 0.92f, 0.88f};
    waterMaterial.roughness = 0;
    waterMaterial.transmission = 1;
    waterMaterial.ior = 1.33f;
    waterMaterial.caustics = 1;
    std::uint32_t water = static_cast<std::uint32_t>(world.addMaterial(waterMaterial));

    Mesh land = gridMesh({-220, 0, 220}, {440, 0, 0}, {0, 0, -440}, 110, 110, sand);
    for (auto &p : land.positions) {
        float inside = std::max(std::fabs(p.x) / 34.0f, p.z > 0 ? p.z / 85.0f : -p.z / 55.0f);
        float blend = std::clamp((inside - 1.0f) * 0.6f, 0.0f, 1.0f);
        p.y = blend * (1.6f + 1.4f * noise(p.x, p.z)) - 0.02f;
    }
    computeNormals(land);
    Mesh outside = land;
    Mesh ridge;
    int arc = 160;
    for (int i = 0; i <= arc; ++i) {
        float a = -2.2f + 4.4f * static_cast<float>(i) / static_cast<float>(arc);
        Vec3 dir{std::sin(a), 0, -std::cos(a)};
        float h = 40.0f + 30.0f * std::sin(a * 3.1f + 0.5f) + 18.0f * std::sin(a * 7.3f) + 9.0f * std::sin(a * 17.0f);
        ridge.positions.insert(ridge.positions.end(), {dir * 520.0f, dir * 660.0f + Vec3{0, h, 0}, dir * 900.0f + Vec3{0, h * 0.55f, 0}});
        ridge.normals.insert(ridge.normals.end(), 3, Vec3{0, 1, 0});
    }
    for (int i = 0; i < arc; ++i)
        for (int r = 0; r < 2; ++r) {
            std::uint32_t a = static_cast<std::uint32_t>(i * 3 + r), b = a + 3;
            ridge.indices.insert(ridge.indices.end(), {a, b, b + 1, a, b + 1, a + 1});
            ridge.materials.push_back(mountain);
            ridge.materials.push_back(mountain);
        }
    computeNormals(ridge);
    append(outside, ridge);

    append(outside, boxMesh({-26, 0, -42}, {26, kTerrace, 6}, tones[1]));
    for (int z = -42; z < 6; z += 2)
        for (int x = -26; x < 26; x += 2) {
            float fx = static_cast<float>(x), fz = static_cast<float>(z);
            bool hall = fx >= -kHallSide - 1 && fx + 2 <= kHallSide + 1 && fz + 2 <= kHallFront + 1;
            if (hall) continue;
            addQuad(outside, {fx, kTerrace + 0.005f, fz}, {fx + 2, kTerrace + 0.005f, fz}, {fx + 2, kTerrace + 0.005f, fz + 2},
                    {fx, kTerrace + 0.005f, fz + 2}, {0, 1, 0}, tones[hashOf(x, z) % 4]);
        }
    for (int s = 0; s < 12; ++s) {
        float y = kTerrace * static_cast<float>(s + 1) / 12.0f, z = 6.0f + 0.625f * static_cast<float>(12 - s);
        append(outside, boxMesh({-5, 0, z - 0.625f}, {5, y, z}, tones[s % 2 == 0 ? 0 : 2]));
    }
    append(outside, boxMesh({-5.8f, 0, 6}, {-5, kTerrace + 0.6f, 13.5f}, tones[3]));
    append(outside, boxMesh({5, 0, 6}, {5.8f, kTerrace + 0.6f, 13.5f}, tones[3]));

    Mesh carved;
    for (int side = -1; side <= 1; side += 2) {
        float s = static_cast<float>(side);
        float cx = 16.0f * s, height = 20.0f, lean = 1.0f;
        append(carved, frustum({cx, kTerrace, -3.0f}, 8.0f, 3.0f, 8.0f, 2.0f, height, 0.0f, tones[0]));
        for (int k = 0; k < 3; ++k) {
            float out = 0.3f * static_cast<float>(k + 1);
            append(carved, boxMesh({cx - 8.0f - out, kTerrace + height + 0.4f * static_cast<float>(k), -5.0f - out},
                                   {cx + 8.0f + out, kTerrace + height + 0.4f * static_cast<float>(k + 1), -1.0f + out}, tones[2]));
        }
        Mat4 rollTilt = Mat4::rotation(Quat::axisAngle({1, 0, 0}, -std::atan(lean / height)));
        for (int e = -1; e <= 1; e += 2)
            append(carved, transformedMesh(cylinderMesh({0, 0, 0}, 0.22f, 0.22f, height, 12, tones[2]),
                                           Mat4::translation({cx + 8.0f * static_cast<float>(e), kTerrace, 0.0f}) * rollTilt, false));
        Vec3 up = normalize(Vec3{0, height, -lean});
        Vec3 normal = normalize(cross(Vec3{1, 0, 0}, up));
        Vec3 origin{cx - 8.0f, kTerrace, 0.0f};
        paint(carved, origin, {1, 0, 0}, up, normal, 16.0f, 18.5f, 0.2f, 0.07f,
              [&](float u, float v) {
                  if (v < 1.4f || u < 0.6f || u > 15.4f) return -1;
                  int reg = v < 9.6f ? 0 : 1;
                  float base = reg == 0 ? 1.6f : 10.2f;
                  float lu = std::fmod(u - 0.6f, 4.9f);
                  if (reg == 1 && u > 5.5f && u < 10.5f) {
                      float big = figure((u - 8.0f) / 8.0f * s, (v - base) / 8.0f);
                      return big >= 0 ? 0 : -1;
                  }
                  int f = figure((lu - 2.45f) / 6.8f * s, (v - base) / 6.8f);
                  if (f >= 0) return 0;
                  if (std::fabs(v - base + 0.4f) < 0.08f) return 0;
                  return -1;
              },
              {relief});
        for (int pole = 0; pole < 2; ++pole) {
            float x = cx + (pole == 0 ? -4.5f : 4.5f);
            append(carved, cylinderMesh({x, kTerrace, 0.9f}, 0.2f, 0.14f, 26.0f, 10, wood));
            scene.pennantSpots.push_back({x, kTerrace + 25.6f, 0.9f});
        }
    }
    for (int side = -1; side <= 1; side += 2) {
        float x = (kHallSide - 0.5f) * static_cast<float>(side);
        append(carved, boxMesh({x - 0.5f, kTerrace, kHallBack}, {x + 0.5f, kAisleRoof + 0.8f, kHallFront}, tones[1]));
        float inner = 8.0f * static_cast<float>(side), outer = kHallSide * static_cast<float>(side);
        append(carved, boxMesh({std::min(inner, outer), kTerrace, kHallFront}, {std::max(inner, outer), kAisleRoof + 0.8f, kHallFront + 1.0f}, tones[1]));
    }
    append(carved, boxMesh({-8, kTerrace, kHallFront}, {-2.2f, kNaveRoof + 0.8f, kHallFront + 1.0f}, tones[0]));
    append(carved, boxMesh({2.2f, kTerrace, kHallFront}, {8, kNaveRoof + 0.8f, kHallFront + 1.0f}, tones[0]));
    append(carved, boxMesh({-2.2f, kTerrace + 8.0f, kHallFront}, {2.2f, kNaveRoof + 0.8f, kHallFront + 1.0f}, tones[0]));
    append(carved, boxMesh({-2.7f, kTerrace + 8.0f, kHallFront + 1.0f}, {2.7f, kTerrace + 8.6f, kHallFront + 1.3f}, paints[Ochre]));
    append(carved, boxMesh({-2.9f, kTerrace + 8.6f, kHallFront + 1.0f}, {2.9f, kTerrace + 9.0f, kHallFront + 1.6f}, paints[Blue]));
    append(carved, boxMesh({-16, kTerrace, kHallBack - 1}, {16, kNaveRoof, kHallBack}, tones[1]));
    paint(carved, {-8, kTerrace, kHallFront + 1.0f}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, 16.0f, 8.6f, kCell * 2, 0,
          [&](float u, float y) {
              if (u > 5.6f && u < 10.4f) return -1;
              int w = hallWall(u + 3.1f, y);
              return w;
          },
          paints);

    std::uint32_t colonnade = tones[0];
    Mesh portico = papyrusColumn(0.85f, 9.0f, false, paints.data(), colonnade);
    int porticoMesh = world.addMesh(portico);
    for (float x : {-7.0f, -4.6f, -2.2f, 2.2f, 4.6f, 7.0f}) world.addInstance(porticoMesh, Mat4::translation({x, kTerrace, 1.6f}));
    append(carved, boxMesh({-8, kTerrace + 9.7f, 0.4f}, {8, kTerrace + 10.9f, 2.6f}, tones[2]));
    append(carved, boxMesh({-8.2f, kTerrace + 10.9f, 0.2f}, {8.2f, kTerrace + 11.5f, 2.9f}, tones[0]));
    append(carved, boxMesh({-8, kTerrace + 10.9f, kHallFront}, {8, kTerrace + 11.5f, 0.4f}, tones[1]));

    float halfNave = 5.2f;
    append(carved, boxMesh({-kHallSide, kAisleRoof, kHallBack}, {-halfNave, kAisleRoof + 0.8f, kHallFront}, tones[1]));
    append(carved, boxMesh({halfNave, kAisleRoof, kHallBack}, {kHallSide, kAisleRoof + 0.8f, kHallFront}, tones[1]));
    std::vector<float> cuts{kHallBack};
    for (int r = 0; r < 5; ++r) {
        float middle = 0.5f * (kRows[r] + kRows[r + 1]);
        cuts.push_back(middle - 0.8f);
        cuts.push_back(middle + 0.8f);
    }
    cuts.push_back(kHallFront);
    for (std::size_t c = 0; c + 1 < cuts.size(); c += 2) {
        append(carved, boxMesh({-halfNave, kNaveRoof, cuts[c]}, {halfNave, kNaveRoof + 0.8f, cuts[c + 1]}, tones[1]));
        paint(carved, {-halfNave + 0.4f, kNaveRoof - 0.01f, cuts[c]}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}, 2 * halfNave - 0.8f, cuts[c + 1] - cuts[c], 0.07f, 0,
              [&](float u, float v) { return stars(u, v + cuts[c] - kHallBack); }, paints);
    }
    for (int side = -1; side <= 1; side += 2) {
        float x = halfNave * static_cast<float>(side);
        append(carved, boxMesh({x - 0.4f, kAisleRoof - 0.8f, kHallBack}, {x + 0.4f, kAisleRoof + 0.8f, kHallFront}, tones[2]));
        float slitBottom = kAisleRoof + 1.1f, slitTop = kNaveRoof - 0.3f;
        append(carved, boxMesh({x - 0.4f, kAisleRoof + 0.8f, kHallBack}, {x + 0.4f, slitBottom, kHallFront}, tones[0]));
        append(carved, boxMesh({x - 0.4f, slitTop, kHallBack}, {x + 0.4f, kNaveRoof, kHallFront}, tones[0]));
        for (float z = kHallBack; z < kHallFront; z += 1.25f)
            append(carved, boxMesh({x - 0.4f, slitBottom, z}, {x + 0.4f, slitTop, std::min(z + 0.95f, kHallFront)}, tones[3]));
        for (float lineX : {3.6f, 7.6f, 11.8f})
            append(carved, boxMesh({lineX * static_cast<float>(side) - 0.9f, lineX < 4 ? kTerrace + 13.7f : kTerrace + 10.0f, kHallBack},
                                   {lineX * static_cast<float>(side) + 0.9f, lineX < 4 ? kNaveRoof : kAisleRoof, kHallFront}, tones[2]));
        paint(carved, {(kHallSide - 1.0f) * static_cast<float>(side), kTerrace, kHallBack}, {0, 0, 1}, {0, 1, 0}, {-static_cast<float>(side), 0, 0},
              kHallFront - kHallBack, 10.8f, kCell, 0, [&](float u, float y) { return hallWall(u, y); }, paints);
    }
    paint(carved, {-kHallSide + 1.0f, kAisleRoof - 0.01f, kHallBack}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}, kHallSide - 1.0f - halfNave - 0.4f,
          kHallFront - kHallBack, 0.1f, 0, [&](float u, float v) { return stars(u, v); }, paints);
    paint(carved, {halfNave + 0.4f, kAisleRoof - 0.01f, kHallBack}, {1, 0, 0}, {0, 0, 1}, {0, -1, 0}, kHallSide - 1.0f - halfNave - 0.4f,
          kHallFront - kHallBack, 0.1f, 0, [&](float u, float v) { return stars(u, v); }, paints);
    world.addInstance(world.addMesh(outside), Mat4{});
    world.addInstance(world.addMesh(carved), Mat4{});

    Mesh floor;
    for (float z = kHallBack; z < kHallFront; z += 1.5f)
        for (float x = -kHallSide + 1; x < kHallSide - 1; x += 1.5f) {
            float x1 = std::min(x + 1.5f, kHallSide - 1), z1 = std::min(z + 1.5f, kHallFront);
            float cx = 0.5f * (x + x1), cz = 0.5f * (z + z1);
            bool pool = std::fabs(cx) > kPoolInner - 0.3f && std::fabs(cx) < kPoolOuter + 0.3f && cz < kPoolNear + 0.3f && cz > kPoolFar - 0.3f;
            if (pool) continue;
            int i = static_cast<int>(std::floor(x / 1.5f)), j = static_cast<int>(std::floor(z / 1.5f));
            addQuad(floor, {x, kTerrace, z}, {x1, kTerrace, z}, {x1, kTerrace, z1}, {x, kTerrace, z1}, {0, 1, 0}, std::fabs(cx) < 2.2f ? ((i + j) % 2 == 0 ? alabaster : granite) : ((i + j) % 2 == 0 ? granite : redGranite));
        }
    for (int side = -1; side <= 1; side += 2) {
        float s = static_cast<float>(side);
        float a = kPoolInner * s, b = kPoolOuter * s;
        float lo = std::min(a, b), hi = std::max(a, b);
        float rim = 0.3f;
        append(floor, boxMesh({lo - rim, kTerrace - 0.02f, kPoolFar - rim}, {hi + rim, kTerrace + 0.06f, kPoolFar}, gold));
        append(floor, boxMesh({lo - rim, kTerrace - 0.02f, kPoolNear}, {hi + rim, kTerrace + 0.06f, kPoolNear + rim}, gold));
        append(floor, boxMesh({lo - rim, kTerrace - 0.02f, kPoolFar}, {lo, kTerrace + 0.06f, kPoolNear}, redGranite));
        append(floor, boxMesh({hi, kTerrace - 0.02f, kPoolFar}, {hi + rim, kTerrace + 0.06f, kPoolNear}, redGranite));
        addQuad(floor, {lo, kTerrace - 0.6f, kPoolFar}, {hi, kTerrace - 0.6f, kPoolFar}, {hi, kTerrace - 0.6f, kPoolNear}, {lo, kTerrace - 0.6f, kPoolNear},
                {0, 1, 0}, lapis);
        addQuad(floor, {lo, kTerrace - 0.6f, kPoolFar}, {lo, kTerrace, kPoolFar}, {lo, kTerrace, kPoolNear}, {lo, kTerrace - 0.6f, kPoolNear}, {1, 0, 0}, lapis);
        addQuad(floor, {hi, kTerrace - 0.6f, kPoolFar}, {hi, kTerrace, kPoolFar}, {hi, kTerrace, kPoolNear}, {hi, kTerrace - 0.6f, kPoolNear}, {-1, 0, 0}, lapis);
        addQuad(floor, {lo, kTerrace - 0.6f, kPoolFar}, {hi, kTerrace - 0.6f, kPoolFar}, {hi, kTerrace, kPoolFar}, {lo, kTerrace, kPoolFar}, {0, 0, 1}, lapis);
        addQuad(floor, {lo, kTerrace - 0.6f, kPoolNear}, {hi, kTerrace - 0.6f, kPoolNear}, {hi, kTerrace, kPoolNear}, {lo, kTerrace, kPoolNear}, {0, 0, -1}, lapis);
        for (int k = 0; k < 16; ++k) {
            std::uint32_t h = hashOf(k, side + 5);
            float px = lo + 0.2f + (hi - lo - 0.4f) * static_cast<float>(h % 1000) / 1000.0f;
            float pz = kPoolFar + 0.4f + (kPoolNear - kPoolFar - 0.8f) * static_cast<float>((h / 1000) % 1000) / 1000.0f;
            float r = 0.14f + 0.08f * static_cast<float>((h / 7) % 5) / 5.0f;
            append(floor, cylinderMesh({px, kWater + 0.012f, pz}, r, r, 0.012f, 16, pad));
            if (k % 3 == 0) {
                for (int petal = 0; petal < 6; ++petal) {
                    float a = 2 * kPi * static_cast<float>(petal) / 6.0f;
                    Mat4 x = Mat4::translation({px + std::cos(a) * 0.05f, kWater + 0.09f, pz + std::sin(a) * 0.05f}) *
                             Mat4::rotation(Quat::axisAngle({-std::sin(a), 0, std::cos(a)}, 0.5f)) * Mat4::scale({0.035f, 0.09f, 0.035f});
                    append(floor, transformedMesh(sphereMesh({0, 0, 0}, 1, 8, 6, lotus), x));
                }
            }
        }
        for (float pz : {kPoolFar, kPoolNear})
            for (int stem = 0; stem < 9; ++stem) {
                float a = static_cast<float>(stem) * 0.7f;
                float bx = (stem % 2 == 0 ? hi + 0.15f : lo - 0.15f) + 0.05f * std::cos(a), bz = pz + 0.05f * std::sin(a);
                float h = 1.2f + 0.15f * static_cast<float>(stem % 4);
                Mat4 lean = Mat4::translation({bx, kTerrace + 0.06f, bz}) * Mat4::rotation(Quat::axisAngle({std::cos(a), 0, std::sin(a)}, 0.12f));
                append(floor, transformedMesh(cylinderMesh({0, 0, 0}, 0.014f, 0.01f, h, 6, frond), lean, false));
                append(floor, transformedMesh(cylinderMesh({0, h - 0.02f, 0}, 0.0f, 0.13f, 0.16f, 10, frond), lean, false));
            }
    }
    append(floor, boxMesh({-5, kTerrace, kHallBack}, {5, kTerrace + 0.3f, kHallBack + 4.5f}, granite));
    append(floor, boxMesh({-4.5f, kTerrace + 0.3f, kHallBack}, {4.5f, kTerrace + 0.6f, kHallBack + 4.0f}, redGranite));
    append(floor, boxMesh({-4, kTerrace + 0.6f, kHallBack}, {4, kTerrace + 0.9f, kHallBack + 3.5f}, granite));
    float dais = kTerrace + 0.9f, back = kHallBack + 0.05f;
    append(floor, boxMesh({-0.75f, dais, back + 1.0f}, {0.75f, dais + 0.75f, back + 2.0f}, gold));
    append(floor, boxMesh({-0.75f, dais, back + 0.8f}, {0.75f, dais + 2.2f, back + 1.0f}, gold));
    append(floor, boxMesh({-0.9f, dais + 0.75f, back + 1.0f}, {-0.75f, dais + 1.2f, back + 2.0f}, gold));
    append(floor, boxMesh({0.75f, dais + 0.75f, back + 1.0f}, {0.9f, dais + 1.2f, back + 2.0f}, gold));
    append(floor, boxMesh({-4, dais, back}, {4, dais + 5.4f, back + 0.08f}, lapis));
    append(floor, boxMesh({-4.2f, dais, back}, {-4, dais + 5.6f, back + 0.15f}, gold));
    append(floor, boxMesh({4, dais, back}, {4.2f, dais + 5.6f, back + 0.15f}, gold));
    append(floor, boxMesh({-4.2f, dais + 5.4f, back}, {4.2f, dais + 5.6f, back + 0.15f}, gold));
    append(floor, transformedMesh(cylinderMesh({0, 0, 0}, 0.55f, 0.55f, 0.08f, 32, gold), Mat4::translation({0, dais + 4.4f, back + 0.1f}) *
                                                                                              Mat4::rotation(Quat::axisAngle({1, 0, 0}, kPi * 0.5f)), false));
    for (int side = -1; side <= 1; side += 2) {
        Mesh wing;
        float s = static_cast<float>(side);
        for (int f = 0; f < 6; ++f) {
            float x0 = s * (0.6f + 0.42f * static_cast<float>(f)), x1 = s * (0.6f + 0.42f * static_cast<float>(f + 1));
            float droop = 0.04f * static_cast<float>(f * f);
            addQuad(wing, {x0, dais + 4.25f - droop, back + 0.12f}, {x1, dais + 4.25f - droop - 0.1f, back + 0.12f},
                    {x1, dais + 4.75f - droop * 0.6f, back + 0.12f}, {x0, dais + 4.7f - droop * 0.6f, back + 0.12f}, {0, 0, 1}, f % 2 == 0 ? gold : paints[Blue]);
        }
        append(floor, wing);
    }
    world.addInstance(world.addMesh(floor), Mat4{});

    scene.water = world.addMesh(gridMesh({0, 0, 0}, {kPoolOuter - kPoolInner, 0, 0}, {0, 0, kPoolFar - kPoolNear}, scene.columns / 4, scene.rows, water));
    scene.pools.push_back(world.addInstance(scene.water, Mat4::translation({kPoolInner, kWater, kPoolNear})));
    scene.pools.push_back(world.addInstance(scene.water, Mat4::translation({-kPoolOuter, kWater, kPoolNear})));

    int nave = world.addMesh(papyrusColumn(1.2f, 13.0f, true, paints.data(), tones[0]));
    int aisle = world.addMesh(papyrusColumn(0.85f, 9.3f, false, paints.data(), tones[0]));
    for (float z : kRows)
        for (int side = -1; side <= 1; side += 2) {
            float s = static_cast<float>(side);
            world.addInstance(nave, Mat4::translation({3.6f * s, kTerrace, z}));
            world.addInstance(aisle, Mat4::translation({7.6f * s, kTerrace, z}));
            world.addInstance(aisle, Mat4::translation({11.8f * s, kTerrace, z}));
        }

    int seated = world.addMesh(seatedColossus(tones[2], paints[Blue]));
    for (int side = -1; side <= 1; side += 2) {
        float x = 12.5f * static_cast<float>(side);
        world.addInstance(world.addMesh(boxMesh({x - 2.4f, kTerrace, 0.4f}, {x + 2.4f, kTerrace + 1.6f, 6.0f}, tones[3])), Mat4{});
        world.addInstance(seated, Mat4::translation({x, kTerrace + 1.6f, 2.6f}));
    }
    int standing = world.addMesh(standingColossus(tones[2], paints[Ochre]));
    world.addInstance(world.addMesh(boxMesh({18.5f, 0, 9.0f}, {23.5f, 1.5f, 13.5f}, tones[3])), Mat4{});
    world.addInstance(standing, Mat4::translation({21.0f, 1.5f, 11.2f}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, -0.35f)));

    Mesh obelisk = boxMesh({-1.3f, 0, -1.3f}, {1.3f, 1.0f, 1.3f}, tones[3]);
    append(obelisk, frustum({0, 1.0f, 0}, 0.8f, 0.8f, 0.5f, 0.5f, 17.0f, 0.0f, tones[2]));
    append(obelisk, frustum({0, 18.0f, 0}, 0.5f, 0.5f, 0.02f, 0.02f, 1.2f, 0.0f, gold));
    int obeliskMesh = world.addMesh(obelisk);
    for (int side = -1; side <= 1; side += 2) world.addInstance(obeliskMesh, Mat4::translation({9.5f * static_cast<float>(side), 0, 17.0f}));

    Mesh rubble;
    for (int k = 0; k < 34; ++k) {
        std::uint32_t h = hashOf(k, 99);
        float a = static_cast<float>(h % 6283) / 1000.0f, r = 16.0f + static_cast<float>((h / 7) % 3000) / 100.0f;
        Vec3 at{std::sin(a) * r, 0, 30.0f + std::cos(a) * r * 1.2f};
        if (std::fabs(at.x) < 6.0f && at.z > 10) at.x += at.x < 0 ? -6.0f : 6.0f;
        if (at.z < 8.0f && std::fabs(at.x) < 27.0f) at.z = 12.0f + static_cast<float>(k % 5);
        Vec3 size{0.6f + static_cast<float>(h % 13) / 10.0f, 0.5f + static_cast<float>((h / 13) % 9) / 10.0f, 0.6f + static_cast<float>((h / 117) % 11) / 10.0f};
        Mat4 x = Mat4::translation(at + Vec3{0, size.y * 0.35f, 0}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, a * 3.0f) *
                                                                                    Quat::axisAngle({1, 0, 0.3f}, 0.25f * static_cast<float>(k % 3)));
        Mesh block = k % 6 == 0 ? transformedMesh(cylinderMesh({0, -0.6f, 0}, 0.8f, 0.8f, 1.2f, 20, tones[k % 4]),
                                                  Mat4::rotation(Quat::axisAngle({0, 0, 1}, kPi * 0.5f)), false)
                                : boxMesh(size * -0.5f, size * 0.5f, tones[k % 4]);
        append(rubble, transformedMesh(block, x, false));
    }
    world.addInstance(world.addMesh(rubble), Mat4{});

    int trunk = world.addMesh(palmTrunk(bark, scar));
    int crown = world.addMesh(palmCrown(frond, bark));
    for (int k = 0; k < 16; ++k) {
        float side = k % 2 == 0 ? -1.0f : 1.0f;
        float z = 22.0f + 6.0f * static_cast<float>(k / 2);
        float x = side * (10.0f + 3.0f * static_cast<float>((k * 7) % 3));
        if (k >= 12) {
            x = side * (30.0f + 4.0f * static_cast<float>(k % 3));
            z = -6.0f + 9.0f * static_cast<float>(k - 12);
        }
        float scale = 0.9f + 0.1f * static_cast<float>(k % 3);
        world.addInstance(trunk, Mat4::translation({x, 0, z}) * Mat4::rotation(Quat::axisAngle({0, 1, 0}, static_cast<float>(k))) *
                                     Mat4::scale({scale, scale, scale}));
        Vec3 top = Vec3{x, 0, z} + Mat4::rotation(Quat::axisAngle({0, 1, 0}, static_cast<float>(k))).transformPoint(Vec3{2.42f, 8.4f, 0} * scale);
        scene.crownSpots.push_back(top);
        scene.crowns.push_back(world.addInstance(crown, Mat4::translation(top)));
    }

    int robeA = world.addMesh(walker(linen, paints[Skin], linen));
    int robeB = world.addMesh(walker(indigo, paints[Skin], paints[Ochre]));
    for (int k = 0; k < 7; ++k) {
        Vec3 start{-2.6f + 0.9f * static_cast<float>(k % 4) + (k > 3 ? 0.4f : 0.0f), 0, 26.0f + 7.5f * static_cast<float>(k)};
        scene.walkerStarts.push_back(start);
        scene.walkers.push_back(world.addInstance(k % 3 == 1 ? robeB : robeA, Mat4::translation(start)));
    }

    Mesh lamp = cylinderMesh({0, 0, 0}, 0.16f, 0.06f, 1.3f, 12, gold);
    append(lamp, bowlMesh({0, 1.42f, 0}, 0.22f, 0.12f, 20, clay));
    int lampMesh = world.addMesh(lamp);
    Mesh flame = cylinderMesh({0, 0, 0}, 0.1f, 0.0f, 0.38f, 10, 0, false);
    Material flameMaterial;
    flameMaterial.colour = {1, 1, 1};
    flameMaterial.emission = {36.0f, 15.0f, 4.0f};
    std::uint32_t flameIndex = static_cast<std::uint32_t>(world.addMaterial(flameMaterial));
    for (auto &m : flame.materials) m = flameIndex;
    int flameMesh = world.addMesh(flame);
    for (int r = 0; r < 5; ++r)
        for (int side = -1; side <= 1; side += 2) {
            Vec3 at{5.6f * static_cast<float>(side), kTerrace, 0.5f * (kRows[r] + kRows[r + 1])};
            world.addInstance(lampMesh, Mat4::translation(at));
            scene.flameSpots.push_back(at + Vec3{0, 1.36f, 0});
        }
    Mesh brazier = cylinderMesh({0, 0, 0}, 0.3f, 0.2f, 0.9f, 16, gold);
    append(brazier, bowlMesh({0, 1.1f, 0}, 0.5f, 0.25f, 28, gold));
    int brazierMesh = world.addMesh(brazier);
    std::vector<Vec3> braziers{{3.2f, kTerrace + 0.9f, kHallBack + 2.6f}, {-3.2f, kTerrace + 0.9f, kHallBack + 2.6f}};
    for (float z : {-8.6f, -18.5f, -28.5f})
        for (int side = -1; side <= 1; side += 2) braziers.push_back({9.7f * static_cast<float>(side), kTerrace, z});
    for (Vec3 at : braziers) {
        world.addInstance(brazierMesh, Mat4::translation(at));
        for (int f = 0; f < 3; ++f) {
            float a = 2 * kPi * static_cast<float>(f) / 3.0f;
            scene.flameSpots.push_back(at + Vec3{std::cos(a) * 0.14f, 1.02f, std::sin(a) * 0.14f});
        }
    }
    for (std::size_t f = 0; f < scene.flameSpots.size(); ++f) {
        bool big = f >= 10;
        Mat4 x = flameAt(scene.flameSpots[f], 0, static_cast<int>(f)) * Mat4::scale({big ? 2.2f : 1.0f, big ? 2.4f : 1.0f, big ? 2.2f : 1.0f});
        scene.flames.push_back(world.addInstance(flameMesh, x));
    }

    int moteMesh = world.addMesh(sphereMesh({0, 0, 0}, 0.025f, 4, 3, mote));
    for (int k = 0; k < 360; ++k) {
        std::uint32_t h = hashOf(k, 7);
        Vec3 home{-4.8f + 9.6f * static_cast<float>(h % 1000) / 1000.0f, kTerrace + 0.8f + 12.0f * static_cast<float>((h / 1000) % 1000) / 1000.0f,
                  kHallBack + 3.0f + (kHallFront - kHallBack - 4.0f) * static_cast<float>((h / 1000000) % 1000) / 1000.0f};
        scene.moteHomes.push_back(home);
        scene.motes.push_back(world.addInstance(moteMesh, Mat4::translation(home)));
    }

    for (std::size_t p = 0; p < scene.pennantSpots.size(); ++p) {
        Mesh cloth = gridMesh({0, 0, 0}, {0, -1.6f, 0}, {0, 0, 4.0f}, 1, 10, p % 2 == 0 ? paints[Red] : paints[Blue]);
        int mesh = world.addMesh(cloth);
        scene.pennants.push_back(mesh);
        world.addInstance(mesh, Mat4::translation(scene.pennantSpots[p]));
    }

    world.sky.zenith = {0.30f, 0.42f, 0.68f};
    world.sky.horizon = {1.0f, 0.70f, 0.45f};
    world.sky.ground = {0.52f, 0.40f, 0.28f};
    world.sky.intensity = 1.1f;
    world.sky.clouds = 0.45f;
    world.sky.glow = 1.4f;
    world.sun.intensity = 3.4f;
    world.sun.angularRadius = 0.03f;
    world.sun.colour = {1.0f, 0.74f, 0.48f};
    world.camera.verticalFov = 0.95f;
    world.settings.exposure = 1.1f;
    animatePharaoh(world, scene, 0);
    bakeOpenness(world);
    return scene;
}

void animatePharaoh(World &world, const Pharaoh &scene, double seconds, bool cameraWalk) {
    float t = static_cast<float>(seconds);
    Mesh moved = world.mesh(scene.water);
    for (auto &p : moved.positions) {
        float x = p.x, z = p.z;
        p.y = 0.006f * std::sin(x * 9.0f + t * 1.3f) * std::sin(z * 2.1f - t * 0.9f) + 0.004f * std::sin(z * 5.7f + x * 3.0f - t * 2.2f);
    }
    computeNormals(moved);
    world.updateMesh(scene.water, moved.positions, moved.normals);
    for (std::size_t k = 0; k < scene.crowns.size(); ++k) {
        float phase = t * (0.7f + 0.05f * static_cast<float>(k % 4)) + static_cast<float>(k);
        Quat sway = Quat::axisAngle({1, 0, 0}, 0.05f * std::sin(phase)) * Quat::axisAngle({0, 0, 1}, 0.04f * std::sin(phase * 1.3f + 0.6f));
        world.setTransform(scene.crowns[k], Mat4::translation(scene.crownSpots[k]) * Mat4::rotation(sway * Quat::axisAngle({0, 1, 0}, static_cast<float>(k))));
    }
    for (std::size_t k = 0; k < scene.walkers.size(); ++k) {
        Vec3 start = scene.walkerStarts[k];
        float travel = std::fmod(t * 1.05f + static_cast<float>(k) * 3.0f, start.z + 30.0f - 14.5f);
        float z = start.z + 30.0f - travel;
        float bob = 0.03f * std::fabs(std::sin(t * 5.5f + static_cast<float>(k)));
        world.setTransform(scene.walkers[k], Mat4::translation({start.x + 0.1f * std::sin(t * 0.3f + static_cast<float>(k)), bob, z}) *
                                                 Mat4::rotation(Quat::axisAngle({0, 0, 1}, 0.03f * std::sin(t * 2.75f + static_cast<float>(k)))));
    }
    for (std::size_t f = 0; f < scene.flames.size(); ++f) {
        bool big = f >= 10;
        world.setTransform(scene.flames[f], flameAt(scene.flameSpots[f], seconds, static_cast<int>(f)) *
                                                Mat4::scale({big ? 2.2f : 1.0f, big ? 2.4f : 1.0f, big ? 2.2f : 1.0f}));
    }
    for (std::size_t k = 0; k < scene.motes.size(); ++k) {
        float p = static_cast<float>(k) * 0.37f;
        Vec3 drift{0.35f * std::sin(t * 0.13f + p), 0.25f * std::sin(t * 0.09f + p * 1.7f), 0.35f * std::cos(t * 0.11f + p * 0.6f)};
        world.setTransform(scene.motes[k], Mat4::translation(scene.moteHomes[k] + drift));
    }
    for (int mesh : scene.pennants) {
        Mesh cloth = world.mesh(mesh);
        for (std::size_t v = 0; v < cloth.positions.size(); ++v) {
            float across = static_cast<float>(v % 2), along = static_cast<float>(v / 2) / 10.0f;
            cloth.positions[v] = {0.35f * along * std::sin(t * 3.2f - along * 5.0f + static_cast<float>(mesh)), -1.6f * across - 0.25f * along * along,
                                  4.0f * along};
        }
        computeNormals(cloth);
        world.updateMesh(mesh, cloth.positions, cloth.normals);
    }
    float azimuth = -1.1f - 0.003f * t, elevation = std::min(0.40f + 0.0035f * t, 0.8f);
    world.sun.direction = {std::sin(azimuth) * std::cos(elevation), std::sin(elevation), std::cos(azimuth) * std::cos(elevation)};
    if (cameraWalk) walkCamera(world, t);
    float inside = std::clamp((kHallFront + 2.0f - world.camera.position.z) / 8.0f, 0.0f, 1.0f);
    float adapt = inside * inside * (3 - 2 * inside);
    world.settings.exposure = 1.1f + 2.9f * adapt;
    world.settings.indirectLimit = 6.0f / world.settings.exposure;
    world.sky.ambient = 0.25f - 0.23f * adapt;
}

}
