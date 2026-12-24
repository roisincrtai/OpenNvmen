#include "physics/soft.hpp"

#include "physics/collide.hpp"

#include <algorithm>
#include <map>
#include <stdexcept>

namespace numen::physics {

namespace {

Vec3 rotationVector(Quat q) {
    if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w};
    Vec3 v{q.x, q.y, q.z};
    float s = length(v);
    if (s < 1e-9f) return v * 2.0f;
    return v * (2.0f * std::atan2(s, q.w) / s);
}

float signedVolume(Vec3 a, Vec3 b, Vec3 c, Vec3 d) { return dot(cross(b - a, c - a), d - a) / 6.0f; }

std::uint64_t edgeKey(std::uint32_t a, std::uint32_t b) { return (std::uint64_t(std::min(a, b)) << 32) | std::max(a, b); }

}

VolumeSettings VolumeSettings::block(Vec3 centre, Vec3 half, int nx, int ny, int nz) {
    if (nx < 1 || ny < 1 || nz < 1) throw std::invalid_argument("a block needs at least one cell along each axis");
    VolumeSettings s;
    auto index = [&](int i, int j, int k) { return std::uint32_t((k * (ny + 1) + j) * (nx + 1) + i); };
    for (int k = 0; k <= nz; ++k)
        for (int j = 0; j <= ny; ++j)
            for (int i = 0; i <= nx; ++i)
                s.vertices.push_back(centre - half + Vec3{2 * half.x * float(i) / float(nx), 2 * half.y * float(j) / float(ny), 2 * half.z * float(k) / float(nz)});
    const int split[6][4] = {{0, 1, 3, 7}, {0, 1, 5, 7}, {0, 2, 3, 7}, {0, 2, 6, 7}, {0, 4, 5, 7}, {0, 4, 6, 7}};
    for (int k = 0; k < nz; ++k)
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                std::uint32_t corner[8];
                for (int c = 0; c < 8; ++c) corner[c] = index(i + (c & 1), j + ((c >> 1) & 1), k + ((c >> 2) & 1));
                for (const auto &t : split) s.tetrahedra.push_back({corner[t[0]], corner[t[1]], corner[t[2]], corner[t[3]]});
            }
    return s;
}

SoftWorld::SoftWorld(World *rigid, SoftWorldSettings settings) : rigid_(rigid), settings_(settings) {}

SoftWorld::Soft &SoftWorld::data(SoftId id) {
    if (!valid(id)) throw std::invalid_argument("the soft body does not exist");
    return softs_[id.index];
}

const SoftWorld::Soft &SoftWorld::data(SoftId id) const {
    if (!valid(id)) throw std::invalid_argument("the soft body does not exist");
    return softs_[id.index];
}

bool SoftWorld::valid(SoftId id) const { return id.index < softs_.size() && softs_[id.index].alive; }
SoftKind SoftWorld::kind(SoftId id) const { return data(id).kind; }

SoftId SoftWorld::addSoft(Soft soft, std::span<const Vec3> points, std::span<const float> masses) {
    soft.alive = true;
    soft.first = std::uint32_t(x_.size());
    soft.count = std::uint32_t(points.size());
    for (std::size_t i = 0; i < points.size(); ++i) {
        x_.push_back(points[i]);
        p_.push_back(points[i]);
        v_.push_back({});
        float m = std::max(masses[i], 1e-6f);
        mass_.push_back(m);
        w_.push_back(1.0f / m);
        pinned_.push_back(0);
        pinTarget_.push_back(points[i]);
    }
    for (Distance &d : soft.distances) {
        d.a += soft.first;
        d.b += soft.first;
    }
    for (Tetra &t : soft.tetrahedra)
        for (std::uint32_t &v : t.v) v += soft.first;
    softs_.push_back(std::move(soft));
    return {std::uint32_t(softs_.size() - 1)};
}

