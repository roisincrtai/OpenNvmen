#include "../check.hpp"
#include "navmesh.hpp"

#include <cmath>
#include <deque>
#include <set>
#include <string>

using namespace numen;
using namespace numen::navigation;
using numen::testing::check;

namespace {

Geometry floorGeometry(float x0, float z0, float x1, float z1, float y = 0) {
    Geometry g;
    g.addQuad({x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0});
    return g;
}

PolyRef locate(const NavMesh &mesh, Vec3 p, float tolerance = 0.6f) {
    Bounds3 box;
    box.include(p - Vec3{0.05f, tolerance, 0.05f});
    box.include(p + Vec3{0.05f, tolerance, 0.05f});
    for (PolyRef r : mesh.polygonsIn(box)) {
        if (!mesh.contains(r, p)) continue;
        auto h = mesh.height(r, p);
        if (h && std::fabs(*h - p.y) <= tolerance) return r;
    }
    return 0;
}

bool reachable(const NavMesh &mesh, PolyRef from, PolyRef to, bool skipDisabled = true) {
    std::set<PolyRef> seen{from};
    std::deque<PolyRef> open{from};
    while (!open.empty()) {
        PolyRef r = open.front();
        open.pop_front();
        if (r == to) return true;
        const Polygon *p = mesh.polygon(r);
        if (!p) continue;
        for (const auto &l : p->links) {
            const Polygon *q = mesh.polygon(l.to);
            if (!q || (skipDisabled && (q->flags & kFlagDisabled))) continue;
            if (seen.insert(l.to).second) open.push_back(l.to);
        }
    }
    return false;
}

float coveredArea(const NavMesh &mesh) {
    float total = 0;
    for (PolyRef r : mesh.allPolygons()) {
        auto v = mesh.vertices(r);
        for (std::size_t i = 1; i + 1 < v.size(); ++i) total += area2(v[0], v[i], v[i + 1]) * 0.5f;
    }
    return total;
}

void flat() {
    BuildStatistics stats;
    NavMeshBuilder builder(BuildSettings{}, floorGeometry(0, 0, 20, 20));
    NavMesh mesh = builder.build(&stats);
    check(mesh.tileCount() == 1, "an untiled build makes one tile");
    check(mesh.polygonCount() > 0, "a flat floor gives polygons");
    check(stats.spans > 0 && stats.cells > 0 && stats.regions > 0 && stats.contours > 0 && stats.polygons == mesh.polygonCount(),
          "the build reports its spans, cells, regions, contours and polygons");
    bool convex = true, small = true, level = true, symmetric = true;
    for (PolyRef r : mesh.allPolygons()) {
        const Polygon *p = mesh.polygon(r);
        if (p->count > kMaxPolygonVertices || p->count < 3) small = false;
        for (int i = 0; i < p->count; ++i) {
            if (area2(mesh.vertex(r, i), mesh.vertex(r, i + 1), mesh.vertex(r, i + 2)) < -1e-4f) convex = false;
            if (std::fabs(mesh.vertex(r, i).y) > 0.25f) level = false;
        }
        for (const auto &l : p->links)
            if (!mesh.findLink(l.to, r)) symmetric = false;
    }
    check(convex, "every polygon is convex and wound the same way");
    check(small, "every polygon has three to six corners");
    check(level, "polygons on a level floor lie within a cell of its height");
    check(symmetric, "every link between polygons has a link back");
    float area = coveredArea(mesh);
    check(area > 18.0f * 18.0f && area < 19.2f * 19.2f, "the floor is covered except a band about the agent radius wide at its edges, got " + std::to_string(area));
    check(locate(mesh, {10, 0, 10}) != 0, "the middle of the floor is on the mesh");
    check(locate(mesh, {0.2f, 0, 10}) == 0, "the edge of the floor, closer than the agent radius, is off the mesh");
    PolyRef a = locate(mesh, {2, 0, 2}), b = locate(mesh, {18, 0, 18});
    check(a && b && reachable(mesh, a, b), "the polygons of one floor are all joined");
}

void obstacles() {
    Geometry g = floorGeometry(0, 0, 20, 20);
    g.addBox({10, 1, 10}, {2, 1, 2});
    g.addBox({4, 1.1f, 4}, {2, 0.1f, 2});
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, g).build();
    check(locate(mesh, {10, 0, 10}) == 0, "the floor under a box is off the mesh");
    check(locate(mesh, {7.8f, 0, 10}) == 0, "the floor right beside a box is kept clear by the agent radius");
    check(locate(mesh, {6.5f, 0, 10}) != 0, "the floor farther from the box is on the mesh");
    PolyRef top = locate(mesh, {10, 2, 10});
    check(top != 0, "the top of a box is walkable");
    check(locate(mesh, {4, 0, 4}) == 0, "the floor under a low slab has too little headroom");
    PolyRef ground = locate(mesh, {15, 0, 15});
    check(ground && top && !reachable(mesh, ground, top), "a box too high to climb is not joined to the floor");
}

