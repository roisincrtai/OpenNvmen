#include "course.hpp"

#include "noise.hpp"
#include "plants.hpp"
#include "space.hpp"

#include <algorithm>
#include <cmath>

namespace dustline {

namespace {

constexpr float kSpan = 800;
constexpr int kColumns = 321;
constexpr Vec2 kQuarry{60, 40};
constexpr float kQuarryRadius = 118;

const numen::procedural::Noise &noise() {
    static const numen::procedural::Noise n(4127);
    return n;
}

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float unit(std::uint32_t bits) { return numen::procedural::unit(numen::procedural::hash(bits)); }

std::uint32_t mixed(std::uint32_t a, std::uint32_t b) { return numen::procedural::hash(a * 2654435761u + b); }

numen::Transform placed(Vec3 position, Quat rotation = {}, Vec3 scale = {1, 1, 1}) {
    numen::Transform t;
    t.position = position;
    t.rotation = rotation;
    t.scale = scale;
    return t;
}

Quat yawAlong(Vec3 tangent) { return Quat::axisAngle(Vec3{0, 1, 0}, std::atan2(-tangent.z, tangent.x)); }

float natural(float x, float z) {
    const auto &n = noise();
    float r = std::sqrt(x * x + z * z);
    Vec2 warped = n.warp(Vec2{x, z}, numen::procedural::Fractal{3, 1.0f / 420, 2, 0.5f}, 60);
    float rolling = n.fbm(warped, numen::procedural::Fractal{5, 1.0f / 320, 2.0f, 0.5f}) * 18;
    float hummocks = n.fbm(Vec2{x + 77, z - 31}, numen::procedural::Fractal{4, 1.0f / 70, 2.1f, 0.5f}) * 3.2f;
    float ridges = n.ridged(Vec2{x - 210, z + 150}, numen::procedural::Fractal{5, 1.0f / 260, 2.0f, 0.5f}) * 14;
    float rim = 34 * smooth(310, 400, r) +
                10 * smooth(250, 330, r) * n.fbm(Vec2{x * 0.7f, z * 0.7f}, numen::procedural::Fractal{3, 1.0f / 150, 2, 0.5f});
    float grit = n.fbm(Vec2{x * 1.3f, z * 1.3f}, numen::procedural::Fractal{3, 1.0f / 9, 2, 0.5f}) * 0.25f;
    float base = rolling + hummocks + ridges * smooth(60, 200, r) + rim + grit;
    Vec2 q{x - kQuarry.x, z - kQuarry.y};
    float qr = std::sqrt(q.x * q.x + q.y * q.y);
    float wobble = 9 * n.fbm(Vec2{std::atan2(q.y, q.x) * 3, 0.5f}, numen::procedural::Fractal{3, 1.0f, 2, 0.5f});
    float rq = qr + wobble;
    if (rq >= kQuarryRadius + 8) return base;
    float floorLevel = -16;
    float bench1 = floorLevel + 6.5f, bench2 = floorLevel + 12.5f;
    float s1 = smooth(76, 80, rq);
    float cut = floorLevel * (1 - s1) + bench1 * s1;
    float s2 = smooth(97, 101, rq);
    cut = cut * (1 - s2) + bench2 * s2;
    float s3 = smooth(kQuarryRadius - 4, kQuarryRadius + 2, rq);
    float rubble = n.fbm(Vec2{x * 0.8f, z * 0.8f}, numen::procedural::Fractal{3, 1.0f / 6, 2, 0.5f}) * 0.35f;
    return std::min(base, cut * (1 - s3) + base * s3 + rubble * (1 - s3));
}

std::vector<Vec2> controlPoints() {
    return {{-240, -210}, {-40, -252}, {140, -236}, {262, -150}, {288, 2},   {240, 122},  {150, 176},
            {62, 128},    {4, 58},     {-118, 40},  {-200, 122}, {-292, 44}, {-306, -96}};
}

Vec2 catmull(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, float t) {
    auto knot = [](float ti, Vec2 a, Vec2 b) { return ti + std::sqrt(std::max(numen::length(b - a), 1e-3f)); };
    float t0 = 0, t1 = knot(t0, p0, p1), t2 = knot(t1, p1, p2), t3 = knot(t2, p2, p3);
    float u = t1 + (t2 - t1) * t;
    Vec2 a1 = p0 * ((t1 - u) / (t1 - t0)) + p1 * ((u - t0) / (t1 - t0));
    Vec2 a2 = p1 * ((t2 - u) / (t2 - t1)) + p2 * ((u - t1) / (t2 - t1));
    Vec2 a3 = p2 * ((t3 - u) / (t3 - t2)) + p3 * ((u - t2) / (t3 - t2));
    Vec2 b1 = a1 * ((t2 - u) / (t2 - t0)) + a2 * ((u - t0) / (t2 - t0));
    Vec2 b2 = a2 * ((t3 - u) / (t3 - t1)) + a3 * ((u - t1) / (t3 - t1));
    return b1 * ((t2 - u) / (t2 - t1)) + b2 * ((u - t1) / (t2 - t1));
}

std::size_t wrap(long i, std::size_t m) { return std::size_t(((i % long(m)) + long(m)) % long(m)); }

}

Course::Course() : field(kColumns, kColumns, kSpan / float(kColumns - 1), Vec2{-kSpan / 2, -kSpan / 2}) {
    for (int row = 0; row < field.rows; ++row)
        for (int column = 0; column < field.columns; ++column) {
            Vec3 p = field.position(column, row);
            field.set(column, row, natural(p.x, p.z));
        }
    buildRoad();
    bucket();
    carve();
    place();
}

void Course::buildRoad() {
    std::vector<Vec2> points = controlPoints();
    std::size_t n = points.size();
    std::vector<Vec2> dense;
    for (std::size_t k = 0; k < n; ++k) {
        Vec2 p0 = points[(k + n - 1) % n], p1 = points[k], p2 = points[(k + 1) % n], p3 = points[(k + 2) % n];
        for (int i = 0; i < 400; ++i) dense.push_back(catmull(p0, p1, p2, p3, float(i) / 400));
    }
    std::vector<float> lengths(dense.size() + 1, 0);
    for (std::size_t i = 0; i < dense.size(); ++i) lengths[i + 1] = lengths[i] + numen::length(dense[(i + 1) % dense.size()] - dense[i]);
    length = lengths.back();
    int count = int(std::floor(length));
    float step = length / float(count);
    road.assign(std::size_t(count), RoadSample{});
    std::size_t j = 0;
    for (int i = 0; i < count; ++i) {
        float s = float(i) * step;
        while (j + 2 < lengths.size() && lengths[j + 1] < s) ++j;
        float u = (s - lengths[j]) / std::max(lengths[j + 1] - lengths[j], 1e-5f);
        Vec2 a = dense[j], b = dense[(j + 1) % dense.size()];
        Vec2 p = a + (b - a) * u;
        road[std::size_t(i)].position = Vec3{p.x, natural(p.x, p.y), p.y};
        road[std::size_t(i)].distance = s;
    }
    std::size_t m = road.size();
    std::vector<float> h(m);
    for (std::size_t i = 0; i < m; ++i) h[i] = road[i].position.y;
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<float> next(m);
        const long half = 22;
        for (std::size_t i = 0; i < m; ++i) {
            float sum = 0;
            for (long d = -half; d <= half; ++d) sum += h[wrap(long(i) + d, m)];
            next[i] = sum / float(2 * half + 1);
        }
        h = next;
    }
    for (float crest : {0.17f, 0.43f, 0.81f}) {
        float at = crest * length;
        for (std::size_t i = 0; i < m; ++i) {
            float d = road[i].distance - at;
            if (std::fabs(d) < 9) h[i] += 1.25f * std::pow(std::cos(d / 9 * numen::kPi * 0.5f), 2.0f);
        }
    }
    for (std::size_t i = 0; i < m; ++i) road[i].position.y = h[i];
    for (std::size_t i = 0; i < m; ++i) {
        Vec3 t = road[wrap(long(i) + 2, m)].position - road[wrap(long(i) - 2, m)].position;
        t.y = 0;
        t = normalize(t);
        road[i].tangent = t;
        road[i].side = Vec3{t.z, 0, -t.x};
    }
    std::vector<float> k(m);
    for (std::size_t i = 0; i < m; ++i) {
        Vec3 dt = road[wrap(long(i) + 3, m)].tangent - road[wrap(long(i) - 3, m)].tangent;
        k[i] = dot(dt, road[i].side) / (6 * step);
    }
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<float> next(m);
        for (std::size_t i = 0; i < m; ++i) {
            float sum = 0;
            for (long d = -4; d <= 4; ++d) sum += k[wrap(long(i) + d, m)];
            next[i] = sum / 9;
        }
        k = next;
    }
    for (std::size_t i = 0; i < m; ++i) {
        road[i].curvature = k[i];
        road[i].speed = std::min(31.0f, std::sqrt(7.0f / std::max(std::fabs(k[i]), 1e-4f)));
        float crestness = (road[wrap(long(i) + 6, m)].position.y + road[wrap(long(i) - 6, m)].position.y) * 0.5f - road[i].position.y;
        if (crestness < -0.35f) road[i].speed = std::min(road[i].speed, 22.0f);
    }
    for (int loop = 0; loop < 2; ++loop)
        for (std::size_t c = 0; c < m; ++c) {
            std::size_t i = m - 1 - c;
            float next = road[(i + 1) % m].speed;
            road[i].speed = std::min(road[i].speed, std::sqrt(next * next + 2 * 5.5f * step));
        }
    gates.clear();
    for (int g = 0; g < 6; ++g) gates.push_back(length * float(g) / 6);
}

