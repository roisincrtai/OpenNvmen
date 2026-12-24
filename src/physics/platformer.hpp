#pragma once

#include "physics/tiles.hpp"

namespace numen::physics {

struct PlatformerTuning {
    float walkSpeed = 6.5f;
    float runSpeed = 10.5f;
    float groundAcceleration = 55;
    float runAcceleration = 32;
    float groundDeceleration = 60;
    float turnAcceleration = 110;
    float airAcceleration = 38;
    float airDeceleration = 14;
    float gravity = 58;
    float fallGravity = 92;
    float apexGravity = 34;
    float apexThreshold = 2.2f;
    float maxFall = 24;
    float jumpSpeed = 17.5f;
    float runJumpBonus = 1.6f;
    float jumpCut = 0.45f;
    float coyoteTime = 0.1f;
    float jumpBuffer = 0.12f;
    float landTime = 0.12f;
};

struct PlatformerInput {
    float move = 0;
    bool jump = false;
    bool run = false;
    bool down = false;
};

enum class Motion { Idle, Run, Jump, Fall, Land };

class PlatformerController {
public:
    Body2 body;
    PlatformerTuning tuning;
    Motion motion = Motion::Idle;
    bool grounded = false;
    bool facingRight = true;
    float coyote = 0;
    float buffered = 0;
    float landing = 0;
    float runTime = 0;
    float airTime = 0;
    float fallSpeed = 0;
    int jumps = 0;
    int carrier = -1;

    Contact2 step(const PlatformerInput &input, float dt, const TileGrid &grid, const std::vector<Solid2> &solids);
    void launch(float speed, bool cuttable);
    void place(Vec2 position);

private:
    bool held_ = false;
    bool cuttable_ = false;
};

const char *motionName(Motion motion);

}
