#include "merger.hpp"
#include "jobs.hpp"
#include "particles.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace numen::effects {

namespace {

constexpr std::size_t kGrain = 1024;
constexpr float kGrabStiffness = 5;
constexpr float kThrowLimit = 6;
constexpr int kHistoryLimit = 6000;
constexpr float kPushLimit = 30;
constexpr float kFollow = kMergerFollow;

template <typename Body> void chunks(std::size_t count, Body &&body) {
    if (count <= kGrain) {
        body(std::size_t{0}, count);
        return;
    }
    JobSystem::engine().parallelFor(0, count, kGrain, body);
}

struct Basis {
    Vec3 n, u, w;
};

Basis basisOf(const GalaxyModel &g) {
    Basis b;
    b.n = normalize(g.spin);
    Vec3 helper = std::fabs(b.n.y) < 0.95f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    b.u = normalize(cross(helper, b.n));
    b.w = cross(b.n, b.u);
    return b;
}

double enclosed(const GalaxyModel &g, double r) {
    double halo = g.haloMass * r * r / ((r + g.haloRadius) * (r + g.haloRadius));
    double bulge = g.bulgeMass * r * r / ((r + g.bulgeRadius) * (r + g.bulgeRadius));
    double s = g.diskRadius + g.diskHeight;
    double q = r * r + s * s;
    double disk = g.diskMass * r * r * r / (q * std::sqrt(q));
    return halo + bulge + disk;
}

double bulgeDensity(const GalaxyModel &g, double r) {
    double a = g.bulgeRadius;
    return 1.0 / (r * (r + a) * (r + a) * (r + a));
}

float gaussian(std::uint32_t seed, std::uint32_t id, std::uint32_t a, std::uint32_t b) {
    float u = std::max(random(seed, id, 0, a), 1e-7f);
    float v = random(seed, id, 0, b);
    return std::sqrt(-2 * std::log(u)) * std::cos(2 * kPi * v);
}

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

struct Moment {
    std::array<CoreState, 2> cores;
    Vec3 push;
    int pushed = -1;
};

void put(float *rows, int row, float a, float b, float c, float d) {
    rows[row * 4] = a;
    rows[row * 4 + 1] = b;
    rows[row * 4 + 2] = c;
    rows[row * 4 + 3] = d;
}

void put(float *rows, int row, Vec3 v, float d) { put(rows, row, v.x, v.y, v.z, d); }

struct Field {
    std::array<Vec3, 2> u{};
    std::array<Vec3, 2> n{};
    std::array<float, 2> coherence{};
    std::array<std::array<Vec3, kMergerCells>, 2> force{};
    std::array<std::array<float, kMergerCells>, 2> delta{};
};

float ringStep() { return std::log(kMergerOuter / kMergerInner) / static_cast<float>(kMergerRings); }

float ringRadius(const GalaxyModel &g, float ring) { return kMergerInner * g.starScale * std::exp((ring + 0.5f) * ringStep()); }

struct Perturbation {
    Vec3 force;
    float delta = 0;
};

Perturbation perturb(const MergerSetup &setup, const Field &f, int galaxy, Vec3 core, Vec3 x) {
    Perturbation out;
    const GalaxyModel &g = galaxy == 0 ? setup.first : setup.second;
    std::size_t w = galaxy == 0 ? 0 : 1;
    Vec3 n = f.n[w], u = f.u[w];
    if (dot(n, n) < 0.5f) return out;
    Vec3 v = cross(n, u);
    Vec3 r = x - core;
    float z = dot(r, n);
    Vec3 q = r - n * z;
    float radius = length(q);
    float inner = kMergerInner * g.starScale, step = ringStep();
    float a = std::log(std::max(radius, 1e-4f) / inner) / step - 0.5f;
    float fade = 1, inside = 1;
    float last = static_cast<float>(kMergerRings - 1);
    if (a < 0) {
        fade = radius / ringRadius(g, 0);
        a = 0;
    }
    if (a > last) {
        float edge = ringRadius(g, last) / std::max(radius, 1e-4f);
        fade = edge * edge;
        inside = 0;
        a = last;
    }
    int i0 = std::min(static_cast<int>(std::floor(a)), kMergerRings - 2);
    float fr = a - static_cast<float>(i0);
    float phi = std::atan2(dot(q, v), dot(q, u));
    float b = phi / (2 * kPi / kMergerSectors) - 0.5f;
    float jb = std::floor(b);
    float fb = b - jb;
    int j0 = static_cast<int>(jb - kMergerSectors * std::floor(jb / kMergerSectors));
    int j1 = (j0 + 1) % kMergerSectors;
    float lift = z / (0.25f * radius + 0.3f);
    float vertical = 1 / (1 + lift * lift);
    auto cell = [&](int i, int j) { return static_cast<std::size_t>(i * kMergerSectors + j); };
    const auto &F = f.force[w];
    const auto &D = f.delta[w];
    Vec3 low = F[cell(i0, j0)] * (1 - fb) + F[cell(i0, j1)] * fb, high = F[cell(i0 + 1, j0)] * (1 - fb) + F[cell(i0 + 1, j1)] * fb;
    float dl = D[cell(i0, j0)] * (1 - fb) + D[cell(i0, j1)] * fb, dh = D[cell(i0 + 1, j0)] * (1 - fb) + D[cell(i0 + 1, j1)] * fb;
    out.force = (low * (1 - fr) + high * fr) * (fade * vertical);
    out.delta = (dl * (1 - fr) + dh * fr) * (fade * vertical * inside);
    return out;
}

}

