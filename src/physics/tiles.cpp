#include "physics/tiles.hpp"

#include <algorithm>
#include <cmath>

namespace numen::physics {

TileGrid::TileGrid(int columns, int rows, float size)
    : columns_(std::max(columns, 0)), rows_(std::max(rows, 0)), size_(size), cells_(static_cast<std::size_t>(columns_) * rows_, Cell::Empty) {}

Cell TileGrid::at(int c, int r) const {
    if (c < 0 || c >= columns_) return Cell::Solid;
    if (r < 0 || r >= rows_) return Cell::Empty;
    return cells_[static_cast<std::size_t>(r) * columns_ + c];
}

void TileGrid::set(int c, int r, Cell cell) {
    if (c < 0 || r < 0 || c >= columns_ || r >= rows_) return;
    cells_[static_cast<std::size_t>(r) * columns_ + c] = cell;
}

Cell TileGrid::atPoint(Vec2 p) const {
    return at(static_cast<int>(std::floor(p.x / size_)), static_cast<int>(std::floor(p.y / size_)));
}

Box2 TileGrid::cellBox(int c, int r) const {
    float x = static_cast<float>(c) * size_, y = static_cast<float>(r) * size_;
    return {{x, y}, {x + size_, y + size_}};
}

namespace {

struct Range {
    int c0, c1, r0, r1;
};

Range cover(const TileGrid &grid, const Box2 &box) {
    float s = grid.size();
    return {static_cast<int>(std::floor(box.low.x / s)), static_cast<int>(std::floor((box.high.x - 1e-5f) / s)),
            static_cast<int>(std::floor(box.low.y / s)), static_cast<int>(std::floor((box.high.y - 1e-5f) / s))};
}

}

bool TileGrid::hazardous(const Box2 &box) const {
    Range k = cover(*this, box);
    for (int r = k.r0; r <= k.r1; ++r)
        for (int c = k.c0; c <= k.c1; ++c)
            if (at(c, r) == Cell::Hazard) return true;
    return false;
}

bool TileGrid::blocked(const Box2 &box) const {
    Range k = cover(*this, box);
    for (int r = k.r0; r <= k.r1; ++r)
        for (int c = k.c0; c <= k.c1; ++c)
            if (at(c, r) == Cell::Solid) return true;
    return false;
}

namespace {

void moveX(Body2 &body, float dx, const TileGrid &grid, const std::vector<Solid2> &solids, const MoveOptions &o, Contact2 &contact) {
    if (dx == 0) return;
    body.position.x += dx;
    Range k = cover(grid, body.box());
    for (int r = k.r0; r <= k.r1; ++r) {
        for (int c = k.c0; c <= k.c1; ++c) {
            if (grid.at(c, r) != Cell::Solid) continue;
            Box2 cell = grid.cellBox(c, r);
            if (!cell.overlaps(body.box())) continue;
            if (dx > 0) {
                body.position.x = cell.low.x - body.half.x - o.skin;
                contact.right = true;
            } else {
                body.position.x = cell.high.x + body.half.x + o.skin;
                contact.left = true;
            }
        }
    }
    for (const Solid2 &s : solids) {
        if (!s.enabled || s.oneWay || !s.box.overlaps(body.box())) continue;
        if (dx > 0) {
            body.position.x = s.box.low.x - body.half.x - o.skin;
            contact.right = true;
        } else {
            body.position.x = s.box.high.x + body.half.x + o.skin;
            contact.left = true;
        }
    }
}

void moveY(Body2 &body, float dy, const TileGrid &grid, const std::vector<Solid2> &solids, const MoveOptions &o, Contact2 &contact) {
    if (dy == 0) return;
    float before = body.position.y;
    body.position.y += dy;
    Range k = cover(grid, body.box());
    for (int r = k.r0; r <= k.r1; ++r) {
        for (int c = k.c0; c <= k.c1; ++c) {
            Cell cell = grid.at(c, r);
            if (cell != Cell::Solid && cell != Cell::OneWay) continue;
            Box2 b = grid.cellBox(c, r);
            if (!b.overlaps(body.box())) continue;
            if (dy < 0) {
                if (cell == Cell::OneWay && (o.dropThrough || before < b.high.y - o.skin * 4)) continue;
                body.position.y = b.high.y;
                contact.ground = true;
            } else if (cell == Cell::Solid) {
                body.position.y = b.low.y - body.half.y * 2 - o.skin;
                contact.ceiling = true;
                contact.ceilingColumn = c;
                contact.ceilingRow = r;
            }
        }
    }
    for (std::size_t i = 0; i < solids.size(); ++i) {
        const Solid2 &s = solids[i];
        if (!s.enabled || !s.box.overlaps(body.box())) continue;
        if (dy < 0) {
            float allowance = o.skin * 4 + std::max(0.0f, s.velocity.y) * 0.05f;
            if (s.oneWay && (o.dropThrough || before < s.box.high.y - allowance)) continue;
            body.position.y = s.box.high.y;
            contact.ground = true;
            contact.carrier = static_cast<int>(i);
        } else if (!s.oneWay) {
            body.position.y = s.box.low.y - body.half.y * 2 - o.skin;
            contact.ceiling = true;
            contact.ceilingSolid = static_cast<int>(i);
        }
    }
}

}

int standingOn(const Body2 &body, const TileGrid &grid, const std::vector<Solid2> &solids, bool *onGrid, const MoveOptions &o) {
    Box2 feet{{body.position.x - body.half.x + o.skin, body.position.y - o.probe}, {body.position.x + body.half.x - o.skin, body.position.y}};
    if (onGrid) *onGrid = false;
    Range k = cover(grid, feet);
    for (int r = k.r0; r <= k.r1; ++r) {
        for (int c = k.c0; c <= k.c1; ++c) {
            Cell cell = grid.at(c, r);
            if (cell != Cell::Solid && (cell != Cell::OneWay || o.dropThrough)) continue;
            Box2 b = grid.cellBox(c, r);
            if (body.position.y < b.high.y - o.skin * 4) continue;
            if (b.overlaps(feet) && onGrid) *onGrid = true;
        }
    }
    for (std::size_t i = 0; i < solids.size(); ++i) {
        const Solid2 &s = solids[i];
        if (!s.enabled || (s.oneWay && o.dropThrough)) continue;
        if (body.position.y < s.box.high.y - o.skin * 4) continue;
        if (s.box.overlaps(feet)) return static_cast<int>(i);
    }
    return -1;
}

Contact2 move(Body2 &body, Vec2 delta, const TileGrid &grid, const std::vector<Solid2> &solids, const MoveOptions &o) {
    Contact2 contact;
    float limit = std::max(0.05f, std::min({body.half.x, body.half.y, grid.size() * 0.5f}) * 0.9f);
    int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(delta.x), std::fabs(delta.y)) / limit)));
    Vec2 part = delta * (1.0f / static_cast<float>(steps));
    for (int i = 0; i < steps; ++i) {
        moveX(body, part.x, grid, solids, o, contact);
        moveY(body, part.y, grid, solids, o, contact);
        if (contact.ground && part.y < 0) part.y = 0;
        if (contact.ceiling && part.y > 0) part.y = 0;
        if ((contact.left && part.x < 0) || (contact.right && part.x > 0)) part.x = 0;
    }
    if (!contact.ground && delta.y <= 0) {
        bool onGrid = false;
        int carrier = standingOn(body, grid, solids, &onGrid, o);
        if (carrier >= 0 || onGrid) {
            contact.ground = true;
            contact.carrier = carrier;
        }
    }
    Box2 hurt{{body.position.x - body.half.x * 0.7f, body.position.y + 0.05f},
              {body.position.x + body.half.x * 0.7f, body.position.y + body.half.y * 1.6f}};
    contact.hazard = grid.hazardous(hurt);
    return contact;
}

}
