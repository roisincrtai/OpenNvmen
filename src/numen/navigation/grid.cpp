#include "grid.hpp"

#include <algorithm>
#include <cmath>
#include <queue>

namespace numen::navigation {

namespace {

constexpr float kRoot2 = 1.41421356237f;
constexpr int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
constexpr int kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};

struct Open {
    float f;
    float g;
    int index;
    bool operator>(const Open &o) const { return f > o.f || (f == o.f && g < o.g); }
};

using Heap = std::priority_queue<Open, std::vector<Open>, std::greater<Open>>;

int sign(int v) { return (v > 0) - (v < 0); }

float octile(int dx, int dy) {
    int a = std::abs(dx), b = std::abs(dy);
    return static_cast<float>(std::max(a, b) - std::min(a, b)) + kRoot2 * static_cast<float>(std::min(a, b));
}

std::vector<GridPoint> unwind(const std::vector<int> &parent, int goal, int width) {
    std::vector<GridPoint> out;
    for (int i = goal; i >= 0; i = parent[static_cast<std::size_t>(i)]) out.push_back({i % width, i / width});
    std::reverse(out.begin(), out.end());
    return out;
}

}

Grid::Grid(int width, int height, float cost)
    : width_(std::max(width, 0)), height_(std::max(height, 0)), costs_(static_cast<std::size_t>(width_) * height_, cost) {}

bool Grid::walkable(int x, int y) const {
    if (!inside(x, y)) return false;
    float c = costs_[static_cast<std::size_t>(y) * width_ + x];
    return c > 0 && std::isfinite(c);
}

float Grid::cost(int x, int y) const { return inside(x, y) ? costs_[static_cast<std::size_t>(y) * width_ + x] : INFINITY; }

void Grid::setCost(int x, int y, float cost) {
    if (inside(x, y)) costs_[static_cast<std::size_t>(y) * width_ + x] = cost;
}

void Grid::setBlocked(int x, int y, bool blocked) { setCost(x, y, blocked ? INFINITY : 1); }

void Grid::fill(int x0, int y0, int x1, int y1, float cost) {
    for (int y = std::max(0, std::min(y0, y1)); y <= std::min(height_ - 1, std::max(y0, y1)); ++y)
        for (int x = std::max(0, std::min(x0, x1)); x <= std::min(width_ - 1, std::max(x0, x1)); ++x) setCost(x, y, cost);
}

bool Grid::uniform() const {
    float seen = -1;
    for (float c : costs_) {
        if (!(c > 0 && std::isfinite(c))) continue;
        if (seen < 0) seen = c;
        else if (c != seen) return false;
    }
    return true;
}

float Grid::lowestCost() const {
    float lowest = INFINITY;
    for (float c : costs_)
        if (c > 0 && std::isfinite(c)) lowest = std::min(lowest, c);
    return std::isfinite(lowest) ? lowest : 1;
}

bool Grid::canMove(int x, int y, int dx, int dy) const {
    if (!walkable(x + dx, y + dy)) return false;
    if (dx == 0 || dy == 0) return true;
    switch (diagonal) {
    case DiagonalMoves::Never: return false;
    case DiagonalMoves::NoCornerCutting: return walkable(x + dx, y) && walkable(x, y + dy);
    case DiagonalMoves::Always: return true;
    }
    return false;
}

float Grid::stepCost(int x, int y, int dx, int dy) const { return cost(x + dx, y + dy) * (dx != 0 && dy != 0 ? kRoot2 : 1.0f); }

float Grid::heuristic(GridPoint a, GridPoint b) const {
    int dx = b.x - a.x, dy = b.y - a.y;
    float d = diagonal == DiagonalMoves::Never ? static_cast<float>(std::abs(dx) + std::abs(dy)) : octile(dx, dy);
    return d * lowestCost();
}

