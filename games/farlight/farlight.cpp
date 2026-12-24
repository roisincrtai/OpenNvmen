#include "farlight.hpp"

#include "hud.hpp"
#include "ships.hpp"
#include "sound.hpp"

#include "navigation/steering.hpp"
#include "noise.hpp"
#include "physics/world.hpp"
#include "space.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace farlight {

namespace physics = numen::physics;
namespace nav = numen::navigation;
using numen::render::MeshData;
using numen::Vec2;

namespace {

constexpr double kStep = 1.0 / 60.0;
constexpr int kWaves = 5;
constexpr int kShards = 48;
constexpr int kRockets = 16;
constexpr int kLights = 4;
constexpr float kBoltSpeed = 1100;
constexpr float kHostileSpeed = 650;
constexpr float kMaxSpeed = 170;
constexpr float kArena = 2600;

float unit(std::uint32_t bits) { return numen::procedural::unit(numen::procedural::hash(bits)); }

Vec3 safeNormal(Vec3 v, Vec3 fallback) {
    float l = numen::length(v);
    return l > 1e-5f ? v / l : fallback;
}

std::string number(float v, int places = 3) {
    char text[48];
    std::snprintf(text, sizeof text, "%.*f", places, double(v));
    return text;
}

std::string vector(Vec3 v) { return "[" + number(v.x, 2) + "," + number(v.y, 2) + "," + number(v.z, 2) + "]"; }
std::string quoted(const std::string &s) { return "\"" + s + "\""; }

numen::Transform placed(Vec3 p, Quat r = {}, Vec3 s = {1, 1, 1}) {
    numen::Transform t;
    t.position = p;
    t.rotation = r;
    t.scale = s;
    return t;
}

bool segmentHits(Vec3 a, Vec3 b, Vec3 centre, float radius) {
    Vec3 d = b - a;
    float l2 = dot(d, d);
    float t = l2 > 0 ? std::clamp(dot(centre - a, d) / l2, 0.0f, 1.0f) : 0.0f;
    Vec3 c = a + d * t;
    return numen::length(c - centre) < radius;
}

enum class Phase { Title, Briefing, Playing, Cleared, Won, Lost };

const char *phaseName(Phase p) {
    switch (p) {
    case Phase::Title: return "title";
    case Phase::Briefing: return "briefing";
    case Phase::Playing: return "playing";
    case Phase::Cleared: return "cleared";
    case Phase::Won: return "won";
    case Phase::Lost: return "lost";
    }
    return "title";
}

enum class Mode { Approach, Strafe, Extend, Dogfight, Stand };

struct Raider {
    int kind = 0;
    nav::Agent agent;
    Vec3 up{0, 1, 0};
    Quat rotation;
    int health = 2;
    bool alive = false;
    Mode mode = Mode::Approach;
    float timer = 0;
    float cooldown = 1;
    float salvo = 0;
    Vec3 aim;
    std::uint32_t seed = 0;
};

struct Rocket {
    Vec3 position, velocity;
    int team = 0;
    int target = -1;
    float life = 0;
    bool alive = false;
    std::vector<Vec3> trail;
    float trailClock = 0;
};

struct Bolt {
    Vec3 position, velocity;
    int team = 0;
    float life = 0;
};

struct Flash {
    Vec3 position;
    Vec3 colour;
    float age = 0;
    float size = 1;
};

struct Shard {
    physics::BodyId body;
    bool alive = false;
    float age = 0;
    float size = 1;
    Vec3 lastVelocity;
};

struct Event {
    Burst kind;
    Vec3 at;
    Vec3 velocity;
    int size;
};

struct Ship {
    Vec3 position{0, 40, 520};
    Vec3 velocity;
    Quat rotation;
    Vec3 spin;
    float speed = 60;
    float integrity = 100;
    bool alive = true;
    float respawn = 0;
    float thrust = 0;
    float gunClock = 0;
    int gun = 0;
    int missiles = 8;
    bool missileHeld = false;
    bool targetHeld = false;
    int target = -1;
    float lock = 0;
    float hitShake = 0;
};

}

struct Game::State {
    int fireballs = 0;
    int fireballsActive = 0;
    std::vector<Obstacle> station = stationObstacles();
    std::vector<Obstacle> rocks;
    MeshData iceMesh;
    physics::World world;
    physics::BodyId ringBody;
    Soundscape sound;
    Phase phase = Phase::Title;
    bool demo = false;
    int view = 0;
    double lastTime = -1;
    double clock = 0;
    double accumulator = 0;
    float phaseClock = 0;
    float spin = 0;
    int wave = 0;
    long score = 0;
    int kills = 0;
    int lives = 3;
    float stationHull = 100;
    float alarm = 0;
    int shots = 0;
    int hostileShots = 0;
    int launches = 0;
    int hits = 0;
    int stationHits = 0;
    Ship ship;
    std::vector<Raider> raiders;
    std::vector<Rocket> rockets = std::vector<Rocket>(std::size_t(kRockets));
    std::vector<Bolt> bolts;
    std::vector<Flash> flashes;
    std::vector<Shard> shards = std::vector<Shard>(std::size_t(kShards));
    int nextShard = 0;
    std::vector<Event> pending, taken;
    numen::render::Camera view3;
    Vec3 eye, look, eyeUp{0, 1, 0};
    bool cameraReady = false;
    float orbit = 0, tilt = 0, zoom = 1, idle = 10;
    std::string message;
    float messageUntil = 0;
    int revision = 0;
    std::string hudKey;
    MeshData hud;
    float aspect = 1.7778f;
    bool startHeld = false, cameraHeld = false;
    std::uint32_t seed = 7;

    State() : world([] {
        physics::WorldSettings s;
        s.gravity = Vec3{0, 0, 0};
        s.substeps = 2;
        return s;
    }()) {
        iceMesh = farlight::ice(rocks, 91);
        std::vector<physics::CompoundChild> parts;
        for (int k = 0; k < 28; ++k) {
            float a = float(k) / 28 * 2 * numen::kPi;
            physics::CompoundChild c;
            c.shape = physics::Shape::sphere(kRingTube);
            c.pose.position = Vec3{std::cos(a), std::sin(a), 0} * kRingRadius;
            parts.push_back(c);
        }
        physics::BodySettings ring;
        ring.type = physics::BodyType::Kinematic;
        ring.shape = physics::Shape::compound(parts);
        ring.restitution = 0.3f;
        ringBody = world.createBody(ring);
        for (std::size_t k = 0; k < station.size(); ++k) {
            const Obstacle &o = station[k];
            if (std::fabs(numen::length(Vec3{o.centre.x, o.centre.y, 0}) - kRingRadius) < 1 && std::fabs(o.centre.z) < 1) continue;
            physics::BodySettings b;
            b.type = physics::BodyType::Static;
            b.shape = physics::Shape::sphere(o.radius * 0.8f);
            b.position = o.centre;
            b.restitution = 0.3f;
            world.createBody(b);
        }
        for (const Obstacle &o : rocks) {
            physics::BodySettings b;
            b.type = physics::BodyType::Static;
            b.shape = physics::Shape::sphere(o.radius * 0.9f);
            b.position = o.centre;
            b.restitution = 0.2f;
            world.createBody(b);
        }
        ship.rotation = Quat{};
    }

    float random() { return unit(seed++); }
    Vec3 randomDirection() {
        float z = random() * 2 - 1, a = random() * 2 * numen::kPi;
        float s = std::sqrt(std::max(0.0f, 1 - z * z));
        return Vec3{s * std::cos(a), s * std::sin(a), z};
    }

