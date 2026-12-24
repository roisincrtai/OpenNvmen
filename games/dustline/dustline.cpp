#include "dustline.hpp"

#include "car.hpp"
#include "course.hpp"
#include "hud.hpp"
#include "sound.hpp"

#include "physics/vehicle.hpp"
#include "physics/world.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace dustline {

namespace physics = numen::physics;

namespace {

constexpr double kStep = 1.0 / 60.0;
constexpr int kLaps = 2;
constexpr float kLimit = 420;
constexpr float kCountdown = 3;
constexpr int kGrimeSteps = 32;

float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

float wrapAngle(float a) {
    while (a > numen::kPi) a -= 2 * numen::kPi;
    while (a < -numen::kPi) a += 2 * numen::kPi;
    return a;
}

std::string number(float v, int places = 3) {
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", places, double(v));
    return text;
}

std::string vector(Vec3 v) { return "[" + number(v.x) + "," + number(v.y) + "," + number(v.z) + "]"; }
std::string quoted(const std::string &s) { return "\"" + s + "\""; }

std::string stopwatch(float seconds) {
    seconds = std::max(seconds, 0.0f);
    int m = int(seconds / 60);
    float s = seconds - float(m) * 60;
    char text[32];
    std::snprintf(text, sizeof text, "%d:%05.2f", m, double(s));
    return text;
}

enum class Phase { Title, Countdown, Racing, Finished, Lost };

const char *phaseName(Phase p) {
    switch (p) {
    case Phase::Title: return "title";
    case Phase::Countdown: return "countdown";
    case Phase::Racing: return "racing";
    case Phase::Finished: return "finished";
    case Phase::Lost: return "lost";
    }
    return "title";
}

enum class View { Chase, Far, Bonnet };

numen::Transform toTransform(const physics::Pose &p) {
    numen::Transform t;
    t.position = p.position;
    t.rotation = p.rotation;
    return t;
}

struct Prop {
    PropKind kind;
    physics::BodyId body;
    Vec3 home;
    Quat homeRotation;
    Vec3 lastVelocity;
    float quiet = 0;
    bool knocked = false;
};

struct Event {
    Burst kind;
    Vec3 at;
    int size;
};

}

struct Game::State {
    Course course;
    physics::World world;
    physics::BodyId ground;
    std::unique_ptr<physics::Vehicle> car;
    Soundscape sound;
    std::vector<Prop> props;
    Phase phase = Phase::Title;
    bool demo = false;
    View view = View::Chase;
    double lastTime = -1;
    double clock = 0;
    double accumulator = 0;
    float raceTime = 0;
    float countdown = 0;
    int beeps = 0;
    float total = 0;
    float lastAlong = 0;
    int hint = 0;
    int nextGate = 1;
    int lap = 0;
    int gatesPassed = 0;
    float lastSplit = 0;
    std::vector<float> lapTimes;
    float checkpointTotal = -12;
    int knocked = 0;
    int breaks = 0;
    int resets = 0;
    int impacts = 0;
    long score = 0;
    float offTrack = 0;
    float upsideDown = 0;
    float airborne = 0;
    float fallSpeed = 0;
    Vec3 lastVelocity;
    float bodyQuiet = 0;
    float steer = 0;
    float slip = 0;
    float rolling = 0;
    float dirt = 0;
    int grime = 0;
    numen::render::Camera view3;
    Vec3 eye, look;
    float yawFollow = 0;
    float orbit = 0;
    float tilt = 0;
    float zoom = 1;
    float idleCamera = 10;
    bool cameraReady = false;
    std::string message;
    float messageUntil = 0;
    int revision = 0;
    std::string hudKey;
    numen::render::MeshData hud;
    std::vector<Event> pending, taken;
    float aspect = 1.7778f;
    bool startHeld = false, resetHeld = false, cameraHeld = false;
    bool aiming = false;
    float aimHold = 0;
    float demoStuck = 0;
    int unstuck = 0;

