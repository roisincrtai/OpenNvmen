#include "beast.hpp"

#include "jobs.hpp"
#include "noise.hpp"
#include "light.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_map>

namespace jurassic {

namespace {

using nvmen::cross;
using nvmen::dot;
using nvmen::length;
using nvmen::lerp;
using nvmen::normalize;
using nvmen::render::MeshData;
using nvmen::render::Vertex;

constexpr float kFar = 1e9f;

float smooth(float a, float b, float x) {
    const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float mix(float a, float b, float t) { return a + (b - a) * t; }

struct Muscle {
    int bone = 0;
    Vec3 a;
    Vec3 b;
    Vec2 ra;
    Vec2 rb;
    Vec3 side{1, 0, 0};
    float blend = 0.1f;
    bool carve = false;
    int part = 0;
    float square = 0;
};

float distance(const Muscle &m, Vec3 p) {
    const Vec3 along = m.b - m.a;
    const float reach = std::max(length(along), 1e-4f);
    const Vec3 axis = along / reach;
    Vec3 side = m.side - axis * dot(m.side, axis);
    side = normalize(side);
    const Vec3 up = cross(axis, side);
    const float t = std::clamp(dot(p - m.a, axis) / reach, 0.0f, 1.0f);
    const float eased = t * t * (3 - 2 * t);
    const float rs = mix(m.ra.x, m.rb.x, eased), ru = mix(m.ra.y, m.rb.y, eased);
    const Vec3 away = p - (m.a + along * t);
    const Vec3 local{dot(away, side) / rs, dot(away, up) / ru, dot(away, axis) / std::min(rs, ru)};
    const Vec3 steep{local.x / rs, local.y / ru, local.z / std::min(rs, ru)};
    float near = length(local);
    Vec3 gradient = near > 1e-6f ? steep / near : Vec3{};
    if (near < 1e-6f) return -std::min(rs, ru);
    if (m.square > 0) {
        const float x2 = local.x * local.x, y2 = local.y * local.y, across = std::max(std::sqrt(std::sqrt(x2 * x2 + y2 * y2)), 1e-5f), cube = across * across * across;
        const float boxed = std::sqrt(across * across + local.z * local.z);
        gradient = lerp(gradient, Vec3{steep.x * x2 / cube * across, steep.y * y2 / cube * across, steep.z} / boxed, m.square);
        near = mix(near, boxed, m.square);
    }
    const float slope = std::max(length(gradient) * near, 1e-6f);
    return near * (near - 1) / slope;
}

struct Body {
    std::vector<Muscle> muscles;
    float sole = 0.02f;
    Vec3 lower{kFar, kFar, kFar};
    Vec3 upper{-kFar, -kFar, -kFar};

    void close() {
        for (const Muscle &m : muscles) {
            const float r = std::max({m.ra.x, m.ra.y, m.rb.x, m.rb.y}) + m.blend * 0.3f;
            const Vec3 pad{r, r, r};
            lower = nvmen::min(lower, nvmen::min(m.a - pad, m.b - pad));
            upper = nvmen::max(upper, nvmen::max(m.a + pad, m.b + pad));
        }
    }

    float at(Vec3 p, int part) const {
        float d = kFar;
        for (const Muscle &m : muscles) {
            if (m.part != part) continue;
            const float each = distance(m, p), k = m.blend;
            if (m.carve) {
                const float h = std::max(k - std::fabs(d + each), 0.0f) / k;
                d = std::max(d, -each) + h * h * h * k / 6;
            } else if (d >= kFar) {
                d = each;
            } else {
                const float h = std::max(k - std::fabs(d - each), 0.0f) / k;
                d = std::min(d, each) - h * h * h * k / 6;
            }
        }
        if (p.y < sole * 2) {
            const float h = std::max(sole - std::fabs(d + p.y), 0.0f) / sole;
            d = std::max(d, -p.y) + h * h * h * sole / 6;
        }
        return d;
    }

    Vec3 normal(Vec3 p, int part, float e) const {
        return normalize(Vec3{at({p.x + e, p.y, p.z}, part) - at({p.x - e, p.y, p.z}, part), at({p.x, p.y + e, p.z}, part) - at({p.x, p.y - e, p.z}, part),
                              at({p.x, p.y, p.z + e}, part) - at({p.x, p.y, p.z - e}, part)});
    }
};

struct Region {
    Vec3 lower;
    Vec3 upper;
    float cell = 0.05f;
    int part = 0;
};

struct Net {
    std::vector<Vec3> points;
    std::vector<std::uint32_t> triangles;
    std::vector<int> parts;
};

void weave(const Body &body, const Region &region, const std::vector<Region> &finer, Net &net) {
    const float h = region.cell;
    const int nx = static_cast<int>(std::ceil((region.upper.x - region.lower.x) / h)) + 1, ny = static_cast<int>(std::ceil((region.upper.y - region.lower.y) / h)) + 1,
              nz = static_cast<int>(std::ceil((region.upper.z - region.lower.z) / h)) + 1;
    const auto index = [&](int x, int y, int z) { return static_cast<std::size_t>(z) * static_cast<std::size_t>(ny) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(y) * static_cast<std::size_t>(nx) + static_cast<std::size_t>(x); };
    const auto place = [&](int x, int y, int z) { return region.lower + Vec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)} * h; };
    std::vector<float> field(index(0, 0, nz), kFar);
    constexpr int kBlock = 6;
    const int bz = (nz + kBlock - 1) / kBlock;
    nvmen::JobSystem::engine().parallelFor(0, static_cast<std::size_t>(bz), 1, [&](std::size_t first, std::size_t last) {
        for (std::size_t block = first; block < last; ++block) {
            const int z0 = static_cast<int>(block) * kBlock;
            for (int y0 = 0; y0 < ny; y0 += kBlock) {
                for (int x0 = 0; x0 < nx; x0 += kBlock) {
                    const float middle = body.at(place(x0, y0, z0) + Vec3{1, 1, 1} * (0.5f * kBlock * h), region.part);
                    const bool skip = std::fabs(middle) > kBlock * h * 1.8f;
                    for (int z = z0; z < std::min(z0 + kBlock, nz); ++z)
                        for (int y = y0; y < std::min(y0 + kBlock, ny); ++y)
                            for (int x = x0; x < std::min(x0 + kBlock, nx); ++x) field[index(x, y, z)] = skip ? middle : body.at(place(x, y, z), region.part);
                }
            }
        }
    });
    const auto hidden = [&](Vec3 p) {
        for (const Region &f : finer) {
            if (f.part != region.part) continue;
            const float m = h * 1.2f;
            if (p.x > f.lower.x + m && p.x < f.upper.x - m && p.y > f.lower.y + m && p.y < f.upper.y - m && p.z > f.lower.z + m && p.z < f.upper.z - m) return true;
        }
        return false;
    };
    std::unordered_map<std::size_t, std::uint32_t> made;
    const std::size_t base = net.points.size();
    for (int z = 0; z + 1 < nz; ++z) {
        for (int y = 0; y + 1 < ny; ++y) {
            for (int x = 0; x + 1 < nx; ++x) {
                float corner[8];
                int inside = 0;
                for (int c = 0; c < 8; ++c) {
                    corner[c] = field[index(x + (c & 1), y + (c >> 1 & 1), z + (c >> 2 & 1))];
                    inside += corner[c] < 0 ? 1 : 0;
                }
                if (inside == 0 || inside == 8) continue;
                Vec3 sum;
                float count = 0;
                for (int c = 0; c < 8; ++c) {
                    for (int axis = 0; axis < 3; ++axis) {
                        const int o = c | 1 << axis;
                        if (o == c || (corner[c] < 0) == (corner[o] < 0)) continue;
                        const float t = corner[c] / (corner[c] - corner[o]);
                        Vec3 p{static_cast<float>(c & 1), static_cast<float>(c >> 1 & 1), static_cast<float>(c >> 2 & 1)};
                        (axis == 0 ? p.x : axis == 1 ? p.y : p.z) += t;
                        sum += p;
                        ++count;
                    }
                }
                made[index(x, y, z)] = static_cast<std::uint32_t>(net.points.size());
                net.points.push_back(place(x, y, z) + sum * (h / count));
                net.parts.push_back(region.part);
            }
        }
    }
    nvmen::JobSystem::engine().parallelFor(base, net.points.size(), 512, [&](std::size_t first, std::size_t last) {
        for (std::size_t i = first; i < last; ++i) {
            for (int pass = 0; pass < 3; ++pass) {
                const float d = body.at(net.points[i], region.part);
                net.points[i] = net.points[i] - body.normal(net.points[i], region.part, h * 0.25f) * std::clamp(d, -h, h);
            }
        }
    });
    const auto quad = [&](std::size_t a, std::size_t b, std::size_t c, std::size_t d, bool flip) {
        const auto ia = made.find(a), ib = made.find(b), ic = made.find(c), id = made.find(d);
        if (ia == made.end() || ib == made.end() || ic == made.end() || id == made.end()) return;
        const std::uint32_t v[4] = {ia->second, ib->second, ic->second, id->second};
        if (hidden((net.points[v[0]] + net.points[v[2]]) * 0.5f)) return;
        const std::uint32_t order[6] = {v[0], v[1], v[2], v[0], v[2], v[3]}, turned[6] = {v[0], v[2], v[1], v[0], v[3], v[2]};
        for (int k = 0; k < 6; ++k) net.triangles.push_back(flip ? turned[k] : order[k]);
    };
    for (int z = 1; z + 1 < nz; ++z) {
        for (int y = 1; y + 1 < ny; ++y) {
            for (int x = 1; x + 1 < nx; ++x) {
                const bool here = field[index(x, y, z)] < 0;
                if (here != (field[index(x + 1, y, z)] < 0)) quad(index(x, y - 1, z - 1), index(x, y, z - 1), index(x, y, z), index(x, y - 1, z), !here);
                if (here != (field[index(x, y + 1, z)] < 0)) quad(index(x - 1, y, z - 1), index(x - 1, y, z), index(x, y, z), index(x, y, z - 1), !here);
                if (here != (field[index(x, y, z + 1)] < 0)) quad(index(x - 1, y - 1, z), index(x, y - 1, z), index(x, y, z), index(x - 1, y, z), !here);
            }
        }
    }
}

Weights weigh(const Body &body, Vec3 p, int part, std::size_t bones) {
    std::vector<float> nearest(bones, kFar);
    float least = kFar;
    for (const Muscle &m : body.muscles) {
        if (m.carve || m.part != part) continue;
        const float d = distance(m, p);
        nearest[static_cast<std::size_t>(m.bone)] = std::min(nearest[static_cast<std::size_t>(m.bone)], d);
        least = std::min(least, d);
    }
    float scale = kFar;
    for (const Muscle &m : body.muscles) {
        if (m.carve || m.part != part) continue;
        if (distance(m, p) <= least + 1e-5f) scale = std::max(0.3f * std::min({m.ra.x, m.ra.y, m.rb.x, m.rb.y}), 0.012f);
    }
    std::vector<std::pair<float, int>> order;
    for (std::size_t b = 0; b < bones; ++b) {
        if (nearest[b] >= kFar) continue;
        const float w = std::exp(-(nearest[b] - least) / scale);
        if (w > 0.02f) order.push_back({w, static_cast<int>(b)});
    }
    std::sort(order.begin(), order.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    Weights out;
    float sum = 0;
    for (std::size_t k = 0; k < std::min<std::size_t>(order.size(), 4); ++k) sum += order[k].first;
    for (std::size_t k = 0; k < std::min<std::size_t>(order.size(), 4); ++k) {
        out.bones[k] = static_cast<std::uint16_t>(order[k].second);
        out.amounts[k] = order[k].first / sum;
    }
    return out;
}

struct Station {
    float z = 0;
    float y = 0;
    float tall = 0;
    float wide = 0;
};

struct Coat {
    Vec3 back{0.10f, 0.08f, 0.05f};
    Vec3 flank{0.22f, 0.17f, 0.10f};
    Vec3 belly{0.42f, 0.35f, 0.25f};
    Vec3 mark{0.05f, 0.04f, 0.03f};
    float stripes = 0;
    float stripeLength = 0.5f;
    float blotches = 0;
    float blotchSize = 0.6f;
    Vec3 crest{0.3f, 0.1f, 0.04f};
    float crested = 0;
};

class Maker {
public:
    Maker(Kind kind, std::uint32_t seed, float detail) : detail_(detail), noise_(seed) { beast_.kind = kind; }

    Beast finish(float cell, float headCell, float footCell, const Coat &coat, float metresPerTile) {
        body_.close();
        const float grow = 1 / std::max(detail_, 0.1f);
        const Vec3 pad{0.1f, 0.1f, 0.1f};
        std::vector<Region> finer = finer_;
        for (Region &f : finer) f.cell = (f.cell > 0 ? headCell : footCell) * grow;
        Net net;
        weave(body_, {body_.lower - pad, body_.upper + pad, cell * grow, 0}, finer, net);
        for (const Region &f : finer) weave(body_, f, {}, net);
        dress(net, coat, metresPerTile);
        return std::move(beast_);
    }

    int bone(std::string name, int parent, Vec3 head, Vec3 tail) {
        beast_.bones.push_back({std::move(name), parent, head, tail});
        return static_cast<int>(beast_.bones.size()) - 1;
    }

    Beast &made() { return beast_; }

    void muscle(int bone, Vec3 a, Vec3 b, Vec2 ra, Vec2 rb, float blend, int part = 0, Vec3 side = {1, 0, 0}) { body_.muscles.push_back({bone, a, b, ra, rb, side, blend, false, part}); }
    void carve(int bone, Vec3 a, Vec3 b, Vec2 ra, Vec2 rb, float blend, int part = 0) { body_.muscles.push_back({bone, a, b, ra, rb, {1, 0, 0}, blend, true, part}); }
    void both(int bone, Vec3 a, Vec3 b, Vec2 ra, Vec2 rb, float blend, int part = 0) {
        muscle(bone, a, b, ra, rb, blend, part);
        muscle(bone, {-a.x, a.y, a.z}, {-b.x, b.y, b.z}, ra, rb, blend, part);
    }
    void carveBoth(int bone, Vec3 a, Vec3 b, Vec2 ra, Vec2 rb, float blend, int part = 0) {
        carve(bone, a, b, ra, rb, blend, part);
        carve(bone, {-a.x, a.y, a.z}, {-b.x, b.y, b.z}, ra, rb, blend, part);
    }

    void boxy(float amount) { body_.muscles.back().square = amount; }
    void boxyBoth(float amount) { body_.muscles.back().square = body_.muscles[body_.muscles.size() - 2].square = amount; }
    void soles(float round) { body_.sole = round; }

    void socket(int bone, Vec3 centre, float radius, Vec3 out, Vec3 iris) {
        const Vec3 side = normalize(cross({0, 1, 0}, out)), up = cross(out, side);
        eye(bone, centre, radius, out, iris);
        const auto lid = [&](float height, float forward, float thick) {
            Vec3 last;
            constexpr int kParts = 6;
            for (int k = 0; k <= kParts; ++k) {
                const float a = nvmen::kPi * static_cast<float>(k) / kParts;
                const Vec3 at = centre + side * (-1.12f * radius * std::cos(a)) + up * (height * radius * std::sin(a)) + out * (radius * (0.3f + forward * std::sin(a)));
                if (k > 0) muscle(bone, last, at, {thick * radius, thick * radius}, {thick * radius, thick * radius}, 0.35f * radius);
                last = at;
            }
        };
        lid(0.82f, 0.42f, 0.34f);
        lid(-0.86f, 0.34f, 0.27f);
    }

    void fine(Vec3 lower, Vec3 upper, bool head, int part = 0) { finer_.push_back({lower, upper, head ? 1.0f : -1.0f, part}); }

    std::vector<int> chain(const std::string &name, int parent, const std::vector<Station> &line, float blend) {
        std::vector<int> out;
        for (std::size_t i = 0; i + 1 < line.size(); ++i) {
            const Vec3 a{0, line[i].y, line[i].z}, b{0, line[i + 1].y, line[i + 1].z};
            const int made = bone(name + std::to_string(i), out.empty() ? parent : out.back(), a, b);
            out.push_back(made);
            constexpr int kSteps = 3;
            const auto at = [&](float t) {
                const Station &p = line[i > 0 ? i - 1 : 0], &q = line[i], &r = line[i + 1], &s = line[std::min(i + 2, line.size() - 1)];
                const auto spline = [t](float a0, float a1, float a2, float a3) {
                    return 0.5f * (2 * a1 + (a2 - a0) * t + (2 * a0 - 5 * a1 + 4 * a2 - a3) * t * t + (3 * a1 - a0 - 3 * a2 + a3) * t * t * t);
                };
                return Station{spline(p.z, q.z, r.z, s.z), spline(p.y, q.y, r.y, s.y), std::max(spline(p.tall, q.tall, r.tall, s.tall), 0.004f), std::max(spline(p.wide, q.wide, r.wide, s.wide), 0.004f)};
            };
            for (int k = 0; k < kSteps; ++k) {
                const Station u = at(static_cast<float>(k) / kSteps), v = at(static_cast<float>(k + 1) / kSteps);
                muscle(made, {0, u.y, u.z}, {0, v.y, v.z}, {u.wide, u.tall}, {v.wide, v.tall}, std::min(blend, 0.6f * std::min(u.wide, v.wide) + 0.004f));
            }
        }
        return out;
    }

    void horn(int bone, Vec3 root, Vec3 tip, Vec3 bend, float radius, Vec3 colour, Vec3 end, float roughness, float flat = 1) {
        constexpr int kRound = 9, kLong = 7;
        const auto base = static_cast<std::uint32_t>(beast_.hard.mesh.vertexCount());
        Vec3 side = normalize(cross(tip - root, std::fabs(normalize(tip - root).y) > 0.9f ? Vec3{0, 0, 1} : Vec3{0, 1, 0}));
        for (int i = 0; i <= kLong; ++i) {
            const float t = static_cast<float>(i) / kLong;
            const Vec3 centre = lerp(root, tip, t) + bend * (4 * t * (1 - t));
            const Vec3 ahead = normalize(tip - root + bend * (4 * (1 - 2 * t)));
            const Vec3 across = normalize(side - ahead * dot(side, ahead)), up = cross(ahead, across);
            const float r = radius * std::pow(1 - t, 0.75f) + 0.0004f;
            for (int k = 0; k < kRound; ++k) {
                const float angle = 2 * nvmen::kPi * static_cast<float>(k) / kRound;
                const Vec3 out = across * (std::cos(angle) * flat) + up * std::sin(angle);
                Vertex v;
                v.position = centre + out * r;
                v.normal = normalize(across * (std::cos(angle) / std::max(flat, 0.05f)) + up * std::sin(angle));
                v.albedo = lerp(colour, end, t);
                v.roughness = roughness;
                v.uv = {static_cast<float>(k) / kRound * 0.5f, length(tip - root) * t * 2};
                const Vec3 round = normalize(up * std::cos(angle) - across * std::sin(angle));
                v.tangent = {round.x, round.y, round.z, dot(cross(v.normal, round), ahead) < 0 ? -1.0f : 1.0f};
                hard(v, bone);
            }
        }
        for (int i = 0; i < kLong; ++i) {
            for (int k = 0; k < kRound; ++k) {
                const auto a = base + static_cast<std::uint32_t>(i * kRound + k), b = base + static_cast<std::uint32_t>(i * kRound + (k + 1) % kRound);
                beast_.hard.mesh.triangle(a, b, b + kRound);
                beast_.hard.mesh.triangle(a, b + kRound, a + kRound);
            }
        }
    }

    void eye(int bone, Vec3 centre, float radius, Vec3 out, Vec3 iris) {
        constexpr int kAcross = 28, kDown = 18;
        const auto base = static_cast<std::uint32_t>(beast_.hard.mesh.vertexCount());
        const Vec3 side = normalize(cross({0, 1, 0}, out)), up = cross(out, side);
        for (int j = 0; j <= kDown; ++j) {
            const float down = nvmen::kPi * static_cast<float>(j) / kDown;
            for (int i = 0; i <= kAcross; ++i) {
                const float round = 2 * nvmen::kPi * static_cast<float>(i) / kAcross;
                const Vec3 n = out * std::cos(down) + (side * std::cos(round) + up * std::sin(round)) * std::sin(down);
                Vertex v;
                v.position = centre + n * radius;
                v.normal = n;
                const float ring = std::sin(down), wide = std::fabs(std::cos(round)) * ring, high = std::fabs(std::sin(round)) * ring;
                const bool front = down < nvmen::kPi * 0.5f;
                const float pupil = wide / 0.16f + high * high / 0.3f;
                const float fibre = 0.75f + 0.25f * std::sin(round * 14);
                Vec3 colour = front && ring < 0.72f ? iris * (fibre * (1.2f - 0.7f * smooth(0.3f, 0.72f, ring))) : Vec3{0.05f, 0.035f, 0.025f};
                if (front && pupil < 1) colour = {0.003f, 0.003f, 0.003f};
                v.albedo = colour;
                v.roughness = 0.05f;
                const Vec3 level = std::fabs(n.y) < 0.95f ? normalize(cross(Vec3{0, 1, 0}, n)) : side;
                v.tangent = {level.x, level.y, level.z, 1};
                hard(v, bone);
            }
        }
        for (int j = 0; j < kDown; ++j) {
            for (int i = 0; i < kAcross; ++i) {
                const auto a = base + static_cast<std::uint32_t>(j * (kAcross + 1) + i), b = a + kAcross + 1;
                beast_.hard.mesh.triangle(a, a + 1, b + 1);
                beast_.hard.mesh.triangle(a, b + 1, b);
            }
        }
    }

    void plate(int bone, Vec3 root, Vec3 out, float tall, float wide, float thick, Vec3 colour, Vec3 rim) {
        constexpr int kAcross = 20, kUp = 28;
        const Vec3 up = normalize(out), along = normalize(Vec3{0, 0, 1} - up * up.z), side = cross(up, along);
        for (int face = 0; face < 2; ++face) {
            const auto base = static_cast<std::uint32_t>(beast_.hard.mesh.vertexCount());
            const float turn = face == 0 ? 1.0f : -1.0f;
            for (int j = 0; j <= kUp; ++j) {
                const float t = static_cast<float>(j) / kUp;
                const float reach = wide * 0.5f * (t < 0.36f ? 0.62f + 0.38f * std::sin(0.5f * nvmen::kPi * t / 0.36f) : std::pow(1 - (t - 0.36f) / 0.64f, 0.82f)) + 0.0015f;
                for (int i = 0; i <= kAcross; ++i) {
                    const float s = 2 * static_cast<float>(i) / kAcross - 1;
                    const Vec3 flat = root + up * (tall * t) + along * (s * reach - 0.12f * tall * t);
                    const float ridge = noise_.solidFbm(flat * 9, {4, 1, 2, 0.5f});
                    const float bulge = thick * std::min(1.0f, 2.2f * std::sqrt(std::max(1 - s * s, 0.0f))) * 0.62f * (1 - 0.8f * t) * (1 + 0.25f * ridge);
                    Vertex v;
                    v.position = flat + side * (turn * bulge);
                    v.normal = normalize(side * turn + along * (0.12f * s + 0.75f * s * std::pow(std::fabs(s), 7.0f) + 0.1f * noise_.solid(flat * 9)) + up * (0.1f + 0.1f * noise_.solid(flat * 8, 3)));
                    const float edge = std::max(std::fabs(s), smooth(0.7f, 1.0f, t));
                    const float stain = noise_.solidFbm(flat * 3, {4, 1.2f, 2.1f, 0.5f});
                    v.albedo = lerp(colour, rim, smooth(0.45f, 1.0f, edge)) * ((0.62f + 0.5f * smooth(0.0f, 0.5f, t)) * (1 + 0.4f * stain));
                    v.roughness = 0.68f;
                    v.uv = {(s * 0.5f * (0.55f * wide + 0.45f * reach) + 0.31f * wide) * 2, tall * t * 2};
                    const Vec3 flow = normalize(along - v.normal * dot(along, v.normal));
                    v.tangent = {flow.x, flow.y, flow.z, dot(cross(v.normal, flow), up) < 0 ? -1.0f : 1.0f};
                    hard(v, bone);
                }
            }
            for (int j = 0; j < kUp; ++j) {
                for (int i = 0; i < kAcross; ++i) {
                    const auto a = base + static_cast<std::uint32_t>(j * (kAcross + 1) + i), b = a + kAcross + 1;
                    if (face == 0) {
                        beast_.hard.mesh.triangle(a, b + 1, a + 1);
                        beast_.hard.mesh.triangle(a, b, b + 1);
                    } else {
                        beast_.hard.mesh.triangle(a, a + 1, b + 1);
                        beast_.hard.mesh.triangle(a, b + 1, b);
                    }
                }
            }
        }
    }

    float surface(Vec3 from, Vec3 direction, float reach) const {
        float t = 0;
        for (int k = 0; k < 60 && t < reach; ++k) {
            const float d = body_.at(from + direction * t, 0);
            if (d < 0.002f) return t;
            t += std::max(d * 0.7f, 0.002f);
        }
        return reach;
    }

    const nvmen::procedural::Noise &noise() const { return noise_; }

private:
    void hard(const Vertex &v, int bone) {
        beast_.hard.mesh.add(v);
        Weights w;
        w.bones[0] = static_cast<std::uint16_t>(bone);
        w.amounts[0] = 1;
        beast_.hard.weights.push_back(w);
    }

    void dress(const Net &net, const Coat &coat, float metresPerTile) {
        const std::size_t count = net.points.size();
        std::vector<Vertex> made(count);
        std::vector<Weights> weights(count);
        const float whole = body_.upper.z - body_.lower.z;
        nvmen::JobSystem::engine().parallelFor(0, count, 256, [&](std::size_t first, std::size_t last) {
            for (std::size_t i = first; i < last; ++i) {
                const Vec3 p = net.points[i];
                const int part = net.parts[i];
                Vertex v;
                const float e = whole * 0.0012f;
                const auto wrinkled = [&](Vec3 q) {
                    const float folds = noise_.solidRidged({q.x * 1.3f, q.y * 1.3f, q.z * 3.4f}, {4, 14.0f / whole * 2.2f, 2.1f, 0.5f});
                    const float lumps = noise_.solidFbm(q, {4, 5.0f / whole * 3.0f, 2, 0.5f});
                    return body_.at(q, part) - whole * (0.0011f * folds + 0.0016f * lumps);
                };
                v.normal = normalize(Vec3{wrinkled({p.x + e, p.y, p.z}) - wrinkled({p.x - e, p.y, p.z}), wrinkled({p.x, p.y + e, p.z}) - wrinkled({p.x, p.y - e, p.z}),
                                          wrinkled({p.x, p.y, p.z + e}) - wrinkled({p.x, p.y, p.z - e})});
                v.position = p;
                const Vec3 plain = body_.normal(p, part, e);
                const float up = plain.y, patchy = noise_.solidFbm(p, {5, 1 / coat.blotchSize, 2, 0.5f});
                const float shade = smooth(-0.55f, 0.75f, up + 0.35f * patchy);
                Vec3 colour = shade < 0.5f ? lerp(coat.belly, coat.flank, shade * 2) : lerp(coat.flank, coat.back, shade * 2 - 1);
                const float bend = noise_.solid({p.x, p.y * 1.4f, p.z}, 3) * 0.9f + 0.5f * p.y / coat.stripeLength;
                const float wave = std::sin(2 * nvmen::kPi * (p.z / coat.stripeLength + 0.35f * bend));
                const float stripe = smooth(0.15f, 0.62f, wave + 0.5f * patchy) * smooth(-0.35f, 0.4f, up);
                colour = lerp(colour, coat.mark, coat.stripes * stripe);
                colour = lerp(colour, coat.mark, coat.blotches * smooth(0.12f, 0.3f, patchy));
                const float fine = noise_.solidFbm(p, {3, 9, 2.3f, 0.6f});
                colour = colour * (1 + 0.35f * fine);
                const float hollow = std::clamp(body_.at(p + plain * (whole * 0.012f), part) / (whole * 0.012f), 0.0f, 1.0f);
                v.occlusion = 0.45f + 0.55f * hollow;
                v.albedo = nvmen::max(colour, Vec3{0.012f, 0.01f, 0.008f});
                v.roughness = 0.86f;
                made[i] = v;
                weights[i] = weigh(body_, p, part, beast_.bones.size());
            }
        });
        Skinned &skin = beast_.skin;
        std::unordered_map<std::uint64_t, std::uint32_t> known;
        for (std::size_t t = 0; t + 2 < net.triangles.size(); t += 3) {
            const std::uint32_t corner[3] = {net.triangles[t], net.triangles[t + 1], net.triangles[t + 2]};
            const Vec3 face = cross(net.points[corner[1]] - net.points[corner[0]], net.points[corner[2]] - net.points[corner[0]]);
            const Vec3 size{std::fabs(face.x), std::fabs(face.y), std::fabs(face.z)};
            const int axis = size.x >= size.y && size.x >= size.z ? 0 : size.y >= size.z ? 1 : 2;
            std::uint32_t out[3];
            for (int k = 0; k < 3; ++k) {
                const std::uint64_t name = static_cast<std::uint64_t>(corner[k]) * 3 + static_cast<std::uint64_t>(axis);
                const auto found = known.find(name);
                if (found != known.end()) {
                    out[k] = found->second;
                    continue;
                }
                Vertex v = made[corner[k]];
                const Vec3 p = v.position / metresPerTile;
                v.uv = axis == 0 ? Vec2{p.z, p.y} : axis == 1 ? Vec2{p.x, p.z} : Vec2{p.x, p.y};
                const Vec3 along = axis == 0 ? Vec3{0, 0, 1} : Vec3{1, 0, 0}, across = axis == 1 ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
                const Vec3 tangent = normalize(along - v.normal * dot(along, v.normal));
                v.tangent = {tangent.x, tangent.y, tangent.z, dot(cross(v.normal, tangent), across) < 0 ? -1.0f : 1.0f};
                out[k] = static_cast<std::uint32_t>(skin.mesh.vertexCount());
                known[name] = out[k];
                skin.mesh.add(v);
                skin.weights.push_back(weights[corner[k]]);
            }
            skin.mesh.triangle(out[0], out[1], out[2]);
        }
    }

    float detail_;
    nvmen::procedural::Noise noise_;
    Beast beast_;
    Body body_;
    std::vector<Region> finer_;
};

const Vec3 kHorn{0.07f, 0.055f, 0.04f}, kHornTip{0.02f, 0.016f, 0.012f}, kTooth{0.55f, 0.47f, 0.33f}, kToothTip{0.66f, 0.6f, 0.47f};

void theropodLeg(Maker &m, int hips, float side, float phase, float s, float bulk) {
    const Vec3 hip{0.2f * s * side, 1.84f * s, 0}, knee{0.27f * s * side, 1.06f * s, 0.4f * s}, ankle{0.24f * s * side, 0.52f * s, -0.18f * s}, ball{0.24f * s * side, 0.075f * s, 0.07f * s};
    const int upper = m.bone("thigh", hips, hip, knee), lower = m.bone("shin", upper, knee, ankle), foot = m.bone("foot", lower, ankle, ball), toes = m.bone("toes", foot, ball, ball + Vec3{0, 0, 0.36f * s});
    const float b = bulk * s;
    m.muscle(upper, hip + Vec3{0.05f * s * side, 0.02f * s, -0.04f * s}, lerp(hip, knee, 0.55f) + Vec3{0.02f * s * side, 0, -0.03f * s}, {0.17f * b, 0.4f * b}, {0.155f * b, 0.27f * b}, 0.11f * s);
    m.muscle(upper, hip + Vec3{0.02f * s * side, -0.1f * s, -0.26f * s}, lerp(hip, knee, 0.75f) + Vec3{0, -0.03f * s, -0.1f * s}, {0.13f * b, 0.2f * b}, {0.1f * b, 0.13f * b}, 0.12f * s);
    m.muscle(upper, lerp(hip, knee, 0.45f), knee, {0.15f * b, 0.25f * b}, {0.1f * b, 0.12f * b}, 0.1f * s);
    m.muscle(lower, knee + Vec3{0, -0.01f, -0.02f} * s, lerp(knee, ankle, 0.38f) + Vec3{0, 0, -0.04f * s}, {0.1f * b, 0.125f * b}, {0.112f * b, 0.165f * b}, 0.08f * s);
    m.muscle(lower, lerp(knee, ankle, 0.36f) + Vec3{0, 0, -0.03f * s}, ankle, {0.105f * b, 0.15f * b}, {0.052f * b, 0.07f * b}, 0.07f * s);
    m.muscle(foot, ankle, lerp(ankle, ball, 0.5f), {0.056f * b, 0.066f * b}, {0.05f * b, 0.05f * b}, 0.05f * s);
    m.muscle(foot, lerp(ankle, ball, 0.45f), ball, {0.05f * b, 0.05f * b}, {0.082f * b, 0.062f * b}, 0.05f * s);
    for (int toe = -1; toe <= 1; ++toe) {
        const float spread = 0.42f * static_cast<float>(toe), reach = toe == 0 ? 0.36f : 0.28f;
        const Vec3 ahead{std::sin(spread), 0, std::cos(spread)}, start = ball + Vec3{0.03f * s * static_cast<float>(toe), -0.02f * s, 0.01f * s};
        const Vec3 middle = start + ahead * (0.5f * reach * s) + Vec3{0, 0.012f * s, 0}, end = start + ahead * (reach * s) + Vec3{0, -0.022f * s, 0};
        m.muscle(toes, start, middle, {0.048f * b, 0.05f * b}, {0.043f * b, 0.046f * b}, 0.035f * s);
        m.muscle(toes, middle, end, {0.043f * b, 0.044f * b}, {0.03f * b, 0.034f * b}, 0.03f * s);
        m.horn(toes, end - ahead * (0.012f * s), end + ahead * (0.115f * s) + Vec3{0, -0.03f * s, 0}, Vec3{0, 0.014f * s, 0}, 0.024f * s, kHorn, kHornTip, 0.35f, 0.7f);
    }
    m.fine({std::min(0.02f, side) * s + (side > 0 ? 0.0f : -0.45f * s) + (side > 0 ? 0.0f : 0.43f * s) * 0, -0.03f * s, -0.12f * s}, {side > 0 ? 0.48f * s : -0.02f * s, 0.24f * s, 0.62f * s}, false);
    Leg leg;
    leg.upper = upper;
    leg.lower = lower;
    leg.foot = foot;
    leg.toes = toes;
    leg.side = side;
    leg.phase = phase;
    leg.hip = hip;
    leg.knee = knee;
    leg.ankle = ankle;
    leg.ball = ball;
    m.made().legs.push_back(leg);
}

void pillarLeg(Maker &m, int parent, bool front, float side, float phase, Vec3 hip, Vec3 knee, Vec3 ankle, float top, float middle, float low, float foot, float s) {
    for (Vec3 *p : {&hip, &knee, &ankle}) p->x *= side;
    const Vec3 ball{ankle.x, foot * 0.55f, ankle.z + foot * 0.35f};
    const int upper = m.bone(front ? "arm" : "thigh", parent, hip, knee), lower = m.bone(front ? "forearm" : "shin", upper, knee, ankle), sole = m.bone("foot", lower, ankle, ball), toes = m.bone("toes", sole, ball, ball + Vec3{0, 0, foot});
    m.muscle(upper, hip + Vec3{0.05f * side * s, top * 0.2f, 0}, lerp(hip, knee, 0.55f), {top * 0.62f, top * 1.1f}, {middle * 1.08f, middle * 1.35f}, top * 0.7f);
    m.muscle(upper, lerp(hip, knee, 0.45f), knee, {middle * 1.1f, middle * 1.4f}, {middle * 0.86f, middle * 0.92f}, middle * 0.7f);
    m.muscle(lower, knee, lerp(knee, ankle, 0.35f) + Vec3{0, 0, front ? 0.0f : -middle * 0.12f}, {middle * 0.86f, middle * 0.92f}, {middle * 0.84f, middle * 0.98f}, middle * 0.5f);
    m.muscle(lower, lerp(knee, ankle, 0.3f), ankle, {middle * 0.84f, middle * 0.95f}, {low, low}, middle * 0.5f);
    m.muscle(sole, ankle, {ball.x, foot * 0.2f, ball.z}, {low * 1.02f, low * 1.02f}, {foot * 0.9f, foot * 0.9f}, low * 0.6f);
    m.muscle(toes, {ball.x, foot * 0.36f, ball.z - foot * 0.2f}, {ball.x, foot * 0.3f, ball.z + foot * 0.35f}, {foot * 0.9f, foot * 0.4f}, {foot * 0.76f, foot * 0.3f}, foot * 0.3f);
    m.boxy(0.3f);
    for (int toe = -1; toe <= 1; ++toe) {
        const float angle = 0.55f * static_cast<float>(toe);
        const Vec3 ahead{std::sin(angle), 0, std::cos(angle)};
        const Vec3 root = Vec3{ball.x, foot * 0.2f, ball.z + foot * 0.2f} + ahead * (foot * 0.62f);
        m.horn(toes, root, root + ahead * (foot * 0.4f) + Vec3{0, -foot * 0.14f, 0}, Vec3{0, foot * 0.06f, 0}, foot * 0.17f, kHorn, kHornTip, 0.5f, 1.2f);
    }
    Leg leg;
    leg.upper = upper;
    leg.lower = lower;
    leg.foot = sole;
    leg.toes = toes;
    leg.side = side;
    leg.phase = phase;
    leg.front = front;
    leg.hip = hip;
    leg.knee = knee;
    leg.ankle = ankle;
    leg.ball = ball;
    m.made().legs.push_back(leg);
}

Beast hunter(Kind kind, std::uint32_t seed, float detail) {
    const bool small = kind == Kind::Dryosaurus;
    const float s = small ? 0.52f : 1.0f, slim = small ? 0.72f : 1.0f;
    Maker m(kind, seed, detail);
    const auto up = [&](std::vector<Station> line) {
        for (Station &each : line) each = {each.z * s, each.y * s, each.tall * s * slim, each.wide * s * slim};
        return line;
    };
    Beast &b = m.made();
    b.hips = m.bone("hips", -1, {0, 1.92f * s, 0}, {0, 1.9f * s, 0.5f * s});
    m.muscle(b.hips, {0, 1.93f * s, -0.32f * s}, {0, 1.94f * s, 0.36f * s}, {0.23f * s * slim, 0.36f * s * slim}, {0.26f * s * slim, 0.4f * s * slim}, 0.2f * s);
    m.muscle(b.hips, {0, 1.6f * s, -0.2f * s}, {0, 1.42f * s, 0.2f * s}, {0.1f * s * slim, 0.14f * s * slim}, {0.09f * s * slim, 0.09f * s * slim}, 0.2f * s);
    b.spine = m.chain("back", b.hips, up({{0.3f, 1.93f, 0.4f, 0.27f}, {0.72f, 1.86f, 0.46f, 0.33f}, {1.16f, 1.83f, 0.48f, 0.33f}, {1.56f, 1.89f, 0.4f, 0.26f}}), 0.2f * s);
    b.neck = m.chain("neck", b.spine.back(), small ? up({{1.5f, 1.9f, 0.3f, 0.2f}, {1.74f, 2.1f, 0.2f, 0.14f}, {1.9f, 2.36f, 0.15f, 0.11f}, {2.02f, 2.62f, 0.13f, 0.1f}, {2.12f, 2.82f, 0.13f, 0.11f}})
                                                   : up({{1.5f, 1.9f, 0.37f, 0.24f}, {1.78f, 2.08f, 0.31f, 0.2f}, {2.02f, 2.32f, 0.27f, 0.175f}, {2.24f, 2.54f, 0.25f, 0.165f}, {2.5f, 2.68f, 0.24f, 0.16f}}), 0.14f * s);
    b.tail = m.chain("tail", b.hips, up({{-0.24f, 1.92f, 0.38f, 0.25f}, {-0.8f, 1.88f, 0.34f, 0.215f}, {-1.4f, 1.85f, 0.265f, 0.165f}, {-2.05f, 1.82f, 0.19f, 0.108f}, {-2.75f, 1.84f, 0.138f, 0.078f}, {-3.45f, 1.88f, 0.095f, 0.055f}, {-4.15f, 1.93f, 0.06f, 0.036f}, {-4.85f, 1.98f, 0.024f, 0.016f}}), 0.14f * s);
    if (small) {
        const Vec3 c{0, 2.84f * s, 2.14f * s};
        const float h = 0.62f * s;
        b.head = m.bone("head", b.neck.back(), c, c + Vec3{0, 0, h * 0.8f});
        m.muscle(b.head, c + Vec3{0, 0.02f, -0.02f} * h, c + Vec3{0, 0.01f, 0.32f} * h, {0.15f * h, 0.19f * h}, {0.135f * h, 0.165f * h}, 0.08f * h);
        m.muscle(b.head, c + Vec3{0, 0.0f, 0.3f} * h, c + Vec3{0, -0.05f, 0.68f} * h, {0.12f * h, 0.14f * h}, {0.06f * h, 0.085f * h}, 0.08f * h);
        m.boxy(0.45f);
        m.both(b.head, c + Vec3{0.075f, -0.06f, 0.02f} * h, c + Vec3{0.07f, -0.1f, 0.4f} * h, {0.06f * h, 0.1f * h}, {0.03f * h, 0.04f * h}, 0.06f * h);
        m.carveBoth(b.head, c + Vec3{0.17f, 0.055f, 0.2f} * h, c + Vec3{0.17f, 0.055f, 0.24f} * h, {0.055f * h, 0.055f * h}, {0.055f * h, 0.055f * h}, 0.04f * h);
        const Vec3 hinge = c + Vec3{0, -0.13f, 0.05f} * h;
        b.jaw = m.bone("jaw", b.head, hinge, hinge + Vec3{0, 0, 0.5f} * h);
        m.muscle(b.jaw, hinge + Vec3{0, -0.01f, 0} * h, hinge + Vec3{0, 0.005f, 0.56f} * h, {0.1f * h, 0.085f * h}, {0.045f * h, 0.045f * h}, 0.04f * h, 1);
        for (float side : {-1.0f, 1.0f}) m.socket(b.head, c + Vec3{0.103f * side, 0.055f, 0.22f} * h, 0.05f * h, normalize({side, 0.12f, 0.22f}), {0.32f, 0.15f, 0.03f});
        m.fine(c + Vec3{-0.3f, -0.4f, -0.25f} * h, c + Vec3{0.3f, 0.35f, 0.95f} * h, true);
        m.fine(c + Vec3{-0.3f, -0.45f, -0.25f} * h, c + Vec3{0.3f, 0.35f, 0.95f} * h, true, 1);
    } else {
        const Vec3 c{0, 2.7f, 2.5f};
        b.head = m.bone("head", b.neck.back(), c, c + Vec3{0, 0, 0.75f});
        m.muscle(b.head, c + Vec3{0, 0.01f, -0.08f}, c + Vec3{0, 0.035f, 0.26f}, {0.155f, 0.2f}, {0.14f, 0.185f}, 0.1f);
        m.boxy(0.5f);
        m.muscle(b.head, c + Vec3{0, 0.035f, 0.22f}, c + Vec3{0, 0.02f, 0.62f}, {0.125f, 0.18f}, {0.086f, 0.155f}, 0.08f);
        m.boxy(0.75f);
        m.muscle(b.head, c + Vec3{0, 0.015f, 0.56f}, c + Vec3{0, -0.005f, 0.83f}, {0.088f, 0.155f}, {0.064f, 0.12f}, 0.06f);
        m.boxy(0.7f);
        m.both(b.head, c + Vec3{0.105f, -0.05f, -0.04f}, c + Vec3{0.1f, -0.1f, 0.2f}, {0.075f, 0.13f}, {0.045f, 0.06f}, 0.07f);
        m.both(b.head, c + Vec3{0.092f, -0.1f, 0.16f}, c + Vec3{0.058f, -0.115f, 0.8f}, {0.03f, 0.035f}, {0.02f, 0.03f}, 0.04f);
        m.both(b.head, c + Vec3{0.1f, 0.17f, 0.2f}, c + Vec3{0.098f, 0.2f, 0.36f}, {0.03f, 0.035f}, {0.026f, 0.05f}, 0.05f);
        m.both(b.head, c + Vec3{0.097f, 0.2f, 0.33f}, c + Vec3{0.1f, 0.262f, 0.37f}, {0.024f, 0.036f}, {0.007f, 0.01f}, 0.03f);
        m.both(b.head, c + Vec3{0.088f, 0.185f, 0.36f}, c + Vec3{0.052f, 0.13f, 0.78f}, {0.02f, 0.03f}, {0.016f, 0.02f}, 0.045f);
        m.carveBoth(b.head, c + Vec3{0.165f, 0.095f, 0.27f}, c + Vec3{0.165f, 0.095f, 0.29f}, {0.05f, 0.042f}, {0.05f, 0.042f}, 0.035f);
        m.carveBoth(b.head, c + Vec3{0.145f, 0.05f, 0.4f}, c + Vec3{0.125f, 0.02f, 0.56f}, {0.024f, 0.075f}, {0.02f, 0.045f}, 0.045f);
        m.carveBoth(b.head, c + Vec3{0.07f, 0.055f, 0.8f}, c + Vec3{0.068f, 0.045f, 0.835f}, {0.018f, 0.015f}, {0.017f, 0.012f}, 0.014f);
        const Vec3 hinge = c + Vec3{0, -0.13f, 0.0f};
        b.jaw = m.bone("jaw", b.head, hinge, hinge + Vec3{0, -0.03f, 0.74f});
        m.muscle(b.jaw, hinge + Vec3{0, -0.035f, 0.0f}, hinge + Vec3{0, -0.06f, 0.4f}, {0.112f, 0.1f}, {0.08f, 0.075f}, 0.06f, 1);
        m.boxy(0.6f);
        m.muscle(b.jaw, hinge + Vec3{0, -0.06f, 0.36f}, hinge + Vec3{0, -0.055f, 0.77f}, {0.082f, 0.075f}, {0.05f, 0.066f}, 0.05f, 1);
        m.boxy(0.7f);
        m.muscle(b.neck.back(), c + Vec3{0, -0.2f, 0.1f}, c + Vec3{0, -0.32f, -0.2f}, {0.075f, 0.05f}, {0.11f, 0.1f}, 0.1f);
        for (float side : {-1.0f, 1.0f}) {
            m.socket(b.head, c + Vec3{0.112f * side, 0.098f, 0.277f}, 0.029f, normalize({side, 0.06f, 0.42f}), {0.5f, 0.24f, 0.03f});
            for (int k = 0; k < 15; ++k) {
                const float t = static_cast<float>(k) / 14, z = mix(0.24f, 0.79f, t), size = (0.036f + 0.03f * std::sin(nvmen::kPi * (0.25f + 0.6f * t))) * (k % 3 == 1 ? 0.72f : 1.0f);
                const float x = mix(0.093f, 0.05f, std::pow(t, 1.5f));
                const Vec3 root = c + Vec3{x * side, -0.122f - 0.006f * t, z};
                m.horn(b.head, root, root + Vec3{0, -size, -0.012f}, {0, 0, 0.004f}, 0.0095f, kTooth, kToothTip, 0.22f, 0.6f);
                if (k < 14) {
                    const Vec3 low = hinge + Vec3{(x - 0.026f) * side, -0.006f, z - 0.02f};
                    m.horn(b.jaw, low, low + Vec3{0, size * 0.75f, -0.008f}, {0, 0, 0.003f}, 0.008f, kTooth, kToothTip, 0.22f, 0.6f);
                }
            }
        }
        m.fine(c + Vec3{-0.27f, -0.33f, -0.16f}, c + Vec3{0.27f, 0.32f, 0.96f}, true);
        m.fine(c + Vec3{-0.27f, -0.36f, -0.24f}, c + Vec3{0.27f, 0.2f, 0.96f}, true, 1);
    }
    for (float side : {-1.0f, 1.0f}) {
        const Vec3 shoulder = Vec3{0.24f * slim * side, 1.6f, 1.52f} * s, elbow = Vec3{0.29f * slim * side, 1.3f, 1.36f} * s, wrist = Vec3{0.25f * slim * side, 1.16f, 1.6f} * s;
        const int arm = m.bone("arm", b.spine.back(), shoulder, elbow), fore = m.bone("forearm", arm, elbow, wrist), hand = m.bone("hand", fore, wrist, wrist + Vec3{0, -0.05f, 0.16f} * s);
        const float t = small ? 0.62f : 1.0f;
        m.muscle(arm, shoulder + Vec3{-0.03f * side, 0.1f, 0.0f} * s, lerp(shoulder, elbow, 0.5f), Vec2{0.09f, 0.14f} * (s * t), Vec2{0.07f, 0.09f} * (s * t), 0.12f * s);
        m.muscle(arm, lerp(shoulder, elbow, 0.4f), elbow, Vec2{0.07f, 0.09f} * (s * t), Vec2{0.05f, 0.056f} * (s * t), 0.06f * s);
        m.muscle(fore, elbow, wrist, Vec2{0.054f, 0.062f} * (s * t), Vec2{0.034f, 0.034f} * (s * t), 0.05f * s);
        m.muscle(hand, wrist, wrist + Vec3{0, -0.03f, 0.075f} * s, Vec2{0.036f, 0.034f} * (s * t), Vec2{0.042f, 0.028f} * (s * t), 0.03f * s);
        for (int finger = -1; finger <= 1; ++finger) {
            const Vec3 root = wrist + Vec3{0.026f * static_cast<float>(finger), -0.03f, 0.075f} * s, tip = root + Vec3{0.03f * static_cast<float>(finger), -0.075f, 0.095f - 0.02f * std::fabs(static_cast<float>(finger))} * s;
            m.muscle(hand, root, tip, Vec2{0.019f, 0.02f} * (s * t), Vec2{0.014f, 0.015f} * (s * t), 0.014f * s);
            m.horn(hand, tip, tip + Vec3{0, -0.09f, 0.015f} * (s * t), Vec3{0, 0.0f, 0.02f} * (s * t), 0.013f * s * t, kHorn, kHornTip, 0.3f, 0.6f);
        }
        const float lowX = side > 0 ? 0.08f : -0.5f, highX = side > 0 ? 0.5f : -0.08f;
        m.fine(Vec3{lowX, 0.96f, 1.24f} * s, Vec3{highX, 1.42f, 1.92f} * s, false);
        theropodLeg(m, b.hips, side, side > 0 ? 0.0f : 0.5f, s, small ? 0.66f : 1.0f);
    }
    if (!small) {
        for (int k = 0; k < 74; ++k) {
            const float z = 2.38f - 0.074f * static_cast<float>(k), top = 4 - m.surface({0, 4, z}, {0, -1, 0}, 4), tall = 0.034f * (0.55f + 0.45f * std::sin(static_cast<float>(k) * 2.4f)) * smooth(-3.1f, -1.4f, z) + 0.012f;
            int bone = b.hips;
            float best = kFar;
            for (const std::vector<int> *line : {&b.spine, &b.neck, &b.tail}) {
                for (int each : *line) {
                    const Bone &at = b.bones[static_cast<std::size_t>(each)];
                    const float away = std::fabs((at.head.z + at.tail.z) * 0.5f - z);
                    if (away < best) {
                        best = away;
                        bone = each;
                    }
                }
            }
            m.horn(bone, {0, top - 0.02f, z}, {0, top + tall, z - 0.045f}, {0, 0.012f, 0.012f}, 0.026f, {0.1f, 0.07f, 0.05f}, {0.045f, 0.035f, 0.03f}, 0.6f, 0.42f);
        }
    }
    b.length = 8.2f * s;
    b.hipHeight = 1.78f * s;
    b.stride = small ? 1.75f : 2.7f;
    b.duty = small ? 0.5f : 0.6f;
    b.lift = 0.24f * s;
    b.pace = small ? 2.2f : 1.75f;
    b.weight = small ? 0.09f : 2.0f;
    Coat coat;
    if (small) {
        coat = {{0.12f, 0.13f, 0.06f}, {0.25f, 0.22f, 0.11f}, {0.5f, 0.45f, 0.33f}, {0.05f, 0.05f, 0.03f}, 0.75f, 0.13f, 0.1f, 0.3f, {}, 0};
    } else {
        coat = {{0.085f, 0.06f, 0.04f}, {0.23f, 0.15f, 0.085f}, {0.44f, 0.35f, 0.24f}, {0.035f, 0.026f, 0.02f}, 0.8f, 0.44f, 0.15f, 0.55f, {}, 0};
    }
    return m.finish(small ? 0.02f : 0.034f, small ? 0.0075f : 0.0105f, small ? 0.008f : 0.0125f, coat, small ? 0.22f : 0.42f);
}

Beast giant(std::uint32_t seed, float detail) {
    Maker m(Kind::Brachiosaurus, seed, detail);
    Beast &b = m.made();
    b.hips = m.bone("hips", -1, {0, 4.05f, 0}, {0, 4.1f, 0.8f});
    m.muscle(b.hips, {0, 3.85f, -0.6f}, {0, 3.8f, 0.7f}, {0.95f, 0.95f}, {1.15f, 1.2f}, 0.6f);
    b.spine = m.chain("back", b.hips, {{0.5f, 3.82f, 1.15f, 1.12f}, {1.6f, 3.86f, 1.36f, 1.34f}, {2.8f, 4.12f, 1.38f, 1.32f}, {3.8f, 4.62f, 1.12f, 1.0f}}, 0.6f);
    b.neck = m.chain("neck", b.spine.back(), {{3.6f, 4.75f, 1.1f, 0.92f}, {4.4f, 5.75f, 0.78f, 0.6f}, {5.0f, 6.9f, 0.58f, 0.43f}, {5.5f, 8.1f, 0.47f, 0.35f}, {5.95f, 9.3f, 0.39f, 0.295f}, {6.4f, 10.45f, 0.325f, 0.25f}, {6.95f, 11.45f, 0.275f, 0.22f}, {7.5f, 11.98f, 0.245f, 0.205f}}, 0.3f);
    b.tail = m.chain("tail", b.hips, {{-0.45f, 3.92f, 0.85f, 0.78f}, {-1.5f, 3.68f, 0.64f, 0.54f}, {-2.6f, 3.4f, 0.47f, 0.39f}, {-3.8f, 3.18f, 0.34f, 0.28f}, {-5.0f, 3.02f, 0.235f, 0.195f}, {-6.2f, 2.94f, 0.155f, 0.13f}, {-7.4f, 2.92f, 0.09f, 0.078f}, {-8.5f, 2.96f, 0.032f, 0.03f}}, 0.35f);
    const Vec3 c{0, 12.05f, 7.62f};
    b.head = m.bone("head", b.neck.back(), c, c + Vec3{0, -0.15f, 0.8f});
    m.muscle(b.head, c + Vec3{0, 0.0f, -0.08f}, c + Vec3{0, 0.0f, 0.3f}, {0.19f, 0.215f}, {0.175f, 0.2f}, 0.1f);
    m.muscle(b.head, c + Vec3{0, 0.1f, 0.2f}, c + Vec3{0, 0.05f, 0.42f}, {0.085f, 0.2f}, {0.075f, 0.15f}, 0.12f);
    m.muscle(b.head, c + Vec3{0, -0.06f, 0.3f}, c + Vec3{0, -0.1f, 0.74f}, {0.155f, 0.13f}, {0.15f, 0.1f}, 0.1f);
    m.boxy(0.55f);
    m.both(b.head, c + Vec3{0.12f, -0.08f, 0.0f}, c + Vec3{0.11f, -0.13f, 0.4f}, {0.08f, 0.13f}, {0.05f, 0.06f}, 0.09f);
    m.carveBoth(b.head, c + Vec3{0.215f, 0.035f, 0.2f}, c + Vec3{0.215f, 0.035f, 0.24f}, {0.06f, 0.05f}, {0.06f, 0.05f}, 0.05f);
    m.carveBoth(b.head, c + Vec3{0.075f, -0.02f, 0.69f}, c + Vec3{0.085f, -0.03f, 0.73f}, {0.025f, 0.02f}, {0.02f, 0.016f}, 0.02f);
    const Vec3 hinge = c + Vec3{0, -0.17f, 0.08f};
    b.jaw = m.bone("jaw", b.head, hinge, hinge + Vec3{0, -0.06f, 0.6f});
    m.muscle(b.jaw, hinge + Vec3{0, -0.02f, 0}, hinge + Vec3{0, -0.035f, 0.63f}, {0.15f, 0.11f}, {0.125f, 0.075f}, 0.06f, 1);
    m.boxy(0.6f);
    m.muscle(b.neck.back(), c + Vec3{0, -0.2f, 0.12f}, c + Vec3{0, -0.36f, -0.25f}, {0.1f, 0.07f}, {0.15f, 0.12f}, 0.14f);
    for (float side : {-1.0f, 1.0f}) m.socket(b.head, c + Vec3{0.15f * side, 0.035f, 0.22f}, 0.036f, normalize({side, 0.05f, 0.25f}), {0.2f, 0.1f, 0.035f});
    m.fine(c + Vec3{-0.42f, -0.5f, -0.4f}, c + Vec3{0.42f, 0.45f, 0.98f}, true);
    m.fine(c + Vec3{-0.42f, -0.5f, -0.4f}, c + Vec3{0.42f, 0.45f, 0.98f}, true, 1);
    const int chest = b.spine.back();
    for (float side : {-1.0f, 1.0f}) {
        pillarLeg(m, b.hips, false, side, side > 0 ? 0.0f : 0.5f, {0.72f, 3.45f, 0.0f}, {0.8f, 1.85f, 0.22f}, {0.78f, 0.52f, -0.12f}, 0.84f, 0.43f, 0.31f, 0.46f, 1.8f);
        pillarLeg(m, chest, true, side, side > 0 ? 0.22f : 0.72f, {0.78f, 3.95f, 3.35f}, {0.86f, 2.1f, 3.2f}, {0.78f, 0.62f, 3.32f}, 0.74f, 0.39f, 0.27f, 0.37f, 1.8f);
        for (float z : {-0.35f, 2.85f}) m.fine({side > 0 ? 0.2f : -1.4f, -0.05f, z - 0.45f}, {side > 0 ? 1.4f : -0.2f, 0.66f, z + 1.25f}, false);
    }
    b.length = 17;
    b.hipHeight = 3.45f;
    b.stride = 2.9f;
    b.duty = 0.72f;
    b.lift = 0.34f;
    b.pace = 1.15f;
    b.weight = 38;
    const Coat coat{{0.13f, 0.125f, 0.105f}, {0.25f, 0.225f, 0.18f}, {0.42f, 0.37f, 0.295f}, {0.075f, 0.075f, 0.065f}, 0.12f, 1.4f, 0.55f, 1.3f, {}, 0};
    return m.finish(0.075f, 0.018f, 0.036f, coat, 0.75f);
}

Beast armoured(std::uint32_t seed, float detail) {
    Maker m(Kind::Stegosaurus, seed, detail);
    Beast &b = m.made();
    b.hips = m.bone("hips", -1, {0, 2.0f, 0}, {0, 2.0f, 0.4f});
    m.muscle(b.hips, {0, 1.86f, -0.35f}, {0, 1.84f, 0.4f}, {0.5f, 0.56f}, {0.62f, 0.7f}, 0.35f);
    b.spine = m.chain("back", b.hips, {{0.3f, 1.84f, 0.7f, 0.62f}, {0.95f, 1.66f, 0.76f, 0.7f}, {1.55f, 1.42f, 0.64f, 0.58f}, {2.05f, 1.2f, 0.46f, 0.39f}}, 0.3f);
    b.neck = m.chain("neck", b.spine.back(), {{1.95f, 1.22f, 0.44f, 0.36f}, {2.32f, 1.14f, 0.27f, 0.215f}, {2.64f, 1.12f, 0.185f, 0.15f}, {2.94f, 1.1f, 0.145f, 0.12f}}, 0.14f);
    b.tail = m.chain("tail", b.hips, {{-0.25f, 1.9f, 0.52f, 0.44f}, {-0.85f, 1.86f, 0.4f, 0.32f}, {-1.45f, 1.76f, 0.3f, 0.235f}, {-2.05f, 1.68f, 0.215f, 0.17f}, {-2.65f, 1.64f, 0.145f, 0.118f}, {-3.25f, 1.64f, 0.06f, 0.052f}}, 0.2f);
    const Vec3 c{0, 1.1f, 2.98f};
    b.head = m.bone("head", b.neck.back(), c, c + Vec3{0, -0.05f, 0.42f});
    m.muscle(b.head, c + Vec3{0, 0, -0.03f}, c + Vec3{0, -0.005f, 0.17f}, {0.092f, 0.098f}, {0.084f, 0.086f}, 0.05f);
    m.muscle(b.head, c + Vec3{0, -0.01f, 0.14f}, c + Vec3{0, -0.05f, 0.4f}, {0.076f, 0.078f}, {0.04f, 0.046f}, 0.05f);
    m.boxy(0.4f);
    m.both(b.head, c + Vec3{0.05f, -0.04f, 0.0f}, c + Vec3{0.045f, -0.065f, 0.24f}, {0.04f, 0.055f}, {0.022f, 0.025f}, 0.04f);
    m.carveBoth(b.head, c + Vec3{0.103f, 0.025f, 0.12f}, c + Vec3{0.103f, 0.025f, 0.14f}, {0.028f, 0.026f}, {0.028f, 0.026f}, 0.02f);
    const Vec3 hinge = c + Vec3{0, -0.075f, 0.04f};
    b.jaw = m.bone("jaw", b.head, hinge, hinge + Vec3{0, -0.03f, 0.34f});
    m.muscle(b.jaw, hinge, hinge + Vec3{0, -0.008f, 0.34f}, {0.068f, 0.05f}, {0.032f, 0.03f}, 0.03f, 1);
    for (float side : {-1.0f, 1.0f}) m.socket(b.head, c + Vec3{0.068f * side, 0.026f, 0.13f}, 0.019f, normalize({side, 0.1f, 0.2f}), {0.25f, 0.13f, 0.03f});
    m.fine(c + Vec3{-0.22f, -0.24f, -0.12f}, c + Vec3{0.22f, 0.22f, 0.56f}, true);
    m.fine(c + Vec3{-0.22f, -0.26f, -0.12f}, c + Vec3{0.22f, 0.22f, 0.56f}, true, 1);
    const int chest = b.spine.back();
    for (float side : {-1.0f, 1.0f}) {
        pillarLeg(m, b.hips, false, side, side > 0 ? 0.0f : 0.5f, {0.4f, 1.72f, 0.02f}, {0.44f, 0.92f, 0.16f}, {0.42f, 0.27f, -0.08f}, 0.5f, 0.225f, 0.14f, 0.21f, 0.9f);
        pillarLeg(m, chest, true, side, side > 0 ? 0.25f : 0.75f, {0.36f, 1.08f, 1.82f}, {0.47f, 0.62f, 1.66f}, {0.4f, 0.2f, 1.8f}, 0.36f, 0.17f, 0.11f, 0.16f, 0.7f);
        for (float z : {-0.2f, 1.68f}) m.fine({side > 0 ? 0.12f : -0.76f, -0.04f, z - 0.22f}, {side > 0 ? 0.76f : -0.12f, 0.36f, z + 0.62f}, false);
    }
    const Vec3 inner{0.2f, 0.115f, 0.065f}, rim{0.075f, 0.058f, 0.045f};
    const float along[17] = {2.72f, 2.5f, 2.28f, 2.04f, 1.78f, 1.48f, 1.16f, 0.82f, 0.46f, 0.08f, -0.3f, -0.68f, -1.04f, -1.38f, -1.7f, -2.0f, -2.28f};
    for (int k = 0; k < 17; ++k) {
        const float z = along[k], big = std::exp(-std::pow((z - 0.25f) / 1.35f, 2.0f)), side = k % 2 == 0 ? 1.0f : -1.0f;
        const float fall = m.surface({0.05f * side, 4, z}, {0, -1, 0}, 4), top = 4 - fall;
        int bone = b.hips;
        float best = kFar;
        for (const std::vector<int> *line : {&b.spine, &b.neck, &b.tail}) {
            for (int each : *line) {
                const Bone &at = b.bones[static_cast<std::size_t>(each)];
                const float away = std::fabs((at.head.z + at.tail.z) * 0.5f - z);
                if (away < best) {
                    best = away;
                    bone = each;
                }
            }
        }
        const float tall = 0.13f + 0.62f * big;
        m.plate(bone, {0.055f * side, top - 0.05f, z}, {0.2f * side, 1, -0.06f}, tall, tall * 0.92f, 0.022f + 0.02f * big, inner, rim);
    }
    const int end = b.tail.back(), before = b.tail[b.tail.size() - 2];
    for (float side : {-1.0f, 1.0f}) {
        m.horn(before, {0.05f * side, 1.68f, -2.52f}, {0.46f * side, 1.98f, -2.86f}, {0.03f * side, -0.02f, 0}, 0.042f, {0.16f, 0.13f, 0.095f}, {0.34f, 0.29f, 0.21f}, 0.42f);
        m.horn(end, {0.04f * side, 1.67f, -2.86f}, {0.4f * side, 1.9f, -3.26f}, {0.03f * side, -0.02f, 0}, 0.036f, {0.16f, 0.13f, 0.095f}, {0.34f, 0.29f, 0.21f}, 0.42f);
    }
    b.length = 6.6f;
    b.hipHeight = 1.72f;
    b.stride = 1.4f;
    b.duty = 0.7f;
    b.lift = 0.14f;
    b.pace = 0.95f;
    b.weight = 3.5f;
    const Coat coat{{0.10f, 0.095f, 0.055f}, {0.21f, 0.175f, 0.095f}, {0.4f, 0.33f, 0.22f}, {0.05f, 0.045f, 0.03f}, 0.3f, 0.6f, 0.45f, 0.45f, {}, 0};
    return m.finish(0.034f, 0.0085f, 0.0145f, coat, 0.42f);
}

std::uint8_t byte(float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); }

}