    Quat ringRotation() const { return Quat::axisAngle(Vec3{0, 0, 1}, spin); }

    void say(const std::string &text, float seconds) {
        message = text;
        messageUntil = float(clock) + seconds;
    }

    Vec3 forward() const { return ship.rotation.rotate(Vec3{0, 0, -1}); }
    Vec3 up() const { return ship.rotation.rotate(Vec3{0, 1, 0}); }
    Vec3 right() const { return ship.rotation.rotate(Vec3{1, 0, 0}); }

    void resetShip() {
        ship = Ship{};
        ship.position = Vec3{0, 70, 620};
        ship.rotation = nav::orientation(normalize(Vec3{-0.6f, -0.05f, -0.8f}), Vec3{0, 1, 0});
        ship.velocity = forward() * 60;
        ship.missiles = 8;
        cameraReady = false;
    }

    void begin() {
        resetShip();
        for (Raider &r : raiders) r.alive = false;
        for (Rocket &r : rockets) r.alive = false;
        bolts.clear();
        wave = 0;
        score = 0;
        kills = 0;
        lives = 3;
        stationHull = 100;
        stationHits = 0;
        hits = 0;
        phase = Phase::Briefing;
        phaseClock = 4;
        say("RAIDERS INBOUND - DEFEND FARLIGHT STATION", 4);
    }

    void spawnWave() {
        ++wave;
        int skiffs = 2 + wave * 2;
        int lancers = wave >= 2 ? (wave + 1) / 2 : 0;
        raiders.clear();
        Vec3 from = safeNormal(Vec3{std::cos(float(wave) * 2.1f), 0.25f * std::sin(float(wave) * 1.3f), std::sin(float(wave) * 2.1f)}, Vec3{1, 0, 0});
        for (int k = 0; k < skiffs + lancers; ++k) {
            Raider r;
            r.kind = k < skiffs ? 0 : 1;
            r.seed = std::uint32_t(wave * 100 + k);
            Vec3 jitter = randomDirection() * (120 + 80 * random());
            r.agent.position = from * (r.kind == 0 ? 2100.0f : 2300.0f) + jitter;
            r.agent.maxSpeed = r.kind == 0 ? 105.0f : 48.0f;
            r.agent.maxForce = r.kind == 0 ? 55.0f : 14.0f;
            r.agent.velocity = from * -(r.agent.maxSpeed * 0.8f);
            r.health = r.kind == 0 ? 3 : 10;
            r.alive = true;
            r.mode = r.kind == 0 ? Mode::Approach : Mode::Stand;
            r.cooldown = 2 + random() * 3;
            r.salvo = 6 + random() * 4;
            r.rotation = nav::orientation(normalize(r.agent.velocity), Vec3{0, 1, 0});
            raiders.push_back(r);
        }
        phase = Phase::Playing;
        ship.missiles = std::min(ship.missiles + 4, 12);
        say("WAVE " + std::to_string(wave) + " OF " + std::to_string(kWaves) + " - " + std::to_string(skiffs) + " SKIFFS" +
                (lancers ? "  " + std::to_string(lancers) + " LANCERS" : ""),
            4);
        sound.beep(true);
    }

    void explode(Vec3 at, Vec3 velocity, float size) {
        bool big = size > 1.5f;
        sound.cue(big ? Cue::Big : Cue::Blast, at, std::min(1.0f, 0.5f + size * 0.25f));
        pending.push_back({big ? Burst::Big : Burst::Blast, at, velocity, int(60 * size)});
        flashes.push_back({at, Vec3{1.0f, 0.62f, 0.32f}, 0, size});
        if (flashes.size() > 12) flashes.erase(flashes.begin());
        int pieces = int(3 + size * 3);
        for (int k = 0; k < pieces; ++k) {
            Shard &s = shards[std::size_t(nextShard)];
            int slot = nextShard;
            nextShard = (nextShard + 1) % kShards;
            if (s.alive && world.valid(s.body)) world.destroyBody(s.body);
            s.size = (0.5f + random() * 1.1f) * (big ? 1.4f : 1.0f);
            physics::BodySettings b;
            b.shape = physics::Shape::sphere(s.size * 0.8f);
            b.position = at + randomDirection() * (1 + size);
            b.linearVelocity = velocity + randomDirection() * (12 + 28 * random()) * (0.6f + size * 0.4f);
            b.angularVelocity = randomDirection() * (1 + 5 * random());
            b.mass = 40 * s.size * s.size * s.size;
            b.restitution = 0.35f;
            b.friction = 0.4f;
            b.angularDamping = 0;
            b.linearDamping = 0;
            b.allowSleep = false;
            b.user = std::uint64_t(slot + 1);
            s.body = world.createBody(b);
            s.alive = true;
            s.age = 0;
            s.lastVelocity = b.linearVelocity;
        }
    }

    bool hitsStation(Vec3 a, Vec3 b) const {
        Quat q = ringRotation();
        for (const Obstacle &o : station) {
            Vec3 c = o.centre;
            if (std::fabs(c.z) < 1 && std::fabs(numen::length(Vec3{c.x, c.y, 0}) - kRingRadius) < 1) c = q.rotate(c);
            if (segmentHits(a, b, c, o.radius * 0.85f)) return true;
        }
        return false;
    }

    bool hitsRock(Vec3 a, Vec3 b) const {
        for (const Obstacle &o : rocks)
            if (segmentHits(a, b, o.centre, o.radius * 0.85f)) return true;
        return false;
    }

    void kill(Raider &r) {
        r.alive = false;
        ++kills;
        score += r.kind == 0 ? 100 : 300;
        explode(r.agent.position, r.agent.velocity, r.kind == 0 ? 1.2f : 2.2f);
    }

    void damageShip(float amount, Vec3 from) {
        if (!ship.alive || phase != Phase::Playing) return;
        ship.integrity -= amount;
        ship.hitShake = std::min(1.0f, ship.hitShake + amount / 12);
        ++hits;
        sound.cue(Cue::Struck, from, std::min(1.0f, amount / 10));
        pending.push_back({Burst::Hit, ship.position + (from - ship.position) * 0.05f, ship.velocity, 30});
        if (ship.integrity <= 0) {
            ship.alive = false;
            ship.respawn = 4;
            --lives;
            explode(ship.position, ship.velocity, 1.6f);
            say(lives > 0 ? "INTERCEPTOR LOST - LAUNCHING A SPARE" : "LAST INTERCEPTOR LOST", 4);
        }
    }

    void damageStation(float amount, Vec3 at) {
        stationHull = std::max(0.0f, stationHull - amount);
        ++stationHits;
        alarm = 3;
        pending.push_back({Burst::Hit, at, Vec3{}, 40});
        sound.cue(Cue::Hit, at, 0.8f);
        if (stationHull <= 0 && phase == Phase::Playing) {
            phase = Phase::Lost;
            phaseClock = 0;
            for (int k = 0; k < 6; ++k) explode(at + randomDirection() * 40, Vec3{}, 3);
            say("FARLIGHT STATION IS LOST", 30);
        }
    }

    int frontTarget() const {
        int best = -1;
        float bestScore = 1e9f;
        Vec3 f = forward();
        for (std::size_t i = 0; i < raiders.size(); ++i) {
            const Raider &r = raiders[i];
            if (!r.alive) continue;
            Vec3 d = r.agent.position - ship.position;
            float l = numen::length(d);
            float c = dot(d / std::max(l, 1.0f), f);
            float s = l * (2 - c) * (r.kind == 1 ? 0.8f : 1.0f);
            if (s < bestScore) {
                bestScore = s;
                best = int(i);
            }
        }
        return best;
    }

