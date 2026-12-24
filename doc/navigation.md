# Navigation

The navigation module, `numen_navigation` in `src/numen/navigation`, moves agents through a world: steering behaviours, navigation meshes built from level geometry, path queries on them, crowds of agents that avoid each other, grid and graph path search for 2D games, and behaviour trees, utility selection and state machines for deciding what to do. It depends only on `numen_core` and the standard library. Units are metres and seconds, Y is up.

## Steering

`steering.hpp` has the classic steering behaviours on a point-mass `Agent` (position, velocity, top speed and force, mass): seek, flee, arrive, pursue and evade with prediction, wander from a seeded smooth noise, separation, containment in a sphere, obstacle avoidance, formation slots and holding them, threat and sight cones, intercept aiming for projectiles, integration with force and speed limits, and banking into turns. Swift imports it as `NumenNavigation`.

## Navigation meshes

`navmesh.hpp` builds a navigation mesh, a set of convex polygons that cover the floor an agent of a given radius, height and climb can stand on. Swift imports it as `NumenNavMesh`.

### Input

`Geometry` collects triangles with an area id each (`kAreaGround` by default). A triangle's upper side is the one its normal `cross(b - a, c - a)` points to; only triangles facing up within the slope limit are walkable, so ceilings and walls never are. It has helpers for single triangles, meshes, quads, boxes with outward faces, and heightfields laid out like the physics heightfield (`z * columns + x` samples, scaled by `scale`, two triangles a cell).

`BuildSettings`:

| Setting | Default | Meaning |
| --- | --- | --- |
| `cellSize` | 0.3 m | horizontal size of a voxel |
| `cellHeight` | 0.2 m | vertical size of a voxel |
| `agentRadius` | 0.6 m | the mesh keeps this far from walls and edges |
| `agentHeight` | 2 m | the least headroom to stand |
| `agentClimb` | 0.9 m | the highest step an agent walks up or down |
| `maxSlopeDegrees` | 45 | the steepest walkable surface |
| `minRegionCells` | 8 | islands smaller than this many cells are dropped |
| `maxEdgeError` | 0.4 m | how far a simplified wall may stray from the voxel outline |
| `maxEdgeLength` | 12 m | walls longer than this are split |
| `maxVerticesPerPolygon` | 6 | 3 to 6 |
| `tileSize` | 0 | 0 builds one tile over the geometry; otherwise the tile edge in metres |

### The build

`NavMeshBuilder` runs these steps for each tile, on the tile plus a border of `ceil(radius / cellSize) + 3` cells so that tiles meet cleanly:

1. **Voxelization.** Each triangle is clipped against the rows and then the columns of the grid; the clipped piece in each column gives a solid span from its lowest to its highest point, in cell-height units. Spans in a column that touch are merged; the merged span takes the area of the higher top, or the larger area when the two tops are within the climb height. A triangle steeper than the slope limit has no area.
2. **Filters.** An unwalkable span whose top is within climb height of a walkable span below it becomes walkable (kerbs, stair noses). A walkable span with a neighbour more than climb height lower, or with reachable neighbours spread more than climb height apart, is a ledge and is removed. A span with less than agent height of open space above is removed.
3. **Open cells.** The open space above every walkable span becomes a cell with a floor and a headroom. Each cell is joined to the cell in each of its four neighbouring columns whose floor is within climb height and whose shared headroom is at least agent height, so a column can hold several floors (a bridge over a road).
4. **Obstacles** mark the cells inside them unwalkable (see below).
5. **Erosion.** A two-pass chamfer distance transform (2 along an axis, 3 along a diagonal) measures each cell's distance from the nearest unwalkable or missing neighbour; cells closer than the agent radius are removed, so the mesh is the space an agent's centre may occupy.
6. **Area volumes** (`AreaVolume`: an outline in x and z, a height range and an area id) mark the cells inside them, for water, roads, mud or anything else that should cost more or less to cross.
7. **Regions.** The cells are partitioned into monotone regions: each row is swept in x, a run of joined cells becomes a sweep, and a sweep continues the region below it only when that region meets this row through this sweep alone. Each region therefore has one run per row and no holes. Cells in the tile border get a border region for each side. Islands of joined regions smaller than `minRegionCells` are dropped unless they reach the tile border.
8. **Contours.** Each region's outline is traced along cell edges, with each corner at the highest floor of the four cells around it and each edge labelled with the region on its other side. The outline keeps the corners where that label changes; walls (edges with nothing on the other side) are then refined by Douglas-Peucker to `maxEdgeError` and split where longer than `maxEdgeLength`. Edges between regions are never refined, so both regions see the same straight edge.
9. **Polygons.** Each contour is triangulated by ear clipping (the ear with the shortest diagonal first), and the triangles are merged greedily, longest shared edge first, into convex polygons of at most `maxVerticesPerPolygon` corners. Corners are welded across regions, and polygons that share an edge become neighbours. An edge on the tile boundary is marked as an outside edge with its side.
10. **Height samples.** The floor height of every cell is kept with the tile, so `NavMesh::height` follows hills and steps inside a large polygon instead of the flat plane through its corners.