    State() {
        world.settings().substeps = 4;
        auto &f = course.field;
        physics::BodySettings g;
        g.type = physics::BodyType::Static;
        g.shape = physics::Shape::heightfield(f.columns, f.rows, f.heights, Vec3{f.spacing, 1, f.spacing});
        g.position = Vec3{f.origin.x, 0, f.origin.y};
        g.friction = 0.75f;
        ground = world.createBody(g);
        for (const Rock &r : course.rocks) {
            if (!r.solid) continue;
            physics::BodySettings rock;
            rock.type = physics::BodyType::Static;
            rock.shape = physics::Shape::sphere(r.radius * 0.85f);
            rock.position = r.centre;
            rock.friction = 0.6f;
            world.createBody(rock);
        }
        for (const Tree &t : course.trees) {
            Nearest n = course.nearest(t.root);
            if (n.distance > course.width * 0.5f + 40) continue;
            physics::BodySettings trunk;
            trunk.type = physics::BodyType::Static;
            trunk.shape = physics::Shape::capsule(2.0f, 0.24f);
            trunk.position = t.root + Vec3{0, 2.2f, 0};
            world.createBody(trunk);
        }
        for (std::size_t gi = 0; gi < course.gates.size(); ++gi) {
            const RoadSample &s = course.at(course.gates[gi]);
            for (float sign : {-1.0f, 1.0f}) {
                Vec3 foot = s.position + s.side * (sign * (course.width * 0.5f + 1.6f));
                physics::BodySettings post;
                post.type = physics::BodyType::Static;
                post.shape = physics::Shape::box(Vec3{0.18f, 2.2f, 0.18f});
                post.position = Vec3{foot.x, course.height(Vec2{foot.x, foot.z}) + 2.0f, foot.z};
                world.createBody(post);
            }
        }
        std::vector<Vec3> drumPoints;
        Vec3 de = propHalfExtents(PropKind::Drum);
        for (int k = 0; k < 16; ++k) {
            float a = float(k) / 16 * 2 * numen::kPi;
            for (float y : {-de.y, de.y}) drumPoints.push_back(Vec3{std::cos(a) * de.x, y, std::sin(a) * de.x});
        }
        physics::Shape drum = physics::Shape::hull(drumPoints);
        for (const PropPlace &p : course.props) {
            physics::BodySettings b;
            b.type = physics::BodyType::Dynamic;
            Vec3 e = propHalfExtents(p.kind);
            b.shape = p.kind == PropKind::Drum ? drum : physics::Shape::box(e);
            b.mass = propMass(p.kind);
            b.position = p.position;
            b.rotation = p.rotation;
            b.friction = p.kind == PropKind::Bale ? 0.85f : p.kind == PropKind::Drum ? 0.45f : 0.6f;
            b.restitution = p.kind == PropKind::Drum ? 0.25f : 0.05f;
            b.angularDamping = 0.1f;
            b.awake = false;
            b.layer = 4;
            Prop prop;
            prop.kind = p.kind;
            prop.body = world.createBody(b);
            prop.home = p.position;
            prop.homeRotation = p.rotation;
            props.push_back(prop);
        }
        for (std::size_t i = 0; i < course.props.size(); ++i) {
            const PropPlace &p = course.props[i];
            if (p.kind == PropKind::Post) {
                physics::FixedJointSettings j;
                j.a = ground;
                j.b = props[i].body;
                j.anchor = p.position - Vec3{0, propHalfExtents(PropKind::Post).y - 0.2f, 0};
                physics::JointId id = world.createJoint(j);
                world.setBreakLimits(id, 7000, 1400);
            }
            if (p.kind == PropKind::Rail && p.post >= 0 && p.postB >= 0) {
                for (int post : {p.post, p.postB}) {
                    physics::FixedJointSettings j;
                    j.a = props[std::size_t(post)].body;
                    j.b = props[i].body;
                    Vec3 at = course.props[std::size_t(post)].position;
                    j.anchor = Vec3{at.x, p.position.y, at.z};
                    physics::JointId id = world.createJoint(j);
                    world.setBreakLimits(id, 2600, 450);
                }
            }
        }
        placeCar(course.length - 14);
    }

    void placeCar(float distance) {
        const RoadSample &s = course.at(distance);
        Vec3 at = s.position;
        at.y = course.height(Vec2{at.x, at.z}) - carGround() + 0.08f;
        Quat yaw = Quat::axisAngle(Vec3{0, 1, 0}, std::atan2(s.tangent.x, s.tangent.z));
        placeCarAt(at, yaw);
        hint = course.indexAt(distance);
        lastAlong = s.distance;
    }

    void placeCarAt(Vec3 at, Quat rotation) {
        if (car) {
            physics::BodyId c = car->chassis();
            world.setPose(c, at, rotation);
            world.setLinearVelocity(c, Vec3{});
            world.setAngularVelocity(c, Vec3{});
            world.wake(c);
            car = std::make_unique<physics::Vehicle>(world, car->settings());
        } else {
            car = std::make_unique<physics::Vehicle>(world, carSettings(world, at, rotation));
        }
        lastVelocity = {};
        cameraReady = false;
        steer = 0;
    }

    Vec3 carPosition() const { return world.position(car->chassis()); }
    Quat carRotation() const { return world.rotation(car->chassis()); }
    Vec3 carForward() const { return carRotation().rotate(Vec3{0, 0, 1}); }
    Vec3 carLeft() const { return carRotation().rotate(Vec3{1, 0, 0}); }
    Vec3 carUp() const { return carRotation().rotate(Vec3{0, 1, 0}); }

    void say(const std::string &text, float seconds) {
        message = text;
        messageUntil = float(clock) + seconds;
    }

    void resetProps() {
        for (std::size_t i = 0; i < props.size(); ++i) {
            Prop &p = props[i];
            if (!world.valid(p.body)) continue;
            world.setPose(p.body, p.home, p.homeRotation);
            world.setLinearVelocity(p.body, Vec3{});
            world.setAngularVelocity(p.body, Vec3{});
            world.sleep(p.body);
            p.knocked = false;
            p.lastVelocity = {};
        }
    }