    void autopilot(Controls &c) {
        c = Controls{};
        if (!ship.alive) return;
        int t = ship.target;
        if (t < 0 || t >= int(raiders.size()) || !raiders[std::size_t(t)].alive) t = frontTarget();
        ship.target = t;
        Vec3 aim = Vec3{0, 0, 0} + Vec3{0, 0, 600};
        Vec3 tv;
        if (t >= 0) {
            const Raider &r = raiders[std::size_t(t)];
            aim = nav::intercept(ship.position, ship.velocity, r.agent.position, r.agent.velocity, kBoltSpeed);
            tv = r.agent.velocity;
        }
        for (const Obstacle &o : station) {
            Vec3 d = ship.position - o.centre;
            float l = numen::length(d);
            if (l < o.radius + 60) aim = aim + d / std::max(l, 1.0f) * 400;
        }
        Vec3 d = aim - ship.position;
        float dist = numen::length(d);
        Vec3 dir = safeNormal(d, forward());
        float x = dot(dir, right()), y = dot(dir, up()), z = dot(dir, forward());
        float angle = std::atan2(std::sqrt(x * x + y * y), z);
        c.pitch = std::clamp(y * 3, -1.0f, 1.0f);
        c.yaw = std::clamp(-x * 2.5f, -1.0f, 1.0f);
        c.roll = std::clamp(-x * 2.0f * (angle > 0.3f ? 1.0f : 0.3f), -1.0f, 1.0f);
        float want = dist > 900 ? kMaxSpeed : std::clamp(numen::length(tv) + 15, 50.0f, 140.0f);
        c.throttle = std::clamp((want - ship.speed) / 30, -1.0f, 1.0f);
        c.fire = t >= 0 && angle < 0.05f + 20 / std::max(dist, 1.0f) && dist < 1100;
        c.missile = ship.lock >= 0.8f && t >= 0 && raiders[std::size_t(t)].kind == 1 && ship.missiles > 0;
    }

    void fly(float dt, const Controls &input) {
        Controls c = input;
        if (demo) autopilot(c);
        if (!ship.alive) {
            ship.respawn -= dt;
            if (ship.respawn <= 0 && lives > 0 && phase == Phase::Playing) {
                int missiles = ship.missiles;
                resetShip();
                ship.missiles = std::max(missiles, 4);
            }
            return;
        }
        Vec3 wantRate{c.pitch * 1.3f, c.yaw * 0.75f, c.roll * 2.4f};
        Vec3 dw = wantRate - ship.spin;
        float most = 4.5f * dt;
        float l = numen::length(dw);
        if (l > most) dw = dw * (most / l);
        ship.spin = ship.spin + dw;
        float angle = numen::length(ship.spin) * dt;
        if (angle > 1e-6f) ship.rotation = (ship.rotation * Quat::axisAngle(ship.spin / numen::length(ship.spin), angle)).normalized();
        ship.speed = std::clamp(ship.speed + c.throttle * 55 * dt, 0.0f, kMaxSpeed);
        Vec3 f = forward();
        Vec3 want = f * ship.speed;
        Vec3 delta = want - ship.velocity;
        float along = dot(delta, f);
        Vec3 side = delta - f * along;
        float main = std::clamp(along, -18 * dt, 38 * dt);
        float rcsLimit = 22 * dt;
        float sl = numen::length(side);
        if (sl > rcsLimit) side = side * (rcsLimit / sl);
        ship.velocity = ship.velocity + f * main + side;
        ship.thrust = std::clamp(main / (38 * dt), 0.0f, 1.0f) * 0.8f + std::min(0.2f, ship.speed / kMaxSpeed * 0.2f);
        Vec3 next = ship.position + ship.velocity * dt;
        if (hitsStation(ship.position, next) || hitsRock(ship.position, next)) {
            ship.integrity = 0;
            damageShip(1, ship.position);
            if (ship.alive) {
                ship.alive = false;
                ship.respawn = 4;
                --lives;
                explode(ship.position, Vec3{}, 1.6f);
            }
            return;
        }
        ship.position = next;
        if (numen::length(ship.position) > kArena) {
            Vec3 back = normalize(ship.position) * -1.0f;
            ship.velocity = ship.velocity + back * (30 * dt);
        }
        ship.hitShake = std::max(0.0f, ship.hitShake - dt * 1.5f);
        if (c.target && !ship.targetHeld) {
            int count = int(raiders.size());
            for (int k = 1; k <= count; ++k) {
                int i = (ship.target + k + count) % std::max(count, 1);
                if (raiders[std::size_t(i)].alive) {
                    ship.target = i;
                    ship.lock = 0;
                    break;
                }
            }
        }
        ship.targetHeld = c.target;
        if (ship.target < 0 || ship.target >= int(raiders.size()) || !raiders[std::size_t(ship.target)].alive) {
            ship.target = frontTarget();
            ship.lock = 0;
        }
        if (ship.target >= 0) {
            const Raider &r = raiders[std::size_t(ship.target)];
            Vec3 d = r.agent.position - ship.position;
            float dist = numen::length(d);
            float cone = dot(d / std::max(dist, 1.0f), f);
            if (dist < 2000 && cone > 0.94f) ship.lock = std::min(1.0f, ship.lock + dt / 0.8f);
            else ship.lock = std::max(0.0f, ship.lock - dt * 2);
        }
        ship.gunClock -= dt;
        if (c.fire && ship.gunClock <= 0 && phase != Phase::Title) {
            ship.gunClock = 0.085f;
            ship.gun ^= 1;
            Vec3 muzzle = ship.rotation.rotate(Vec3{ship.gun ? 0.7f : -0.7f, -0.5f, -6});
            bolts.push_back({ship.position + muzzle, ship.velocity + f * kBoltSpeed, 0, 1.6f});
            ++shots;
            sound.cue(Cue::Cannon, ship.position, 1);
        }
        if (c.missile && !ship.missileHeld && ship.missiles > 0 && phase != Phase::Title) {
            for (Rocket &r : rockets) {
                if (r.alive) continue;
                r = Rocket{};
                r.alive = true;
                r.team = 0;
                r.target = ship.lock >= 1 ? ship.target : -1;
                r.position = ship.position + ship.rotation.rotate(Vec3{0, -1.4f, -1});
                r.velocity = ship.velocity + f * 20 - up() * 6;
                r.life = 9;
                --ship.missiles;
                ++launches;
                sound.cue(Cue::Launch, ship.position, 1);
                break;
            }
        }
        ship.missileHeld = c.missile;
    }

