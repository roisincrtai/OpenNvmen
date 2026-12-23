#include "../check.hpp"
#include "physics/physics.hpp"
#include "physics/vehicle.hpp"

#include <optional>
#include <string>

using namespace numen;
using namespace numen::physics;
using numen::testing::check;

namespace {

constexpr float g = 9.81f;
constexpr float chassisMass = 1500;
constexpr float springRate = 35000;

struct Car {
    World world;
    BodyId chassis;
    std::optional<Vehicle> vehicle;
    Quat tilt;

    explicit Car(bool antiRoll = true, float slope = 0, float height = 0.75f) {
        tilt = Quat::axisAngle({1, 0, 0}, slope);
        BodySettings floor;
        floor.shape = Shape::box({500, 0.5f, 500});
        floor.type = BodyType::Static;
        floor.position = tilt.rotate({0, -0.5f, 0});
        floor.rotation = tilt;
        floor.friction = 1;
        world.createBody(floor);
        BodySettings body;
        body.shape = Shape::box({0.85f, 0.25f, 2.1f});
        body.mass = chassisMass;
        body.position = tilt.rotate({0, height, 0});
        body.rotation = tilt;
        body.allowSleep = false;
        chassis = world.createBody(body);
        VehicleSettings s;
        s.chassis = chassis;
        for (float z : {1.35f, -1.35f})
            for (float x : {0.8f, -0.8f}) {
                WheelSettings w;
                w.position = {x, -0.1f, z};
                w.stiffness = springRate;
                w.maxSteer = z > 0 ? 0.6f : 0.0f;
                w.driven = z < 0;
                w.handbrakeTorque = z < 0 ? 2500.0f : 0.0f;
                s.wheels.push_back(w);
            }
        if (antiRoll) s.antiRoll = {{0, 1, 20000}, {2, 3, 15000}};
        vehicle.emplace(world, s);
    }

