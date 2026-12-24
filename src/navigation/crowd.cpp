#include "crowd.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace numen::navigation {

namespace {

float flatDistance(Vec3 a, Vec3 b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

Vec3 flat(Vec3 v) { return {v.x, 0, v.z}; }

Vec3 clampLength(Vec3 v, float most) {
    float l = length(v);
    return l > most && l > 0 ? v * (most / l) : v;
}

struct Line {
    Vec2 point;
    Vec2 direction;
};

float det(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
Vec2 scaled(Vec2 v, float s) { return {v.x * s, v.y * s}; }
Vec2 unit2(Vec2 v) {
    float l = length(v);
    return l > 0 ? Vec2{v.x / l, v.y / l} : Vec2{};
}

bool linearProgram1(const std::vector<Line> &lines, std::size_t index, float radius, Vec2 optimal, bool directionOptimal, Vec2 &result) {
    const Line &line = lines[index];
    float d = dot(line.point, line.direction);
    float discriminant = d * d + radius * radius - dot(line.point, line.point);
    if (discriminant < 0) return false;
    float root = std::sqrt(discriminant);
    float tLeft = -d - root, tRight = -d + root;
    for (std::size_t i = 0; i < index; ++i) {
        float denominator = det(line.direction, lines[i].direction);
        float numerator = det(lines[i].direction, line.point - lines[i].point);
        if (std::fabs(denominator) <= 1e-6f) {
            if (numerator < 0) return false;
            continue;
        }
        float t = numerator / denominator;
        if (denominator >= 0)
            tRight = std::min(tRight, t);
        else
            tLeft = std::max(tLeft, t);
        if (tLeft > tRight) return false;
    }
    if (directionOptimal) {
        result = line.point + scaled(line.direction, dot(optimal, line.direction) > 0 ? tRight : tLeft);
    } else {
        float t = std::clamp(dot(line.direction, optimal - line.point), tLeft, tRight);
        result = line.point + scaled(line.direction, t);
    }
    return true;
}

std::size_t linearProgram2(const std::vector<Line> &lines, float radius, Vec2 optimal, bool directionOptimal, Vec2 &result) {
    if (directionOptimal)
        result = scaled(optimal, radius);
    else if (dot(optimal, optimal) > radius * radius)
        result = scaled(unit2(optimal), radius);
    else
        result = optimal;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (det(lines[i].direction, lines[i].point - result) > 0) {
            Vec2 previous = result;
            if (!linearProgram1(lines, i, radius, optimal, directionOptimal, result)) {
                result = previous;
                return i;
            }
        }
    }
    return lines.size();
}

void linearProgram3(const std::vector<Line> &lines, std::size_t obstacles, std::size_t begin, float radius, Vec2 &result) {
    float distance = 0;
    for (std::size_t i = begin; i < lines.size(); ++i) {
        if (det(lines[i].direction, lines[i].point - result) <= distance) continue;
        std::vector<Line> projected(lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>(std::min(obstacles, i)));
        for (std::size_t j = obstacles; j < i; ++j) {
            Line line;
            float determinant = det(lines[i].direction, lines[j].direction);
            if (std::fabs(determinant) <= 1e-6f) {
                if (dot(lines[i].direction, lines[j].direction) > 0) continue;
                line.point = scaled(lines[i].point + lines[j].point, 0.5f);
            } else {
                line.point = lines[i].point + scaled(lines[i].direction, det(lines[j].direction, lines[i].point - lines[j].point) / determinant);
            }
            line.direction = unit2(lines[j].direction - lines[i].direction);
            projected.push_back(line);
        }
        Vec2 previous = result;
        if (linearProgram2(projected, radius, {-lines[i].direction.y, lines[i].direction.x}, true, result) < projected.size()) result = previous;
        distance = det(lines[i].direction, lines[i].point - result);
    }
}

}

void PathCorridor::reset(PolyRef polygon, Vec3 position) {
    path_.assign(1, polygon);
    position_ = position;
    target_ = position;
}

void PathCorridor::setPath(Vec3 target, std::vector<PolyRef> path) {
    target_ = target;
    path_ = std::move(path);
}

std::vector<PathPoint> PathCorridor::corners(const NavQuery &query, std::size_t most) const {
    std::vector<PathPoint> out;
    if (path_.empty()) return out;
    auto points = query.straightPath(position_, target_, path_, most + 2);
    for (const auto &p : points) {
        if (out.empty() && !(p.flags & kPathLinkStart) && flatDistance(p.position, position_) < 0.01f && !(p.flags & kPathEnd)) continue;
        out.push_back(p);
        if (p.flags & kPathLinkStart) break;
        if (out.size() >= most) break;
    }
    return out;
}

bool PathCorridor::mergeShortcut(const std::vector<PolyRef> &visited) {
    for (std::size_t i = path_.size(); i-- > 0;) {
        for (std::size_t j = visited.size(); j-- > 0;) {
            if (path_[i] != visited[j]) continue;
            if (j >= i) return false;
            std::vector<PolyRef> next(visited.begin(), visited.begin() + static_cast<std::ptrdiff_t>(j));
            next.insert(next.end(), path_.begin() + static_cast<std::ptrdiff_t>(i), path_.end());
            path_ = std::move(next);
            return true;
        }
    }
    return false;
}

void PathCorridor::mergeMoved(const std::vector<PolyRef> &visited) {
    if (visited.empty()) return;
    for (std::size_t i = path_.size(); i-- > 0;) {
        for (std::size_t j = visited.size(); j-- > 0;) {
            if (path_[i] != visited[j]) continue;
            std::vector<PolyRef> next;
            for (std::size_t k = visited.size(); k-- > j + 1;) next.push_back(visited[k]);
            next.insert(next.end(), path_.begin() + static_cast<std::ptrdiff_t>(i), path_.end());
            path_ = std::move(next);
            return;
        }
    }
}

bool PathCorridor::optimizeVisibility(Vec3 next, float range, const NavQuery &query, const QueryFilter &filter) {
    if (path_.empty()) return false;
    Vec3 delta = flat(next - position_);
    float dist = length(delta);
    if (dist < 0.01f) return false;
    dist = std::min(dist + 0.01f, range);
    Vec3 goal = position_ + normalize(delta) * dist;
    RaycastHit hit = query.raycast(path_.front(), position_, goal, filter);
    if (hit.polygons.size() > 1 && hit.t > 0.99f) return mergeShortcut(hit.polygons);
    return false;
}

bool PathCorridor::optimizeTopology(const NavQuery &query, const QueryFilter &filter, std::size_t nodes) {
    if (path_.size() < 3) return false;
    PolygonPath p = query.findPath(path_.front(), path_.back(), position_, target_, filter, nodes);
    if (p.polygons.size() < 2) return false;
    return mergeShortcut(p.polygons);
}

bool PathCorridor::movePosition(Vec3 position, const NavQuery &query, const QueryFilter &filter) {
    if (path_.empty()) return false;
    SurfaceMove m = query.moveAlongSurface(path_.front(), position_, position, filter);
    if (m.visited.empty()) return false;
    mergeMoved(m.visited);
    position_ = m.position;
    return true;
}

bool PathCorridor::moveOverLink(PolyRef link, const NavMesh &mesh, Vec3 &start, Vec3 &end) {
    std::size_t index = path_.size();
    for (std::size_t i = 0; i < path_.size() && i < 16; ++i)
        if (path_[i] == link) index = i;
    if (index >= path_.size() || index + 1 >= path_.size()) return false;
    PolyRef next = path_[index + 1];
    const Link *exit = mesh.findLink(link, next);
    Vec3 l, r;
    if (!exit || !mesh.portal(link, *exit, l, r)) return false;
    end = l;
    start = mesh.vertex(link, exit->edge == 0 ? 1 : 0);
    if (index > 0) {
        if (const Link *entry = mesh.findLink(path_[index - 1], link)) {
            Vec3 el, er;
            if (mesh.portal(path_[index - 1], *entry, el, er)) start = el;
        }
    }
    path_.erase(path_.begin(), path_.begin() + static_cast<std::ptrdiff_t>(index + 1));
    position_ = end;
    return true;
}

bool PathCorridor::valid(std::size_t lookAhead, const NavMesh &mesh, const QueryFilter &filter) const {
    for (std::size_t i = 0; i < path_.size() && i < lookAhead; ++i) {
        const Polygon *p = mesh.polygon(path_[i]);
        if (!p || !filter.passes(*p)) return false;
    }
    return !path_.empty();
}

Crowd::Crowd(const NavMesh &mesh, std::size_t maxAgents) : mesh_(&mesh), query_(mesh, 4096), agents_(std::max<std::size_t>(maxAgents, 1)) {}

float Crowd::range(const CrowdAgent &a) const { return a.params.collisionRange > 0 ? a.params.collisionRange : a.params.radius * 12; }

int Crowd::addAgent(Vec3 position, const CrowdAgentParams &params) {
    for (std::size_t i = 0; i < agents_.size(); ++i) {
        CrowdAgent &a = agents_[i];
        if (a.active) continue;
        a = CrowdAgent{};
        a.active = true;
        a.params = params;
        a.position = position;
        Nearest n = query_.nearest(position, extents_, filter(params.filter));
        if (n) {
            a.corridor.reset(n.polygon, n.point);
            a.position = n.point;
            a.state = AgentState::Walking;
        }
        return static_cast<int>(i);
    }
    return -1;
}

bool Crowd::removeAgent(int id) {
    if (id < 0 || static_cast<std::size_t>(id) >= agents_.size() || !agents_[static_cast<std::size_t>(id)].active) return false;
    agents_[static_cast<std::size_t>(id)] = CrowdAgent{};
    return true;
}

bool Crowd::setParams(int id, const CrowdAgentParams &params) {
    if (!agent(id)) return false;
    agents_[static_cast<std::size_t>(id)].params = params;
    return true;
}

bool Crowd::requestMove(int id, Vec3 target) {
    if (!agent(id)) return false;
    CrowdAgent &a = agents_[static_cast<std::size_t>(id)];
    Nearest t = query_.nearest(target, extents_, filter(a.params.filter));
    if (!t) return false;
    a.targetPolygon = t.polygon;
    a.target = t.point;
    a.move = MoveState::Requesting;
    a.arrived = false;
    a.partial = false;
    return true;
}

bool Crowd::requestVelocity(int id, Vec3 velocity) {
    if (!agent(id)) return false;
    CrowdAgent &a = agents_[static_cast<std::size_t>(id)];
    a.targetVelocity = velocity;
    a.move = MoveState::Velocity;
    a.arrived = false;
    return true;
}

bool Crowd::stop(int id) {
    if (!agent(id)) return false;
    CrowdAgent &a = agents_[static_cast<std::size_t>(id)];
    a.move = MoveState::None;
    a.targetVelocity = {};
    if (a.state == AgentState::Walking) a.corridor.reset(a.corridor.first(), a.position);
    a.corners.clear();
    return true;
}

bool Crowd::setSteering(int id, Vec3 velocity) {
    if (!agent(id)) return false;
    agents_[static_cast<std::size_t>(id)].steering = velocity;
    return true;
}

const CrowdAgent *Crowd::agent(int id) const {
    if (id < 0 || static_cast<std::size_t>(id) >= agents_.size() || !agents_[static_cast<std::size_t>(id)].active) return nullptr;
    return &agents_[static_cast<std::size_t>(id)];
}

Agent Crowd::steeringAgent(int id) const {
    Agent out;
    if (const CrowdAgent *a = agent(id)) {
        out.position = a->position;
        out.velocity = a->velocity;
        out.maxSpeed = a->params.maxSpeed;
        out.maxForce = a->params.maxAcceleration;
    }
    return out;
}

std::size_t Crowd::activeCount() const {
    std::size_t n = 0;
    for (const auto &a : agents_)
        if (a.active) ++n;
    return n;
}

void Crowd::gatherNeighbours() {
    float cell = 1;
    for (const auto &a : agents_)
        if (a.active) cell = std::max(cell, range(a));
    cell = std::min(cell, 16.0f);
    std::unordered_map<std::int64_t, std::vector<int>> grid;
    auto key = [](int x, int z) { return static_cast<std::int64_t>((static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(z)); };
    for (std::size_t i = 0; i < agents_.size(); ++i) {
        const CrowdAgent &a = agents_[i];
        if (!a.active || a.state == AgentState::Invalid) continue;
        grid[key(static_cast<int>(std::floor(a.position.x / cell)), static_cast<int>(std::floor(a.position.z / cell)))].push_back(static_cast<int>(i));
    }
    for (std::size_t i = 0; i < agents_.size(); ++i) {
        CrowdAgent &a = agents_[i];
        a.neighbours.clear();
        if (!a.active || a.state != AgentState::Walking) continue;
        float r = range(a);
        int x0 = static_cast<int>(std::floor((a.position.x - r) / cell)), x1 = static_cast<int>(std::floor((a.position.x + r) / cell));
        int z0 = static_cast<int>(std::floor((a.position.z - r) / cell)), z1 = static_cast<int>(std::floor((a.position.z + r) / cell));
        std::vector<std::pair<float, int>> found;
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                auto it = grid.find(key(x, z));
                if (it == grid.end()) continue;
                for (int j : it->second) {
                    if (j == static_cast<int>(i)) continue;
                    const CrowdAgent &b = agents_[static_cast<std::size_t>(j)];
                    if (std::fabs(b.position.y - a.position.y) > (a.params.height + b.params.height) * 0.5f) continue;
                    float d = flatDistance(a.position, b.position);
                    if (d < r) found.push_back({d, j});
                }
            }
        }
        std::sort(found.begin(), found.end());
        if (found.size() > 10) found.resize(10);
        for (auto &f : found) a.neighbours.push_back(f.second);
    }
}

