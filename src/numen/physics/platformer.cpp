#include "physics/platformer.hpp"

#include <algorithm>
#include <cmath>

namespace numen::physics {

namespace {

float approach(float value, float target, float amount) {
    if (value < target) return std::min(value + amount, target);
    return std::max(value - amount, target);
}

}

const char *motionName(Motion m) {
    switch (m) {
    case Motion::Idle: return "idle";
    case Motion::Run: return "run";
    case Motion::Jump: return "jump";
    case Motion::Fall: return "fall";
    case Motion::Land: return "land";
    }
    return "idle";
}

void PlatformerController::place(Vec2 position) {
    body.position = position;
    body.velocity = {};
    motion = Motion::Idle;
    grounded = false;
    coyote = buffered = landing = runTime = airTime = 0;
    carrier = -1;
    held_ = false;
    cuttable_ = false;
}

void PlatformerController::launch(float speed, bool cuttable) {
    body.velocity.y = speed;
    grounded = false;
    coyote = 0;
    cuttable_ = cuttable;
    motion = Motion::Jump;
    ++jumps;
}

Contact2 PlatformerController::step(const PlatformerInput &in, float dt, const TileGrid &grid, const std::vector<Solid2> &solids) {
    const PlatformerTuning &t = tuning;
    float axis = std::clamp(in.move, -1.0f, 1.0f);
    bool pressed = in.jump && !held_;
    held_ = in.jump;
    if (pressed) buffered = t.jumpBuffer;
    else buffered = std::max(0.0f, buffered - dt);

    if (std::fabs(axis) > 0.01f) facingRight = axis > 0;
    bool running = in.run && std::fabs(axis) > 0.01f;
    runTime = running && grounded ? runTime + dt : (grounded ? 0 : runTime);
    float ramp = std::clamp(runTime / 0.6f, 0.0f, 1.0f);
    float top = (running ? t.walkSpeed + (t.runSpeed - t.walkSpeed) * ramp : t.walkSpeed) * std::fabs(axis);
    float target = axis >= 0 ? top : -top;
    float &vx = body.velocity.x;
    float accel;
    if (grounded) {
        if (std::fabs(axis) < 0.01f) accel = t.groundDeceleration;
        else if (vx * target < 0) accel = t.turnAcceleration;
        else accel = std::fabs(vx) > t.walkSpeed ? t.runAcceleration : t.groundAcceleration;
    } else {
        accel = std::fabs(axis) < 0.01f ? t.airDeceleration : t.airAcceleration;
        if (std::fabs(vx) > std::fabs(target) && vx * target > 0) accel = t.airDeceleration;
    }
    vx = approach(vx, target, accel * dt);

    if (grounded) coyote = t.coyoteTime;
    else coyote = std::max(0.0f, coyote - dt);

    if (buffered > 0 && (grounded || coyote > 0)) {
        float bonus = t.runJumpBonus * std::clamp((std::fabs(vx) - t.walkSpeed) / std::max(t.runSpeed - t.walkSpeed, 0.01f), 0.0f, 1.0f);
        launch(t.jumpSpeed + bonus, true);
        buffered = 0;
    }

    float &vy = body.velocity.y;
    if (cuttable_ && !in.jump && vy > 0) {
        vy *= t.jumpCut;
        cuttable_ = false;
    }
    float g = vy < 0 ? t.fallGravity : t.gravity;
    if (in.jump && std::fabs(vy) < t.apexThreshold && !grounded) g = t.apexGravity;
    vy = std::max(vy - g * dt, -t.maxFall);
    if (vy <= 0) cuttable_ = false;

    Vec2 delta = body.velocity * dt;
    if (carrier >= 0 && carrier < static_cast<int>(solids.size()) && grounded) {
        Vec2 ride = solids[static_cast<std::size_t>(carrier)].velocity * dt;
        delta.x += ride.x;
        if (vy <= 0) delta.y += ride.y;
    }
    MoveOptions options;
    options.dropThrough = in.down && grounded && !in.jump;
    if (options.dropThrough) {
        vy = std::min(vy, -3.0f);
        delta.y = std::min(delta.y, vy * dt);
    }
    float wasFalling = vy;
    Contact2 contact = move(body, delta, grid, solids, options);
    bool was = grounded;
    if (contact.ground && vy <= 0) {
        grounded = true;
        vy = 0;
        carrier = contact.carrier;
    } else {
        grounded = false;
        carrier = -1;
    }
    if (contact.ceiling && vy > 0) vy = 0;
    if ((contact.left && vx < 0) || (contact.right && vx > 0)) vx = 0;

    if (grounded) {
        if (!was && airTime > 0.08f) {
            landing = t.landTime;
            fallSpeed = -wasFalling;
        }
        airTime = 0;
        landing = std::max(0.0f, landing - dt);
        if (landing > 0) motion = Motion::Land;
        else motion = std::fabs(vx) > 0.3f ? Motion::Run : Motion::Idle;
    } else {
        airTime += dt;
        motion = vy > 0 ? Motion::Jump : Motion::Fall;
    }
    return contact;
}

}
