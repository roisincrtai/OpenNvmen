#include "hall.hpp"

#include "space.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace resonance {

namespace {

using namespace numen;
using namespace numen::render;

constexpr float kFull = 2.0f * kPi;
constexpr Vec3 kGrey{0.5f, 0.5f, 0.5f};
using Shaper = std::function<float(float angle, float height)>;

float sky = 0.3f;
float shade = 1.0f;

Vertex vertexOf(Vec3 p, Vec3 n) {
    Vertex v;
    v.position = p;
    v.normal = n;
    v.albedo = kGrey * shade;
    v.roughness = 0.8f;
    v.occlusion = sky;
    return v;
}

void face(MeshData &mesh, Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 toward) {
    Vec3 n = normalize(cross(b - a, c - a) + cross(c - a, d - a));
    if (dot(n, toward) < 0) n = -n;
    const auto at = static_cast<std::uint32_t>(mesh.vertexCount());
    for (Vec3 p : {a, b, c, d}) mesh.add(vertexOf(p, n));
    mesh.triangle(at, at + 1, at + 2);
    mesh.triangle(at, at + 2, at + 3);
}

Vec3 polar(float radius, float height, float angle) { return {radius * std::sin(angle), height, -radius * std::cos(angle)}; }

void lathe(MeshData &mesh, const std::vector<Vec2> &profile, int segments, bool inward = false, const Shaper &shaper = {}, float tile = 0) {
    float travelled = 0, widest = 0;
    for (Vec2 p : profile) widest = std::max(widest, p.x);
    const float turns = tile > 0 ? std::round(kFull * widest / tile) * tile : 0.0f;
    auto place = [&](Vec2 p, float a) { return polar(shaper ? p.x * shaper(a, p.y) : p.x, p.y, a); };
    for (std::size_t i = 0; i + 1 < profile.size(); ++i) {
        const Vec2 from = profile[i], to = profile[i + 1];
        const float run = numen::length(to - from);
        if (run < 1e-6f) continue;
        auto slope = [&](std::size_t k) {
            const Vec2 d = profile[k + 1] - profile[k];
            const float l = std::max(numen::length(d), 1e-6f);
            return Vec2{d.y / l, -d.x / l};
        };
        auto shared = [&](std::size_t other, Vec2 own) {
            const Vec2 n = slope(other);
            return dot(n, own) > 0.76f ? Vec2{n.x + own.x, n.y + own.y} : own;
        };
        const Vec2 own = slope(i);
        const Vec2 low = i > 0 ? shared(i - 1, own) : own, high = i + 2 < profile.size() ? shared(i + 1, own) : own;
        const auto at = static_cast<std::uint32_t>(mesh.vertexCount());
        for (int s = 0; s <= segments; ++s) {
            const float a = kFull * static_cast<float>(s) / static_cast<float>(segments);
            for (int end = 0; end < 2; ++end) {
                const Vec2 p = end == 0 ? from : to, bend = end == 0 ? low : high;
                Vec3 n = normalize(polar(bend.x, bend.y, a));
                if (shaper) {
                    const float e = 0.01f;
                    const Vec3 across = place(p, a + e) - place(p, a - e);
                    const Vec3 along = place(to, a) - place(from, a);
                    Vec3 m = normalize(cross(across, along));
                    if (dot(m, n) < 0) m = -m;
                    if (length(across) > 1e-5f && length(along) > 1e-5f) n = m;
                }
                Vertex v = vertexOf(place(p, a), inward ? -n : n);
                if (tile > 0) {
                    v.uv = {turns * a / kFull, travelled + (end == 0 ? 0.0f : run)};
                    const Vec3 t{std::cos(a), 0, std::sin(a)};
                    const Vec3 up = place(to, a) - place(from, a);
                    v.tangent = {t.x, t.y, t.z, dot(cross(v.normal, t), up) >= 0 ? 1.0f : -1.0f};
                }
                mesh.add(v);
            }
        }
        for (std::uint32_t s = 0; s < static_cast<std::uint32_t>(segments); ++s) {
            const std::uint32_t k = at + s * 2;
            mesh.triangle(k, k + 1, k + 2);
            mesh.triangle(k + 2, k + 1, k + 3);
        }
        travelled += run;
    }
}

void slab(MeshData &mesh, Vec3 centre, Vec3 size, Quat turn = {}) {
    MeshData part = box(size, kGrey, 0.8f);
    Transform t;
    t.position = centre;
    t.rotation = turn;
    append(mesh, part, t);
}

void openness(MeshData &mesh, const std::function<float(Vec3)> &of) {
    for (std::size_t i = 0; i < mesh.vertexCount(); ++i) {
        const Vertex v = mesh.vertex(i);
        mesh.vertices[i * static_cast<std::size_t>(kVertexFloats) + 12] = of(v.position);
    }
}

MeshData finished(MeshData mesh, float open) {
    openness(mesh, [=](Vec3) { return open; });
    return mesh;
}

float hash(int a, int b) {
    std::uint32_t h = static_cast<std::uint32_t>(a) * 374761393u + static_cast<std::uint32_t>(b) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffffu) / 16777215.0f;
}

