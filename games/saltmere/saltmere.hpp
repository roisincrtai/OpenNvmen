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

    std::vector<numen::render::MeshData> terrain() const;
    std::vector<numen::render::MeshData> ground(int layer) const;
    numen::render::MeshData tuft(int variant, int variants) const;
    std::vector<numen::Transform> tufts(int variant, int variants) const;
    numen::render::MeshData pebble(int variant) const;
    std::vector<numen::Transform> pebbles(int variant) const;
    numen::render::MeshData seabed() const;
    numen::render::MeshData boulders() const;
    numen::render::MeshData stacks() const;
    numen::render::MeshData pines(int part, int parts) const;
    numen::render::MeshData floatShape() const;
    numen::render::MeshData beacon() const;
    numen::render::MeshData firewood() const;
    numen::Vec3 beaconPosition() const;
    int floatCount() const;
    numen::Transform floatTransform(int index) const;
    bool floatTaken(int index) const;

    void advance(double time, const Controls &controls);
    numen::render::MeshData hiker(int group) const;
    numen::render::Camera camera() const;
    numen::render::Sun sun() const;
    numen::render::MeshData hud() const;
    numen::Transform hudTransform() const;
    int hudRevision() const;
    bool fireLit() const;
    float fireTime() const;
    int burstCount() const;
    numen::Vec3 burstPosition(int index) const;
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