GridPath findPath(const Grid &grid, GridPoint start, GridPoint goal) {
    GridPath out;
    if (!grid.walkable(start.x, start.y) || !grid.walkable(goal.x, goal.y)) return out;
    int w = grid.width();
    std::size_t n = static_cast<std::size_t>(w) * grid.height();
    std::vector<float> g(n, INFINITY);
    std::vector<int> parent(n, -1);
    std::vector<bool> closed(n, false);
    int s = start.y * w + start.x, t = goal.y * w + goal.x;
    g[static_cast<std::size_t>(s)] = 0;
    Heap open;
    open.push({grid.heuristic(start, goal), 0, s});
    int moves = grid.diagonal == DiagonalMoves::Never ? 4 : 8;
    while (!open.empty()) {
        Open top = open.top();
        open.pop();
        if (closed[static_cast<std::size_t>(top.index)]) continue;
        closed[static_cast<std::size_t>(top.index)] = true;
        ++out.expanded;
        if (top.index == t) break;
        int x = top.index % w, y = top.index / w;
        for (int k = 0; k < moves; ++k) {
            if (!grid.canMove(x, y, kDx[k], kDy[k])) continue;
            int m = (y + kDy[k]) * w + x + kDx[k];
            if (closed[static_cast<std::size_t>(m)]) continue;
            float ng = g[static_cast<std::size_t>(top.index)] + grid.stepCost(x, y, kDx[k], kDy[k]);
            if (ng >= g[static_cast<std::size_t>(m)]) continue;
            g[static_cast<std::size_t>(m)] = ng;
            parent[static_cast<std::size_t>(m)] = top.index;
            open.push({ng + grid.heuristic({x + kDx[k], y + kDy[k]}, goal), ng, m});
        }
    }
    if (!std::isfinite(g[static_cast<std::size_t>(t)])) return out;
    out.found = true;
    out.cost = g[static_cast<std::size_t>(t)];
    out.cells = unwind(parent, t, w);
    return out;
}