    void begin() {
        resetProps();
        placeCar(course.length - 14);
        phase = Phase::Countdown;
        countdown = kCountdown;
        dirt = 0;
        grime = 0;
        beeps = 0;
        raceTime = 0;
        total = -14;
        lastAlong = course.length - 14;
        nextGate = 1;
        lap = 0;
        gatesPassed = 0;
        lapTimes.clear();
        checkpointTotal = -14;
        knocked = 0;
        breaks = 0;
        resets = 0;
        score = 0;
        offTrack = 0;
        upsideDown = 0;
        say("", 0);
    }

    void respawn() {
        float at = std::max(checkpointTotal, -14.0f);
        float s = std::fmod(at + course.length * 4, course.length);
        placeCar(s);
        total = at;
        lastAlong = course.at(s).distance;
        ++resets;
        if (phase == Phase::Racing) {
            raceTime += 5;
            say("RECOVERED  +5.0 S", 2.5f);
        }
        offTrack = 0;
        upsideDown = 0;
    }

    void unstick() {
        float s = std::fmod(lastAlong + 9 + course.length, course.length);
        placeCar(s);
        total += 9;
        lastAlong = course.at(s).distance;
        offTrack = 0;
        upsideDown = 0;
        demoStuck = 0;
        ++unstuck;
    }

    void track(float dt) {
        Vec3 p = carPosition();
        Nearest n = course.nearest(p, hint, 60);
        if (n.distance > 30) n = course.nearest(p);
        hint = n.index;
        float along = std::fmod(n.along + course.length, course.length);
        float delta = along - lastAlong;
        if (delta > course.length * 0.5f) delta -= course.length;
        if (delta < -course.length * 0.5f) delta += course.length;
        total += delta;
        lastAlong = along;
        bool off = n.distance > course.width * 0.5f + 22;
        offTrack = off ? offTrack + dt : 0;
        upsideDown = carUp().y < 0.25f ? upsideDown + dt : 0;
        if (phase != Phase::Racing) return;
        float gateTotal = float(lap) * course.length + (nextGate < int(course.gates.size()) ? course.gates[std::size_t(nextGate)] : course.length);
        if (total >= gateTotal) {
            checkpointTotal = gateTotal;
            ++gatesPassed;
            sound.beep(false);
            if (nextGate >= int(course.gates.size())) {
                lapTimes.push_back(raceTime - (lapTimes.empty() ? 0.0f : [&] {
                    float sum = 0;
                    for (float t : lapTimes) sum += t;
                    return sum;
                }()));
                ++lap;
                nextGate = 1;
                if (lap >= kLaps) {
                    finish();
                    return;
                }
                say("LAP " + std::to_string(lap) + "  " + stopwatch(lapTimes.back()), 3);
            } else {
                say("SPLIT " + std::to_string(gatesPassed) + "  " + stopwatch(raceTime), 2.5f);
                ++nextGate;
            }
        }
        if (offTrack > 3 || upsideDown > 2.5f) respawn();
    }

    void finish() {
        phase = Phase::Finished;
        sound.beep(true);
        score = long(std::max(0.0f, kLimit - raceTime) * 25) + long(knocked) * 40;
        say("STAGE COMPLETE  " + stopwatch(raceTime), 10);
    }

    void autopilot(float &steerInput, float &throttle, float &brake) {
        Vec3 p = carPosition();
        Vec3 f = carForward();
        float speed = car->speed();
        float ahead = 6 + std::max(speed, 0.0f) * 0.75f;
        float s = std::fmod(lastAlong + ahead, course.length);
        Vec3 target = course.at(s).position;
        Vec3 to = target - p;
        to.y = 0;
        float l = numen::length(to);
        if (l < 0.1f) return;
        to = to / l;
        Vec3 flat = normalize(Vec3{f.x, 0, f.z});
        Vec3 left = normalize(Vec3{carLeft().x, 0, carLeft().z});
        float sinA = dot(to, left);
        float cosA = dot(to, flat);
        float alpha = std::atan2(sinA, cosA);
        float wheel = std::atan(2 * 2.54f * std::sin(alpha) / std::max(l, 3.0f));
        steerInput = std::clamp(wheel / 0.55f, -1.0f, 1.0f);
        float want = 1e9f;
        for (float d = 0; d < 60; d += 4) want = std::min(want, course.at(lastAlong + d + speed * 0.4f).speed * 0.9f + d * 0.08f);
        if (std::fabs(alpha) > 0.6f) want = std::min(want, 8.0f);
        float err = want - speed;
        throttle = std::clamp(0.35f + err * 0.3f, 0.0f, 1.0f);
        brake = err < -1.5f ? std::clamp(-err * 0.22f, 0.0f, 1.0f) : 0.0f;
        if (brake > 0) throttle = 0;
    }

