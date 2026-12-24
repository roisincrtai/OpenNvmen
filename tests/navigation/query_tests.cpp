#include "../check.hpp"
#include "query.hpp"

#include <cmath>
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

Geometry walled() {
    Geometry g = floorGeometry(0, 0, 30, 30);
    g.addBox({15, 1.5f, 11}, {1, 1.5f, 11});
    g.addBox({25, 1.5f, 25}, {3, 1.5f, 3});
    return g;
}

bool crossesWall(const std::vector<PathPoint> &path) {
    for (std::size_t i = 1; i < path.size(); ++i) {
        for (int k = 0; k <= 50; ++k) {
            Vec3 p = lerp(path[i - 1].position, path[i].position, static_cast<float>(k) / 50);
            if (p.x > 14 && p.x < 16 && p.z < 22) return true;
        }
    }
    return false;
}

void paths() {
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, walled()).build();
    NavQuery query(mesh);
    auto path = query.path({5, 0, 5}, {25, 0, 5});
    check(path.size() >= 3, "a path around a wall has at least one corner");
    check(!path.empty() && (path.front().flags & kPathStart) && (path.back().flags & kPathEnd), "the path is marked at its start and end");
    check(!path.empty() && near(path.back().position, Vec3{25, path.back().position.y, 5}, 0.05f), "the path ends at the target");
    check(!crossesWall(path), "the path never cuts through the wall");
    bool around = false;
    for (const auto &p : path)
        if (p.position.z > 22) around = true;
    check(around, "the path goes round the end of the wall");
    float l = query.pathLength(path);
    check(l > 38 && l < 46, "the path round the wall is close to the shortest, got " + std::to_string(l));

    Nearest a = query.nearest({5, 0, 5}, {2, 4, 2});
    Nearest b = query.nearest({25, 3, 25}, {2, 4, 2});
    check(a && b, "both ends lie on the mesh");
    PolygonPath island = query.findPath(a.polygon, b.polygon, a.point, b.point);
    check(!island.complete && !island.polygons.empty(), "a platform out of reach gives a partial path");
    PolygonPath capped = query.findPath(a.polygon, query.nearest({25, 0, 5}, {2, 4, 2}).polygon, a.point, {25, 0, 5}, {}, 4);
    check(!capped.complete, "a search with too few nodes stops with a partial path");
    auto first = query.straightPath(path.front().position, path.back().position, query.findPath(a.polygon, query.nearest({25, 0, 5}, {2, 4, 2}).polygon, a.point, {25, 0, 5}).polygons, 2);
    check(first.size() == 2, "a straight path can be cut to its first corners");
}

void costs() {
    BuildSettings s;
    NavMeshBuilder builder(s, floorGeometry(0, 0, 40, 20));
    AreaVolume mud;
    mud.outline = {{15, 5}, {25, 5}, {25, 15}, {15, 15}};
    mud.area = 3;
    builder.addAreaVolume(mud);
    NavMesh mesh = builder.build();
    NavQuery query(mesh);
    auto direct = query.path({5, 0, 10}, {35, 0, 10});
    check(std::fabs(query.pathLength(direct) - 30) < 0.5f, "with equal costs the path goes straight across");
    QueryFilter avoid;
    avoid.setCost(3, 10);
    auto around = query.path({5, 0, 10}, {35, 0, 10}, avoid);
    bool skirts = false;
    for (const auto &p : around)
        if (p.position.z < 5.8f || p.position.z > 14.2f) skirts = true;
    check(skirts && query.pathLength(around) > 31, "a costly area is walked round");
    QueryFilter forbid;
    forbid.setCost(3, 10);
    check(forbid.lowestCost() == 1, "the lowest cost scales the search heuristic");
}