GridPath jumpPointSearch(const Grid &grid, GridPoint start, GridPoint goal) {
    if (grid.diagonal != DiagonalMoves::NoCornerCutting || !grid.uniform()) return findPath(grid, start, goal);
    GridPath out;
    if (!grid.walkable(start.x, start.y) || !grid.walkable(goal.x, goal.y)) return out;
    int w = grid.width();
    std::size_t n = static_cast<std::size_t>(w) * grid.height();
    std::vector<float> g(n, INFINITY);
    std::vector<int> parent(n, -1);
    std::vector<bool> closed(n, false);
    float c = grid.lowestCost();
    auto free = [&](int x, int y) { return grid.walkable(x, y); };
    auto straight = [&](int x, int y, int dx, int dy) -> int {
        for (;;) {
            if (!grid.canMove(x, y, dx, dy)) return -1;
            x += dx;
            y += dy;
            if (x == goal.x && y == goal.y) return y * w + x;
            if (dx != 0) {
                if ((free(x, y - 1) && !free(x - dx, y - 1)) || (free(x, y + 1) && !free(x - dx, y + 1))) return y * w + x;
            } else {
                if ((free(x - 1, y) && !free(x - 1, y - dy)) || (free(x + 1, y) && !free(x + 1, y - dy))) return y * w + x;
            }
        }
    };
    auto jump = [&](int x, int y, int dx, int dy) -> int {
        if (dx == 0 || dy == 0) return straight(x, y, dx, dy);
        for (;;) {
            if (!grid.canMove(x, y, dx, dy)) return -1;
            x += dx;
            y += dy;
            if (x == goal.x && y == goal.y) return y * w + x;
            if (straight(x, y, dx, 0) >= 0 || straight(x, y, 0, dy) >= 0) return y * w + x;
        }
    };
    int s = start.y * w + start.x, t = goal.y * w + goal.x;
    g[static_cast<std::size_t>(s)] = 0;
    Heap open;
    open.push({octile(goal.x - start.x, goal.y - start.y) * c, 0, s});
    while (!open.empty()) {
        Open top = open.top();
        open.pop();
        if (closed[static_cast<std::size_t>(top.index)]) continue;
        closed[static_cast<std::size_t>(top.index)] = true;
        ++out.expanded;
        if (top.index == t) break;
        int x = top.index % w, y = top.index / w;
        int p = parent[static_cast<std::size_t>(top.index)];
        int dirs[8][2];
        int count = 0;
        auto add = [&](int ax, int ay) {
            dirs[count][0] = ax;
            dirs[count][1] = ay;
            ++count;
        };
        if (p < 0) {
            for (int k = 0; k < 8; ++k) add(kDx[k], kDy[k]);
        } else {
            int dx = sign(x - p % w), dy = sign(y - p / w);
            if (dx != 0 && dy != 0) {
                add(0, dy);
                add(dx, 0);
                add(dx, dy);
            } else if (dx != 0) {
                bool next = free(x + dx, y), up = free(x, y + 1), down = free(x, y - 1);
                if (next) {
                    add(dx, 0);
                    if (up) add(dx, 1);
                    if (down) add(dx, -1);
                }
                if (up) add(0, 1);
                if (down) add(0, -1);
            } else {
                bool next = free(x, y + dy), right = free(x + 1, y), left = free(x - 1, y);
                if (next) {
                    add(0, dy);
                    if (right) add(1, dy);
                    if (left) add(-1, dy);
                }
                if (right) add(1, 0);
                if (left) add(-1, 0);
            }
        }
        for (int k = 0; k < count; ++k) {
            int j = jump(x, y, dirs[k][0], dirs[k][1]);
            if (j < 0 || closed[static_cast<std::size_t>(j)]) continue;
            int jx = j % w, jy = j / w;
            float ng = g[static_cast<std::size_t>(top.index)] + octile(jx - x, jy - y) * c;
            if (ng >= g[static_cast<std::size_t>(j)]) continue;
            g[static_cast<std::size_t>(j)] = ng;
            parent[static_cast<std::size_t>(j)] = top.index;
            open.push({ng + octile(goal.x - jx, goal.y - jy) * c, ng, j});
        }
    }
    if (!std::isfinite(g[static_cast<std::size_t>(t)])) return out;
    out.found = true;
    out.cost = g[static_cast<std::size_t>(t)];
    auto points = unwind(parent, t, w);
    out.cells.push_back(points.front());
    for (std::size_t i = 1; i < points.size(); ++i) {
        GridPoint a = points[i - 1], b = points[i];
        int dx = sign(b.x - a.x), dy = sign(b.y - a.y);
        while (!(a == b)) {
            a.x += dx;
            a.y += dy;
            out.cells.push_back(a);
        }
    }
    return out;
}

bool lineOfSight(const Grid &grid, GridPoint a, GridPoint b) {
    if (!grid.walkable(a.x, a.y) || !grid.walkable(b.x, b.y)) return false;
    int dx = b.x - a.x, dy = b.y - a.y;
    int nx = std::abs(dx), ny = std::abs(dy), sx = sign(dx), sy = sign(dy);
    int x = a.x, y = a.y;
    for (int ix = 0, iy = 0; ix < nx || iy < ny;) {
        long long decision = static_cast<long long>(1 + 2 * ix) * ny - static_cast<long long>(1 + 2 * iy) * nx;
        if (decision == 0) {
            if (grid.diagonal != DiagonalMoves::Always && (!grid.walkable(x + sx, y) || !grid.walkable(x, y + sy))) return false;
            x += sx;
            y += sy;
            ++ix;
            ++iy;
        } else if (decision < 0) {
            x += sx;
            ++ix;
        } else {
            y += sy;
            ++iy;
        }
        if (!grid.walkable(x, y)) return false;
    }
    return true;
}

std::vector<GridPoint> smoothPath(const Grid &grid, const std::vector<GridPoint> &path) {
    if (path.size() <= 2) return path;
    std::vector<GridPoint> out{path.front()};
    std::size_t anchor = 0;
    while (anchor + 1 < path.size()) {
        std::size_t far = anchor + 1;
        for (std::size_t j = path.size() - 1; j > anchor + 1; --j) {
            if (lineOfSight(grid, path[anchor], path[j])) {
                far = j;
                break;
            }
        }
        out.push_back(path[far]);
        anchor = far;
    }
    return out;
}