Beast beast(Kind kind, std::uint32_t seed, float detail) {
    switch (kind) {
    case Kind::Brachiosaurus: return giant(seed, detail);
    case Kind::Stegosaurus: return armoured(seed, detail);
    default: return hunter(kind, seed, detail);
    }
}

nvmen::render::SurfaceMaps maps(const nvmen::render::HeightMap &height, const std::vector<float> &tone, const std::vector<float> &groove, float gloss, float metres) {
    const std::size_t cells = tone.size();
    std::vector<std::uint8_t> albedo(cells * 4), orm(cells * 4);
    for (std::size_t k = 0; k < cells; ++k) {
        const float c = std::clamp(tone[k] * (0.5f + 0.5f * groove[k]) * 0.86f, 0.0f, 1.0f);
        const std::uint8_t shown = byte(nvmen::render::encodeSrgb(c));
        albedo[k * 4] = albedo[k * 4 + 1] = albedo[k * 4 + 2] = shown;
        albedo[k * 4 + 3] = 255;
        orm[k * 4] = byte(0.35f + 0.65f * groove[k]);
        orm[k * 4 + 1] = byte(1 - gloss * groove[k]);
        orm[k * 4 + 2] = 0;
        orm[k * 4 + 3] = 255;
    }
    nvmen::render::SurfaceMaps out;
    out.albedo = nvmen::render::makeTexture(height.width, height.height, nvmen::render::Encoding::Srgb, albedo);
    out.normal = nvmen::render::normalsFromHeight(height, 1.0f);
    out.orm = nvmen::render::makeTexture(height.width, height.height, nvmen::render::Encoding::Linear, orm);
    out.metresPerTile = metres;
    return out;
}