    void physicsStep(float dt, const Controls &c) {
        clock += dt;
        float steerInput = c.steer, throttle = c.throttle, brake = c.brake;
        bool handbrake = c.handbrake;
        if (demo && phase == Phase::Racing) {
            autopilot(steerInput, throttle, brake);
            handbrake = false;
            demoStuck = std::fabs(car->speed()) < 1 && throttle > 0.3f ? demoStuck + dt : 0;
            if (demoStuck > 2.5f) unstick();
        }
        if (aiming) {
            steerInput = 0;
            throttle = std::max(throttle, 0.0f);
            aimHold -= dt;
            if (aimHold <= 0) aiming = false;
        }
        if (phase == Phase::Title || phase == Phase::Countdown) {
            steerInput = 0;
            brake = 1;
            throttle = phase == Phase::Countdown ? c.throttle : 0.0f;
        }
        if (phase == Phase::Finished || phase == Phase::Lost) {
            throttle = 0;
            brake = 0.6f;
            steerInput = 0;
        }
        float speed = car->speed();
        float rate = 2.6f;
        float reach = 1 / (1 + std::max(speed, 0.0f) / 28);
        float target = steerInput * (demo ? 1.0f : reach);
        steer += std::clamp(target - steer, -rate * dt, rate * dt);
        physics::VehicleInput in;
        in.steer = steer;
        in.handbrake = handbrake ? 1.0f : 0.0f;
        if (brake > 0.05f && speed < 0.8f && throttle < 0.05f && phase == Phase::Racing && !demo) {
            in.reverse = true;
            in.throttle = brake * 0.6f;
            in.brake = 0;
        } else {
            in.throttle = throttle;
            in.brake = brake;
        }
        car->setInput(in);
        car->update(dt);
        world.step();
        for (const physics::JointBreakEvent &e : world.jointBreakEvents()) {
            ++breaks;
            Vec3 at = world.valid(e.b) ? world.position(e.b) : carPosition();
            sound.impact(Impact::Snap, at, 0.9f);
            pending.push_back({Burst::Splinters, at, 50});
        }
        Vec3 v = world.linearVelocity(car->chassis());
        Vec3 dv = v - lastVelocity;
        Vec3 up = carUp();
        float lateralJolt = numen::length(dv - up * dot(dv, up)) / dt;
        bodyQuiet -= dt;
        if (lateralJolt > 45 && bodyQuiet <= 0) {
            sound.impact(Impact::Body, carPosition(), std::clamp(lateralJolt / 160, 0.2f, 1.0f));
            bodyQuiet = 0.25f;
            ++impacts;
        }
        lastVelocity = v;
        int contacts = 0;
        float slipNow = 0;
        for (std::size_t i = 0; i < car->wheelCount(); ++i) {
            const physics::WheelState &w = car->wheel(i);
            if (!w.contact) continue;
            ++contacts;
            slipNow = std::max(slipNow, std::max(std::fabs(w.slipRatio) * 2.2f, std::fabs(w.slipAngle) * 2.6f));
        }
        slip += (std::min(slipNow, 1.5f) - slip) * (1 - std::exp(-dt * 12));
        if (phase != Phase::Title) {
            float pace = smooth(2, 25, std::fabs(car->speed()));
            dirt = std::min(1.0f, dirt + dt * float(contacts) / 4 * (0.0022f * pace + 0.005f * std::min(slip, 1.0f)));
            grime = int(std::lround(dirt * float(kGrimeSteps)));
        }
        rolling = float(contacts) / float(std::max<std::size_t>(car->wheelCount(), 1));
        if (contacts == 0) {
            airborne += dt;
            fallSpeed = std::max(fallSpeed, -v.y);
        } else {
            if (airborne > 0.3f && fallSpeed > 1.5f) {
                sound.impact(Impact::Landing, carPosition(), std::clamp(fallSpeed / 6, 0.2f, 1.0f));
                pending.push_back({Burst::Dust, carPosition() + Vec3{0, carGround(), 0}, 60});
                dirt = std::min(1.0f, dirt + 0.01f * std::clamp(fallSpeed / 4, 0.3f, 1.5f));
            }
            airborne = 0;
            fallSpeed = 0;
        }
        for (Prop &p : props) {
            if (!world.valid(p.body) || !world.awake(p.body)) continue;
            Vec3 pv = world.linearVelocity(p.body);
            float jump = numen::length(pv - p.lastVelocity);
            p.lastVelocity = pv;
            p.quiet -= dt;
            Vec3 at = world.position(p.body);
            if (jump > 1.6f && p.quiet <= 0) {
                p.quiet = 0.12f;
                Impact kind = p.kind == PropKind::Bale ? Impact::Straw : p.kind == PropKind::Drum ? Impact::Steel : Impact::Timber;
                sound.impact(kind, at, jump / 9);
                ++impacts;
                if (p.kind == PropKind::Drum && jump > 4.5f) pending.push_back({Burst::Sparks, at, int(std::min(120.0f, jump * 12))});
                if (p.kind == PropKind::Bale && jump > 3.5f) pending.push_back({Burst::Straw, at, int(std::min(150.0f, jump * 15))});
                if ((p.kind == PropKind::Pallet || p.kind == PropKind::Rail) && jump > 5) pending.push_back({Burst::Splinters, at, 30});
            }
            if (!p.knocked) {
                Vec3 moved = at - p.home;
                Vec3 pu = world.rotation(p.body).rotate(Vec3{0, 1, 0});
                Vec3 hu = p.homeRotation.rotate(Vec3{0, 1, 0});
                if (numen::length(moved) > 0.4f || dot(pu, hu) < 0.85f) {
                    p.knocked = true;
                    ++knocked;
                }
            }
        }
        if (pending.size() > 64) pending.erase(pending.begin(), pending.begin() + long(pending.size() - 64));
        if (phase == Phase::Countdown) {
            countdown -= dt;
            int left = int(std::ceil(countdown));
            if (left < 3 - beeps + 1 && beeps < 3) {
                ++beeps;
                sound.beep(false);
            }
            if (countdown <= 0) {
                phase = Phase::Racing;
                sound.beep(true);
                say("GO", 1.2f);
            }
        } else if (phase == Phase::Racing) {
            raceTime += dt;
            if (raceTime > kLimit) {
                phase = Phase::Lost;
                say("OUT OF TIME", 10);
            }
        }
        track(dt);
    }