SoftId SoftWorld::addCloth(const ClothSettings &s) {
    if (s.columns < 2 || s.rows < 2) throw std::invalid_argument("a cloth needs at least two columns and two rows");
    int cols = s.columns, rows = s.rows;
    std::vector<Vec3> points;
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) points.push_back(s.origin + s.across * (float(c) / float(cols - 1)) + s.along * (float(r) / float(rows - 1)));
    float area = length(cross(s.across, s.along));
    std::vector<float> masses(points.size(), s.density * area / float(points.size()));
    Soft soft;
    soft.kind = SoftKind::Cloth;
    soft.radius = 0.5f * s.thickness;
    soft.friction = s.friction;
    soft.damping = s.damping;
    soft.drag = s.drag;
    soft.selfCollision = s.selfCollision;
    soft.columns = cols;
    auto at = [&](int r, int c) { return std::uint32_t(r * cols + c); };
    auto add = [&](std::uint32_t a, std::uint32_t b, float compliance, bool stretch) {
        soft.distances.push_back({a, b, length(points[b] - points[a]), compliance, stretch});
    };
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            if (c + 1 < cols) add(at(r, c), at(r, c + 1), s.stretchCompliance, true);
            if (r + 1 < rows) add(at(r, c), at(r + 1, c), s.stretchCompliance, true);
            if (c + 1 < cols && r + 1 < rows) {
                add(at(r, c), at(r + 1, c + 1), s.shearCompliance, false);
                add(at(r, c + 1), at(r + 1, c), s.shearCompliance, false);
                if ((r + c) % 2 == 0) {
                    soft.triangles.push_back({at(r, c), at(r, c + 1), at(r + 1, c + 1)});
                    soft.triangles.push_back({at(r, c), at(r + 1, c + 1), at(r + 1, c)});
                } else {
                    soft.triangles.push_back({at(r, c), at(r, c + 1), at(r + 1, c)});
                    soft.triangles.push_back({at(r, c + 1), at(r + 1, c + 1), at(r + 1, c)});
                }
            }
        }
    std::map<std::uint64_t, std::uint32_t> opposite;
    for (const auto &t : soft.triangles)
        for (int e = 0; e < 3; ++e) {
            std::uint32_t a = t[std::size_t(e)], b = t[std::size_t((e + 1) % 3)], o = t[std::size_t((e + 2) % 3)];
            auto [it, fresh] = opposite.try_emplace(edgeKey(a, b), o);
            if (!fresh) add(it->second, o, s.bendCompliance, false);
        }
    SoftId id = addSoft(std::move(soft), points, masses);
    for (int p : s.pinned) pin(id, p, points[std::size_t(p)]);
    return id;
}

SoftId SoftWorld::addRope(const RopeSettings &s) {
    if (s.segments < 1) throw std::invalid_argument("a rope needs at least one segment");
    std::vector<Vec3> points;
    for (int i = 0; i <= s.segments; ++i) points.push_back(lerp(s.start, s.end, float(i) / float(s.segments)));
    std::vector<float> masses(points.size(), s.mass / float(points.size()));
    Soft soft;
    soft.kind = SoftKind::Rope;
    soft.radius = s.radius;
    soft.friction = s.friction;
    soft.damping = s.damping;
    for (std::uint32_t i = 0; i + 1 < points.size(); ++i) soft.distances.push_back({i, i + 1, length(points[i + 1] - points[i]), s.stretchCompliance, true});
    for (std::uint32_t i = 0; i + 2 < points.size(); ++i) soft.distances.push_back({i, i + 2, length(points[i + 2] - points[i]), s.bendCompliance, false});
    SoftId id = addSoft(std::move(soft), points, masses);
    if (s.pinStart) pin(id, 0, s.start);
    return id;
}

