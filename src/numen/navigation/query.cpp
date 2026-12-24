#include "query.hpp"

#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace numen::navigation {

namespace {

float unit(std::uint32_t value) {
    std::uint32_t state = value * 747796405u + 2891336453u;
    std::uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    word = (word >> 22u) ^ word;
    return static_cast<float>(word >> 8) * (1.0f / 16777216.0f);
}

bool samePlace(Vec3 a, Vec3 b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return dx * dx + dz * dz < 1e-6f;
}

bool isConnection(const NavMesh &mesh, PolyRef ref) {
    const Polygon *p = mesh.polygon(ref);
    return p && p->kind == PolyKind::Connection;
}

}

QueryFilter::QueryFilter() { costs.fill(1.0f); }

bool QueryFilter::passes(const Polygon &polygon) const { return (polygon.flags & include) != 0 && (polygon.flags & exclude) == 0; }

float QueryFilter::lowestCost() const {
    float lowest = INFINITY;
    for (float c : costs)
        if (c >= 0) lowest = std::min(lowest, c);
    return std::isfinite(lowest) ? lowest : 0;
}

NavQuery::NavQuery(const NavMesh &mesh, std::size_t maxNodes) : mesh_(&mesh), maxNodes_(std::max<std::size_t>(maxNodes, 16)) {}

Nearest NavQuery::nearest(Vec3 centre, Vec3 halfExtents, const QueryFilter &filter) const {
    Nearest out;
    Bounds3 box;
    box.include(centre - halfExtents);
    box.include(centre + halfExtents);
    float best = INFINITY;
    float climb = mesh_->settings().climb;
    for (PolyRef r : mesh_->polygonsIn(box)) {
        const Polygon *p = mesh_->polygon(r);
        if (!p || !filter.passes(*p)) continue;
        bool over = false;
        Vec3 q = mesh_->closestPoint(r, centre, &over);
        float d;
        if (over) {
            float dy = std::max(0.0f, std::fabs(q.y - centre.y) - climb);
            d = dy * dy;
        } else {
            Vec3 v = q - centre;
            d = dot(v, v);
        }
        if (d < best) {
            best = d;
            out.polygon = r;
            out.point = q;
            out.over = over;
        }
    }
    return out;
}

PolygonPath NavQuery::findPath(PolyRef start, PolyRef end, Vec3 startPosition, Vec3 endPosition, const QueryFilter &filter,
                               std::size_t maxNodes) const {
    PolygonPath out;
    const NavMesh &mesh = *mesh_;
    if (!mesh.valid(start) || !mesh.valid(end)) return out;
    if (start == end) {
        out.polygons.push_back(start);
        out.complete = true;
        out.cost = length(endPosition - startPosition) * filter.cost(mesh.polygon(start)->area);
        return out;
    }
    std::size_t limit = maxNodes ? maxNodes : maxNodes_;
    struct Node {
        PolyRef ref;
        Vec3 position;
        float g;
        float f;
        int parent;
        bool closed;
    };
    std::vector<Node> nodes;
    std::unordered_map<PolyRef, int> index;
    using Entry = std::pair<float, int>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open;
    float scale = filter.lowestCost();
    float h0 = length(endPosition - startPosition) * scale;
    nodes.push_back({start, startPosition, 0, h0, -1, false});
    index[start] = 0;
    open.push({h0, 0});
    int best = 0, found = -1;
    float bestH = h0;
    while (!open.empty()) {
        auto [f, i] = open.top();
        open.pop();
        if (nodes[static_cast<std::size_t>(i)].closed || f > nodes[static_cast<std::size_t>(i)].f + 1e-5f) continue;
        nodes[static_cast<std::size_t>(i)].closed = true;
        ++out.visited;
        Node current = nodes[static_cast<std::size_t>(i)];
        if (current.ref == end) {
            found = i;
            break;
        }
        const Polygon *poly = mesh.polygon(current.ref);
        if (!poly) continue;
        PolyRef parentRef = current.parent >= 0 ? nodes[static_cast<std::size_t>(current.parent)].ref : 0;
        for (const Link &link : poly->links) {
            if (link.to == parentRef) continue;
            const Polygon *next = mesh.polygon(link.to);
            if (!next || !filter.passes(*next)) continue;
            Vec3 left, right;
            if (!mesh.portal(current.ref, link, left, right)) continue;
            Vec3 position = (left + right) * 0.5f;
            float g = current.g + length(position - current.position) * filter.cost(poly->area);
            float h;
            if (link.to == end) {
                g += length(endPosition - position) * filter.cost(next->area);
                h = 0;
            } else {
                h = length(endPosition - position) * scale;
            }
            int target;
            auto it = index.find(link.to);
            if (it != index.end()) {
                Node &m = nodes[static_cast<std::size_t>(it->second)];
                if (g >= m.g - 1e-6f) continue;
                m.position = position;
                m.g = g;
                m.f = g + h;
                m.parent = i;
                m.closed = false;
                target = it->second;
            } else {
                if (nodes.size() >= limit) continue;
                target = static_cast<int>(nodes.size());
                nodes.push_back({link.to, position, g, g + h, i, false});
                index[link.to] = target;
            }
            open.push({g + h, target});
            if (h < bestH) {
                bestH = h;
                best = target;
            }
        }
    }
    int last = found >= 0 ? found : best;
    out.complete = found >= 0;
    out.cost = nodes[static_cast<std::size_t>(last)].g;
    for (int n = last; n >= 0; n = nodes[static_cast<std::size_t>(n)].parent) out.polygons.push_back(nodes[static_cast<std::size_t>(n)].ref);
    std::reverse(out.polygons.begin(), out.polygons.end());
    return out;
}