    void updateCamera(float dt, const Controls &c) {
        numen::render::Camera camera;
        camera.nearPlane = 0.1f;
        camera.farPlane = 30000;
        camera.verticalFov = 0.9f;
        if (phase == Phase::Title) {
            float a = float(clock) * 0.04f + 2.2f;
            camera.position = Vec3{60 + std::cos(a) * 260, 70, 40 + std::sin(a) * 260};
            camera.target = Vec3{60, -6, 40};
            camera.verticalFov = 0.75f;
            view3 = camera;
            cameraReady = false;
            return;
        }
        Vec3 p = carPosition();
        Vec3 f = carForward();
        float yaw = std::atan2(f.x, f.z);
        if (!cameraReady) yawFollow = yaw;
        yawFollow += wrapAngle(yaw - yawFollow) * (1 - std::exp(-dt * 4.5f));
        bool manual = std::fabs(c.orbit) > 1e-4f || std::fabs(c.tilt) > 1e-4f;
        orbit += c.orbit;
        tilt = std::clamp(tilt + c.tilt, -0.3f, 1.0f);
        zoom = std::clamp(zoom * (1 + c.zoom), 0.5f, 3.0f);
        idleCamera = manual ? 0 : idleCamera + dt;
        if (idleCamera > 2) {
            orbit *= std::exp(-dt * 1.5f);
            tilt *= std::exp(-dt * 1.5f);
        }
        if (phase == Phase::Finished || phase == Phase::Lost) orbit += dt * 0.25f;
        if (view == View::Bonnet && phase != Phase::Finished) {
            Quat r = carRotation();
            camera.position = p + r.rotate(Vec3{0, 0.98f, 0.35f});
            camera.target = p + r.rotate(Vec3{0, 0.9f, 20});
            camera.up = r.rotate(Vec3{0, 1, 0});
            camera.verticalFov = 1.0f;
            eye = camera.position;
            look = camera.target;
            cameraReady = true;
            view3 = camera;
            return;
        }
        float back = (view == View::Far ? 10.5f : 6.6f) * zoom;
        float high = (view == View::Far ? 3.4f : 2.1f) * zoom;
        float a = yawFollow + orbit;
        Vec3 dir{-std::sin(a), 0, -std::cos(a)};
        Vec3 position = p + dir * (back * std::cos(tilt)) + Vec3{0, high + back * std::sin(tilt), 0};
        float g = course.height(Vec2{position.x, position.z});
        position.y = std::max(position.y, g + 0.6f);
        Vec3 target = p + Vec3{0, 0.95f, 0} + Vec3{f.x, 0, f.z} * 2.5f;
        if (!cameraReady) {
            eye = position;
            look = target;
            cameraReady = true;
        }
        eye = eye + (position - eye) * (1 - std::exp(-dt * 9));
        look = look + (target - look) * (1 - std::exp(-dt * 16));
        camera.position = eye;
        camera.target = look;
        view3 = camera;
    }