void FlowField::build(const Grid &grid, const std::vector<GridPoint> &goals) {
    width_ = grid.width();
    height_ = grid.height();
    std::size_t n = static_cast<std::size_t>(width_) * height_;
    distances_.assign(n, INFINITY);
    next_.assign(n, -1);
    Heap open;
    for (auto goal : goals) {
        if (!grid.walkable(goal.x, goal.y)) continue;
        int i = goal.y * width_ + goal.x;
        distances_[static_cast<std::size_t>(i)] = 0;
        next_[static_cast<std::size_t>(i)] = i;
        open.push({0, 0, i});
    }
    std::vector<bool> closed(n, false);
    int moves = grid.diagonal == DiagonalMoves::Never ? 4 : 8;
    while (!open.empty()) {
        Open top = open.top();
        open.pop();
        if (closed[static_cast<std::size_t>(top.index)]) continue;
        closed[static_cast<std::size_t>(top.index)] = true;
        int x = top.index % width_, y = top.index / width_;
        for (int k = 0; k < moves; ++k) {
            int mx = x + kDx[k], my = y + kDy[k];
            if (!grid.walkable(mx, my) || !grid.canMove(mx, my, -kDx[k], -kDy[k])) continue;
            int m = my * width_ + mx;
            float d = distances_[static_cast<std::size_t>(top.index)] + grid.stepCost(mx, my, -kDx[k], -kDy[k]);
            if (d >= distances_[static_cast<std::size_t>(m)]) continue;
            distances_[static_cast<std::size_t>(m)] = d;
            next_[static_cast<std::size_t>(m)] = top.index;
            open.push({d, d, m});
        }
    }
}

bool FlowField::reachable(int x, int y) const {
    return x >= 0 && y >= 0 && x < width_ && y < height_ && std::isfinite(distances_[static_cast<std::size_t>(y) * width_ + x]);
}

float FlowField::distance(int x, int y) const { return reachable(x, y) ? distances_[static_cast<std::size_t>(y) * width_ + x] : INFINITY; }

GridPoint FlowField::next(int x, int y) const {
    if (!reachable(x, y)) return {x, y};
    int i = next_[static_cast<std::size_t>(y) * width_ + x];
    return {i % width_, i / width_};
}

Vec2 FlowField::direction(int x, int y) const {
    GridPoint n = next(x, y);
    float dx = static_cast<float>(n.x - x), dy = static_cast<float>(n.y - y);
    float l = std::sqrt(dx * dx + dy * dy);
    return l > 0 ? Vec2{dx / l, dy / l} : Vec2{};
}

Vec2 FlowField::sample(Vec2 position) const {
    float fx = position.x - 0.5f, fy = position.y - 0.5f;
    int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
    float tx = fx - static_cast<float>(ix), ty = fy - static_cast<float>(iy);
    Vec2 sum;
    float weight = 0;
    for (int k = 0; k < 4; ++k) {
        int x = ix + (k & 1), y = iy + (k >> 1);
        if (!reachable(x, y)) continue;
        float w = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
        sum = sum + direction(x, y) * w;
        weight += w;
    }
    if (weight <= 0) return direction(static_cast<int>(std::floor(position.x)), static_cast<int>(std::floor(position.y)));
    float l = length(sum);
    return l > 1e-6f ? Vec2{sum.x / l, sum.y / l} : Vec2{};
}

int Graph::addNode(Vec3 position) {
    positions_.push_back(position);
    edges_.emplace_back();
    enabled_.push_back(true);
    return static_cast<int>(positions_.size()) - 1;
}