MergerSetup meeting() {
    MergerSetup s;
    s.first.spin = normalize(Vec3{0.2f, -1, 0.15f});
    s.first.armPhase = 0.4f;
    s.second.spin = normalize(Vec3{0.5f, -0.6f, 0.6f});
    s.second.haloMass = 8;
    s.second.haloRadius = 11;
    s.second.diskMass = 1.0f;
    s.second.diskRadius = 2.6f;
    s.second.diskHeight = 0.3f;
    s.second.bulgeMass = 0.25f;
    s.second.bulgeRadius = 0.4f;
    s.second.starScale = 2.4f;
    s.second.extent = 12;
    s.second.pitch = 0.3f;
    s.second.armPhase = 2.1f;
    s.second.bulgeShare = 0.12f;
    s.second.gasShare = 0.28f;
    s.second.brightness = 0.95f;
    aim(s, 80, 13, 0.97f);
    return s;
}

float galaxyMass(const GalaxyModel &g) { return g.haloMass + g.diskMass + g.bulgeMass; }

float galaxyPotential(const GalaxyModel &g, float r, float gravity) {
    float s = g.diskRadius + g.diskHeight;
    return -gravity * (g.haloMass / (r + g.haloRadius) + g.bulgeMass / (r + g.bulgeRadius) + g.diskMass / std::sqrt(r * r + s * s));
}

void aim(MergerSetup &setup, float separation, float pericentre, float binding) {
    float ma = galaxyMass(setup.first), mb = galaxyMass(setup.second), total = ma + mb;
    auto depth = [&](float r) { return -2 * (galaxyPotential(setup.first, r, setup.gravity) + galaxyPotential(setup.second, r, setup.gravity)); };
    float speed = std::sqrt(std::max(depth(separation), 0.0f)) * binding;
    float turn = pericentre * std::sqrt(std::max(depth(pericentre), 0.0f)) * binding / separation;
    turn = std::min(turn, speed);
    float closing = -std::sqrt(std::max(speed * speed - turn * turn, 0.0f));
    Vec3 apart{separation, 0, 0};
    Vec3 relative{closing, 0, turn};
    setup.first.position = apart * (-mb / total);
    setup.second.position = apart * (ma / total);
    setup.first.velocity = relative * (-mb / total);
    setup.second.velocity = relative * (ma / total);
}

Vec3 galaxyField(const GalaxyModel &g, Vec3 d, float gravity) {
    float r2 = dot(d, d) + 1e-6f;
    float r = std::sqrt(r2);
    float halo = g.haloMass / (r * (r + g.haloRadius) * (r + g.haloRadius));
    float bulge = g.bulgeMass / (r * (r + g.bulgeRadius) * (r + g.bulgeRadius));
    Vec3 a = d * (-gravity * (halo + bulge));
    Vec3 n = normalize(g.spin);
    float z = dot(d, n);
    Vec3 plane = d - n * z;
    float zeta = std::sqrt(z * z + g.diskHeight * g.diskHeight);
    float s = g.diskRadius + zeta;
    float q = dot(plane, plane) + s * s;
    float k = gravity * g.diskMass / (q * std::sqrt(q));
    return a - (plane + n * (z * s / zeta)) * k;
}

float circularSpeed(const GalaxyModel &g, float radius, float gravity) {
    Basis b = basisOf(g);
    Vec3 a = galaxyField(g, b.u * radius, gravity);
    return std::sqrt(std::max(-dot(a, b.u) * radius, 0.0f));
}

float bulgeDispersion(const GalaxyModel &g, float radius, float gravity) {
    double r0 = std::max(static_cast<double>(radius), 1e-4);
    double top = std::log(400.0 * std::max(g.haloRadius, g.bulgeRadius * 10));
    double bottom = std::log(r0);
    if (top <= bottom) return 0;
    const int n = 400;
    double h = (top - bottom) / n, sum = 0;
    for (int i = 0; i <= n; ++i) {
        double s = std::exp(bottom + h * i);
        double value = bulgeDensity(g, s) * gravity * enclosed(g, s) / (s * s) * s;
        sum += value * ((i == 0 || i == n) ? 0.5 : 1.0);
    }
    return static_cast<float>(std::sqrt(std::max(sum * h / bulgeDensity(g, r0), 0.0)));
}