void points() {
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, walled()).build();
    NavQuery query(mesh);
    Nearest over = query.nearest({10, 1.5f, 10}, {2, 4, 2});
    check(over && over.over && std::fabs(over.point.y) < 0.3f, "a point above the floor finds the floor below it");
    Nearest off = query.nearest({-5, 0, 10}, {6, 2, 6});
    check(off && !off.over && off.point.x > 0.3f && off.point.x < 1.5f, "a point off the mesh finds the closest edge");
    check(!query.nearest({-50, 0, 10}, {2, 2, 2}), "nothing is found far from the mesh");

    PolyRef start = query.nearest({5, 0, 10}, {2, 4, 2}).polygon;
    RaycastHit blocked = query.raycast(start, {5, 0, 10}, {25, 0, 10});
    check(blocked.hit && blocked.point.x > 12.6f && blocked.point.x < 14, "a ray toward the wall stops at its edge, got " + std::to_string(blocked.point.x));
    check(blocked.normal.x < -0.9f, "the hit normal faces back from the wall, got (" + std::to_string(blocked.normal.x) + ", " + std::to_string(blocked.normal.y) + ", " + std::to_string(blocked.normal.z) + ") against the ray (1, 0, 0)");
    check(blocked.polygons.size() >= 1 && blocked.polygons.front() == start, "the ray lists the polygons it crossed");
    PolyRef top = query.nearest({5, 0, 26}, {2, 4, 2}).polygon;
    RaycastHit clear = query.raycast(top, {5, 0, 26}, {20, 0, 26});
    check(!clear.hit && clear.t == 1, "a ray through the open end of the wall reaches its end");

    PolyRef near = query.nearest({12, 0, 10}, {2, 4, 2}).polygon;
    SurfaceMove move = query.moveAlongSurface(near, {12, 0, 10}, {16, 0, 10});
    check(move.position.x < 14 && move.position.x > 12.6f, "moving into the wall stops at the edge of the mesh");
    check(!move.visited.empty() && move.visited.front() == near, "the move lists the polygons from its start");
    SurfaceMove slide = query.moveAlongSurface(near, {12, 0, 10}, {16, 0, 12});
    check(slide.position.z > 11, "a move at an angle to the wall slides along it");
    float d = query.wallDistance(near, {12.5f, 0, 10}, 5);
    check(d < 1.5f, "the wall is close to a point beside it");
    check(!query.walls(near, {12.5f, 0, 10}, 3).empty(), "walls near a point are listed");

    int onMesh = 0;
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        PolyRef r = query.randomPolygon(seed);
        Vec3 p = query.randomPoint(r, seed);
        if (r && mesh.contains(r, p)) ++onMesh;
    }
    check(onMesh == 20, "random points lie on their polygons");
}

void offMesh() {
    Geometry g = floorGeometry(0, 0, 10, 10);
    Geometry b = floorGeometry(14, 0, 24, 10, -1);
    g.addMesh(b.vertices, b.triangles);
    NavMesh mesh = NavMeshBuilder(BuildSettings{}, g).build();
    NavQuery query(mesh);
    check(query.path({2, 0, 5}, {20, -1, 5}).back().position.x < 10, "without a link the far floor is out of reach");
    OffMeshLink jump;
    jump.start = {8.5f, 0, 5};
    jump.end = {15.5f, -1, 5};
    jump.bidirectional = false;
    mesh.addLink(jump);
    auto path = query.path({2, 0, 5}, {20, -1, 5});
    std::size_t linkStart = path.size();
    for (std::size_t i = 0; i < path.size(); ++i)
        if (path[i].flags & kPathLinkStart) linkStart = i;
    check(linkStart + 1 < path.size(), "the path takes the jump");
    if (linkStart + 1 < path.size()) {
        check(near(path[linkStart].position, jump.start, 1e-3f) && near(path[linkStart + 1].position, jump.end, 1e-3f),
              "the path meets the jump at its two ends");
        check(path[linkStart + 1].flags & kPathLinkEnd, "the landing is marked");
        check(mesh.polygon(path[linkStart].polygon)->kind == PolyKind::Connection, "the take-off names the link's polygon");
    }
    check(path.back().flags & kPathEnd, "the path reaches the far floor");

    OffMeshLink door;
    door.start = {15.5f, -1, 2};
    door.end = {8.5f, 0, 2};
    door.bidirectional = false;
    door.kind = LinkKind::Door;
    door.flags = kFlagDoor;
    std::uint32_t id = mesh.addLink(door);
    Nearest a = query.nearest({20, -1, 5}, {2, 4, 2}), c = query.nearest({2, 0, 5}, {2, 4, 2});
    check(query.findPath(a.polygon, c.polygon, a.point, c.point).complete, "an open door leads back");
    mesh.setLinkOpen(id, false);
    check(!query.findPath(a.polygon, c.polygon, a.point, c.point).complete, "a closed door does not");
    QueryFilter doorsOnly;
    doorsOnly.exclude = 0;
    check(query.findPath(a.polygon, c.polygon, a.point, c.point, doorsOnly).complete, "a filter can choose to pass closed doors");
}

void tiled() {
    BuildSettings s;
    s.tileSize = 15;
    Geometry g = floorGeometry(0, 0, 60, 60);
    NavMesh mesh = NavMeshBuilder(s, g).build();
    NavQuery query(mesh);
    auto path = query.path({2, 0, 2}, {58, 0, 58});
    float straight = length(Vec3{56, 0, 56});
    check(!path.empty() && (path.back().flags & kPathEnd), "a path crosses many tiles");
    check(std::fabs(query.pathLength(path) - straight) < 0.5f, "a path across open tiles is straight, got " + std::to_string(query.pathLength(path)));
    PolyRef start = query.nearest({2, 0, 30}, {2, 4, 2}).polygon;
    RaycastHit ray = query.raycast(start, {2, 0, 30}, {58, 0, 31});
    check(!ray.hit && ray.polygons.size() >= 4, "a ray crosses tile edges");
}

}

int main() {
    paths();
    costs();
    points();
    offMesh();
    tiled();
    return numen::testing::finish("numen.navigation.query");
}
