#pragma once

#include "math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace numen::navigation {

using PolyRef = std::uint64_t;

constexpr std::uint8_t kAreaNone = 0;
constexpr std::uint8_t kAreaGround = 1;
constexpr int kAreaCount = 64;
constexpr int kMaxPolygonVertices = 6;

constexpr std::uint16_t kFlagWalk = 1;
constexpr std::uint16_t kFlagSwim = 2;
constexpr std::uint16_t kFlagDoor = 4;
constexpr std::uint16_t kFlagJump = 8;
constexpr std::uint16_t kFlagLadder = 16;
constexpr std::uint16_t kFlagDisabled = 0x8000;

constexpr std::uint32_t kNoNeighbour = 0;
constexpr std::uint32_t kExternalEdge = 0x80000000u;

struct Geometry {
    std::vector<Vec3> vertices;
    std::vector<std::array<std::uint32_t, 3>> triangles;
    std::vector<std::uint8_t> areas;

    void addTriangle(Vec3 a, Vec3 b, Vec3 c, std::uint8_t area = kAreaGround);
    void addMesh(const std::vector<Vec3> &points, const std::vector<std::array<std::uint32_t, 3>> &faces, std::uint8_t area = kAreaGround);
    void addQuad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, std::uint8_t area = kAreaGround);
    void addBox(Vec3 centre, Vec3 halfExtents, std::uint8_t area = kAreaGround);
    void addHeightfield(int columns, int rows, const std::vector<float> &heights, Vec3 origin, Vec3 scale, std::uint8_t area = kAreaGround);
    Bounds3 bounds() const;
};

struct BuildSettings {
    float cellSize = 0.3f;
    float cellHeight = 0.2f;
    float agentRadius = 0.6f;
    float agentHeight = 2.0f;
    float agentClimb = 0.9f;
    float maxSlopeDegrees = 45;
    int minRegionCells = 8;
    float maxEdgeError = 0.4f;
    float maxEdgeLength = 12;
    int maxVerticesPerPolygon = 6;
    float tileSize = 0;
};

struct Obstacle {
    enum class Shape : std::uint8_t { Cylinder, Box };
    Shape shape = Shape::Cylinder;
    Vec3 position;
    float radius = 0.5f;
    float height = 2;
    Vec3 halfExtents{0.5f, 1, 0.5f};

    static Obstacle cylinder(Vec3 base, float radius, float height);
    static Obstacle box(Vec3 centre, Vec3 halfExtents);
    Bounds3 bounds() const;
};

struct AreaVolume {
    std::vector<Vec2> outline;
    float minY = -INFINITY;
    float maxY = INFINITY;
    std::uint8_t area = kAreaGround;
};

enum class LinkKind : std::uint8_t { Jump, Ladder, Door };

struct OffMeshLink {
    Vec3 start;
    Vec3 end;
    float radius = 0.5f;
    bool bidirectional = true;
    LinkKind kind = LinkKind::Jump;
    std::uint8_t area = kAreaGround;
    std::uint16_t flags = kFlagJump;
    std::uint32_t user = 0;
};

enum class PolyKind : std::uint8_t { Ground, Connection };

struct Link {
    PolyRef to = 0;
    std::uint8_t edge = 0;
    std::uint8_t side = 0xff;
    float low = 0;
    float high = 1;
};

struct Polygon {
    std::array<std::uint32_t, kMaxPolygonVertices> vertices{};
    std::array<std::uint32_t, kMaxPolygonVertices> neighbours{};
    std::uint8_t count = 0;
    std::uint8_t area = kAreaGround;
    std::uint16_t flags = kFlagWalk;
    PolyKind kind = PolyKind::Ground;
    std::vector<Link> links;
};

struct HeightSamples {
    Vec3 origin;
    float cellSize = 0;
    int width = 0;
    int depth = 0;
    std::vector<std::uint32_t> first;
    std::vector<float> heights;

    bool empty() const { return heights.empty(); }
    std::optional<float> sample(Vec3 point, float estimate) const;
};

struct TileData {
    int x = 0;
    int z = 0;
    std::vector<Vec3> vertices;
    std::vector<Polygon> polygons;
    HeightSamples samples;
};

struct Tile {
    int x = 0;
    int z = 0;
    std::uint32_t salt = 1;
    bool used = false;
    Bounds3 bounds;
    std::vector<Vec3> vertices;
    std::vector<Polygon> polygons;
    std::vector<Bounds3> polygonBounds;
    HeightSamples samples;
};

struct NavMeshSettings {
    Vec3 origin;
    float tileSize = 0;
    float cellSize = 0.3f;
    float climb = 0.9f;
};

class NavMesh {
public:
    NavMesh();
    explicit NavMesh(const NavMeshSettings &settings);

    const NavMeshSettings &settings() const { return settings_; }

