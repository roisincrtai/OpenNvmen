#pragma once

#include "math.hpp"

#include <cstdint>

namespace numen::navigation {

struct Agent {
    Vec3 position;
    Vec3 velocity;
    float maxSpeed = 10;
    float maxForce = 5;
    float mass = 1;

    Vec3 heading() const;
    float speed() const { return length(velocity); }
};

struct Frame {
    Vec3 forward{0, 0, -1};
    Vec3 up{0, 1, 0};
    Vec3 right{1, 0, 0};
};

Vec3 truncate(Vec3 v, float most);
Vec3 seek(const Agent &agent, Vec3 target);
Vec3 flee(const Agent &agent, Vec3 threat);
Vec3 arrive(const Agent &agent, Vec3 target, float slowing);
Vec3 predict(const Agent &other, Vec3 from, float speed, float most);
Vec3 pursue(const Agent &agent, const Agent &quarry, float most);
Vec3 evade(const Agent &agent, const Agent &threat, float most);
Vec3 wander(const Agent &agent, std::uint32_t seed, float time, float radius, float rate);
Vec3 separate(const Agent &agent, Vec3 neighbour, float radius);
Vec3 contain(const Agent &agent, Vec3 centre, float radius, float margin);
Vec3 avoid(const Agent &agent, Vec3 centre, float radius, float lookAhead);
Frame frame(Vec3 forward, Vec3 up);
Quat orientation(Vec3 forward, Vec3 up);
Vec3 slot(const Agent &leader, Vec3 up, Vec3 offset);
Vec3 hold(const Agent &agent, const Agent &leader, Vec3 up, Vec3 offset, float slowing);
bool threatened(const Agent &agent, const Agent &threat, float range, float cone);
bool inSights(const Agent &agent, Vec3 target, float range, float cone);
Vec3 intercept(Vec3 shooter, Vec3 shooterVelocity, Vec3 target, Vec3 targetVelocity, float projectileSpeed);
void integrate(Agent &agent, Vec3 force, float seconds);
Vec3 bank(Vec3 up, Vec3 velocity, Vec3 acceleration, float strength, float seconds);

}
