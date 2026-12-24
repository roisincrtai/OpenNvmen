#pragma once

#include "audio/engine.hpp"
#include "motor.hpp"
#include "math.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace dustline {

using numen::Vec3;

enum class Impact { Straw, Steel, Timber, Snap, Body, Landing };

struct Hearing {
    Vec3 listener;
    Vec3 forward{0, 0, 1};
    Vec3 car;
    Vec3 velocity;
    float rpm = 900;
    float throttle = 0;
    float speed = 0;
    float slip = 0;
    float rolling = 0;
    float gearSpeed = 0;
    bool title = true;
    bool racing = false;
    bool finished = false;
    bool lost = false;
};

class Soundscape {
public:
    bool start();
    void update(const Hearing &hearing, float dt);
    void impact(Impact kind, Vec3 at, float strength);
    void pop(Vec3 at);
    void ping(Vec3 at);
    void beep(bool high);
    std::string answer(const std::vector<std::string> &words);
    int effects() const { return effects_; }
    bool running() const { return started_; }
    long firings() const { return motor_ ? motor_->firings() : 0; }

private:
    numen::audio::Engine engine_;
    bool started_ = false;
    std::shared_ptr<Motor> motor_;
    std::uint32_t engineVoice_ = 0, roll_ = 0, scrub_ = 0, wind_ = 0, birds_ = 0, breeze_ = 0;
    std::uint32_t stage_ = 0, theme_ = 0;
    bool fanfare_ = false, sting_ = false;
    float level_[10] = {};
    float lastThrottle_ = 0;
    int effects_ = 0;
    std::uint32_t seed_ = 1;
};

}