std::vector<PathPoint> NavQuery::straightPath(Vec3 start, Vec3 end, const std::vector<PolyRef> &path, std::size_t maxPoints) const {
    std::vector<PathPoint> out;
    const NavMesh &mesh = *mesh_;
    if (path.empty() || !mesh.valid(path.front())) return out;
    auto full = [&] { return maxPoints > 0 && out.size() >= maxPoints; };
    auto append = [&](Vec3 p, PolyRef poly, std::uint8_t flags) {
        if (!out.empty() && samePlace(out.back().position, p) && std::fabs(out.back().position.y - p.y) < 1e-3f) {
            out.back().flags |= flags;
            return;
        }
        out.push_back({p, poly, flags});
    };
    Vec3 s = mesh.closestPoint(path.front(), start);
    Vec3 e = mesh.valid(path.back()) ? mesh.closestPoint(path.back(), end) : end;
    append(s, path.front(), kPathStart);

    auto funnel = [&](Vec3 from, Vec3 to, std::size_t first, std::size_t last) -> bool {
        std::vector<std::pair<Vec3, Vec3>> portals;
        std::vector<PolyRef> polys;
        portals.push_back({from, from});
        polys.push_back(path[first]);
        bool broken = false;
        for (std::size_t k = first; k < last; ++k) {
            const Link *link = mesh.findLink(path[k], path[k + 1]);
            Vec3 l, r;
            if (!link || !mesh.portal(path[k], *link, l, r)) {
                to = mesh.closestPoint(path[k], to);
                broken = true;
                break;
            }
            portals.push_back({l, r});
            polys.push_back(path[k + 1]);
        }
        portals.push_back({to, to});
        polys.push_back(polys.back());
        Vec3 apex = from, left = from, right = from;
        std::size_t apexIndex = 0, leftIndex = 0, rightIndex = 0;
        for (std::size_t k = 1; k < portals.size(); ++k) {
            Vec3 l = portals[k].first, r = portals[k].second;
            if (area2(apex, right, r) >= 0) {
                if (samePlace(apex, right) || area2(apex, left, r) < 0) {
                    right = r;
                    rightIndex = k;
                } else {
                    apex = left;
                    apexIndex = leftIndex;
                    append(apex, polys[apexIndex], 0);
                    if (full()) return false;
                    right = left = apex;
                    rightIndex = leftIndex = apexIndex;
                    k = apexIndex;
                    continue;
                }
            }
            if (area2(apex, left, l) <= 0) {
                if (samePlace(apex, left) || area2(apex, right, l) > 0) {
                    left = l;
                    leftIndex = k;
                } else {
                    apex = right;
                    apexIndex = rightIndex;
                    append(apex, polys[apexIndex], 0);
                    if (full()) return false;
                    right = left = apex;
                    rightIndex = leftIndex = apexIndex;
                    k = apexIndex;
                    continue;
                }
            }
        }
        append(to, polys.back(), 0);
        return !broken;
    };

    std::size_t i = 0;
    Vec3 runStart = s;
    bool finished = false;
    while (i < path.size() && !full()) {
        if (isConnection(mesh, path[i])) {
            if (i + 1 >= path.size()) break;
            const Link *link = mesh.findLink(path[i], path[i + 1]);
            Vec3 l, r;
            if (!link || !mesh.portal(path[i], *link, l, r)) break;
            append(l, path[i + 1], kPathLinkEnd);
            runStart = l;
            ++i;
            continue;
        }
        std::size_t j = i;
        while (j + 1 < path.size() && !isConnection(mesh, path[j + 1])) ++j;
        bool toLink = j + 1 < path.size();
        Vec3 runEnd = e;
        if (toLink) {
            const Link *link = mesh.findLink(path[j], path[j + 1]);
            Vec3 l, r;
            if (!link || !mesh.portal(path[j], *link, l, r)) {
                break;
            } else {
                runEnd = l;
            }
        }
        bool ran = funnel(runStart, runEnd, i, j);
        if (!toLink) {
            finished = ran;
            break;
        }
        if (!ran) break;
        if (full()) break;
        out.back().flags |= kPathLinkStart;
        out.back().polygon = path[j + 1];
        if (j + 2 >= path.size()) break;
        const Link *exit = mesh.findLink(path[j + 1], path[j + 2]);
        Vec3 l, r;
        if (!exit || !mesh.portal(path[j + 1], *exit, l, r)) break;
        append(l, path[j + 2], kPathLinkEnd);
        runStart = l;
        i = j + 2;
    }
    if (maxPoints > 0 && out.size() > maxPoints) {
        out.resize(maxPoints);
        finished = finished && samePlace(out.back().position, e);
    }
    if (finished && !out.empty()) out.back().flags |= kPathEnd;
    return out;
}

