#include "car.hpp"

#include "noise.hpp"
#include "texture.hpp"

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

const Paint kWhite{{0.7f, 0.7f, 0.68f}, 0.07f};
const Paint kTeal{{0.02f, 0.2f, 0.25f}, 0.14f};
const Paint kOrange{{0.78f, 0.18f, 0.02f}, 0.08f};
const Paint kGlass{{0.012f, 0.014f, 0.016f}, 0.03f};
const Paint kTrim{{0.025f, 0.025f, 0.027f}, 0.5f};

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

namespace {

enum class Coat { White, Teal, Orange, Trim, Glass };

struct Finish {
    Vec3 albedo;
    float roughness;
    float metalness;
};

Finish finishOf(Coat c) {
    switch (c) {
    case Coat::White: return {kWhite.albedo, kWhite.roughness, 0};
    case Coat::Teal: return {kTeal.albedo, kTeal.roughness, 0.5f};
    case Coat::Orange: return {kOrange.albedo, kOrange.roughness, 0};
    case Coat::Trim: return {kTrim.albedo, kTrim.roughness, 0};
    case Coat::Glass: return {kGlass.albedo, kGlass.roughness, 0};
    }
    return {kWhite.albedo, kWhite.roughness, 0};
}

const numen::procedural::Noise &grime() {
    static const numen::procedural::Noise noise(77);
    return noise;
}

float exposure(Vec3 p, Vec3 n) {
    float low = std::pow(smooth(0.42f, -0.34f, p.y), 1.6f);
    float spray = 0;
    for (float zc : {kWheelBase, -kWheelBase}) {
        float g = (p.z - (zc - 0.55f)) / 0.5f;
        spray = std::max(spray, std::exp(-g * g) * smooth(0.55f, -0.15f, p.y) * smooth(0.45f, 0.8f, std::fabs(p.x)));
    }
    float rear = smooth(-0.3f, -0.85f, n.z) * 0.8f;
    float front = smooth(0.4f, 0.9f, n.z) * smooth(0.35f, -0.2f, p.y) * 0.6f;
    float top = smooth(0.6f, 0.95f, n.y) * 0.3f;
    return std::min(1.0f, low + spray * 0.7f + rear + front + top);
}

bool wiped(Vec3 p) {
    for (float x : {-0.4f, 0.14f}) {
        Vec3 pivot{x, 0.46f, 0.69f};
        float d = numen::length(p - pivot);
        if (p.y > pivot.y + 0.01f && d < 0.6f) return true;
    }
    return false;
}

float coverage(Vec3 p, Vec3 n, float level, bool glass) {
    if (level <= 0) return 0;
    const auto &noise = grime();
    float streak = 0.5f + 0.5f * noise.value(Vec2{p.z * 3.1f + p.x * 0.7f, p.y * 21.0f});
    float fleck = 0.5f + 0.5f * noise.value(Vec2{p.z * 17.0f + p.x * 9.0f, p.y * 55.0f}, 3);
    float m = 0.45f + 0.4f * streak + 0.3f * fleck;
    float e = exposure(p, n);
    if (glass) {
        e *= 0.8f;
        if (n.z > 0.2f && wiped(p)) e *= 0.08f;
    }
    float c = std::clamp((e * m - (1 - level) * 0.9f - 0.05f) / 0.25f, 0.0f, 1.0f);
    return c * smooth(0.0f, 0.15f, level) * 0.94f;
}

void soil(numen::render::Vertex &v, float level, bool glass) {
    float c = coverage(v.position, v.normal, level, glass);
    if (c <= 0) return;
    float mud = std::pow(smooth(0.1f, -0.34f, v.position.y), 2.0f);
    Vec3 dust = Vec3{0.46f, 0.42f, 0.35f} * (1 - mud) + Vec3{0.27f, 0.23f, 0.18f} * mud;
    v.albedo = v.albedo * (1 - c) + dust * c;
    v.roughness = mix(v.roughness, 0.93f, c);
    v.metalness *= 1 - c;
}

struct Row {
    int seg;
    float t;
    bool gap;
};

std::vector<Row> rowsOf(std::initializer_list<int> pieces) {
    std::vector<Row> rows;
    int seg = 0;
    for (int n : pieces) {
        for (int k = 0; k < n; ++k) rows.push_back({seg, float(k) / float(n), false});
        ++seg;
    }
    rows.push_back({seg - 1, 1.0f, false});
    return rows;
}

struct Cut {
    float z;
    unsigned kinds;
};

const Cut kCuts[] = {{0.70f, 0b001110u}, {-0.62f, 0b001110u}, {0.80f, 0b110000u}, {1.86f, 0b110000u}, {-1.47f, 0b100000u}};
constexpr float kDoorFront = 0.70f;
constexpr float kDoorRear = -0.62f;

struct Slice {
    float z;
    unsigned gaps;
};

std::vector<Slice> slices() {
    std::vector<Slice> out;
    const int stations = 110;
    for (int i = 0; i <= stations; ++i) {
        float z = -1.98f + 3.96f * float(i) / float(stations);
        bool near = false;
        for (const Cut &c : kCuts) near = near || std::fabs(z - c.z) < 0.02f;
        if (!near || i == 0 || i == stations) out.push_back({z, 0});
    }
    for (const Cut &c : kCuts) {
        out.push_back({c.z - 0.007f, 0});
        out.push_back({c.z, c.kinds});
        out.push_back({c.z + 0.007f, 0});
    }
    std::sort(out.begin(), out.end(), [](const Slice &a, const Slice &b) { return a.z < b.z; });
    return out;
}

Coat coatOf(int kind, int row, const Station &s) {
    switch (kind) {
    case 1: return Coat::Teal;
    case 3: return Coat::Trim;
    case 4:
        if (!s.cabin) return Coat::White;
        return std::fabs(s.z - kDoorRear) < 0.045f ? Coat::Trim : Coat::Glass;
    case 5: {
        if (!s.cabin) return Coat::White;
        bool screen = s.z > -0.2f && s.z < 0.72f;
        bool back = s.z < -1.52f;
        if ((screen || back) && row > 1) return Coat::Glass;
        return s.yt > 0.8f ? Coat::Orange : Coat::White;
    }
    default: return Coat::White;
    }
}

std::vector<Vec3> gridNormals(const std::vector<Vec3> &p, int columns, int rows, bool flip) {
    std::vector<Vec3> n(p.size(), Vec3{});
    for (int i = 0; i + 1 < columns; ++i)
        for (int r = 0; r + 1 < rows; ++r) {
            std::size_t a = std::size_t(i * rows + r), b = a + 1, c = a + std::size_t(rows), d = c + 1;
            Vec3 f1 = cross(p[b] - p[a], p[c] - p[a]);
            Vec3 f2 = cross(p[d] - p[b], p[c] - p[b]);
            if (flip) {
                f1 = f1 * -1.0f;
                f2 = f2 * -1.0f;
            }
            for (std::size_t k : {a, b, c}) n[k] = n[k] + f1;
            for (std::size_t k : {b, d, c}) n[k] = n[k] + f2;
        }
    for (Vec3 &v : n) {
        float l = numen::length(v);
        v = l > 1e-9f ? v / l : Vec3{0, 1, 0};
    }
    return n;
}

void soilFrom(numen::render::MeshData &out, std::size_t from, float level) {
    for (std::size_t k = from; k < out.vertexCount(); ++k) {
        numen::render::Vertex v = out.vertex(k);
        soil(v, level, false);
        float *f = out.vertices.data() + k * numen::render::kVertexFloats;
        f[6] = v.albedo.x;
        f[7] = v.albedo.y;
        f[8] = v.albedo.z;
        f[9] = v.roughness;
        f[10] = v.metalness;
    }
}

}

