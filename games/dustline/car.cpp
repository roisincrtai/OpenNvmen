#include "car.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

namespace dustline {

namespace physics = numen::physics;
using numen::Quat;
using numen::Vec2;
using numen::Vec3;

namespace {

constexpr float kWheelBase = 1.27f;
constexpr float kWheelTrack = 0.775f;
constexpr float kWheelRadius = 0.32f;
constexpr float kWheelCentre = -0.19f;
constexpr float kMountHeight = 0.02f;

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float mix(float a, float b, float t) { return a + (b - a) * t; }

numen::Transform placed(Vec3 position, Quat rotation = {}, Vec3 scale = {1, 1, 1}) {
    numen::Transform t;
    t.position = position;
    t.rotation = rotation;
    t.scale = scale;
    return t;
}

struct Paint {
    Vec3 albedo;
    float roughness;
};

const Paint kWhite{{0.62f, 0.62f, 0.6f}, 0.22f};
const Paint kTeal{{0.0f, 0.17f, 0.21f}, 0.25f};
const Paint kOrange{{0.72f, 0.17f, 0.02f}, 0.24f};
const Paint kGlass{{0.014f, 0.016f, 0.019f}, 0.04f};
const Paint kTrim{{0.025f, 0.025f, 0.027f}, 0.55f};
const Paint kDirt{{0.25f, 0.21f, 0.17f}, 0.85f};

struct Station {
    float z;
    float w, yb, ym, yt, wr;
    bool cabin;
};

Station station(float z) {
    Station s;
    s.z = z;
    float a = std::fabs(z);
    float end = std::max(0.0f, (a - 1.5f) / 0.48f);
    s.w = 0.87f - 0.13f * end * end;
    float yb0 = -0.33f + 0.13f * smooth(1.6f, 1.98f, a);
    float yb = yb0;
    for (float zc : {kWheelBase, -kWheelBase}) {
        float dz = z - zc;
        float r = 0.4f;
        if (std::fabs(dz) < r) yb = std::max(yb, kWheelCentre + std::sqrt(r * r - dz * dz));
    }
    s.yb = yb;
    if (z > 0.75f) s.ym = 0.44f - 0.22f * std::pow((z - 0.75f) / 1.23f, 1.5f);
    else if (z < -1.7f) s.ym = 0.45f - 0.07f * (-z - 1.7f) / 0.28f;
    else s.ym = 0.44f + 0.01f * smooth(0.75f, -1.7f, z);
    float yt;
    if (z > 0.75f) yt = s.ym;
    else if (z > -0.25f) yt = mix(s.ym, 0.9f, std::pow((0.75f - z) / 1.0f, 0.85f));
    else if (z > -1.5f) yt = 0.9f + 0.012f * std::sin((z + 0.25f) / -1.25f * numen::kPi);
    else yt = mix(0.9f, s.ym + 0.02f, std::pow(std::min((-1.5f - z) / 0.44f, 1.0f), 1.4f));
    s.yt = std::max(yt, s.ym + 0.02f);
    s.cabin = s.yt - s.ym > 0.06f;
    s.wr = mix(s.w * 0.93f, std::min(0.7f, s.w * 0.85f), smooth(0.0f, 0.2f, s.yt - s.ym));
    return s;
}

std::array<Vec2, 16> profile(const Station &s) {
    float w = s.w;
    float s2 = std::min(0.14f, s.ym - 0.05f);
    float s1 = std::min(0.02f, s2 - 0.1f);
    std::array<Vec2, 16> p{};
    p[0] = {0, s.yb};
    p[1] = {0.85f * w, s.yb};
    p[2] = {w, std::min(s.yb + 0.12f, s1 - 0.01f)};
    p[3] = {w, s1};
    p[4] = {w, s1};
    p[5] = {w, s2};
    p[6] = {w, s2};
    p[7] = {w, std::max(s.ym - 0.1f, s2 + 0.005f)};
    p[8] = {0.97f * w, s.ym};
    p[9] = {0.97f * w, s.ym};
    p[10] = {0.93f * w, s.ym + 0.012f};
    p[11] = {0.93f * w, s.ym + 0.012f};
    p[12] = {s.wr, s.yt - 0.045f};
    p[13] = {s.wr, s.yt - 0.045f};
    p[14] = {0.9f * s.wr, s.yt};
    p[15] = {0, s.yt + 0.015f};
    for (std::size_t k = 1; k < 16; ++k) p[k].y = std::max(p[k].y, p[k - 1].y + 0.003f);
    p[4] = p[3];
    p[6] = p[5];
    p[9] = p[8];
    p[11] = p[10];
    p[13] = p[12];
    return p;
}

void addSmooth(numen::render::MeshData &out, const std::vector<Vec3> &positions, const std::vector<Vec3> &albedo, const std::vector<float> &roughness,
               const std::vector<std::array<std::uint32_t, 3>> &triangles) {
    std::vector<Vec3> normals(positions.size(), Vec3{});
    for (const auto &t : triangles) {
        Vec3 n = cross(positions[t[1]] - positions[t[0]], positions[t[2]] - positions[t[0]]);
        for (std::uint32_t i : t) normals[i] = normals[i] + n;
    }
    std::uint32_t base = std::uint32_t(out.vertexCount());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        numen::render::Vertex v;
        v.position = positions[i];
        float l = numen::length(normals[i]);
        v.normal = l > 1e-8f ? normals[i] / l : Vec3{0, 1, 0};
        v.albedo = albedo[i];
        v.roughness = roughness[i];
        out.add(v);
    }
    for (const auto &t : triangles) out.triangle(base + t[0], base + t[1], base + t[2]);
}

void addBox(numen::render::MeshData &out, Vec3 size, Vec3 at, const Paint &paint, Quat rotation = {}) {
    numen::render::append(out, numen::render::box(size, paint.albedo, paint.roughness), placed(at, rotation));
}

void lathe(numen::render::MeshData &out, const std::vector<Vec2> &profile, int segments, const Paint &paint,
           const std::function<float(int, int)> &bump) {
    std::vector<Vec3> positions;
    std::vector<Vec3> albedo;
    std::vector<float> roughness;
    std::vector<std::array<std::uint32_t, 3>> triangles;
    int n = int(profile.size());
    for (int s = 0; s <= segments; ++s) {
        float a = float(s % segments) / float(segments) * 2 * numen::kPi;
        for (int k = 0; k < n; ++k) {
            float r = profile[std::size_t(k)].x + (bump ? bump(s % segments, k) : 0.0f);
            positions.push_back(Vec3{profile[std::size_t(k)].y, r * std::cos(a), r * std::sin(a)});
            albedo.push_back(paint.albedo);
            roughness.push_back(paint.roughness);
        }
    }
    for (int s = 0; s < segments; ++s)
        for (int k = 0; k + 1 < n; ++k) {
            std::uint32_t a = std::uint32_t(s * n + k), b = a + 1, c = a + std::uint32_t(n), d = c + 1;
            triangles.push_back({a, c, b});
            triangles.push_back({b, c, d});
        }
    addSmooth(out, positions, albedo, roughness, triangles);
}

}

