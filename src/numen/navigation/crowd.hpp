#pragma once

#include "query.hpp"
#include "steering.hpp"

#include <array>
#include <cstdint>
#include <vector>

namespace numen::navigation {

class PathCorridor {
public:
    void reset(PolyRef polygon, Vec3 position);
    void setPath(Vec3 target, std::vector<PolyRef> path);
    std::vector<PathPoint> corners(const NavQuery &query, std::size_t most) const;
    bool optimizeVisibility(Vec3 next, float range, const NavQuery &query, const QueryFilter &filter);
    bool optimizeTopology(const NavQuery &query, const QueryFilter &filter, std::size_t nodes = 32);
    bool movePosition(Vec3 position, const NavQuery &query, const QueryFilter &filter);
    bool moveOverLink(PolyRef link, const NavMesh &mesh, Vec3 &start, Vec3 &end);
    bool valid(std::size_t lookAhead, const NavMesh &mesh, const QueryFilter &filter) const;

    Vec3 position() const { return position_; }
    Vec3 target() const { return target_; }
    PolyRef first() const { return path_.empty() ? 0 : path_.front(); }
    PolyRef last() const { return path_.empty() ? 0 : path_.back(); }
    const std::vector<PolyRef> &path() const { return path_; }

private:
    bool mergeShortcut(const std::vector<PolyRef> &visited);
    void mergeMoved(const std::vector<PolyRef> &visited);

    Vec3 position_;
    Vec3 target_;
    std::vector<PolyRef> path_;
};

enum class AgentState : std::uint8_t { Invalid, Walking, OffMesh };
enum class MoveState : std::uint8_t { None, Failed, Valid, Requesting, Velocity };

struct CrowdAgentParams {
    float radius = 0.6f;
    float height = 2;
    float maxSpeed = 3.5f;
    float maxAcceleration = 8;
    float collisionRange = 0;
    float pathOptimizationRange = 0;
    float separationWeight = 2;
    float avoidanceHorizon = 2.5f;
    float wallHorizon = 1;
    float arrivalDistance = 0;
    bool avoid = true;
    bool separate = true;
    bool anticipateTurns = true;
    bool optimizeVisibility = true;
    bool optimizeTopology = true;
    std::uint8_t filter = 0;
    std::uint32_t user = 0;
};

struct LinkTraversal {
    Vec3 from;
    Vec3 start;
    Vec3 end;
    float time = 0;
    float approach = 0;
    float duration = 0;
    LinkKind kind = LinkKind::Jump;
    std::uint32_t link = 0;
};

struct CrowdAgent {
    bool active = false;
    AgentState state = AgentState::Invalid;
    CrowdAgentParams params;
    Vec3 position;
    Vec3 velocity;
    Vec3 desiredVelocity;
    Vec3 plannedVelocity;
    Vec3 steering;
    PathCorridor corridor;
    std::vector<PathPoint> corners;
    MoveState move = MoveState::None;
    PolyRef targetPolygon = 0;
    Vec3 target;
    Vec3 targetVelocity;
    bool partial = false;
    bool arrived = false;
    float replanTimer = 0;
    float topologyTimer = 0;
    LinkTraversal traversal;
    std::vector<int> neighbours;
};

class Crowd {
public:
    explicit Crowd(const NavMesh &mesh, std::size_t maxAgents = 512);

    int addAgent(Vec3 position, const CrowdAgentParams &params = {});
    bool removeAgent(int id);
    bool setParams(int id, const CrowdAgentParams &params);
    bool requestMove(int id, Vec3 target);
    bool requestVelocity(int id, Vec3 velocity);
    bool stop(int id);
    bool setSteering(int id, Vec3 velocity);
    void update(float seconds);

    const CrowdAgent *agent(int id) const;
    Agent steeringAgent(int id) const;
    std::size_t capacity() const { return agents_.size(); }
    std::size_t activeCount() const;
    QueryFilter &filter(std::uint8_t index) { return filters_[index % filters_.size()]; }
    const QueryFilter &filter(std::uint8_t index) const { return filters_[index % filters_.size()]; }
    const NavQuery &query() const { return query_; }
    void setPathBudget(std::size_t most) { pathBudget_ = most; }
    void setSearchExtents(Vec3 extents) { extents_ = extents; }
    std::size_t pathsLastUpdate() const { return pathsLastUpdate_; }

private:
    float range(const CrowdAgent &a) const;
    void gatherNeighbours();
    void plan(int id, float seconds);

    const NavMesh *mesh_;
    NavQuery query_;
    std::vector<CrowdAgent> agents_;
    std::array<QueryFilter, 16> filters_;
    std::size_t pathBudget_ = 16;
    std::size_t pathsLastUpdate_ = 0;
    std::size_t pathCursor_ = 0;
    Vec3 extents_{2, 4, 2};
};

}