nvmen::render::SurfaceMaps keratin(std::uint32_t seed) {
    constexpr int kSize = 512;
    constexpr float kMetres = 0.5f;
    const auto cells = static_cast<std::size_t>(kSize) * kSize;
    nvmen::render::HeightMap height;
    height.width = height.height = kSize;
    height.texelMetres = kMetres / kSize;
    height.values.assign(cells, 0);
    std::vector<float> tone(cells), groove(cells);
    nvmen::JobSystem::engine().parallelFor(0, kSize, 16, [&](std::size_t first, std::size_t last) {
        for (std::size_t row = first; row < last; ++row) {
            for (int x = 0; x < kSize; ++x) {
                const float u = static_cast<float>(x) / kSize, v = static_cast<float>(row) / kSize;
                const float bend = 0.05f * nvmen::render::periodicFbm(u * 4, v * 4, 4, 4, 3, seed);
                const float vessel = std::fabs(nvmen::render::periodicFbm((u + bend) * 11, v * 2, 11, 2, 3, seed + 3));
                const float fibre = nvmen::render::periodicFbm((u + 0.4f * bend) * 70, v * 5, 70, 5, 3, seed + 7), pits = nvmen::render::periodicFbm(u * 48, v * 48, 48, 48, 2, seed + 9);
                const float quiet = smooth(0.0f, 0.03f, std::min(u, 1 - u)), cut = (1 - smooth(0.0f, 0.075f, vessel)) * quiet;
                const std::size_t k = row * kSize + static_cast<std::size_t>(x);
                height.values[k] = quiet * (0.0011f * fibre + 0.0004f * pits) - 0.0032f * cut;
                tone[k] = 1 + quiet * (0.28f * fibre + 0.16f * nvmen::render::periodicFbm(u * 7, v * 3, 7, 3, 4, seed + 13));
                groove[k] = 1 - 0.8f * cut;
            }
        }
    });
    return maps(height, tone, groove, 0.3f, kMetres);
}