void Graph::addEdge(int a, int b, float cost, bool bothWays) {
    if (a < 0 || b < 0 || static_cast<std::size_t>(a) >= size() || static_cast<std::size_t>(b) >= size()) return;
    float c = cost >= 0 ? cost : length(position(b) - position(a));
    edges_[static_cast<std::size_t>(a)].push_back({b, c});
    if (bothWays) edges_[static_cast<std::size_t>(b)].push_back({a, c});
}

bool Graph::removeEdge(int a, int b) {
    if (a < 0 || static_cast<std::size_t>(a) >= size()) return false;
    auto &list = edges_[static_cast<std::size_t>(a)];
    auto before = list.size();
    list.erase(std::remove_if(list.begin(), list.end(), [b](const Edge &e) { return e.to == b; }), list.end());
    return list.size() != before;
}

void Graph::setEnabled(int node, bool enabled) {
    if (node >= 0 && static_cast<std::size_t>(node) < size()) enabled_[static_cast<std::size_t>(node)] = enabled;
}

bool Graph::enabled(int node) const { return node >= 0 && static_cast<std::size_t>(node) < size() && enabled_[static_cast<std::size_t>(node)]; }

int Graph::nearest(Vec3 point) const {
    int best = -1;
    float bestDistance = INFINITY;
    for (std::size_t i = 0; i < size(); ++i) {
        if (!enabled_[i]) continue;
        Vec3 d = positions_[i] - point;
        float dd = dot(d, d);
        if (dd < bestDistance) {
            bestDistance = dd;
            best = static_cast<int>(i);
        }
    }
    return best;
}

GraphPath Graph::findPath(int start, int goal, float heuristicScale) const {
    GraphPath out;
    if (!enabled(start) || !enabled(goal)) return out;
    std::vector<float> g(size(), INFINITY);
    std::vector<int> parent(size(), -1);
    std::vector<bool> closed(size(), false);
    Vec3 target = position(goal);
    Heap open;
    g[static_cast<std::size_t>(start)] = 0;
    open.push({length(target - position(start)) * heuristicScale, 0, start});
    while (!open.empty()) {
        Open top = open.top();
        open.pop();
        if (closed[static_cast<std::size_t>(top.index)]) continue;
        closed[static_cast<std::size_t>(top.index)] = true;
        if (top.index == goal) break;
        for (const auto &e : edges_[static_cast<std::size_t>(top.index)]) {
            if (!enabled_[static_cast<std::size_t>(e.to)] || closed[static_cast<std::size_t>(e.to)]) continue;
            float ng = g[static_cast<std::size_t>(top.index)] + e.cost;
            if (ng >= g[static_cast<std::size_t>(e.to)]) continue;
            g[static_cast<std::size_t>(e.to)] = ng;
            parent[static_cast<std::size_t>(e.to)] = top.index;
            open.push({ng + length(target - position(e.to)) * heuristicScale, ng, e.to});
        }
    }
    if (!std::isfinite(g[static_cast<std::size_t>(goal)])) return out;
    out.found = true;
    out.cost = g[static_cast<std::size_t>(goal)];
    for (int i = goal; i >= 0; i = parent[static_cast<std::size_t>(i)]) out.nodes.push_back(i);
    std::reverse(out.nodes.begin(), out.nodes.end());
    return out;
}

std::vector<float> Graph::distances(int source) const {
    std::vector<float> d(size(), INFINITY);
    if (!enabled(source)) return d;
    Heap open;
    d[static_cast<std::size_t>(source)] = 0;
    open.push({0, 0, source});
    while (!open.empty()) {
        Open top = open.top();
        open.pop();
        if (top.f > d[static_cast<std::size_t>(top.index)]) continue;
        for (const auto &e : edges_[static_cast<std::size_t>(top.index)]) {
            if (!enabled_[static_cast<std::size_t>(e.to)]) continue;
            float nd = top.f + e.cost;
            if (nd >= d[static_cast<std::size_t>(e.to)]) continue;
            d[static_cast<std::size_t>(e.to)] = nd;
            open.push({nd, nd, e.to});
        }
    }
    return d;
}

}