float carGround() { return kWheelCentre - kWheelRadius; }

physics::VehicleSettings carSettings(physics::World &world, Vec3 position, Quat rotation) {
    physics::BodySettings body;
    body.type = physics::BodyType::Dynamic;
    std::vector<physics::CompoundChild> parts;
    parts.push_back({physics::Shape::box(Vec3{0.86f, 0.3f, 1.98f}), physics::Pose{Vec3{0, 0.03f, 0}, Quat{}}});
    parts.push_back({physics::Shape::box(Vec3{0.68f, 0.22f, 0.95f}), physics::Pose{Vec3{0, 0.55f, -0.6f}, Quat{}}});
    body.shape = physics::Shape::compound(parts);
    body.position = position;
    body.rotation = rotation;
    body.mass = 1230;
    body.friction = 0.45f;
    body.restitution = 0.05f;
    body.angularDamping = 0.15f;
    body.linearDamping = 0.01f;
    body.continuous = true;
    body.allowSleep = false;
    body.layer = 2;
    physics::VehicleSettings vs;
    vs.chassis = world.createBody(body);
    for (Vec3 p : {Vec3{-kWheelTrack, kMountHeight, kWheelBase}, Vec3{kWheelTrack, kMountHeight, kWheelBase}, Vec3{-kWheelTrack, kMountHeight, -kWheelBase},
                   Vec3{kWheelTrack, kMountHeight, -kWheelBase}}) {
        physics::WheelSettings w;
        bool front = p.z > 0;
        w.position = p;
        w.radius = kWheelRadius;
        w.width = 0.21f;
        w.mass = 17;
        w.restLength = 0.3f;
        w.minLength = 0.1f;
        w.maxLength = 0.42f;
        w.stiffness = front ? 36000 : 32000;
        w.compressionDamping = 3400;
        w.reboundDamping = 4600;
        w.maxSteer = front ? 0.55f : 0.0f;
        w.driven = true;
        w.brakeTorque = front ? 2600 : 1700;
        w.handbrakeTorque = front ? 0 : 3200;
        w.tyre.friction = 0.82f;
        w.tyre.longitudinal = {9, 1.6f, 0.9f};
        w.tyre.lateral = {8.5f, 1.35f, -0.4f};
        w.tyre.rollingResistance = 0.02f;
        vs.wheels.push_back(w);
    }
    vs.antiRoll = {{0, 1, 14000}, {2, 3, 11000}};
    vs.engine.torqueCurve = {{900, 190}, {1800, 255}, {2800, 330}, {3800, 380}, {4800, 395}, {5800, 370}, {7200, 300}};
    vs.engine.idleRpm = 950;
    vs.engine.maxRpm = 7400;
    vs.engine.inertia = 0.16f;
    vs.gearbox.ratios = {3.3f, 2.25f, 1.7f, 1.33f, 1.08f, 0.9f};
    vs.gearbox.finalDrive = 4.1f;
    vs.gearbox.shiftUpRpm = 6900;
    vs.gearbox.shiftDownRpm = 3300;
    vs.gearbox.shiftTime = 0.12f;
    vs.drag = 0.42f;
    vs.mask = ~std::uint32_t(2);
    return vs;
}