    void think(Raider &r, float dt) {
        nav::Agent &a = r.agent;
        Vec3 force;
        Vec3 toShip = ship.position - a.position;
        float shipDist = numen::length(toShip);
        r.timer -= dt;
        r.cooldown -= dt;
        Vec3 target;
        if (r.kind == 0) {
            if (ship.alive && shipDist < 450 && r.mode != Mode::Dogfight && r.timer <= 0) {
                r.mode = Mode::Dogfight;
                r.timer = 6 + 4 * unit(r.seed + std::uint32_t(clock));
            }
            switch (r.mode) {
            case Mode::Approach: {
                float a0 = unit(r.seed) * 2 * numen::kPi;
                r.aim = Vec3{std::cos(a0) * 70, std::sin(a0) * 70, (unit(r.seed + 1) - 0.5f) * 200};
                force = nav::seek(a, r.aim * 3);
                if (numen::length(a.position - r.aim) < 520) {
                    r.mode = Mode::Strafe;
                    r.timer = 5;
                }
                target = r.aim;
                break;
            }
            case Mode::Strafe:
                force = nav::seek(a, r.aim);
                target = r.aim;
                if (numen::length(a.position - r.aim) < 160 || r.timer <= 0) {
                    r.mode = Mode::Extend;
                    r.timer = 7;
                }
                break;
            case Mode::Extend: {
                Vec3 away = safeNormal(a.position, Vec3{1, 0, 0});
                force = nav::seek(a, away * 1400 + nav::wander(a, r.seed, float(clock), 300, 0.5f));
                if (r.timer <= 0) {
                    r.mode = Mode::Approach;
                    r.seed += 17;
                }
                break;
            }
            case Mode::Dogfight: {
                nav::Agent quarry;
                quarry.position = ship.position;
                quarry.velocity = ship.velocity;
                force = nav::pursue(a, quarry, 3);
                target = ship.position;
                if (r.timer <= 0 || !ship.alive) {
                    r.mode = Mode::Extend;
                    r.timer = 5;
                }
                break;
            }
            case Mode::Stand: break;
            }
        } else {
            Vec3 post = safeNormal(a.position, Vec3{1, 0, 0}) * 820.0f;
            force = nav::arrive(a, post, 300);
            target = Vec3{};
            if (ship.alive && shipDist < 600) target = ship.position;
            r.salvo -= dt;
            if (r.salvo <= 0 && phase == Phase::Playing) {
                r.salvo = 9 + 4 * unit(r.seed + std::uint32_t(clock * 10));
                for (Rocket &m : rockets) {
                    if (m.alive) continue;
                    m = Rocket{};
                    m.alive = true;
                    m.team = 1;
                    m.target = -1;
                    m.position = a.position + r.rotation.rotate(Vec3{0, -2.5f, -8});
                    m.velocity = a.velocity + safeNormal(-a.position, Vec3{1, 0, 0}) * 30;
                    m.life = 30;
                    ++launches;
                    sound.cue(Cue::Hostile, a.position, 0.9f);
                    break;
                }
            }
        }
        for (const Obstacle &o : station) force = force + nav::avoid(a, o.centre, o.radius + 25, 120) * 2.0f;
        for (const Obstacle &o : rocks)
            if (numen::length(o.centre - a.position) < o.radius + 300) force = force + nav::avoid(a, o.centre, o.radius + 20, 150) * 2.0f;
        for (const Raider &other : raiders)
            if (&other != &r && other.alive) force = force + nav::separate(a, other.agent.position, 60) * 1.5f;
        force = force + nav::contain(a, Vec3{}, kArena, 300);
        Vec3 before = a.velocity;
        nav::integrate(a, force, dt);
        if (r.kind == 0 && a.speed() < 40) a.velocity = safeNormal(a.velocity, Vec3{0, 0, -1}) * 40;
        Vec3 acceleration = (a.velocity - before) / dt;
        r.up = nav::bank(r.up, a.velocity, acceleration, r.kind == 0 ? 0.6f : 0.2f, dt);
        r.rotation = nav::orientation(safeNormal(a.velocity, Vec3{0, 0, -1}), r.up);
        if (numen::length(target) > 0 || r.mode == Mode::Strafe) {
            Vec3 aimAt = target;
            Vec3 aimVel = numen::length(target - ship.position) < 1 ? ship.velocity : Vec3{};
            Vec3 lead = nav::intercept(a.position, a.velocity, aimAt, aimVel, kHostileSpeed);
            Vec3 d = lead - a.position;
            float dist = numen::length(d);
            Vec3 heading = safeNormal(a.velocity, Vec3{0, 0, -1});
            if (r.cooldown <= 0 && dist < 900 && dot(d / std::max(dist, 1.0f), heading) > 0.97f) {
                r.cooldown = (r.kind == 0 ? 0.32f : 0.7f) * (r.mode == Mode::Dogfight ? 1.0f : 1.8f);
                Vec3 spread = randomDirection() * 0.012f;
                Vec3 dir = safeNormal(d / std::max(dist, 1.0f) + spread, heading);
                bolts.push_back({a.position + heading * 5, a.velocity + dir * kHostileSpeed, 1, 1.6f});
                ++hostileShots;
                if (numen::length(a.position - view3.position) < 900) sound.cue(Cue::Hostile, a.position, 0.4f);
            }
        }
    }

    void guide(Rocket &m, float dt) {
        m.life -= dt;
        Vec3 aim;
        Vec3 aimVel;
        bool locked = false;
        if (m.team == 0) {
            if (m.target >= 0 && m.target < int(raiders.size()) && raiders[std::size_t(m.target)].alive) {
                aim = raiders[std::size_t(m.target)].agent.position;
                aimVel = raiders[std::size_t(m.target)].agent.velocity;
                locked = true;
            }
        } else {
            Quat q = ringRotation();
            float a = float(m.life) * 0.1f;
            aim = q.rotate(Vec3{std::cos(a) * kRingRadius, std::sin(a) * kRingRadius, 0});
            if (numen::length(m.position - Vec3{0, 0, 0}) < 400) aim = Vec3{0, 0, 0};
            locked = true;
        }
        float top = m.team == 0 ? 340.0f : 150.0f;
        float accel = m.team == 0 ? 160.0f : 45.0f;
        Vec3 heading = safeNormal(m.velocity, Vec3{0, 0, -1});
        if (locked) {
            Vec3 lead = nav::intercept(m.position, m.velocity, aim, aimVel, std::max(numen::length(m.velocity), 60.0f));
            Vec3 want = safeNormal(lead - m.position, heading) * top;
            Vec3 d = want - m.velocity;
            float l = numen::length(d);
            if (l > accel * dt) d = d * (accel * dt / l);
            m.velocity = m.velocity + d;
        } else {
            m.velocity = m.velocity + heading * (accel * dt);
            if (numen::length(m.velocity) > top) m.velocity = safeNormal(m.velocity, heading) * top;
        }
        Vec3 next = m.position + m.velocity * dt;
        m.trailClock -= dt;
        if (m.trailClock <= 0) {
            m.trailClock = 0.05f;
            m.trail.insert(m.trail.begin(), m.position);
            if (m.trail.size() > 40) m.trail.pop_back();
        }
        bool burst = m.life <= 0;
        if (m.team == 0) {
            for (Raider &r : raiders) {
                if (!r.alive) continue;
                if (segmentHits(m.position, next, r.agent.position, r.kind == 0 ? 9.0f : 14.0f)) {
                    r.health -= 6;
                    if (r.health <= 0) kill(r);
                    burst = true;
                    break;
                }
            }
        } else {
            if (hitsStation(m.position, next)) {
                damageStation(9, m.position);
                burst = true;
            }
            if (ship.alive && segmentHits(m.position, next, ship.position, 6)) {
                damageShip(30, m.position);
                burst = true;
            }
        }
        if (hitsRock(m.position, next)) burst = true;
        m.position = next;
        if (burst) {
            m.alive = false;
            explode(m.position, m.velocity * 0.2f, 0.8f);
        }
    }