SoftId SoftWorld::addVolume(const VolumeSettings &s) {
    if (s.vertices.empty() || s.tetrahedra.empty()) throw std::invalid_argument("a soft volume needs vertices and tetrahedra");
    std::vector<float> masses(s.vertices.size(), 0);
    Soft soft;
    soft.kind = SoftKind::Volume;
    soft.radius = s.radius;
    soft.friction = s.friction;
    soft.damping = s.damping;
    soft.volumeCompliance = s.volumeCompliance;
    std::map<std::uint64_t, int> edges;
    std::map<std::array<std::uint32_t, 3>, std::pair<int, std::array<std::uint32_t, 3>>> faces;
    for (const auto &t : s.tetrahedra) {
        for (std::uint32_t v : t)
            if (v >= s.vertices.size()) throw std::invalid_argument("a tetrahedron names a vertex that does not exist");
        const Vec3 &a = s.vertices[t[0]], &b = s.vertices[t[1]], &c = s.vertices[t[2]], &d = s.vertices[t[3]];
        float rest = signedVolume(a, b, c, d);
        if (std::fabs(rest) < 1e-12f) continue;
        soft.tetrahedra.push_back({t, rest});
        for (std::uint32_t v : t) masses[v] += s.density * std::fabs(rest) / 4;
        const int pairs[6][2] = {{0, 1}, {0, 2}, {0, 3}, {1, 2}, {1, 3}, {2, 3}};
        for (const auto &e : pairs) edges.try_emplace(edgeKey(t[std::size_t(e[0])], t[std::size_t(e[1])]), 0);
        const int sides[4][4] = {{1, 2, 3, 0}, {0, 3, 2, 1}, {0, 1, 3, 2}, {0, 2, 1, 3}};
        for (const auto &f : sides) {
            std::array<std::uint32_t, 3> face{t[std::size_t(f[0])], t[std::size_t(f[1])], t[std::size_t(f[2])]};
            Vec3 n = cross(s.vertices[face[1]] - s.vertices[face[0]], s.vertices[face[2]] - s.vertices[face[0]]);
            if (dot(n, s.vertices[t[std::size_t(f[3])]] - s.vertices[face[0]]) > 0) std::swap(face[1], face[2]);
            std::array<std::uint32_t, 3> key = face;
            std::sort(key.begin(), key.end());
            auto &entry = faces[key];
            ++entry.first;
            entry.second = face;
        }
    }
    for (const auto &[key, unused] : edges) {
        (void)unused;
        std::uint32_t a = std::uint32_t(key >> 32), b = std::uint32_t(key & 0xffffffffu);
        soft.distances.push_back({a, b, length(s.vertices[b] - s.vertices[a]), s.edgeCompliance, true});
    }
    for (const auto &[key, entry] : faces)
        if (entry.first == 1) soft.triangles.push_back(entry.second);
    return addSoft(std::move(soft), s.vertices, masses);
}

void SoftWorld::remove(SoftId id) {
    Soft &s = data(id);
    for (std::uint32_t i = s.first; i < s.first + s.count; ++i) w_[i] = 0;
    std::erase_if(attachments_, [&](const Attachment &a) { return a.particle >= s.first && a.particle < s.first + s.count; });
    s.alive = false;
    s.distances.clear();
    s.tetrahedra.clear();
    s.triangles.clear();
}

std::size_t SoftWorld::particleCount(SoftId id) const { return data(id).count; }
std::span<const Vec3> SoftWorld::positions(SoftId id) const {
    const Soft &s = data(id);
    return {x_.data() + s.first, s.count};
}
std::span<const Vec3> SoftWorld::velocities(SoftId id) const {
    const Soft &s = data(id);
    return {v_.data() + s.first, s.count};
}
const std::vector<std::array<std::uint32_t, 3>> &SoftWorld::triangles(SoftId id) const { return data(id).triangles; }

float SoftWorld::particleMass(SoftId id, int particle) const {
    const Soft &s = data(id);
    if (particle < 0 || std::uint32_t(particle) >= s.count) throw std::invalid_argument("the particle does not exist");
    return mass_[s.first + std::uint32_t(particle)];
}