nvmen::render::SurfaceMaps hide(const SkinRecipe &recipe) {
    const int size = recipe.size, n = recipe.scales;
    const auto cells = static_cast<std::size_t>(size) * static_cast<std::size_t>(size);
    nvmen::render::HeightMap height;
    height.width = height.height = size;
    height.texelMetres = recipe.metres / static_cast<float>(size);
    height.values.assign(cells, 0);
    std::vector<float> tone(cells), groove(cells);
    const auto unit = [&](int x, int y, std::uint32_t salt) { return nvmen::procedural::unit(nvmen::procedural::hash(((x % n) + n) % n, ((y % n) + n) % n, recipe.seed + salt)); };
    nvmen::JobSystem::engine().parallelFor(0, static_cast<std::size_t>(size), 16, [&](std::size_t first, std::size_t last) {
        for (std::size_t row = first; row < last; ++row) {
            for (int x = 0; x < size; ++x) {
                const float u = static_cast<float>(x) / static_cast<float>(size), v = static_cast<float>(row) / static_cast<float>(size);
                const float bend = 0.35f * nvmen::render::periodicFbm(u * 6, v * 6, 6, 6, 3, recipe.seed + 5);
                const float px = u * static_cast<float>(n) + bend, py = v * static_cast<float>(n) + bend * 0.7f;
                const int cx = static_cast<int>(std::floor(px)), cy = static_cast<int>(std::floor(py));
                float nearest = 9, second = 9;
                int ox = 0, oy = 0;
                for (int j = -2; j <= 2; ++j) {
                    for (int i = -2; i <= 2; ++i) {
                        const float shift = ((cy + j) & 1) != 0 ? 0.5f : 0.0f;
                        const float dx = static_cast<float>(cx + i) + 0.5f + shift * 0.6f + 0.55f * (unit(cx + i, cy + j, 1) - 0.5f) - px, dy = static_cast<float>(cy + j) + 0.5f + 0.55f * (unit(cx + i, cy + j, 2) - 0.5f) - py;
                        const float d = std::sqrt(dx * dx + dy * dy);
                        if (d < nearest) {
                            second = nearest;
                            nearest = d;
                            ox = cx + i;
                            oy = cy + j;
                        } else if (d < second) {
                            second = d;
                        }
                    }
                }
                const std::size_t k = row * static_cast<std::size_t>(size) + static_cast<std::size_t>(x);
                const float edge = smooth(0.0f, 0.3f, second - nearest), dome = 1 - nearest * nearest * 0.7f;
                const float folds = std::fabs(nvmen::render::periodicFbm(u * 5 + 0.4f, v * 9, 5, 9, 4, recipe.seed + 11));
                const float crease = 1 - smooth(0.0f, 0.09f, folds);
                height.values[k] = recipe.relief * (edge * (0.55f + 0.45f * dome) * (0.8f + 0.4f * unit(ox, oy, 7)) - 1.1f * crease + 0.12f * nvmen::render::periodicFbm(u * 90, v * 90, 90, 90, 2, recipe.seed + 17));
                tone[k] = 0.82f + 0.36f * unit(ox, oy, 9) + 0.18f * nvmen::render::periodicFbm(u * 12, v * 12, 12, 12, 4, recipe.seed + 19);
                groove[k] = edge * (1 - 0.7f * crease);
            }
        }
    });
    return maps(height, tone, groove, recipe.gloss, recipe.metres);
}

}
