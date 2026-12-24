#include "collision.hpp"
#include "particles.hpp"

#include <algorithm>
#include <cmath>

namespace numen::effects {

namespace {

struct Dual {
    double x = 0, y = 0, z = 0;
};

Dual operator+(Dual a, Dual b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Dual operator-(Dual a, Dual b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Dual operator*(Dual a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double norm(Dual a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
Dual wide(Vec3 v) { return {v.x, v.y, v.z}; }
Vec3 narrow(Dual v) { return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)}; }

double massWithin(const Body &b, double r) {
    double a = b.core, h = b.haloRadius;
    double qa = r * r + a * a, qh = r * r + h * h;
    double bulge = b.mass * r * r * r / (qa * std::sqrt(qa));
    double halo = b.haloMass * r * r * r / (qh * std::sqrt(qh));
    return bulge + halo;
}

Dual pullOn(const Body &b, Dual centre, Dual point, double gravity, double softening) {
    Dual d = point - centre;
    double r = norm(d);
    double soft = std::sqrt(r * r + softening * softening);
    return d * (-gravity * massWithin(b, r) / (soft * soft * std::max(r, 1e-6)));
}

double smooth(double a, double b, double x) {
    double t = std::clamp((x - a) / (b - a), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}

}

float enclosedMass(const Body &body, float radius) { return static_cast<float>(massWithin(body, radius)); }

Vec3 pull(const Body &body, Vec3 centre, Vec3 point, float gravity, float softening) {
    return narrow(pullOn(body, wide(centre), wide(point), gravity, softening));
}

Cores Orbit::at(float time) const {
    if (samples.empty()) return {};
    float x = std::max(time, 0.0f) / step;
    auto i = static_cast<std::size_t>(x);
    if (i + 1 >= samples.size()) return samples.back();
    float f = x - static_cast<float>(i);
    const Cores &a = samples[i], &b = samples[i + 1];
    return {a.first + (b.first - a.first) * f, a.second + (b.second - a.second) * f, a.firstVelocity + (b.firstVelocity - a.firstVelocity) * f,
            a.secondVelocity + (b.secondVelocity - a.secondVelocity) * f};
}

Orbit trace(const Encounter &e) {
    Orbit orbit;
    orbit.step = e.step;
    auto count = static_cast<std::size_t>(std::ceil(e.duration / e.step)) + 2;
    orbit.samples.reserve(count);
    Dual p1 = wide(e.first.position), p2 = wide(e.second.position);
    Dual v1 = wide(e.first.velocity), v2 = wide(e.second.velocity);
    double m1 = massWithin(e.first, 1e9), m2 = massWithin(e.second, 1e9);
    int substeps = 8;
    double h = static_cast<double>(e.step) / substeps;
    auto forces = [&](Dual a, Dual b, Dual va, Dual vb, Dual &fa, Dual &fb) {
        fa = pullOn(e.second, b, a, e.gravity, e.softening);
        fb = pullOn(e.first, a, b, e.gravity, e.softening);
        double distance = norm(a - b);
        double reach = (e.first.haloRadius + e.second.haloRadius) * 0.9;
        double overlap = 1 - smooth(reach * 0.15, reach, distance);
        Dual relative = va - vb;
        double total = m1 + m2;
        Dual drag = relative * (e.friction * overlap);
        fa = fa - drag * (m2 / total);
        fb = fb + drag * (m1 / total);
    };
    for (std::size_t k = 0; k < count; ++k) {
        orbit.samples.push_back({narrow(p1), narrow(p2), narrow(v1), narrow(v2)});
        for (int s = 0; s < substeps; ++s) {
            Dual a1, a2;
            forces(p1, p2, v1, v2, a1, a2);
            v1 = v1 + a1 * (h * 0.5);
            v2 = v2 + a2 * (h * 0.5);
            p1 = p1 + v1 * h;
            p2 = p2 + v2 * h;
            forces(p1, p2, v1, v2, a1, a2);
            v1 = v1 + a1 * (h * 0.5);
            v2 = v2 + a2 * (h * 0.5);
        }
    }
    return orbit;
}

Vec3 acceleration(const Encounter &e, const Cores &c, Vec3 point) {
    return pull(e.first, c.first, point, e.gravity, e.softening) + pull(e.second, c.second, point, e.gravity, e.softening);
}

StarState initial(const Encounter &e, std::uint32_t id) {
    std::uint32_t seed = e.seed & 0xFFFFFFu;
    StarState s;
    s.galaxy = random(seed, id, 0, 80) < 0.5f ? 0 : 1;
    s.gas = random(seed, id, 0, 81) < e.gasShare;
    const Body &b = s.galaxy == 0 ? e.first : e.second;
    Vec3 spin = normalize(b.spin);
    Vec3 helper = std::fabs(spin.y) < 0.95f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    Vec3 u = normalize(cross(helper, spin));
    Vec3 w = cross(spin, u);
    float u1 = random(seed, id, 0, 82), u2 = random(seed, id, 0, 83);
    float r = std::min(-b.diskScale * std::log(std::max(u1 * u2, 1e-6f)), b.diskRadius);
    r = std::max(r, b.core * 0.6f);
    float phi = 2 * kPi * random(seed, id, 0, 84);
    float z = (random(seed, id, 0, 85) + random(seed, id, 0, 86) - 1) * b.thickness * (s.gas ? 0.4f : 1.0f);
    Vec3 radial = u * std::cos(phi) + w * std::sin(phi);
    s.position = b.position + radial * r + spin * z;
    float speed = std::sqrt(e.gravity * enclosedMass(b, r) * r / (r * r + e.softening * e.softening));
    s.velocity = b.velocity + normalize(cross(spin, radial)) * speed;
    return s;
}

void advance(const Encounter &e, const Orbit &orbit, StarState &star, float from, int steps) {
    float h = orbit.step;
    float t = from;
    for (int i = 0; i < steps; ++i) {
        Vec3 a = acceleration(e, orbit.at(t), star.position);
        star.velocity = star.velocity + a * (h * 0.5f);
        star.position = star.position + star.velocity * h;
        t += h;
        a = acceleration(e, orbit.at(t), star.position);
        star.velocity = star.velocity + a * (h * 0.5f);
    }
}

float separation(const Orbit &orbit, float time) {
    Cores c = orbit.at(time);
    return length(c.first - c.second);
}

float burst(const Encounter &e, const Cores &c, const StarState &star) {
    if (!star.gas) return 0;
    const Body &other = star.galaxy == 0 ? e.second : e.first;
    Vec3 centre = star.galaxy == 0 ? c.second : c.first;
    float d = length(star.position - centre) / (other.diskRadius * 0.7f);
    float apart = length(c.first - c.second);
    float near = 1 - static_cast<float>(smooth(8000, 40000, apart));
    return std::exp(-d * d) * near;
}

void pack(const Encounter &e, const Cores &c, float time, float *out) {
    const float values[kEncounterFloats] = {
        c.first.x, c.first.y, c.first.z, e.first.mass,
        c.second.x, c.second.y, c.second.z, e.second.mass,
        c.firstVelocity.x, c.firstVelocity.y, c.firstVelocity.z, e.first.core,
        c.secondVelocity.x, c.secondVelocity.y, c.secondVelocity.z, e.second.core,
        e.first.haloMass, e.first.haloRadius, e.second.haloMass, e.second.haloRadius,
        e.gravity, e.softening, e.step, time,
        e.first.diskRadius, e.second.diskRadius, e.gasShare, static_cast<float>(e.seed & 0xFFFFFFu),
        static_cast<float>(e.stars), e.period, e.friction, 0,
        e.first.position.x, e.first.position.y, e.first.position.z, e.first.diskScale,
        e.first.velocity.x, e.first.velocity.y, e.first.velocity.z, e.first.thickness,
        e.first.spin.x, e.first.spin.y, e.first.spin.z, 0,
        e.second.position.x, e.second.position.y, e.second.position.z, e.second.diskScale,
        e.second.velocity.x, e.second.velocity.y, e.second.velocity.z, e.second.thickness,
        e.second.spin.x, e.second.spin.y, e.second.spin.z, 0,
    };
    std::fill(out, out + kEncounterFloats, 0.0f);
    std::copy(values, values + 56, out);
}

int stepsBetween(const Encounter &e, float from, float to) {
    return static_cast<int>(std::floor(to / e.step + 1e-3f)) - static_cast<int>(std::floor(from / e.step + 1e-3f));
}

int stepsPerBlock(const Encounter &e, float spacing) {
    return std::max(static_cast<int>(std::floor(static_cast<float>(kEncounterSamples - 3) * spacing / e.step)), 1);
}

StepBlock stepBlock(const Encounter &e, const Orbit &orbit, int first, int last, float spacing, float time) {
    StepBlock block;
    block.first = first;
    block.last = std::min(last, first + stepsPerBlock(e, spacing));
    block.rows.assign(static_cast<std::size_t>(kEncounterRows) * 4, 0.0f);
    float *r = block.rows.data();
    auto row = [&](int i, float a, float b, float c, float d) {
        r[i * 4] = a;
        r[i * 4 + 1] = b;
        r[i * 4 + 2] = c;
        r[i * 4 + 3] = d;
    };
    const Body &f = e.first, &s = e.second;
    int j0 = static_cast<int>(std::floor(static_cast<float>(block.first) * e.step / spacing));
    int j1 = static_cast<int>(std::ceil(static_cast<float>(block.last) * e.step / spacing)) + 1;
    int n = std::min(j1 - j0 + 1, kEncounterSamples);
    row(0, f.mass, f.core, f.haloMass, f.haloRadius);
    row(1, s.mass, s.core, s.haloMass, s.haloRadius);
    row(2, e.gravity, e.softening, e.step, e.gasShare);
    row(3, static_cast<float>(e.seed & 0xFFFFFFu), static_cast<float>(block.first), static_cast<float>(block.last), spacing);
    row(4, static_cast<float>(j0), static_cast<float>(n), static_cast<float>(e.stars), 0);
    row(5, f.position.x, f.position.y, f.position.z, f.diskScale);
    row(6, f.velocity.x, f.velocity.y, f.velocity.z, f.thickness);
    row(7, f.spin.x, f.spin.y, f.spin.z, f.diskRadius);
    row(8, s.position.x, s.position.y, s.position.z, s.diskScale);
    row(9, s.velocity.x, s.velocity.y, s.velocity.z, s.thickness);
    row(10, s.spin.x, s.spin.y, s.spin.z, s.diskRadius);
    Cores now = orbit.at(time);
    row(11, now.first.x, now.first.y, now.first.z, 0);
    row(12, now.second.x, now.second.y, now.second.z, 0);
    for (int i = 0; i < n; ++i) {
        Cores c = orbit.at(static_cast<float>(j0 + i) * spacing);
        row(16 + 4 * i, c.first.x, c.first.y, c.first.z, 0);
        row(17 + 4 * i, c.firstVelocity.x, c.firstVelocity.y, c.firstVelocity.z, 0);
        row(18 + 4 * i, c.second.x, c.second.y, c.second.z, 0);
        row(19 + 4 * i, c.secondVelocity.x, c.secondVelocity.y, c.secondVelocity.z, 0);
    }
    return block;
}

Vec3 corePosition(const StepBlock &block, int which, float t) {
    const float *r = block.rows.data();
    float spacing = r[15];
    float x = t / spacing - r[16];
    int n = static_cast<int>(r[17] + 0.5f);
    int i = std::clamp(static_cast<int>(std::floor(x)), 0, std::max(n - 2, 0));
    float u = std::clamp(x - static_cast<float>(i), 0.0f, 1.0f);
    auto at = [&](int k) { return Vec3{r[k * 4], r[k * 4 + 1], r[k * 4 + 2]}; };
    int r0 = 16 + 4 * i + which * 2, r1 = r0 + 4;
    float u2 = u * u, u3 = u2 * u;
    return at(r0) * (2 * u3 - 3 * u2 + 1) + at(r0 + 1) * (spacing * (u3 - 2 * u2 + u)) + at(r1) * (3 * u2 - 2 * u3) + at(r1 + 1) * (spacing * (u3 - u2));
}

}