Geometry ramp(float degrees) {
    Geometry g;
    float rise = std::tan(degrees * kPi / 180) * 10;
    g.addQuad({0, 0, 0}, {0, 0, 10}, {10, rise, 10}, {10, rise, 0});
    return g;
}

void slopes() {
    NavMesh gentle = NavMeshBuilder(BuildSettings{}, ramp(30)).build();
    float expected = std::tan(30 * kPi / 180) * 5;
    PolyRef r = locate(gentle, {5, expected, 5}, 0.6f);
    check(r != 0, "a 30 degree ramp is walkable");
    if (r) check(std::fabs(*gentle.height(r, {5, 0, 5}) - expected) < 0.5f, "the ramp's polygons follow its height");
    NavMesh steep = NavMeshBuilder(BuildSettings{}, ramp(50)).build();
    check(steep.polygonCount() == 0, "a 50 degree ramp is steeper than the slope limit");
    BuildSettings steeper;
    steeper.maxSlopeDegrees = 55;
    steeper.cellHeight = 0.1f;
    check(NavMeshBuilder(steeper, ramp(50)).build().polygonCount() > 0, "raising the slope limit makes the steep ramp walkable");
}

void steps() {
    for (float h : {0.4f, 1.5f}) {
        Geometry g = floorGeometry(0, 0, 10, 10);
        g.addBox({15, h * 0.5f, 5}, {5, h * 0.5f, 5});
        NavMesh mesh = NavMeshBuilder(BuildSettings{}, g).build();
        PolyRef low = locate(mesh, {4, 0, 5}), high = locate(mesh, {16, h, 5});
        check(low && high, "both levels are walkable for a step of " + std::to_string(h));
        bool joined = low && high && reachable(mesh, low, high);
        if (h < 0.9f) check(joined, "a step lower than the climb height joins the levels");
        else check(!joined, "a step higher than the climb height separates the levels");
    }
}

void heightfield() {
    int n = 41;
    std::vector<float> heights(static_cast<std::size_t>(n * n));
    auto surface = [](float x, float z) { return std::sin(x * 0.25f) * 0.8f + std::cos(z * 0.2f) * 0.6f; };
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) heights[static_cast<std::size_t>(z * n + x)] = surface(static_cast<float>(x), static_cast<float>(z));
    Geometry g;
    g.addHeightfield(n, n, heights, {0, 0, 0}, {1, 1, 1});
    check(g.triangles.size() == static_cast<std::size_t>((n - 1) * (n - 1) * 2), "a heightfield gives two triangles a cell");
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, g).build();
    int found = 0, close = 0;
    for (float x = 5; x <= 35; x += 5) {
        for (float z = 5; z <= 35; z += 5) {
            PolyRef r = locate(mesh, {x, surface(x, z), z}, 0.8f);
            if (!r) continue;
            ++found;
            if (std::fabs(*mesh.height(r, {x, 0, z}) - surface(x, z)) < 0.6f) ++close;
        }
    }
    check(found == 49, "rolling terrain is walkable everywhere inside, found " + std::to_string(found));
    check(close == found, "the mesh follows the terrain height");
}