    void step(const VehicleInput &input) {
        vehicle->setInput(input);
        vehicle->update(world.settings().timeStep);
        world.step();
    }
    void run(const VehicleInput &input, float seconds) {
        int steps = int(std::lround(seconds / world.settings().timeStep));
        for (int i = 0; i < steps; ++i) step(input);
    }
    Vec3 position() const { return world.position(chassis); }
    float roll() const { return std::asin(std::clamp(dot(world.rotation(chassis).rotate({1, 0, 0}), tilt.rotate({0, 1, 0})), -1.0f, 1.0f)); }
};

void resting() {
    Car car;
    car.run({}, 3);
    float expected = chassisMass * g / (4 * springRate);
    bool even = true;
    float loads = 0;
    for (std::size_t i = 0; i < car.vehicle->wheelCount(); ++i) {
        const WheelState &w = car.vehicle->wheel(i);
        even = even && w.contact && std::fabs(w.compression - expected) < 0.05f * expected;
        loads += w.load;
    }
    check(even, "a parked car settles each spring by its quarter of the weight: " + std::to_string(car.vehicle->wheel(0).compression) + " against " + std::to_string(expected));
    check(std::fabs(loads - chassisMass * g) < 0.01f * chassisMass * g, "the wheels carry the car's weight: " + std::to_string(loads / (chassisMass * g)));
    Vec3 p = car.position();
    check(std::fabs(p.x) < 0.01f && std::fabs(p.z) < 0.01f, "and it does not creep");
    check(near(car.vehicle->wheel(0).pose.position.y, 0.33f, 0.01f) && near(car.vehicle->wheel(2).pose.position.y, 0.33f, 0.01f), "a wheel's centre sits one radius above the road");
    check(std::fabs(car.vehicle->speed()) < 1e-3f && std::fabs(car.vehicle->wheel(2).angularVelocity) < 1e-2f, "and it stands still");
}

float accelerate(Car &car, float target, float limit) {
    VehicleInput go;
    go.throttle = 1;
    float t = 0, dt = car.world.settings().timeStep;
    while (car.vehicle->speed() < target && t < limit) {
        car.step(go);
        t += dt;
    }
    return t;
}

void driving() {
    Car car;
    VehicleInput go;
    go.throttle = 1;
    car.run(go, 1);
    float early = car.vehicle->speed();
    check(early > 2 && early < 1.05f * g, "full throttle accelerates the car, but no faster than the tyres' grip allows: " + std::to_string(early) + " m/s after 1 s");
    int most = 0;
    float rpm = 0;
    for (int i = 0; i < 540; ++i) {
        car.step(go);
        most = std::max(most, car.vehicle->gear());
        rpm = std::max(rpm, car.vehicle->rpm());
    }
    check(car.vehicle->speed() > 25, "it reaches motorway speed in ten seconds: " + std::to_string(car.vehicle->speed()));
    check(most >= 3, "changing up through the gears: " + std::to_string(most));
    check(rpm <= car.vehicle->settings().engine.maxRpm + 1, "without passing the rev limit");
    check(std::fabs(car.position().x) < 0.5f, "and drives straight");

    Car stop;
    accelerate(stop, 20, 20);
    float v0 = stop.vehicle->speed();
    float start = stop.position().z;
    VehicleInput brake;
    brake.brake = 1;
    float t = 0, dt = stop.world.settings().timeStep;
    while (stop.vehicle->speed() > 0.05f && t < 10) {
        stop.step(brake);
        t += dt;
    }
    float distance = stop.position().z - start;
    float deceleration = v0 * v0 / (2 * distance);
    check(deceleration < 1.05f * g && deceleration > 0.6f * g, "a car braking from 20 m/s stops with the deceleration its tyres can give: " + std::to_string(deceleration / g) + " g");
    Vec3 parked = stop.position();
    stop.run(brake, 2);
    check(length(stop.position() - parked) < 0.02f && std::fabs(stop.vehicle->speed()) < 0.02f, "and stays stopped without rolling back");
}

void cornering() {
    auto turn = [](bool bars, float &lateral, float &roll) {
        Car car(bars);
        accelerate(car, 15, 20);
        VehicleInput in;
        in.throttle = 0.25f;
        in.steer = 0.15f;
        lateral = 0;
        roll = 0;
        for (int i = 0; i < 360; ++i) {
            car.step(in);
            if (i > 180) {
                float yaw = dot(car.world.angularVelocity(car.chassis), car.world.rotation(car.chassis).rotate({0, 1, 0}));
                lateral = std::max(lateral, std::fabs(yaw * length(car.world.linearVelocity(car.chassis))));
                roll = std::max(roll, std::fabs(car.roll()));
            }
        }
    };
    float lateral = 0, roll = 0, freeLateral = 0, freeRoll = 0;
    turn(true, lateral, roll);
    turn(false, freeLateral, freeRoll);
    check(lateral > 2 && lateral < 1.05f * g, "a car in a steady turn corners within its grip: " + std::to_string(lateral / g) + " g");
    check(roll > 0.002f && roll < 0.15f, "and leans in the turn: " + std::to_string(roll));
    check(roll < 0.9f * freeRoll, "anti-roll bars make it lean less: " + std::to_string(roll) + " against " + std::to_string(freeRoll));
}

void slopes() {
    float slope = 10 * kPi / 180;
    Car held(true, slope);
    VehicleInput park;
    park.handbrake = 1;
    held.run(park, 1);
    Vec3 settled = held.position();
    held.run(park, 4);
    check(length(held.position() - settled) < 0.02f, "the handbrake holds a car on a ten-degree slope: " + std::to_string(length(held.position() - settled)));

    Car rolling(true, slope);
    rolling.vehicle->setGear(0);
    rolling.vehicle->settings().gearbox.automatic = false;
    rolling.run({}, 5);
    float travelled = length(rolling.position() - rolling.tilt.rotate({0, 0.75f, 0}));
    float free = 0.5f * g * (std::sin(slope) - 0.012f * std::cos(slope)) * 25;
    check(travelled > 0.5f * free && travelled < 1.05f * free, "in neutral without brakes it rolls down as gravity and rolling resistance allow: " + std::to_string(travelled) + " against " + std::to_string(free));
}

void dropping() {
    Car car(true, 0, 1.05f);
    float lowest = INFINITY, highest = -INFINITY;
    bool bounced = false;
    for (int i = 0; i < 180; ++i) {
        car.step({});
        float y = car.position().y;
        if (y < lowest) lowest = y;
        if (car.world.linearVelocity(car.chassis).y > 0) bounced = true;
        if (bounced) highest = std::max(highest, y);
    }
    check(highest < 1.05f - 0.15f, "a dropped car rebounds far less than it fell: " + std::to_string(highest));
    check(lowest > 0.3f, "without the body touching the road: " + std::to_string(lowest));
    check(std::fabs(car.world.linearVelocity(car.chassis).y) < 0.01f, "the dampers settle it");
}

void determinism() {
    auto once = [] {
        Car car;
        VehicleInput in;
        in.throttle = 0.8f;
        in.steer = 0.4f;
        car.run(in, 3);
        Pose p = car.world.pose(car.chassis);
        return std::vector<float>{p.position.x, p.position.y, p.position.z, p.rotation.x, p.rotation.y, p.rotation.z, p.rotation.w, car.vehicle->wheel(2).angularVelocity};
    };
    check(once() == once(), "two identical drives are bit for bit the same");
}

}

int main() {
    resting();
    driving();
    cornering();
    slopes();
    dropping();
    determinism();
    return numen::testing::finish("physics vehicle");
}