void SoftWorld::pin(SoftId id, int particle, Vec3 position) {
    const Soft &s = data(id);
    if (particle < 0 || std::uint32_t(particle) >= s.count) throw std::invalid_argument("the particle does not exist");
    std::uint32_t i = s.first + std::uint32_t(particle);
    pinned_[i] = 1;
    pinTarget_[i] = position;
    w_[i] = 0;
    x_[i] = position;
    v_[i] = {};
}

void SoftWorld::unpin(SoftId id, int particle) {
    const Soft &s = data(id);
    if (particle < 0 || std::uint32_t(particle) >= s.count) throw std::invalid_argument("the particle does not exist");
    std::uint32_t i = s.first + std::uint32_t(particle);
    pinned_[i] = 0;
    w_[i] = 1.0f / mass_[i];
}

void SoftWorld::attach(SoftId id, int particle, BodyId body, float compliance) {
    const Soft &s = data(id);
    if (particle < 0 || std::uint32_t(particle) >= s.count) throw std::invalid_argument("the particle does not exist");
    if (!rigid_ || !rigid_->valid(body)) throw std::invalid_argument("an attachment needs a body of the rigid world");
    std::uint32_t i = s.first + std::uint32_t(particle);
    detach(id, particle);
    attachments_.push_back({i, body, rigid_->pose(body).applyInverse(x_[i]), compliance});
}

void SoftWorld::detach(SoftId id, int particle) {
    const Soft &s = data(id);
    std::uint32_t i = s.first + std::uint32_t(particle);
    std::erase_if(attachments_, [&](const Attachment &a) { return a.particle == i; });
}

void SoftWorld::setVelocity(SoftId id, Vec3 velocity) {
    const Soft &s = data(id);
    for (std::uint32_t i = s.first; i < s.first + s.count; ++i)
        if (!pinned_[i]) v_[i] = velocity;
}

float SoftWorld::mass(SoftId id) const {
    const Soft &s = data(id);
    float m = 0;
    for (std::uint32_t i = s.first; i < s.first + s.count; ++i) m += mass_[i];
    return m;
}

Vec3 SoftWorld::centreOfMass(SoftId id) const {
    const Soft &s = data(id);
    Vec3 c;
    float m = 0;
    for (std::uint32_t i = s.first; i < s.first + s.count; ++i) {
        c += x_[i] * mass_[i];
        m += mass_[i];
    }
    return m > 0 ? c / m : c;
}

Vec3 SoftWorld::linearMomentum(SoftId id) const {
    const Soft &s = data(id);
    Vec3 p;
    for (std::uint32_t i = s.first; i < s.first + s.count; ++i) p += v_[i] * mass_[i];
    return p;
}

float SoftWorld::kineticEnergy(SoftId id) const {
    const Soft &s = data(id);
    float e = 0;
    for (std::uint32_t i = s.first; i < s.first + s.count; ++i) e += 0.5f * mass_[i] * squared(v_[i]);
    return e;
}

float SoftWorld::maxStretch(SoftId id) const {
    const Soft &s = data(id);
    float worst = 0;
    for (const Distance &d : s.distances)
        if (d.stretch && d.rest > 0) worst = std::max(worst, length(x_[d.b] - x_[d.a]) / d.rest - 1);
    return worst;
}

float SoftWorld::volume(SoftId id) const {
    const Soft &s = data(id);
    float v = 0;
    for (const Tetra &t : s.tetrahedra) {
        float now = signedVolume(x_[t.v[0]], x_[t.v[1]], x_[t.v[2]], x_[t.v[3]]);
        v += t.rest > 0 ? now : -now;
    }
    return v;
}

float SoftWorld::restVolume(SoftId id) const {
    const Soft &s = data(id);
    float v = 0;
    for (const Tetra &t : s.tetrahedra) v += std::fabs(t.rest);
    return v;
}

Bounds3 SoftWorld::bounds(SoftId id) const {
    const Soft &s = data(id);
    Bounds3 b;
    for (std::uint32_t i = s.first; i < s.first + s.count; ++i) b.include(x_[i]);
    return b;
}

