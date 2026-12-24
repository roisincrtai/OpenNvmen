#include "saltmere.hpp"

#include "hiker.hpp"
#include "hud.hpp"
#include "island.hpp"
#include "sound.hpp"

#include "physics/character.hpp"
#include "physics/world.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>

namespace saltmere {

namespace physics = numen::physics;

namespace {

constexpr double kStep = 1.0 / 60.0;
constexpr float kDay = 900;
constexpr float kWalk = 1.45f;
constexpr float kRun = 4.6f;
constexpr float kDegree = numen::kPi / 180;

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

enum class Phase { Title, Playing, Won, Lost };

const char *phaseName(Phase p) {
    switch (p) {
    case Phase::Title: return "title";
    case Phase::Playing: return "playing";
    case Phase::Won: return "won";
    case Phase::Lost: return "lost";
    }
    return "title";
}

}

struct Game::State {
    Island island;
    physics::World world;
    std::unique_ptr<physics::CharacterController> body;
    Hiker hiker;
    Soundscape sound;
    Phase phase = Phase::Title;
    bool demo = false;
    bool framed = false;
    double lastTime = -1;
    double clock = 0;
    double accumulator = 0;
    float played = 0;
    float endedAt = 0;
    Vec3 velocity;
    float heading = 0;
    float speed = 0;
    bool wasGrounded = true;
    float fallSpeed = 0;
    std::vector<bool> taken;
    int found = 0;
    long score = 0;
    bool fire = false;
    float fireAt = 0;
    float orbit = 0;
    float tilt = 0.28f;
    float distance = 5.5f;
    float idleCamera = 10;
    numen::render::Camera view;
    Vec3 eye;
    Vec3 look;
    bool cameraReady = false;
    std::string message;
    float messageUntil = 0;
    int revision = 0;
    std::string hudKey;
    numen::render::MeshData hud;
    struct Burst {
        Vec3 at;
        float time;
    };
    std::deque<Burst> bursts;
    float steerTimer = 0;
    float steerHeading = 0;
    float stuckClock = 0;
    Vec3 stuckFrom;
    float detour = 0;
    int detourSide = 1;
    bool jumpHeld = false;
    bool startHeld = false;
    float aspect = 1.7778f;
    int jumps = 0;
    float travelled = 0;

    State() {
        auto &f = island.field;
        physics::BodySettings ground;
        ground.type = physics::BodyType::Static;
        ground.shape = physics::Shape::heightfield(f.columns, f.rows, f.heights, Vec3{f.spacing, 1, f.spacing});
        ground.position = Vec3{f.origin.x, 0, f.origin.y};
        ground.friction = 0.8f;
        world.createBody(ground);
        for (const Boulder &b : island.boulders) {
            physics::BodySettings rock;
            rock.type = physics::BodyType::Static;
            rock.shape = physics::Shape::sphere(b.radius * 0.85f);
            rock.position = b.centre;
            world.createBody(rock);
        }
        for (const Pine &p : island.pines) {
            physics::BodySettings trunk;
            trunk.type = physics::BodyType::Static;
            trunk.shape = physics::Shape::capsule(1.2f, 0.22f);
            trunk.position = p.root + Vec3{0, 1.2f, 0};
            world.createBody(trunk);
        }
        for (int k = 0; k < 14; ++k) {
            float a = float(k) / 14 * 2 * numen::kPi;
            physics::BodySettings stone;
            stone.type = physics::BodyType::Static;
            stone.shape = physics::Shape::sphere(0.3f);
            stone.position = island.summit + Vec3{std::cos(a) * 1.5f, 0.1f, std::sin(a) * 1.5f};
            world.createBody(stone);
        }
        reset();
    }

