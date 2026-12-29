#include "craft.hpp"

#include "light.hpp"
#include "volume.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace starfarer {

using nvmen::Quat;
using nvmen::Transform;
using nvmen::Vec2;
using nvmen::Vec3;
using nvmen::render::MeshData;
using nvmen::render::Vertex;

namespace {

constexpr float kPi = 3.14159265358979f;

class Dice {
public:
    explicit Dice(std::uint32_t seed) : state_(seed * 2654435761u ^ 0x9E3779B9u) {}
    std::uint32_t next() {
        state_ += 0x9E3779B9u;
        std::uint32_t z = state_;
        z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
        z = (z ^ (z >> 13)) * 0xC2B2AE35u;
        return z ^ (z >> 16);
    }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.0f; }
    float range(float low, float high) { return low + (high - low) * unit(); }

private:
    std::uint32_t state_;
};

float mix(float a, float b, float t) { return a + (b - a) * t; }
Vec3 mix(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
float clamped(float x) { return std::clamp(x, 0.0f, 1.0f); }
float smooth(float a, float b, float x) {
    const float t = clamped((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}

Transform at(Vec3 position, Quat rotation = {}, Vec3 scale = {1, 1, 1}) {
    Transform t;
    t.position = position;
    t.rotation = rotation;
    t.scale = scale;
    return t;
}

struct Station {
    float z;
    float wide;
    float high;
    float power;
    float lift;
};

struct Skin {
    Vec3 albedo{1, 1, 1};
    float roughness = 1;
    float metalness = 1;
    float metres = 32;
    int around = 72;
    int along = 6;
    bool capped = true;
};

Vec2 section(const Station &s, float angle) {
    const float c = std::cos(angle), n = std::sin(angle), e = 2.0f / s.power;
    return {std::copysign(std::pow(std::fabs(c), e), c) * s.wide, std::copysign(std::pow(std::fabs(n), e), n) * s.high + s.lift};
}

Station between(const std::vector<Station> &line, int k, float u) {
    const auto pick = [&](int i) -> const Station & { return line[static_cast<std::size_t>(std::clamp(i, 0, static_cast<int>(line.size()) - 1))]; };
    const Station &a = pick(k - 1), &b = pick(k), &c = pick(k + 1), &d = pick(k + 2);
    const auto curve = [&](float p0, float p1, float p2, float p3) {
        const float value = 0.5f * (2 * p1 + (p2 - p0) * u + (2 * p0 - 5 * p1 + 4 * p2 - p3) * u * u + (3 * p1 - p0 - 3 * p2 + p3) * u * u * u);
        return std::clamp(value, std::min(p1, p2), std::max(p1, p2));
    };
    return {mix(b.z, c.z, u), curve(a.wide, b.wide, c.wide, d.wide), curve(a.high, b.high, c.high, d.high), curve(a.power, b.power, c.power, d.power),
            curve(a.lift, b.lift, c.lift, d.lift)};
}

MeshData loft(const std::vector<Station> &line, const Skin &skin) {
    MeshData mesh;
    std::vector<Station> rows;
    for (int k = 0; k + 1 < static_cast<int>(line.size()); ++k) {
        const int parts = std::fabs(line[static_cast<std::size_t>(k + 1)].z - line[static_cast<std::size_t>(k)].z) < 0.5f ? 1 : skin.along;
        for (int j = 0; j < parts; ++j) rows.push_back(between(line, k, static_cast<float>(j) / static_cast<float>(parts)));
    }
    rows.push_back(line.back());
    const int count = static_cast<int>(rows.size()), around = skin.around;
    std::vector<Vec3> points(static_cast<std::size_t>(count * (around + 1)));
    const auto point = [&](int r, int i) -> Vec3 & { return points[static_cast<std::size_t>(r * (around + 1) + i)]; };
    float girth = 0;
    for (int r = 0; r < count; ++r) {
        float length = 0;
        for (int i = 0; i <= around; ++i) {
            const Vec2 p = section(rows[static_cast<std::size_t>(r)], static_cast<float>(i) / static_cast<float>(around) * 2 * kPi);
            point(r, i) = {p.x, p.y, rows[static_cast<std::size_t>(r)].z};
            if (i > 0) length += nvmen::length(point(r, i) - point(r, i - 1));
        }
        girth = std::max(girth, length);
    }
    const float turns = std::max(1.0f, std::round(girth / skin.metres));
    for (int r = 0; r < count; ++r) {
        for (int i = 0; i <= around; ++i) {
            const int left = i == 0 ? around - 1 : i - 1, right = i == around ? 1 : i + 1;
            const Vec3 across = point(r, right) - point(r, left);
            const Vec3 ahead = point(std::min(r + 1, count - 1), i) - point(std::max(r - 1, 0), i);
            Vec3 normal = nvmen::normalize(nvmen::cross(across, ahead));
            const Vec3 centre{0, rows[static_cast<std::size_t>(r)].lift, point(r, i).z};
            if (nvmen::dot(normal, point(r, i) - centre) < 0) normal = normal * -1.0f;
            Vertex v;
            v.position = point(r, i);
            v.normal = normal;
            v.albedo = skin.albedo;
            v.roughness = skin.roughness;
            v.metalness = skin.metalness;
            v.uv = {static_cast<float>(i) / static_cast<float>(around) * turns, point(r, i).z / skin.metres};
            mesh.add(v);
        }
    }
    const bool forward = rows.back().z > rows.front().z;
    for (int r = 0; r + 1 < count; ++r) {
        for (int i = 0; i < around; ++i) {
            const auto a = static_cast<std::uint32_t>(r * (around + 1) + i), b = a + 1, c = a + static_cast<std::uint32_t>(around) + 1, d = c + 1;
            if (forward) {
                mesh.triangle(a, b, c);
                mesh.triangle(b, d, c);
            } else {
                mesh.triangle(a, c, b);
                mesh.triangle(b, c, d);
            }
        }
    }
    if (skin.capped) {
        for (const int r : {0, count - 1}) {
            const float side = (r == 0) == forward ? -1.0f : 1.0f;
            const auto first = static_cast<std::uint32_t>(mesh.vertexCount());
            Vertex v;
            v.normal = {0, 0, side};
            v.albedo = skin.albedo;
            v.roughness = skin.roughness;
            v.metalness = skin.metalness;
            v.position = {0, rows[static_cast<std::size_t>(r)].lift, rows[static_cast<std::size_t>(r)].z};
            v.uv = {0, 0};
            mesh.add(v);
            for (int i = 0; i <= around; ++i) {
                v.position = point(r, i);
                v.uv = {v.position.x / skin.metres, v.position.y / skin.metres};
                mesh.add(v);
            }
            for (int i = 0; i < around; ++i) {
                const std::uint32_t a = first + 1 + static_cast<std::uint32_t>(i);
                if (side > 0) mesh.triangle(first, a, a + 1);
                else mesh.triangle(first, a + 1, a);
            }
        }
    }
    return mesh;
}

MeshData blade(Vec3 root, Vec3 tip, float rootChord, float tipChord, float rootThick, float tipThick, float sweep, const Skin &skin) {
    MeshData mesh;
    const Vec3 span = tip - root;
    const float length = nvmen::length(span);
    const Vec3 out = span * (1 / length), ahead{0, 0, 1}, face = nvmen::normalize(nvmen::cross(out, ahead));
    constexpr int kRows = 14, kRound = 28;
    const auto place = [&](int r, int i) {
        const float u = static_cast<float>(r) / kRows, angle = static_cast<float>(i) / kRound * 2 * kPi;
        const float chord = mix(rootChord, tipChord, u) * 0.5f, thick = mix(rootThick, tipThick, u) * 0.5f;
        const float x = std::cos(angle), y = std::sin(angle);
        const float edge = std::copysign(std::pow(std::fabs(y), 0.8f), y) * (1 - 0.35f * x);
        return root + span * u + ahead * (x * chord + sweep * u * u) + face * (edge * thick);
    };
    for (int r = 0; r <= kRows; ++r) {
        for (int i = 0; i <= kRound; ++i) {
            const Vec3 across = place(r, (i + 1) % kRound) - place(r, (i + kRound - 1) % kRound);
            const Vec3 along = place(std::min(r + 1, kRows), i) - place(std::max(r - 1, 0), i);
            Vec3 normal = nvmen::normalize(nvmen::cross(across, along));
            const Vec3 centre = root + span * (static_cast<float>(r) / kRows) + ahead * (sweep * static_cast<float>(r * r) / (kRows * kRows));
            if (nvmen::dot(normal, place(r, i) - centre) < 0) normal = normal * -1.0f;
            Vertex v;
            v.position = place(r, i);
            v.normal = normal;
            v.albedo = skin.albedo;
            v.roughness = skin.roughness;
            v.metalness = skin.metalness;
            v.uv = {v.position.z / skin.metres, static_cast<float>(r) / kRows * length / skin.metres};
            mesh.add(v);
        }
    }
    const bool turned = nvmen::dot(nvmen::cross(place(0, 1) - place(0, 0), place(1, 0) - place(0, 0)), place(0, 0) - root) < 0;
    for (int r = 0; r < kRows; ++r) {
        for (int i = 0; i < kRound; ++i) {
            const auto a = static_cast<std::uint32_t>(r * (kRound + 1) + i), b = a + 1, c = a + kRound + 1, d = c + 1;
            if (turned) {
                mesh.triangle(a, c, b);
                mesh.triangle(b, c, d);
            } else {
                mesh.triangle(a, b, c);
                mesh.triangle(b, d, c);
            }
        }
    }
    return mesh;
}

MeshData hoop(float radius, float wide, float deep, float power, const Skin &skin) {
    MeshData mesh;
    constexpr int kRound = 220, kSection = 32;
    const Station s{0, deep * 0.5f, wide * 0.5f, power, 0};
    const auto place = [&](int r, int i) {
        const float a = static_cast<float>(r) / kRound * 2 * kPi;
        const Vec2 p = section(s, static_cast<float>(i) / kSection * 2 * kPi);
        return Vec3{std::cos(a) * (radius + p.x), std::sin(a) * (radius + p.x), p.y};
    };
    const float turns = std::round(2 * kPi * radius / skin.metres);
    for (int r = 0; r <= kRound; ++r) {
        const float a = static_cast<float>(r) / kRound * 2 * kPi;
        const Vec3 centre{std::cos(a) * radius, std::sin(a) * radius, 0};
        for (int i = 0; i <= kSection; ++i) {
            const Vec3 across = place(r, (i + 1) % kSection) - place(r, (i + kSection - 1) % kSection);
            const Vec3 along = place((r + 1) % kRound, i) - place((r + kRound - 1) % kRound, i);
            Vec3 normal = nvmen::normalize(nvmen::cross(across, along));
            if (nvmen::dot(normal, place(r, i) - centre) < 0) normal = normal * -1.0f;
            Vertex v;
            v.position = place(r, i);
            v.normal = normal;
            v.albedo = skin.albedo;
            v.roughness = skin.roughness;
            v.metalness = skin.metalness;
            v.uv = {static_cast<float>(r) / kRound * turns, static_cast<float>(i) / kSection * (wide + deep) * 2 / skin.metres};
            mesh.add(v);
        }
    }
    const Vec3 outward = place(0, 0) - Vec3{radius, 0, 0};
    const bool turned = nvmen::dot(nvmen::cross(place(0, 1) - place(0, 0), place(1, 0) - place(0, 0)), outward) < 0;
    for (int r = 0; r < kRound; ++r) {
        for (int i = 0; i < kSection; ++i) {
            const auto a = static_cast<std::uint32_t>(r * (kSection + 1) + i), b = a + 1, c = a + kSection + 1, d = c + 1;
            if (turned) {
                mesh.triangle(a, c, b);
                mesh.triangle(b, c, d);
            } else {
                mesh.triangle(a, b, c);
                mesh.triangle(b, d, c);
            }
        }
    }
    return mesh;
}

const std::vector<Station> &body() {
    static const std::vector<Station> line{
        {-104, 0.6f, 0.35f, 2.0f, -1.4f}, {-100, 2.4f, 1.2f, 2.2f, -1.2f}, {-88, 5.4f, 2.8f, 2.6f, -0.8f}, {-68, 9.0f, 4.7f, 3.0f, -0.2f},
        {-44, 12.2f, 6.6f, 3.2f, 0.4f},  {-20, 13.6f, 7.8f, 3.4f, 0.6f},  {6, 12.4f, 8.2f, 3.4f, 0.4f},   {28, 9.6f, 7.4f, 3.2f, 0},
        {46, 8.2f, 6.8f, 3.0f, 0},       {66, 9.8f, 8.2f, 2.8f, 0},       {84, 10.4f, 8.8f, 2.6f, 0},     {96, 9.2f, 8.0f, 2.4f, 0}};
    return line;
}

Station bodyAt(float z) {
    const auto &line = body();
    for (int k = 0; k + 1 < static_cast<int>(line.size()); ++k) {
        const float a = line[static_cast<std::size_t>(k)].z, b = line[static_cast<std::size_t>(k + 1)].z;
        if (z <= b) return between(line, k, clamped((z - a) / (b - a)));
    }
    return line.back();
}

struct Seat {
    Vec3 position;
    Vec3 normal;
};

Seat seat(float z, float angle) {
    const Station s = bodyAt(z);
    const Vec2 p = section(s, angle), a = section(s, angle - 0.02f), b = section(s, angle + 0.02f);
    Vec3 normal = nvmen::normalize(Vec3{b.y - a.y, a.x - b.x, 0});
    if (normal.x * p.x + normal.y * (p.y - s.lift) < 0) normal = normal * -1.0f;
    return {{p.x, p.y, z}, normal};
}

Quat standing(Vec3 normal) {
    const float angle = std::atan2(-normal.x, normal.y);
    return Quat::axisAngle({0, 0, 1}, angle);
}

const std::array<std::array<float, 4>, kNozzles> &drives() {
    static const std::array<std::array<float, 4>, kNozzles> list{{{0, 0, 108, 5.2f}, {40, 0, 88, 3.1f}, {-40, 0, 88, 3.1f}, {0, 40, 88, 3.1f}, {0, -40, 88, 3.1f}, {6.4f, 4.6f, 103, 1.7f}, {-6.4f, 4.6f, 103, 1.7f}}};
    return list;
}

MeshData bell(float radius, float length) {
    const auto profile = [&](float u) { return radius * (0.42f + 0.58f * std::sqrt(clamped(u))); };
    MeshData mesh;
    constexpr int kRows = 18, kRound = 56;
    for (int face = 0; face < 2; ++face) {
        const auto first = static_cast<std::uint32_t>(mesh.vertexCount());
        const float inset = face == 0 ? 0 : 0.05f * radius, side = face == 0 ? 1.0f : -1.0f;
        for (int r = 0; r <= kRows; ++r) {
            const float u = static_cast<float>(r) / kRows;
            const float rib = face == 0 ? 0.025f * radius * smooth(0.55f, 0.95f, std::sin(u * 40)) : 0;
            const float slope = (profile(std::min(u + 0.03f, 1.0f)) - profile(std::max(u - 0.03f, 0.0f))) / (0.06f * length);
            for (int i = 0; i <= kRound; ++i) {
                const float a = static_cast<float>(i) / kRound * 2 * kPi, c = std::cos(a), s = std::sin(a), wide = profile(u) - inset + rib;
                Vertex v;
                v.position = {c * wide, s * wide, u * length};
                v.normal = nvmen::normalize(Vec3{c, s, -slope}) * side;
                const float heat = smooth(0.35f, 1.0f, u);
                v.albedo = face == 0 ? mix(Vec3{0.3f, 0.29f, 0.28f}, Vec3{0.2f, 0.13f, 0.12f}, heat) : Vec3{0.05f, 0.045f, 0.05f};
                v.roughness = 0.34f + 0.25f * heat;
                v.metalness = 0.95f;
                mesh.add(v);
            }
        }
        for (int r = 0; r < kRows; ++r) {
            for (int i = 0; i < kRound; ++i) {
                const std::uint32_t a = first + static_cast<std::uint32_t>(r * (kRound + 1) + i), b = a + 1, c = a + kRound + 1, d = c + 1;
                if (face == 0) {
                    mesh.triangle(a, b, c);
                    mesh.triangle(b, d, c);
                } else {
                    mesh.triangle(a, c, b);
                    mesh.triangle(b, c, d);
                }
            }
        }
    }
    return mesh;
}

void fit(MeshData &out, Dice &dice, const Seat &s, float size) {
    const Quat stand = standing(s.normal);
    const float tone = dice.range(0.16f, 0.42f);
    const Vec3 colour{tone, tone * 1.01f, tone * 1.04f};
    const float pick = dice.unit(), rough = dice.range(0.3f, 0.6f);
    if (pick < 0.5f) {
        const Vec3 box{size * dice.range(0.5f, 1.6f), size * dice.range(0.2f, 0.6f), size * dice.range(0.7f, 2.6f)};
        nvmen::render::append(out, nvmen::render::box(box, colour, rough), at(s.position + s.normal * (box.y * 0.4f), stand));
        if (dice.unit() < 0.5f) {
            const Vec3 top{box.x * 0.6f, box.y * 0.7f, box.z * 0.5f};
            nvmen::render::append(out, nvmen::render::box(top, colour * 1.25f, rough), at(s.position + s.normal * (box.y * 0.95f), stand));
        }
    } else if (pick < 0.75f) {
        const float radius = size * dice.range(0.16f, 0.4f), length = size * dice.range(1.4f, 4.5f);
        nvmen::render::append(out, nvmen::render::cylinder(radius, length, 14, colour, rough),
                              at(s.position + s.normal * (radius * 0.6f), stand * Quat::axisAngle({1, 0, 0}, kPi / 2)));
    } else if (pick < 0.92f) {
        const float radius = size * dice.range(0.3f, 0.7f);
        nvmen::render::append(out, nvmen::render::cylinder(radius, size * 0.5f, 20, colour, rough), at(s.position + s.normal * (size * 0.2f), stand));
        nvmen::render::append(out, nvmen::render::cylinder(radius * 0.7f, size * 0.7f, 20, colour * 0.6f, rough), at(s.position + s.normal * (size * 0.25f), stand));
    } else {
        const float high = size * dice.range(1.6f, 4.0f);
        nvmen::render::append(out, nvmen::render::cylinder(size * 0.05f, high, 8, colour, rough), at(s.position + s.normal * (high * 0.5f), stand));
        nvmen::render::append(out, nvmen::render::sphere(size * 0.11f, 10, 8, colour * 1.4f, rough), at(s.position + s.normal * high, stand));
    }
}

void metallic(MeshData &mesh, float metalness) {
    for (std::size_t k = 0; k < mesh.vertexCount(); ++k) mesh.vertices[k * nvmen::render::kVertexFloats + 10] = metalness;
}

}

nvmen::Vec3 nozzleAt(int index) {
    const auto &d = drives()[static_cast<std::size_t>(std::clamp(index, 0, kNozzles - 1))];
    return {d[0], d[1], d[2]};
}

float nozzleRadius(int index) { return drives()[static_cast<std::size_t>(std::clamp(index, 0, kNozzles - 1))][3]; }

nvmen::Vec3 lampAt(int index) {
    static const std::array<Vec3, kLamps> list{{{0, 10.6f, -14}, {0, -8.6f, -14}, {42.8f, 0, 62}, {-42.8f, 0, 62}, {0, 42.8f, 62}, {0, -42.8f, 62}, {5, 1.6f, -88}, {-5, 1.6f, -88}, {13.9f, 0.6f, -20}, {-13.9f, 0.6f, -20}}};
    return list[static_cast<std::size_t>(std::clamp(index, 0, kLamps - 1))];
}

nvmen::Vec3 lampColour(int index) {
    if (index == 2 || index == 8) return {0.1f, 1.0f, 0.35f};
    if (index == 3 || index == 9) return {1.0f, 0.1f, 0.06f};
    return {1.0f, 0.95f, 0.86f};
}

Craft craft() {
    Craft made;
    Skin hull;
    hull.around = 128;
    hull.along = 10;
    made.hull = loft(body(), hull);
    const std::vector<Station> spine{{-52, 1.2f, 0.7f, 3, 6.6f}, {-46, 3.4f, 2.0f, 3.4f, 7.2f}, {-26, 4.6f, 3.0f, 4, 8.4f}, {2, 4.4f, 2.8f, 4, 8.7f}, {30, 3.0f, 2.2f, 3.6f, 7.4f}, {60, 2.2f, 1.6f, 3, 7.6f}, {74, 0.8f, 0.5f, 2.4f, 8.0f}};
    hull.around = 56;
    nvmen::render::append(made.hull, loft(spine, hull), at({0, 0, 0}));
    const std::vector<Station> keel{{-36, 1.0f, 0.5f, 3, -6.2f}, {-28, 4.2f, 1.9f, 4, -7.2f}, {4, 5.0f, 2.6f, 4.5f, -8.2f}, {30, 3.8f, 1.8f, 4, -7.4f}, {42, 1.0f, 0.5f, 3, -6.6f}};
    nvmen::render::append(made.hull, loft(keel, hull), at({0, 0, 0}));
    for (const float side : {-1.0f, 1.0f}) {
        const std::vector<Station> cheek{{-74, 0.8f, 0.5f, 2.4f, 0}, {-64, 2.2f, 1.7f, 3, 0}, {-40, 3.2f, 2.8f, 3.6f, 0}, {-10, 3.4f, 3.2f, 4, 0}, {14, 2.6f, 2.6f, 3.6f, 0}, {30, 0.9f, 0.9f, 2.6f, 0}};
        nvmen::render::append(made.hull, loft(cheek, hull), at({side * 11.4f, 0.2f, 0}, Quat::axisAngle({0, 1, 0}, side * 0.04f)));
    }
    for (int k = 0; k < 4; ++k) {
        const float a = static_cast<float>(k) * kPi / 2;
        const Vec3 out{std::cos(a), std::sin(a), 0};
        Skin wing;
        nvmen::render::append(made.hull, blade(out * 6.5f + Vec3{0, 0, 60}, out * 38.0f + Vec3{0, 0, 66}, 34, 15, 3.4f, 1.8f, 6, wing), at({0, 0, 0}));
        const std::vector<Station> pod{{44, 0.5f, 0.5f, 2, 0}, {48, 2.0f, 2.0f, 2.2f, 0}, {58, 3.4f, 3.4f, 2.6f, 0}, {74, 3.6f, 3.6f, 2.6f, 0}, {84, 3.0f, 3.0f, 2.4f, 0}, {88, 2.3f, 2.3f, 2.2f, 0}};
        nvmen::render::append(made.hull, loft(pod, hull), at(out * 40.0f));
    }
    Skin band;
    nvmen::render::append(made.ring, hoop(40, 11, 3.2f, 4.5f, band), at({0, 0, 66}));

    Dice dice(91);
    for (int k = 0; k < 1500; ++k) {
        const float z = dice.range(-92, 94);
        const float side = dice.unit() < 0.5f ? 0.0f : kPi;
        const float angle = dice.unit() < 0.62f ? side + dice.range(-0.42f, 0.42f) : dice.range(0, 2 * kPi);
        const Station s = bodyAt(z);
        const float size = dice.range(0.25f, 0.95f) * smooth(0, 7, s.high) * (z > 34 && z < 58 ? 1.7f : 1.0f);
        fit(made.fittings, dice, seat(z, angle), size);
    }
    for (int k = 0; k < 360; ++k) {
        const float a = dice.range(0, 2 * kPi), inward = dice.unit() < 0.6f ? -1.0f : 1.0f;
        const Vec3 out{std::cos(a), std::sin(a), 0};
        fit(made.fittings, dice, {out * (40 + inward * 1.6f) + Vec3{0, 0, 66 + dice.range(-4.6f, 4.6f)}, out * inward}, dice.range(0.25f, 0.8f));
    }
    for (int k = 0; k < 18; ++k) {
        const float a = static_cast<float>(k) / 18 * 2 * kPi, z = 37 + static_cast<float>(k % 3) * 6;
        const Seat s = seat(z, a);
        nvmen::render::append(made.frame, nvmen::render::cylinder(0.32f, 26, 12, {0.36f, 0.35f, 0.34f}, 0.35f),
                              at(s.position + s.normal * 0.5f + Vec3{0, 0, 6}, Quat::axisAngle({1, 0, 0}, kPi / 2)));
    }
    for (const float z : {32.0f, 38.0f, 44.0f, 50.0f, 56.0f}) {
        const Station s = bodyAt(z);
        const std::vector<Station> collar{{z - 0.55f, s.wide + 0.5f, s.high + 0.5f, s.power, s.lift}, {z - 0.35f, s.wide + 0.95f, s.high + 0.95f, s.power, s.lift}, {z + 0.35f, s.wide + 0.95f, s.high + 0.95f, s.power, s.lift}, {z + 0.55f, s.wide + 0.5f, s.high + 0.5f, s.power, s.lift}};
        Skin dark;
        dark.albedo = {0.24f, 0.25f, 0.27f};
        dark.roughness = 0.42f;
        dark.metalness = 0.9f;
        dark.around = 96;
        nvmen::render::append(made.frame, loft(collar, dark), at({0, 0, 0}));
    }
    metallic(made.fittings, 0.85f);
    for (int k = 0; k < kNozzles; ++k) {
        const float radius = nozzleRadius(k), length = radius * 1.9f;
        nvmen::render::append(made.nozzles, bell(radius, length), at(nozzleAt(k) - Vec3{0, 0, length}));
    }
    const std::vector<Station> canopy{{-62, 0.4f, 0.2f, 2, 5.2f}, {-59, 1.7f, 0.8f, 2.4f, 5.7f}, {-53, 2.5f, 1.2f, 2.6f, 6.6f}, {-48, 2.4f, 1.0f, 2.8f, 7.4f}, {-45, 1.2f, 0.4f, 2.8f, 7.9f}};
    Skin glass;
    glass.albedo = {0.02f, 0.025f, 0.03f};
    glass.roughness = 0.06f;
    glass.metalness = 0;
    made.glass = loft(canopy, glass);
    for (MeshData *mesh : {&made.hull, &made.ring}) nvmen::render::computeTangents(*mesh);
    return made;
}

namespace {

struct Panel {
    int x, y, w, h;
    float tone, level, gloss, pick;
};

void split(std::vector<Panel> &out, Dice &dice, int x, int y, int w, int h, int least) {
    const bool wide = w > h;
    const int longest = std::max(w, h);
    if (longest > least * 2 && (longest > least * 7 || dice.unit() < 0.86f)) {
        const float where = dice.range(0.3f, 0.7f);
        const int cut = std::max(least, static_cast<int>(static_cast<float>(longest) * where) / 8 * 8);
        if (cut < longest - least / 2) {
            if (wide) {
                split(out, dice, x, y, cut, h, least);
                split(out, dice, x + cut, y, w - cut, h, least);
            } else {
                split(out, dice, x, y, w, cut, least);
                split(out, dice, x, y + cut, w, h - cut, least);
            }
            return;
        }
    }
    out.push_back({x, y, w, h, dice.unit(), dice.unit(), dice.unit(), dice.unit()});
}

std::uint8_t byte(float x) { return static_cast<std::uint8_t>(clamped(x) * 255.0f + 0.5f); }

}

nvmen::render::SurfaceMaps plates(const PlateRecipe &recipe) {
    const int size = recipe.size;
    const auto cells = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    const float metre = static_cast<float>(size) / recipe.metres;
    nvmen::render::HeightMap height;
    height.width = height.height = size;
    height.texelMetres = 1 / metre;
    height.values.assign(cells, 0);
    std::vector<Vec3> colour(cells, recipe.paint);
    std::vector<float> rough(cells, 0.45f), metal(cells, 0.6f), glow(cells, 0);
    Dice dice(recipe.seed);
    std::vector<Panel> panels, small;
    split(panels, dice, 0, 0, size, size, size / 14);
    for (const Panel &p : panels) {
        if (p.pick < 0.55f) split(small, dice, p.x, p.y, p.w, p.h, size / 48);
    }
    const auto each = [&](const Panel &p, auto &&work) {
        for (int y = p.y; y < p.y + p.h; ++y) {
            for (int x = p.x; x < p.x + p.w; ++x) {
                const float edge = static_cast<float>(std::min({x - p.x, p.x + p.w - 1 - x, y - p.y, p.y + p.h - 1 - y}));
                work(static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x), x - p.x, y - p.y, edge);
            }
        }
    };
    for (const Panel &p : panels) {
        const float step = (p.level - 0.5f) * 0.09f;
        const bool dark = p.tone > 0.78f, striped = p.gloss > 0.93f;
        const Vec3 paint = striped ? recipe.stripe : (dark ? recipe.second : recipe.paint) * (0.82f + 0.3f * p.tone);
        each(p, [&](std::size_t k, int, int, float edge) {
            height.values[k] = step - 0.05f * (1 - smooth(1, 4, edge));
            colour[k] = paint * (0.35f + 0.65f * smooth(0.5f, 3.5f, edge));
            rough[k] = 0.15f + 0.30f * p.gloss;
            metal[k] = dark ? 0.95f : 0.72f;
        });
    }
    for (const Panel &p : small) {
        const bool vent = p.pick > 0.9f && p.w > 24 && p.h > 24, hatch = p.pick > 0.72f && p.pick < 0.8f;
        const bool lit = p.pick > 0.8f && p.pick < 0.8f + 0.1f * recipe.windows && p.w > 40;
        each(p, [&](std::size_t k, int x, int y, float edge) {
            height.values[k] += (p.level - 0.5f) * 0.035f - 0.022f * (1 - smooth(0.5f, 2.2f, edge));
            colour[k] = colour[k] * ((0.9f + 0.2f * p.tone) * (0.6f + 0.4f * smooth(0, 2, edge)));
            if (vent && edge > 5) {
                const float slat = 0.5f + 0.5f * std::sin(static_cast<float>(p.w > p.h ? x : y) * 0.62f);
                height.values[k] -= 0.07f * slat;
                colour[k] = colour[k] * (0.25f + 0.5f * (1 - slat));
            } else if (hatch && edge > 6 && edge < 9) {
                height.values[k] -= 0.03f;
                colour[k] = colour[k] * 0.55f;
            } else if (lit && edge > 5) {
                const float along = static_cast<float>(p.w > p.h ? x : y), across = static_cast<float>(p.w > p.h ? y : x);
                const float middle = static_cast<float>(std::min(p.w, p.h)) * 0.5f;
                const float cell = std::floor(along / 15), inside = std::fabs(std::fmod(along, 15.0f) - 7.5f);
                if (inside < 4.4f && std::fabs(across - middle) < 6.5f) {
                    Dice own(recipe.seed * 31u + static_cast<std::uint32_t>(p.x * 7 + p.y * 131) + static_cast<std::uint32_t>(cell));
                    glow[k] = own.unit() < 0.72f ? own.range(0.35f, 1.0f) : 0.02f;
                    height.values[k] -= 0.04f;
                    colour[k] = {0.03f, 0.03f, 0.035f};
                    rough[k] = 0.12f;
                    metal[k] = 0;
                }
            }
            const int bx = std::min(x, p.w - 1 - x), by = std::min(y, p.h - 1 - y);
            const float rx = static_cast<float>(bx % 18) - 9, ry = static_cast<float>(by % 18) - 9;
            if (!vent && !lit && ((by > 3 && by < 9 && std::fabs(rx) < 2.3f) || (bx > 3 && bx < 9 && std::fabs(ry) < 2.3f))) {
                const float dx = by < 9 ? rx : static_cast<float>(bx) - 6, dy = by < 9 ? static_cast<float>(by) - 6 : ry;
                height.values[k] += 0.012f * smooth(2.4f, 1.0f, std::sqrt(dx * dx + dy * dy));
            }
        });
    }
    const std::vector<float> hollow = nvmen::render::cavity(height, 6, 0.05f);
    std::vector<std::uint8_t> albedo(cells * 4), orm(cells * 4), emissive(cells * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const auto k = static_cast<std::size_t>(y) * static_cast<std::size_t>(size) + static_cast<std::size_t>(x);
            const float u = static_cast<float>(x) / static_cast<float>(size), v = static_cast<float>(y) / static_cast<float>(size);
            const float broad = nvmen::render::periodicFbm(u * 6, v * 6, 6, 6, 4, recipe.seed + 5);
            const float streak = nvmen::render::periodicFbm(u * 96, v * 5, 96, 5, 3, recipe.seed + 9);
            const float grit = nvmen::render::periodicFbm(u * 220, v * 220, 220, 220, 2, recipe.seed + 13);
            const float wear = recipe.wear * smooth(0.05f, 0.55f, 0.6f * streak + 0.7f * broad);
            const float shade = hollow[k] * (1 - 0.35f * wear) * (0.95f + 0.1f * grit);
            const Vec3 c = mix(colour[k], colour[k] * Vec3{0.62f, 0.56f, 0.5f}, wear) * shade;
            albedo[k * 4] = byte(nvmen::render::encodeSrgb(c.x));
            albedo[k * 4 + 1] = byte(nvmen::render::encodeSrgb(c.y));
            albedo[k * 4 + 2] = byte(nvmen::render::encodeSrgb(c.z));
            albedo[k * 4 + 3] = 255;
            orm[k * 4] = byte(0.4f + 0.6f * hollow[k]);
            orm[k * 4 + 1] = byte(rough[k] + 0.26f * wear + 0.05f * grit);
            orm[k * 4 + 2] = byte(metal[k]);
            orm[k * 4 + 3] = 255;
            emissive[k * 4] = byte(nvmen::render::encodeSrgb(glow[k]));
            emissive[k * 4 + 1] = byte(nvmen::render::encodeSrgb(glow[k] * 0.78f));
            emissive[k * 4 + 2] = byte(nvmen::render::encodeSrgb(glow[k] * 0.5f));
            emissive[k * 4 + 3] = 255;
        }
    }
    nvmen::render::SurfaceMaps maps;
    maps.albedo = nvmen::render::makeTexture(size, size, nvmen::render::Encoding::Srgb, albedo);
    maps.normal = nvmen::render::normalsFromHeight(height, 1.0f);
    maps.orm = nvmen::render::makeTexture(size, size, nvmen::render::Encoding::Linear, orm);
    maps.emissive = nvmen::render::makeTexture(size, size, nvmen::render::Encoding::Srgb, emissive);
    maps.metresPerTile = recipe.metres;
    return maps;
}