constexpr int kRows = 5, kAcross = 32;
const float kTop = std::acos(kOculus / kWallRing);

Vec3 domePoint(float t, float a, float out) {
    const float r = kWallRing * std::cos(t), y = kSpring + kDomeRise * std::sin(t);
    const Vec3 n = normalize(polar(kDomeRise * std::cos(t), kWallRing * std::sin(t), a));
    return polar(r, y, a) + n * out;
}

float rowAngle(int row) { return kTop * (0.03f + 0.9f * (1.0f - std::pow(1.0f - static_cast<float>(row) / kRows, 1.12f))); }

}

float domeHeight(float radius) { return kSpring + kDomeRise * std::sqrt(std::max(0.0f, 1.0f - radius * radius / (kWallRing * kWallRing))); }

MeshData basin() {
    MeshData mesh;
    lathe(mesh, {{0.01f, -1.5f}, {8, -1.5f}, {16, -1.5f}, {kWallRing, -1.5f}}, 96, true);
    openness(mesh, [](Vec3) { return 0.3f; });
    return mesh;
}

MeshData platform() {
    MeshData mesh;
    lathe(mesh, {{4.6f, -1.5f}, {4.6f, 0.12f}, {4.54f, 0.18f}, {3.8f, 0.19f}, {3.8f, 0.42f}, {3.74f, 0.48f}, {3.05f, 0.49f}, {3.05f, 0.73f}, {2.99f, 0.79f}, {0.01f, 0.8f}}, 96);
    return finished(mesh, 0.55f);
}

bool broken(float angle, float reach) { return std::fabs(std::remainder(angle - kBreach, kFull)) < reach; }

MeshData piers() {
    MeshData mesh;
    lathe(mesh, {{33.0f, -1.5f}, {33.0f, 0.1f}, {32.92f, 0.16f}, {31.4f, 0.17f}, {31.4f, 0.42f}, {31.32f, 0.48f}, {29.8f, 0.49f}, {29.8f, 0.74f}, {29.72f, 0.8f}, {26.4f, 0.8f}, {26.34f, 0.74f}, {26.34f, -1.5f}}, 144);
    lathe(mesh, {{28.5f, 10.2f}, {28.62f, 10.4f}, {28.9f, 10.7f}, {28.9f, 11.0f}, {28.5f, 11.4f}}, 144);
    lathe(mesh, {{28.0f, 10.3f}, {28.5f, 10.3f}}, 144, true);
    openness(mesh, [](Vec3) { return 0.7f; });
    for (int k = 0; k < kBays; ++k) {
        const float a = kFull * (static_cast<float>(k) + 0.5f) / kBays;
        const Quat q = Quat::axisAngle({0, 1, 0}, -a);
        const auto stand = [&](Vec3 size, float ring, float y, float open) {
            Transform t;
            t.position = polar(ring, y, a);
            t.rotation = q;
            append(mesh, finished(box(size, kGrey, 0.8f), open), t);
        };
        stand({1.3f, 9.0f, 1.1f}, 27.7f, 5.3f, 0.35f);
        stand({1.7f, 0.5f, 1.5f}, 27.7f, 1.05f, 0.4f);
        stand({1.7f, 0.5f, 1.5f}, 27.7f, 10.0f, 0.3f);
        const float ruin = broken(a, 0.75f) ? 0.12f + 0.5f * hash(k, 3) : hash(k, 5) < 0.12f ? 0.45f : 1.0f;
        stand({0.95f, 4.2f * ruin, 0.85f}, 27.8f, 11.4f + 2.1f * ruin, 0.5f);
        if (ruin < 1) continue;
        stand({1.35f, 0.34f, 1.2f}, 27.8f, 15.5f, 0.45f);
        const float b = a + kFull / kBays;
        const bool next = !broken(b, 0.75f) && !(hash((k + 1) % kBays, 5) < 0.12f);
        if (!next) continue;
        Transform t;
        const float m = (a + b) * 0.5f;
        t.position = polar(27.55f, 16.3f, m);
        t.rotation = Quat::axisAngle({0, 1, 0}, -m);
        append(mesh, finished(box({7.5f, 1.3f, 1.5f}, kGrey, 0.8f), 0.45f), t);
        t.position = polar(27.4f, 17.0f, m);
        append(mesh, finished(box({7.7f, 0.3f, 2.1f}, kGrey, 0.8f), 0.5f), t);
    }
    return mesh;
}

