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

    std::vector<nvmen::render::MeshData> terrain() const;
    nvmen::render::MeshData road() const;
    nvmen::render::MeshData gate(int index) const;
    int gateCount() const;
    nvmen::render::MeshData trees(int part, int parts) const;
    nvmen::render::MeshData rocks() const;
    nvmen::render::MeshData body(int part) const;
    int bodyRevision() const;
    nvmen::render::MeshData wheel(int part) const;
    nvmen::render::SurfaceMaps tyreMaps() const;
    nvmen::render::MeshData prop(int kind) const;

    int propCount() const;
    int propKind(int index) const;
    nvmen::Transform propTransform(int index) const;
    nvmen::Transform bodyTransform() const;
    nvmen::Transform wheelTransform(int index) const;

    void advance(double time, const Controls &controls);
    nvmen::render::Camera camera() const;
    nvmen::render::Sun sun() const;
    nvmen::render::MeshData hud() const;
    nvmen::Transform hudTransform() const;
    int hudRevision() const;

    nvmen::Vec3 dustOrigin() const;
    nvmen::Vec3 dustVelocity() const;
    float dustRate() const;
    nvmen::Vec3 sprayDirection() const;
    float sprayRate() const;
    int takeBursts();
    int burstKind(int index) const;
    nvmen::Vec3 burstPosition(int index) const;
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