nvmen::render::MeshData asteroid(std::uint32_t seed, int subdivisions) {
    std::vector<Vec3> points;
    std::vector<std::array<std::uint32_t, 3>> faces;
    const float g = (1 + std::sqrt(5.0f)) / 2;
    for (const Vec3 p : {Vec3{-1, g, 0}, Vec3{1, g, 0}, Vec3{-1, -g, 0}, Vec3{1, -g, 0}, Vec3{0, -1, g}, Vec3{0, 1, g}, Vec3{0, -1, -g}, Vec3{0, 1, -g}, Vec3{g, 0, -1}, Vec3{g, 0, 1}, Vec3{-g, 0, -1}, Vec3{-g, 0, 1}})
        points.push_back(nvmen::normalize(p));
    faces = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
             {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
    for (int level = 0; level < subdivisions; ++level) {
        std::vector<std::pair<std::uint64_t, std::uint32_t>> edges;
        edges.reserve(faces.size() * 3);
        for (const auto &f : faces) {
            for (int k = 0; k < 3; ++k) {
                const std::uint32_t a = f[static_cast<std::size_t>(k)], b = f[static_cast<std::size_t>((k + 1) % 3)];
                edges.push_back({(static_cast<std::uint64_t>(std::min(a, b)) << 32) | std::max(a, b), 0});
            }
        }
        std::sort(edges.begin(), edges.end());
        edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
        for (auto &[key, index] : edges) {
            index = static_cast<std::uint32_t>(points.size());
            points.push_back(nvmen::normalize(points[key >> 32] + points[key & 0xFFFFFFFFu]));
        }
        const auto middle = [&](std::uint32_t a, std::uint32_t b) {
            const std::uint64_t key = (static_cast<std::uint64_t>(std::min(a, b)) << 32) | std::max(a, b);
            return std::lower_bound(edges.begin(), edges.end(), std::pair<std::uint64_t, std::uint32_t>{key, 0})->second;
        };
        std::vector<std::array<std::uint32_t, 3>> next;
        next.reserve(faces.size() * 4);
        for (const auto &f : faces) {
            const std::uint32_t a = middle(f[0], f[1]), b = middle(f[1], f[2]), c = middle(f[2], f[0]);
            next.push_back({f[0], a, c});
            next.push_back({f[1], b, a});
            next.push_back({f[2], c, b});
            next.push_back({a, b, c});
        }
        faces = std::move(next);
    }
    Dice dice(seed);
    const Vec3 stretch{dice.range(0.72f, 1.25f), dice.range(0.6f, 1.0f), dice.range(0.8f, 1.5f)}, shift{dice.range(-90, 90), dice.range(-90, 90), dice.range(-90, 90)};
    struct Facet { Vec3 normal; float depth; };
    std::vector<Facet> facets;
    for (int k = 0; k < 9; ++k) facets.push_back({nvmen::normalize(Vec3{dice.range(-1, 1), dice.range(-1, 1), dice.range(-1, 1)}), dice.range(0.74f, 0.95f)});
    struct Cleft { Vec3 normal; float depth, width, wave; };
    std::vector<Cleft> clefts;
    for (int k = 0; k < 6; ++k)
        clefts.push_back({nvmen::normalize(Vec3{dice.range(-1, 1), dice.range(-1, 1), dice.range(-1, 1)}), dice.range(-0.55f, 0.55f), dice.range(0.012f, 0.045f), dice.range(0.1f, 0.24f)});
    std::vector<float> dust(points.size());
    for (std::size_t k = 0; k < points.size(); ++k) {
        const Vec3 d = points[k];
        float r = 1 + 0.34f * nvmen::effects::fbm3(d * 1.15f + shift, 3);
        for (const Facet &f : facets) {
            const float over = nvmen::dot(d, f.normal) * r - f.depth;
            if (over > 0) r -= over * 0.82f;
        }
        const float ridge = 1 - std::fabs(nvmen::effects::fbm3(d * 3.1f + shift * 1.7f, 4));
        r += 0.075f * (ridge * ridge - 0.6f) + 0.034f * nvmen::effects::fbm3(d * 9.0f + shift, 4);
        float floor = 0;
        const float drift = nvmen::effects::fbm3(d * 2.4f + shift * 0.7f, 4);
        for (const Cleft &c : clefts) {
            const float away = std::fabs(nvmen::dot(d, c.normal) - c.depth + c.wave * drift) / c.width;
            if (away > 1) continue;
            const float open = clamped(0.5f + 1.6f * nvmen::effects::fbm3(d * 1.7f + c.normal * 9.0f, 2)), cut = (1 - away) * (1 - away) * open;
            r -= c.width * 0.9f * cut;
            floor = std::max(floor, cut);
        }
        dust[k] = floor;
        points[k] = Vec3{d.x * stretch.x, d.y * stretch.y, d.z * stretch.z} * r;
    }
    std::vector<Vec3> normals(points.size());
    for (const auto &f : faces) {
        const Vec3 n = nvmen::cross(points[f[1]] - points[f[0]], points[f[2]] - points[f[0]]);
        for (const std::uint32_t i : f) normals[i] = normals[i] + n;
    }
    MeshData mesh;
    for (std::size_t k = 0; k < points.size(); ++k) {
        Vertex v;
        v.position = points[k];
        v.normal = nvmen::normalize(normals[k]);
        const float tone = 0.86f + 0.3f * nvmen::effects::fbm3(points[k] * 2.3f + shift, 3) - 0.16f * dust[k];
        const float rust = clamped(0.5f + 0.9f * nvmen::effects::fbm3(points[k] * 1.1f + shift * 0.3f, 3));
        v.albedo = mix(Vec3{0.92f, 0.95f, 1.0f}, Vec3{1.06f, 0.9f, 0.76f}, rust) * tone;
        v.roughness = 1;
        v.metalness = 0;
        v.occlusion = 1 - 0.35f * dust[k];
        mesh.add(v);
    }
    std::vector<Vec3> ways(points.size());
    for (std::size_t k = 0; k < points.size(); ++k) ways[k] = nvmen::normalize(Vec3{points[k].x / stretch.x, points[k].y / stretch.y, points[k].z / stretch.z});
    std::vector<std::array<std::int64_t, 6>> twins(points.size(), {-1, -1, -1, -1, -1, -1});
    std::vector<int> sides(points.size(), -1);
    for (const auto &f : faces) {
        const Vec3 way = ways[f[0]] + ways[f[1]] + ways[f[2]];
        const float ax = std::fabs(way.x), ay = std::fabs(way.y), az = std::fabs(way.z);
        const int side = ax >= ay && ax >= az ? (way.x >= 0 ? 0 : 1) : ay >= az ? (way.y >= 0 ? 2 : 3) : (way.z >= 0 ? 4 : 5);
        std::array<std::uint32_t, 3> corner{};
        for (std::size_t j = 0; j < 3; ++j) {
            std::int64_t &twin = twins[f[j]][static_cast<std::size_t>(side)];
            if (twin < 0) {
                if (sides[f[j]] < 0) {
                    twin = f[j];
                    sides[f[j]] = side;
                } else {
                    twin = static_cast<std::int64_t>(mesh.vertexCount());
                    mesh.add(mesh.vertex(f[j]));
                    sides.push_back(side);
                }
            }
            corner[j] = static_cast<std::uint32_t>(twin);
        }
        mesh.triangle(corner[0], corner[1], corner[2]);
    }
    mesh.surface.assign(mesh.vertexCount() * nvmen::render::kSurfaceFloats, 0.0f);
    for (std::size_t k = 0; k < mesh.vertexCount(); ++k) {
        const Vec3 p = mesh.vertex(k).position;
        const int side = sides[k];
        float *e = mesh.surface.data() + k * nvmen::render::kSurfaceFloats;
        e[0] = 1.6f * (side < 2 ? (side == 0 ? -p.z : p.z) : side < 4 ? p.x : (side == 4 ? p.x : -p.x));
        e[1] = 1.6f * (side < 2 || side > 3 ? -p.y : (side == 2 ? p.z : -p.z));
    }
    nvmen::render::computeTangents(mesh);
    return mesh;
}

nvmen::render::SurfaceMaps regolith(int size, std::uint32_t seed, Stone kind) {
    const auto cells = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    nvmen::render::HeightMap height;
    height.width = height.height = size;
    height.texelMetres = 1.0f / static_cast<float>(size);
    height.values.assign(cells, 0);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = static_cast<float>(x) / static_cast<float>(size), v = static_cast<float>(y) / static_cast<float>(size);
            const float crack = 1 - std::fabs(nvmen::render::periodicFbm(u * 5, v * 5, 5, 5, 5, seed));
            height.values[static_cast<std::size_t>(y * size + x)] =
                0.03f * nvmen::render::periodicFbm(u * 4, v * 4, 4, 4, 7, seed + 3) + 0.02f * crack * crack * crack + 0.006f * nvmen::render::periodicFbm(u * 40, v * 40, 40, 40, 4, seed + 7);
            const float slab = 1 - std::fabs(nvmen::render::periodicFbm(u * 9, v * 3, 9, 3, 6, seed + 11)), seam = 1 - std::fabs(nvmen::render::periodicFbm(u * 14, v * 22, 14, 22, 4, seed + 17));
            height.values[static_cast<std::size_t>(y * size + x)] += 0.016f * slab * slab + 0.005f * seam * seam * seam;
        }
    }
    const std::vector<float> hollow = nvmen::render::cavity(height, 8, 0.02f);
    std::vector<std::uint8_t> albedo(cells * 4), orm(cells * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const auto k = static_cast<std::size_t>(y * size + x);
            const float u = static_cast<float>(x) / static_cast<float>(size), v = static_cast<float>(y) / static_cast<float>(size);
            const float vein = smooth(0.35f, 0.7f, nvmen::render::periodicFbm(u * 7, v * 7, 7, 7, 5, seed + 21));
            const float speck = smooth(0.45f, 0.8f, nvmen::render::periodicFbm(u * 160, v * 160, 160, 160, 2, seed + 23));
            const float broad = nvmen::render::periodicFbm(u * 2, v * 2, 2, 2, 6, seed + 29);
            Vec3 low{0.15f, 0.14f, 0.13f}, high{0.25f, 0.21f, 0.17f};
            float rough = 0.93f, metal = 0.35f * speck, bright = 0.12f;
            if (kind == Stone::Ice) { low = {0.44f, 0.50f, 0.56f}; high = {0.68f, 0.68f, 0.66f}; rough = 0.62f; metal = 0; }
            if (kind == Stone::Cobalt) { low = {0.012f, 0.045f, 0.16f}; high = {0.05f, 0.24f, 0.46f}; rough = 0.34f; metal = 0.25f; bright = 0.03f; }
            if (kind == Stone::Violet) { low = {0.055f, 0.016f, 0.12f}; high = {0.30f, 0.10f, 0.40f}; rough = 0.36f; metal = 0.2f; bright = 0.03f; }
            if (kind == Stone::Iron) { low = {0.34f, 0.27f, 0.20f}; high = {0.62f, 0.52f, 0.40f}; rough = 0.42f; metal = 0.92f; bright = 0.05f; }
            Vec3 c = mix(low, high, vein);
            if (kind == Stone::Salt) {
                const float salt = smooth(0.16f, 0.34f, broad);
                c = mix(Vec3{0.085f, 0.085f, 0.09f}, Vec3{0.80f, 0.86f, 0.92f}, salt);
                rough = 0.93f - 0.72f * salt;
                metal = 0;
                bright = 0.04f;
            }
            if (kind == Stone::Cobalt || kind == Stone::Violet) rough += 0.30f * smooth(0.05f, 0.35f, broad);
            c = (c + Vec3{bright, bright, bright} * speck) * (0.35f + 0.65f * hollow[k]);
            albedo[k * 4] = byte(nvmen::render::encodeSrgb(c.x));
            albedo[k * 4 + 1] = byte(nvmen::render::encodeSrgb(c.y));
            albedo[k * 4 + 2] = byte(nvmen::render::encodeSrgb(c.z));
            albedo[k * 4 + 3] = 255;
            orm[k * 4] = byte(0.3f + 0.7f * hollow[k]);
            orm[k * 4 + 1] = byte(std::max(rough - 0.4f * speck * (kind == Stone::Rock || kind == Stone::Ice ? 1.0f : 0.2f), 0.12f));
            orm[k * 4 + 2] = byte(metal);
            orm[k * 4 + 3] = 255;
        }
    }
    nvmen::render::SurfaceMaps maps;
    maps.albedo = nvmen::render::makeTexture(size, size, nvmen::render::Encoding::Srgb, albedo);
    maps.normal = nvmen::render::normalsFromHeight(height, 1.0f);
    maps.orm = nvmen::render::makeTexture(size, size, nvmen::render::Encoding::Linear, orm);
    maps.metresPerTile = 1;
    return maps;
}

}