    void reset() {
        physics::CharacterSettings settings;
        settings.radius = 0.28f;
        settings.halfHeight = 0.62f;
        settings.stepHeight = 0.4f;
        settings.maxSlope = 52 * kDegree;
        settings.snapDistance = 0.35f;
        Vec3 start = island.landing + Vec3{0, settings.halfHeight + settings.radius + 0.05f, 0};
        body = std::make_unique<physics::CharacterController>(world, settings, start);
        body->update(0.0f, Vec3{});
        taken.assign(island.floats.size(), false);
        found = 0;
        score = 0;
        fire = false;
        played = 0;
        velocity = {};
        heading = island.landingHeading;
        orbit = heading + numen::kPi;
        tilt = 0.28f;
        distance = 5.5f;
        speed = 0;
        message.clear();
        bursts.clear();
        steerHeading = heading;
        stuckClock = 0;
        detour = 0;
        stuckFrom = start;
        jumps = 0;
        travelled = 0;
        cameraReady = false;
    }

    Vec3 foot() const { return body->footPosition(); }

    float sunElevation() const {
        if (phase == Phase::Title) return 9 * kDegree;
        float u = std::clamp(played / kDay, 0.0f, 1.3f);
        return (26 - 32 * std::pow(u, 1.1f)) * kDegree;
    }

    float sunAzimuth() const {
        if (phase == Phase::Title) return 3.55f;
        return 3.2f + 0.55f * std::clamp(played / kDay, 0.0f, 1.3f);
    }

    float daylight() const { return smooth(-6 * kDegree, 10 * kDegree, sunElevation()); }

    float remaining() const {
        float u = std::pow((26 + 4.5f) / 32, 1 / 1.1f);
        return std::max(0.0f, u * kDay - played);
    }

    Vec3 objective() const {
        Vec3 at = foot();
        float best = 1e30f;
        Vec3 target = island.summit;
        if (found >= int(island.floats.size())) return target;
        for (std::size_t k = 0; k < island.floats.size(); ++k) {
            if (taken[k]) continue;
            Vec3 d = island.floats[k] - at;
            float l = d.x * d.x + d.z * d.z;
            if (l < best) {
                best = l;
                target = island.floats[k];
            }
        }
        return target;
    }

    Ground groundAt(Vec3 p) const {
        float h = island.height(Vec2{p.x, p.z});
        if (h < -0.05f) return Ground::Water;
        if (h < 2.6f) return Ground::Sand;
        Vec3 n = island.normal(Vec2{p.x, p.z});
        if (n.y < 0.82f || h > island.summit.y - 8) return Ground::Rock;
        return Ground::Grass;
    }

    void say(const std::string &text, float seconds) {
        message = text;
        messageUntil = float(clock) + seconds;
    }

    void begin() {
        reset();
        phase = Phase::Playing;
        say("FIND THE TEN GLASS FLOATS", 5);
    }

    float steer(Vec3 at, Vec3 target, float dt) {
        steerTimer -= dt;
        if (steerTimer > 0) return steerHeading;
        steerTimer = 0.2f;
        Vec3 to = target - at;
        float want = std::atan2(to.x, to.z);
        stuckClock += 0.2f;
        if (stuckClock > 3) {
            float moved = std::hypot(at.x - stuckFrom.x, at.z - stuckFrom.z);
            if (moved < 1.5f && detour <= 0) {
                detour = 2.5f;
                detourSide = -detourSide;
            }
            stuckClock = 0;
            stuckFrom = at;
        }
        if (detour > 0) {
            detour -= 0.2f;
            want = want + float(detourSide) * 1.4f;
        }
        float bestScore = -1e30f, best = want;
        float here = island.height(Vec2{at.x, at.z});
        for (int k = 0; k < 32; ++k) {
            float a = want + (float(k) - 15.5f) / 16 * numen::kPi;
            Vec3 d{std::sin(a), 0, std::cos(a)};
            float score = std::cos(a - want) * 2 + std::cos(a - steerHeading) * 0.4f;
            for (float reach : {2.5f, 5.0f, 9.0f}) {
                Vec3 p = at + d * reach;
                float h = island.height(Vec2{p.x, p.z});
                if (h < -0.6f) score -= 6;
                float grade = (h - here) / reach;
                if (grade > 0.8f) score -= 3 * (grade - 0.8f) * 4;
            }
            physics::QueryFilter filter;
            auto hit = world.rayCast(at + Vec3{0, 0.6f, 0}, d, 2.2f, filter);
            if (hit) score -= 4;
            if (score > bestScore) {
                bestScore = score;
                best = a;
            }
        }
        steerHeading = best;
        return best;
    }

