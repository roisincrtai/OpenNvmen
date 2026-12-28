#pragma once

#include "camera.hpp"
#include "light.hpp"
#include "math.hpp"
#include "mesh.hpp"

#include <memory>
#include <string>
#include <vector>

namespace saltmere {

using Words = std::vector<std::string>;

struct Controls {
    float right = 0;
    float forward = 0;
    bool run = false;
    bool jump = false;
    bool start = false;
    float orbit = 0;
    float tilt = 0;
    float zoom = 0;
    float aspect = 1.7778f;
};

class Game {
public:
    Game();

    std::vector<nvmen::render::MeshData> terrain() const;
    std::vector<nvmen::render::MeshData> ground(int layer) const;
    nvmen::render::MeshData tuft(int variant, int variants) const;
    std::vector<nvmen::Transform> tufts(int variant, int variants) const;
    nvmen::render::MeshData pebble(int variant) const;
    std::vector<nvmen::Transform> pebbles(int variant) const;
    nvmen::render::MeshData seabed() const;
    nvmen::render::MeshData boulders() const;
    nvmen::render::MeshData stacks() const;
    nvmen::render::MeshData pines(int part, int parts) const;
    nvmen::render::MeshData floatShape() const;
    nvmen::render::MeshData beacon() const;
    nvmen::render::MeshData firewood() const;
    nvmen::Vec3 beaconPosition() const;
    int floatCount() const;
    nvmen::Transform floatTransform(int index) const;
    bool floatTaken(int index) const;

    void advance(double time, const Controls &controls);
    nvmen::render::MeshData hiker(int group) const;
    nvmen::render::Camera camera() const;
    nvmen::render::Sun sun() const;
    nvmen::render::MeshData hud() const;
    nvmen::Transform hudTransform() const;
    int hudRevision() const;
    bool fireLit() const;
    float fireTime() const;
    int burstCount() const;
    nvmen::Vec3 burstPosition(int index) const;
    float burstTime(int index) const;
    float daylight() const;
    bool title() const;

    std::string status() const;
    std::string command(const Words &words);
    std::string audio(const Words &words);

private:
    struct State;
    std::shared_ptr<State> state_;
};

}