numen::render::MeshData carShell(float dirt) {
    numen::render::MeshData out;
    std::vector<Slice> cuts = slices();
    std::vector<Station> st;
    std::vector<std::array<Vec2, 16>> rings;
    for (const Slice &c : cuts) {
        st.push_back(station(c.z));
        rings.push_back(profile(st.back()));
    }
    int columns = int(cuts.size());
    struct Group {
        int from;
        int kind;
        std::vector<Row> rows;
    };
    std::vector<Group> groups;
    groups.push_back({0, 0, rowsOf({2, 3, 3})});
    {
        std::vector<Row> door;
        for (float t : {0.0f, 0.05f, 0.1f, 0.4f, 0.7f}) door.push_back({0, t, t == 0.05f});
        door.push_back({0, 1.0f, false});
        groups.push_back({4, 1, door});
    }
    groups.push_back({6, 2, rowsOf({5, 3})});
    groups.push_back({9, 3, rowsOf({2})});
    groups.push_back({11, 4, rowsOf({6})});
    groups.push_back({13, 5, rowsOf({6, 8})});
    for (float side : {1.0f, -1.0f})
        for (const Group &g : groups) {
            int rows = int(g.rows.size());
            std::vector<Vec3> p;
            std::vector<Coat> coat;
            std::vector<char> gap;
            for (int i = 0; i < columns; ++i)
                for (int r = 0; r < rows; ++r) {
                    const Row &row = g.rows[std::size_t(r)];
                    Vec2 a = rings[std::size_t(i)][std::size_t(g.from + row.seg)];
                    Vec2 b = rings[std::size_t(i)][std::size_t(g.from + row.seg + 1)];
                    Vec2 q = a + (b - a) * row.t;
                    p.push_back(Vec3{q.x * side, q.y, st[std::size_t(i)].z});
                    coat.push_back(coatOf(g.kind, r, st[std::size_t(i)]));
                    float z = st[std::size_t(i)].z;
                    bool cut = (cuts[std::size_t(i)].gaps >> unsigned(g.kind)) & 1u;
                    if (g.kind == 4 && coat.back() == Coat::Glass) cut = false;
                    bool sill = row.gap && z < kDoorFront && z > kDoorRear;
                    gap.push_back(char(cut || sill));
                }
            bool flip = side < 0;
            std::vector<Vec3> n = gridNormals(p, columns, rows, flip);
            for (std::size_t k = 0; k < p.size(); ++k)
                if (gap[k]) p[k] = p[k] - n[k] * 0.006f;
            n = gridNormals(p, columns, rows, flip);
            std::uint32_t base = std::uint32_t(out.vertexCount());
            for (int i = 0; i < columns; ++i)
                for (int r = 0; r < rows; ++r) {
                    std::size_t k = std::size_t(i * rows + r);
                    Finish f = finishOf(coat[k]);
                    bool glass = coat[k] == Coat::Glass;
                    if (glass) {
                        bool edge = r == 0 || r == rows - 1;
                        for (int di : {-1, 1}) {
                            int j = i + di;
                            if (j >= 0 && j < columns && coat[std::size_t(j * rows + r)] != Coat::Glass) edge = true;
                        }
                        for (int dr : {-1, 1}) {
                            int j = r + dr;
                            if (j >= 0 && j < rows && coat[std::size_t(i * rows + j)] != Coat::Glass) edge = true;
                        }
                        if (edge) f = {Vec3{0.008f, 0.008f, 0.009f}, 0.3f, 0};
                    }
                    numen::render::Vertex v;
                    v.position = p[k];
                    v.normal = n[k];
                    v.albedo = f.albedo;
                    v.roughness = f.roughness;
                    v.metalness = f.metalness;
                    if (gap[k]) {
                        v.albedo = Vec3{0.012f, 0.012f, 0.012f};
                        v.roughness = 0.7f;
                        v.metalness = 0;
                        v.occlusion = 0.35f;
                    }
                    if (g.kind == 0) v.occlusion *= mix(1.0f, 0.6f, smooth(-0.2f, -0.33f, v.position.y));
                    soil(v, dirt, glass);
                    out.add(v);
                }
            for (int i = 0; i + 1 < columns; ++i)
                for (int r = 0; r + 1 < rows; ++r) {
                    std::uint32_t a = base + std::uint32_t(i * rows + r), b = a + 1, c = a + std::uint32_t(rows), d = c + 1;
                    if (!flip) {
                        out.triangle(a, b, c);
                        out.triangle(b, d, c);
                    } else {
                        out.triangle(a, c, b);
                        out.triangle(b, c, d);
                    }
                }
        }
    for (int end : {0, columns - 1}) {
        const auto &ring = rings[std::size_t(end)];
        float z = st[std::size_t(end)].z;
        float facing = end == 0 ? -1.0f : 1.0f;
        std::vector<Vec2> loop;
        for (int k = 0; k < 16; ++k) loop.push_back(ring[std::size_t(k)]);
        for (int k = 15; k >= 0; --k) loop.push_back(Vec2{-ring[std::size_t(k)].x, ring[std::size_t(k)].y});
        Vec2 centre{0, (ring[0].y + ring[15].y) * 0.5f};
        const float steps[] = {0.0f, 0.3f, 0.55f, 0.75f, 0.9f, 1.0f};
        std::uint32_t base = std::uint32_t(out.vertexCount());
        std::size_t around = loop.size();
        for (float t : steps)
            for (std::size_t k = 0; k < around; ++k) {
                Vec2 q = centre + (loop[k] - centre) * t;
                numen::render::Vertex v;
                v.position = Vec3{q.x, q.y, z};
                v.normal = Vec3{0, 0, facing};
                v.albedo = kWhite.albedo;
                v.roughness = kWhite.roughness;
                soil(v, dirt, false);
                out.add(v);
            }
        for (std::size_t s = 0; s + 1 < std::size(steps); ++s)
            for (std::size_t k = 0; k + 1 < around; ++k) {
                std::uint32_t a = base + std::uint32_t(s * around + k), b = a + 1, c = a + std::uint32_t(around), d = c + 1;
                Vec3 pa = out.vertex(a).position, pc = out.vertex(c).position, pd = out.vertex(d).position;
                Vec3 nn = cross(pc - pa, pd - pa);
                if (nn.z * facing >= 0) {
                    out.triangle(a, c, d);
                    out.triangle(a, d, b);
                } else {
                    out.triangle(a, d, c);
                    out.triangle(a, b, d);
                }
            }
    }
    std::size_t parts = out.vertexCount();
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
        addBox(out, Vec3{0.18f, 0.1f, 0.08f}, Vec3{side * 0.95f, 0.53f, 0.6f}, Paint{kWhite.albedo, 0.1f});
        addBox(out, Vec3{0.012f, 0.03f, 0.13f}, Vec3{side * 0.885f, 0.26f, 0.25f}, kTrim);
        for (float z : {kWheelBase - 0.5f, -kWheelBase - 0.5f})
            addBox(out, Vec3{0.24f, 0.26f, 0.01f}, Vec3{side * kWheelTrack, -0.36f, z}, Paint{{0.05f, 0.08f, 0.2f}, 0.7f});
    }
    for (float x : {-0.4f, 0.14f}) {
        Quat lie = Quat::axisAngle(Vec3{0, 1, 0}, 0.08f);
        addBox(out, Vec3{0.52f, 0.012f, 0.018f}, Vec3{x + 0.25f, 0.475f, 0.67f}, kTrim, lie);
        numen::render::append(out, numen::render::cylinder(0.012f, 0.03f, 10, kTrim.albedo, kTrim.roughness), placed(Vec3{x, 0.46f, 0.7f}));
    }
    addBox(out, Vec3{1.36f, 0.03f, 0.26f}, Vec3{0, 0.95f, -1.48f}, kTrim, Quat::axisAngle(Vec3{1, 0, 0}, -0.12f));
    for (float x : {-0.55f, 0.55f}) addBox(out, Vec3{0.03f, 0.08f, 0.2f}, Vec3{x, 0.92f, -1.44f}, kTrim);
    addBox(out, Vec3{0.3f, 0.05f, 0.25f}, Vec3{0, 0.93f, -0.3f}, kTrim);
    numen::render::append(out, numen::render::cylinder(0.045f, 0.18f, 14, Vec3{0.3f, 0.3f, 0.3f}, 0.3f),
                          placed(Vec3{0.5f, -0.28f, rear - 0.02f}, Quat::axisAngle(Vec3{1, 0, 0}, -numen::kPi * 0.5f)));
    addBox(out, Vec3{1.5f, 0.04f, 3.3f}, Vec3{0, -0.335f, 0}, Paint{{0.03f, 0.03f, 0.03f}, 0.7f});
    soilFrom(out, parts, dirt);
    return out;
}