    void setTile(TileData data);
    bool removeTile(int x, int z);
    const Tile *tileAt(int x, int z) const;
    std::pair<int, int> tileCoordinate(Vec3 point) const;
    std::size_t tileCount() const;
    std::size_t polygonCount() const;

    std::uint32_t addLink(const OffMeshLink &link);
    bool removeLink(std::uint32_t id);
    bool setLinkFlags(std::uint32_t id, std::uint16_t flags);
    bool setLinkOpen(std::uint32_t id, bool open);
    const OffMeshLink *link(std::uint32_t id) const;
    std::uint32_t linkId(PolyRef connection) const;
    PolyRef linkPolygon(std::uint32_t id) const;
    bool linkAttached(std::uint32_t id) const;

    bool valid(PolyRef ref) const;
    const Polygon *polygon(PolyRef ref) const;
    const Tile *tile(PolyRef ref) const;
    Vec3 vertex(PolyRef ref, int index) const;
    std::vector<Vec3> vertices(PolyRef ref) const;
    Vec3 centre(PolyRef ref) const;
    Bounds3 bounds(PolyRef ref) const;
    bool contains(PolyRef ref, Vec3 point) const;
    std::optional<float> height(PolyRef ref, Vec3 point) const;
    Vec3 closestPoint(PolyRef ref, Vec3 point, bool *inside = nullptr) const;
    bool portal(PolyRef from, const Link &link, Vec3 &left, Vec3 &right) const;
    const Link *findLink(PolyRef from, PolyRef to) const;
    std::vector<PolyRef> polygonsIn(const Bounds3 &box) const;
    std::vector<PolyRef> allPolygons() const;

    static PolyRef encode(std::uint32_t salt, std::uint32_t tile, std::uint32_t polygon);
    static std::uint32_t saltOf(PolyRef ref) { return static_cast<std::uint32_t>(ref >> 48); }
    static std::uint32_t tileOf(PolyRef ref) { return static_cast<std::uint32_t>((ref >> 24) & 0xffffffu); }
    static std::uint32_t polygonOf(PolyRef ref) { return static_cast<std::uint32_t>(ref & 0xffffffu); }

private:
    struct Connection {
        OffMeshLink link;
        std::uint32_t id = 0;
        bool used = false;
        PolyRef startPolygon = 0;
        PolyRef endPolygon = 0;
    };

    static std::int64_t key(int x, int z);
    void linkTile(std::uint32_t slot);
    void linkConnections();
    void refreshConnectionTile();
    PolyRef snap(Vec3 point, float radius) const;
    std::vector<std::uint32_t> neighbourSlots(const Tile &tile, int side) const;

    NavMeshSettings settings_;
    std::vector<Tile> tiles_;
    std::unordered_map<std::int64_t, std::uint32_t> slots_;
    std::vector<std::uint32_t> free_;
    std::vector<Connection> connections_;
    std::uint32_t nextLink_ = 1;
};

struct BuildStatistics {
    std::size_t spans = 0;
    std::size_t cells = 0;
    std::size_t regions = 0;
    std::size_t contours = 0;
    std::size_t polygons = 0;
};

class NavMeshBuilder {
public:
    NavMeshBuilder(const BuildSettings &settings, Geometry geometry);

    const BuildSettings &settings() const { return settings_; }
    const Geometry &geometry() const { return geometry_; }
    NavMeshSettings meshSettings() const;
    std::pair<int, int> tiles() const { return {tilesX_, tilesZ_}; }
    Bounds3 tileBounds(int x, int z) const;

    TileData buildTile(int x, int z, BuildStatistics *statistics = nullptr) const;
    NavMesh build(BuildStatistics *statistics = nullptr) const;

    std::uint32_t addObstacle(const Obstacle &obstacle);
    bool moveObstacle(std::uint32_t id, const Obstacle &obstacle);
    bool removeObstacle(std::uint32_t id);
    std::uint32_t addAreaVolume(const AreaVolume &volume);
    bool removeAreaVolume(std::uint32_t id);
    std::vector<std::pair<int, int>> dirtyTiles() const;
    std::size_t update(NavMesh &mesh, std::size_t most = 0);

private:
    void touch(const Bounds3 &box);
    int border() const;

    BuildSettings settings_;
    Geometry geometry_;
    Bounds3 bounds_;
    int tileCells_ = 0;
    int tilesX_ = 1;
    int tilesZ_ = 1;
    float tileWorld_ = 0;
    std::vector<std::vector<std::uint32_t>> buckets_;
    std::vector<std::pair<std::uint32_t, Obstacle>> obstacles_;
    std::vector<std::pair<std::uint32_t, AreaVolume>> volumes_;
    std::vector<bool> dirty_;
    std::uint32_t nextId_ = 1;
};

float area2(Vec3 a, Vec3 b, Vec3 c);
float segmentDistanceSquared(Vec3 p, Vec3 a, Vec3 b, float *t = nullptr);

}
