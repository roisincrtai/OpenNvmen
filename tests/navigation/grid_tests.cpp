#include "../check.hpp"
#include "grid.hpp"

#include <cmath>
#include <cstdint>
#include <string>

using namespace numen;
using namespace numen::navigation;
using numen::testing::check;

namespace {

bool legal(const Grid &grid, const std::vector<GridPoint> &cells) {
    for (std::size_t i = 1; i < cells.size(); ++i) {
        int dx = cells[i].x - cells[i - 1].x, dy = cells[i].y - cells[i - 1].y;
        if (std::abs(dx) > 1 || std::abs(dy) > 1 || (dx == 0 && dy == 0)) return false;
        if (!grid.canMove(cells[i - 1].x, cells[i - 1].y, dx, dy)) return false;
    }
    return true;
}

float walk(const Grid &grid, const std::vector<GridPoint> &cells) {
    float total = 0;
    for (std::size_t i = 1; i < cells.size(); ++i) total += grid.stepCost(cells[i - 1].x, cells[i - 1].y, cells[i].x - cells[i - 1].x, cells[i].y - cells[i - 1].y);
    return total;
}

void open() {
    Grid grid(20, 20);
    GridPath a = findPath(grid, {0, 0}, {19, 19});
    check(a.found && std::fabs(a.cost - 19 * std::sqrt(2.0f)) < 1e-3f, "A* crosses an open grid on the diagonal");
    check(a.cells.size() == 20 && legal(grid, a.cells), "the A* path is a chain of legal moves");
    GridPath j = jumpPointSearch(grid, {0, 0}, {19, 19});
    check(j.found && std::fabs(j.cost - a.cost) < 1e-3f && legal(grid, j.cells) && j.cells.size() == 20, "jump point search finds the same path");
    GridPath side = jumpPointSearch(grid, {2, 3}, {17, 9});
    GridPath sideA = findPath(grid, {2, 3}, {17, 9});
    check(side.expanded < sideA.expanded, "jump point search expands fewer cells than A*");
    check(!findPath(grid, {0, 0}, {25, 3}).found, "a goal outside the grid is not found");
}

void randomGrids() {
    std::uint32_t state = 12345;
    auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    };
    int agree = 0, total = 0, legalPaths = 0, matchesWalk = 0;
    for (int trial = 0; trial < 60; ++trial) {
        Grid grid(40, 30);
        for (int y = 0; y < 30; ++y)
            for (int x = 0; x < 40; ++x)
                if (next() % 100 < 28) grid.setBlocked(x, y);
        GridPoint s{static_cast<int>(next() % 40), static_cast<int>(next() % 30)};
        GridPoint g{static_cast<int>(next() % 40), static_cast<int>(next() % 30)};
        grid.setBlocked(s.x, s.y, false);
        grid.setBlocked(g.x, g.y, false);
        GridPath a = findPath(grid, s, g), j = jumpPointSearch(grid, s, g);
        ++total;
        if (a.found == j.found && (!a.found || std::fabs(a.cost - j.cost) < 1e-3f)) ++agree;
        if (!j.found || (legal(grid, j.cells) && j.cells.front() == s && j.cells.back() == g)) ++legalPaths;
        if (!a.found || std::fabs(walk(grid, a.cells) - a.cost) < 1e-3f) ++matchesWalk;
    }
    check(agree == total, "jump point search agrees with A* on " + std::to_string(agree) + " of " + std::to_string(total) + " random grids");
    check(legalPaths == total, "every jump point path expands to legal moves from start to goal");
    check(matchesWalk == total, "every A* cost is the cost of walking its cells");
}

void rules() {
    Grid wall(10, 10);
    for (int y = 0; y < 10; ++y)
        if (y != 7) wall.setBlocked(5, y);
    GridPath through = findPath(wall, {1, 1}, {8, 1});
    bool gap = false;
    for (auto c : through.cells)
        if (c.x == 5) gap = c.y == 7;
    check(through.found && gap, "the path goes through the gap in a wall");

    Grid mud(20, 5);
    mud.fill(5, 0, 14, 3, 6);
    GridPath dry = findPath(mud, {0, 1}, {19, 1});
    bool wet = false;
    for (auto c : dry.cells)
        if (c.x >= 5 && c.x <= 14 && c.y <= 3) wet = true;
    check(dry.found && !wet, "a path keeps off costly cells when going round is cheaper");
    check(!mud.uniform() && std::fabs(jumpPointSearch(mud, {0, 1}, {19, 1}).cost - dry.cost) < 1e-3f, "jump point search falls back to A* on weighted grids");

    Grid four(10, 10);
    four.diagonal = DiagonalMoves::Never;
    GridPath manhattan = findPath(four, {0, 0}, {6, 4});
    check(manhattan.found && std::fabs(manhattan.cost - 10) < 1e-4f && legal(four, manhattan.cells), "without diagonals the cost is the Manhattan distance");

    Grid corner(3, 3);
    corner.setBlocked(1, 0);
    corner.setBlocked(0, 1);
    check(!findPath(corner, {0, 0}, {1, 1}).found, "no corner cutting forbids squeezing between two blocked cells");
    corner.diagonal = DiagonalMoves::Always;
    check(findPath(corner, {0, 0}, {1, 1}).found, "allowing corner cutting lets the diagonal through");
}