`BuildStatistics` counts spans, cells, regions, contours and polygons.

### The mesh

`NavMesh` holds tiles in slots. A polygon is named by a `PolyRef`: the tile slot's salt (16 bits), the slot (24 bits) and the polygon (24 bits). Replacing or removing a tile bumps its salt, so old references stop being `valid`. Each polygon keeps its corners, its area id, its flags (`kFlagWalk` by default, `kFlagDisabled` to shut it), and links to its neighbours:

- **inside a tile**, from the shared edges;
- **between tiles**, by matching each outside edge with the outside edges of the tile beyond it that lie on the same line, overlap along it and are within climb height of each other; the link keeps the overlapping part of the edge as `low` and `high`, so a polygon edge can open onto several polygons;
- **off-mesh links** (below).

Queries on one polygon: `contains` (in x and z), `height` (from the height samples, choosing the floor nearest the polygon's plane), `closestPoint`, `centre`, `bounds`, `portal` (the left and right ends of the opening a link crosses, as seen moving through it), and `polygonsIn` a box.

### Off-mesh links

`OffMeshLink` joins two points that the mesh does not: a **jump** across a gap or down a ledge, a **ladder**, or a **door**. It has a radius within which its ends snap to the nearest polygon, a direction (one-way or both ways), an area id for its cost and flags. Each link is a two-corner connection polygon in a tile of its own, linked from the polygon at its start (and from its end when it goes both ways), so path search treats it like any other polygon. `setLinkOpen(id, false)` closes a door by setting `kFlagDisabled`; `linkAttached` says whether both ends found the mesh. Links are attached again whenever a tile changes.

### Tiles and runtime changes

With `tileSize` set, the builder sorts the triangles into tiles (with the border overlap) and `build()` builds every tile. `addObstacle` (an upright cylinder or a box), `moveObstacle`, `removeObstacle`, `addAreaVolume` and `removeAreaVolume` mark the tiles they touch, and `update(mesh, most)` rebuilds up to `most` of them (all when 0) and swaps them into the mesh, which links them to their neighbours again. Obstacles block only the mesh, not the geometry: a crate dropped on the floor makes a hole the size of the crate plus the agent radius.

```cpp
using namespace numen::navigation;
Geometry level;
level.addHeightfield(columns, rows, heights, origin, scale);
level.addBox({10, 1, 10}, {2, 1, 2});
BuildSettings settings;
settings.tileSize = 16;
NavMeshBuilder builder(settings, level);
NavMesh mesh = builder.build();
mesh.addLink({.start = {8.5f, 0, 5}, .end = {15.5f, -1, 5}, .bidirectional = false});
auto crate = builder.addObstacle(Obstacle::box({20, 0.5f, 20}, {0.5f, 0.5f, 0.5f}));
builder.update(mesh);
```

## Path queries

`query.hpp` (also in `NumenNavMesh`) has `NavQuery`, which answers questions about a `NavMesh`. A `QueryFilter` decides which polygons may be crossed (`include` and `exclude` flag masks; `kFlagDisabled` is excluded by default, which is what keeps closed doors shut) and what each of the 64 area ids costs per metre (1 by default).

- **`nearest(centre, halfExtents, filter)`** finds the closest point on the mesh inside a box. A point above a polygon is measured by its height above it less the climb height, so an agent standing on a floor finds that floor rather than a ledge beside it.
- **`findPath(start, end, startPosition, endPosition, filter, maxNodes)`** is A* over polygons. A node sits where the path enters its polygon, at the middle of the opening it came through; the cost of a step is its length times the area cost of the polygon it crosses, and the heuristic is the straight distance times the lowest area cost, so it never overestimates. Nodes reached again more cheaply are reopened. When the goal cannot be reached, or the node limit runs out, the path leads to the polygon closest to the goal and `complete` is false.
- **`straightPath(start, end, polygons, maxPoints)`** pulls the polygon path tight with the funnel algorithm: an apex and the left and right edges of a funnel are narrowed through each opening, and a corner is added where one side crosses the other. Off-mesh links split the path: the funnel runs to the link's start, the link is walked as a straight jump (its two ends are marked `kPathLinkStart` and `kPathLinkEnd`), and a new funnel starts at its end. The first and last points are marked `kPathStart` and `kPathEnd`. `path(start, end)` does nearest, A* and the funnel in one call.
- **`raycast(start, from, to, filter)`** walks along the mesh in a straight line, clipping the segment against each convex polygon to find the edge it leaves by and crossing to the polygon on the other side; it stops at the first wall, with the hit point, the wall's normal and the polygons crossed. It answers whether one agent can walk straight to another.
- **`moveAlongSurface(start, from, to, filter)`** moves a point toward a target over the polygons near the move; when the target is off the mesh the point stops at the closest point on a wall, so a moving agent slides along walls instead of leaving the mesh.
- **`walls`** and **`wallDistance`** list the wall segments around a point, for avoidance and for finding cover.
- **`randomPolygon`** and **`randomPoint`** pick a place on the mesh evenly by area, for wandering and spawning.

```cpp
NavQuery query(mesh);
QueryFilter careful;
constexpr std::uint8_t water = 5;
careful.setCost(water, 10);
auto route = query.path(agent, target, careful);
for (const PathPoint &p : route)
    if (p.flags & kPathLinkStart) startJump(p.position);
RaycastHit sight = query.raycast(query.nearest(agent, {1, 2, 1}).polygon, agent, enemy);
```

## Crowds

`crowd.hpp` (also in `NumenNavMesh`) moves many agents over a `NavMesh` at once. `Crowd::addAgent(position, params)` places an agent on the nearest polygon; `requestMove(id, target)` sends it to a point, `requestVelocity` drives it at a velocity (for a player-controlled character or a vehicle), `stop` halts it, and `setSteering` adds a velocity of the game's own each update, so any of the steering behaviours (wander, pursue, flee, formation slots) can be layered on top of path following; `steeringAgent(id)` gives the agent as a steering `Agent` to feed them. `update(seconds)` does, for every agent:

1. **Checks.** An agent whose polygon has gone (a tile was rebuilt) is placed on the mesh again; a target whose polygon has gone is found again; a corridor whose next twelve polygons are no longer valid or no longer pass the agent's filter (a door has shut) is planned again, and partial paths are tried again every second.
2. **Paths.** Up to `setPathBudget` agents (16 by default) get a new A* path each update, taken in turn so no agent waits for ever.
3. **Corridors.** Each agent keeps a `PathCorridor`, the list of polygons from where it stands to its target. Its next corners come from the funnel over the corridor; every update the corridor is shortened by a raycast toward the second corner (visibility), and every half second by a small A* over the next few polygons (topology), so agents cut corners that a moving crowd has opened and take better ways the path did not see. After moving, the corridor is moved with the agent along the surface, so an agent pushed off its path picks it up again.
4. **Neighbours** within the collision range (12 radii by default), at most ten, nearest first, from a spatial hash.
5. **Off-mesh links.** An agent within 2.25 radii of a link's start leaves the mesh and walks the link: a jump follows a parabola that clears both ends, a ladder climbs and then steps off, and a door is walked through. It lands on the polygon at the far end and goes on with its corridor.
6. **Desired velocity** toward the first corner, turned toward the second when `anticipateTurns` is set, slowed within two radii of the end, with separation from neighbours (which may turn the agent but not speed it up) and the game's steering added.
7. **Avoidance** by optimal reciprocal collision avoidance: each neighbour gives a half-plane of velocities that will not collide with it within `avoidanceHorizon` seconds, with each agent taking half the responsibility (all of it when the other is not avoiding or is on a link), and walls give half-planes along their faces that keep the agent from reaching them within `wallHorizon`. Only walls the agent's preferred velocity would reach, or that it is pressed against, count, and never by their end points, since path corners lie on wall ends and the agent must be free to round them at full speed. The velocity closest to the desired one that satisfies them all is found by a 2D linear program; when they cannot all be met, the velocity that breaks the agent constraints least is taken, walls staying hard.
8. **Integration** with the acceleration limit, then four rounds of pushing apart agents that still overlap, then the move along the surface.

Every agent has its own `CrowdAgentParams` (radius, height, top speed and acceleration, ranges, weights, which of the steps above it uses) and one of 16 query filters, so soldiers can avoid water that dogs swim through. The update is deterministic: the same calls give the same positions.

```cpp
Crowd crowd(mesh);
CrowdAgentParams villager;
villager.maxSpeed = 1.4f;
int id = crowd.addAgent(home, villager);
crowd.requestMove(id, market);
crowd.setSteering(id, wander(crowd.steeringAgent(id), seed, time, 0.5f, 0.3f) * 0.2f);
crowd.update(dt);
Vec3 at = crowd.agent(id)->position;
```

## Grids and graphs

`grid.hpp` (Swift module `NumenGrid`) is for worlds made of tiles, such as strategy maps, dungeons and puzzle boards, and for waypoint graphs.

A `Grid` holds a cost per cell: a positive cost is the price of stepping onto it, and zero or infinity blocks it (`setBlocked`, `setCost`, `fill`). `diagonal` chooses the moves: `Never` (four ways), `NoCornerCutting` (eight ways, a diagonal only when both cells beside it are open, the default) or `Always`. A straight step costs the cost of the cell entered, a diagonal step √2 times that.

- **`findPath(grid, start, goal)`** is A* with the octile distance (the Manhattan distance without diagonals) times the cheapest cell cost as its heuristic, so the path it finds is always a cheapest one. `GridPath` gives the cells from start to goal, the cost and how many cells were expanded.
- **`jumpPointSearch(grid, start, goal)`** finds a path of the same cost on grids whose open cells all cost the same, far faster on open maps: instead of adding every neighbour, it runs in straight and diagonal lines and stops only at jump points, the cells where a wall ends and a new shortest way could turn; only those reach the open list. The jumps are filled back in, so the cells are a chain of single steps as from A*. On weighted grids, or with other diagonal rules, it is A*.
- **`lineOfSight(grid, a, b)`** checks every cell the straight line between two cell centres passes through, both cells at a corner the line passes exactly through, unless corners may be cut.
- **`smoothPath(grid, path)`** keeps only the cells where the path must turn: from each kept cell it jumps to the farthest later cell in sight.
- **`FlowField::build(grid, goals)`** runs Dijkstra backwards from one or more goals over the whole grid, so every cell knows its cost to the nearest goal (`distance`) and its next step (`next`, `direction`). Any number of units can then find their way with a lookup; `sample(position)` blends the four nearest directions for units moving smoothly in cell units. Rebuild it when the goal or the walls change.
- **`Graph`** is a waypoint graph: nodes with positions, edges one way or both ways with their own costs (by default the distance), nodes that can be switched off (a bridge that has fallen). `findPath` is A* with the straight distance as heuristic, scaled by `heuristicScale` (keep it at or below the cheapest cost per metre for a cheapest path), and `distances` is Dijkstra from one node to all.

```cpp
Grid map(64, 64);
map.fill(10, 0, 10, 50, INFINITY);
map.fill(20, 20, 40, 30, 4);
GridPath route = findPath(map, {2, 2}, {60, 60});
auto turns = smoothPath(map, route.cells);
FlowField toBase;
toBase.build(map, {{60, 60}});
Vec2 heading = toBase.sample(unitPosition);
```

## Behaviour trees, utility and state machines

`behaviour.hpp` (Swift module `NumenBehaviour`) decides what an agent does; the navigation above decides how it gets there.

**Blackboard.** A `Blackboard` is the agent's memory: named `Value`s (numbers, flags, text, arrays, objects) read with `number`, `flag`, `text` or `find`. Its `version` changes on every write.

**Nodes.** Every `BehaviourNode` is ticked and answers `Success`, `Failure` or `Running`. A node is entered on its first tick, updated each tick while it runs, and exited when it finishes or is aborted; an aborted node passes the abort down to the children it is running, so a branch that loses control stops cleanly (an animation is cancelled, a reservation released).

- Composites: **`Sequence`** runs its children in order until one fails, **`Selector`** until one succeeds. With memory (the default) they resume at the running child; without it (`reactiveSequence`, `reactiveSelector`) they start again from the first child each tick and abort a running child once an earlier one changes its answer, so higher priorities, such as fleeing, break in at once. **`Parallel`** ticks all its children and succeeds when a given number succeed or fails when a given number fail.
- Decorators: **`Inverter`**, **`ForceResult`** (succeed or fail whatever the child says), **`Repeat`** (a number of times or for ever, one run per tick), **`Retry`** (up to a number of attempts), **`Timeout`** (fail and abort after a time), **`Cooldown`** (not again until a time has passed), **`Guard`** (a condition checked every tick; the child is aborted the moment it fails).
- Leaves: **`Action`** and **`Condition`** call the game's functions, **`Wait`** waits, **`SetValue`** writes to the blackboard and **`Compare`** checks a blackboard value (`==`, `!=`, `<`, `<=`, `>`, `>=`, `exists`) against numbers, flags or text.

**Utility.** A **`UtilitySelector`** scores each option every tick and runs the best one, aborting the one it was running. A score is built from **considerations**: an input (a blackboard key or a function) mapped from a range onto 0 to 1 and shaped by a **`Curve`** (linear, power, logistic, step, optionally inverted). The considerations are multiplied, with a make-up for their number so that options with more considerations are not punished for it, and weighted. **Inertia** keeps the current option until another beats it by a margin, so an agent does not flicker between two near choices.

**State machines.** A `StateMachine` has named states, each with an optional behaviour (a tree of its own), enter and exit actions, and a final flag. Transitions go from a state, or from any state, to another, when a condition node succeeds, optionally only once the state's behaviour has succeeded, failed or finished, and only after a time in the state; higher priorities are tried first, and one transition is taken per update. A `MachineNode` puts a state machine inside a tree, and a state's behaviour can be a tree, so the two nest either way.

**Data.** A `BehaviourRegistry` holds the game's actions, conditions and scorers by name, and builds trees and machines from JSON (comments and trailing commas are allowed), so designers can change behaviour without building the game. Each node is an object with a `type` and an optional `name`; a registered action or condition can be used as a type of its own, and its `args` object is passed to it. Subtrees are named under `trees` and used with `subtree`; a subtree that includes itself is refused. Mistakes come back as an `Error` that names the node.

```json
{
  "trees": {"patrol": {"type": "repeat", "child": {"type": "followRoute", "args": {"route": "walls"}}}},
  "root": {"type": "reactiveSelector", "children": [
    {"type": "sequence", "children": [
      {"type": "compare", "key": "health", "op": "<", "value": 25},
      {"type": "flee"}]},
    {"type": "utility", "inertia": 0.1, "options": [
      {"score": {"considerations": [{"key": "noise", "curve": "logistic"}]}, "node": {"type": "investigate"}},
      {"score": 0.2, "node": {"type": "subtree", "tree": "patrol"}}]}]}
}
```

```cpp
BehaviourRegistry registry;
registry.action("flee", [&](BehaviourContext &c, const Value &) { return guard.flee(c) ? BehaviourStatus::Running : BehaviourStatus::Success; });
registry.action("investigate", [&](BehaviourContext &c, const Value &) { return guard.investigate(c); });
registry.action("followRoute", [&](BehaviourContext &c, const Value &args) { return guard.follow(args["route"].asString()); });
auto brain = registry.load(guardJson);
Blackboard memory;
memory.set("health", guard.health);
brain->tick(memory, dt);
```