    void shoot(float dt) {
        for (Bolt &b : bolts) {
            Vec3 next = b.position + b.velocity * dt;
            b.life -= dt;
            bool gone = false;
            if (b.team == 0) {
                for (Raider &r : raiders) {
                    if (!r.alive) continue;
                    if (segmentHits(b.position, next, r.agent.position, r.kind == 0 ? 4.5f : 8.0f)) {
                        --r.health;
                        ++hits;
                        pending.push_back({Burst::Hit, b.position, r.agent.velocity, 14});
                        sound.cue(Cue::Clank, r.agent.position, 0.6f);
                        if (r.health <= 0) kill(r);
                        else if (r.kind == 0 && r.mode != Mode::Dogfight) {
                            r.mode = Mode::Dogfight;
                            r.timer = 5;
                        }
                        gone = true;
                        break;
                    }
                }
                if (!gone)
                    for (Rocket &m : rockets) {
                        if (!m.alive || m.team != 1) continue;
                        if (segmentHits(b.position, next, m.position, 3.5f)) {
                            m.alive = false;
                            score += 50;
                            explode(m.position, m.velocity * 0.2f, 0.7f);
                            gone = true;
                            break;
                        }
                    }
            } else if (ship.alive && segmentHits(b.position, next, ship.position, 4.5f)) {
                damageShip(3, b.position);
                gone = true;
            }
            if (!gone && hitsStation(b.position, next)) {
                if (b.team == 1) damageStation(0.15f, b.position);
                else pending.push_back({Burst::Hit, b.position, Vec3{}, 8});
                gone = true;
            }
            if (!gone && hitsRock(b.position, next)) {
                pending.push_back({Burst::Puff, b.position, Vec3{}, 10});
                gone = true;
            }
            b.position = next;
            if (gone) b.life = -1;
        }
        bolts.erase(std::remove_if(bolts.begin(), bolts.end(), [](const Bolt &b) { return b.life <= 0; }), bolts.end());
    }

    void step(float dt, const Controls &c) {
        clock += dt;
        spin += kSpin * dt;
        world.moveKinematic(ringBody, Vec3{}, ringRotation(), dt);
        world.step();
        for (Shard &s : shards) {
            if (!s.alive) continue;
            s.age += dt;
            Vec3 v = world.linearVelocity(s.body);
            if (numen::length(v - s.lastVelocity) > 6 && numen::length(world.position(s.body) - view3.position) < 600)
                sound.cue(Cue::Clank, world.position(s.body), 0.5f);
            s.lastVelocity = v;
            if (s.age > 40 || numen::length(world.position(s.body)) > kArena * 1.5f) {
                world.destroyBody(s.body);
                s.alive = false;
            }
        }
        for (Flash &f : flashes) f.age += dt;
        flashes.erase(std::remove_if(flashes.begin(), flashes.end(), [](const Flash &f) { return f.age > 1.5f; }), flashes.end());
        alarm = std::max(0.0f, alarm - dt);
        if (phase == Phase::Title) {
            demoFlight(dt);
            return;
        }
        fly(dt, c);
        if (phase == Phase::Playing || phase == Phase::Cleared || phase == Phase::Briefing)
            for (Raider &r : raiders)
                if (r.alive) think(r, dt);
        for (Rocket &m : rockets)
            if (m.alive) guide(m, dt);
        shoot(dt);
        phaseClock -= dt;
        if (phase == Phase::Briefing && phaseClock <= 0) spawnWave();
        if (phase == Phase::Playing) {
            bool any = false;
            for (const Raider &r : raiders) any = any || r.alive;
            for (const Rocket &m : rockets) any = any || (m.alive && m.team == 1);
            if (!any) {
                long bonus = long(stationHull) * 10;
                score += bonus;
                if (wave >= kWaves) {
                    phase = Phase::Won;
                    score += long(lives) * 1000;
                    say("FARLIGHT HOLDS - ALL RAIDERS DESTROYED", 30);
                    sound.beep(true);
                } else {
                    phase = Phase::Cleared;
                    phaseClock = 6;
                    say("WAVE " + std::to_string(wave) + " CLEARED  +" + std::to_string(bonus), 5);
                    sound.beep(false);
                }
            }
            if (lives <= 0 && !ship.alive && phase == Phase::Playing) {
                phase = Phase::Lost;
                say("NO INTERCEPTORS LEFT", 30);
            }
        }
        if (phase == Phase::Cleared && phaseClock <= 0) spawnWave();
    }

    void demoFlight(float dt) {
        float a = float(clock) * 0.05f;
        ship.position = Vec3{std::cos(a) * 320, 40 + 30 * std::sin(a * 1.7f), std::sin(a) * 320};
        Vec3 tangent = normalize(Vec3{-std::sin(a), 0.05f * std::cos(a * 1.7f), std::cos(a)});
        ship.velocity = tangent * 16;
        ship.rotation = nav::orientation(tangent, normalize(Vec3{std::cos(a) * -0.3f, 1, std::sin(a) * -0.3f}));
        ship.thrust = 0.3f;
        (void)dt;
    }

    void updateCamera(float dt, const Controls &c) {
        numen::render::Camera camera;
        camera.nearPlane = 0.5f;
        camera.farPlane = 120000;
        camera.verticalFov = 0.95f;
        if (phase == Phase::Title) {
            float t = float(clock);
            float a = t * 0.025f + 0.6f;
            camera.position = Vec3{std::cos(a) * 520, 120 + 60 * std::sin(t * 0.03f), std::sin(a) * 420 + 200};
            camera.target = Vec3{0, -10, 0};
            camera.verticalFov = 0.8f;
            view3 = camera;
            cameraReady = false;
            return;
        }
        bool manual = std::fabs(c.orbit) > 1e-4f || std::fabs(c.tilt) > 1e-4f;
        orbit += c.orbit;
        tilt = std::clamp(tilt + c.tilt, -1.2f, 1.2f);
        zoom = std::clamp(zoom * (1 + c.zoom), 0.5f, 4.0f);
        idle = manual ? 0 : idle + dt;
        if (idle > 2) {
            orbit *= std::exp(-dt * 1.5f);
            tilt *= std::exp(-dt * 1.5f);
        }
        Vec3 f = forward(), u = up();
        Vec3 shake = ship.hitShake > 0 ? Vec3{unit(seed * 3) - 0.5f, unit(seed * 5) - 0.5f, 0} * (ship.hitShake * 0.6f) : Vec3{};
        if (view == 1 && ship.alive) {
            camera.position = ship.position + ship.rotation.rotate(Vec3{0, 1.15f, -2.6f} + shake * 0.1f);
            camera.target = camera.position + f * 100;
            camera.up = u;
            camera.verticalFov = 1.05f;
            view3 = camera;
            cameraReady = false;
            return;
        }
        Quat around = Quat::axisAngle(u, orbit) * Quat::axisAngle(right(), -tilt);
        Vec3 offset = around.rotate(f * (-20.0f * zoom) + u * (5.5f * zoom));
        Vec3 position = ship.position + offset + ship.rotation.rotate(shake);
        Vec3 target = ship.position + around.rotate(f * 30.0f);
        if (!ship.alive) {
            position = eye;
            target = look + (ship.position - look) * 0.02f;
        }
        if (!cameraReady) {
            eye = position;
            look = target;
            eyeUp = u;
            cameraReady = true;
        }
        float k = 1 - std::exp(-dt * 10);
        eye = eye + (position - eye) * k;
        look = look + (target - look) * (1 - std::exp(-dt * 14));
        eyeUp = safeNormal(eyeUp + (u - eyeUp) * (1 - std::exp(-dt * 5)), u);
        camera.position = eye;
        camera.target = look;
        camera.up = eyeUp;
        view3 = camera;
    }