numen::render::MeshData carBody() {
    numen::render::MeshData out;
    const int stations = 56;
    std::vector<Station> st;
    std::vector<std::array<Vec2, 16>> rings;
    for (int i = 0; i <= stations; ++i) {
        float z = -1.98f + 3.96f * float(i) / float(stations);
        st.push_back(station(z));
        rings.push_back(profile(st.back()));
    }
    struct Group {
        int from, to;
        int kind;
    };
    const Group groups[] = {{0, 3, 0}, {4, 5, 1}, {6, 8, 2}, {9, 10, 3}, {11, 12, 4}, {13, 15, 5}};
    for (float side : {1.0f, -1.0f})
        for (const Group &g : groups) {
            std::vector<Vec3> positions;
            std::vector<Vec3> albedo;
            std::vector<float> roughness;
            std::vector<std::array<std::uint32_t, 3>> triangles;
            int n = g.to - g.from + 1;
            for (int i = 0; i <= stations; ++i)
                for (int k = g.from; k <= g.to; ++k) {
                    Vec2 p = rings[std::size_t(i)][std::size_t(k)];
                    Vec3 at{p.x * side, p.y, st[std::size_t(i)].z};
                    positions.push_back(at);
                    Paint paint = kWhite;
                    if (g.kind == 1) paint = kTeal;
                    if (g.kind == 3) paint = kTrim;
                    if (g.kind == 4) paint = st[std::size_t(i)].cabin ? kGlass : kWhite;
                    if (g.kind == 5) paint = st[std::size_t(i)].cabin && st[std::size_t(i)].yt > 0.8f ? kOrange : kWhite;
                    if (g.kind == 0) {
                        float dirt = 0.85f * smooth(-0.12f, -0.33f, p.y);
                        paint.albedo = paint.albedo * (1 - dirt) + kDirt.albedo * dirt;
                        paint.roughness = mix(paint.roughness, kDirt.roughness, dirt);
                    }
                    albedo.push_back(paint.albedo);
                    roughness.push_back(paint.roughness);
                }
            for (int i = 0; i < stations; ++i)
                for (int k = 0; k + 1 < n; ++k) {
                    std::uint32_t a = std::uint32_t(i * n + k), b = a + 1, c = a + std::uint32_t(n), d = c + 1;
                    if (side > 0) {
                        triangles.push_back({a, b, c});
                        triangles.push_back({b, d, c});
                    } else {
                        triangles.push_back({a, c, b});
                        triangles.push_back({b, c, d});
                    }
                }
            addSmooth(out, positions, albedo, roughness, triangles);
        }
    for (int end : {0, stations}) {
        const auto &ring = rings[std::size_t(end)];
        float z = st[std::size_t(end)].z;
        float facing = end == 0 ? -1.0f : 1.0f;
        std::vector<Vec2> loop;
        for (int k = 0; k < 16; ++k) loop.push_back(ring[std::size_t(k)]);
        for (int k = 15; k >= 0; --k) loop.push_back(Vec2{-ring[std::size_t(k)].x, ring[std::size_t(k)].y});
        Vec2 centre{0, (ring[0].y + ring[15].y) * 0.5f};
        std::uint32_t base = std::uint32_t(out.vertexCount());
        numen::render::Vertex c;
        c.position = Vec3{centre.x, centre.y, z};
        c.normal = Vec3{0, 0, facing};
        c.albedo = kWhite.albedo;
        c.roughness = kWhite.roughness;
        out.add(c);
        for (Vec2 p : loop) {
            numen::render::Vertex v = c;
            v.position = Vec3{p.x, p.y, z};
            out.add(v);
        }
        for (std::size_t k = 0; k + 1 < loop.size(); ++k) {
            std::uint32_t a = base + 1 + std::uint32_t(k), b = a + 1;
            Vec3 pa{loop[k].x, loop[k].y, z}, pb{loop[k + 1].x, loop[k + 1].y, z};
            Vec3 n = cross(pa - c.position, pb - c.position);
            if (n.z * facing >= 0) out.triangle(base, a, b);
            else out.triangle(base, b, a);
        }
    }
    float front = 1.98f, rear = -1.98f;
    addBox(out, Vec3{1.66f, 0.24f, 0.2f}, Vec3{0, -0.2f, front - 0.02f}, kTrim);
    addBox(out, Vec3{1.62f, 0.22f, 0.18f}, Vec3{0, -0.19f, rear + 0.02f}, kTrim);
    addBox(out, Vec3{0.9f, 0.12f, 0.02f}, Vec3{0, 0.1f, front + 0.005f}, Paint{{0.02f, 0.02f, 0.02f}, 0.4f});
    for (float x : {-0.55f, 0.55f}) {
        addBox(out, Vec3{0.32f, 0.11f, 0.03f}, Vec3{x, 0.13f, front + 0.0f}, Paint{{0.8f, 0.8f, 0.78f}, 0.05f});
        addBox(out, Vec3{0.28f, 0.08f, 0.03f}, Vec3{x * 1.05f, 0.27f, rear - 0.0f}, Paint{{0.35f, 0.01f, 0.01f}, 0.1f});
    }
    for (float x : {-0.42f, -0.14f, 0.14f, 0.42f}) {
        numen::render::append(out, numen::render::cylinder(0.095f, 0.07f, 20, kTrim.albedo, kTrim.roughness),
                              placed(Vec3{x, -0.02f, front + 0.06f}, Quat::axisAngle(Vec3{1, 0, 0}, numen::kPi * 0.5f)));
        numen::render::append(out, numen::render::cylinder(0.08f, 0.005f, 20, Vec3{0.85f, 0.85f, 0.82f}, 0.04f),
                              placed(Vec3{x, -0.02f, front + 0.131f}, Quat::axisAngle(Vec3{1, 0, 0}, numen::kPi * 0.5f)));
    }
    for (float side : {-1.0f, 1.0f}) {
        addBox(out, Vec3{0.18f, 0.1f, 0.08f}, Vec3{side * 0.95f, 0.53f, 0.6f}, kWhite);
        addBox(out, Vec3{0.01f, 0.3f, 0.5f}, Vec3{side * 0.875f, 0.2f, -0.3f}, Paint{{0.75f, 0.75f, 0.72f}, 0.3f});
        addBox(out, Vec3{0.012f, 0.16f, 0.06f}, Vec3{side * 0.88f, 0.2f, -0.42f}, kTrim);
        addBox(out, Vec3{0.012f, 0.16f, 0.06f}, Vec3{side * 0.88f, 0.2f, -0.18f}, kTrim);
        for (float z : {kWheelBase - 0.5f, -kWheelBase - 0.5f})
            addBox(out, Vec3{0.24f, 0.26f, 0.01f}, Vec3{side * kWheelTrack, -0.36f, z}, Paint{{0.05f, 0.08f, 0.2f}, 0.7f});
    }
    addBox(out, Vec3{1.36f, 0.03f, 0.26f}, Vec3{0, 0.95f, -1.48f}, kTrim, Quat::axisAngle(Vec3{1, 0, 0}, -0.12f));
    for (float x : {-0.55f, 0.55f}) addBox(out, Vec3{0.03f, 0.08f, 0.2f}, Vec3{x, 0.92f, -1.44f}, kTrim);
    addBox(out, Vec3{0.3f, 0.05f, 0.25f}, Vec3{0, 0.93f, -0.3f}, kTrim);
    numen::render::append(out, numen::render::cylinder(0.045f, 0.18f, 14, Vec3{0.3f, 0.3f, 0.3f}, 0.3f),
                          placed(Vec3{0.5f, -0.28f, rear - 0.02f}, Quat::axisAngle(Vec3{1, 0, 0}, -numen::kPi * 0.5f)));
    addBox(out, Vec3{1.5f, 0.04f, 3.3f}, Vec3{0, -0.335f, 0}, Paint{{0.03f, 0.03f, 0.03f}, 0.7f});
    return out;
}