Populations populations(const MergerSetup &setup, int galaxy) {
    int firstCount = static_cast<int>(std::lround(static_cast<double>(setup.stars) * std::clamp(setup.first.share, 0.0f, 1.0f)));
    const GalaxyModel &g = galaxy == 0 ? setup.first : setup.second;
    int count = galaxy == 0 ? firstCount : setup.stars - firstCount;
    Populations p;
    p.first = galaxy == 0 ? 0 : firstCount;
    int bulge = static_cast<int>(std::lround(count * g.bulgeShare));
    int gas = static_cast<int>(std::lround(count * g.gasShare));
    int dust = static_cast<int>(std::lround(count * g.dustShare));
    int disk = std::max(count - bulge - gas - dust, 0);
    p.bulge = p.first + bulge;
    p.disk = p.bulge + disk;
    p.gas = p.disk + gas;
    p.dust = p.first + count;
    return p;
}

int galaxyOf(const MergerSetup &setup, int id) { return id < populations(setup, 0).dust ? 0 : 1; }

int populationOf(const MergerSetup &setup, int id) {
    Populations p = populations(setup, galaxyOf(setup, id));
    if (id < p.bulge) return 0;
    if (id < p.disk) return 1;
    if (id < p.gas) return 2;
    return 3;
}

MergerStar seedStar(const MergerSetup &setup, int id, const CoreState &first, const CoreState &second) {
    MergerStar star;
    star.galaxy = galaxyOf(setup, id);
    star.population = populationOf(setup, id);
    const GalaxyModel &g = star.galaxy == 0 ? setup.first : setup.second;
    const CoreState &core = star.galaxy == 0 ? first : second;
    Basis b = basisOf(g);
    std::uint32_t seed = setup.seed & 0xFFFFFFu, slot = static_cast<std::uint32_t>(id);
    auto r = [&](std::uint32_t channel) { return random(seed, slot, 0, channel); };
    float gravity = setup.gravity;
    if (star.population == 0) {
        float s = std::sqrt(r(1) * 0.985f + 0.00001f);
        float radius = std::clamp(g.bulgeRadius * s / (1 - s), g.bulgeRadius * 0.01f, g.bulgeRadius * 8);
        float c = 2 * r(2) - 1, sine = std::sqrt(std::max(1 - c * c, 0.0f)), phi = 2 * kPi * r(3);
        Vec3 offset = (b.u * (sine * std::cos(phi)) + b.w * (sine * std::sin(phi)) + b.n * (c * 0.75f)) * radius;
        float sigma = bulgeDispersion(g, radius, gravity) * 0.92f;
        Vec3 around = cross(b.n, offset);
        float spinning = length(around) > 1e-6f ? 0.3f * circularSpeed(g, radius, gravity) : 0.0f;
        Vec3 turn = length(around) > 1e-6f ? normalize(around) : Vec3{};
        star.position = core.position + offset;
        star.velocity = core.velocity + turn * spinning +
                        (b.u * gaussian(seed, slot, 4, 5) + b.w * gaussian(seed, slot, 6, 7) + b.n * gaussian(seed, slot, 8, 9)) * sigma;
        return star;
    }
    bool young = star.population >= 2;
    float scale = young ? g.starScale * g.gasScale : g.starScale;
    float radius = -scale * std::log(std::max(r(1) * r(2), 1e-7f));
    if (young) radius = std::sqrt(radius * radius + g.hole * g.hole);
    radius = std::clamp(radius, 0.15f, g.extent);
    float phi = 2 * kPi * r(3);
    float thick = young ? g.youngThickness * (star.population == 3 ? 0.7f : 1.0f) : g.thickness;
    float z = thick * std::atanh(std::clamp(2 * r(4) - 1, -0.995f, 0.995f));
    Vec3 radial = b.u * std::cos(phi) + b.w * std::sin(phi);
    Vec3 along = cross(b.n, radial);
    float speed = circularSpeed(g, radius, gravity);
    float sigma = (young ? g.youngDispersion : g.dispersion) * speed;
    star.position = core.position + radial * radius + b.n * z;
    star.velocity = core.velocity + along * speed + radial * (sigma * gaussian(seed, slot, 5, 6)) + along * (sigma * 0.7f * gaussian(seed, slot, 7, 8)) +
                    b.n * (sigma * 0.6f * gaussian(seed, slot, 9, 10));
    return star;
}

void packGalaxy(const MergerSetup &setup, int galaxy, float *rows) {
    const GalaxyModel &g = galaxy == 0 ? setup.first : setup.second;
    Basis b = basisOf(g);
    Populations p = populations(setup, galaxy);
    float corotation = std::max(g.corotation * g.starScale, 0.1f);
    float pattern = circularSpeed(g, corotation, setup.gravity) / corotation;
    put(rows, 0, g.haloMass, g.haloRadius, g.diskMass, g.diskRadius);
    put(rows, 1, g.diskHeight, g.bulgeMass, g.bulgeRadius, g.starScale);
    put(rows, 2, b.n, g.extent);
    put(rows, 3, b.u, 1 / std::tan(std::clamp(g.pitch, 0.05f, 1.4f)));
    put(rows, 4, b.w, g.armPhase);
    put(rows, 5, pattern, g.arms, g.armStrength, g.gasScale);
    put(rows, 6, g.thickness, g.youngThickness, g.dispersion, g.youngDispersion);
    put(rows, 7, static_cast<float>(p.first), static_cast<float>(p.bulge), static_cast<float>(p.disk), static_cast<float>(p.gas));
    put(rows, 8, static_cast<float>(p.dust), g.hole, g.brightness, 0);
    put(rows, 12, g.dustDepth, g.dustScale * g.starScale, g.dustHeight, 0);
    for (int i = 0; i < kMergerDispersions; ++i) {
        float radius = g.bulgeRadius * std::exp2(0.5f * static_cast<float>(i) - 2);
        rows[9 * 4 + i] = bulgeDispersion(g, radius, setup.gravity);
    }
}