MeshData stump(float height, unsigned seed) {
    MeshData mesh;
    lathe(mesh, {{0.0f, 0.42f}, {0.8f, 0.42f}, {0.8f, 0.62f}, {0.74f, 0.7f}, {0.66f, 0.72f}, {0.66f, 0.8f}, {0.7f, 0.88f}, {0.64f, 0.98f}, {0.56f, 1.0f}}, 36);
    lathe(mesh, {{0.86f, -3.0f}, {0.86f, 0.35f}, {0.8f, 0.42f}}, 28);
    std::vector<Vec2> shaft;
    for (int i = 0; i <= 8; ++i) shaft.push_back({0.56f - 0.075f * static_cast<float>(i) / 8 * height / 4.85f, 1.0f + height * static_cast<float>(i) / 8});
    lathe(mesh, shaft, 100, false, [](float a, float) { return 1.0f - 0.055f * std::fabs(std::sin(a * 10.0f)); });
    const float top = 1.0f + height, r = shaft.back().x;
    for (int s = 0; s < 20; ++s) {
        const auto rim = [&](int k) { return polar(r * 0.97f, top + 0.16f * hash(k % 20, static_cast<int>(seed)), kFull * static_cast<float>(k) / 20); };
        const Vec3 middle{0.1f, top + 0.05f, 0.05f};
        face(mesh, middle, rim(s), rim(s + 1), rim(s + 1), {0, 1, 0});
    }
    return finished(mesh, 0.7f);
}