    void stepOnce(float dt, const Controls &c) {
        clock += dt;
        if (phase == Phase::Playing) played += dt;
        Vec3 at = foot();
        Vec3 wish{};
        bool run = c.run;
        bool jump = c.jump;
        if (phase == Phase::Playing) {
            if (demo) {
                Vec3 target = objective();
                float a = steer(at, target, dt);
                wish = Vec3{std::sin(a), 0, std::cos(a)};
                float left = std::hypot(target.x - at.x, target.z - at.z);
                run = left > 3;
                if (left < 2) wish = wish * 0.5f;
                jump = speed < 0.4f && detour > 0 && body->grounded() && std::fmod(float(clock), 1.5f) < dt;
            } else {
                Vec3 forward{std::sin(orbit + numen::kPi), 0, std::cos(orbit + numen::kPi)};
                Vec3 right{-forward.z, 0, forward.x};
                wish = right * c.right + forward * c.forward;
                float l = numen::length(wish);
                if (l > 1) wish = wish / l;
            }
        }
        float top = run ? kRun : kWalk;
        float depth = -island.height(Vec2{at.x, at.z});
        if (depth > 0.5f) top *= 0.45f;
        Vec3 desired = wish * top;
        if (numen::length(wish) > 0.01f) {
            Vec3 ahead = at + normalize(wish) * 1.5f;
            float grade = (island.height(Vec2{ahead.x, ahead.z}) - island.height(Vec2{at.x, at.z})) / 1.5f;
            desired = desired * std::clamp(1 - std::max(grade, 0.0f) * 0.7f, 0.45f, 1.0f);
        }
        if (depth > 1.0f) {
            Vec2 shore = island.nearestShore(Vec2{at.x, at.z});
            Vec3 back{shore.x - at.x, 0, shore.y - at.z};
            desired = desired + normalize(back) * (2.5f * smooth(1.0f, 1.6f, depth) * kRun);
        }
        float response = body->grounded() ? 9.0f : 1.5f;
        velocity = velocity + (desired - velocity) * (1 - std::exp(-dt * response));
        if (jump && !jumpHeld && body->grounded() && phase == Phase::Playing) {
            body->jump(4.2f);
            ++jumps;
        }
        jumpHeld = jump;
        Vec3 before = body->position();
        body->update(dt, velocity);
        Vec3 after = body->position();
        Vec3 moved = after - before;
        float horizontal = std::hypot(moved.x, moved.z) / dt;
        travelled += std::hypot(moved.x, moved.z);
        speed += (horizontal - speed) * (1 - std::exp(-dt * 10));
        if (std::hypot(velocity.x, velocity.z) > 0.2f) {
            float want = std::atan2(velocity.x, velocity.z);
            heading += wrapAngle(want - heading) * (1 - std::exp(-dt * 9));
        }
        bool grounded = body->grounded();
        if (!grounded) fallSpeed = std::max(fallSpeed, -body->verticalSpeed());
        if (grounded && !wasGrounded) {
            if (fallSpeed > 2.0f) sound.land(foot(), fallSpeed / 6);
            fallSpeed = 0;
        }
        wasGrounded = grounded;
        hiker.animate(dt, speed, grounded, 0);
        for (const std::string &s : hiker.takeSteps()) {
            int side = s == "step.l" ? AnkleL : AnkleR;
            Vec3 p = hiker.joint(side);
            sound.step(p, groundAt(p), std::clamp(speed / kRun, 0.35f, 1.0f));
        }
        if (phase == Phase::Playing) {
            Vec3 f = foot();
            for (std::size_t k = 0; k < island.floats.size(); ++k) {
                if (taken[k]) continue;
                Vec3 d = island.floats[k] - f;
                if (d.x * d.x + d.z * d.z < 1.3f * 1.3f && std::fabs(d.y) < 1.6f) {
                    taken[k] = true;
                    ++found;
                    score += 100;
                    sound.clink(island.floats[k]);
                    bursts.push_back({island.floats[k], float(clock)});
                    if (bursts.size() > 8) bursts.pop_front();
                    if (found == int(island.floats.size())) say("ALL FLOATS FOUND - LIGHT THE BEACON ON THE SUMMIT", 6);
                    else say("GLASS FLOAT " + std::to_string(found) + " OF " + std::to_string(island.floats.size()), 3);
                }
            }
            if (found == int(island.floats.size())) {
                Vec3 d = island.summit - f;
                if (d.x * d.x + d.z * d.z < 3.2f * 3.2f) {
                    fire = true;
                    fireAt = float(clock);
                    sound.ignite(island.summit);
                    long bonus = long(remaining() * 2);
                    score += 500 + bonus;
                    phase = Phase::Won;
                    endedAt = float(clock);
                    say("THE BEACON IS LIT", 8);
                }
            }
            if (sunElevation() < -4.5f * kDegree && phase == Phase::Playing) {
                phase = Phase::Lost;
                endedAt = float(clock);
                say("NIGHT HAS FALLEN", 8);
            }
        }
    }