void Course::bucket() {
    bucketOrigin_ = field.origin - Vec2{40, 40};
    bucketColumns_ = int(std::ceil((kSpan + 80) / bucketSize_));
    buckets_.assign(std::size_t(bucketColumns_ * bucketColumns_), {});
    for (std::size_t i = 0; i < road.size(); ++i) {
        Vec3 p = road[i].position;
        int cx = int((p.x - bucketOrigin_.x) / bucketSize_), cz = int((p.z - bucketOrigin_.y) / bucketSize_);
        if (cx < 0 || cz < 0 || cx >= bucketColumns_ || cz >= bucketColumns_) continue;
        buckets_[std::size_t(cz * bucketColumns_ + cx)].push_back(int(i));
    }
}

Nearest Course::nearest(Vec3 p) const {
    Nearest best;
    int cx = int(std::floor((p.x - bucketOrigin_.x) / bucketSize_)), cz = int(std::floor((p.z - bucketOrigin_.y) / bucketSize_));
    for (int reach = 1; reach <= 4; ++reach) {
        for (int dz = -reach; dz <= reach; ++dz)
            for (int dx = -reach; dx <= reach; ++dx) {
                int x = cx + dx, z = cz + dz;
                if (x < 0 || z < 0 || x >= bucketColumns_ || z >= bucketColumns_) continue;
                for (int i : buckets_[std::size_t(z * bucketColumns_ + x)]) {
                    Vec3 d = p - road[std::size_t(i)].position;
                    float l = d.x * d.x + d.z * d.z;
                    if (l < best.distance) {
                        best.distance = l;
                        best.index = i;
                    }
                }
            }
        if (best.distance < 1e8f) break;
    }
    if (best.distance >= 1e8f) {
        for (std::size_t i = 0; i < road.size(); i += 4) {
            Vec3 d = p - road[i].position;
            float l = d.x * d.x + d.z * d.z;
            if (l < best.distance) {
                best.distance = l;
                best.index = int(i);
            }
        }
    }
    const RoadSample &s = road[std::size_t(best.index)];
    Vec3 d = p - s.position;
    best.lateral = dot(d, s.side);
    best.along = s.distance + dot(d, s.tangent);
    best.distance = std::sqrt(best.distance);
    return best;
}