float dustDepth(const MergerSetup &setup, int galaxy, Vec3 core, const DiscState &disc, float time, Vec3 star, Vec3 eye) {
    const GalaxyModel &g = galaxy == 0 ? setup.first : setup.second;
    if (g.dustDepth <= 0 || disc.coherence <= 0) return 0;
    Basis b = basisOf(g);
    Vec3 n = disc.normal;
    float h = std::max(g.dustHeight, 1e-3f);
    float zs = dot(star - core, n), ze = dot(eye - core, n);
    float column = std::fabs(std::tanh(ze / h) - std::tanh(zs / h)) * 0.5f;
    if (column < 1e-5f) return 0;
    Vec3 path = eye - star;
    float span = length(path);
    if (span < 1e-5f) return 0;
    float slant = std::max(std::fabs(dot(path, n)) / span, 0.08f);
    Vec3 at = star;
    if (zs * ze < 0) at = star + path * (zs / (zs - ze));
    Vec3 q = at - core;
    q = q - n * dot(q, n);
    float radius = std::max(length(q), 1e-4f);
    float rd = g.starScale;
    float corotation = std::max(g.corotation * g.starScale, 0.1f);
    float pattern = circularSpeed(g, corotation, setup.gravity) / corotation;
    float phi = std::atan2(dot(q, b.w), dot(q, b.u));
    float spiral = g.arms * (phi - g.armPhase + std::log(radius / rd) / std::tan(std::clamp(g.pitch, 0.05f, 1.4f)) - pattern * time);
    float psi = spiral - 2 * kPi * std::floor((spiral + kPi) / (2 * kPi));
    float zone = smooth(0.45f * rd, 1.1f * rd, radius) * (1 - smooth(3.6f * rd, 5.2f * rd, radius));
    float lane = (psi + 0.32f) / 0.26f;
    float inner = radius / (0.7f * rd);
    float surface = g.dustDepth * disc.coherence * std::exp(-radius / (g.dustScale * rd)) * (1 - 0.75f * std::exp(-inner * inner)) *
                    (0.3f + 1.6f * g.armStrength * zone * std::exp(-lane * lane));
    return surface * column / slant;
}

Vec3 projected(const Mat4 &viewProjection, Vec3 p) {
    Vec4 clip = viewProjection * Vec4{p.x, p.y, p.z, 1};
    if (clip.w <= 1e-4f) return {0, 0, clip.w};
    return {clip.x / clip.w, clip.y / clip.w, clip.w};
}

struct Merger::State {
    MergerSetup setup;
    std::array<CoreState, 2> cores;
    int steps = 0;
    int epoch = 0;
    int grabbed = -1;
    Vec3 target;
    float closest = 0;
    std::vector<Moment> history;
    std::vector<int> ids;
    std::vector<MergerStar> stars;
    std::vector<Vec3> pulls;
    std::array<float, 2> weights{};
    std::map<int, Field> fields;
    std::array<float, 2 * kMergerGalaxyRows * 4> galaxies{};
};

