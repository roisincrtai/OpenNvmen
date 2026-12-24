#pragma once

#include "camera.hpp"
#include "light.hpp"
#include "math.hpp"
#include "mesh.hpp"
#include "texture.hpp"

#include <memory>
#include <string>
#include <vector>

namespace dustline {

using Words = std::vector<std::string>;

struct Controls {
    float steer = 0;
    float throttle = 0;
    float brake = 0;
    bool handbrake = false;
    bool start = false;
    bool reset = false;
    bool camera = false;
    float orbit = 0;
    float tilt = 0;
    float zoom = 0;
    float aspect = 1.7778f;
};

enum class Burst { Sparks, Straw, Splinters, Dust };

class Game {
public:
    Game();

    std::vector<numen::render::MeshData> terrain() const;
    numen::render::MeshData road() const;
    numen::render::MeshData gate(int index) const;
    int gateCount() const;
    numen::render::MeshData trees(int part, int parts) const;
    numen::render::MeshData rocks() const;
    numen::render::MeshData body(int part) const;
    int bodyRevision() const;
    numen::render::MeshData wheel(int part) const;
    numen::render::SurfaceMaps tyreMaps() const;
    numen::render::MeshData prop(int kind) const;

    int propCount() const;
    int propKind(int index) const;
    numen::Transform propTransform(int index) const;
    numen::Transform bodyTransform() const;
    numen::Transform wheelTransform(int index) const;

    void advance(double time, const Controls &controls);
    numen::render::Camera camera() const;
    numen::render::Sun sun() const;
    numen::render::MeshData hud() const;
    numen::Transform hudTransform() const;
    int hudRevision() const;

    numen::Vec3 dustOrigin() const;
    numen::Vec3 dustVelocity() const;
    float dustRate() const;
    numen::Vec3 sprayDirection() const;
    float sprayRate() const;
    int takeBursts();
    int burstKind(int index) const;
    numen::Vec3 burstPosition(int index) const;
    int burstSize(int index) const;
    bool title() const;

    std::string status() const;
    std::string command(const Words &words);
    std::string audio(const Words &words);

private:
    struct State;
    std::shared_ptr<State> state_;
};

}
