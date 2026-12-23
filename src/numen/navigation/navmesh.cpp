#include "navmesh.hpp"

#include <algorithm>
#include <cmath>

namespace numen::navigation {

float area2(Vec3 a, Vec3 b, Vec3 c) { return (b.x - a.x) * (c.z - a.z) - (c.x - a.x) * (b.z - a.z); }

float segmentDistanceSquared(Vec3 p, Vec3 a, Vec3 b, float *t) {
    float dx = b.x - a.x, dz = b.z - a.z;
    float d = dx * dx + dz * dz;
    float u = d > 0 ? ((p.x - a.x) * dx + (p.z - a.z) * dz) / d : 0;
    u = std::clamp(u, 0.0f, 1.0f);
    if (t) *t = u;
    float x = a.x + dx * u - p.x, z = a.z + dz * u - p.z;
    return x * x + z * z;
}

void Geometry::addTriangle(Vec3 a, Vec3 b, Vec3 c, std::uint8_t area) {
    auto first = static_cast<std::uint32_t>(vertices.size());
    vertices.push_back(a);
    vertices.push_back(b);
    vertices.push_back(c);
    triangles.push_back({first, first + 1, first + 2});
    areas.push_back(area);
}

void Geometry::addMesh(const std::vector<Vec3> &points, const std::vector<std::array<std::uint32_t, 3>> &faces, std::uint8_t area) {
    auto first = static_cast<std::uint32_t>(vertices.size());
    vertices.insert(vertices.end(), points.begin(), points.end());
    for (const auto &f : faces) {
        triangles.push_back({first + f[0], first + f[1], first + f[2]});
        areas.push_back(area);
    }
}

void Geometry::addQuad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, std::uint8_t area) {
    auto first = static_cast<std::uint32_t>(vertices.size());
    vertices.insert(vertices.end(), {a, b, c, d});
    triangles.push_back({first, first + 1, first + 2});
    triangles.push_back({first, first + 2, first + 3});
    areas.push_back(area);
    areas.push_back(area);
}

void Geometry::addBox(Vec3 centre, Vec3 halfExtents, std::uint8_t area) {
    Vec3 h = halfExtents;
    auto corner = [&](float sx, float sy, float sz) { return centre + Vec3{sx * h.x, sy * h.y, sz * h.z}; };
    auto face = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3 outward) {
        if (dot(cross(b - a, c - a), outward) < 0) std::swap(b, d);
        addQuad(a, b, c, d, area);
    };
    face(corner(-1, 1, -1), corner(-1, 1, 1), corner(1, 1, 1), corner(1, 1, -1), {0, 1, 0});
    face(corner(-1, -1, -1), corner(1, -1, -1), corner(1, -1, 1), corner(-1, -1, 1), {0, -1, 0});
    face(corner(1, -1, -1), corner(1, 1, -1), corner(1, 1, 1), corner(1, -1, 1), {1, 0, 0});
    face(corner(-1, -1, -1), corner(-1, -1, 1), corner(-1, 1, 1), corner(-1, 1, -1), {-1, 0, 0});
    face(corner(-1, -1, 1), corner(1, -1, 1), corner(1, 1, 1), corner(-1, 1, 1), {0, 0, 1});
    face(corner(-1, -1, -1), corner(-1, 1, -1), corner(1, 1, -1), corner(1, -1, -1), {0, 0, -1});
}