namespace {

Vec3 pullOn(const MergerSetup &s, const Moment &m, const Field &f, Vec3 point, int galaxy) {
    Vec3 a = galaxyField(s.first, point - m.cores[0].position, s.gravity) + galaxyField(s.second, point - m.cores[1].position, s.gravity);
    a = a + perturb(s, f, 0, m.cores[0].position, point).force + perturb(s, f, 1, m.cores[1].position, point).force;
    return m.pushed == galaxy ? a + m.push * kFollow : a;
}

Field survey(const MergerSetup &setup, const std::vector<MergerStar> &stars, const std::array<float, 2> &weights,
             const std::array<CoreState, 2> &cores) {
    Field f;
    for (int w = 0; w < 2; ++w) {
        std::size_t k = static_cast<std::size_t>(w);
        const GalaxyModel &g = w == 0 ? setup.first : setup.second;
        Basis b = basisOf(g);
        Vec3 c = cores[k].position, cv = cores[k].velocity;
        Vec3 total{};
        float sum = 0;
        for (const MergerStar &star : stars) {
            if (star.galaxy != w || star.population == 0) continue;
            Vec3 r = star.position - c;
            if (dot(r, r) > g.extent * g.extent) continue;
            Vec3 l = cross(r, star.velocity - cv);
            total = total + l;
            sum += length(l);
        }
        Vec3 n = length(total) > 1e-6f ? normalize(total) : b.n;
        f.coherence[k] = sum > 0 ? std::clamp(length(total) / sum, 0.0f, 1.0f) : 1.0f;
        Vec3 u = b.u - n * dot(b.u, n);
        u = length(u) > 1e-4f ? normalize(u) : normalize(b.w - n * dot(b.w, n));
        Vec3 v = cross(n, u);
        f.n[k] = n;
        f.u[k] = u;
        std::array<float, kMergerCells> mass{};
        std::array<Vec3, kMergerCells> centre{};
        float inner = kMergerInner * g.starScale, outer = kMergerOuter * g.starScale, step = ringStep();
        float height = std::max(3 * g.thickness, 0.5f);
        float weight = weights[k];
        for (const MergerStar &star : stars) {
            if (star.galaxy != w || star.population == 0) continue;
            Vec3 r = star.position - c;
            float z = dot(r, n);
            if (std::fabs(z) > height) continue;
            Vec3 q = r - n * z;
            float radius = length(q);
            if (radius < inner || radius >= outer) continue;
            int ring = std::clamp(static_cast<int>(std::log(radius / inner) / step), 0, kMergerRings - 1);
            float phi = std::atan2(dot(q, v), dot(q, u));
            if (phi < 0) phi += 2 * kPi;
            int sector = std::clamp(static_cast<int>(phi / (2 * kPi / kMergerSectors)), 0, kMergerSectors - 1);
            std::size_t at = static_cast<std::size_t>(ring * kMergerSectors + sector);
            mass[at] += weight;
            centre[at] = centre[at] + r * weight;
        }
        std::array<float, kMergerCells> excess{};
        std::array<Vec3, kMergerCells> place{};
        for (int i = 0; i < kMergerRings; ++i) {
            float mean = 0;
            for (int j = 0; j < kMergerSectors; ++j) mean += mass[static_cast<std::size_t>(i * kMergerSectors + j)];
            mean /= kMergerSectors;
            float radius = ringRadius(g, static_cast<float>(i));
            for (int j = 0; j < kMergerSectors; ++j) {
                std::size_t at = static_cast<std::size_t>(i * kMergerSectors + j);
                float phi = (static_cast<float>(j) + 0.5f) * 2 * kPi / kMergerSectors;
                Vec3 ideal = (u * std::cos(phi) + v * std::sin(phi)) * radius;
                float d = mass[at] - mean;
                float noise = mean * weight;
                d *= std::max(0.0f, 1 - noise / (d * d + 1e-12f));
                excess[at] = d;
                place[at] = mass[at] > 0 ? centre[at] / mass[at] : ideal;
                f.delta[k][at] = mean > 0 ? d / mean : 0;
            }
        }
        float scale = setup.gravity * setup.selfGravity * smooth(0.3f, 0.7f, f.coherence[k]);
        for (int i = 0; i < kMergerRings; ++i) {
            float ri = ringRadius(g, static_cast<float>(i));
            for (int j = 0; j < kMergerSectors; ++j) {
                float phi = (static_cast<float>(j) + 0.5f) * 2 * kPi / kMergerSectors;
                Vec3 point = (u * std::cos(phi) + v * std::sin(phi)) * ri;
                Vec3 pull{};
                if (scale > 0) {
                    for (int a = 0; a < kMergerRings; ++a) {
                        float ra = ringRadius(g, static_cast<float>(a));
                        float soft = 0.045f * (ri * ri + ra * ra);
                        for (int bsec = 0; bsec < kMergerSectors; ++bsec) {
                            std::size_t at = static_cast<std::size_t>(a * kMergerSectors + bsec);
                            if (excess[at] == 0) continue;
                            Vec3 d = place[at] - point;
                            float q = dot(d, d) + soft;
                            pull = pull + d * (excess[at] / (q * std::sqrt(q)));
                        }
                    }
                }
                f.force[k][static_cast<std::size_t>(i * kMergerSectors + j)] = pull * scale;
            }
        }
    }
    return f;
}

Vec3 spring(const CoreState &c, Vec3 target) {
    Vec3 a = (target - c.position) * (kGrabStiffness * kGrabStiffness) - c.velocity * (2 * kGrabStiffness);
    float size = length(a);
    return size > kPushLimit ? a * (kPushLimit / size) : a;
}

void accelerate(const MergerSetup &s, const std::array<CoreState, 2> &at, int grabbed, Vec3 target, Vec3 &first, Vec3 &second) {
    Vec3 apart = at[0].position - at[1].position;
    first = galaxyField(s.second, apart, s.gravity);
    second = galaxyField(s.first, -apart, s.gravity);
    float ma = galaxyMass(s.first), mb = galaxyMass(s.second), total = ma + mb;
    float reach = (s.first.haloRadius + s.second.haloRadius) * 0.4f;
    float r2 = dot(apart, apart) / (reach * reach);
    float overlap = 1 / ((1 + r2) * std::sqrt(1 + r2));
    Vec3 drag = (at[0].velocity - at[1].velocity) * (s.friction * overlap);
    first = first - drag * (mb / total);
    second = second + drag * (ma / total);
    if (grabbed == 0) first = first + spring(at[0], target);
    if (grabbed == 1) second = second + spring(at[1], target);
}

Moment evolve(const MergerSetup &s, std::array<CoreState, 2> at, int grabbed, Vec3 target) {
    int sub = std::max(s.substeps, 1);
    float h = s.step / static_cast<float>(sub);
    for (int k = 0; k < sub; ++k) {
        Vec3 a, b;
        accelerate(s, at, grabbed, target, a, b);
        at[0].velocity = at[0].velocity + a * (h * 0.5f);
        at[1].velocity = at[1].velocity + b * (h * 0.5f);
        at[0].position = at[0].position + at[0].velocity * h;
        at[1].position = at[1].position + at[1].velocity * h;
        accelerate(s, at, grabbed, target, a, b);
        at[0].velocity = at[0].velocity + a * (h * 0.5f);
        at[1].velocity = at[1].velocity + b * (h * 0.5f);
    }
    Moment m;
    m.cores = at;
    if (grabbed == 0 || grabbed == 1) {
        m.pushed = grabbed;
        m.push = spring(at[static_cast<std::size_t>(grabbed)], target);
    }
    return m;
}

}