int SoftWorld::proxyOf(BodyId body) {
    for (std::size_t i = 0; i < proxies_.size(); ++i)
        if (proxies_[i].id == body) return int(i);
    Proxy p;
    p.id = body;
    Pose end = rigid_->pose(body), start = rigid_->previousPose(body);
    p.dynamic = rigid_->type(body) == BodyType::Dynamic;
    Vec3 centre = rigid_->centreOfMass(body);
    p.localCentre = end.applyInverse(centre);
    p.x = start.apply(p.localCentre);
    p.q = start.rotation;
    p.endV = rigid_->linearVelocity(body);
    p.endW = rigid_->angularVelocity(body);
    proxies_.push_back(p);
    return int(proxies_.size() - 1);
}

float SoftWorld::generalised(const Proxy &p, Vec3 r, Vec3 n) const {
    if (!p.dynamic) return 0;
    Vec3 rn = cross(r, n);
    return p.inverseMass + dot(rn, p.inverseInertia * rn);
}

void SoftWorld::movePoint(Proxy &p, Vec3 r, Vec3 impulse) {
    if (!p.dynamic) return;
    p.touched = true;
    p.x += impulse * p.inverseMass;
    Vec3 turn = p.inverseInertia * cross(r, impulse);
    Quat spin{turn.x, turn.y, turn.z, 0};
    Quat d = spin * p.q;
    p.q = Quat{p.q.x + 0.5f * d.x, p.q.y + 0.5f * d.y, p.q.z + 0.5f * d.z, p.q.w + 0.5f * d.w}.normalized();
}

void SoftWorld::solveDistances(Soft &soft, float h) {
    float inverseH2 = 1.0f / (h * h);
    for (const Distance &c : soft.distances) {
        float wa = w_[c.a], wb = w_[c.b];
        float sum = wa + wb;
        if (sum <= 0) continue;
        Vec3 d = x_[c.b] - x_[c.a];
        float l = length(d);
        if (l < 1e-9f) continue;
        Vec3 n = d / l;
        float lambda = -(l - c.rest) / (sum + c.compliance * inverseH2);
        x_[c.a] = x_[c.a] - n * (lambda * wa);
        x_[c.b] = x_[c.b] + n * (lambda * wb);
    }
}

void SoftWorld::dampDistances(const Soft &soft) {
    for (const Distance &c : soft.distances) {
        if (c.compliance > 0) continue;
        float wa = w_[c.a], wb = w_[c.b];
        float sum = wa + wb;
        if (sum <= 0) continue;
        Vec3 d = x_[c.b] - x_[c.a];
        float l = length(d);
        if (l < 1e-9f) continue;
        Vec3 n = d / l;
        float lambda = dot(v_[c.b] - v_[c.a], n) / sum;
        v_[c.a] += n * (lambda * wa);
        v_[c.b] = v_[c.b] - n * (lambda * wb);
    }
}

void SoftWorld::solveVolumes(Soft &soft, float h) {
    float alpha = soft.volumeCompliance / (h * h);
    for (const Tetra &t : soft.tetrahedra) {
        Vec3 &a = x_[t.v[0]], &b = x_[t.v[1]], &c = x_[t.v[2]], &d = x_[t.v[3]];
        Vec3 g1 = cross(c - a, d - a), g2 = cross(d - a, b - a), g3 = cross(b - a, c - a);
        Vec3 g0 = -(g1 + g2 + g3);
        float w0 = w_[t.v[0]], w1 = w_[t.v[1]], w2 = w_[t.v[2]], w3 = w_[t.v[3]];
        float denominator = w0 * squared(g0) + w1 * squared(g1) + w2 * squared(g2) + w3 * squared(g3) + alpha;
        if (denominator < 1e-20f) continue;
        float constraint = 6.0f * (signedVolume(a, b, c, d) - t.rest);
        float lambda = -constraint / denominator;
        a += g0 * (lambda * w0);
        b += g1 * (lambda * w1);
        c += g2 * (lambda * w2);
        d += g3 * (lambda * w3);
    }
}

