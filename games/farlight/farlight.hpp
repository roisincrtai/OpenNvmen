#pragma once

#include "camera.hpp"
#include "math.hpp"
#include "mesh.hpp"
#include "texture.hpp"

#include <memory>
#include <string>
#include <vector>

namespace farlight {

using Words = std::vector<std::string>;

struct Controls {
    float pitch = 0;
    float yaw = 0;
    float roll = 0;
    float throttle = 0;
    bool fire = false;
    bool missile = false;
    bool target = false;
    bool start = false;
    bool camera = false;
    float orbit = 0;
    float tilt = 0;
    float zoom = 0;
    float aspect = 1.7778f;
};

enum class Burst { Blast, Big, Hit, Puff };

class Game {
public:
    Game();

    numen::render::MeshData frame(int part) const;
    numen::render::MeshData ring(int part) const;
    numen::render::MeshData windows() const;
    numen::render::MeshData arrays() const;
    numen::render::MeshData ice() const;
    numen::render::MeshData fighter(int part) const;
    numen::render::MeshData raider(int kind, int part) const;
    numen::render::SurfaceMaps hull() const;
    void noteFireballs(int spawned, int active);
    numen::render::MeshData rocket() const;
    numen::render::MeshData shard(int kind) const;

    numen::Transform ringTransform() const;
    numen::Transform playerTransform() const;
    bool playerShown() const;
    int raiderCount() const;
    int raiderKind(int index) const;
    bool raiderShown(int index) const;
    numen::Transform raiderTransform(int index) const;
    int rocketCount() const;
    bool rocketShown(int index) const;
    numen::Transform rocketTransform(int index) const;
    int shardCount() const;
    int shardKind(int index) const;
    bool shardShown(int index) const;
    numen::Transform shardTransform(int index) const;

    numen::render::MeshData bolts(int team) const;
    numen::render::MeshData glows() const;
    numen::render::MeshData trails() const;

    int lightCount() const;
    numen::Vec3 lightPosition(int index) const;
    numen::Vec3 lightColour(int index) const;
    float lightIntensity(int index) const;
    float lightRange(int index) const;

    int takeBursts();
    int burstKind(int index) const;
    numen::Vec3 burstPosition(int index) const;
    numen::Vec3 burstVelocity(int index) const;
    int burstSize(int index) const;

    void advance(double time, const Controls &controls);
    numen::render::Camera camera() const;
    numen::Vec3 sunDirection() const;
    numen::render::MeshData hud() const;
    numen::Transform hudTransform() const;
    int hudRevision() const;
    bool title() const;
    std::string status() const;
    std::string command(const Words &words);
    std::string audio(const Words &words);

    struct State;

private:
    std::shared_ptr<State> state_;
};

}