Nearest Course::nearest(Vec3 p, int hint, int window) const {
    Nearest best;
    std::size_t m = road.size();
    for (int d = -window; d <= window; ++d) {
        std::size_t i = wrap(long(hint) + d, m);
        Vec3 v = p - road[i].position;
        float l = v.x * v.x + v.z * v.z;
        if (l < best.distance) {
            best.distance = l;
            best.index = int(i);
        }
    }
    const RoadSample &s = road[std::size_t(best.index)];
    Vec3 v = p - s.position;
    best.lateral = dot(v, s.side);
    best.along = s.distance + dot(v, s.tangent);
    best.distance = std::sqrt(best.distance);
    return best;
}

int Course::indexAt(float distance) const {
    float s = std::fmod(distance, length);
    if (s < 0) s += length;
    return std::clamp(int(s / length * float(road.size())), 0, int(road.size()) - 1);
}

const RoadSample &Course::at(float distance) const { return road[std::size_t(indexAt(distance))]; }

void Course::carve() {
    float half = width * 0.5f;
    for (int row = 0; row < field.rows; ++row)
        for (int column = 0; column < field.columns; ++column) {
            Vec3 p = field.position(column, row);
            Nearest n = nearest(p);
            if (n.distance > half + 30) continue;
            float d = std::fabs(n.lateral);
            const RoadSample &s = road[std::size_t(n.index)];
            float e = std::min(d / half, 1.0f);
            float camber = 0.07f * e * e;
            float ditch = -0.35f * std::exp(-std::pow((d - half - 2.6f) / 1.1f, 2.0f));
            float flat = s.position.y - camber + ditch;
            float t = smooth(half + 1.0f, half + 16.0f, d);
            field.set(column, row, flat * (1 - t) + p.y * t);
        }
}

float Course::height(Vec2 xz) const {
    if (field.covers(xz)) return field.sample(xz);
    return natural(xz.x, xz.y);
}

Vec3 Course::normal(Vec2 xz) const {
    if (field.covers(xz)) return field.normalAt(xz);
    return {0, 1, 0};
}

