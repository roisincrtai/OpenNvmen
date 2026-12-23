#pragma once

#include "core/math.hpp"

#include <cstdint>
#include <vector>

namespace numen::physics {

enum class Cell : std::uint8_t { Empty, Solid, OneWay, Hazard };

struct Box2 {
    Vec2 low;
    Vec2 high;

    Vec2 centre() const { return (low + high) * 0.5f; }
    Vec2 half() const { return (high - low) * 0.5f; }
    bool overlaps(const Box2 &o) const { return low.x < o.high.x && high.x > o.low.x && low.y < o.high.y && high.y > o.low.y; }
    bool contains(Vec2 p) const { return p.x >= low.x && p.x <= high.x && p.y >= low.y && p.y <= high.y; }
    Box2 moved(Vec2 d) const { return {low + d, high + d}; }
};

class TileGrid {
public:
    TileGrid() = default;
    TileGrid(int columns, int rows, float size);

    int columns() const { return columns_; }
    int rows() const { return rows_; }
    float size() const { return size_; }
    Cell at(int column, int row) const;
    void set(int column, int row, Cell cell);
    Cell atPoint(Vec2 p) const;
    Box2 cellBox(int column, int row) const;
    bool hazardous(const Box2 &box) const;
    bool blocked(const Box2 &box) const;

private:
    int columns_ = 0;
    int rows_ = 0;
    float size_ = 1;
    std::vector<Cell> cells_;
};

struct Solid2 {
    Box2 box;
    Vec2 velocity;
    bool oneWay = false;
    bool enabled = true;
};

using Solids = std::vector<Solid2>;

struct Body2 {
    Vec2 position;
    Vec2 half{0.3f, 0.45f};
    Vec2 velocity;

    Box2 box() const { return {{position.x - half.x, position.y}, {position.x + half.x, position.y + half.y * 2}}; }
};

struct Contact2 {
    bool ground = false;
    bool ceiling = false;
    bool left = false;
    bool right = false;
    int carrier = -1;
    int ceilingSolid = -1;
    int ceilingColumn = -1;
    int ceilingRow = -1;
    bool hazard = false;
};

struct MoveOptions {
    bool dropThrough = false;
    float skin = 0.001f;
    float probe = 0.04f;
};

Contact2 move(Body2 &body, Vec2 delta, const TileGrid &grid, const std::vector<Solid2> &solids, const MoveOptions &options = {});
int standingOn(const Body2 &body, const TileGrid &grid, const std::vector<Solid2> &solids, bool *onGrid, const MoveOptions &options = {});

}