void SoftWorld::solveSelf(Soft &soft) {
    if (!soft.selfCollision || soft.columns <= 0) return;
    float thickness = 2.0f * soft.radius;
    if (!(thickness > 0)) return;
    std::uint32_t n = soft.count;
    std::size_t size = std::size_t(n) * 2 + 1;
    float inverse = 1.0f / thickness;
    auto cellOf = [&](Vec3 p, int &i, int &j, int &k) {
        i = int(std::floor(p.x * inverse));
        j = int(std::floor(p.y * inverse));
        k = int(std::floor(p.z * inverse));
    };
    auto hash = [&](int i, int j, int k) {
        std::uint32_t h = std::uint32_t(i) * 92837111u ^ std::uint32_t(j) * 689287499u ^ std::uint32_t(k) * 283923481u;
        return std::size_t(h % size);
    };
    std::vector<std::uint32_t> start(size + 1, 0), entries(n);
    for (std::uint32_t a = 0; a < n; ++a) {
        int i, j, k;
        cellOf(x_[soft.first + a], i, j, k);
        ++start[hash(i, j, k)];
    }
    for (std::size_t c = 1; c <= size; ++c) start[c] += start[c - 1];
    for (std::uint32_t a = 0; a < n; ++a) {
        int i, j, k;
        cellOf(x_[soft.first + a], i, j, k);
        entries[--start[hash(i, j, k)]] = a;
    }
    int cols = soft.columns;
    for (std::uint32_t a = 0; a < n; ++a) {
        int i, j, k;
        cellOf(x_[soft.first + a], i, j, k);
        for (int di = -1; di <= 1; ++di)
            for (int dj = -1; dj <= 1; ++dj)
                for (int dk = -1; dk <= 1; ++dk) {
                    std::size_t cell = hash(i + di, j + dj, k + dk);
                    for (std::uint32_t e = start[cell]; e < start[cell + 1]; ++e) {
                        std::uint32_t b = entries[e];
                        if (b <= a) continue;
                        int ra = int(a) / cols, ca = int(a) % cols, rb = int(b) / cols, cb = int(b) % cols;
                        if (std::abs(ra - rb) <= 1 && std::abs(ca - cb) <= 1) continue;
                        std::uint32_t ga = soft.first + a, gb = soft.first + b;
                        Vec3 d = x_[gb] - x_[ga];
                        float l2 = squared(d);
                        if (l2 >= thickness * thickness || l2 < 1e-18f) continue;
                        float wa = w_[ga], wb = w_[gb];
                        if (wa + wb <= 0) continue;
                        float l = std::sqrt(l2);
                        Vec3 nrm = d / l;
                        float lambda = (thickness - l) / (wa + wb);
                        x_[ga] = x_[ga] - nrm * (lambda * wa);
                        x_[gb] = x_[gb] + nrm * (lambda * wb);
                    }
                }
    }
}

void SoftWorld::solveAttachments(const std::vector<int> &owners, float h) {
    for (std::size_t k = 0; k < attachments_.size(); ++k) {
        if (owners[k] < 0) continue;
        const Attachment &a = attachments_[k];
        Proxy &p = proxies_[std::size_t(owners[k])];
        Vec3 target = p.pose().apply(a.local);
        Vec3 d = x_[a.particle] - target;
        float l = length(d);
        if (l < 1e-9f) continue;
        Vec3 n = d / l;
        Vec3 r = target - p.x;
        float wp = w_[a.particle], wb = generalised(p, r, n);
        float sum = wp + wb + a.compliance / (h * h);
        if (sum <= 0) continue;
        float lambda = -l / sum;
        x_[a.particle] += n * (lambda * wp);
        movePoint(p, r, n * -lambda);
    }
}