void Course::place() {
    props.clear();
    std::size_t m = road.size();
    std::vector<std::size_t> corners;
    for (std::size_t i = 0; i < m; ++i) {
        float k = std::fabs(road[i].curvature);
        if (k < 1.0f / 70) continue;
        bool peak = true;
        for (long d = -25; d <= 25; ++d)
            if (std::fabs(road[wrap(long(i) + d, m)].curvature) > k) peak = false;
        if (!peak) continue;
        bool far = true;
        for (std::size_t c : corners) {
            float gap = std::fabs(road[c].distance - road[i].distance);
            if (std::min(gap, length - gap) < 110) far = false;
        }
        float fromStart = std::min(road[i].distance, length - road[i].distance);
        if (far && fromStart > 60) corners.push_back(i);
    }
    float half = width * 0.5f;
    int kind = 0;
    for (std::size_t c : corners) {
        const RoadSample &s = road[c];
        float outside = s.curvature > 0 ? -1.0f : 1.0f;
        Vec3 base = s.position + s.side * (outside * (half + 3.2f));
        Quat yaw = yawAlong(s.tangent);
        int which = kind++ % 3;
        if (which == 0) {
            Vec3 e = propHalfExtents(PropKind::Bale);
            int rows[] = {4, 3, 2};
            for (int r = 0; r < 3; ++r)
                for (int b = 0; b < rows[r]; ++b) {
                    float x = (float(b) - float(rows[r] - 1) * 0.5f) * (e.x * 2 + 0.02f);
                    Vec3 at = base + s.tangent * x;
                    at.y = height(Vec2{base.x, base.z}) + e.y + float(r) * (e.y * 2 + 0.005f) + 0.02f;
                    props.push_back({PropKind::Bale, at, yaw, -1, -1});
                }
        } else if (which == 1) {
            Vec3 e = propHalfExtents(PropKind::Drum);
            int rows[] = {3, 2, 1};
            for (int r = 0; r < 3; ++r)
                for (int b = 0; b < rows[r]; ++b) {
                    float x = (float(b) - float(rows[r] - 1) * 0.5f) * (e.x * 2 + 0.03f);
                    Vec3 at = base + s.tangent * x;
                    at.y = height(Vec2{base.x, base.z}) + e.y + float(r) * (e.y * 2 + 0.005f) + 0.02f;
                    props.push_back({PropKind::Drum, at, yaw, -1, -1});
                }
            for (int b = 0; b < 2; ++b) {
                Vec3 at = base + s.tangent * (float(b) * 1.2f - 0.6f) + s.side * (outside * 1.0f);
                at.y = height(Vec2{at.x, at.z}) + e.y + 0.02f;
                props.push_back({PropKind::Drum, at, yaw, -1, -1});
            }
        } else {
            Vec3 e = propHalfExtents(PropKind::Pallet);
            for (int stack = 0; stack < 2; ++stack) {
                Vec3 column = base + s.tangent * (float(stack) * 1.5f - 0.75f);
                float ground = height(Vec2{column.x, column.z});
                for (int r = 0; r < 6; ++r) {
                    Vec3 at = column;
                    at.y = ground + e.y + float(r) * (e.y * 2 + 0.003f) + 0.02f;
                    props.push_back({PropKind::Pallet, at, yaw * Quat::axisAngle(Vec3{0, 1, 0}, 0.04f * float(r % 2)), -1, -1});
                }
            }
        }
    }
    std::vector<std::pair<std::size_t, std::size_t>> straights;
    std::size_t runStart = 0;
    bool inRun = false;
    for (std::size_t i = 0; i <= m; ++i) {
        bool straight = i < m && std::fabs(road[i].curvature) < 1.0f / 260;
        if (straight && !inRun) {
            runStart = i;
            inRun = true;
        } else if (!straight && inRun) {
            if (i - runStart > 70) straights.push_back({runStart, i});
            inRun = false;
        }
    }
    int fences = 0;
    for (auto [from, to] : straights) {
        if (fences >= 4) break;
        std::size_t mid = (from + to) / 2;
        float fromStart = std::min(road[mid].distance, length - road[mid].distance);
        if (fromStart < 40) continue;
        ++fences;
        float sideSign = (fences % 2) ? 1.0f : -1.0f;
        const int posts = 11;
        const float spacing = 2.4f;
        int first = int(props.size());
        Vec3 pe = propHalfExtents(PropKind::Post);
        for (int p = 0; p < posts; ++p) {
            std::size_t i = wrap(long(mid) + long(std::lround(float(p - posts / 2) * spacing)), m);
            const RoadSample &s = road[i];
            Vec3 at = s.position + s.side * (sideSign * (half + 2.0f));
            at.y = height(Vec2{at.x, at.z}) + pe.y - 0.25f;
            props.push_back({PropKind::Post, at, yawAlong(s.tangent), -1, -1});
        }
        Vec3 re = propHalfExtents(PropKind::Rail);
        for (int p = 0; p + 1 < posts; ++p) {
            Vec3 a = props[std::size_t(first + p)].position, b = props[std::size_t(first + p + 1)].position;
            Vec3 along = b - a;
            Vec3 flat{along.x, 0, along.z};
            Vec3 t = normalize(flat);
            Quat rot = yawAlong(t) * Quat::axisAngle(Vec3{0, 0, 1}, std::atan2(along.y, numen::length(flat)));
            Vec3 out = Vec3{t.z, 0, -t.x} * (-sideSign * (pe.z + re.z + 0.005f));
            float groundA = a.y - pe.y + 0.25f, groundB = b.y - pe.y + 0.25f;
            for (float y : {0.55f, 0.95f}) {
                Vec3 centre = (a + b) * 0.5f;
                centre.y = (groundA + groundB) * 0.5f + y;
                props.push_back({PropKind::Rail, centre + out, rot, first + p, first + p + 1});
            }
        }
    }
    trees.clear();
    std::uint32_t seed = 1;
    while (trees.size() < 190 && seed < 60000) {
        ++seed;
        float x = (unit(mixed(seed, 1)) - 0.5f) * kSpan * 0.95f;
        float z = (unit(mixed(seed, 2)) - 0.5f) * kSpan * 0.95f;
        float cluster = noise().fbm(Vec2{x, z}, numen::procedural::Fractal{3, 1.0f / 160, 2, 0.5f});
        if (cluster < -0.05f) continue;
        Vec2 q{x - kQuarry.x, z - kQuarry.y};
        if (numen::length(q) < kQuarryRadius + 12) continue;
        Nearest n = nearest(Vec3{x, 0, z});
        if (n.distance < half + 12) continue;
        bool crowded = false;
        for (const Tree &t : trees)
            if ((t.root.x - x) * (t.root.x - x) + (t.root.z - z) * (t.root.z - z) < 36) crowded = true;
        if (crowded) continue;
        Tree t;
        t.root = Vec3{x, height(Vec2{x, z}) - 0.3f, z};
        t.height = 11 + 13 * unit(mixed(seed, 3));
        t.turn = unit(mixed(seed, 4)) * 6.28f;
        t.seed = mixed(seed, 5);
        trees.push_back(t);
    }
    rocks.clear();
    seed = 7;
    while (rocks.size() < 70 && seed < 60000) {
        ++seed;
        float x, z;
        if (rocks.size() < 45) {
            float a = unit(mixed(seed, 11)) * 6.2832f;
            float r = std::sqrt(unit(mixed(seed, 12))) * (kQuarryRadius + 30);
            x = kQuarry.x + std::cos(a) * r;
            z = kQuarry.y + std::sin(a) * r;
        } else {
            x = (unit(mixed(seed, 13)) - 0.5f) * kSpan * 0.9f;
            z = (unit(mixed(seed, 14)) - 0.5f) * kSpan * 0.9f;
        }
        Nearest n = nearest(Vec3{x, 0, z});
        float radius = 0.5f + 1.8f * std::pow(unit(mixed(seed, 15)), 2.0f);
        if (n.distance < half + 2.5f + radius) continue;
        Rock rock;
        rock.radius = radius;
        rock.centre = Vec3{x, height(Vec2{x, z}) + radius * 0.35f, z};
        rock.seed = mixed(seed, 16);
        rock.solid = n.distance < half + 30;
        rocks.push_back(rock);
    }
}