MeshData arcade() {
    MeshData mesh;
    constexpr float spring = 6.7f, top = 10.3f, inner = 24.0f, outer = 25.0f;
    constexpr int steps = 18;
    const float bay = kFull / kBays;
    const float radius = 2.62f;
    for (int k = 0; k < kBays; ++k) {
        const float middle = bay * static_cast<float>(k + 1);
        auto at = [&](float across, float height, float ring) { return polar(ring, height, middle + across / kColumnRing); };
        const float half = bay * kColumnRing * 0.5f;
        for (float ring : {inner, outer}) {
            const Vec3 toward = polar(ring == inner ? -1.0f : 1.0f, 0, middle);
            const float lift = ring == inner ? -0.09f : 0.09f;
            face(mesh, at(-half, spring, ring), at(-radius, spring, ring), at(-radius, top, ring), at(-half, top, ring), toward);
            face(mesh, at(radius, spring, ring), at(half, spring, ring), at(half, top, ring), at(radius, top, ring), toward);
            for (int i = 0; i < steps; ++i) {
                const float a = kPi - kPi * static_cast<float>(i) / steps, b = kPi - kPi * static_cast<float>(i + 1) / steps;
                const float x0 = radius * std::cos(a), y0 = spring + radius * std::sin(a), x1 = radius * std::cos(b), y1 = spring + radius * std::sin(b);
                face(mesh, at(x0, y0, ring), at(x1, y1, ring), at(x1, top, ring), at(x0, top, ring), toward);
                const float grow = 1.17f, u0 = x0 * grow, v0 = spring + (y0 - spring) * grow, u1 = x1 * grow, v1 = spring + (y1 - spring) * grow;
                face(mesh, at(x0, y0, ring + lift), at(x1, y1, ring + lift), at(u1, v1, ring + lift), at(u0, v0, ring + lift), toward);
                face(mesh, at(u0, v0, ring), at(u1, v1, ring), at(u1, v1, ring + lift), at(u0, v0, ring + lift), at((u0 + u1) * 0.5f, (v0 + v1) * 0.5f, ring) - at(0, spring, ring));
            }
        }
        for (int i = 0; i < steps; ++i) {
            const float a = kPi - kPi * static_cast<float>(i) / steps, b = kPi - kPi * static_cast<float>(i + 1) / steps;
            const float x0 = radius * std::cos(a), y0 = spring + radius * std::sin(a), x1 = radius * std::cos(b), y1 = spring + radius * std::sin(b);
            face(mesh, at(x0, y0, inner - 0.09f), at(x1, y1, inner - 0.09f), at(x1, y1, outer + 0.09f), at(x0, y0, outer + 0.09f), at(0, spring, 24.5f) - at((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 24.5f));
        }
        face(mesh, at(radius, spring, inner), at(2 * half - radius, spring, inner), at(2 * half - radius, spring, outer), at(radius, spring, outer), {0, -1, 0});
        MeshData key = box({0.55f, 0.95f, 1.36f}, kGrey, 0.8f);
        Transform t;
        t.position = polar(24.5f, spring + radius + 0.32f, middle);
        t.rotation = Quat::axisAngle({0, 1, 0}, -middle);
        append(mesh, key, t);
    }
    lathe(mesh, {{25.0f, 10.3f}, {kWallRing, 10.3f}}, 96);
    openness(mesh, [](Vec3 p) { return numen::length(Vec2{p.x, p.z}) > 25.2f ? 0.04f : 0.16f; });
    return mesh;
}

MeshData cornice() {
    MeshData mesh;
    lathe(mesh, {{24.0f, 10.3f}, {23.92f, 10.32f}, {23.92f, 10.5f}, {23.7f, 10.62f}, {23.5f, 10.86f}, {23.42f, 11.1f}, {23.42f, 11.3f}, {23.7f, 11.36f}, {23.7f, 11.5f}, {24.3f, 11.55f}, {24.3f, 12.0f}, {24.4f, 12.1f}, {24.62f, 12.1f}, {24.62f, 11.75f}, {25.4f, 11.75f}, {25.4f, 12.1f}, {25.6f, 12.1f}, {25.7f, 12.0f}, {25.7f, 11.4f}, {kWallRing, 11.4f}},
          192, true);
    for (int k = 0; k < kBays * 5; ++k) {
        const float a = kFull * static_cast<float>(k) / (kBays * 5);
        MeshData tooth = box({0.42f, 0.3f, 0.4f}, kGrey, 0.8f);
        Transform t;
        t.position = polar(23.78f, 10.68f, a);
        t.rotation = Quat::axisAngle({0, 1, 0}, -a);
        append(mesh, tooth, t);
    }
    return finished(mesh, 0.26f);
}

MeshData column() {
    MeshData mesh;
    lathe(mesh, {{0.86f, -1.5f}, {0.86f, 0.35f}, {0.8f, 0.42f}}, 28);
    lathe(mesh, {{0.0f, 0.42f}, {0.8f, 0.42f}, {0.8f, 0.62f}, {0.74f, 0.7f}, {0.66f, 0.72f}, {0.66f, 0.8f}, {0.7f, 0.88f}, {0.64f, 0.98f}, {0.56f, 1.0f}}, 36);
    std::vector<Vec2> shaft;
    for (int i = 0; i <= 10; ++i) {
        const float u = static_cast<float>(i) / 10;
        shaft.push_back({0.55f - 0.075f * u + 0.022f * std::sin(u * kPi), 1.0f + 4.85f * u});
    }
    lathe(mesh, shaft, 120, false, [](float a, float) { return 1.0f - 0.055f * std::fabs(std::sin(a * 10.0f)); });
    lathe(mesh, {{0.48f, 5.85f}, {0.54f, 5.88f}, {0.54f, 5.96f}, {0.49f, 6.0f}, {0.52f, 6.12f}, {0.66f, 6.3f}, {0.76f, 6.42f}, {0.78f, 6.5f}}, 36);
    slab(mesh, {0, 6.6f, 0}, {1.62f, 0.22f, 1.62f});
    openness(mesh, [](Vec3 p) { return std::clamp(0.1f + 0.02f * p.y, 0.05f, 0.25f); });
    return mesh;
}

MeshData dome() {
    MeshData mesh;
    const float turn = kFull / kAcross;
    auto lit = [](float t) { return 0.14f + 0.2f * t / kTop; };
    auto patch = [&](float t0, float t1, float a0, float a1, float out0, float out1, Vec3 toward) {
        face(mesh, domePoint(t0, a0, out0), domePoint(t0, a1, out0), domePoint(t1, a1, out1), domePoint(t1, a0, out1), toward);
    };
    const auto stands = [&](int row, int k) {
        if (row < 0 || row >= kRows) return true;
        k = (k + kAcross) % kAcross;
        const float a = turn * (static_cast<float>(k) + 0.5f), jag = 0.17f * hash(k, row * 7 + 1);
        return !broken(a, 1.02f + 0.1f * static_cast<float>(row) + jag) && hash(k, row + 40) > 0.05f;
    };
    for (int row = 0; row < kRows; ++row) {
        const float low = rowAngle(row), high = rowAngle(row + 1);
        sky = lit(low);
        for (int k = 0; k < kAcross; ++k) {
            if (!stands(row, k)) continue;
            {
                const float a = turn * static_cast<float>(k), b = a + turn, t = (low + high) * 0.5f, m = (a + b) * 0.5f;
                const Vec3 middle = domePoint(t, m, 0.6f);
                shade = 0.8f;
                if (!stands(row, k - 1)) face(mesh, domePoint(low, a, 0), domePoint(high, a, 0), domePoint(high, a, 1.3f), domePoint(low, a, 1.3f), domePoint(t, a, 0.6f) - middle);
                if (!stands(row, k + 1)) face(mesh, domePoint(low, b, 0), domePoint(high, b, 0), domePoint(high, b, 1.3f), domePoint(low, b, 1.3f), domePoint(t, b, 0.6f) - middle);
                if (!stands(row - 1, k)) face(mesh, domePoint(low, a, 0), domePoint(low, b, 0), domePoint(low, b, 1.3f), domePoint(low, a, 1.3f), domePoint(low, m, 0.6f) - middle);
                if (!stands(row + 1, k)) face(mesh, domePoint(high, a, 0), domePoint(high, b, 0), domePoint(high, b, 1.3f), domePoint(high, a, 1.3f), domePoint(high, m, 0.6f) - middle);
                shade = 1;
            }
            const float a = turn * static_cast<float>(k), b = a + turn, m = (a + b) * 0.5f, t = (low + high) * 0.5f;
            const Vec3 in = -domePoint(t, m, 1) + domePoint(t, m, 0);
            float t0 = low, t1 = high, a0 = a, a1 = b, out = 0;
            for (int step = 0; step < 3; ++step) {
                const float share = step == 0 ? 0.11f : 0.1f;
                const float dt = (high - low) * share, da = turn * share;
                patch(t0, t0 + dt, a0, a1, out, out, in);
                patch(t1 - dt, t1, a0, a1, out, out, in);
                patch(t0 + dt, t1 - dt, a0, a0 + da, out, out, in);
                patch(t0 + dt, t1 - dt, a1 - da, a1, out, out, in);
                t0 += dt;
                t1 -= dt;
                a0 += da;
                a1 -= da;
                const float deep = out + 0.24f;
                sky *= 0.8f;
                shade *= 0.8f;
                const Vec3 c = domePoint((t0 + t1) * 0.5f, m, out);
                const float level = shade;
                shade *= 0.55f;
                face(mesh, domePoint(t0, a0, out), domePoint(t0, a1, out), domePoint(t0, a1, deep), domePoint(t0, a0, deep), c - domePoint(t0, m, out));
                face(mesh, domePoint(t1, a0, out), domePoint(t1, a1, out), domePoint(t1, a1, deep), domePoint(t1, a0, deep), c - domePoint(t1, m, out));
                face(mesh, domePoint(t0, a0, out), domePoint(t1, a0, out), domePoint(t1, a0, deep), domePoint(t0, a0, deep), c - domePoint((t0 + t1) * 0.5f, a0, out));
                face(mesh, domePoint(t0, a1, out), domePoint(t1, a1, out), domePoint(t1, a1, deep), domePoint(t0, a1, deep), c - domePoint((t0 + t1) * 0.5f, a1, out));
                shade = level;
                out = deep;
            }
            shade *= 0.8f;
            patch(t0, t1, a0, a1, out, out, in);
            sky = lit(low);
            shade = 1;
        }
    }
    sky = 0.3f;
    std::vector<Vec2> ring, foot;
    for (int i = 0; i <= 3; ++i) {
        const float t = rowAngle(kRows) + (kTop - rowAngle(kRows)) * static_cast<float>(i) / 3, f = rowAngle(0) * static_cast<float>(i) / 3;
        ring.push_back({kWallRing * std::cos(t), kSpring + kDomeRise * std::sin(t)});
        foot.push_back({kWallRing * std::cos(f), kSpring + kDomeRise * std::sin(f)});
    }
    lathe(mesh, ring, 144, true);
    for (int k = 0; k < kAcross * 2; ++k) {
        const float a = turn * 0.5f * static_cast<float>(k), b = a + turn * 0.5f;
        if (broken((a + b) * 0.5f, 1.0f)) continue;
        patch(0.0f, rowAngle(0), a, b, 0, 0, domePoint(0.02f, a, -1) - domePoint(0.02f, a, 0));
    }
    return mesh;
}

int rosettes() { return kRows * kAcross; }

Transform rosetteAt(int index) {
    const int row = index / kAcross, k = index % kAcross;
    const float t = (rowAngle(row) + rowAngle(row + 1)) * 0.5f, a = kFull * (static_cast<float>(k) + 0.5f) / kAcross;
    Transform out;
    out.position = domePoint(t, a, 0.7f);
    const Vec3 n = normalize(domePoint(t, a, 0) - domePoint(t, a, 1));
    const Vec3 axis = cross({0, 1, 0}, n);
    out.rotation = Quat::axisAngle(normalize(axis), std::acos(std::clamp(n.y, -1.0f, 1.0f)));
    const float size = broken(a, 1.3f + 0.1f * static_cast<float>(row)) || hash(k, row + 40) <= 0.05f ? 0.0001f : std::cos(t) * 0.75f + 0.12f;
    out.scale = {size, size, size};
    return out;
}

MeshData rosette() {
    MeshData mesh;
    lathe(mesh, {{0.62f, 0.0f}, {0.6f, 0.07f}, {0.42f, 0.1f}, {0.34f, 0.07f}, {0.26f, 0.12f}, {0.16f, 0.26f}, {0.01f, 0.31f}}, 48, false,
          [](float a, float y) { return y < 0.09f ? 0.88f + 0.12f * std::fabs(std::cos(a * 4.0f)) : 1.0f; });
    return finished(mesh, 0.25f);
}

MeshData oculus() {
    MeshData mesh;
    const float y = domeHeight(kOculus);
    lathe(mesh, {{7.3f, y - 0.25f}, {6.95f, y - 0.3f}, {6.7f, y - 0.1f}, {6.66f, y + 0.25f}, {6.76f, y + 1.3f}, {7.6f, y + 1.35f}}, 128, true);
    for (int k = 0; k < 2; ++k) {
        const Quat q = Quat::axisAngle({0, 1, 0}, static_cast<float>(k) * kPi * 0.5f);
        slab(mesh, {0, 33.72f + 0.1f * static_cast<float>(k), 0}, {14.4f, 0.12f, 0.5f}, q);
        slab(mesh, {0, 33.98f + 0.1f * static_cast<float>(k), 0}, {14.4f, 0.46f, 0.14f}, q);
        slab(mesh, {0, 34.24f + 0.1f * static_cast<float>(k), 0}, {14.4f, 0.12f, 0.5f}, q);
    }
    lathe(mesh, {{0.01f, 33.1f}, {0.24f, 33.15f}, {0.3f, 33.4f}, {0.24f, 33.65f}}, 24);
    return finished(mesh, 0.6f);
}

MeshData trough() {
    MeshData mesh;
    lathe(mesh, {{17.25f, -1.5f}, {17.25f, 0.62f}, {17.32f, 0.72f}, {17.32f, 0.92f}, {17.22f, 1.0f}, {16.95f, 1.0f}, {16.88f, 0.92f}, {16.88f, 0.55f}, {16.12f, 0.55f}, {16.12f, 0.92f}, {16.05f, 1.0f}, {15.78f, 1.0f}, {15.68f, 0.92f}, {15.68f, 0.72f}, {15.75f, 0.62f}, {15.75f, -1.5f}},
          192);
    return finished(mesh, 0.35f);
}

MeshData plinth() {
    MeshData mesh;
    lathe(mesh, {{1.95f, -1.5f}, {1.95f, 0.3f}, {1.88f, 0.4f}, {1.7f, 0.42f}, {1.7f, 0.92f}, {1.76f, 1.0f}, {1.7f, 1.08f}, {0.01f, 1.1f}}, 56);
    return finished(mesh, 0.35f);
}

namespace {

const Quat kLying = Quat::axisAngle({1, 0, 0}, kPi * 0.5f);

MeshData lying(const MeshData &standing) {
    MeshData out;
    Transform t;
    t.rotation = kLying;
    append(out, standing, t);
    return out;
}

}

MeshData drumBody() {
    MeshData mesh;
    std::vector<Vec2> barrel;
    for (int i = 0; i <= 12; ++i) {
        const float u = static_cast<float>(i) / 12, y = -1.0f + 2.0f * u;
        barrel.push_back({1.24f + 0.27f * std::sin(u * kPi), y});
    }
    lathe(mesh, barrel, 72);
    return finished(lying(mesh), 0.3f);
}

MeshData drumSkin() {
    MeshData mesh;
    const std::vector<Vec3> bands{{0.01f, 0.1f, 0.42f}, {0.1f, 0.22f, 0.55f}, {0.22f, 0.36f, 0.74f}, {0.36f, 0.6f, 0.9f}, {0.6f, 0.86f, 1.0f},
                                  {0.86f, 0.9f, 0.2f}, {0.9f, 0.96f, 0.95f}, {0.96f, 1.06f, 0.16f}, {1.06f, 1.2f, 0.85f}};
    for (float side : {1.0f, -1.0f}) {
        for (Vec3 band : bands) {
            shade = band.z;
            lathe(mesh, {{band.x, 1.03f * side}, {band.y, 1.03f * side}}, 72);
        }
        shade = 0.7f;
        lathe(mesh, {{1.2f, 1.03f * side}, {1.27f, 0.98f * side}, {1.3f, 0.84f * side}}, 72);
        shade = 1;
    }
    return finished(lying(mesh), 0.35f);
}

MeshData drumStuds() {
    MeshData mesh;
    for (float side : {1.0f, -1.0f}) {
        for (int k = 0; k < 44; ++k) {
            Transform t;
            t.position = polar(1.31f, 0.88f * side, kFull * static_cast<float>(k) / 44);
            append(mesh, sphere(0.047f, 8, 6, kGrey, 0.3f), t);
        }
        lathe(mesh, {{1.325f, 0.72f * side}, {1.37f, 0.72f * side}, {1.385f, 0.78f * side}, {1.35f, 0.8f * side}}, 72);
    }
    for (int k = 0; k < 2; ++k) {
        Transform t;
        t.position = {k == 0 ? 1.52f : -1.52f, 0, 0};
        t.rotation = Quat::axisAngle({0, 1, 0}, kPi * 0.5f);
        append(mesh, lying(torus(0.2f, 0.035f, 24, 10, kGrey, 0.3f)), t);
    }
    return finished(lying(mesh), 0.3f);
}

MeshData drumFrame() {
    MeshData mesh;
    for (float x : {-1.75f, 1.75f}) {
        slab(mesh, {x, 0.35f, 0}, {0.26f, 4.5f, 0.3f});
        slab(mesh, {x, -1.86f, 0}, {0.42f, 0.28f, 2.1f});
        slab(mesh, {x, -1.2f, 0.5f}, {0.16f, 1.5f, 0.16f}, Quat::axisAngle({1, 0, 0}, -0.55f));
        slab(mesh, {x, -1.2f, -0.5f}, {0.16f, 1.5f, 0.16f}, Quat::axisAngle({1, 0, 0}, 0.55f));
        slab(mesh, {x * 0.93f, 0, 0}, {0.5f, 0.2f, 0.24f});
    }
    slab(mesh, {0, -1.6f, 0}, {3.6f, 0.24f, 0.24f});
    slab(mesh, {0, 2.5f, 0}, {4.5f, 0.22f, 0.44f});
    slab(mesh, {0, 2.72f, 0}, {4.9f, 0.16f, 0.62f});
    for (float x : {-0.34f, 0.34f}) slab(mesh, {x, 2.42f, 0.85f}, {0.12f, 0.2f, 1.7f});
    return finished(mesh, 0.35f);
}

MeshData mallet() {
    MeshData mesh;
    MeshData handle;
    lathe(handle, {{0.05f, -2.42f}, {0.062f, -1.2f}, {0.05f, 0.15f}}, 16);
    append(mesh, handle, {});
    MeshData head;
    lathe(head, {{0.01f, -0.36f}, {0.2f, -0.35f}, {0.25f, -0.3f}, {0.26f, 0.0f}, {0.25f, 0.3f}, {0.2f, 0.35f}, {0.01f, 0.36f}}, 32);
    Transform t;
    t.position = {0, -2.42f, 0};
    append(mesh, lying(head), t);
    return finished(mesh, 0.4f);
}

MeshData bell() {
    MeshData mesh;
    lathe(mesh, {{0.98f, -1.5f}, {1.03f, -1.46f}, {0.98f, -1.32f}, {0.83f, -1.05f}, {0.72f, -0.7f}, {0.66f, -0.3f}, {0.6f, 0.0f}, {0.5f, 0.16f}, {0.3f, 0.25f}, {0.12f, 0.28f}}, 72);
    lathe(mesh, {{0.98f, -1.5f}, {0.88f, -1.4f}, {0.74f, -1.05f}, {0.63f, -0.7f}, {0.56f, -0.2f}, {0.3f, 0.1f}, {0.01f, 0.14f}}, 72, true);
    for (float y : {-1.2f, -1.12f, -0.12f, -0.04f}) {
        const float r = y < -1 ? 0.905f - (y + 1.2f) * 0.6f : 0.625f - (y + 0.12f) * 0.3f;
        Transform t;
        t.position = {0, y, 0};
        append(mesh, torus(r, 0.022f, 64, 8, kGrey, 0.3f), t);
    }
    lathe(mesh, {{0.12f, 0.28f}, {0.14f, 0.5f}, {0.1f, 0.62f}, {0.01f, 0.64f}}, 20);
    lathe(mesh, {{0.01f, -1.62f}, {0.13f, -1.55f}, {0.15f, -1.42f}, {0.05f, -1.28f}, {0.04f, 0.0f}}, 20);
    return finished(mesh, 0.4f);
}

MeshData censer() {
    MeshData mesh;
    lathe(mesh, {{0.01f, -0.72f}, {0.2f, -0.7f}, {0.26f, -0.62f}, {0.12f, -0.55f}, {0.16f, -0.48f}, {0.42f, -0.36f}, {0.6f, -0.12f}, {0.66f, 0.12f}, {0.7f, 0.16f}, {0.7f, 0.24f}, {0.62f, 0.26f}}, 56);
    lathe(mesh, {{0.62f, 0.26f}, {0.58f, 0.1f}, {0.44f, -0.1f}, {0.01f, -0.16f}}, 56, true);
    for (int k = 0; k < 4; ++k) {
        const float a = kFull * static_cast<float>(k) / 4;
        append(mesh, tube({polar(0.66f, 0.2f, a), polar(0.42f, 1.1f, a), polar(0.1f, 2.1f, a)}, 0.028f, 8, kGrey, 0.3f), {});
        Transform t;
        t.position = polar(0.7f, 0.2f, a);
        append(mesh, sphere(0.07f, 12, 8, kGrey, 0.3f), t);
    }
    lathe(mesh, {{0.01f, 2.0f}, {0.14f, 2.04f}, {0.16f, 2.14f}, {0.06f, 2.26f}, {0.01f, 2.3f}}, 24);
    return finished(mesh, 0.5f);
}

MeshData coals(float radius) {
    MeshData mesh;
    const int many = static_cast<int>(24 + radius * 44);
    for (int k = 0; k < many; ++k) {
        const float r = radius * std::sqrt(hash(k, 1)) * 0.94f, a = kFull * hash(k, 2);
        Transform t;
        t.position = polar(r, 0.1f * (1.0f - r / radius) + 0.05f * hash(k, 3), a);
        t.rotation = Quat::axisAngle(normalize(Vec3{hash(k, 4) - 0.5f, 0.4f, hash(k, 5) - 0.5f}), kFull * hash(k, 6));
        append(mesh, rock(0.09f + 0.07f * hash(k, 7), 1, static_cast<std::uint32_t>(k + 3), 0.4f, kGrey, 0.9f), t);
    }
    return finished(mesh, 0.4f);
}

MeshData bowl() {
    MeshData mesh;
    lathe(mesh, {{0.01f, -0.62f}, {0.3f, -0.6f}, {0.62f, -0.44f}, {0.96f, -0.1f}, {1.1f, 0.16f}, {1.16f, 0.18f}, {1.16f, 0.26f}, {1.06f, 0.28f}}, 64);
    lathe(mesh, {{1.06f, 0.28f}, {0.94f, 0.04f}, {0.6f, -0.08f}, {0.01f, -0.1f}}, 64, true);
    return finished(mesh, 0.35f);
}

MeshData pillar() {
    MeshData mesh;
    lathe(mesh, {{0.75f, -1.5f}, {0.75f, 0.5f}, {0.68f, 0.6f}, {0.5f, 0.62f}, {0.44f, 0.72f}}, 40);
    std::vector<Vec2> shaft;
    for (int i = 0; i <= 8; ++i) shaft.push_back({0.44f - 0.007f * static_cast<float>(i), 0.72f + 3.3f * static_cast<float>(i) / 8});
    lathe(mesh, shaft, 96, false, [](float a, float) { return 1.0f - 0.05f * std::fabs(std::sin(a * 8.0f)); });
    lathe(mesh, {{0.385f, 4.02f}, {0.46f, 4.08f}, {0.44f, 4.16f}, {0.62f, 4.42f}, {0.66f, 4.55f}, {0.01f, 4.56f}}, 40);
    return finished(mesh, 0.3f);
}

MeshData singer(int variant) {
    MeshData mesh;
    const float shift = hash(variant, 11) * kFull;
    const int folds = 9 + variant % 4;
    const float bow = 0.06f + 0.08f * hash(variant, 12);
    lathe(mesh, {{0.86f, 0.0f}, {0.8f, 0.05f}, {0.7f, 0.35f}, {0.6f, 0.9f}, {0.53f, 1.5f}, {0.52f, 1.95f}, {0.57f, 2.3f}, {0.53f, 2.5f}, {0.44f, 2.68f}, {0.35f, 2.84f}, {0.31f, 3.0f}}, 88, false,
          [=](float a, float y) {
              const float deep = 0.1f * std::clamp(1.0f - (y - 0.2f) / 2.5f, 0.12f, 1.0f);
              const float fold = std::sin(a * static_cast<float>(folds) + shift + 0.35f * y) + 0.45f * std::sin(a * static_cast<float>(folds * 2 + 1) - shift);
              return (1.0f + deep * fold * 0.7f) * (0.8f + 0.2f * std::fabs(std::sin(a)));
          });
    MeshData hood;
    lathe(hood, {{0.4f, -0.34f}, {0.35f, -0.16f}, {0.33f, 0.04f}, {0.28f, 0.24f}, {0.17f, 0.42f}, {0.02f, 0.52f}}, 40, false,
          [](float a, float y) {
              const float front = std::pow(std::max(std::cos(a), 0.0f), 4.0f);
              return 1.0f - 0.72f * front * std::clamp(1.0f - std::fabs(y - 0.0f) / 0.27f, 0.0f, 1.0f) + 0.16f * std::pow(std::max(-std::cos(a), 0.0f), 2.0f);
          });
    Transform t;
    t.position = {0, 3.05f, -0.06f - bow * 0.4f};
    t.rotation = Quat::axisAngle({1, 0, 0}, -bow * 2.0f);
    append(mesh, hood, t);
    MeshData sleeve;
    lathe(sleeve, {{0.1f, -0.42f}, {0.2f, -0.38f}, {0.17f, 0.1f}, {0.13f, 0.45f}}, 24, false, [](float a, float) { return 1.0f + 0.08f * std::sin(a * 7.0f); });
    for (float side : {-1.0f, 1.0f}) {
        t.position = {0.26f * side, 1.98f, -0.4f};
        t.rotation = Quat::axisAngle({0, 0, 1}, 0.95f * side) * Quat::axisAngle({1, 0, 0}, 0.35f);
        append(mesh, sleeve, t);
    }
    Transform turn;
    turn.rotation = Quat::axisAngle({0, 1, 0}, kPi);
    MeshData out;
    append(out, mesh, turn);
    return finished(out, 0.22f);
}

MeshData ember() {
    MeshData mesh;
    lathe(mesh, {{0.02f, 0.0f}, {0.34f, 0.12f}, {0.4f, 0.26f}, {0.28f, 0.5f}, {0.12f, 0.75f}, {0.01f, 1.0f}}, 12);
    return mesh;
}

MeshData chain(float length) {
    MeshData mesh;
    lathe(mesh, {{0.034f, -length}, {0.034f, 0.0f}}, 10);
    const int links = static_cast<int>(length / 0.24f);
    for (int k = 0; k < links; ++k) {
        Transform t;
        t.position = {0, -0.24f * (static_cast<float>(k) + 0.5f), 0};
        t.rotation = Quat::axisAngle({0, 1, 0}, k % 2 == 0 ? 0.0f : kPi * 0.5f) * kLying;
        t.scale = {0.62f, 1.0f, 1.25f};
        append(mesh, torus(0.095f, 0.024f, 12, 6, kGrey, 0.4f), t);
    }
    return finished(mesh, 0.5f);
}

}
