#pragma once

#include "physics/world.hpp"

#include <vector>

namespace numen::physics {

struct TyreCurve {
    float stiffness = 10;
    float shape = 1.65f;
    float curvature = 0.97f;
    float evaluate(float slip) const;
};

struct TyreSettings {
    float friction = 1.0f;
    TyreCurve longitudinal{10, 1.65f, 0.97f};
    TyreCurve lateral{12, 1.3f, -0.5f};
    float rollingResistance = 0.012f;
    float lowSpeed = 2.0f;
};

struct WheelSettings {
    Vec3 position;
    float radius = 0.33f;
    float width = 0.22f;
    float mass = 18;
    float restLength = 0.35f;
    float minLength = 0.12f;
    float maxLength = 0.45f;
    float stiffness = 35000;
    float compressionDamping = 3000;
    float reboundDamping = 4000;
    float maxSteer = 0;
    bool driven = false;
    float brakeTorque = 2000;
    float handbrakeTorque = 0;
    TyreSettings tyre;
};

struct AntiRollBar {
    int left = 0, right = 1;
    float stiffness = 20000;
};

struct EngineSettings {
    std::vector<Vec2> torqueCurve{{800, 180}, {1500, 230}, {2500, 280}, {3500, 310}, {4500, 320}, {5500, 300}, {6500, 260}};
    float idleRpm = 850;
    float maxRpm = 6500;
    float inertia = 0.2f;
    float brakingTorque = 0.012f;
};

struct GearboxSettings {
    std::vector<float> ratios{3.6f, 2.2f, 1.5f, 1.15f, 0.92f, 0.78f};
    float reverse = 3.4f;
    float finalDrive = 3.7f;
    float efficiency = 0.92f;
    bool automatic = true;
    float shiftUpRpm = 5800;
    float shiftDownRpm = 2400;
    float shiftTime = 0.25f;
};

struct VehicleSettings {
    BodyId chassis;
    std::vector<WheelSettings> wheels;
    std::vector<AntiRollBar> antiRoll;
    EngineSettings engine;
    GearboxSettings gearbox;
    Vec3 up{0, 1, 0};
    Vec3 forward{0, 0, 1};
    float drag = 0.38f;
    std::uint32_t mask = 0xffffffffu;
};

struct VehicleInput {
    float throttle = 0;
    float brake = 0;
    float steer = 0;
    float handbrake = 0;
    bool reverse = false;
};

struct WheelState {
    bool contact = false;
    BodyId ground;
    Vec3 point, normal;
    float length = 0;
    float compression = 0;
    float load = 0;
    float suspensionForce = 0;
    float steer = 0;
    float angularVelocity = 0;
    float angle = 0;
    float slipRatio = 0;
    float slipAngle = 0;
    float longitudinalForce = 0;
    float lateralForce = 0;
    Pose pose;
};

class Vehicle {
public:
    Vehicle(World &world, VehicleSettings settings);

    const VehicleSettings &settings() const { return settings_; }
    VehicleSettings &settings() { return settings_; }
    BodyId chassis() const { return settings_.chassis; }
    void setInput(const VehicleInput &input) { input_ = input; }
    const VehicleInput &input() const { return input_; }
    void update(float seconds);

    std::size_t wheelCount() const { return wheels_.size(); }
    const WheelState &wheel(std::size_t index) const { return wheels_[index]; }
    float speed() const;
    float rpm() const { return rpm_; }
    int gear() const { return gear_; }
    void setGear(int gear);
    bool shifting() const { return shiftTimer_ > 0; }
    float engineTorque() const { return engineTorque_; }

private:
    float curveTorque(float rpm) const;
    float ratio() const;

    World &world_;
    VehicleSettings settings_;
    VehicleInput input_;
    std::vector<WheelState> wheels_;
    float rpm_ = 0;
    int gear_ = 1;
    float shiftTimer_ = 0;
    float engineTorque_ = 0;
};

}