std::vector<numen::render::MeshData> terrainMeshes(const Course &course) {
    return numen::render::terrainTiles(course.field, Vec3{0, 1, 0}, 8);
}

numen::render::MeshData roadMesh(const Course &course) {
    numen::render::MeshData out;
    const int across = 13;
    float half = course.width * 0.5f + 0.9f;
    std::size_t m = course.road.size();
    for (std::size_t i = 0; i <= m; ++i) {
        const RoadSample &s = course.road[i % m];
        for (int a = 0; a < across; ++a) {
            float u = float(a) / float(across - 1);
            float lateral = (u * 2 - 1) * half;
            Vec3 p = s.position + s.side * lateral;
            p.y = course.height(Vec2{p.x, p.z}) + 0.035f;
            float d = std::fabs(lateral);
            std::uint32_t h = mixed(std::uint32_t(i % m) * 31u + 7u, std::uint32_t(a));
            float grain = 0.9f + 0.2f * unit(h);
            float patch = noise().fbm(Vec2{p.x * 0.6f, p.z * 0.6f}, numen::procedural::Fractal{3, 0.25f, 2, 0.5f});
            Vec3 gravel = Vec3{0.34f, 0.30f, 0.25f} * (grain * (0.92f + 0.12f * patch));
            float rut = std::exp(-std::pow((d - 1.75f) / 0.45f, 2.0f));
            Vec3 packed{0.24f, 0.21f, 0.18f};
            Vec3 albedo = gravel * (1 - 0.7f * rut) + packed * (0.7f * rut);
            float edge = smooth(half - 1.2f, half, d);
            Vec3 verge{0.14f, 0.13f, 0.09f};
            albedo = albedo * (1 - edge) + verge * edge;
            numen::render::Vertex v;
            v.position = p;
            v.normal = course.normal(Vec2{p.x, p.z});
            v.albedo = albedo;
            v.roughness = 0.93f - 0.12f * rut;
            out.add(v);
        }
    }
    for (std::size_t i = 0; i < m; ++i)
        for (int a = 0; a + 1 < across; ++a) {
            std::uint32_t p0 = std::uint32_t(i * across + std::size_t(a)), p1 = p0 + 1, p2 = p0 + across, p3 = p2 + 1;
            out.triangle(p0, p2, p1);
            out.triangle(p1, p2, p3);
        }
    return out;
}

namespace {

void strut(numen::render::MeshData &out, Vec3 a, Vec3 b, float t, Vec3 colour) {
    Vec3 d = b - a;
    float len = numen::length(d);
    if (len < 1e-4f) return;
    Vec3 dir = d / len;
    Vec3 axis = cross(Vec3{0, 1, 0}, dir);
    float l = numen::length(axis);
    Quat q = l < 1e-5f ? (dir.y > 0 ? Quat{} : Quat::axisAngle(Vec3{1, 0, 0}, numen::kPi)) : Quat::axisAngle(axis / l, std::acos(std::clamp(dir.y, -1.0f, 1.0f)));
    numen::render::MeshData m = numen::render::box(Vec3{t, len, t}, colour, 0.45f);
    for (std::size_t i = 0; i < m.vertexCount(); ++i) m.vertices[i * numen::render::kVertexFloats + 10] = 1;
    numen::render::append(out, m, placed((a + b) * 0.5f, q));
}

void truss(numen::render::MeshData &out, Vec3 from, Vec3 to, Vec3 across, Vec3 up, float size, Vec3 colour) {
    Vec3 corner[4] = {across * size + up * size, across * -size + up * size, across * -size + up * -size, across * size + up * -size};
    float len = numen::length(to - from);
    int bays = std::max(1, int(len / (size * 4)));
    for (int c = 0; c < 4; ++c) strut(out, from + corner[c], to + corner[c], 0.045f, colour);
    for (int b = 0; b < bays; ++b) {
        Vec3 p0 = from + (to - from) * (float(b) / float(bays)), p1 = from + (to - from) * (float(b + 1) / float(bays));
        for (int c = 0; c < 4; ++c) {
            strut(out, p0 + corner[c], p0 + corner[(c + 1) % 4], 0.025f, colour);
            strut(out, p0 + corner[c], p1 + corner[(c + 1) % 4], 0.022f, colour);
        }
    }
}

}