void SoftWorld::solveContacts(const Soft &soft, const std::vector<int> &candidates, const std::vector<Bounds3> &reach) {
    if (candidates.empty()) return;
    Shape probe = Shape::sphere(std::max(soft.radius, 1e-4f));
    float margin = settings_.collisionMargin;
    for (int index : candidates) {
        Proxy &p = proxies_[std::size_t(index)];
        Pose pose = p.pose();
        const Shape &shape = rigid_->shape(p.id);
        const Bounds3 &region = reach[std::size_t(index)];
        for (std::uint32_t i = soft.first; i < soft.first + soft.count; ++i) {
            Vec3 x = x_[i];
            if (x.x < region.lower.x || x.y < region.lower.y || x.z < region.lower.z || x.x > region.upper.x || x.y > region.upper.y || x.z > region.upper.z) continue;
            ContactSet set = collide(probe, {x, {}}, shape, pose, margin);
            int deepest = -1;
            for (int k = 0; k < set.count; ++k)
                if (set.points[std::size_t(k)].separation < 0 && (deepest < 0 || set.points[std::size_t(k)].separation < set.points[std::size_t(deepest)].separation)) deepest = k;
            if (deepest < 0) continue;
            const ContactPair &c = set.points[std::size_t(deepest)];
            Vec3 n = c.normal;
            Vec3 r = c.pointB - p.x;
            float wp = w_[i], wb = generalised(p, r, n);
            if (wp + wb <= 0) continue;
            float depth = -c.separation;
            float lambda = depth / (wp + wb);
            x_[i] = x_[i] - n * (lambda * wp);
            movePoint(p, r, n * lambda);
            Vec3 surface = (p.x - p.previousX) + cross(rotationVector((p.q * p.previousQ.conjugate()).normalized()), r);
            Vec3 motion = (x_[i] - p_[i]) - surface;
            Vec3 slip = motion - n * dot(motion, n);
            float sl = length(slip);
            if (sl < 1e-9f) continue;
            Vec3 t = slip / sl;
            float wt = generalised(p, r, t);
            float friction = std::sqrt(soft.friction * rigid_->friction(p.id));
            float lt = sl / (wp + wt);
            lt = std::min(lt, friction * lambda);
            x_[i] = x_[i] - t * (lt * wp);
            movePoint(p, r, t * lt);
        }
    }
}

void SoftWorld::applyDrag(const Soft &soft, float h) {
    if (soft.drag <= 0 || soft.triangles.empty()) return;
    for (const auto &tri : soft.triangles) {
        std::uint32_t a = soft.first + tri[0], b = soft.first + tri[1], c = soft.first + tri[2];
        Vec3 normal = cross(x_[b] - x_[a], x_[c] - x_[a]);
        float twice = length(normal);
        if (twice < 1e-12f) continue;
        normal = normal / twice;
        Vec3 relative = (v_[a] + v_[b] + v_[c]) / 3.0f - wind_;
        float vn = dot(relative, normal);
        Vec3 force = normal * (-0.5f * settings_.airDensity * soft.drag * 0.5f * twice * vn * std::fabs(vn));
        for (std::uint32_t k : {a, b, c}) v_[k] += force * (w_[k] * h / 3.0f);
    }
}

