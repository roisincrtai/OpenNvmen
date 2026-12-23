#pragma once

#include "navmesh.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace numen::navigation {

struct QueryFilter {
    std::array<float, kAreaCount> costs;
    std::uint16_t include = 0xffff;
    std::uint16_t exclude = kFlagDisabled;

    QueryFilter();
    bool passes(const Polygon &polygon) const;
    float cost(std::uint8_t area) const { return costs[area % kAreaCount]; }
    void setCost(std::uint8_t area, float value) { costs[area % kAreaCount] = value; }
    float lowestCost() const;
};

constexpr std::uint8_t kPathStart = 1;
constexpr std::uint8_t kPathEnd = 2;
constexpr std::uint8_t kPathLinkStart = 4;
constexpr std::uint8_t kPathLinkEnd = 8;

struct PathPoint {
    Vec3 position;
    PolyRef polygon = 0;
    std::uint8_t flags = 0;
};

struct Nearest {
    PolyRef polygon = 0;
    Vec3 point;
    bool over = false;
    explicit operator bool() const { return polygon != 0; }
};

struct PolygonPath {
    std::vector<PolyRef> polygons;
    bool complete = false;
    float cost = 0;
    std::size_t visited = 0;
};

struct RaycastHit {
    bool hit = false;
    float t = 1;
    Vec3 point;
    Vec3 normal;
    std::vector<PolyRef> polygons;
};

struct SurfaceMove {
    Vec3 position;
    std::vector<PolyRef> visited;
};

struct WallSegment {
    Vec3 a;
    Vec3 b;
};

class NavQuery {
public:
    explicit NavQuery(const NavMesh &mesh, std::size_t maxNodes = 8192);

    const NavMesh &mesh() const { return *mesh_; }

    Nearest nearest(Vec3 centre, Vec3 halfExtents, const QueryFilter &filter = {}) const;
    PolygonPath findPath(PolyRef start, PolyRef end, Vec3 startPosition, Vec3 endPosition, const QueryFilter &filter = {},
                         std::size_t maxNodes = 0) const;
    std::vector<PathPoint> straightPath(Vec3 start, Vec3 end, const std::vector<PolyRef> &path, std::size_t maxPoints = 0) const;
    std::vector<PathPoint> path(Vec3 start, Vec3 end, const QueryFilter &filter = {}, Vec3 halfExtents = {2, 4, 2}) const;
    float pathLength(const std::vector<PathPoint> &points) const;
    RaycastHit raycast(PolyRef start, Vec3 from, Vec3 to, const QueryFilter &filter = {}) const;
    SurfaceMove moveAlongSurface(PolyRef start, Vec3 from, Vec3 to, const QueryFilter &filter = {}) const;
    std::vector<WallSegment> walls(PolyRef start, Vec3 centre, float radius, const QueryFilter &filter = {}) const;
    std::optional<float> height(PolyRef polygon, Vec3 point) const;
    float wallDistance(PolyRef start, Vec3 centre, float radius, const QueryFilter &filter = {}, Vec3 *normal = nullptr) const;
    PolyRef randomPolygon(std::uint32_t seed, const QueryFilter &filter = {}) const;
    Vec3 randomPoint(PolyRef polygon, std::uint32_t seed) const;

private:
    bool edgeOpen(PolyRef ref, int edge, const QueryFilter &filter) const;

    const NavMesh *mesh_;
    std::size_t maxNodes_;
};

}