numen::render::MeshData gateMesh(const Course &course, int gate) {
    numen::render::MeshData out;
    const RoadSample &s = course.at(course.gates[std::size_t(gate)]);
    float half = course.width * 0.5f + 1.6f;
    Vec3 steel{0.55f, 0.56f, 0.58f};
    Quat yaw = yawAlong(s.side);
    float top = 3.6f;
    Vec3 left = s.position - s.side * half, right = s.position + s.side * half;
    float groundL = course.height(Vec2{left.x, left.z});
    float groundR = course.height(Vec2{right.x, right.z});
    Vec3 along = normalize(cross(s.side, Vec3{0, 1, 0}));
    float beam = std::max(groundL, groundR) + top;
    for (float sign : {-1.0f, 1.0f}) {
        Vec3 foot = sign < 0 ? left : right;
        float g = sign < 0 ? groundL : groundR;
        truss(out, Vec3{foot.x, g, foot.z}, Vec3{foot.x, beam + 0.2f, foot.z}, s.side, along, 0.16f, steel);
        numen::render::append(out, numen::render::box(Vec3{0.6f, 0.04f, 0.6f}, Vec3{0.2f, 0.2f, 0.21f}, 0.5f), placed(Vec3{foot.x, g + 0.02f, foot.z}, yaw));
        for (float k : {-1.0f, 1.0f}) {
            Vec3 bag = Vec3{foot.x, g + 0.1f, foot.z} + along * (k * 0.55f);
            numen::render::append(out, numen::render::box(Vec3{0.45f, 0.2f, 0.3f}, Vec3{0.12f, 0.12f, 0.1f}, 0.95f), placed(bag, yaw));
        }
    }
    Vec3 centre{s.position.x, beam, s.position.z};
    truss(out, centre - s.side * (half + 0.16f), centre + s.side * (half + 0.16f), along, Vec3{0, 1, 0}, 0.16f, steel);
    const int cells = 14;
    float span = half * 2 - 0.4f;
    for (int c = 0; c < cells; ++c)
        for (int r = 0; r < 2; ++r) {
            Vec3 colour;
            Vec3 white{0.8f, 0.8f, 0.78f}, black{0.02f, 0.02f, 0.02f}, orange{0.85f, 0.28f, 0.03f};
            if (gate == 0) colour = ((c + r) % 2 == 0) ? white : black;
            else colour = r == 0 ? orange : (c % 2 == 0 ? white : orange);
            float x = (float(c) + 0.5f) / float(cells) * span - span * 0.5f;
            float sag = 0.07f * (1 - (2 * x / span) * (2 * x / span));
            Vec3 at = centre + s.side * x + Vec3{0, -0.36f - float(r) * 0.34f - sag, 0};
            numen::render::append(out, numen::render::box(Vec3{span / float(cells), 0.34f, 0.02f}, colour, 0.75f), placed(at, yaw));
        }
    return out;
}