Merger::Merger() : Merger(meeting(), 0) {}

Merger::Merger(const MergerSetup &setup, int sampled) : state_(std::make_shared<State>()) {
    State &s = *state_;
    s.setup = setup;
    s.setup.stars = std::max(setup.stars, 2);
    int count = std::clamp(sampled, 0, s.setup.stars);
    s.ids.resize(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
        s.ids[static_cast<std::size_t>(i)] = static_cast<int>((static_cast<long long>(i) * s.setup.stars + s.setup.stars / (2 * count)) / count);
    packGalaxy(s.setup, 0, s.galaxies.data());
    packGalaxy(s.setup, 1, s.galaxies.data() + kMergerGalaxyRows * 4);
    reset();
}

MergerSetup Merger::setup() const { return state_->setup; }

void Merger::reset() {
    State &s = *state_;
    s.cores[0] = {s.setup.first.position, s.setup.first.velocity};
    s.cores[1] = {s.setup.second.position, s.setup.second.velocity};
    s.steps = 0;
    s.epoch += 1;
    s.grabbed = -1;
    s.closest = length(s.cores[0].position - s.cores[1].position);
    Moment now;
    now.cores = s.cores;
    s.history.assign(1, now);
    s.stars.resize(s.ids.size());
    s.pulls.resize(s.ids.size());
    chunks(s.ids.size(), [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) s.stars[i] = seedStar(s.setup, s.ids[i], now.cores[0], now.cores[1]);
    });
    std::array<int, 2> discs{};
    for (const MergerStar &star : s.stars)
        if (star.population != 0) ++discs[static_cast<std::size_t>(star.galaxy)];
    s.weights[0] = discs[0] > 0 ? s.setup.first.diskMass / static_cast<float>(discs[0]) : 0;
    s.weights[1] = discs[1] > 0 ? s.setup.second.diskMass / static_cast<float>(discs[1]) : 0;
    s.fields.clear();
    const Field &f = s.fields[0] = survey(s.setup, s.stars, s.weights, now.cores);
    chunks(s.ids.size(), [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) s.pulls[i] = pullOn(s.setup, now, f, s.stars[i].position, s.stars[i].galaxy);
    });
}

float Merger::time() const { return static_cast<float>(state_->steps) * state_->setup.step; }
int Merger::steps() const { return state_->steps; }
int Merger::epoch() const { return state_->epoch; }
int Merger::stars() const { return state_->setup.stars; }
std::size_t Merger::sampled() const { return state_->stars.size(); }
MergerStar Merger::sample(std::size_t i) const { return state_->stars[i]; }
int Merger::sampleId(std::size_t i) const { return state_->ids[i]; }
Vec3 Merger::core(int which) const { return state_->cores[which == 0 ? 0 : 1].position; }
Vec3 Merger::coreVelocity(int which) const { return state_->cores[which == 0 ? 0 : 1].velocity; }
float Merger::separation() const { return length(state_->cores[0].position - state_->cores[1].position); }
float Merger::closest() const { return state_->closest; }
int Merger::grabbed() const { return state_->grabbed; }
Vec3 Merger::grabTarget() const { return state_->target; }

void Merger::grab(int which, Vec3 target) {
    State &s = *state_;
    if (which != 0 && which != 1) return;
    s.grabbed = which;
    s.target = target;
}

void Merger::release() {
    State &s = *state_;
    if (s.grabbed < 0) return;
    CoreState &c = s.cores[static_cast<std::size_t>(s.grabbed)];
    float speed = length(c.velocity);
    if (speed > kThrowLimit) c.velocity = c.velocity * (kThrowLimit / speed);
    s.grabbed = -1;
}