void tiles() {
    BuildSettings s;
    s.tileSize = 15;
    NavMeshBuilder builder(s, floorGeometry(0, 0, 60, 60));
    check(builder.tiles() == std::pair<int, int>{4, 4}, "a 60 m floor in 15 m tiles has four by four tiles");
    NavMesh mesh = builder.build();
    check(mesh.tileCount() == 16, "every tile is built");
    std::size_t external = 0;
    for (PolyRef r : mesh.allPolygons())
        for (const auto &l : mesh.polygon(r)->links)
            if (l.side != 0xff) ++external;
    check(external > 0, "polygons are linked across tile edges");
    PolyRef a = locate(mesh, {5, 0, 5}), b = locate(mesh, {55, 0, 55});
    check(a && b && reachable(mesh, a, b), "the tiles join into one walkable floor");
    check(locate(mesh, {15.0f, 0, 22}) != 0, "a tile edge is still on the mesh");
    float area = coveredArea(mesh);
    check(area > 58.0f * 58.0f, "tiles leave no gaps along their edges, got " + std::to_string(area));

    PolyRef before = locate(mesh, {30.5f, 0, 30.5f});
    std::uint32_t pillar = builder.addObstacle(Obstacle::cylinder({30.5f, 0, 30.5f}, 2, 2));
    auto dirty = builder.dirtyTiles();
    check(!dirty.empty() && dirty.size() <= 4, "an obstacle marks only the tiles it touches");
    check(builder.update(mesh) == dirty.size() && builder.dirtyTiles().empty(), "update rebuilds the touched tiles");
    check(locate(mesh, {30.5f, 0, 30.5f}) == 0, "the floor under an obstacle is off the mesh after the rebuild");
    check(locate(mesh, {30.5f, 0, 32.8f}) == 0, "the agent radius keeps clear of the obstacle");
    check(!mesh.valid(before), "references into a rebuilt tile are no longer valid");
    a = locate(mesh, {5, 0, 5});
    b = locate(mesh, {55, 0, 55});
    check(a && b && reachable(mesh, a, b), "the floor stays joined around the obstacle");
    Obstacle moved = Obstacle::box({45, 1, 45}, {2, 1, 2});
    check(builder.moveObstacle(pillar, moved), "an obstacle can be moved");
    builder.update(mesh);
    check(locate(mesh, {30.5f, 0, 30.5f}) != 0 && locate(mesh, {45, 0, 45}) == 0, "a moved obstacle clears its old place and blocks the new one");
    check(builder.removeObstacle(pillar), "an obstacle can be removed");
    builder.update(mesh);
    check(locate(mesh, {45, 0, 45}) != 0, "removing the obstacle restores the floor");
    check(builder.update(mesh) == 0, "nothing is rebuilt when nothing changed");
}

void links() {
    Geometry g = floorGeometry(0, 0, 10, 10);
    Geometry b = floorGeometry(14, 0, 24, 10, -1);
    g.addMesh(b.vertices, b.triangles);
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, g).build();
    PolyRef left = locate(mesh, {5, 0, 5}), right = locate(mesh, {19, -1, 5});
    check(left && right && !reachable(mesh, left, right), "a gap separates the two floors");
    OffMeshLink jump;
    jump.start = {8.5f, 0, 5};
    jump.end = {15.5f, -1, 5};
    jump.kind = LinkKind::Jump;
    jump.bidirectional = false;
    std::uint32_t id = mesh.addLink(jump);
    check(mesh.linkAttached(id), "a jump attaches to the floors at both ends");
    check(reachable(mesh, left, right), "the jump joins the floors");
    check(!reachable(mesh, right, left), "a one-way jump does not lead back");
    PolyRef connection = mesh.linkPolygon(id);
    check(mesh.polygon(connection) && mesh.polygon(connection)->kind == PolyKind::Connection && mesh.linkId(connection) == id,
          "the jump has a connection polygon of its own");
    OffMeshLink door;
    door.start = {8.5f, 0, 2};
    door.end = {15.5f, -1, 2};
    door.kind = LinkKind::Door;
    door.flags = kFlagDoor;
    std::uint32_t doorId = mesh.addLink(door);
    check(reachable(mesh, right, left), "a two-way door leads back");
    mesh.setLinkOpen(doorId, false);
    check(!reachable(mesh, right, left), "a closed door is not passable");
    mesh.setLinkOpen(doorId, true);
    check(reachable(mesh, right, left), "an opened door is passable again");
    check(mesh.removeLink(id) && !mesh.linkAttached(id) && !mesh.valid(connection), "a removed link is gone");
    mesh.setLinkOpen(doorId, false);
    check(!reachable(mesh, left, right), "with the jump gone and the door closed the floors are apart");
    OffMeshLink nowhere;
    nowhere.start = {50, 0, 50};
    nowhere.end = {5, 0, 5};
    check(!mesh.linkAttached(mesh.addLink(nowhere)), "a link whose end is off the mesh stays unattached");
}

void areas() {
    BuildSettings s;
    NavMeshBuilder builder(s, floorGeometry(0, 0, 20, 20));
    AreaVolume water;
    water.outline = {{8, 8}, {12, 8}, {12, 12}, {8, 12}};
    water.minY = -1;
    water.maxY = 1;
    water.area = 5;
    builder.addAreaVolume(water);
    NavMesh mesh = builder.build();
    PolyRef inside = locate(mesh, {10, 0, 10}), outside = locate(mesh, {3, 0, 3});
    check(inside && mesh.polygon(inside)->area == 5, "an area volume marks the polygons inside it");
    check(outside && mesh.polygon(outside)->area == kAreaGround, "polygons outside the volume keep the ground area");
    check(inside && outside && reachable(mesh, outside, inside), "marked and unmarked polygons are joined");
}

}

int main() {
    flat();
    obstacles();
    slopes();
    steps();
    heightfield();
    tiles();
    links();
    areas();
    return numen::testing::finish("numen.navigation.navmesh");
}