    Vec2 project(Vec3 p, bool &visible) const {
        Vec3 d = p - view3.position;
        Vec3 f = view3.forward(), r = view3.right(), u = view3.trueUp();
        float z = dot(d, f);
        visible = z > 1;
        float t = std::tan(view3.verticalFov * 0.5f);
        return Vec2{dot(d, r) / std::max(z, 0.01f) / t, dot(d, u) / std::max(z, 0.01f) / t};
    }

    void bracket(MeshData &m, Vec2 c, float s, Vec3 colour) {
        float w = s * 0.12f;
        for (float sx : {-1.0f, 1.0f})
            for (float sy : {-1.0f, 1.0f}) {
                Vec2 corner{c.x + sx * s, c.y + sy * s};
                numen::games::addPanel(m, Vec2{std::min(corner.x, corner.x - sx * s * 0.45f), std::min(corner.y, corner.y - sy * w)},
                                       Vec2{std::max(corner.x, corner.x - sx * s * 0.45f), std::max(corner.y, corner.y - sy * w)}, colour);
                numen::games::addPanel(m, Vec2{std::min(corner.x, corner.x - sx * w), std::min(corner.y, corner.y - sy * s * 0.45f)},
                                       Vec2{std::max(corner.x, corner.x - sx * w), std::max(corner.y, corner.y - sy * s * 0.45f)}, colour);
            }
    }

    void buildHud() {
        Vec3 white{0.9f, 0.97f, 1.0f}, green{0.45f, 1.0f, 0.7f}, amber{1.0f, 0.68f, 0.25f}, red{1.0f, 0.3f, 0.22f}, dim{0.6f, 0.7f, 0.78f};
        float a = aspect;
        bool showMessage = !message.empty() && float(clock) < messageUntil;
        std::string key;
        if (phase != Phase::Title) {
            key = std::to_string(int(clock * 30));
        } else {
            key = "title" + std::to_string(int(a * 100));
        }
        if (key == hudKey) return;
        hudKey = key;
        ++revision;
        MeshData m;
        if (phase == Phase::Title) {
            numen::games::addText(m, "FARLIGHT", Vec2{0, 0.45f}, 0.2f, 0.5f, white);
            numen::games::addText(m, "HOLD THE STATION AGAINST FIVE WAVES OF RAIDERS", Vec2{0, 0.28f}, 0.045f, 0.5f, dim);
            numen::games::addText(m, "SKIFFS STRAFE THE HULL - LANCERS FIRE MISSILES AT IT", Vec2{0, 0.21f}, 0.04f, 0.5f, dim);
            numen::games::addText(m, "PRESS RETURN TO LAUNCH", Vec2{0, -0.45f}, 0.055f, 0.5f, amber);
            numen::games::addText(m, "ARROWS PITCH AND YAW   A D ROLL   W S THROTTLE   SPACE CANNON   X MISSILE", Vec2{0, -0.62f}, 0.03f, 0.5f, dim);
            numen::games::addText(m, "Z NEXT TARGET   C COCKPIT   MOUSE DRAG LOOKS AROUND   SCROLL ZOOMS   P PAUSES", Vec2{0, -0.68f}, 0.03f, 0.5f,
                                  dim);
            hud = m;
            return;
        }
        numen::games::addText(m, numen::games::padded(score, 6), Vec2{-a + 0.08f, 0.86f}, 0.06f, 0, white);
        numen::games::addText(m, "WAVE " + std::to_string(std::max(wave, 1)) + "/" + std::to_string(kWaves), Vec2{-a + 0.08f, 0.77f}, 0.04f, 0,
                              dim);
        numen::games::addText(m, "STATION", Vec2{a - 0.08f, 0.88f}, 0.035f, 1, dim);
        numen::games::addBar(m, Vec2{a - 0.6f, 0.8f}, Vec2{a - 0.08f, 0.83f}, stationHull / 100,
                             stationHull > 50 ? green : stationHull > 25 ? amber : red, Vec3{0.06f, 0.07f, 0.08f});
        numen::games::addText(m, "HULL", Vec2{a - 0.08f, 0.74f}, 0.035f, 1, dim);
        numen::games::addBar(m, Vec2{a - 0.6f, 0.66f}, Vec2{a - 0.08f, 0.69f}, std::max(ship.integrity, 0.0f) / 100,
                             ship.integrity > 50 ? green : ship.integrity > 25 ? amber : red, Vec3{0.06f, 0.07f, 0.08f});
        std::string spare;
        for (int k = 0; k < std::max(lives - 1, 0); ++k) spare += "I ";
        numen::games::addText(m, "SPARES " + spare, Vec2{a - 0.08f, 0.58f}, 0.035f, 1, dim);
        numen::games::addText(m, std::to_string(int(numen::length(ship.velocity))) + " M/S", Vec2{-a + 0.08f, -0.86f}, 0.05f, 0, white);
        numen::games::addBar(m, Vec2{-a + 0.08f, -0.76f}, Vec2{-a + 0.5f, -0.74f}, ship.speed / kMaxSpeed, green, Vec3{0.06f, 0.07f, 0.08f});
        numen::games::addText(m, "MISSILES " + std::to_string(ship.missiles), Vec2{a - 0.08f, -0.86f}, 0.045f, 1, ship.missiles ? white : red);
        if (demo) numen::games::addText(m, "DEMO", Vec2{-a + 0.08f, 0.69f}, 0.04f, 0, amber);
        if (ship.alive && view == 0) {
            bool shown = false;
            Vec2 aim = project(ship.position + forward() * 400, shown);
            if (shown) {
                numen::games::addPanel(m, Vec2{aim.x - 0.025f, aim.y - 0.003f}, Vec2{aim.x - 0.008f, aim.y + 0.003f}, green);
                numen::games::addPanel(m, Vec2{aim.x + 0.008f, aim.y - 0.003f}, Vec2{aim.x + 0.025f, aim.y + 0.003f}, green);
                numen::games::addPanel(m, Vec2{aim.x - 0.003f, aim.y - 0.025f}, Vec2{aim.x + 0.003f, aim.y - 0.008f}, green);
            }
        }
        if (view == 1 && ship.alive) {
            numen::games::addPanel(m, Vec2{-0.03f, -0.003f}, Vec2{-0.01f, 0.003f}, green);
            numen::games::addPanel(m, Vec2{0.01f, -0.003f}, Vec2{0.03f, 0.003f}, green);
        }
        for (std::size_t i = 0; i < raiders.size(); ++i) {
            const Raider &r = raiders[i];
            if (!r.alive) continue;
            bool shown = false;
            Vec2 p = project(r.agent.position, shown);
            bool chosen = int(i) == ship.target;
            if (!shown || std::fabs(p.x) > a || std::fabs(p.y) > 1) {
                if (chosen) {
                    Vec3 d = r.agent.position - view3.position;
                    float ang = std::atan2(dot(d, view3.trueUp()), dot(d, view3.right()));
                    numen::games::addArrow(m, Vec2{std::cos(ang) * 0.55f, std::sin(ang) * 0.55f}, 0.05f, ang, amber);
                }
                continue;
            }
            float dist = numen::length(r.agent.position - view3.position);
            float s = std::clamp(40 / dist, 0.018f, 0.08f);
            Vec3 colour = chosen ? (ship.lock >= 1 ? red : amber) : Vec3{0.85f, 0.35f, 0.25f};
            bracket(m, p, s, colour);
            if (chosen) {
                numen::games::addText(m, std::to_string(int(dist)) + " M", Vec2{p.x, p.y - s - 0.05f}, 0.03f, 0.5f, colour);
                if (ship.lock > 0 && ship.lock < 1) bracket(m, p, s * (2.2f - ship.lock * 1.2f), amber);
                if (ship.lock >= 1) numen::games::addText(m, "LOCK", Vec2{p.x, p.y + s + 0.02f}, 0.03f, 0.5f, red);
            }
        }
        for (const Rocket &rk : rockets) {
            if (!rk.alive || rk.team != 1) continue;
            bool shown = false;
            Vec2 p = project(rk.position, shown);
            if (shown && std::fabs(p.x) < a && std::fabs(p.y) < 1) bracket(m, p, 0.015f, red);
        }
        if (phase == Phase::Won || phase == Phase::Lost) {
            numen::games::addText(m, phase == Phase::Won ? "STATION SAVED" : "STATION LOST", Vec2{0, 0.3f}, 0.1f, 0.5f,
                                  phase == Phase::Won ? green : red);
            numen::games::addText(m, "SCORE " + std::to_string(score) + "   KILLS " + std::to_string(kills), Vec2{0, 0.16f}, 0.05f, 0.5f, white);
            numen::games::addText(m, "PRESS RETURN TO FLY AGAIN", Vec2{0, -0.2f}, 0.04f, 0.5f, dim);
        }
        if (showMessage && phase != Phase::Won && phase != Phase::Lost) numen::games::addText(m, message, Vec2{0, 0.55f}, 0.045f, 0.5f, amber);
        if (alarm > 0 && std::fmod(float(clock), 0.6f) < 0.35f) numen::games::addText(m, "STATION HIT", Vec2{0, 0.45f}, 0.04f, 0.5f, red);
        hud = m;
    }