namespace {

Quat towards(Vec3 dir) {
    Vec3 up{0, 1, 0};
    Vec3 axis = cross(up, dir);
    float l = numen::length(axis);
    if (l < 1e-5f) return dir.y > 0 ? Quat{} : Quat::axisAngle(Vec3{1, 0, 0}, numen::kPi);
    return Quat::axisAngle(axis / l, std::acos(std::clamp(dir.y, -1.0f, 1.0f)));
}

void limb(numen::render::MeshData &out, Vec3 from, Vec3 to, float r0, float r1, Vec3 bark, int sides) {
    Vec3 d = to - from;
    float len = numen::length(d);
    if (len < 1e-4f) return;
    numen::render::MeshData tube;
    for (int k = 0; k <= sides; ++k) {
        float a = float(k) / float(sides) * 2 * numen::kPi;
        float c = std::cos(a), n = std::sin(a);
        numen::render::Vertex v;
        v.normal = normalize(Vec3{c, (r0 - r1) / len, n});
        v.albedo = bark * (0.85f + 0.3f * unit(std::uint32_t(k) * 31 + std::uint32_t(sides)));
        v.roughness = 0.92f;
        v.position = Vec3{c * r0, 0, n * r0};
        v.occlusion = 0.7f;
        tube.add(v);
        v.position = Vec3{c * r1, len, n * r1};
        v.occlusion = 0.85f;
        tube.add(v);
    }
    for (std::uint32_t k = 0; k < std::uint32_t(sides); ++k) {
        std::uint32_t i = k * 2;
        tube.triangle(i, i + 1, i + 2);
        tube.triangle(i + 1, i + 3, i + 2);
    }
    numen::render::append(out, tube, placed(from, towards(d / len)));
}

void clump(numen::render::MeshData &out, Vec3 at, float size, Vec3 colour, std::uint32_t seed, float shade) {
    numen::render::MeshData c = numen::render::sphere(1, 7, 5, colour, 0.8f);
    const auto &nz = noise();
    for (std::size_t i = 0; i < c.vertexCount(); ++i) {
        float *v = &c.vertices[i * numen::render::kVertexFloats];
        Vec3 n{v[0], v[1], v[2]};
        float bump = 0.75f + 0.5f * unit(mixed(seed, std::uint32_t(i) + 50)) + 0.2f * nz.fbm(Vec2{n.x * 3 + float(seed % 97), n.z * 3 + n.y * 2},
                                                                                              numen::procedural::Fractal{2, 1, 2, 0.5f});
        Vec3 p = Vec3{n.x * 1.15f, n.y * 0.55f, n.z * 1.15f} * (size * bump);
        Vec3 soft = normalize(n * 0.55f + Vec3{0, 0.75f, 0});
        float under = 0.5f + 0.5f * n.y;
        v[0] = at.x + p.x;
        v[1] = at.y + p.y;
        v[2] = at.z + p.z;
        v[3] = soft.x;
        v[4] = soft.y;
        v[5] = soft.z;
        float tone = 0.85f + 0.3f * unit(mixed(seed, std::uint32_t(i) + 900));
        v[6] = colour.x * tone;
        v[7] = colour.y * tone;
        v[8] = colour.z * tone;
        v[12] = std::clamp(shade * (0.45f + 0.55f * under), 0.2f, 1.0f);
    }
    numen::render::append(out, c, numen::Transform{});
}

numen::render::MeshData stonePine(std::uint32_t seed, float height) {
    numen::render::MeshData out;
    Vec3 bark{0.13f, 0.09f, 0.065f}, upper{0.26f, 0.15f, 0.09f};
    Vec3 needles = Vec3{0.05f, 0.07f, 0.035f} * (0.85f + 0.3f * unit(mixed(seed, 3)));
    float base = 0.13f + height * 0.012f;
    float lean = (unit(mixed(seed, 5)) - 0.5f) * 0.25f;
    float leanAt = unit(mixed(seed, 6)) * 6.28f;
    Vec3 tilt{std::cos(leanAt) * lean, 0, std::sin(leanAt) * lean};
    const int trunkSteps = 6;
    float crownStart = height * (0.48f + 0.14f * unit(mixed(seed, 7)));
    std::vector<Vec3> spine;
    for (int k = 0; k <= trunkSteps; ++k) {
        float u = float(k) / trunkSteps;
        float y = crownStart * 1.08f * u;
        float wob = 0.25f * std::sin(u * 5 + float(seed % 13));
        spine.push_back(Vec3{tilt.x * y + wob * 0.3f, y, tilt.z * y + wob * 0.2f});
    }
    for (int k = 0; k < trunkSteps; ++k) {
        float u0 = float(k) / trunkSteps, u1 = float(k + 1) / trunkSteps;
        Vec3 colour = bark * (1 - u0) + upper * u0;
        limb(out, spine[std::size_t(k)], spine[std::size_t(k + 1)], base * (1 - 0.55f * u0), base * (1 - 0.55f * u1), colour, 9);
    }
    Vec3 top = spine.back();
    float spread = height * (0.26f + 0.08f * unit(mixed(seed, 8)));
    int arms = 4 + int(mixed(seed, 9) % 3u);
    for (int a = 0; a < arms; ++a) {
        std::uint32_t as = mixed(seed, 100 + std::uint32_t(a));
        float yaw = (float(a) + 0.4f * unit(as)) / float(arms) * 6.28f;
        float rise = 0.55f + 0.35f * unit(as + 1);
        Vec3 dir = normalize(Vec3{std::cos(yaw), rise, std::sin(yaw)});
        float reach = spread * (0.75f + 0.4f * unit(as + 2));
        Vec3 from = top - Vec3{0, height * 0.04f * float(a % 2), 0};
        Vec3 elbow = from + dir * (reach * 0.6f);
        Vec3 end = elbow + normalize(Vec3{dir.x, 0.25f, dir.z}) * (reach * 0.5f);
        limb(out, from, elbow, base * 0.4f, base * 0.25f, upper, 7);
        limb(out, elbow, end, base * 0.25f, base * 0.1f, upper, 6);
        int clumps = 3 + int(as % 3u);
        for (int c = 0; c < clumps; ++c) {
            std::uint32_t cs = mixed(as, 40 + std::uint32_t(c));
            Vec3 at = end + Vec3{(unit(cs) - 0.5f) * reach * 0.6f, (unit(cs + 1) - 0.2f) * height * 0.06f, (unit(cs + 2) - 0.5f) * reach * 0.6f};
            float size = height * (0.07f + 0.05f * unit(cs + 3));
            clump(out, at, size, needles, cs, 0.8f + 0.2f * unit(cs + 4));
        }
        Vec3 mid = from + (end - from) * 0.55f + Vec3{0, height * 0.05f, 0};
        clump(out, mid, height * 0.075f, needles * 0.9f, mixed(as, 77), 0.6f);
    }
    for (int c = 0; c < 3; ++c) {
        std::uint32_t cs = mixed(seed, 300 + std::uint32_t(c));
        float a = unit(cs) * 6.28f;
        Vec3 at = top + Vec3{std::cos(a) * spread * 0.3f, height * (0.1f + 0.05f * unit(cs + 1)), std::sin(a) * spread * 0.3f};
        clump(out, at, height * 0.1f, needles, cs, 0.9f);
    }
    return out;
}

}

numen::render::MeshData treeMesh(const Course &course, int part, int parts) {
    numen::render::MeshData out;
    for (std::size_t k = 0; k < course.trees.size(); ++k) {
        if (int(k % std::size_t(parts)) != part) continue;
        const Tree &t = course.trees[k];
        numen::render::append(out, stonePine(t.seed, t.height), placed(t.root - Vec3{0, 0.3f, 0}, Quat::axisAngle(Vec3{0, 1, 0}, t.turn)));
    }
    return out;
}

