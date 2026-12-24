#pragma once

#include "audio/engine.hpp"
#include "math.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace farlight {

using numen::Vec3;

struct Hearing {
    Vec3 listener;
    Vec3 forward{0, 0, -1};
    Vec3 ship;
    Vec3 velocity;
    float thrust = 0;
    float turning = 0;
    float locking = 0;
    bool locked = false;
    bool title = true;
    bool playing = false;
    bool won = false;
    bool lost = false;
    bool alarm = false;
    Vec3 raiders[4];
    float raiderLevel[4] = {};
};

enum class Cue { Cannon, Hostile, Launch, Blast, Big, Hit, Struck, Clank };

class Soundscape {
public:
    bool start();
    void update(const Hearing &hearing, float dt);
    void cue(Cue cue, Vec3 at, float strength);
    void beep(bool high);
    std::string answer(const std::vector<std::string> &words);
    int effects() const { return effects_; }
    bool running() const { return started_; }

private:
    numen::audio::Engine engine_;
    bool started_ = false;
    std::uint32_t thrust_ = 0, hum_ = 0, rcs_ = 0, tone_ = 0, lockTone_ = 0, alarm_ = 0, space_ = 0;
    std::uint32_t raiders_[4] = {};
    std::uint32_t battle_ = 0, theme_ = 0;
    bool fanfare_ = false, sting_ = false;
    float level_[6] = {};
    int effects_ = 0;
    std::uint32_t seed_ = 1;
};

}