    void updateCamera(float dt, const Controls &c) {
        numen::render::Camera camera;
        camera.nearPlane = 0.1f;
        camera.farPlane = 40000;
        camera.verticalFov = 0.82f;
        if (phase == Phase::Title) {
            float a = float(clock) * 0.035f + 0.6f;
            camera.position = Vec3{std::cos(a) * 560, 95 + 25 * std::sin(float(clock) * 0.05f), std::sin(a) * 560};
            camera.target = Vec3{0, 30, 0};
            camera.verticalFov = 0.7f;
            view = camera;
            cameraReady = false;
            return;
        }
        if (phase == Phase::Won) {
            float a = float(clock - endedAt) * 0.12f + orbit;
            camera.position = island.summit + Vec3{std::cos(a) * 9, 3.5f, std::sin(a) * 9};
            camera.target = island.summit + Vec3{0, 1.2f, 0};
            float g = island.height(Vec2{camera.position.x, camera.position.z});
            camera.position.y = std::max(camera.position.y, g + 1.2f);
            view = camera;
            return;
        }
        if (framed) {
            float a = sunAzimuth() + 0.7f;
            Vec3 target = foot() + Vec3{0, 1.05f, 0};
            Vec3 position = target + Vec3{std::sin(a) * 9.5f, 2.6f, std::cos(a) * 9.5f};
            float g = std::max(island.height(Vec2{position.x, position.z}), 0.0f);
            position.y = std::max(position.y, g + 1.6f);
            camera.position = position;
            camera.target = target;
            camera.verticalFov = 0.72f;
            eye = position;
            look = target;
            view = camera;
            return;
        }
        bool manual = std::fabs(c.orbit) > 1e-4f || std::fabs(c.tilt) > 1e-4f;
        orbit += c.orbit;
        tilt = std::clamp(tilt + c.tilt, -0.2f, 1.1f);
        distance = std::clamp(distance * (1 + c.zoom), 2.2f, 16.0f);
        idleCamera = manual ? 0 : idleCamera + dt;
        if (idleCamera > 1.5f && speed > 0.6f) {
            float behind = heading + numen::kPi;
            orbit += wrapAngle(behind - orbit) * (1 - std::exp(-dt * (demo ? 1.2f : 0.6f)));
        }
        Vec3 target = foot() + Vec3{0, 1.45f, 0};
        Vec3 dir{std::sin(orbit) * std::cos(tilt), std::sin(tilt), std::cos(orbit) * std::cos(tilt)};
        Vec3 position = target + dir * distance;
        float g = std::max(island.height(Vec2{position.x, position.z}), 0.0f);
        position.y = std::max(position.y, g + 0.5f);
        if (!cameraReady) {
            eye = position;
            look = target;
            cameraReady = true;
        }
        float k = 1 - std::exp(-dt * 8);
        eye = eye + (position - eye) * k;
        look = look + (target - look) * (1 - std::exp(-dt * 14));
        camera.position = eye;
        camera.target = look;
        view = camera;
    }