void SoftWorld::step(float dt) {
    if (!(dt > 0)) return;
    int substeps = std::max(1, settings_.substeps);
    float h = dt / float(substeps);
    Vec3 gravity = rigid_ ? rigid_->settings().gravity : settings_.gravity;

    proxies_.clear();
    std::vector<std::vector<int>> candidates(softs_.size());
    if (rigid_) {
        std::erase_if(attachments_, [&](const Attachment &a) { return !rigid_->valid(a.body); });
        for (std::size_t s = 0; s < softs_.size(); ++s) {
            const Soft &soft = softs_[s];
            if (!soft.alive || soft.count == 0) continue;
            Bounds3 b;
            float fastest = 0;
            for (std::uint32_t i = soft.first; i < soft.first + soft.count; ++i) {
                b.include(x_[i]);
                fastest = std::max(fastest, squared(v_[i]));
            }
            float reach = std::sqrt(fastest) * dt + length(gravity) * dt * dt + soft.radius + settings_.collisionMargin + 0.05f;
            for (BodyId body : rigid_->overlapBounds(expanded(b, reach))) {
                int index = proxyOf(body);
                if (std::find(candidates[s].begin(), candidates[s].end(), index) == candidates[s].end()) candidates[s].push_back(index);
            }
        }
    }
    std::vector<int> owners(attachments_.size(), -1);
    for (std::size_t k = 0; k < attachments_.size(); ++k) owners[k] = proxyOf(attachments_[k].body);
    for (Proxy &p : proxies_) {
        Pose end = rigid_->pose(p.id), start = rigid_->previousPose(p.id);
        Vec3 centre = end.apply(p.localCentre);
        p.midV = (centre - p.x) / dt;
        p.midW = rotationVector((end.rotation * start.rotation.conjugate()).normalized()) / dt;
        p.v = p.midV;
        p.w = p.midW;
        if (p.dynamic) {
            p.inverseMass = 1.0f / rigid_->mass(p.id);
            p.inverseInertiaLocal = rigid_->inertia(p.id).inverse();
        }
    }

    std::vector<Bounds3> reach(proxies_.size());
    for (int substep = 0; substep < substeps; ++substep) {
        for (std::size_t k = 0; k < proxies_.size(); ++k) {
            Proxy &p = proxies_[k];
            p.previousX = p.x;
            p.previousQ = p.q;
            p.x += p.v * h;
            p.q = integrateRotation(p.q, p.w, h);
            p.inverseInertia = p.dynamic ? rotateTensor(p.inverseInertiaLocal, p.q) : Mat3::zero();
            reach[k] = rigid_->shape(p.id).bounds(p.pose());
        }
        for (Soft &soft : softs_) {
            if (!soft.alive) continue;
            applyDrag(soft, h);
            float keep = 1.0f / (1.0f + h * soft.damping);
            for (std::uint32_t i = soft.first; i < soft.first + soft.count; ++i) {
                p_[i] = x_[i];
                if (pinned_[i]) {
                    x_[i] = pinTarget_[i];
                    v_[i] = {};
                    continue;
                }
                v_[i] = (v_[i] + gravity * h) * keep;
                x_[i] += v_[i] * h;
            }
        }
        for (std::size_t s = 0; s < softs_.size(); ++s) {
            Soft &soft = softs_[s];
            if (!soft.alive) continue;
            solveDistances(soft, h);
            solveVolumes(soft, h);
            solveSelf(soft);
        }
        solveAttachments(owners, h);
        for (std::size_t s = 0; s < softs_.size(); ++s) {
            if (!softs_[s].alive) continue;
            std::vector<Bounds3> grown(reach.size());
            for (std::size_t k = 0; k < reach.size(); ++k) grown[k] = expanded(reach[k], softs_[s].radius + settings_.collisionMargin);
            solveContacts(softs_[s], candidates[s], grown);
        }
        for (const Soft &soft : softs_) {
            if (!soft.alive) continue;
            for (std::uint32_t i = soft.first; i < soft.first + soft.count; ++i) {
                if (pinned_[i]) {
                    x_[i] = pinTarget_[i];
                    v_[i] = {};
                } else {
                    v_[i] = (x_[i] - p_[i]) / h;
                }
            }
            dampDistances(soft);
        }
        for (Proxy &p : proxies_) {
            p.v = (p.x - p.previousX) / h;
            p.w = rotationVector((p.q * p.previousQ.conjugate()).normalized()) / h;
        }
    }

    for (Proxy &p : proxies_) {
        if (!p.dynamic || !p.touched) continue;
        Pose pose = p.pose();
        rigid_->setPose(p.id, pose.position, pose.rotation);
        rigid_->setLinearVelocity(p.id, p.endV + (p.v - p.midV));
        rigid_->setAngularVelocity(p.id, p.endW + (p.w - p.midW));
    }
}

}