void Crowd::plan(int id, float seconds) {
    CrowdAgent &a = agents_[static_cast<std::size_t>(id)];
    const CrowdAgentParams &p = a.params;
    Vec2 preferred{a.desiredVelocity.x, a.desiredVelocity.z};
    std::vector<Line> lines;
    const QueryFilter &f = filter(p.filter);
    float reach = p.maxSpeed * p.wallHorizon + p.radius;
    auto walls = query_.walls(a.corridor.first(), a.position, reach, f);
    std::vector<std::pair<float, Vec2>> nearestWalls;
    Vec2 here{a.position.x, a.position.z};
    Vec2 ahead = scaled(preferred, p.wallHorizon);
    for (const auto &w : walls) {
        Vec2 wa{w.a.x, w.a.z}, wb{w.b.x, w.b.z};
        Vec2 e = wb - wa;
        float span = length(e);
        if (span < 1e-4f) continue;
        Vec2 along = scaled(e, 1.0f / span);
        Vec2 out{along.y, -along.x};
        float d = std::max(0.0f, dot(wa - here, out));
        float s = dot(here - wa, along);
        constexpr float kEnd = 0.05f;
        bool touching = d < kEnd && s > kEnd && s < span - kEnd;
        bool facing = false;
        float denominator = det(ahead, e);
        if (std::fabs(denominator) > 1e-8f && dot(ahead, out) > 0) {
            Vec2 diff = wa - here;
            float t = det(diff, e) / denominator;
            float u = det(diff, ahead) / denominator;
            facing = t >= 0 && t <= 1 && u * span > kEnd && u * span < span - kEnd;
        }
        if (touching || facing) nearestWalls.push_back({d, out});
    }
    std::sort(nearestWalls.begin(), nearestWalls.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
    if (nearestWalls.size() > 8) nearestWalls.resize(8);
    for (const auto &[d, n] : nearestWalls) {
        float c = d / std::max(p.wallHorizon, 1e-3f);
        lines.push_back({scaled(n, c), Vec2{-n.y, n.x}});
    }
    std::size_t obstacles = lines.size();
    Vec2 position{a.position.x, a.position.z};
    Vec2 velocity{a.velocity.x, a.velocity.z};
    float invHorizon = 1.0f / std::max(p.avoidanceHorizon, 1e-3f);
    for (int j : a.neighbours) {
        const CrowdAgent &b = agents_[static_cast<std::size_t>(j)];
        Vec2 relativePosition = Vec2{b.position.x, b.position.z} - position;
        Vec2 relativeVelocity = velocity - Vec2{b.velocity.x, b.velocity.z};
        float distance2 = dot(relativePosition, relativePosition);
        float combined = p.radius + b.params.radius;
        float combined2 = combined * combined;
        Line line;
        Vec2 u;
        if (distance2 > combined2) {
            Vec2 w = relativeVelocity - scaled(relativePosition, invHorizon);
            float w2 = dot(w, w);
            float d1 = dot(w, relativePosition);
            if (d1 < 0 && d1 * d1 > combined2 * w2) {
                float wl = std::sqrt(w2);
                Vec2 unitW = scaled(w, 1.0f / wl);
                line.direction = {unitW.y, -unitW.x};
                u = scaled(unitW, combined * invHorizon - wl);
            } else {
                float leg = std::sqrt(distance2 - combined2);
                if (det(relativePosition, w) > 0)
                    line.direction = scaled(Vec2{relativePosition.x * leg - relativePosition.y * combined, relativePosition.x * combined + relativePosition.y * leg}, 1.0f / distance2);
                else
                    line.direction = scaled(Vec2{relativePosition.x * leg + relativePosition.y * combined, -relativePosition.x * combined + relativePosition.y * leg}, -1.0f / distance2);
                float d2 = dot(relativeVelocity, line.direction);
                u = scaled(line.direction, d2) - relativeVelocity;
            }
        } else {
            float invStep = 1.0f / std::max(seconds, 1e-3f);
            Vec2 w = relativeVelocity - scaled(relativePosition, invStep);
            float wl = length(w);
            Vec2 unitW = wl > 0 ? scaled(w, 1.0f / wl) : Vec2{1, 0};
            line.direction = {unitW.y, -unitW.x};
            u = scaled(unitW, combined * invStep - wl);
        }
        bool shared = b.state == AgentState::Walking && b.params.avoid;
        line.point = velocity + scaled(u, shared ? 0.5f : 1.0f);
        lines.push_back(line);
    }
    Vec2 result;
    std::size_t failed = linearProgram2(lines, p.maxSpeed, preferred, false, result);
    if (failed < lines.size()) linearProgram3(lines, obstacles, failed, p.maxSpeed, result);
    a.plannedVelocity = {result.x, 0, result.y};
}

void Crowd::update(float seconds) {
    if (seconds <= 0) return;
    const NavMesh &mesh = *mesh_;
    pathsLastUpdate_ = 0;

    for (auto &a : agents_) {
        if (!a.active || a.state == AgentState::OffMesh) continue;
        const QueryFilter &f = filter(a.params.filter);
        if (a.state == AgentState::Invalid || !mesh.valid(a.corridor.first())) {
            Nearest n = query_.nearest(a.position, extents_, f);
            if (!n) {
                a.state = AgentState::Invalid;
                a.corners.clear();
                continue;
            }
            a.corridor.reset(n.polygon, n.point);
            a.position = n.point;
            a.state = AgentState::Walking;
            if (a.move == MoveState::Valid) a.move = MoveState::Requesting;
        }
        if (a.move == MoveState::Valid || a.move == MoveState::Requesting) {
            if (!mesh.valid(a.targetPolygon)) {
                Nearest t = query_.nearest(a.target, extents_, f);
                if (!t) {
                    a.move = MoveState::Failed;
                    continue;
                }
                a.targetPolygon = t.polygon;
                a.target = t.point;
                a.move = MoveState::Requesting;
            }
        }
        if (a.move == MoveState::Valid) {
            if (!a.corridor.valid(12, mesh, f) || !mesh.valid(a.corridor.last())) a.move = MoveState::Requesting;
            if (a.partial) {
                a.replanTimer += seconds;
                if (a.replanTimer > 1) a.move = MoveState::Requesting;
            }
        }
    }

    std::size_t n = agents_.size();
    for (std::size_t k = 0; k < n && pathsLastUpdate_ < pathBudget_; ++k) {
        std::size_t i = (pathCursor_ + k) % n;
        CrowdAgent &a = agents_[i];
        if (!a.active || a.state != AgentState::Walking || a.move != MoveState::Requesting) continue;
        const QueryFilter &f = filter(a.params.filter);
        PolygonPath p = query_.findPath(a.corridor.first(), a.targetPolygon, a.position, a.target, f);
        ++pathsLastUpdate_;
        if (p.polygons.empty()) {
            a.move = MoveState::Failed;
            continue;
        }
        Vec3 goal = p.complete ? a.target : mesh.closestPoint(p.polygons.back(), a.target);
        a.corridor.setPath(goal, std::move(p.polygons));
        a.partial = !p.complete;
        a.move = MoveState::Valid;
        a.replanTimer = 0;
        pathCursor_ = (i + 1) % n;
    }

    for (auto &a : agents_) {
        if (!a.active || a.state != AgentState::Walking || a.move != MoveState::Valid || !a.params.optimizeTopology) continue;
        a.topologyTimer += seconds;
        if (a.topologyTimer > 0.5f) {
            a.corridor.optimizeTopology(query_, filter(a.params.filter));
            a.topologyTimer = 0;
        }
    }

    gatherNeighbours();

    for (auto &a : agents_) {
        if (!a.active || a.state != AgentState::Walking) continue;
        a.corners.clear();
        if (a.move != MoveState::Valid) continue;
        const QueryFilter &f = filter(a.params.filter);
        a.corners = a.corridor.corners(query_, 4);
        if (a.params.optimizeVisibility && !a.corners.empty()) {
            Vec3 next = a.corners[std::min<std::size_t>(1, a.corners.size() - 1)].position;
            float r = a.params.pathOptimizationRange > 0 ? a.params.pathOptimizationRange : a.params.radius * 30;
            if (a.corridor.optimizeVisibility(next, r, query_, f)) a.corners = a.corridor.corners(query_, 4);
        }
    }

    for (auto &a : agents_) {
        if (!a.active || a.state != AgentState::Walking || a.corners.empty()) continue;
        const PathPoint &last = a.corners.back();
        if (!(last.flags & kPathLinkStart)) continue;
        if (flatDistance(a.position, last.position) > a.params.radius * 2.25f || std::fabs(a.position.y - last.position.y) > a.params.height) continue;
        Vec3 s, e;
        std::uint32_t id = mesh.linkId(last.polygon);
        if (!a.corridor.moveOverLink(last.polygon, mesh, s, e)) continue;
        const OffMeshLink *link = mesh.link(id);
        LinkTraversal &t = a.traversal;
        t = LinkTraversal{};
        t.from = a.position;
        t.start = s;
        t.end = e;
        t.link = id;
        t.kind = link ? link->kind : LinkKind::Jump;
        float speed = std::max(a.params.maxSpeed, 0.1f);
        float across = length(e - s);
        float pace = t.kind == LinkKind::Ladder ? speed * 0.4f : speed;
        t.approach = flatDistance(a.position, s) / speed;
        t.duration = t.approach + std::max(across / pace, t.kind == LinkKind::Jump ? 0.4f : 0.1f);
        a.state = AgentState::OffMesh;
        a.corners.clear();
    }

    for (auto &a : agents_) {
        if (!a.active || a.state != AgentState::Walking) continue;
        const CrowdAgentParams &p = a.params;
        Vec3 desired;
        a.arrived = false;
        if (a.move == MoveState::Velocity) {
            desired = flat(a.targetVelocity);
        } else if (a.move == MoveState::Valid && !a.corners.empty()) {
            Vec3 dir0 = flat(a.corners[0].position - a.position);
            Vec3 dir;
            if (p.anticipateTurns && a.corners.size() > 1) {
                Vec3 dir1 = flat(a.corners[1].position - a.position);
                float l0 = length(dir0), l1 = length(dir1);
                if (l1 > 1e-3f) dir1 = dir1 * (1.0f / l1);
                dir = normalize(dir0 - dir1 * (l0 * 0.5f));
                if (length(dir) < 1e-6f) dir = normalize(dir0);
            } else {
                dir = normalize(dir0);
            }
            float speed = p.maxSpeed;
            const PathPoint &end = a.corners.back();
            if (end.flags & kPathEnd) {
                float remaining = 0;
                Vec3 from = a.position;
                for (const auto &c : a.corners) {
                    remaining += flatDistance(from, c.position);
                    from = c.position;
                }
                float slow = p.radius * 2;
                speed *= std::min(1.0f, remaining / slow);
                float arrival = p.arrivalDistance > 0 ? p.arrivalDistance : p.radius * 0.25f;
                if (remaining < arrival) {
                    a.arrived = true;
                    speed = 0;
                }
            }
            desired = dir * speed;
        }
        if (p.separate && p.separationWeight > 0 && !a.neighbours.empty()) {
            float span = range(a);
            Vec3 push;
            float weights = 0;
            for (int j : a.neighbours) {
                const CrowdAgent &b = agents_[static_cast<std::size_t>(j)];
                Vec3 diff = flat(a.position - b.position);
                float d2 = dot(diff, diff);
                if (d2 < 1e-6f || d2 > span * span) continue;
                float d = std::sqrt(d2);
                float w = p.separationWeight * (1 - (d / span) * (d / span));
                push += diff * (w / d);
                weights += 1;
            }
            if (weights > 0) {
                float before = dot(desired, desired);
                desired += push * (1.0f / weights);
                float after = dot(desired, desired);
                if (after > before && after > 0) desired = desired * std::sqrt(before / after);
            }
        }
        desired = clampLength(desired + flat(a.steering), p.maxSpeed);
        a.desiredVelocity = desired;
    }

    for (std::size_t i = 0; i < agents_.size(); ++i) {
        CrowdAgent &a = agents_[i];
        if (!a.active || a.state != AgentState::Walking) continue;
        if (a.params.avoid)
            plan(static_cast<int>(i), seconds);
        else
            a.plannedVelocity = a.desiredVelocity;
    }

    for (auto &a : agents_) {
        if (!a.active || a.state != AgentState::Walking) continue;
        Vec3 change = clampLength(a.plannedVelocity - a.velocity, a.params.maxAcceleration * seconds);
        a.velocity = flat(a.velocity + change);
        if (length(a.velocity) < 1e-4f) a.velocity = {};
        a.position += a.velocity * seconds;
    }

    std::vector<Vec3> displacement(agents_.size());
    for (int iteration = 0; iteration < 4; ++iteration) {
        for (std::size_t i = 0; i < agents_.size(); ++i) {
            CrowdAgent &a = agents_[i];
            displacement[i] = {};
            if (!a.active || a.state != AgentState::Walking) continue;
            Vec3 push;
            float weights = 0;
            for (int j : a.neighbours) {
                const CrowdAgent &b = agents_[static_cast<std::size_t>(j)];
                if (b.state != AgentState::Walking) continue;
                Vec3 diff = flat(a.position - b.position);
                float d2 = dot(diff, diff);
                float r = a.params.radius + b.params.radius;
                if (d2 > r * r) continue;
                float d = std::sqrt(d2);
                float overlap = r - d;
                if (d < 1e-4f) {
                    float side = static_cast<int>(i) < j ? 1.0f : -1.0f;
                    diff = Vec3{side, 0, 0};
                } else {
                    diff = diff * (1.0f / d);
                }
                push += diff * (overlap * 0.5f);
                weights += 1;
            }
            if (weights > 0) displacement[i] = push * (1.0f / weights);
        }
        for (std::size_t i = 0; i < agents_.size(); ++i)
            if (agents_[i].active && agents_[i].state == AgentState::Walking) agents_[i].position += displacement[i];
    }

    for (auto &a : agents_) {
        if (!a.active || a.state != AgentState::Walking) continue;
        const QueryFilter &f = filter(a.params.filter);
        if (a.corridor.movePosition(a.position, query_, f)) a.position = a.corridor.position();
        if (a.move == MoveState::Velocity || a.move == MoveState::None || a.move == MoveState::Failed) a.corridor.reset(a.corridor.first(), a.position);
    }

    for (auto &a : agents_) {
        if (!a.active || a.state != AgentState::OffMesh) continue;
        LinkTraversal &t = a.traversal;
        t.time += seconds;
        Vec3 before = a.position;
        if (t.time >= t.duration) {
            a.position = t.end;
            a.state = AgentState::Walking;
            Vec3 across = flat(t.end - t.start);
            a.velocity = clampLength(across * (1.0f / std::max(t.duration - t.approach, 1e-3f)), a.params.maxSpeed);
            a.corners.clear();
            continue;
        }
        if (t.time < t.approach) {
            a.position = lerp(t.from, t.start, t.time / std::max(t.approach, 1e-3f));
        } else {
            float u = (t.time - t.approach) / std::max(t.duration - t.approach, 1e-3f);
            Vec3 p = lerp(t.start, t.end, u);
            if (t.kind == LinkKind::Jump) {
                float lift = std::max(0.5f, flatDistance(t.start, t.end) * 0.25f) + std::max(0.0f, t.end.y - t.start.y);
                p.y = t.start.y + (t.end.y - t.start.y) * u + 4 * lift * u * (1 - u);
            } else if (t.kind == LinkKind::Ladder) {
                float climb = std::clamp(u * 1.25f, 0.0f, 1.0f);
                float slide = std::clamp((u - 0.8f) * 5, 0.0f, 1.0f);
                p = Vec3{t.start.x + (t.end.x - t.start.x) * slide, t.start.y + (t.end.y - t.start.y) * climb, t.start.z + (t.end.z - t.start.z) * slide};
            }
            a.position = p;
        }
        a.velocity = (a.position - before) * (1.0f / seconds);
    }
}

}