void Merger::advanceTo(float t) {
    State &s = *state_;
    float h = s.setup.step;
    if (h <= 0) return;
    int target = static_cast<int>(std::floor(std::max(t, 0.0f) / h + 1e-4f));
    if (target <= s.steps) return;
    std::vector<Moment> added;
    added.reserve(static_cast<std::size_t>(target - s.steps) + 1);
    added.push_back(s.history.back());
    std::array<CoreState, 2> at = s.cores;
    for (int k = s.steps; k < target; ++k) {
        Moment m = evolve(s.setup, at, s.grabbed, s.target);
        at = m.cores;
        added.push_back(m);
        s.closest = std::min(s.closest, length(at[0].position - at[1].position));
    }
    for (std::size_t k = 1; k < added.size(); ++k) {
        int instant = s.steps + static_cast<int>(k);
        chunks(s.stars.size(), [&](std::size_t begin, std::size_t end) {
            for (std::size_t i = begin; i < end; ++i) {
                MergerStar &star = s.stars[i];
                star.velocity = star.velocity + s.pulls[i] * (h * 0.5f);
                star.position = star.position + star.velocity * h;
            }
        });
        int segment = instant / kMergerSegment;
        if (instant % kMergerSegment == 0 || s.fields.find(segment) == s.fields.end())
            s.fields[segment] = survey(s.setup, s.stars, s.weights, added[k].cores);
        const Field &f = s.fields[segment];
        chunks(s.stars.size(), [&](std::size_t begin, std::size_t end) {
            for (std::size_t i = begin; i < end; ++i) {
                MergerStar &star = s.stars[i];
                s.pulls[i] = pullOn(s.setup, added[k], f, star.position, star.galaxy);
                star.velocity = star.velocity + s.pulls[i] * (h * 0.5f);
            }
        });
    }
    s.cores = at;
    s.steps = target;
    s.history.insert(s.history.end(), added.begin() + 1, added.end());
    if (static_cast<int>(s.history.size()) > kHistoryLimit + 1) {
        Moment now;
        now.cores = s.cores;
        s.history.assign(1, now);
        s.epoch += 1;
        s.fields.erase(s.fields.begin(), s.fields.lower_bound(s.steps / kMergerSegment));
    }
}

float Merger::arms(int which) const {
    const State &s = *state_;
    if (s.fields.empty()) return 0;
    const Field &f = s.fields.rbegin()->second;
    std::size_t w = which == 0 ? 0 : 1;
    float total = 0;
    int rings = 0;
    for (int i = 2; i < kMergerRings - 2; ++i) {
        float re = 0, im = 0;
        for (int j = 0; j < kMergerSectors; ++j) {
            float phi = (static_cast<float>(j) + 0.5f) * 2 * kPi / kMergerSectors;
            float d = f.delta[w][static_cast<std::size_t>(i * kMergerSectors + j)];
            re += d * std::cos(2 * phi);
            im += d * std::sin(2 * phi);
        }
        total += std::sqrt(re * re + im * im) / kMergerSectors;
        ++rings;
    }
    return rings > 0 ? total / static_cast<float>(rings) : 0;
}

float Merger::stress() const {
    const State &s = *state_;
    float most = 0;
    Vec3 apart = s.cores[0].position - s.cores[1].position;
    float distance = length(apart);
    if (distance < 1e-4f) return 0;
    Vec3 dir = apart / distance;
    for (int i = 0; i < 2; ++i) {
        const GalaxyModel &own = i == 0 ? s.setup.first : s.setup.second;
        const GalaxyModel &other = i == 0 ? s.setup.second : s.setup.first;
        Vec3 d = i == 0 ? apart : -apart;
        Vec3 e = i == 0 ? dir : -dir;
        float reach = 2 * own.starScale;
        Vec3 near = galaxyField(other, d - e * reach, s.setup.gravity), far = galaxyField(other, d + e * reach, s.setup.gravity);
        float tidal = length(near - far) * 0.5f;
        float speed = circularSpeed(own, reach, s.setup.gravity);
        float binding = std::max(speed * speed / reach, 1e-6f);
        most = std::max(most, tidal / binding * smooth(0, 2 * reach, distance));
    }
    return most;
}

std::size_t Merger::loose(float reach) const {
    const State &s = *state_;
    if (s.stars.empty()) return 0;
    std::size_t count = 0;
    for (const MergerStar &star : s.stars) {
        float a = length(star.position - s.cores[0].position) / s.setup.first.extent;
        float b = length(star.position - s.cores[1].position) / s.setup.second.extent;
        if (std::min(a, b) > reach) ++count;
    }
    return static_cast<std::size_t>(std::llround(static_cast<double>(count) * s.setup.stars / static_cast<double>(s.stars.size())));
}

float Merger::bound(int which, float reach) const {
    const State &s = *state_;
    const GalaxyModel &g = which == 0 ? s.setup.first : s.setup.second;
    Vec3 centre = s.cores[which == 0 ? 0 : 1].position;
    std::size_t own = 0, near = 0;
    for (const MergerStar &star : s.stars) {
        if (star.galaxy != which) continue;
        ++own;
        if (length(star.position - centre) <= reach * g.extent) ++near;
    }
    return own == 0 ? 0.0f : static_cast<float>(near) / static_cast<float>(own);
}