    void buildHud() {
        Vec3 white{1.0f, 0.97f, 0.9f}, amber{1.0f, 0.62f, 0.18f}, dim{0.72f, 0.75f, 0.8f}, red{1.0f, 0.25f, 0.15f};
        float a = aspect;
        float kmh = std::fabs(car->speed()) * 3.6f;
        float rpm = car->rpm();
        int gear = car->gear();
        bool showMessage = !message.empty() && float(clock) < messageUntil;
        std::string key = std::string(phaseName(phase)) + "|" + std::to_string(int(kmh)) + "|" + std::to_string(int(rpm / 100)) + "|" +
                          std::to_string(gear) + "|" + std::to_string(int(raceTime * 10)) + "|" + std::to_string(lap) + "|" +
                          std::to_string(knocked) + "|" + (showMessage ? message : "") + "|" + std::to_string(int(std::ceil(countdown))) + "|" +
                          std::to_string(int(a * 100)) + (demo ? "d" : "") + std::to_string(int(view));
        if (key == hudKey) return;
        hudKey = key;
        ++revision;
        numen::render::MeshData m;
        if (phase == Phase::Title) {
            numen::games::addText(m, "DUSTLINE", Vec2{0, 0.42f}, 0.2f, 0.5f, white);
            numen::games::addText(m, "TWO LAPS OF A GRAVEL STAGE THROUGH AN OLD LIMESTONE QUARRY", Vec2{0, 0.25f}, 0.04f, 0.5f, dim);
            numen::games::addText(m, "BEAT THE CLOCK - EVERY BALE, DRUM AND FENCE YOU KNOCK DOWN SCORES", Vec2{0, 0.19f}, 0.04f, 0.5f, dim);
            numen::games::addText(m, "PRESS RETURN TO START", Vec2{0, -0.45f}, 0.055f, 0.5f, amber);
            numen::games::addText(m, "W THROTTLE   S BRAKE OR REVERSE   A D STEER   SPACE HANDBRAKE   R RECOVER   C CAMERA",
                                  Vec2{0, -0.62f}, 0.03f, 0.5f, dim);
            numen::games::addText(m, "MOUSE DRAG LOOKS AROUND   SCROLL ZOOMS   P PAUSES", Vec2{0, -0.68f}, 0.03f, 0.5f, dim);
            hud = m;
            return;
        }
        numen::games::addText(m, stopwatch(raceTime), Vec2{a - 0.08f, 0.86f}, 0.06f, 1, raceTime > kLimit - 30 ? red : white);
        numen::games::addText(m, "LAP " + std::to_string(std::min(lap + 1, kLaps)) + "/" + std::to_string(kLaps), Vec2{a - 0.08f, 0.76f}, 0.04f, 1,
                              white);
        numen::games::addText(m, "KNOCKED " + std::to_string(knocked), Vec2{-a + 0.08f, 0.86f}, 0.045f, 0, white);
        if (demo) numen::games::addText(m, "DEMO", Vec2{-a + 0.08f, 0.78f}, 0.04f, 0, amber);
        Vec2 gauge{a - 0.12f, -0.82f};
        numen::games::addText(m, std::to_string(int(kmh)), Vec2{gauge.x - 0.2f, gauge.y + 0.04f}, 0.09f, 1, white);
        numen::games::addText(m, "KM/H", Vec2{gauge.x - 0.2f, gauge.y - 0.06f}, 0.03f, 1, dim);
        std::string g = gear < 0 ? "R" : gear == 0 ? "N" : std::to_string(gear);
        numen::games::addText(m, g, Vec2{gauge.x, gauge.y + 0.02f}, 0.11f, 1, amber);
        float fill = std::clamp(rpm / 7400, 0.0f, 1.0f);
        numen::games::addBar(m, Vec2{gauge.x - 0.62f, gauge.y + 0.16f}, Vec2{gauge.x, gauge.y + 0.19f}, fill, fill > 0.88f ? red : amber,
                             Vec3{0.08f, 0.08f, 0.09f});
        if (phase == Phase::Countdown) {
            int left = std::max(1, int(std::ceil(countdown)));
            numen::games::addText(m, std::to_string(left), Vec2{0, 0.2f}, 0.22f, 0.5f, amber);
        }
        if (showMessage) numen::games::addText(m, message, Vec2{0, 0.5f}, 0.06f, 0.5f, amber);
        if (phase == Phase::Finished) {
            numen::games::addText(m, "SCORE " + std::to_string(score), Vec2{0, 0.2f}, 0.09f, 0.5f, white);
            for (std::size_t k = 0; k < lapTimes.size(); ++k)
                numen::games::addText(m, "LAP " + std::to_string(k + 1) + "  " + stopwatch(lapTimes[k]), Vec2{0, 0.06f - float(k) * 0.07f}, 0.045f,
                                      0.5f, dim);
            numen::games::addText(m, "PRESS RETURN TO RUN AGAIN", Vec2{0, -0.2f}, 0.04f, 0.5f, dim);
        }
        if (phase == Phase::Lost) numen::games::addText(m, "PRESS RETURN TO TRY AGAIN", Vec2{0, 0.1f}, 0.045f, 0.5f, dim);
        hud = m;
    }

    Hearing hearing() const {
        Hearing h;
        h.listener = view3.position;
        h.forward = view3.forward();
        h.car = carPosition();
        h.velocity = world.linearVelocity(car->chassis());
        h.rpm = car->rpm();
        h.throttle = car->input().throttle;
        h.speed = numen::length(h.velocity);
        h.slip = slip * rolling;
        h.rolling = rolling;
        h.gearSpeed = std::fabs(car->speed());
        h.title = phase == Phase::Title;
        h.racing = phase == Phase::Racing || phase == Phase::Countdown;
        h.finished = phase == Phase::Finished;
        h.lost = phase == Phase::Lost;
        return h;
    }