void Geometry::addHeightfield(int columns, int rows, const std::vector<float> &heights, Vec3 origin, Vec3 scale, std::uint8_t area) {
    if (columns < 2 || rows < 2 || heights.size() < static_cast<std::size_t>(columns) * rows) return;
    auto first = static_cast<std::uint32_t>(vertices.size());
    for (int z = 0; z < rows; ++z)
        for (int x = 0; x < columns; ++x)
            vertices.push_back(origin + Vec3{x * scale.x, heights[static_cast<std::size_t>(z) * columns + x] * scale.y, z * scale.z});
    for (int z = 0; z + 1 < rows; ++z) {
        for (int x = 0; x + 1 < columns; ++x) {
            std::uint32_t p00 = first + static_cast<std::uint32_t>(z * columns + x), p10 = p00 + 1;
            std::uint32_t p01 = p00 + static_cast<std::uint32_t>(columns), p11 = p01 + 1;
            triangles.push_back({p00, p01, p10});
            triangles.push_back({p10, p01, p11});
            areas.push_back(area);
            areas.push_back(area);
        }
    }
}

Bounds3 Geometry::bounds() const {
    Bounds3 b;
    for (const auto &t : triangles)
        for (auto i : t) b.include(vertices[i]);
    return b;
}

Obstacle Obstacle::cylinder(Vec3 base, float radius, float height) {
    Obstacle o;
    o.shape = Shape::Cylinder;
    o.position = base;
    o.radius = radius;
    o.height = height;
    return o;
}

Obstacle Obstacle::box(Vec3 centre, Vec3 halfExtents) {
    Obstacle o;
    o.shape = Shape::Box;
    o.position = centre;
    o.halfExtents = halfExtents;
    return o;
}

Bounds3 Obstacle::bounds() const {
    Bounds3 b;
    if (shape == Shape::Cylinder) {
        b.include(position - Vec3{radius, 0, radius});
        b.include(position + Vec3{radius, height, radius});
    } else {
        b.include(position - halfExtents);
        b.include(position + halfExtents);
    }
    return b;
}

std::optional<float> HeightSamples::sample(Vec3 point, float estimate) const {
    if (heights.empty() || cellSize <= 0) return std::nullopt;
    float fx = (point.x - origin.x) / cellSize - 0.5f, fz = (point.z - origin.z) / cellSize - 0.5f;
    int ix = static_cast<int>(std::floor(fx)), iz = static_cast<int>(std::floor(fz));
    float tx = fx - static_cast<float>(ix), tz = fz - static_cast<float>(iz);
    float total = 0, weight = 0;
    for (int k = 0; k < 4; ++k) {
        int x = ix + (k & 1), z = iz + (k >> 1);
        if (x < 0 || z < 0 || x >= width || z >= depth) continue;
        std::size_t column = static_cast<std::size_t>(z) * width + x;
        float best = INFINITY, value = 0;
        for (std::uint32_t i = first[column]; i < first[column + 1]; ++i) {
            float d = std::fabs(heights[i] - estimate);
            if (d < best) {
                best = d;
                value = heights[i];
            }
        }
        if (best == INFINITY) continue;
        float w = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? tz : 1 - tz) + 1e-4f;
        total += value * w;
        weight += w;
    }
    if (weight <= 0) return std::nullopt;
    return total / weight;
}

NavMesh::NavMesh() : NavMesh(NavMeshSettings{}) {}

NavMesh::NavMesh(const NavMeshSettings &settings) : settings_(settings) {
    tiles_.resize(1);
    tiles_[0].used = true;
}

PolyRef NavMesh::encode(std::uint32_t salt, std::uint32_t tile, std::uint32_t polygon) {
    return (static_cast<PolyRef>(salt & 0xffffu) << 48) | (static_cast<PolyRef>(tile & 0xffffffu) << 24) | (polygon & 0xffffffu);
}