std::vector<PathPoint> NavQuery::path(Vec3 start, Vec3 end, const QueryFilter &filter, Vec3 halfExtents) const {
    Nearest a = nearest(start, halfExtents, filter), b = nearest(end, halfExtents, filter);
    if (!a || !b) return {};
    PolygonPath p = findPath(a.polygon, b.polygon, a.point, b.point, filter);
    if (p.polygons.empty()) return {};
    Vec3 target = p.complete ? b.point : mesh_->closestPoint(p.polygons.back(), b.point);
    return straightPath(a.point, target, p.polygons);
}

float NavQuery::pathLength(const std::vector<PathPoint> &points) const {
    float total = 0;
    for (std::size_t i = 1; i < points.size(); ++i) total += length(points[i].position - points[i - 1].position);
    return total;
}

bool NavQuery::edgeOpen(PolyRef ref, int edge, const QueryFilter &filter) const {
    const Polygon *p = mesh_->polygon(ref);
    if (!p) return false;
    for (const auto &l : p->links) {
        if (l.edge != edge) continue;
        const Polygon *q = mesh_->polygon(l.to);
        if (q && q->kind == PolyKind::Ground && filter.passes(*q)) return true;
    }
    return false;
}

RaycastHit NavQuery::raycast(PolyRef start, Vec3 from, Vec3 to, const QueryFilter &filter) const {
    RaycastHit out;
    const NavMesh &mesh = *mesh_;
    out.point = from;
    if (!mesh.valid(start) || isConnection(mesh, start)) {
        out.hit = true;
        out.t = 0;
        return out;
    }
    PolyRef current = start;
    out.polygons.push_back(current);
    Vec3 dir = to - from;
    for (int guard = 0; guard < 4096; ++guard) {
        const Polygon *poly = mesh.polygon(current);
        float exitT = INFINITY;
        int exitEdge = -1;
        for (int e = 0; e < poly->count; ++e) {
            Vec3 a = mesh.vertex(current, e), b = mesh.vertex(current, e + 1);
            float f0 = area2(a, b, from);
            float fd = (b.x - a.x) * dir.z - dir.x * (b.z - a.z);
            if (fd < -1e-12f) {
                float t = -f0 / fd;
                if (t < exitT) {
                    exitT = t;
                    exitEdge = e;
                }
            }
        }
        if (exitEdge < 0 || exitT >= 1) {
            out.hit = false;
            out.t = 1;
            out.point = to;
            if (auto h = mesh.height(current, to)) out.point.y = *h;
            return out;
        }
        exitT = std::max(exitT, 0.0f);
        Vec3 p = from + dir * exitT;
        Vec3 a = mesh.vertex(current, exitEdge), b = mesh.vertex(current, exitEdge + 1);
        float s = 0;
        segmentDistanceSquared(p, a, b, &s);
        PolyRef next = 0;
        for (const auto &l : poly->links) {
            if (l.edge != exitEdge) continue;
            const Polygon *q = mesh.polygon(l.to);
            if (!q || q->kind != PolyKind::Ground || !filter.passes(*q)) continue;
            if ((l.low > 0 || l.high < 1) && (s < l.low - 0.01f || s > l.high + 0.01f)) continue;
            next = l.to;
            break;
        }
        if (!next) {
            out.hit = true;
            out.t = exitT;
            out.point = lerp(a, b, s);
            out.point.x = p.x;
            out.point.z = p.z;
            Vec3 edge = b - a;
            out.normal = normalize(Vec3{-edge.z, 0, edge.x});
            return out;
        }
        out.polygons.push_back(next);
        current = next;
    }
    out.hit = true;
    return out;
}

