#pragma once

#include "audio/engine.hpp"
#include "math.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace saltmere {

using numen::Vec2;
using numen::Vec3;

enum class Ground { Sand, Grass, Rock, Water };

struct Listening {
    Vec3 position;
    Vec3 forward{0, 0, -1};
    Vec3 hiker;
    float altitude = 0;
    Vec2 shore;
    float shoreDistance = 0;
    float daylight = 1;
    float urgency = 0;
    float progress = 0;
    bool title = true;
    bool fire = false;
    bool won = false;
    bool lost = false;
    Vec3 beacon;
    float seconds = 0;
};

class Soundscape {
public:
    bool start();
    void update(const Listening &listening, float dt);
    void step(Vec3 at, Ground ground, float loudness);
    void land(Vec3 at, float strength);
    void clink(Vec3 at);
    void ignite(Vec3 at);
    std::string answer(const std::vector<std::string> &words);
    int steps() const { return steps_; }
    int effects() const { return effects_; }
    bool running() const { return started_; }

private:
    numen::audio::Engine engine_;
    bool started_ = false;
    std::uint32_t surfNear_ = 0, surfFar_ = 0, wind_ = 0, birds_ = 0, crickets_ = 0, fire_ = 0;
    std::uint32_t day_ = 0, dusk_ = 0, theme_ = 0;
    bool fanfare_ = false;
    bool sting_ = false;
    float gullClock_ = 4;
    float level_[6] = {0, 0, 0, 0, 0, 0};
    int steps_ = 0;
    int effects_ = 0;
    std::uint32_t seed_ = 1;
};

}