std::int64_t NavMesh::key(int x, int z) { return static_cast<std::int64_t>((static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(z)); }

std::pair<int, int> NavMesh::tileCoordinate(Vec3 point) const {
    if (settings_.tileSize <= 0) return {0, 0};
    return {static_cast<int>(std::floor((point.x - settings_.origin.x) / settings_.tileSize)),
            static_cast<int>(std::floor((point.z - settings_.origin.z) / settings_.tileSize))};
}

const Tile *NavMesh::tileAt(int x, int z) const {
    auto it = slots_.find(key(x, z));
    return it == slots_.end() ? nullptr : &tiles_[it->second];
}

std::size_t NavMesh::tileCount() const { return slots_.size(); }

std::size_t NavMesh::polygonCount() const {
    std::size_t n = 0;
    for (std::size_t i = 1; i < tiles_.size(); ++i)
        if (tiles_[i].used) n += tiles_[i].polygons.size();
    return n;
}

void NavMesh::setTile(TileData data) {
    std::uint32_t slot;
    auto it = slots_.find(key(data.x, data.z));
    if (it != slots_.end()) {
        slot = it->second;
        tiles_[slot].salt = tiles_[slot].salt % 0xffffu + 1;
    } else if (!free_.empty()) {
        slot = free_.back();
        free_.pop_back();
        tiles_[slot].salt = tiles_[slot].salt % 0xffffu + 1;
        slots_[key(data.x, data.z)] = slot;
    } else {
        slot = static_cast<std::uint32_t>(tiles_.size());
        tiles_.emplace_back();
        slots_[key(data.x, data.z)] = slot;
    }
    Tile &t = tiles_[slot];
    t.x = data.x;
    t.z = data.z;
    t.used = true;
    t.vertices = std::move(data.vertices);
    t.polygons = std::move(data.polygons);
    t.samples = std::move(data.samples);
    t.bounds = Bounds3{};
    t.polygonBounds.assign(t.polygons.size(), Bounds3{});
    for (std::size_t i = 0; i < t.polygons.size(); ++i) {
        auto &p = t.polygons[i];
        p.kind = PolyKind::Ground;
        p.links.clear();
        Bounds3 &pb = t.polygonBounds[i];
        for (int k = 0; k < p.count; ++k) pb.include(t.vertices[p.vertices[k]]);
        const HeightSamples &hs = t.samples;
        if (!hs.empty() && !pb.empty()) {
            float reach = std::max(pb.upper.x - pb.lower.x, pb.upper.z - pb.lower.z);
            float low = pb.lower.y - reach, high = pb.upper.y + reach;
            int x0 = std::max(0, static_cast<int>(std::floor((pb.lower.x - hs.origin.x) / hs.cellSize)));
            int x1 = std::min(hs.width - 1, static_cast<int>(std::floor((pb.upper.x - hs.origin.x) / hs.cellSize)));
            int z0 = std::max(0, static_cast<int>(std::floor((pb.lower.z - hs.origin.z) / hs.cellSize)));
            int z1 = std::min(hs.depth - 1, static_cast<int>(std::floor((pb.upper.z - hs.origin.z) / hs.cellSize)));
            float lowest = pb.lower.y, highest = pb.upper.y;
            for (int z = z0; z <= z1; ++z) {
                for (int x = x0; x <= x1; ++x) {
                    std::size_t column = static_cast<std::size_t>(z) * hs.width + x;
                    for (std::uint32_t k = hs.first[column]; k < hs.first[column + 1]; ++k) {
                        float y = hs.heights[k];
                        if (y < low || y > high) continue;
                        lowest = std::min(lowest, y);
                        highest = std::max(highest, y);
                    }
                }
            }
            pb.lower.y = lowest;
            pb.upper.y = highest;
        }
        t.bounds.include(pb);
    }
    linkTile(slot);
    for (int side = 0; side < 4; ++side)
        for (auto n : neighbourSlots(tiles_[slot], side)) linkTile(n);
    linkConnections();
}

bool NavMesh::removeTile(int x, int z) {
    auto it = slots_.find(key(x, z));
    if (it == slots_.end()) return false;
    std::uint32_t slot = it->second;
    slots_.erase(it);
    Tile &t = tiles_[slot];
    std::vector<std::uint32_t> around;
    for (int side = 0; side < 4; ++side)
        for (auto n : neighbourSlots(t, side)) around.push_back(n);
    t.used = false;
    t.vertices.clear();
    t.polygons.clear();
    t.polygonBounds.clear();
    t.samples = HeightSamples{};
    t.bounds = Bounds3{};
    t.salt = t.salt % 0xffffu + 1;
    free_.push_back(slot);
    for (auto n : around) linkTile(n);
    linkConnections();
    return true;
}

std::vector<std::uint32_t> NavMesh::neighbourSlots(const Tile &tile, int side) const {
    static constexpr int dx[4] = {-1, 0, 1, 0};
    static constexpr int dz[4] = {0, 1, 0, -1};
    std::vector<std::uint32_t> out;
    auto it = slots_.find(key(tile.x + dx[side], tile.z + dz[side]));
    if (it != slots_.end()) out.push_back(it->second);
    return out;
}

void NavMesh::linkTile(std::uint32_t slot) {
    Tile &t = tiles_[slot];
    for (std::size_t i = 0; i < t.polygons.size(); ++i) {
        Polygon &p = t.polygons[i];
        p.links.clear();
        for (int e = 0; e < p.count; ++e) {
            std::uint32_t n = p.neighbours[e];
            if (n == kNoNeighbour) continue;
            if (!(n & kExternalEdge)) {
                p.links.push_back({encode(t.salt, slot, n - 1), static_cast<std::uint8_t>(e), 0xff, 0, 1});
                continue;
            }
            int side = static_cast<int>(n & 0xffu);
            auto opposite = static_cast<std::uint32_t>((side + 2) & 3);
            Vec3 va = t.vertices[p.vertices[e]], vb = t.vertices[p.vertices[(e + 1) % p.count]];
            bool alongZ = side == 0 || side == 2;
            float ua = alongZ ? va.z : va.x, ub = alongZ ? vb.z : vb.x;
            float ca = alongZ ? va.x : va.z;
            if (std::fabs(ub - ua) < 1e-6f) continue;
            for (auto ns : neighbourSlots(t, side)) {
                const Tile &o = tiles_[ns];
                for (std::size_t j = 0; j < o.polygons.size(); ++j) {
                    const Polygon &q = o.polygons[j];
                    for (int f = 0; f < q.count; ++f) {
                        if (q.neighbours[f] != (kExternalEdge | opposite)) continue;
                        Vec3 wa = o.vertices[q.vertices[f]], wb = o.vertices[q.vertices[(f + 1) % q.count]];
                        float cw = alongZ ? wa.x : wa.z;
                        if (std::fabs(cw - ca) > settings_.cellSize * 0.5f + 1e-3f) continue;
                        float wua = alongZ ? wa.z : wa.x, wub = alongZ ? wb.z : wb.x;
                        if (std::fabs(wub - wua) < 1e-6f) continue;
                        float lo = std::max(std::min(ua, ub), std::min(wua, wub));
                        float hi = std::min(std::max(ua, ub), std::max(wua, wub));
                        if (hi - lo < 1e-3f) continue;
                        float mid = (lo + hi) * 0.5f;
                        float ya = va.y + (vb.y - va.y) * (mid - ua) / (ub - ua);
                        float yb = wa.y + (wb.y - wa.y) * (mid - wua) / (wub - wua);
                        if (std::fabs(ya - yb) > settings_.climb) continue;
                        float t0 = std::clamp((lo - ua) / (ub - ua), 0.0f, 1.0f), t1 = std::clamp((hi - ua) / (ub - ua), 0.0f, 1.0f);
                        p.links.push_back({encode(o.salt, ns, static_cast<std::uint32_t>(j)), static_cast<std::uint8_t>(e),
                                           static_cast<std::uint8_t>(side), std::min(t0, t1), std::max(t0, t1)});
                    }
                }
            }
        }
    }
}

void NavMesh::refreshConnectionTile() {
    Tile &t = tiles_[0];
    t.vertices.assign(connections_.size() * 2, Vec3{});
    t.polygons.assign(connections_.size(), Polygon{});
    t.polygonBounds.assign(connections_.size(), Bounds3{});
    for (std::size_t i = 0; i < connections_.size(); ++i) {
        const Connection &c = connections_[i];
        Polygon &p = t.polygons[i];
        p.kind = PolyKind::Connection;
        if (!c.used) continue;
        t.vertices[i * 2] = c.link.start;
        t.vertices[i * 2 + 1] = c.link.end;
        p.vertices[0] = static_cast<std::uint32_t>(i * 2);
        p.vertices[1] = static_cast<std::uint32_t>(i * 2 + 1);
        p.count = 2;
        p.area = c.link.area;
        p.flags = c.link.flags;
        t.polygonBounds[i].include(c.link.start);
        t.polygonBounds[i].include(c.link.end);
    }
}

PolyRef NavMesh::snap(Vec3 point, float radius) const {
    Bounds3 box;
    box.include(point - Vec3{radius, settings_.climb + radius, radius});
    box.include(point + Vec3{radius, settings_.climb + radius, radius});
    PolyRef best = 0;
    float bestDistance = INFINITY;
    for (PolyRef r : polygonsIn(box)) {
        Vec3 q = closestPoint(r, point);
        float dx = q.x - point.x, dz = q.z - point.z;
        if (dx * dx + dz * dz > radius * radius + 1e-6f) continue;
        if (std::fabs(q.y - point.y) > settings_.climb + radius) continue;
        Vec3 d = q - point;
        float dd = dot(d, d);
        if (dd < bestDistance) {
            bestDistance = dd;
            best = r;
        }
    }
    return best;
}

void NavMesh::linkConnections() {
    for (std::size_t s = 1; s < tiles_.size(); ++s) {
        if (!tiles_[s].used) continue;
        for (auto &p : tiles_[s].polygons)
            p.links.erase(std::remove_if(p.links.begin(), p.links.end(), [](const Link &l) { return tileOf(l.to) == 0; }), p.links.end());
    }
    refreshConnectionTile();
    Tile &t0 = tiles_[0];
    for (std::size_t i = 0; i < connections_.size(); ++i) {
        Connection &c = connections_[i];
        c.startPolygon = c.endPolygon = 0;
        if (!c.used) continue;
        PolyRef s = snap(c.link.start, c.link.radius), e = snap(c.link.end, c.link.radius);
        if (!s || !e) continue;
        c.startPolygon = s;
        c.endPolygon = e;
        PolyRef self = encode(t0.salt, 0, static_cast<std::uint32_t>(i));
        auto attach = [&](PolyRef ground, std::uint8_t endpoint) {
            tiles_[tileOf(ground)].polygons[polygonOf(ground)].links.push_back({self, endpoint, 0xff, 0, 1});
        };
        attach(s, 0);
        t0.polygons[i].links.push_back({e, 1, 0xff, 0, 1});
        if (c.link.bidirectional) {
            attach(e, 1);
            t0.polygons[i].links.push_back({s, 0, 0xff, 0, 1});
        }
    }
}

std::uint32_t NavMesh::addLink(const OffMeshLink &link) {
    Connection c;
    c.link = link;
    c.id = nextLink_++;
    c.used = true;
    connections_.push_back(c);
    linkConnections();
    return c.id;
}

bool NavMesh::removeLink(std::uint32_t id) {
    for (auto &c : connections_) {
        if (c.used && c.id == id) {
            c.used = false;
            linkConnections();
            return true;
        }
    }
    return false;
}

bool NavMesh::setLinkFlags(std::uint32_t id, std::uint16_t flags) {
    for (std::size_t i = 0; i < connections_.size(); ++i) {
        if (connections_[i].used && connections_[i].id == id) {
            connections_[i].link.flags = flags;
            tiles_[0].polygons[i].flags = flags;
            return true;
        }
    }
    return false;
}

bool NavMesh::setLinkOpen(std::uint32_t id, bool open) {
    const OffMeshLink *l = link(id);
    if (!l) return false;
    auto flags = static_cast<std::uint16_t>(open ? (l->flags & ~kFlagDisabled) : (l->flags | kFlagDisabled));
    return setLinkFlags(id, flags);
}

const OffMeshLink *NavMesh::link(std::uint32_t id) const {
    for (const auto &c : connections_)
        if (c.used && c.id == id) return &c.link;
    return nullptr;
}

std::uint32_t NavMesh::linkId(PolyRef connection) const {
    if (!valid(connection) || tileOf(connection) != 0) return 0;
    return connections_[polygonOf(connection)].id;
}

PolyRef NavMesh::linkPolygon(std::uint32_t id) const {
    for (std::size_t i = 0; i < connections_.size(); ++i)
        if (connections_[i].used && connections_[i].id == id) return encode(tiles_[0].salt, 0, static_cast<std::uint32_t>(i));
    return 0;
}

bool NavMesh::linkAttached(std::uint32_t id) const {
    for (const auto &c : connections_)
        if (c.used && c.id == id) return c.startPolygon != 0 && c.endPolygon != 0;
    return false;
}

bool NavMesh::valid(PolyRef ref) const {
    if (ref == 0) return false;
    std::uint32_t t = tileOf(ref), p = polygonOf(ref);
    if (t >= tiles_.size() || !tiles_[t].used || tiles_[t].salt != saltOf(ref)) return false;
    if (p >= tiles_[t].polygons.size()) return false;
    return tiles_[t].polygons[p].count >= 2;
}

const Polygon *NavMesh::polygon(PolyRef ref) const { return valid(ref) ? &tiles_[tileOf(ref)].polygons[polygonOf(ref)] : nullptr; }

const Tile *NavMesh::tile(PolyRef ref) const { return valid(ref) ? &tiles_[tileOf(ref)] : nullptr; }

Vec3 NavMesh::vertex(PolyRef ref, int index) const {
    const Tile &t = tiles_[tileOf(ref)];
    const Polygon &p = t.polygons[polygonOf(ref)];
    return t.vertices[p.vertices[static_cast<std::size_t>(index % p.count)]];
}

std::vector<Vec3> NavMesh::vertices(PolyRef ref) const {
    std::vector<Vec3> out;
    if (const Polygon *p = polygon(ref))
        for (int i = 0; i < p->count; ++i) out.push_back(vertex(ref, i));
    return out;
}

Vec3 NavMesh::centre(PolyRef ref) const {
    const Polygon *p = polygon(ref);
    if (!p) return {};
    Vec3 c;
    for (int i = 0; i < p->count; ++i) c += vertex(ref, i);
    return c / static_cast<float>(p->count);
}

Bounds3 NavMesh::bounds(PolyRef ref) const {
    if (!valid(ref)) return {};
    return tiles_[tileOf(ref)].polygonBounds[polygonOf(ref)];
}

bool NavMesh::contains(PolyRef ref, Vec3 point) const {
    const Polygon *p = polygon(ref);
    if (!p || p->kind != PolyKind::Ground) return false;
    for (int i = 0; i < p->count; ++i)
        if (area2(vertex(ref, i), vertex(ref, i + 1), point) < -1e-5f) return false;
    return true;
}

std::optional<float> NavMesh::height(PolyRef ref, Vec3 point) const {
    const Polygon *p = polygon(ref);
    if (!p || p->kind != PolyKind::Ground) return std::nullopt;
    Vec3 a = vertex(ref, 0);
    for (int i = 1; i + 1 < p->count; ++i) {
        Vec3 b = vertex(ref, i), c = vertex(ref, i + 1);
        float d = area2(a, b, c);
        if (std::fabs(d) < 1e-9f) continue;
        float u = area2(point, b, c) / d, v = area2(a, point, c) / d, w = 1 - u - v;
        constexpr float eps = -1e-4f;
        if (u >= eps && v >= eps && w >= eps) {
            float estimate = u * a.y + v * b.y + w * c.y;
            if (auto refined = tiles_[tileOf(ref)].samples.sample(point, estimate)) return *refined;
            return estimate;
        }
    }
    return std::nullopt;
}

Vec3 NavMesh::closestPoint(PolyRef ref, Vec3 point, bool *inside) const {
    if (inside) *inside = false;
    const Polygon *p = polygon(ref);
    if (!p) return point;
    if (p->kind == PolyKind::Connection) {
        Vec3 a = vertex(ref, 0), b = vertex(ref, 1), d = b - a;
        float dd = dot(d, d);
        float t = dd > 0 ? std::clamp(dot(point - a, d) / dd, 0.0f, 1.0f) : 0;
        return a + d * t;
    }
    if (contains(ref, point)) {
        if (auto h = height(ref, point)) {
            if (inside) *inside = true;
            return {point.x, *h, point.z};
        }
    }
    float best = INFINITY;
    Vec3 out = point;
    for (int i = 0; i < p->count; ++i) {
        Vec3 a = vertex(ref, i), b = vertex(ref, i + 1);
        float t = 0;
        float d = segmentDistanceSquared(point, a, b, &t);
        if (d < best) {
            best = d;
            out = lerp(a, b, t);
        }
    }
    return out;
}

bool NavMesh::portal(PolyRef from, const Link &link, Vec3 &left, Vec3 &right) const {
    const Polygon *a = polygon(from);
    const Polygon *b = polygon(link.to);
    if (!a || !b) return false;
    if (a->kind == PolyKind::Connection) {
        left = right = vertex(from, link.edge);
        return true;
    }
    if (b->kind == PolyKind::Connection) {
        left = right = vertex(link.to, link.edge);
        return true;
    }
    Vec3 va = vertex(from, link.edge), vb = vertex(from, link.edge + 1);
    right = lerp(va, vb, link.low);
    left = lerp(va, vb, link.high);
    return true;
}

const Link *NavMesh::findLink(PolyRef from, PolyRef to) const {
    const Polygon *p = polygon(from);
    if (!p) return nullptr;
    for (const auto &l : p->links)
        if (l.to == to) return &l;
    return nullptr;
}

std::vector<PolyRef> NavMesh::polygonsIn(const Bounds3 &box) const {
    std::vector<PolyRef> out;
    auto scan = [&](std::uint32_t slot) {
        const Tile &t = tiles_[slot];
        if (!t.used || t.polygons.empty() || !t.bounds.overlaps(box)) return;
        for (std::size_t i = 0; i < t.polygons.size(); ++i)
            if (t.polygons[i].count >= 3 && t.polygonBounds[i].overlaps(box)) out.push_back(encode(t.salt, slot, static_cast<std::uint32_t>(i)));
    };
    if (settings_.tileSize <= 0) {
        for (std::uint32_t s = 1; s < tiles_.size(); ++s) scan(s);
        return out;
    }
    auto [x0, z0] = tileCoordinate(box.lower);
    auto [x1, z1] = tileCoordinate(box.upper);
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            auto it = slots_.find(key(x, z));
            if (it != slots_.end()) scan(it->second);
        }
    }
    return out;
}

std::vector<PolyRef> NavMesh::allPolygons() const {
    std::vector<PolyRef> out;
    for (std::uint32_t s = 1; s < tiles_.size(); ++s) {
        const Tile &t = tiles_[s];
        if (!t.used) continue;
        for (std::size_t i = 0; i < t.polygons.size(); ++i)
            if (t.polygons[i].count >= 3) out.push_back(encode(t.salt, s, static_cast<std::uint32_t>(i)));
    }
    return out;
}

}