    Hearing hearing() const {
        Hearing h;
        h.listener = view3.position;
        h.forward = view3.forward();
        h.ship = ship.position;
        h.velocity = ship.velocity;
        h.thrust = ship.alive ? ship.thrust : 0.0f;
        h.turning = ship.alive ? numen::length(ship.spin) : 0.0f;
        h.locking = ship.lock;
        h.locked = ship.lock >= 1;
        h.title = phase == Phase::Title;
        h.playing = phase != Phase::Title;
        h.won = phase == Phase::Won;
        h.lost = phase == Phase::Lost;
        h.alarm = alarm > 0;
        std::vector<std::pair<float, Vec3>> near;
        for (const Raider &r : raiders)
            if (r.alive) near.push_back({numen::length(r.agent.position - view3.position), r.agent.position});
        std::sort(near.begin(), near.end(), [](const auto &x, const auto &y) { return x.first < y.first; });
        for (std::size_t k = 0; k < 4 && k < near.size(); ++k) {
            h.raiders[k] = near[k].second;
            h.raiderLevel[k] = 0.5f;
        }
        return h;
    }

    void advance(double time, const Controls &c) {
        aspect = c.aspect;
        if (!sound.running()) sound.start();
        if (lastTime < 0) lastTime = time;
        double elapsed = std::clamp(time - lastTime, 0.0, 1.0);
        lastTime = time;
        if (c.start && !startHeld && (phase == Phase::Title || phase == Phase::Won || phase == Phase::Lost)) begin();
        startHeld = c.start;
        if (c.camera && !cameraHeld) view = 1 - view;
        cameraHeld = c.camera;
        accumulator += elapsed;
        int steps = 0;
        while (accumulator >= kStep && steps < 6) {
            accumulator -= kStep;
            step(float(kStep), c);
            Controls still;
            updateCamera(float(kStep), steps == 0 ? c : still);
            ++steps;
        }
        if (accumulator > kStep * 6) accumulator = 0;
        if (steps > 0) sound.update(hearing(), float(kStep) * float(steps));
        buildHud();
    }
};

Game::Game() : state_(std::make_shared<State>()) {}

MeshData Game::frame(int part) const { return stationFrame(part); }
MeshData Game::ring(int part) const { return stationRing(part); }
MeshData Game::windows() const { return stationWindows(); }
MeshData Game::arrays() const { return solarArrays(); }
MeshData Game::ice() const { return state_->iceMesh; }
MeshData Game::fighter(int part) const { return interceptor(part); }
MeshData Game::raider(int kind, int part) const { return kind == 0 ? skiff(part) : lancer(part); }
numen::render::SurfaceMaps Game::hull() const { return hullMaps(); }
void Game::noteFireballs(int spawned, int active) {
    state_->fireballs = spawned;
    state_->fireballsActive = active;
}
MeshData Game::rocket() const { return missile(); }
MeshData Game::shard(int kind) const { return chunk(std::uint32_t(kind * 7 + 3)); }

numen::Transform Game::ringTransform() const { return placed(Vec3{}, state_->ringRotation()); }
numen::Transform Game::playerTransform() const { return placed(state_->ship.position, state_->ship.rotation); }
bool Game::playerShown() const { return state_->ship.alive && !(state_->view == 1 && state_->phase != Phase::Title); }
int Game::raiderCount() const { return int(state_->raiders.size()); }
int Game::raiderKind(int index) const { return state_->raiders[std::size_t(index)].kind; }
bool Game::raiderShown(int index) const { return state_->raiders[std::size_t(index)].alive; }

numen::Transform Game::raiderTransform(int index) const {
    const Raider &r = state_->raiders[std::size_t(index)];
    return placed(r.agent.position, r.rotation);
}

int Game::rocketCount() const { return kRockets; }
bool Game::rocketShown(int index) const { return state_->rockets[std::size_t(index)].alive; }

numen::Transform Game::rocketTransform(int index) const {
    const Rocket &r = state_->rockets[std::size_t(index)];
    return placed(r.position, nav::orientation(safeNormal(r.velocity, Vec3{0, 0, -1}), Vec3{0, 1, 0}));
}

int Game::shardCount() const { return kShards; }
int Game::shardKind(int index) const { return index % 4; }
bool Game::shardShown(int index) const { return state_->shards[std::size_t(index)].alive; }

numen::Transform Game::shardTransform(int index) const {
    const Shard &s = state_->shards[std::size_t(index)];
    if (!s.alive) return placed(Vec3{0, -1e5f, 0});
    physics::Pose p = state_->world.pose(s.body);
    return placed(p.position, p.rotation, Vec3{s.size, s.size * 0.6f, s.size * 0.8f});
}

MeshData Game::bolts(int team) const {
    MeshData m;
    for (const Bolt &b : state_->bolts) {
        if (b.team != team) continue;
        Vec3 d = safeNormal(b.velocity - (team == 0 ? state_->ship.velocity : Vec3{}), Vec3{0, 0, -1});
        Vec3 colour = team == 0 ? Vec3{1.0f, 0.78f, 0.45f} : Vec3{1.0f, 0.3f, 0.12f};
        numen::render::addStreak(m, b.position - d * 14, b.position, team == 0 ? 0.35f : 0.5f, colour, team == 0 ? 6 : 5);
    }
    return m;
}