SurfaceMove NavQuery::moveAlongSurface(PolyRef start, Vec3 from, Vec3 to, const QueryFilter &filter) const {
    SurfaceMove out;
    out.position = from;
    const NavMesh &mesh = *mesh_;
    if (!mesh.valid(start) || isConnection(mesh, start)) return out;
    struct Node {
        PolyRef ref;
        int parent;
    };
    std::vector<Node> nodes{{start, -1}};
    std::unordered_set<PolyRef> seen{start};
    Vec3 centre = (from + to) * 0.5f;
    float dx = to.x - from.x, dz = to.z - from.z;
    float radius = std::sqrt(dx * dx + dz * dz) * 0.5f + 1e-3f;
    float r2 = radius * radius;
    Vec3 bestPosition = from;
    float bestDistance = INFINITY;
    int bestNode = 0;
    constexpr std::size_t kMost = 64;
    for (std::size_t head = 0; head < nodes.size(); ++head) {
        Node current = nodes[head];
        if (mesh.contains(current.ref, to)) {
            bestPosition = to;
            bestNode = static_cast<int>(head);
            bestDistance = 0;
            break;
        }
        const Polygon *poly = mesh.polygon(current.ref);
        for (int e = 0; e < poly->count; ++e) {
            Vec3 a = mesh.vertex(current.ref, e), b = mesh.vertex(current.ref, e + 1);
            bool open = false;
            for (const auto &l : poly->links) {
                if (l.edge != e) continue;
                const Polygon *q = mesh.polygon(l.to);
                if (!q || q->kind != PolyKind::Ground || !filter.passes(*q)) continue;
                open = true;
                if (seen.count(l.to) || nodes.size() >= kMost) continue;
                if (segmentDistanceSquared(centre, a, b) > r2) continue;
                seen.insert(l.to);
                nodes.push_back({l.to, static_cast<int>(head)});
            }
            if (!open) {
                float t = 0;
                float d = segmentDistanceSquared(to, a, b, &t);
                if (d < bestDistance) {
                    bestDistance = d;
                    bestPosition = lerp(a, b, t);
                    bestNode = static_cast<int>(head);
                }
            }
        }
    }
    PolyRef at = nodes[static_cast<std::size_t>(bestNode)].ref;
    out.position = bestPosition;
    if (auto h = mesh.height(at, bestPosition)) out.position.y = *h;
    for (int n = bestNode; n >= 0; n = nodes[static_cast<std::size_t>(n)].parent) out.visited.push_back(nodes[static_cast<std::size_t>(n)].ref);
    std::reverse(out.visited.begin(), out.visited.end());
    return out;
}