namespace {

bool lacquered(const float *v) {
    float r = v[9];
    float light = v[6] * 0.2126f + v[7] * 0.7152f + v[8] * 0.0722f;
    return r >= 0.06f && r <= 0.2f && light > 0.03f;
}

}

numen::render::MeshData carBody(float dirt, int part) {
    numen::render::MeshData all = carShell(dirt);
    numen::render::MeshData out;
    constexpr std::size_t n = numen::render::kVertexFloats;
    bool surface = all.hasSurface();
    std::vector<std::uint32_t> remap(all.vertexCount(), 0xffffffffu);
    for (std::size_t t = 0; t + 2 < all.indices.size(); t += 3) {
        bool coated = true;
        for (int k = 0; k < 3; ++k) coated = coated && lacquered(&all.vertices[all.indices[t + std::size_t(k)] * n]);
        if (coated != (part == 0)) continue;
        std::uint32_t corner[3];
        for (int k = 0; k < 3; ++k) {
            std::uint32_t i = all.indices[t + std::size_t(k)];
            if (remap[i] == 0xffffffffu) {
                remap[i] = std::uint32_t(out.vertexCount());
                const float *v = &all.vertices[i * n];
                out.vertices.insert(out.vertices.end(), v, v + n);
                if (part == 0) {
                    float &r = out.vertices[out.vertices.size() - n + 9];
                    r = std::min(0.36f + 2 * (r - 0.07f), 0.6f);
                }
                if (surface) {
                    const float *u = &all.surface[i * numen::render::kSurfaceFloats];
                    out.surface.insert(out.surface.end(), u, u + numen::render::kSurfaceFloats);
                }
                out.bounds.include(Vec3{v[0], v[1], v[2]});
            }
            corner[k] = remap[i];
        }
        out.indices.insert(out.indices.end(), corner, corner + 3);
    }
    return out;
}

