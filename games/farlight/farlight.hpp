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

    nvmen::render::MeshData frame(int part) const;
    nvmen::render::MeshData ring(int part) const;
    nvmen::render::MeshData windows() const;
    nvmen::render::MeshData arrays() const;
    nvmen::render::MeshData ice() const;
    nvmen::render::MeshData fighter(int part) const;
    nvmen::render::MeshData raider(int kind, int part) const;
    nvmen::render::SurfaceMaps hull() const;
    void noteFireballs(int spawned, int active);
    nvmen::render::MeshData rocket() const;
    nvmen::render::MeshData shard(int kind) const;

    nvmen::Transform ringTransform() const;
    nvmen::Transform playerTransform() const;
    bool playerShown() const;
    int raiderCount() const;
    int raiderKind(int index) const;
    bool raiderShown(int index) const;
    nvmen::Transform raiderTransform(int index) const;
    int rocketCount() const;
    bool rocketShown(int index) const;
    nvmen::Transform rocketTransform(int index) const;
    int shardCount() const;
    int shardKind(int index) const;
    bool shardShown(int index) const;
    nvmen::Transform shardTransform(int index) const;

    nvmen::render::MeshData bolts(int team) const;
    nvmen::render::MeshData glows() const;
    nvmen::render::MeshData trails() const;

    int lightCount() const;
    nvmen::Vec3 lightPosition(int index) const;
    nvmen::Vec3 lightColour(int index) const;
    float lightIntensity(int index) const;
    float lightRange(int index) const;

    int takeBursts();
    int burstKind(int index) const;
    nvmen::Vec3 burstPosition(int index) const;
    nvmen::Vec3 burstVelocity(int index) const;
    int burstSize(int index) const;

    void advance(double time, const Controls &controls);
    nvmen::render::Camera camera() const;
    nvmen::Vec3 sunDirection() const;
    nvmen::render::MeshData hud() const;
    nvmen::Transform hudTransform() const;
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