std::vector<WallSegment> NavQuery::walls(PolyRef start, Vec3 centre, float radius, const QueryFilter &filter) const {
    std::vector<WallSegment> out;
    const NavMesh &mesh = *mesh_;
    if (!mesh.valid(start) || isConnection(mesh, start)) return out;
    std::vector<PolyRef> queue{start};
    std::unordered_set<PolyRef> seen{start};
    float r2 = radius * radius;
    for (std::size_t head = 0; head < queue.size() && head < 256; ++head) {
        PolyRef ref = queue[head];
        const Polygon *poly = mesh.polygon(ref);
        for (int e = 0; e < poly->count; ++e) {
            Vec3 a = mesh.vertex(ref, e), b = mesh.vertex(ref, e + 1);
            if (segmentDistanceSquared(centre, a, b) > r2) continue;
            bool open = false;
            for (const auto &l : poly->links) {
                if (l.edge != e) continue;
                const Polygon *q = mesh.polygon(l.to);
                if (!q || q->kind != PolyKind::Ground || !filter.passes(*q)) continue;
                open = true;
                if (seen.insert(l.to).second) queue.push_back(l.to);
            }
            if (!open) out.push_back({a, b});
        }
    }
    return out;
}

float NavQuery::wallDistance(PolyRef start, Vec3 centre, float radius, const QueryFilter &filter, Vec3 *normal) const {
    float best = radius * radius;
    Vec3 closest;
    bool any = false;
    for (const auto &w : walls(start, centre, radius, filter)) {
        float t = 0;
        float d = segmentDistanceSquared(centre, w.a, w.b, &t);
        if (d < best) {
            best = d;
            closest = lerp(w.a, w.b, t);
            any = true;
        }
    }
    if (normal) {
        *normal = {};
        if (any) {
            Vec3 n = centre - closest;
            n.y = 0;
            *normal = normalize(n);
        }
    }
    return std::sqrt(best);
}

std::optional<float> NavQuery::height(PolyRef polygon, Vec3 point) const { return mesh_->height(polygon, point); }

PolyRef NavQuery::randomPolygon(std::uint32_t seed, const QueryFilter &filter) const {
    std::vector<std::pair<PolyRef, float>> candidates;
    float total = 0;
    for (PolyRef r : mesh_->allPolygons()) {
        const Polygon *p = mesh_->polygon(r);
        if (!filter.passes(*p)) continue;
        auto v = mesh_->vertices(r);
        float a = 0;
        for (std::size_t i = 1; i + 1 < v.size(); ++i) a += area2(v[0], v[i], v[i + 1]) * 0.5f;
        total += std::max(a, 0.0f);
        candidates.push_back({r, total});
    }
    if (candidates.empty() || total <= 0) return 0;
    float pick = unit(seed) * total;
    for (const auto &[r, upTo] : candidates)
        if (pick <= upTo) return r;
    return candidates.back().first;
}

Vec3 NavQuery::randomPoint(PolyRef polygon, std::uint32_t seed) const {
    auto v = mesh_->vertices(polygon);
    if (v.size() < 3) return v.empty() ? Vec3{} : v[0];
    float total = 0;
    std::vector<float> upTo;
    for (std::size_t i = 1; i + 1 < v.size(); ++i) {
        total += std::max(area2(v[0], v[i], v[i + 1]), 0.0f);
        upTo.push_back(total);
    }
    float pick = unit(seed) * total;
    std::size_t tri = 0;
    while (tri + 1 < upTo.size() && pick > upTo[tri]) ++tri;
    float s = unit(seed * 2654435761u + 1), t = unit(seed * 2246822519u + 7);
    float r = std::sqrt(s);
    Vec3 a = v[0], b = v[tri + 1], c = v[tri + 2];
    Vec3 p = a * (1 - r) + b * (r * (1 - t)) + c * (r * t);
    if (auto h = mesh_->height(polygon, p)) p.y = *h;
    return p;
}

}