numen::render::MeshData carWheel() {
    numen::render::MeshData out;
    std::vector<Vec2> tyre = {{0.215f, -0.104f}, {0.26f, -0.107f}, {0.296f, -0.102f}, {0.314f, -0.085f}, {0.32f, -0.06f}, {0.322f, -0.02f},
                              {0.322f, 0.02f},   {0.32f, 0.06f},   {0.314f, 0.085f},  {0.296f, 0.102f}, {0.26f, 0.107f}, {0.215f, 0.104f}};
    Paint rubber{{0.028f, 0.027f, 0.026f}, 0.88f};
    lathe(out, tyre, 64, rubber, [](int s, int k) {
        if (k < 4 || k > 7) return 0.0f;
        bool left = k < 6;
        int block = (s + (left ? 0 : 1)) / 2;
        return (block % 2 == 0) ? 0.0f : -0.007f;
    });
    Paint rim{{0.58f, 0.58f, 0.56f}, 0.33f};
    Paint dark{{0.04f, 0.04f, 0.045f}, 0.6f};
    lathe(out, {{0.215f, 0.1f}, {0.2f, 0.092f}, {0.19f, 0.06f}}, 40, rim, nullptr);
    lathe(out, {{0.19f, -0.06f}, {0.2f, -0.092f}, {0.215f, -0.1f}}, 40, rim, nullptr);
    for (float x : {-1.0f, 1.0f}) {
        numen::render::append(out, numen::render::cylinder(0.19f, 0.004f, 32, dark.albedo, dark.roughness),
                              placed(Vec3{x * 0.055f, 0, 0}, Quat::axisAngle(Vec3{0, 0, 1}, numen::kPi * 0.5f)));
        numen::render::append(out, numen::render::cylinder(0.06f, 0.03f, 20, rim.albedo, rim.roughness),
                              placed(Vec3{x * 0.055f, 0, 0}, Quat::axisAngle(Vec3{0, 0, 1}, -x * numen::kPi * 0.5f)));
        for (int k = 0; k < 6; ++k) {
            float a = float(k) / 6 * 2 * numen::kPi;
            Quat spin = Quat::axisAngle(Vec3{1, 0, 0}, a);
            Vec3 mid = spin.rotate(Vec3{x * 0.07f, 0.125f, 0});
            addBox(out, Vec3{0.02f, 0.14f, 0.045f}, mid, rim, spin);
        }
    }
    return out;
}

}
