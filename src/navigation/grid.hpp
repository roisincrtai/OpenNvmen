#pragma once

#include "math.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace numen::navigation {

struct GridPoint {
    int x = 0;
    int y = 0;
    constexpr bool operator==(const GridPoint &) const = default;
};

enum class DiagonalMoves : std::uint8_t { Never, NoCornerCutting, Always };

class Grid {
public:
    Grid() = default;
    Grid(int width, int height, float cost = 1);

    int width() const { return width_; }
    int height() const { return height_; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }
    bool walkable(int x, int y) const;
    float cost(int x, int y) const;
    void setCost(int x, int y, float cost);
    void setBlocked(int x, int y, bool blocked = true);
    void fill(int x0, int y0, int x1, int y1, float cost);
    bool uniform() const;
    float lowestCost() const;
    bool canMove(int x, int y, int dx, int dy) const;
    float stepCost(int x, int y, int dx, int dy) const;
    float heuristic(GridPoint a, GridPoint b) const;

    DiagonalMoves diagonal = DiagonalMoves::NoCornerCutting;

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<float> costs_;
};

struct GridPath {
    std::vector<GridPoint> cells;
    float cost = 0;
    bool found = false;
    std::size_t expanded = 0;
};

GridPath findPath(const Grid &grid, GridPoint start, GridPoint goal);
GridPath jumpPointSearch(const Grid &grid, GridPoint start, GridPoint goal);
bool lineOfSight(const Grid &grid, GridPoint a, GridPoint b);
std::vector<GridPoint> smoothPath(const Grid &grid, const std::vector<GridPoint> &path);

class FlowField {
public:
    void build(const Grid &grid, const std::vector<GridPoint> &goals);
    int width() const { return width_; }
    int height() const { return height_; }
    bool reachable(int x, int y) const;
    float distance(int x, int y) const;
    GridPoint next(int x, int y) const;
    Vec2 direction(int x, int y) const;
    Vec2 sample(Vec2 position) const;

private:
    int width_ = 0;
    int height_ = 0;
    std::vector<float> distances_;
    std::vector<int> next_;
};

struct GraphPath {
    std::vector<int> nodes;
    float cost = 0;
    bool found = false;
};

class Graph {
public:
    int addNode(Vec3 position);
    void addEdge(int a, int b, float cost = -1, bool bothWays = true);
    bool removeEdge(int a, int b);
    void setEnabled(int node, bool enabled);
    bool enabled(int node) const;
    std::size_t size() const { return positions_.size(); }
    Vec3 position(int node) const { return positions_[static_cast<std::size_t>(node)]; }
    int nearest(Vec3 point) const;
    GraphPath findPath(int start, int goal, float heuristicScale = 1) const;
    std::vector<float> distances(int source) const;

private:
    struct Edge {
        int to;
        float cost;
    };
    std::vector<Vec3> positions_;
    std::vector<std::vector<Edge>> edges_;
    std::vector<bool> enabled_;
};

}
