#include "physics/vehicle.hpp"

#include <stdexcept>

namespace numen::physics {

float TyreCurve::evaluate(float slip) const {
    float b = stiffness * slip;
    return std::sin(shape * std::atan(b - curvature * (b - std::atan(b))));
}

Vehicle::Vehicle(World &world, VehicleSettings settings) : world_(world), settings_(std::move(settings)) {
    if (!world_.valid(settings_.chassis)) throw std::invalid_argument("a vehicle needs a chassis body");
    if (settings_.wheels.empty()) throw std::invalid_argument("a vehicle needs wheels");
    if (settings_.gearbox.ratios.empty()) throw std::invalid_argument("a gearbox needs at least one forward ratio");
    settings_.up = normalize(settings_.up);
    settings_.forward = normalize(project(settings_.forward, settings_.up));
    for (const AntiRollBar &bar : settings_.antiRoll)
        if (bar.left < 0 || bar.right < 0 || std::size_t(bar.left) >= settings_.wheels.size() || std::size_t(bar.right) >= settings_.wheels.size())
            throw std::invalid_argument("an anti-roll bar joins wheels that do not exist");
    wheels_.resize(settings_.wheels.size());
    for (std::size_t i = 0; i < wheels_.size(); ++i) wheels_[i].length = settings_.wheels[i].maxLength;
    rpm_ = settings_.engine.idleRpm;
}

float Vehicle::curveTorque(float rpm) const {
    const auto &curve = settings_.engine.torqueCurve;
    if (curve.empty()) return 0;
    if (rpm <= curve.front().x) return curve.front().y;
    for (std::size_t i = 1; i < curve.size(); ++i)
        if (rpm <= curve[i].x) {
            float t = (rpm - curve[i - 1].x) / std::max(curve[i].x - curve[i - 1].x, 1e-3f);
            return curve[i - 1].y + (curve[i].y - curve[i - 1].y) * t;
        }
    return curve.back().y;
}

float Vehicle::ratio() const {
    const GearboxSettings &g = settings_.gearbox;
    if (gear_ > 0) return g.ratios[std::size_t(std::min(gear_, int(g.ratios.size())) - 1)] * g.finalDrive;
    if (gear_ < 0) return -g.reverse * g.finalDrive;
    return 0;
}

void Vehicle::setGear(int gear) {
    gear_ = std::clamp(gear, -1, int(settings_.gearbox.ratios.size()));
    shiftTimer_ = settings_.gearbox.shiftTime;
}

float Vehicle::speed() const {
    Pose p = world_.pose(settings_.chassis);
    return dot(world_.linearVelocity(settings_.chassis), p.rotate(settings_.forward));
}

void Vehicle::update(float dt) {
    if (!(dt > 0) || !world_.valid(settings_.chassis)) return;
    BodyId chassis = settings_.chassis;
    Pose pose = world_.pose(chassis);
    Vec3 up = normalize(pose.rotate(settings_.up));
    Vec3 down = -up;
    Vec3 heading = normalize(pose.rotate(settings_.forward));
    Vec3 axleLocal = cross(settings_.up, settings_.forward);
    float mass = world_.mass(chassis);
    Vec3 gravity = world_.settings().gravity;
    const EngineSettings &engine = settings_.engine;
    const GearboxSettings &box = settings_.gearbox;
    float throttle = std::clamp(input_.throttle, 0.0f, 1.0f);
    float brake = std::clamp(input_.brake, 0.0f, 1.0f);
    float handbrake = std::clamp(input_.handbrake, 0.0f, 1.0f);
    float steer = std::clamp(input_.steer, -1.0f, 1.0f);

    auto velocityAt = [&](BodyId body, Vec3 point) -> Vec3 {
        if (!body.valid() || !world_.valid(body)) return {};
        return world_.linearVelocity(body) + cross(world_.angularVelocity(body), point - world_.centreOfMass(body));
    };

    int driven = 0;
    float spin = 0;
    for (std::size_t i = 0; i < wheels_.size(); ++i)
        if (settings_.wheels[i].driven) {
            ++driven;
            spin += wheels_[i].angularVelocity;
        }
    if (driven > 0) spin /= float(driven);
    const float toRpm = 60.0f / (2.0f * kPi);

    shiftTimer_ = std::max(0.0f, shiftTimer_ - dt);
    float forwardSpeed = dot(world_.linearVelocity(chassis), heading);
    if (box.automatic && shiftTimer_ <= 0) {
        int top = int(box.ratios.size());
        float wheelRpm = std::fabs(spin * ratio()) * toRpm;
        if (input_.reverse) {
            if (gear_ >= 0 && forwardSpeed < 1.0f) setGear(-1);
        } else if (gear_ <= 0) {
            if (forwardSpeed > -1.0f && throttle > 0) setGear(1);
        } else if (wheelRpm > box.shiftUpRpm && gear_ < top) {
            setGear(gear_ + 1);
        } else if (gear_ > 1 && wheelRpm < box.shiftDownRpm) {
            float lower = box.ratios[std::size_t(gear_ - 2)] / box.ratios[std::size_t(gear_ - 1)];
            if (wheelRpm * lower < box.shiftUpRpm * 0.9f) setGear(gear_ - 1);
        }
    }
    float total = ratio();
    bool engaged = gear_ != 0 && shiftTimer_ <= 0 && driven > 0;
    float wheelRpm = std::fabs(spin * total) * toRpm;
    rpm_ = engaged ? std::max(engine.idleRpm, wheelRpm) : engine.idleRpm + throttle * (engine.maxRpm - engine.idleRpm);
    engineTorque_ = 0;
    if (engaged) {
        engineTorque_ = throttle * curveTorque(rpm_);
        if (wheelRpm > engine.idleRpm * 1.1f) engineTorque_ -= (1 - throttle) * engine.brakingTorque * wheelRpm;
        if (rpm_ >= engine.maxRpm) engineTorque_ = std::min(engineTorque_, -engine.brakingTorque * rpm_);
    }
    float driveTorque = engaged ? engineTorque_ * total * box.efficiency / float(driven) : 0.0f;
    float reflected = engaged ? engine.inertia * total * total / float(driven) : 0.0f;

    std::vector<float> force(wheels_.size(), 0);
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        const WheelSettings &ws = settings_.wheels[i];
        WheelState &st = wheels_[i];
        Vec3 mount = pose.apply(ws.position);
        QueryFilter filter;
        filter.mask = settings_.mask;
        filter.ignore = chassis;
        auto hit = world_.rayCast(mount, down, ws.maxLength + ws.radius, filter);
        if (hit && hit->distance - ws.radius <= ws.maxLength && dot(hit->normal, up) > 0.05f) {
            st.contact = true;
            st.length = std::max(hit->distance - ws.radius, ws.minLength);
            st.point = hit->point;
            st.normal = hit->normal;
            st.ground = hit->body;
        } else {
            st.contact = false;
            st.length = ws.maxLength;
            st.ground = {};
            st.normal = up;
            st.point = mount + down * (ws.maxLength + ws.radius);
        }
        st.compression = ws.restLength - st.length;
        if (st.contact) {
            float rate = dot(velocityAt(chassis, st.point) - velocityAt(st.ground, st.point), down);
            force[i] = ws.stiffness * st.compression + (rate > 0 ? ws.compressionDamping : ws.reboundDamping) * rate;
        }
    }
    for (const AntiRollBar &bar : settings_.antiRoll) {
        float d = wheels_[std::size_t(bar.left)].compression - wheels_[std::size_t(bar.right)].compression;
        if (wheels_[std::size_t(bar.left)].contact) force[std::size_t(bar.left)] += bar.stiffness * d;
        if (wheels_[std::size_t(bar.right)].contact) force[std::size_t(bar.right)] -= bar.stiffness * d;
    }
    float totalLoad = 0;
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        WheelState &st = wheels_[i];
        st.suspensionForce = st.contact ? std::max(force[i], 0.0f) : 0.0f;
        st.load = st.suspensionForce * std::max(dot(up, st.normal), 0.0f);
        totalLoad += st.load;
        if (st.suspensionForce > 0) {
            world_.applyForceAt(chassis, up * st.suspensionForce, st.point);
            if (st.ground.valid() && world_.type(st.ground) == BodyType::Dynamic) world_.applyForceAt(st.ground, -up * st.suspensionForce, st.point);
        }
    }

    std::vector<Vec3> forwardAxis(wheels_.size()), sideAxis(wheels_.size());
    std::vector<float> capacity(wheels_.size(), 0);
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        const WheelSettings &ws = settings_.wheels[i];
        WheelState &st = wheels_[i];
        const TyreSettings &tyre = ws.tyre;
        st.steer = steer * ws.maxSteer;
        float inertia = 0.5f * ws.mass * ws.radius * ws.radius + (ws.driven ? reflected : 0.0f);
        float torque = ws.driven ? driveTorque : 0.0f;
        float brakeTorque = brake * ws.brakeTorque + handbrake * ws.handbrakeTorque;
        float omega = st.angularVelocity;
        auto applyBrake = [&](float w, float effective) {
            float stop = dt * brakeTorque / effective;
            if (std::fabs(w) <= stop) return 0.0f;
            return w - (w > 0 ? stop : -stop);
        };
        st.longitudinalForce = st.lateralForce = 0;
        st.slipRatio = st.slipAngle = 0;
        if (!st.contact || st.load <= 0) {
            omega = applyBrake(omega + dt * torque / inertia, inertia);
            omega *= 1.0f / (1.0f + dt * 0.1f);
            st.angularVelocity = omega;
            continue;
        }
        Vec3 n = st.normal;
        Vec3 wheelForward = Quat::axisAngle(up, st.steer).rotate(heading);
        Vec3 f = direction(project(wheelForward, n), heading);
        Vec3 s = direction(cross(n, f), cross(up, heading));
        Vec3 slipVelocity = velocityAt(chassis, st.point) - velocityAt(st.ground, st.point);
        float vx = dot(slipVelocity, f), vy = dot(slipVelocity, s);
        float denominator = std::max(std::fabs(vx), tyre.lowSpeed);
        float limit = tyre.friction * st.load;
        auto longitudinal = [&](float w) { return limit * tyre.longitudinal.evaluate((w * ws.radius - vx) / denominator); };
        float fx0 = longitudinal(omega);
        float epsilon = 1e-3f * std::max(1.0f, std::fabs(omega));
        float stiffness = std::max(0.0f, (longitudinal(omega + epsilon) - longitudinal(omega - epsilon)) / (2 * epsilon));
        float effective = inertia + dt * ws.radius * stiffness;
        float next = omega + dt * (torque - ws.radius * fx0) / effective;
        next = applyBrake(next, effective);
        float fx = std::clamp(fx0 + stiffness * (next - omega), -limit, limit);
        st.slipRatio = (omega * ws.radius - vx) / denominator;
        st.slipAngle = std::atan(vy / denominator);
        float fy = -limit * tyre.lateral.evaluate(st.slipAngle);
        float usage = std::sqrt(fx * fx + fy * fy) / std::max(limit, 1e-6f);
        if (usage > 1) {
            fx /= usage;
            fy /= usage;
        }
        float rolling = std::fabs(vx) > 0.05f ? -tyre.rollingResistance * st.load * (vx > 0 ? 1.0f : -1.0f) : -tyre.rollingResistance * st.load * vx / 0.05f;
        float share = totalLoad > 0 ? mass * st.load / totalLoad : 0.0f;
        float slow = std::clamp(1.0f - std::fabs(vx) / tyre.lowSpeed, 0.0f, 1.0f);
        float stopSide = -share * (vy / dt + dot(gravity, s));
        if (fy * stopSide > 0 && std::fabs(fy) > std::fabs(stopSide)) fy = stopSide;
        float lateralLimit = std::sqrt(std::max(limit * limit - fx * fx, 0.0f));
        fy = (1 - slow) * fy + slow * std::clamp(stopSide, -lateralLimit, lateralLimit);
        if (brakeTorque > 0 && next == 0) capacity[i] = std::min(limit, brakeTorque / ws.radius);
        st.angularVelocity = next;
        st.longitudinalForce = fx + rolling;
        st.lateralForce = fy;
        forwardAxis[i] = f;
        sideAxis[i] = s;
    }

    float headingSpeed = dot(world_.linearVelocity(chassis), heading);
    float stopping = -mass * (headingSpeed / dt + dot(gravity, heading));
    float held = 0, others = 0;
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        held += capacity[i];
        if (capacity[i] <= 0) others += wheels_[i].longitudinalForce * dot(forwardAxis[i], heading);
    }
    if (held > 0) {
        float slow = std::clamp(1.0f - std::fabs(headingSpeed) / settings_.wheels[0].tyre.lowSpeed, 0.0f, 1.0f);
        float grip = std::clamp(stopping - others, -held, held);
        for (std::size_t i = 0; i < wheels_.size(); ++i)
            if (capacity[i] > 0) {
                float align = std::max(dot(forwardAxis[i], heading), 0.1f);
                wheels_[i].longitudinalForce = (1 - slow) * wheels_[i].longitudinalForce + slow * grip * capacity[i] / held / align;
            }
    }
    float pushing = 0;
    for (std::size_t i = 0; i < wheels_.size(); ++i) pushing += wheels_[i].longitudinalForce * dot(forwardAxis[i], heading);
    float scale = pushing * stopping > 0 && std::fabs(pushing) > std::fabs(stopping) ? stopping / pushing : 1.0f;
    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        WheelState &st = wheels_[i];
        if (!st.contact || st.load <= 0) continue;
        st.longitudinalForce *= scale;
        Vec3 tyreForce = forwardAxis[i] * st.longitudinalForce + sideAxis[i] * st.lateralForce;
        world_.applyForceAt(chassis, tyreForce, st.point);
        if (st.ground.valid() && world_.type(st.ground) == BodyType::Dynamic) world_.applyForceAt(st.ground, -tyreForce, st.point);
    }

    Vec3 v = world_.linearVelocity(chassis);
    if (settings_.drag > 0) world_.applyForce(chassis, v * (-settings_.drag * length(v)));

    for (std::size_t i = 0; i < wheels_.size(); ++i) {
        const WheelSettings &ws = settings_.wheels[i];
        WheelState &st = wheels_[i];
        st.angle = std::remainder(st.angle + st.angularVelocity * dt, 2.0f * kPi);
        Quat local = Quat::axisAngle(settings_.up, st.steer) * Quat::axisAngle(axleLocal, st.angle);
        st.pose = {pose.apply(ws.position) + down * st.length, (pose.rotation * local).normalized()};
    }
}

}