numen::render::MeshData rockMesh(const Course &course) {
    numen::render::MeshData out;
    for (const Rock &r : course.rocks) {
        Vec3 albedo = Vec3{0.38f, 0.36f, 0.32f} * (0.75f + 0.35f * unit(r.seed + 1));
        numen::render::MeshData piece = numen::render::rock(1, 3, r.seed, 0.35f, albedo, 0.85f);
        Quat turn = Quat::axisAngle(Vec3{0, 1, 0}, unit(r.seed + 2) * 6.28f);
        numen::render::append(out, piece, placed(r.centre, turn, Vec3{r.radius * 1.2f, r.radius * 0.8f, r.radius}));
    }
    return out;
}

Vec3 propHalfExtents(PropKind kind) {
    switch (kind) {
    case PropKind::Bale: return {0.55f, 0.23f, 0.25f};
    case PropKind::Drum: return {0.29f, 0.44f, 0.29f};
    case PropKind::Pallet: return {0.6f, 0.072f, 0.4f};
    case PropKind::Post: return {0.06f, 0.65f, 0.06f};
    case PropKind::Rail: return {1.2f, 0.07f, 0.022f};
    }
    return {0.5f, 0.5f, 0.5f};
}

float propMass(PropKind kind) {
    switch (kind) {
    case PropKind::Bale: return 22;
    case PropKind::Drum: return 19;
    case PropKind::Pallet: return 24;
    case PropKind::Post: return 7;
    case PropKind::Rail: return 6;
    }
    return 10;
}

numen::render::MeshData propMesh(PropKind kind) {
    numen::render::MeshData out;
    Vec3 e = propHalfExtents(kind);
    if (kind == PropKind::Bale) {
        Vec3 straw{0.52f, 0.42f, 0.2f};
        numen::render::append(out, numen::render::box(e * 2, straw, 0.97f), placed({}));
        for (int k = 0; k < 7; ++k) {
            float y = (float(k) / 6 - 0.5f) * e.y * 1.8f;
            Vec3 tone = straw * (0.85f + 0.25f * unit(std::uint32_t(k + 40)));
            numen::render::append(out, numen::render::box(Vec3{e.x * 2 + 0.01f, e.y * 0.25f, e.z * 2 + 0.01f}, tone, 0.98f), placed(Vec3{0, y, 0}));
        }
        for (float x : {-0.25f, 0.25f})
            numen::render::append(out, numen::render::box(Vec3{0.012f, e.y * 2 + 0.012f, e.z * 2 + 0.012f}, Vec3{0.35f, 0.08f, 0.05f}, 0.6f),
                                  placed(Vec3{x, 0, 0}));
    } else if (kind == PropKind::Drum) {
        Vec3 paint{0.05f, 0.16f, 0.32f};
        numen::render::append(out, numen::render::cylinder(e.x, e.y * 2, 28, paint, 0.42f), placed(Vec3{0, -e.y, 0}));
        for (float y : {-e.y + 0.02f, -e.y * 0.33f, e.y * 0.33f, e.y - 0.02f})
            numen::render::append(out, numen::render::torus(e.x + 0.004f, 0.012f, 32, 6, Vec3{0.06f, 0.15f, 0.3f}, 0.4f), placed(Vec3{0, y, 0}));
        numen::render::append(out, numen::render::cylinder(e.x * 0.97f, 0.006f, 28, Vec3{0.3f, 0.3f, 0.3f}, 0.35f), placed(Vec3{0, e.y - 0.005f, 0}));
        numen::render::append(out, numen::render::cylinder(0.03f, 0.012f, 12, Vec3{0.5f, 0.5f, 0.5f}, 0.3f), placed(Vec3{0.14f, e.y, 0.05f}));
    } else if (kind == PropKind::Pallet) {
        Vec3 wood{0.48f, 0.36f, 0.22f};
        for (int k = 0; k < 7; ++k) {
            float z = (float(k) / 6 - 0.5f) * (e.z * 2 - 0.1f);
            numen::render::append(out, numen::render::box(Vec3{e.x * 2, 0.022f, 0.1f}, wood * (0.85f + 0.3f * unit(std::uint32_t(k + 70))), 0.9f),
                                  placed(Vec3{0, e.y - 0.011f, z}));
        }
        for (int k = 0; k < 3; ++k) {
            float x = (float(k) - 1) * (e.x - 0.05f);
            numen::render::append(out, numen::render::box(Vec3{0.1f, e.y * 2 - 0.044f, e.z * 2}, wood * 0.8f, 0.92f), placed(Vec3{x, 0, 0}));
        }
        for (int k = 0; k < 3; ++k) {
            float z = (float(k) - 1) * (e.z - 0.05f);
            numen::render::append(out, numen::render::box(Vec3{e.x * 2, 0.022f, 0.1f}, wood * 0.9f, 0.9f), placed(Vec3{0, -e.y + 0.011f, z}));
        }
    } else if (kind == PropKind::Post) {
        numen::render::append(out, numen::render::box(e * 2, Vec3{0.2f, 0.14f, 0.09f}, 0.88f), placed({}));
        numen::render::append(out, numen::render::box(Vec3{e.x * 2 + 0.005f, 0.08f, e.z * 2 + 0.005f}, Vec3{0.75f, 0.75f, 0.72f}, 0.7f),
                              placed(Vec3{0, e.y - 0.1f, 0}));
    } else {
        numen::render::append(out, numen::render::box(e * 2, Vec3{0.3f, 0.21f, 0.13f}, 0.9f), placed({}));
    }
    return out;
}

}