    void buildHud() {
        Vec3 white{1.0f, 0.96f, 0.88f}, gold{1.0f, 0.78f, 0.38f}, dim{0.75f, 0.78f, 0.82f};
        float a = aspect;
        Vec3 at = foot();
        Vec3 target = objective();
        float dist = std::hypot(target.x - at.x, target.z - at.z);
        Vec3 forward = view.forward();
        float viewHeading = std::atan2(forward.x, forward.z);
        float bearing = wrapAngle(std::atan2(target.x - at.x, target.z - at.z) - viewHeading);
        bool showMessage = !message.empty() && float(clock) < messageUntil;
        int bearingStep = int(std::lround(bearing / (2 * kDegree)));
        std::string key = std::string(phaseName(phase)) + "|" + std::to_string(found) + "|" + std::to_string(score) + "|" +
                          std::to_string(int(remaining())) + "|" + std::to_string(int(dist)) + "|" + std::to_string(bearingStep) + "|" +
                          (showMessage ? message : "") + "|" + std::to_string(int(a * 100)) + "|" + (demo ? "d" : "");
        if (key == hudKey) return;
        hudKey = key;
        ++revision;
        numen::render::MeshData m;
        if (phase == Phase::Title) {
            numen::games::addText(m, "SALTMERE", Vec2{0, 0.42f}, 0.2f, 0.5f, white);
            numen::games::addText(m, "GATHER THE TEN GLASS FLOATS THE TIDE LEFT ON THE ISLAND", Vec2{0, 0.25f}, 0.04f, 0.5f, dim);
            numen::games::addText(m, "AND LIGHT THE SUMMIT BEACON BEFORE NIGHT FALLS", Vec2{0, 0.19f}, 0.04f, 0.5f, dim);
            numen::games::addText(m, "PRESS RETURN TO START", Vec2{0, -0.45f}, 0.055f, 0.5f, gold);
            numen::games::addText(m, "WASD MOVE   SHIFT RUN   SPACE JUMP   ARROWS OR MOUSE DRAG CAMERA   SCROLL ZOOM   P PAUSE",
                                  Vec2{0, -0.62f}, 0.03f, 0.5f, dim);
        } else {
            numen::games::addText(m, "FLOATS " + std::to_string(found) + "/" + std::to_string(island.floats.size()), Vec2{-a + 0.08f, 0.86f},
                                  0.05f, 0, white);
            numen::games::addText(m, "SCORE " + numen::games::padded(score, 5), Vec2{-a + 0.08f, 0.77f}, 0.05f, 0, white);
            numen::games::addText(m, "SUNSET " + numen::games::clock(remaining()), Vec2{a - 0.08f, 0.86f}, 0.05f, 1,
                                  remaining() < 90 ? gold : white);
            if (demo) numen::games::addText(m, "DEMO", Vec2{a - 0.08f, 0.77f}, 0.04f, 1, gold);
            if (phase == Phase::Playing) {
                numen::games::addArrow(m, Vec2{0, 0.82f}, 0.035f, -bearing, gold);
                numen::games::addText(m, std::to_string(int(dist)) + " M", Vec2{0, 0.72f}, 0.035f, 0.5f, white);
            }
            if (showMessage) numen::games::addText(m, message, Vec2{0, -0.7f}, 0.05f, 0.5f, gold);
            if (phase == Phase::Won) {
                numen::games::addText(m, "SCORE " + std::to_string(score), Vec2{0, 0.25f}, 0.09f, 0.5f, white);
                numen::games::addText(m, "PRESS RETURN TO PLAY AGAIN", Vec2{0, 0.12f}, 0.04f, 0.5f, dim);
            }
            if (phase == Phase::Lost) {
                numen::games::addText(m, std::to_string(found) + " OF " + std::to_string(island.floats.size()) + " FLOATS FOUND",
                                      Vec2{0, 0.25f}, 0.06f, 0.5f, white);
                numen::games::addText(m, "PRESS RETURN TO TRY AGAIN", Vec2{0, 0.12f}, 0.04f, 0.5f, dim);
            }
        }
        hud = m;
    }