DiscState Merger::disc(int which) const {
    const State &s = *state_;
    int w = which == 0 ? 0 : 1;
    const GalaxyModel &g = w == 0 ? s.setup.first : s.setup.second;
    DiscState d;
    d.normal = normalize(g.spin);
    Vec3 total{};
    float sum = 0;
    for (const MergerStar &star : s.stars) {
        if (star.galaxy != w || star.population == 0) continue;
        Vec3 r = star.position - s.cores[static_cast<std::size_t>(w)].position;
        if (dot(r, r) > g.extent * g.extent) continue;
        Vec3 l = cross(r, star.velocity - s.cores[static_cast<std::size_t>(w)].velocity);
        total = total + l;
        sum += length(l);
    }
    if (sum <= 0) return d;
    float size = length(total);
    if (size > 1e-6f) d.normal = total / size;
    d.coherence = std::clamp(size / sum, 0.0f, 1.0f);
    return d;
}

float Merger::opticalDepth(Vec3 star, Vec3 eye) const {
    float t = time();
    return dustDepth(state_->setup, 0, core(0), disc(0), t, star, eye) + dustDepth(state_->setup, 1, core(1), disc(1), t, star, eye);
}

int Merger::pending() const { return static_cast<int>(state_->history.size()) - 1; }

int Merger::nextBlock(float *rows) {
    State &s = *state_;
    int n = std::clamp(pending(), 0, kMergerBlockSteps);
    int startStep = s.steps - pending();
    int segment = startStep / kMergerSegment;
    std::fill(rows, rows + kMergerRows * 4, 0.0f);
    const std::array<CoreState, 2> &end = s.history[static_cast<std::size_t>(n)].cores;
    float start = static_cast<float>(s.steps - pending()) * s.setup.step;
    put(rows, 0, s.setup.gravity, s.setup.step, static_cast<float>(s.setup.seed & 0xFFFFFFu), static_cast<float>(s.epoch));
    put(rows, 1, static_cast<float>(n), start, static_cast<float>(s.setup.stars), static_cast<float>(kMergerFloatsPerStar));
    put(rows, 2, end[0].position, 0);
    put(rows, 3, end[0].velocity, 0);
    put(rows, 4, end[1].position, 0);
    put(rows, 5, end[1].velocity, 0);
    const std::array<CoreState, 2> &begin = s.history.front().cores;
    put(rows, 6, start + static_cast<float>(n) * s.setup.step, begin[0].velocity.x, begin[0].velocity.y, begin[0].velocity.z);
    put(rows, 7, begin[1].velocity, static_cast<float>(startStep - segment * kMergerSegment));
    std::copy(s.galaxies.begin(), s.galaxies.end(), rows + kMergerHeaderRows * 4);
    for (int w = 0; w < 2; ++w) {
        DiscState d = disc(w);
        put(rows, kMergerStepDiscRow + w, d.normal, d.coherence);
    }
    for (int i = 0; i <= n; ++i) {
        const Moment &at = s.history[static_cast<std::size_t>(i)];
        put(rows, kMergerSampleRow + 3 * i, at.cores[0].position, 0);
        put(rows, kMergerSampleRow + 3 * i + 1, at.cores[1].position, 0);
        put(rows, kMergerSampleRow + 3 * i + 2, at.push, static_cast<float>(at.pushed));
    }
    for (int set = 0; set < 2; ++set) {
        auto found = s.fields.find(segment + set);
        if (found == s.fields.end()) found = s.fields.find(segment);
        if (found == s.fields.end()) continue;
        const Field &f = found->second;
        for (int w = 0; w < 2; ++w) {
            std::size_t k = static_cast<std::size_t>(w);
            int plane = kMergerPlaneRow + (set * 2 + w) * 2;
            put(rows, plane, f.u[k], 0);
            put(rows, plane + 1, f.n[k], f.coherence[k]);
            int base = kMergerFieldRow + (set * 2 + w) * kMergerCells;
            for (int c = 0; c < kMergerCells; ++c) put(rows, base + c, f.force[k][static_cast<std::size_t>(c)], f.delta[k][static_cast<std::size_t>(c)]);
        }
    }
    s.history.erase(s.history.begin(), s.history.begin() + n);
    s.fields.erase(s.fields.begin(), s.fields.lower_bound((startStep + n) / kMergerSegment));
    return n;
}

void Merger::drawRows(float *rows) const {
    const State &s = *state_;
    std::fill(rows, rows + kMergerDrawRows * 4, 0.0f);
    put(rows, 0, s.setup.gravity, s.setup.step, static_cast<float>(s.setup.seed & 0xFFFFFFu), static_cast<float>(s.epoch));
    put(rows, 1, 0, time(), static_cast<float>(s.setup.stars), static_cast<float>(kMergerFloatsPerStar));
    put(rows, 2, s.cores[0].position, 0);
    put(rows, 3, s.cores[0].velocity, 0);
    put(rows, 4, s.cores[1].position, 0);
    put(rows, 5, s.cores[1].velocity, 0);
    put(rows, 6, time(), 0, 0, 0);
    std::copy(s.galaxies.begin(), s.galaxies.end(), rows + kMergerHeaderRows * 4);
    for (int w = 0; w < 2; ++w) {
        DiscState d = disc(w);
        put(rows, kMergerDiscRow + w, d.normal, d.coherence);
    }
}

}
