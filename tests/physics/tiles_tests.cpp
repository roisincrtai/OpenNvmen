#include "../check.hpp"
#include "physics/tiles.hpp"

#include <cmath>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

TileGrid floorGrid() {
    TileGrid grid(20, 10, 1);
    for (int c = 0; c < 20; ++c) grid.set(c, 0, Cell::Solid);
    return grid;
}

void cells() {
    TileGrid grid(4, 3, 2);
    check(grid.at(1, 1) == Cell::Empty, "a new grid is empty");
    grid.set(1, 1, Cell::Solid);
    check(grid.at(1, 1) == Cell::Solid && grid.atPoint({2.5f, 3.9f}) == Cell::Solid, "a cell is found by its point");
    check(grid.at(-1, 0) == Cell::Solid && grid.at(4, 0) == Cell::Solid, "the left and right edges of the grid are walls");
    check(grid.at(0, -1) == Cell::Empty && grid.at(0, 3) == Cell::Empty, "below and above the grid is open");
    Box2 b = grid.cellBox(1, 1);
    check(b.low.x == 2 && b.low.y == 2 && b.high.x == 4 && b.high.y == 4, "a cell's box spans its size");
    check(grid.blocked({{2.5f, 2.5f}, {3, 3}}) && !grid.blocked({{0.1f, 0.1f}, {1.9f, 1.9f}}), "a box is blocked only by solid cells");
    grid.set(0, 0, Cell::Hazard);
    check(grid.hazardous({{0.5f, 0.5f}, {1, 1}}) && !grid.hazardous({{2.5f, 0.5f}, {3, 1}}), "hazard cells are found");
}

void falling() {
    TileGrid grid = floorGrid();
    Body2 body;
    body.position = {5.5f, 3};
    Contact2 c = move(body, {0, -5}, grid, {});
    check(c.ground && std::fabs(body.position.y - 1) < 1e-4f, "a body falling onto the floor stops on its top");
    Contact2 still = move(body, {0, 0}, grid, {});
    check(still.ground, "a body resting on the floor is grounded");
    Body2 fast;
    fast.position = {8.5f, 9};
    Contact2 f = move(fast, {0, -30}, grid, {});
    check(f.ground && std::fabs(fast.position.y - 1) < 1e-4f, "a fast fall does not tunnel through a one-tile floor");
}

void walls() {
    TileGrid grid = floorGrid();
    for (int r = 1; r < 5; ++r) grid.set(10, r, Cell::Solid);
    Body2 body;
    body.position = {8.5f, 1};
    Contact2 c = move(body, {3, 0}, grid, {});
    check(c.right && body.position.x < 10 - body.half.x + 1e-3f && body.position.x > 9.6f, "a wall stops a body moving right");
    Contact2 back = move(body, {-1, 0}, grid, {});
    check(!back.left && std::fabs(body.position.x - (10 - body.half.x - 1.001f)) < 1e-2f, "a body moves freely away from a wall");
    grid.set(5, 3, Cell::Solid);
    Body2 jumper;
    jumper.position = {5.5f, 1};
    Contact2 head = move(jumper, {0, 2}, grid, {});
    check(head.ceiling && head.ceilingColumn == 5 && head.ceilingRow == 3, "a body jumping into a block reports the block it hit");
    check(jumper.position.y + jumper.half.y * 2 <= 3 + 1e-4f, "the ceiling holds the head below it");
}

void oneWay() {
    TileGrid grid = floorGrid();
    for (int c = 3; c < 7; ++c) grid.set(c, 3, Cell::OneWay);
    Body2 body;
    body.position = {4.5f, 1};
    Contact2 up = move(body, {0, 4}, grid, {});
    check(!up.ceiling && body.position.y > 4.9f, "a body passes up through a one-way platform");
    Contact2 down = move(body, {0, -3}, grid, {});
    check(down.ground && std::fabs(body.position.y - 4) < 1e-4f, "a body falling onto a one-way platform lands on it");
    MoveOptions drop;
    drop.dropThrough = true;
    move(body, {0, -0.5f}, grid, {}, drop);
    Contact2 through = move(body, {0, -3}, grid, {});
    check(through.ground && std::fabs(body.position.y - 1) < 1e-4f, "a body that drops through a one-way platform falls to the floor");
}

void solids() {
    TileGrid grid = floorGrid();
    std::vector<Solid2> list;
    list.push_back({{{3, 2}, {6, 2.5f}}, {2, 0}, true, true});
    list.push_back({{{12, 1}, {13, 2}}, {}, false, true});
    Body2 body;
    body.position = {4.5f, 4};
    Contact2 land = move(body, {0, -3}, grid, list);
    check(land.ground && land.carrier == 0 && std::fabs(body.position.y - 2.5f) < 1e-4f, "a body lands on a moving platform and knows its carrier");
    int on = standingOn(body, grid, list, nullptr);
    check(on == 0, "a body standing on a platform finds it below its feet");
    Body2 walker;
    walker.position = {10.5f, 1};
    Contact2 bump = move(walker, {3, 0}, grid, list);
    check(bump.right && walker.position.x < 12, "a solid box stops a body like a wall");
    list[1].enabled = false;
    Body2 free;
    free.position = {10.5f, 1};
    Contact2 pass = move(free, {3, 0}, grid, list);
    check(!pass.right && free.position.x > 13, "a disabled solid is ignored");
}

void hazards() {
    TileGrid grid = floorGrid();
    grid.set(6, 1, Cell::Hazard);
    Body2 body;
    body.position = {4.5f, 1};
    Contact2 safe = move(body, {0.5f, 0}, grid, {});
    check(!safe.hazard, "a body away from thorns is safe");
    Contact2 hurt = move(body, {1.5f, 0}, grid, {});
    check(hurt.hazard, "a body walking into thorns touches a hazard");
}

}

int main() {
    cells();
    falling();
    walls();
    oneWay();
    solids();
    hazards();
    return numen::testing::finish("physics tiles");
}