    void advance(double time, const Controls &c) {
        aspect = c.aspect;
        if (!sound.running()) sound.start();
        if (lastTime < 0) lastTime = time;
        double elapsed = std::clamp(time - lastTime, 0.0, 1.0);
        lastTime = time;
        if (c.start && !startHeld && phase != Phase::Racing && phase != Phase::Countdown) begin();
        startHeld = c.start;
        if (c.reset && !resetHeld && phase == Phase::Racing) respawn();
        resetHeld = c.reset;
        if (c.camera && !cameraHeld) view = View((int(view) + 1) % 3);
        cameraHeld = c.camera;
        accumulator += elapsed;
        int steps = 0;
        while (accumulator >= kStep && steps < 8) {
            accumulator -= kStep;
            physicsStep(float(kStep), c);
            Controls still;
            updateCamera(float(kStep), steps == 0 ? c : still);
            ++steps;
            if (steps % 2 == 0 || accumulator < kStep) sound.update(hearing(), float(kStep) * 2);
        }
        if (accumulator > kStep * 8) accumulator = 0;
        buildHud();
    }
};

Game::Game() : state_(std::make_shared<State>()) {}

std::vector<numen::render::MeshData> Game::terrain() const { return terrainMeshes(state_->course); }
numen::render::MeshData Game::road() const { return roadMesh(state_->course); }
numen::render::MeshData Game::gate(int index) const { return gateMesh(state_->course, index); }
int Game::gateCount() const { return int(state_->course.gates.size()); }
numen::render::MeshData Game::trees(int part, int parts) const { return treeMesh(state_->course, part, parts); }
numen::render::MeshData Game::rocks() const { return rockMesh(state_->course); }
numen::render::MeshData Game::body(int part) const { return carBody(float(state_->grime) / float(kGrimeSteps), part); }
int Game::bodyRevision() const { return state_->grime; }
numen::render::MeshData Game::wheel(int part) const { return carWheel(part); }
numen::render::SurfaceMaps Game::tyreMaps() const { return dustline::tyreMaps(); }
numen::render::MeshData Game::prop(int kind) const { return propMesh(PropKind(kind)); }
int Game::propCount() const { return int(state_->props.size()); }
int Game::propKind(int index) const { return int(state_->props[std::size_t(index)].kind); }

numen::Transform Game::propTransform(int index) const {
    const Prop &p = state_->props[std::size_t(index)];
    return toTransform(state_->world.pose(p.body));
}

numen::Transform Game::bodyTransform() const { return toTransform(state_->world.pose(state_->car->chassis())); }
numen::Transform Game::wheelTransform(int index) const { return toTransform(state_->car->wheel(std::size_t(index)).pose); }

void Game::advance(double time, const Controls &controls) { state_->advance(time, controls); }
numen::render::Camera Game::camera() const { return state_->view3; }

numen::render::Sun Game::sun() const {
    numen::render::Sun s;
    s.azimuth = 2.35f;
    s.elevation = 0.62f;
    return s;
}

numen::render::MeshData Game::hud() const { return state_->hud; }
numen::Transform Game::hudTransform() const { return numen::games::hudPlacement(state_->view3, 0.2f); }
int Game::hudRevision() const { return state_->revision; }

numen::Vec3 Game::dustOrigin() const {
    const State &s = *state_;
    Vec3 p = s.carPosition();
    Vec3 f = s.carForward();
    return p - f * 1.9f + Vec3{0, carGround() + 0.25f, 0};
}

numen::Vec3 Game::dustVelocity() const { return state_->world.linearVelocity(state_->car->chassis()) * 0.25f; }

float Game::dustRate() const {
    const State &s = *state_;
    if (s.phase == Phase::Title) return 0;
    float speed = std::fabs(s.car->speed());
    return s.rolling * (smooth(3, 30, speed) * 160 + std::min(s.slip, 1.0f) * 220);
}

numen::Vec3 Game::sprayDirection() const {
    Vec3 f = state_->carForward();
    return normalize(Vec3{-f.x, 0.55f, -f.z});
}

float Game::sprayRate() const {
    const State &s = *state_;
    if (s.phase == Phase::Title) return 0;
    float spin = 0;
    for (std::size_t i = 0; i < s.car->wheelCount(); ++i) {
        const physics::WheelState &w = s.car->wheel(i);
        if (w.contact) spin = std::max(spin, std::fabs(w.slipRatio));
    }
    return s.rolling * (smooth(0.08f, 0.5f, spin) * 900 + smooth(8, 30, std::fabs(s.car->speed())) * 120);
}

int Game::takeBursts() {
    state_->taken = state_->pending;
    state_->pending.clear();
    return int(state_->taken.size());
}

int Game::burstKind(int index) const { return int(state_->taken[std::size_t(index)].kind); }
numen::Vec3 Game::burstPosition(int index) const { return state_->taken[std::size_t(index)].at; }
int Game::burstSize(int index) const { return state_->taken[std::size_t(index)].size; }
bool Game::title() const { return state_->phase == Phase::Title; }