MeshData Game::glows() const {
    const State &s = *state_;
    MeshData m;
    if (s.ship.alive) {
        for (float side : {-1.0f, 1.0f}) {
            Vec3 at = s.ship.position + s.ship.rotation.rotate(Vec3{side * 1.55f, -0.2f, 7.5f});
            float k = 0.25f + s.ship.thrust;
            numen::render::addBillboard(m, at, 1.6f + 1.4f * s.ship.thrust, Vec3{0.55f, 0.72f, 1.0f} * (3 * k), 0);
        }
    }
    for (const Raider &r : s.raiders) {
        if (!r.alive) continue;
        if (r.kind == 0) {
            for (int k = 0; k < 3; ++k) {
                float a = float(k) / 3 * 2 * numen::kPi + 0.5f;
                Vec3 at = r.agent.position + r.rotation.rotate(Vec3{std::cos(a) * 3.3f, std::sin(a) * 3.3f, 1.7f});
                numen::render::addBillboard(m, at, 1.3f, Vec3{1.0f, 0.45f, 0.2f} * 2.5f, 0);
            }
        } else {
            for (float side : {-1.0f, 1.0f}) {
                Vec3 at = r.agent.position + r.rotation.rotate(Vec3{side * 4.8f, 0, 6.8f});
                numen::render::addBillboard(m, at, 2.6f, Vec3{1.0f, 0.5f, 0.25f} * 2.5f, 0);
            }
        }
    }
    for (const Rocket &r : s.rockets) {
        if (!r.alive) continue;
        Vec3 d = safeNormal(r.velocity, Vec3{0, 0, -1});
        numen::render::addBillboard(m, r.position - d * 1.4f, 2.2f, Vec3{1.0f, 0.75f, 0.45f} * 6, 0);
    }
    for (const Flash &f : s.flashes) {
        float k = std::exp(-f.age * 4);
        numen::render::addBillboard(m, f.position, f.size * (14 + 40 * f.age), Vec3{1.0f, 0.75f, 0.5f} * (8 * k), 0);
    }
    return m;
}

MeshData Game::trails() const {
    MeshData m;
    for (const Rocket &r : state_->rockets) {
        if (!r.alive || r.trail.size() < 2) continue;
        numen::render::Path points;
        points.push_back(r.position);
        for (const Vec3 &p : r.trail) points.push_back(p);
        numen::render::addRibbon(m, points, 1.2f, Vec3{0.75f, 0.72f, 0.7f} * 0.5f, 0.6f);
    }
    return m;
}

int Game::lightCount() const { return kLights; }

namespace {

const Flash *flashAt(const std::vector<Flash> &flashes, int index) {
    int k = int(flashes.size()) - 1 - index;
    return k >= 0 ? &flashes[std::size_t(k)] : nullptr;
}

}

Vec3 Game::lightPosition(int index) const {
    const Flash *f = flashAt(state_->flashes, index);
    return f ? f->position : Vec3{0, -1e5f, 0};
}

Vec3 Game::lightColour(int) const { return Vec3{1.0f, 0.6f, 0.3f}; }

float Game::lightIntensity(int index) const {
    const Flash *f = flashAt(state_->flashes, index);
    return f ? 60 * f->size * std::exp(-f->age * 3) : 0.0f;
}

float Game::lightRange(int index) const {
    const Flash *f = flashAt(state_->flashes, index);
    return f ? 80 + 60 * f->size : 1.0f;
}

int Game::takeBursts() {
    state_->taken = state_->pending;
    state_->pending.clear();
    return int(state_->taken.size());
}

int Game::burstKind(int index) const { return int(state_->taken[std::size_t(index)].kind); }
Vec3 Game::burstPosition(int index) const { return state_->taken[std::size_t(index)].at; }
Vec3 Game::burstVelocity(int index) const { return state_->taken[std::size_t(index)].velocity; }
int Game::burstSize(int index) const { return state_->taken[std::size_t(index)].size; }

void Game::advance(double time, const Controls &controls) { state_->advance(time, controls); }
numen::render::Camera Game::camera() const { return state_->view3; }
Vec3 Game::sunDirection() const { return normalize(Vec3{0.62f, 0.32f, 0.71f}); }
MeshData Game::hud() const { return state_->hud; }
numen::Transform Game::hudTransform() const { return numen::games::hudPlacement(state_->view3, 0.6f); }
int Game::hudRevision() const { return state_->revision; }
bool Game::title() const { return state_->phase == Phase::Title; }

std::string Game::status() const {
    const State &s = *state_;
    int alive = 0, rocketsAlive = 0, shardsAlive = 0;
    for (const Raider &r : s.raiders) alive += r.alive ? 1 : 0;
    for (const Rocket &r : s.rockets) rocketsAlive += r.alive ? 1 : 0;
    for (const Shard &r : s.shards) shardsAlive += r.alive ? 1 : 0;
    std::string out = "{\"ok\":true";
    out += ",\"phase\":" + quoted(phaseName(s.phase));
    out += ",\"demo\":" + std::string(s.demo ? "true" : "false");
    out += ",\"wave\":" + std::to_string(s.wave);
    out += ",\"waves\":" + std::to_string(kWaves);
    out += ",\"score\":" + std::to_string(s.score);
    out += ",\"kills\":" + std::to_string(s.kills);
    out += ",\"lives\":" + std::to_string(s.lives);
    out += ",\"raiders\":" + std::to_string(alive);
    out += ",\"rockets\":" + std::to_string(rocketsAlive);
    out += ",\"bolts\":" + std::to_string(s.bolts.size());
    out += ",\"shards\":" + std::to_string(shardsAlive);
    out += ",\"station\":" + number(s.stationHull, 1);
    out += ",\"station_hits\":" + std::to_string(s.stationHits);
    out += ",\"hull\":" + number(s.ship.integrity, 1);
    out += ",\"alive\":" + std::string(s.ship.alive ? "true" : "false");
    out += ",\"speed\":" + number(numen::length(s.ship.velocity), 2);
    out += ",\"set_speed\":" + number(s.ship.speed, 1);
    out += ",\"position\":" + vector(s.ship.position);
    out += ",\"forward\":" + vector(s.forward());
    out += ",\"climb\":" + number(s.forward().y);
    out += ",\"missiles\":" + std::to_string(s.ship.missiles);
    out += ",\"target\":" + std::to_string(s.ship.target);
    out += ",\"lock\":" + number(s.ship.lock, 2);
    out += ",\"shots\":" + std::to_string(s.shots);
    out += ",\"hostile_shots\":" + std::to_string(s.hostileShots);
    out += ",\"launches\":" + std::to_string(s.launches);
    out += ",\"hits\":" + std::to_string(s.hits);
    out += ",\"effects\":" + std::to_string(s.sound.effects());
    out += ",\"fireballs\":" + std::to_string(s.fireballs);
    out += ",\"fireballs_active\":" + std::to_string(s.fireballsActive);
    out += ",\"ring_angle\":" + number(std::fmod(s.spin, 2 * numen::kPi), 3);
    out += ",\"bodies\":" + std::to_string(s.world.bodyCount());
    out += ",\"view\":" + quoted(s.view == 1 ? "cockpit" : "chase");
    out += ",\"camera\":" + vector(s.view3.position);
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
        if (s.demo && (s.phase == Phase::Title || s.phase == Phase::Won || s.phase == Phase::Lost)) s.begin();
        return status();
    }
    if (verb == "camera" && words.size() == 2) {
        if (words[1] == "chase") s.view = 0;
        else if (words[1] == "cockpit") s.view = 1;
        else return "{\"ok\":false,\"error\":\"usage: game camera chase|cockpit\"}";
        return status();
    }
    if (verb == "wave" && words.size() == 1) {
        if (s.phase == Phase::Briefing || s.phase == Phase::Cleared) s.spawnWave();
        return status();
    }
    return "{\"ok\":false,\"error\":\"usage: game [start | title | demo on|off | camera chase|cockpit | wave]\"}";
}

std::string Game::audio(const Words &words) { return state_->sound.answer(words); }

}