namespace {

constexpr int kTreadTiles = 8;
constexpr float kTreadV = 0.72f;
constexpr float kSideV = 0.75f;
constexpr float kTreadHalf = 0.085f;
constexpr float kShoulder = 0.314f;
constexpr float kBead = 0.215f;

std::uint8_t srgbByte(float linear) {
    float c = std::clamp(linear, 0.0f, 1.0f);
    float e = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1 / 2.4f) - 0.055f;
    return std::uint8_t(std::lround(e * 255));
}

std::uint8_t linearByte(float v) { return std::uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); }

}

numen::render::SurfaceMaps tyreMaps() {
    const int size = 256;
    numen::render::HeightMap height;
    height.width = size;
    height.height = size;
    height.texelMetres = 0.001f;
    height.values.assign(std::size_t(size * size), 0.0f);
    std::vector<float> groove(std::size_t(size * size), 0.0f);
    std::vector<float> side(std::size_t(size * size), 0.0f);
    const float tile = 2 * numen::kPi * 0.322f / float(kTreadTiles);
    const float pitch = tile / 4;
    const float column = 2 * kTreadHalf / 5;
    const float depth = 0.008f;
    const auto &noise = grime();
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            std::size_t k = std::size_t(y * size + x);
            float u = (float(x) + 0.5f) / float(size), v = (float(y) + 0.5f) / float(size);
            float along = u * tile;
            if (v < kTreadV) {
                float across = v / kTreadV * 2 * kTreadHalf;
                int col = std::min(4, int(across / column));
                float cx = across - float(col) * column;
                float shift = (col % 2) * pitch * 0.5f + (col == 2 ? pitch * 0.25f : 0.0f);
                float ca = std::fmod(along + shift + pitch * 4, pitch);
                float slot = col == 0 || col == 4 ? 0.0045f : 0.0035f;
                float d = std::min({cx - slot, column - slot - cx, ca - 0.0033f, pitch - 0.0033f - ca});
                float h;
                if (d < 0) {
                    h = -depth;
                    groove[k] = 1;
                } else {
                    float lift = smooth(0.0f, 0.0013f, d);
                    h = -depth + depth * lift;
                    groove[k] = 1 - lift;
                    float sipe = (ca - pitch * 0.5f) - (cx - column * 0.5f) * 0.55f;
                    if (std::fabs(sipe) < 0.0006f && d > 0.003f) {
                        h -= 0.004f;
                        groove[k] = std::max(groove[k], 0.5f);
                    }
                    h += 0.00025f * noise.value(Vec2{along * 900, across * 900}, 5);
                }
                height.values[k] = h;
            } else {
                float s = std::clamp((v - kSideV) / (1 - kSideV), 0.0f, 1.0f);
                side[k] = 1;
                float h = 0;
                if (s > 0.82f) h += 0.0004f * std::sin(s * 2 * numen::kPi * 30);
                if (s > 0.35f && s < 0.55f) {
                    int cu = int(along / 0.006f), cv = int(s / 0.03f);
                    if (numen::procedural::unit(numen::procedural::hash(cu, cv, 913u)) < 0.42f) h += 0.0005f;
                }
                h += 0.0001f * noise.value(Vec2{along * 600, s * 120}, 6);
                height.values[k] = h;
            }
        }
    numen::render::SurfaceMaps maps;
    maps.normal = numen::render::normalsFromHeight(height, 1.0f);
    std::vector<std::uint8_t> albedo(std::size_t(size * size * 4)), orm(std::size_t(size * size * 4));
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            std::size_t k = std::size_t(y * size + x);
            float u = (float(x) + 0.5f) / float(size), v = (float(y) + 0.5f) / float(size);
            float speck = 0.5f + 0.5f * noise.value(Vec2{u * 160, v * 160}, 8);
            Vec3 rubber{0.034f, 0.033f, 0.032f};
            Vec3 dust{0.2f, 0.18f, 0.15f};
            float dusty;
            float rough;
            float occlusion;
            if (side[k] > 0) {
                float s = std::clamp((v - kSideV) / (1 - kSideV), 0.0f, 1.0f);
                dusty = 0.35f * (1 - s) * speck + 0.08f;
                rough = 0.82f;
                occlusion = 1;
            } else {
                dusty = groove[k] * (0.45f + 0.35f * speck) + 0.05f * speck;
                rough = mix(0.72f, 0.95f, groove[k]);
                occlusion = mix(1.0f, 0.5f, groove[k]);
            }
            Vec3 c = rubber * (1 - dusty) + dust * dusty;
            albedo[k * 4 + 0] = srgbByte(c.x);
            albedo[k * 4 + 1] = srgbByte(c.y);
            albedo[k * 4 + 2] = srgbByte(c.z);
            albedo[k * 4 + 3] = 255;
            orm[k * 4 + 0] = linearByte(occlusion);
            orm[k * 4 + 1] = linearByte(rough);
            orm[k * 4 + 2] = 0;
            orm[k * 4 + 3] = 255;
        }
    maps.albedo = numen::render::makeTexture(size, size, numen::render::Encoding::Srgb, albedo);
    maps.orm = numen::render::makeTexture(size, size, numen::render::Encoding::Linear, orm);
    maps.metresPerTile = tile;
    return maps;
}