std::string Game::status() const {
    const State &s = *state_;
    Vec3 p = s.carPosition();
    Nearest n = s.course.nearest(p, s.hint, 30);
    int contacts = 0;
    for (std::size_t i = 0; i < s.car->wheelCount(); ++i) contacts += s.car->wheel(i).contact ? 1 : 0;
    std::string out = "{\"ok\":true";
    out += ",\"phase\":" + quoted(phaseName(s.phase));
    out += ",\"demo\":" + std::string(s.demo ? "true" : "false");
    out += ",\"unstuck\":" + std::to_string(s.unstuck);
    out += ",\"time\":" + number(s.raceTime);
    out += ",\"limit\":" + number(kLimit, 0);
    out += ",\"lap\":" + std::to_string(s.lap);
    out += ",\"laps\":" + std::to_string(kLaps);
    out += ",\"gates\":" + std::to_string(s.gatesPassed);
    out += ",\"progress\":" + number(s.total, 1);
    out += ",\"length\":" + number(s.course.length, 1);
    out += ",\"speed\":" + number(s.car->speed());
    out += ",\"kmh\":" + number(std::fabs(s.car->speed()) * 3.6f, 1);
    out += ",\"rpm\":" + number(s.car->rpm(), 0);
    out += ",\"gear\":" + std::to_string(s.car->gear());
    out += ",\"wheels\":" + std::to_string(contacts);
    out += ",\"slip\":" + number(s.slip);
    out += ",\"lateral\":" + number(n.lateral, 2);
    out += ",\"position\":" + vector(p);
    out += ",\"upright\":" + number(s.carUp().y);
    out += ",\"props\":" + std::to_string(s.props.size());
    out += ",\"knocked\":" + std::to_string(s.knocked);
    out += ",\"breaks\":" + std::to_string(s.breaks);
    out += ",\"impacts\":" + std::to_string(s.impacts);
    out += ",\"resets\":" + std::to_string(s.resets);
    out += ",\"score\":" + std::to_string(s.score);
    out += ",\"effects\":" + std::to_string(s.sound.effects());
    out += ",\"firings\":" + std::to_string(s.sound.firings());
    out += ",\"dust\":" + number(dustRate(), 1);
    out += ",\"dirt\":" + number(s.dirt);
    out += ",\"bodies\":" + std::to_string(s.world.bodyCount());
    out += ",\"camera\":" + vector(s.view3.position);
    out += ",\"view\":" + quoted(s.view == View::Chase ? "chase" : s.view == View::Far ? "far" : "bonnet");
    out += ",\"message\":" + quoted(float(s.clock) < s.messageUntil ? s.message : "");
    out += ",\"hud\":" + std::to_string(s.revision);
    return out + "}";
}

std::string Game::command(const Words &words) {
    State &s = *state_;
    if (words.empty()) return status();
    const std::string &verb = words[0];
    if (verb == "start" && words.size() == 1) {
        s.begin();
        return status();
    }
    if (verb == "title" && words.size() == 1) {
        s.phase = Phase::Title;
        s.demo = false;
        return status();
    }
    if (verb == "demo" && words.size() == 2 && (words[1] == "on" || words[1] == "off")) {
        s.demo = words[1] == "on";
        if (s.demo && (s.phase == Phase::Title || s.phase == Phase::Finished || s.phase == Phase::Lost)) s.begin();
        return status();
    }
    if (verb == "recover" && words.size() == 1) {
        s.respawn();
        return status();
    }
    if (verb == "camera" && words.size() == 2) {
        if (words[1] == "chase") s.view = View::Chase;
        else if (words[1] == "far") s.view = View::Far;
        else if (words[1] == "bonnet") s.view = View::Bonnet;
        else return "{\"ok\":false,\"error\":\"usage: game camera chase|far|bonnet\"}";
        return status();
    }
    if (verb == "dirt" && words.size() == 2) {
        s.dirt = std::clamp(float(std::atof(words[1].c_str())), 0.0f, 1.0f);
        s.grime = int(std::lround(s.dirt * float(kGrimeSteps)));
        return status();
    }
    if (verb == "aim" && words.size() == 2) {
        int index = std::atoi(words[1].c_str());
        if (index < 0 || index >= int(s.props.size())) return "{\"ok\":false,\"error\":\"no such prop\"}";
        Vec3 target = s.world.position(s.props[std::size_t(index)].body);
        Nearest n = s.course.nearest(target);
        const RoadSample &r = s.course.road[std::size_t(n.index)];
        Vec3 from = target - r.tangent * 22 - r.side * (n.lateral * 0.3f);
        Vec3 dir = normalize(Vec3{target.x - from.x, 0, target.z - from.z});
        from.y = s.course.height(Vec2{from.x, from.z}) - carGround() + 0.08f;
        s.placeCarAt(from, Quat::axisAngle(Vec3{0, 1, 0}, std::atan2(dir.x, dir.z)));
        s.hint = n.index;
        s.lastAlong = r.distance;
        s.aiming = true;
        s.aimHold = 4;
        if (s.phase != Phase::Racing) {
            s.phase = Phase::Racing;
            s.countdown = 0;
        }
        return status();
    }
    return "{\"ok\":false,\"error\":\"usage: game [start | title | demo on|off | recover | camera chase|far|bonnet | aim PROP | dirt 0..1]\"}";
}

std::string Game::audio(const Words &words) { return state_->sound.answer(words); }

}