void sight() {
    Grid grid(20, 20);
    check(lineOfSight(grid, {0, 0}, {19, 7}), "an open grid has clear lines of sight");
    grid.setBlocked(10, 3);
    check(!lineOfSight(grid, {0, 0}, {19, 6}), "a blocked cell on the line hides the far end");
    Grid open(20, 20);
    GridPath p = findPath(open, {0, 0}, {19, 7});
    auto smooth = smoothPath(open, p.cells);
    check(smooth.size() == 2 && smooth.front() == p.cells.front() && smooth.back() == p.cells.back(), "smoothing an open path leaves a straight line");
    for (int y = 0; y < 15; ++y) open.setBlocked(10, y);
    p = findPath(open, {0, 0}, {19, 0});
    smooth = smoothPath(open, p.cells);
    bool clear = true;
    for (std::size_t i = 1; i < smooth.size(); ++i)
        if (!lineOfSight(open, smooth[i - 1], smooth[i])) clear = false;
    check(smooth.size() >= 3 && smooth.size() < p.cells.size() && clear, "smoothing round a wall keeps only the turns, each in sight of the next");
}

void flow() {
    Grid grid(30, 30);
    for (int y = 0; y < 25; ++y) grid.setBlocked(15, y);
    grid.fill(20, 20, 29, 20, INFINITY);
    grid.fill(20, 20, 20, 29, INFINITY);
    FlowField field;
    field.build(grid, {{25, 2}});
    check(field.distance(25, 2) == 0 && field.reachable(2, 2), "the goal has distance zero and the far side is reachable");
    check(!field.reachable(25, 25), "a walled-off corner is unreachable");
    check(std::fabs(field.distance(2, 2) - findPath(grid, {2, 2}, {25, 2}).cost) < 1e-3f, "the field's distance equals the A* path cost");
    bool arrives = true;
    for (int y = 0; y < 30; y += 3) {
        for (int x = 0; x < 30; x += 3) {
            if (!field.reachable(x, y)) continue;
            GridPoint c{x, y};
            float cost = 0;
            for (int step = 0; step < 900 && !(c == GridPoint{25, 2}); ++step) {
                GridPoint n = field.next(c.x, c.y);
                cost += grid.stepCost(c.x, c.y, n.x - c.x, n.y - c.y);
                c = n;
            }
            if (!(c == GridPoint{25, 2}) || std::fabs(cost - field.distance(x, y)) > 1e-3f) arrives = false;
        }
    }
    check(arrives, "following the field from any reachable cell walks the shortest way to the goal");
    Vec2 d = field.direction(5, 28);
    check(std::fabs(length(d) - 1) < 1e-5f, "directions are unit vectors");
    Vec2 s = field.sample({25.5f, 10.5f});
    check(s.y < -0.9f, "a sampled direction in the open points toward the goal");
    FlowField both;
    both.build(grid, {{2, 2}, {25, 2}});
    check(both.distance(3, 2) < 2 && both.distance(24, 2) < 2, "a field can lead to the nearest of several goals");
}

void graph() {
    Graph g;
    int a = g.addNode({0, 0, 0}), b = g.addNode({10, 0, 0}), c = g.addNode({10, 0, 10}), d = g.addNode({0, 0, 10}), e = g.addNode({5, 0, 5});
    g.addEdge(a, b);
    g.addEdge(b, c);
    g.addEdge(c, d);
    g.addEdge(d, a);
    g.addEdge(a, e);
    g.addEdge(e, c);
    GraphPath p = g.findPath(a, c);
    check(p.found && p.nodes == std::vector<int>{a, e, c} && std::fabs(p.cost - 2 * std::sqrt(50.0f)) < 1e-3f, "the graph path takes the diagonal");
    g.setEnabled(e, false);
    p = g.findPath(a, c);
    check(p.found && p.nodes.size() == 3 && std::fabs(p.cost - 20) < 1e-3f, "a disabled node is walked round");
    auto dist = g.distances(a);
    check(std::fabs(dist[static_cast<std::size_t>(c)] - 20) < 1e-3f && std::isinf(dist[static_cast<std::size_t>(e)]), "Dijkstra gives the same distances and skips disabled nodes");
    int f = g.addNode({20, 0, 0});
    g.addEdge(b, f, 5, false);
    check(g.findPath(a, f).found && !g.findPath(f, a).found, "one-way edges lead one way");
    check(std::fabs(g.findPath(a, f).cost - 15) < 1e-3f, "an edge can carry its own cost");
    check(g.nearest({9, 0, 1}) == b, "the nearest enabled node is found");
    check(g.removeEdge(b, f) && !g.findPath(a, f).found, "a removed edge is no longer walked");
}

}

int main() {
    open();
    randomGrids();
    rules();
    sight();
    flow();
    graph();
    return numen::testing::finish("numen.navigation.grid");
}