numen::render::MeshData carWheel(int part) {
    numen::render::MeshData out;
    if (part == 0) {
        std::vector<Vec2> tyre = {{0.215f, -0.104f}, {0.26f, -0.107f}, {0.296f, -0.102f}, {0.314f, -0.085f}, {0.318f, -0.07f}, {0.32f, -0.05f},
                                  {0.322f, -0.025f}, {0.322f, 0.0f},   {0.322f, 0.025f},  {0.32f, 0.05f},   {0.318f, 0.07f}, {0.314f, 0.085f},
                                  {0.296f, 0.102f},  {0.26f, 0.107f},  {0.215f, 0.104f}};
        const int segments = 96;
        int n = int(tyre.size());
        std::vector<Vec2> normal2(tyre.size());
        for (int k = 0; k < n; ++k) {
            Vec2 a = tyre[std::size_t(std::max(k - 1, 0))], b = tyre[std::size_t(std::min(k + 1, n - 1))];
            float dr = b.x - a.x, dx = b.y - a.y;
            float l = std::sqrt(dr * dr + dx * dx);
            normal2[std::size_t(k)] = Vec2{dx / l, -dr / l};
        }
        auto vOf = [&](int k, int strip) {
            Vec2 q = tyre[std::size_t(k)];
            if (strip == 1) return (q.y + kTreadHalf) / (2 * kTreadHalf) * kTreadV;
            float s = std::clamp((kShoulder - q.x) / (kShoulder - kBead), 0.0f, 1.0f);
            return kSideV + s * (0.98f - kSideV);
        };
        const int strips[3][2] = {{0, 3}, {3, 11}, {11, 14}};
        for (int strip = 0; strip < 3; ++strip) {
            int from = strips[strip][0], to = strips[strip][1];
            int rows = to - from + 1;
            std::uint32_t base = std::uint32_t(out.vertexCount());
            for (int s = 0; s <= segments; ++s) {
                float a = float(s) / float(segments) * 2 * numen::kPi;
                float ca = std::cos(a), sa = std::sin(a);
                for (int k = from; k <= to; ++k) {
                    Vec2 q = tyre[std::size_t(k)];
                    Vec2 nn = normal2[std::size_t(k)];
                    numen::render::Vertex v;
                    v.position = Vec3{q.y, q.x * ca, q.x * sa};
                    v.normal = Vec3{nn.y, nn.x * ca, nn.x * sa};
                    v.albedo = Vec3{1, 1, 1};
                    v.roughness = 0.85f;
                    v.uv = Vec2{float(s) / float(segments) * float(kTreadTiles), vOf(k, strip)};
                    v.tangent = numen::Vec4{0, -sa, ca, 1};
                    out.add(v);
                }
            }
            for (int s = 0; s < segments; ++s)
                for (int k = 0; k + 1 < rows; ++k) {
                    std::uint32_t a = base + std::uint32_t(s * rows + k), b = a + 1, c = a + std::uint32_t(rows), d = c + 1;
                    out.triangle(a, c, b);
                    out.triangle(b, c, d);
                }
        }
        numen::render::computeTangents(out);
        return out;
    }
    Paint rim{{0.6f, 0.6f, 0.58f}, 0.3f};
    Paint dark{{0.04f, 0.04f, 0.045f}, 0.6f};
    std::size_t start = out.vertexCount();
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
        for (int k = 0; k < 5; ++k) {
            float a = (float(k) + 0.5f) / 5 * 2 * numen::kPi;
            Vec3 at = Quat::axisAngle(Vec3{1, 0, 0}, a).rotate(Vec3{x * 0.072f, 0.04f, 0});
            numen::render::append(out, numen::render::cylinder(0.009f, 0.012f, 8, Vec3{0.7f, 0.7f, 0.68f}, 0.25f),
                                  placed(at, Quat::axisAngle(Vec3{0, 0, 1}, numen::kPi * 0.5f)));
        }
    }
    numen::render::append(out, numen::render::cylinder(0.165f, 0.022f, 40, Vec3{0.32f, 0.3f, 0.28f}, 0.45f),
                          placed(Vec3{0, 0, 0}, Quat::axisAngle(Vec3{0, 0, 1}, numen::kPi * 0.5f)));
    for (std::size_t k = start; k < out.vertexCount(); ++k) {
        float *f = out.vertices.data() + k * numen::render::kVertexFloats;
        float bright = f[6];
        if (bright > 0.5f) {
            f[10] = 0.85f;
            Vec3 p{f[0], f[1], f[2]};
            float r = std::sqrt(p.y * p.y + p.z * p.z);
            float brake = 0.25f + 0.35f * smooth(0.2f, 0.08f, r);
            f[6] = mix(f[6], 0.2f, brake);
            f[7] = mix(f[7], 0.18f, brake);
            f[8] = mix(f[8], 0.15f, brake);
            f[9] = mix(f[9], 0.7f, brake);
        } else if (bright > 0.25f) {
            f[10] = 0.9f;
        }
    }
    return out;
}

}