    Listening listening() const {
        Listening l;
        l.position = view.position;
        l.forward = view.forward();
        l.hiker = foot();
        l.altitude = std::max(view.position.y, 0.0f);
        l.shore = island.nearestShore(Vec2{l.position.x, l.position.z});
        l.shoreDistance = numen::length(l.shore - Vec2{l.position.x, l.position.z});
        l.daylight = daylight();
        l.urgency = phase == Phase::Playing ? smooth(150, 20, remaining()) : 0.0f;
        l.progress = float(found) / float(island.floats.size());
        l.title = phase == Phase::Title;
        l.fire = fire;
        l.won = phase == Phase::Won;
        l.lost = phase == Phase::Lost;
        l.beacon = island.summit;
        l.seconds = played;
        return l;
    }

    void advance(double time, const Controls &c) {
        aspect = c.aspect;
        if (!sound.running()) sound.start();
        if (lastTime < 0) lastTime = time;
        double elapsed = std::clamp(time - lastTime, 0.0, 3600.0);
        lastTime = time;
        if (c.start && !startHeld && phase != Phase::Playing) begin();
        startHeld = c.start;
        accumulator += elapsed;
        int steps = 0;
        float heard = 0;
        while (accumulator >= kStep) {
            accumulator -= kStep;
            stepOnce(float(kStep), c);
            heard += float(kStep);
            ++steps;
            if (steps % 6 == 0 || accumulator < kStep) {
                sound.update(listening(), heard);
                heard = 0;
            }
            Controls still;
            still.aspect = c.aspect;
            updateCamera(float(kStep), steps == 1 ? c : still);
        }
        numen::Transform place;
        place.position = foot();
        place.rotation = Quat::axisAngle(Vec3{0, 1, 0}, heading);
        hiker.pose(place, [this](Vec2 xz) { return island.height(xz); }, [this](Vec2 xz) { return island.normal(xz); },
                   body->grounded(), float(std::max(elapsed, kStep)));
        buildHud();
    }
};

Game::Game() : state_(std::make_shared<State>()) {}

std::vector<numen::render::MeshData> Game::terrain() const { return terrainMeshes(state_->island); }
std::vector<numen::render::MeshData> Game::ground(int layer) const { return groundMeshes(state_->island, layer); }
numen::render::MeshData Game::tuft(int variant, int variants) const { return tuftMesh(variant, variants); }
std::vector<numen::Transform> Game::tufts(int variant, int variants) const { return tuftPlaces(state_->island, variant, variants); }
numen::render::MeshData Game::pebble(int variant) const { return pebbleShape(variant); }
std::vector<numen::Transform> Game::pebbles(int variant) const { return pebblePlaces(state_->island, variant); }
numen::render::MeshData Game::seabed() const { return seabedMesh(state_->island); }
numen::render::MeshData Game::boulders() const { return boulderMesh(state_->island); }
numen::render::MeshData Game::stacks() const { return stackMesh(state_->island); }
numen::render::MeshData Game::pines(int part, int parts) const { return pineMesh(state_->island, part, parts); }
numen::render::MeshData Game::floatShape() const { return floatMesh(); }
numen::render::MeshData Game::beacon() const { return beaconMesh(); }
numen::render::MeshData Game::firewood() const { return firewoodMesh(); }
numen::Vec3 Game::beaconPosition() const { return state_->island.summit; }
int Game::floatCount() const { return int(state_->island.floats.size()); }

numen::Transform Game::floatTransform(int index) const {
    const Vec3 &p = state_->island.floats[std::size_t(index)];
    numen::Transform t;
    t.position = p;
    Vec3 n = state_->island.normal(Vec2{p.x, p.z});
    Vec3 axis{n.z, 0, -n.x};
    float tilt = std::acos(std::clamp(n.y, -1.0f, 1.0f));
    Quat lean = numen::length(axis) > 1e-5f ? Quat::axisAngle(normalize(axis), tilt) : Quat{};
    t.rotation = lean * Quat::axisAngle(Vec3{0, 1, 0}, float(index) * 1.7f);
    return t;
}

bool Game::floatTaken(int index) const { return state_->taken[std::size_t(index)]; }

void Game::advance(double time, const Controls &controls) { state_->advance(time, controls); }
numen::render::MeshData Game::hiker(int group) const { return state_->hiker.mesh(group); }
numen::render::Camera Game::camera() const { return state_->view; }

numen::render::Sun Game::sun() const {
    numen::render::Sun s;
    s.azimuth = state_->sunAzimuth();
    s.elevation = state_->sunElevation();
    return s;
}

numen::render::MeshData Game::hud() const { return state_->hud; }
numen::Transform Game::hudTransform() const { return numen::games::hudPlacement(state_->view, 0.2f); }
int Game::hudRevision() const { return state_->revision; }
bool Game::fireLit() const { return state_->fire; }
float Game::fireTime() const { return state_->fireAt; }
int Game::burstCount() const { return int(state_->bursts.size()); }
numen::Vec3 Game::burstPosition(int index) const { return state_->bursts[std::size_t(index)].at; }
float Game::burstTime(int index) const { return state_->bursts[std::size_t(index)].time; }
float Game::daylight() const { return state_->daylight(); }
bool Game::title() const { return state_->phase == Phase::Title; }

std::string Game::status() const {
    const State &s = *state_;
    const FootIk &ik = s.hiker.ik();
    Vec3 at = s.foot();
    Vec3 target = s.objective();
    std::string out = "{\"ok\":true";
    out += ",\"phase\":" + quoted(phaseName(s.phase));
    out += ",\"demo\":" + std::string(s.demo ? "true" : "false");
    out += ",\"clock\":" + number(float(s.clock));
    out += ",\"played\":" + number(s.played);
    out += ",\"remaining\":" + number(s.remaining());
    out += ",\"sun_elevation\":" + number(s.sunElevation() / kDegree);
    out += ",\"daylight\":" + number(s.daylight());
    out += ",\"score\":" + std::to_string(s.score);
    out += ",\"floats\":" + std::to_string(s.found);
    out += ",\"total\":" + std::to_string(s.island.floats.size());
    out += ",\"position\":" + vector(at);
    out += ",\"grounded\":" + std::string(s.body->grounded() ? "true" : "false");
    out += ",\"speed\":" + number(s.speed);
    out += ",\"heading\":" + number(s.heading);
    out += ",\"animation\":" + quoted(s.hiker.state());
    out += ",\"ik\":{\"active\":" + std::string(ik.active ? "true" : "false") + ",\"left\":" + number(ik.left) + ",\"right\":" +
           number(ik.right) + ",\"pelvis\":" + number(ik.pelvis) + ",\"left_error\":" + number(ik.leftError, 4) +
           ",\"right_error\":" + number(ik.rightError, 4) + "}";
    out += ",\"objective\":" + vector(target);
    out += ",\"distance\":" + number(std::hypot(target.x - at.x, target.z - at.z));
    out += ",\"summit\":" + vector(s.island.summit);
    out += ",\"fire\":" + std::string(s.fire ? "true" : "false");
    out += ",\"steps\":" + std::to_string(s.sound.steps());
    out += ",\"effects\":" + std::to_string(s.sound.effects());
    out += ",\"jumps\":" + std::to_string(s.jumps);
    out += ",\"travelled\":" + number(s.travelled, 1);
    out += ",\"camera\":" + vector(s.view.position);
    out += ",\"view\":" + quoted(s.framed ? "framed" : "follow");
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
        s.reset();
        s.phase = Phase::Title;
        return status();
    }
    if (verb == "demo" && words.size() == 2 && (words[1] == "on" || words[1] == "off")) {
        s.demo = words[1] == "on";
        if (s.demo && s.phase != Phase::Playing) s.begin();
        return status();
    }
    if (verb == "view" && words.size() <= 2 && (words.size() == 1 || words[1] == "on" || words[1] == "off")) {
        s.framed = words.size() == 1 || words[1] == "on";
        return status();
    }
    return "{\"ok\":false,\"error\":\"usage: game [start | title | demo on|off | view [on|off]]\"}";
}

std::string Game::audio(const Words &words) { return state_->sound.answer(words); }

}
