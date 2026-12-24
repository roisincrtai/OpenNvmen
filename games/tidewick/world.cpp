#include "world.hpp"

#include "paint.hpp"

#include <algorithm>
#include <cstdio>
#include <thread>

namespace tidewick {

namespace {

constexpr float kStep = 1.0f / 120.0f;
const Vec2 kHeroHalf{0.27f, 0.8f};

float len(Vec2 v) { return numen::length(v); }

const char *materialStep(Material m) {
    switch (m) {
    case Wood: return "wood";
    case Metal: return "metal";
    case Slate: return "slate";
    case Rock: return "rock";
    default: return "cobble";
    }
}

}

std::string jsonText(const std::string &s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string pair(Vec2 p) {
    char text[64];
    std::snprintf(text, sizeof text, "[%.3f,%.3f]", double(p.x), double(p.y));
    return text;
}

World::World() {
    std::thread a([this] { paintTiles(tiles, frames); });
    Frames actorFrames;
    std::thread b([this, &actorFrames] { paintActors(actors, actorFrames); });
    Frames propFrames;
    std::thread c([this, &propFrames] { paintProps(props, propFrames); });
    Frames heroFrames;
    std::thread e([this, &heroFrames] { paintHero(cast, heroFrames); });
    auto firstScenery = std::make_unique<rnd::Atlas>(2048, 2048, 2);
    Frames sceneryFrames;
    std::thread d([&firstScenery, &sceneryFrames] { tidewick::paintScenery(*firstScenery, sceneryFrames, 0); });
    a.join();
    b.join();
    c.join();
    d.join();
    e.join();
    Frames tileFrames = frames;
    frames = actorFrames;
    frames.tiles = tileFrames.tiles;
    frames.plank = tileFrames.plank;
    frames.grating = tileFrames.grating;
    frames.ghost = tileFrames.ghost;
    frames.facade = propFrames.facade;
    frames.facadeLit = propFrames.facadeLit;
    frames.boat = propFrames.boat;
    frames.post = propFrames.post;
    frames.postLit = propFrames.postLit;
    frames.beacon = propFrames.beacon;
    frames.beaconLit = propFrames.beaconLit;
    frames.bollard = propFrames.bollard;
    frames.barrel = propFrames.barrel;
    frames.crate = propFrames.crate;
    frames.net = propFrames.net;
    frames.ring = propFrames.ring;
    frames.crane = propFrames.crane;
    frames.hook = propFrames.hook;
    frames.tank = propFrames.tank;
    frames.tankLit = propFrames.tankLit;
    frames.pipe = propFrames.pipe;
    frames.pots = propFrames.pots;
    frames.tower = propFrames.tower;
    frames.towerLit = propFrames.towerLit;
    frames.rail = propFrames.rail;
    frames.vent = propFrames.vent;
    frames.chain = propFrames.chain;
    frames.rock = propFrames.rock;
    frames.idle = heroFrames.idle;
    frames.run = heroFrames.run;
    frames.walk = heroFrames.walk;
    frames.glide = heroFrames.glide;
    frames.swing = heroFrames.swing;
    frames.kindle = heroFrames.kindle;
    frames.arc = heroFrames.arc;
    frames.landing = heroFrames.landing;
    frames.takeoff = heroFrames.takeoff;
    frames.jump = heroFrames.jump;
    frames.fall = heroFrames.fall;
    frames.land = heroFrames.land;
    frames.hurt = heroFrames.hurt;
    frames.mirror = heroFrames.mirror;
    frames.sky = sceneryFrames.sky;
    frames.far = sceneryFrames.far;
    frames.mid = sceneryFrames.mid;
    frames.near = sceneryFrames.near;
    scenery = std::move(firstScenery);
    normals[0] = paint::takeNormals(tiles);
    normals[1] = paint::takeNormals(actors);
    normals[2] = paint::takeNormals(props);
    paint::forgetNormals(*scenery);
    normals[4] = paint::takeNormals(cast);
    normalsMade = !normals[0].empty() && !normals[1].empty() && !normals[2].empty() && !normals[4].empty();
    sceneryLevel = 0;
    ++sceneryVersion;
    load(0, true);
    phase = Phase::Title;
    buildMenu();
}

void World::paintScenery(int index) {
    if (sceneryLevel == index && scenery) return;
    scenery = std::make_unique<rnd::Atlas>(2048, 2048, 2);
    Frames f = frames;
    tidewick::paintScenery(*scenery, f, index);
    paint::forgetNormals(*scenery);
    frames.sky = f.sky;
    frames.far = f.far;
    frames.mid = f.mid;
    frames.near = f.near;
    sceneryLevel = index;
    ++sceneryVersion;
}

void World::load(int index, bool fresh) {
    level = std::clamp(index, 0, levelCount() - 1);
    plan = buildLevel(level);
    paintScenery(level);
    int C = plan.columns, R = plan.rows;
    grid = phys::TileGrid(C, R, 1);
    depth.assign(std::size_t(C * R), 0);
    variant.assign(std::size_t(C * R), 0);
    material.assign(std::size_t(C * R), Cobble);
    hidden.clear();
    reveal.clear();
    lamps.clear();
    vials.clear();
    enemies.clear();
    rings.clear();
    decor.clear();
    vents.clear();
    crates.clear();
    boss = Boss{};
    rope = Rope{};
    powerTaken = true;
    if (fresh) {
        score = 0;
        lives = 3;
        collected = 0;
        deaths = 0;
        stomps = 0;
        nextLife = 100;
        totalTime = 0;
    }
    hasCoat = level > 0;
    hasHook = level > 1;
    hasLantern = level > 2;
    litLamps = 0;
    totalVials = 0;
    levelTime = 0;
    rng = Random(1000u + std::uint32_t(level) * 17u);
    fx = Random(977u + std::uint32_t(level) * 31u);
    spray = rnd::Particles2D(1600, 3);
    embers = rnd::Particles2D(600, 5);
    steam = rnd::Particles2D(500, 9);
    clock = 0;
    stride = 0;
    lastStride = 0;
    ambientTimer = 2;
    bellTimer = 6;
    hornTimer = 18;
    gust = 0;
    wind = 0;
    for (int r = 0; r < R; ++r) {
        for (int c = 0; c < C; ++c) {
            char ch = plan.at(c, r);
            Vec2 cell{float(c), float(r)};
            std::size_t k = std::size_t(r * C + c);
            variant[k] = int((std::uint32_t(c) * 2654435761u ^ std::uint32_t(r) * 40503u) % 6u);
            auto solid = [&](Material m) {
                grid.set(c, r, phys::Cell::Solid);
                material[k] = m;
            };
            switch (ch) {
            case '#': solid(Cobble); break;
            case 'B': solid(Brick); break;
            case 'S': solid(Slate); break;
            case 'M': solid(Metal); break;
            case 'R': solid(Rock); break;
            case '=': solid(Wood); break;
            case 'k':
                solid(Wood);
                crates.push_back(cell);
                break;
            case '-':
                grid.set(c, r, phys::Cell::OneWay);
                material[k] = Wood;
                break;
            case '_':
                grid.set(c, r, phys::Cell::OneWay);
                material[k] = Metal;
                break;
            case 'h':
                hidden.push_back(cell);
                reveal.push_back(0);
                material[k] = Wood;
                break;
            case 'L': lamps.push_back({cell + Vec2{0.5f, 0}, false, 0, rng.range(0, 6.28f)}); break;
            case 'o':
                vials.push_back({cell + Vec2{0.5f, 0.35f}, false, rng.range(0, 6.28f)});
                ++totalVials;
                break;
            case 'c': {
                Enemy e;
                e.kind = Kind::Crab;
                e.body.position = cell + Vec2{0.5f, 0};
                e.body.half = {0.55f, 0.32f};
                e.home = e.body.position;
                e.timer = rng.range(1, 3);
                enemies.push_back(e);
                break;
            }
            case 'w': {
                Enemy e;
                e.kind = Kind::Whelk;
                e.body.position = cell + Vec2{0.5f, 0};
                e.body.half = {0.55f, 0.85f};
                e.home = e.body.position;
                e.health = 2;
                enemies.push_back(e);
                break;
            }
            case 'm': {
                Enemy e;
                e.kind = Kind::Moth;
                e.body.position = cell + Vec2{0.5f, 0.5f};
                e.body.half = {0.45f, 0.3f};
                e.home = e.body.position;
                e.timer = rng.range(0, 6.28f);
                enemies.push_back(e);
                break;
            }
            case 'e': {
                Enemy e;
                e.kind = Kind::Eel;
                e.home = Vec2{float(c) + 0.5f, float(plan.water) - 0.4f};
                e.body.position = e.home;
                e.body.half = {0.5f, 0.2f};
                e.active = false;
                e.timer = rng.range(1.5f, 4);
                enemies.push_back(e);
                break;
            }
            case 'O': rings.push_back({cell + Vec2{0.5f, 0.5f}}); break;
            case '*':
                powerAt = cell + Vec2{0.5f, 0.55f};
                powerTaken = false;
                break;
            case 'G': goal = cell + Vec2{0.5f, 0}; break;
            case 'P': start = cell + Vec2{0.5f, 0}; break;
            case 'v': vents.push_back({cell + Vec2{0.5f, 0}, rng.range(0, 4), false}); break;
            case '1': decor.push_back({Prop::Facade0, cell, 1, true, rng.range(0, 6.28f)}); break;
            case '2': decor.push_back({Prop::Facade1, cell, 1, true, rng.range(0, 6.28f)}); break;
            case '3': decor.push_back({Prop::Facade2, cell, 1, true, rng.range(0, 6.28f)}); break;
            case 'b': decor.push_back({Prop::Boat, Vec2{float(c), float(plan.water) - 1.0f}, 1, true, rng.range(0, 6.28f)}); break;
            case 'r': decor.push_back({Prop::Barrel, cell + Vec2{0.1f, 0}, 1, true, 0}); break;
            case 'n': decor.push_back({Prop::Net, cell, 1, true, 0}); break;
            case 'd': decor.push_back({Prop::Bollard, cell + Vec2{0.2f, 0}, 1, true, 0}); break;
            case 'T': decor.push_back({Prop::Tank, cell, 1, true, rng.range(0, 6.28f)}); break;
            case 'C': decor.push_back({Prop::Crane, cell, 1, true, 0}); break;
            case 'p': decor.push_back({Prop::Pipe, cell, 1, true, 0}); break;
            case 'x': decor.push_back({Prop::Pots, cell + Vec2{0.5f, 0}, 1, true, rng.range(0, 6.28f)}); break;
            case 'i': decor.push_back({Prop::Rail, cell, 1, true, 0}); break;
            case 'H': decor.push_back({Prop::Tower, cell, 1, false, 0}); break;
            case '0': decor.push_back({Prop::Rock0, cell + Vec2{-1.5f, -0.6f}, 1, true, 0}); break;
            case '9': decor.push_back({Prop::Rock1, cell + Vec2{-1.5f, -0.6f}, 1, true, 0}); break;
            case 'Z':
                boss.present = true;
                boss.hull = Vec2{float(c) - 4.0f, -3.0f};
                boss.state = "waiting";
                boss.health = 4;
                boss.claw = Vec2{float(c) - 2.0f, 9};
                break;
            default: break;
            }
        }
    }
    for (int c = 0; c < C; ++c)
        for (int r = 0; r < plan.water && r < R; ++r)
            if (grid.at(c, r) == phys::Cell::Empty) grid.set(c, r, phys::Cell::Hazard);
    for (int c = 0; c < C; ++c) {
        int run = 0;
        for (int r = R - 1; r >= 0; --r) {
            if (grid.at(c, r) == phys::Cell::Solid) {
                depth[std::size_t(r * C + c)] = run;
                ++run;
            } else {
                run = 0;
            }
        }
    }
    dripSources.clear();
    seaWalls.clear();
    drips.clear();
    for (int r = 1; r < R; ++r) {
        for (int c = 0; c < C; ++c) {
            if (grid.at(c, r) != phys::Cell::Solid || solidAt(c, r + 1)) continue;
            bool leftOpen = !solidAt(c - 1, r) && !solidAt(c - 1, r + 1), rightOpen = !solidAt(c + 1, r) && !solidAt(c + 1, r + 1);
            if (leftOpen) dripSources.push_back(Vec2{float(c) - 0.05f, float(r) + 0.95f});
            if (rightOpen) dripSources.push_back(Vec2{float(c) + 1.05f, float(r) + 0.95f});
        }
    }
    for (int c = 1; c + 1 < C; ++c) {
        if (plan.water <= 0 || grid.at(c, plan.water - 1) != phys::Cell::Hazard) continue;
        if (solidAt(c - 1, plan.water - 1)) seaWalls.push_back(float(c) + 0.1f);
        if (solidAt(c + 1, plan.water - 1)) seaWalls.push_back(float(c) + 0.9f);
    }
    heroSeq = -1;
    heroBlend = 0;
    if (level == 0 && powerTaken == false) hasCoat = false;
    if (level == 1 && powerTaken == false) hasHook = false;
    if (level == 2 && powerTaken == false) hasLantern = false;
    respawn = start;
    camera = rnd::Camera2D();
    camera.height = 11;
    camera.low = Vec2{0, -1};
    camera.high = Vec2{float(C), float(R)};
    camera.follow.lookAhead = 2.6f;
    camera.follow.lookUp = 2.9f;
    streaks.clear();
    int count = int(700 * plan.rain) + 120;
    for (int i = 0; i < count; ++i) {
        Streak s;
        s.depth = i % 7 == 0 ? 2 : (i % 3 == 0 ? 0 : 1);
        s.position = Vec2{start.x + rng.range(-14, 14), start.y + rng.range(-6, 10)};
        s.velocity = Vec2{0, -rng.range(17, 24) * (s.depth == 0 ? 0.8f : (s.depth == 2 ? 1.2f : 1.0f))};
        s.length = s.depth == 2 ? 1.0f : (s.depth == 0 ? 0.45f : 0.7f);
        streaks.push_back(s);
    }
    fog.clear();
    for (int i = 0; i < 14; ++i) {
        Fog f;
        f.depth = i % 3 == 0 ? 1 : 0;
        f.position = Vec2{rng.range(0, float(C)), f.depth ? float(plan.water) + rng.range(0.0f, 2.0f) : rng.range(2.0f, float(R) - 4)};
        f.size = rng.range(5, 10);
        f.alpha = (f.depth ? 0.12f : 0.18f) * plan.fogDensity * rng.range(0.6f, 1.2f);
        f.speed = rng.range(0.3f, 1.0f);
        fog.push_back(f);
    }
    bolt = Bolt{};
    flash = 0;
    nextStrike = rng.range(3, 7);
    pending.clear();
    event = "";
    banner = plan.name;
    bannerTime = 3;
    spawn();
}

void World::spawn(bool afterDeath) {
    hero = phys::PlatformerController();
    hero.body.half = kHeroHalf;
    hero.tuning.walkSpeed = 4.8f;
    hero.tuning.runSpeed = 8.4f;
    hero.tuning.groundAcceleration = 38;
    hero.tuning.runAcceleration = 22;
    hero.tuning.groundDeceleration = 40;
    hero.tuning.turnAcceleration = 70;
    hero.tuning.airAcceleration = 26;
    hero.tuning.airDeceleration = 8;
    hero.tuning.gravity = 50;
    hero.tuning.fallGravity = 78;
    hero.tuning.apexGravity = 30;
    hero.tuning.maxFall = 22;
    hero.tuning.jumpSpeed = 15.5f;
    hero.tuning.runJumpBonus = 1.2f;
    hero.tuning.landTime = 0.1f;
    hero.place(respawn);
    rope = Rope{};
    gliding = false;
    invulnerable = afterDeath ? 1.5f : 0.0f;
    wasGrounded = false;
    squashX = squashY = 1;
    camera.snap(hero.body.position, aspect);
    for (Enemy &e : enemies)
        if (e.alive && len(e.body.position - respawn) < 5 && e.kind != Kind::Eel) e.body.position = e.home + Vec2{e.home.x > respawn.x ? 3.0f : -3.0f, 0};
}

void World::begin(int index) {
    load(index, true);
    phase = Phase::Playing;
    items.clear();
}

void World::reset() {
    load(0, true);
    phase = Phase::Title;
    titleClock = 0;
    menu = 0;
    buildMenu();
}

void World::cue(const std::string &name, Vec2 at, float volume, bool spatial, float near, float far) {
    Cue c;
    c.name = name;
    c.x = at.x;
    c.y = at.y;
    c.volume = volume;
    c.spatial = spatial;
    c.near = near;
    c.far = far;
    queue.push_back(c);
    heard.push_back(name);
    while (heard.size() > 200) heard.pop_front();
}

bool World::solidAt(int c, int r) const {
    if (c < 0 || c >= plan.columns || r < 0 || r >= plan.rows) return false;
    return grid.at(c, r) == phys::Cell::Solid;
}

Material World::materialAt(int c, int r) const {
    if (c < 0 || c >= plan.columns || r < 0 || r >= plan.rows) return Cobble;
    return material[std::size_t(r * plan.columns + c)];
}

Material World::groundMaterial() const {
    if (hero.carrier >= 0) return boss.present ? Metal : Wood;
    Vec2 p = hero.body.position;
    for (float dx : {0.0f, -0.25f, 0.25f}) {
        int c = int(std::floor(p.x + dx)), r = int(std::floor(p.y - 0.1f));
        phys::Cell cell = grid.at(c, r);
        if (cell == phys::Cell::Solid || cell == phys::Cell::OneWay) return materialAt(c, r);
    }
    return Cobble;
}

float World::surfaceBelow(float x, float y) const {
    int c = int(std::floor(x));
    for (int r = int(std::floor(y)); r >= 0; --r) {
        phys::Cell cell = grid.at(c, r);
        if (cell == phys::Cell::Solid || cell == phys::Cell::OneWay) return float(r + 1);
        if (cell == phys::Cell::Hazard) return waterY(x);
    }
    return -100;
}

float World::waterY(float x) const {
    if (plan.water <= 0) return -100;
    float t = clock;
    float swell = 0.1f + 0.18f * plan.storm;
    return float(plan.water) - 0.3f + swell * std::sin(x * 0.55f - t * 1.3f) + 0.06f * std::sin(x * 1.9f + t * 2.3f) + 0.03f * std::sin(x * 4.1f - t * 3.7f);
}

void World::footstep(bool heavy) {
    Material m = groundMaterial();
    std::string name = std::string(heavy ? "land." : "step.") + materialStep(m);
    cue(name, hero.body.position, heavy ? 0.9f : 0.55f + 0.25f * std::min(1.0f, std::fabs(hero.body.velocity.x) / 8), true, 10, 60);
    if (m == Cobble && rng.unit() < 0.35f) {
        rnd::Burst b;
        b.count = 4;
        b.position = hero.body.position + Vec2{0, 0.02f};
        b.velocity = Vec2{0, 1.6f};
        b.spread = Vec2{1.2f, 0.8f};
        b.life = 0.3f;
        b.lifeSpread = 0.1f;
        b.size = 0.05f;
        b.endSize = 0.02f;
        b.gravity = 14;
        b.frame = frames.dot;
        b.colour = Rgba{0.7f, 0.75f, 0.8f, 0.6f};
        b.endColour = Rgba{0.7f, 0.75f, 0.8f, 0};
        spray.burst(b);
    }
}

void World::tick(const Controls &c) {
    aspect = c.aspect;
    clock += kStep;
    bannerTime = std::max(0.0f, bannerTime - kStep);
    bool pausePressed = c.pause && !pauseHeld;
    switch (phase) {
    case Phase::Title:
        titleClock += kStep;
        menus(c);
        break;
    case Phase::Playing:
        levelTime += kStep;
        totalTime += kStep;
        play(c);
        if (pausePressed && phase == Phase::Playing) {
            before = phase;
            phase = Phase::Paused;
            menu = 0;
            buildMenu();
            cue("menu", hero.body.position, 0.6f, false);
        }
        break;
    case Phase::Paused:
        if (pausePressed) {
            phase = Phase::Playing;
            items.clear();
        } else {
            menus(c);
        }
        break;
    case Phase::Dying: dying(); break;
    case Phase::Cleared: clearing(); break;
    case Phase::Over: menus(c); break;
    case Phase::Ending:
        ending();
        menus(c);
        break;
    }
    pauseHeld = c.pause;
    jumpHeld = c.jump;
    hookHeld = c.hook;
    confirmHeld = c.confirm;
    upHeld = c.up;
    downHeld = c.down;
    backHeld = c.back;
    sideHeld = std::fabs(c.move) > 0.5f;
    if (phase == Phase::Paused) return;
    if (phase != Phase::Title) {
        enemiesStep();
        bossStep();
    }
    weather();
    lightning();
    particles();
    dripping();
    animate();
    for (Pending &p : pending) p.delay -= kStep;
    for (std::size_t i = 0; i < pending.size();) {
        if (pending[i].delay <= 0) {
            cue(pending[i].name, Vec2{pending[i].x, pending[i].y}, pending[i].volume, true, 60, 6000);
            pending.erase(pending.begin() + long(i));
        } else {
            ++i;
        }
    }
    if (phase == Phase::Title) {
        float x = 8 + std::fmod(titleClock * 1.2f, 140.0f);
        camera.centre = Vec2{x, 8.0f};
        camera.settle(kStep);
    } else if (phase == Phase::Ending) {
        float rise = std::min(endingClock / 6.0f, 1.0f);
        camera.centre = Vec2{10.0f, 8.0f + rise * 6.0f};
        camera.settle(kStep);
    } else {
        camera.track(hero.body.position, hero.body.velocity, hero.grounded || rope.active, kStep, aspect);
    }
}

void World::play(const Controls &c) {
    bool jumpPressed = c.jump && !jumpHeld;
    bool hookPressed = c.hook && !hookHeld;
    invulnerable = std::max(0.0f, invulnerable - kStep);
    kindle = std::max(0.0f, kindle - kStep);
    phys::Contact2 contact;
    if (rope.active) {
        swing(c, hookPressed);
        if (phase != Phase::Playing) return;
        if (jumpPressed && rope.active) releaseRope(true);
    } else {
        if (hookPressed && hasHook) throwRope(false, Vec2{});
        phys::PlatformerInput in;
        in.move = c.move;
        in.jump = c.jump;
        in.run = c.run;
        in.down = c.down;
        int before = hero.jumps;
        float falling = hero.body.velocity.y;
        contact = hero.step(in, kStep, grid, solids);
        if (hero.jumps > before) {
            cue("jump", hero.body.position, 0.5f);
            squashX = 0.88f;
            squashY = 1.12f;
        }
        bool wantGlide = hasCoat && !hero.grounded && c.jump && hero.body.velocity.y < -1.5f;
        if (wantGlide && !gliding) {
            cue("flap", hero.body.position, 0.7f);
            flapTimer = 0.5f;
        }
        gliding = wantGlide;
        if (gliding) {
            hero.body.velocity.y = std::max(hero.body.velocity.y, -2.2f - gust * 0.6f);
            hero.body.velocity.x += wind * kStep * 2.5f;
            hero.body.velocity.x = std::clamp(hero.body.velocity.x, -7.5f, 7.5f);
            flapTimer -= kStep;
            if (flapTimer <= 0) {
                cue("flap", hero.body.position, 0.45f);
                flapTimer = rng.range(0.45f, 0.8f);
            }
        } else if (!hero.grounded) {
            hero.body.velocity.x += wind * kStep * 0.6f;
        }
        if (hero.grounded && !wasGrounded && falling < -4) {
            footstep(-falling > 9);
            float k = std::min(1.0f, -falling / 22);
            squashX = 1 + 0.18f * k;
            squashY = 1 - 0.16f * k;
            lastStride = stride;
        }
        if (hero.grounded && std::fabs(hero.body.velocity.x) > 0.4f) {
            stride += std::fabs(hero.body.velocity.x) * kStep;
            float stepLength = std::fabs(hero.body.velocity.x) > 6 ? 1.05f : 0.72f;
            if (stride - lastStride > stepLength) {
                lastStride = stride;
                footstep(false);
            }
        }
        wasGrounded = hero.grounded;
        if (contact.hazard) {
            hurt(true);
            return;
        }
    }
    squashX += (1 - squashX) * std::min(1.0f, kStep * 10);
    squashY += (1 - squashY) * std::min(1.0f, kStep * 10);
    phys::Box2 box = heroBox();
    for (Vial &v : vials) {
        if (v.taken) continue;
        phys::Box2 near{v.position - Vec2{0.3f, 0.35f}, v.position + Vec2{0.3f, 0.35f}};
        if (!box.overlaps(near)) continue;
        v.taken = true;
        ++collected;
        score += 10;
        cue("vial", v.position, 0.6f);
        rnd::Burst b;
        b.count = 8;
        b.position = v.position;
        b.velocity = Vec2{0, 0.8f};
        b.spread = Vec2{1.5f, 1.5f};
        b.life = 0.5f;
        b.size = 0.12f;
        b.endSize = 0.02f;
        b.frame = frames.spark;
        b.colour = Rgba{1.0f, 0.7f, 0.3f, 0.9f};
        b.endColour = Rgba{1.0f, 0.5f, 0.2f, 0};
        embers.burst(b);
        if (collected >= nextLife) {
            nextLife += 100;
            ++lives;
            banner = "A SPARE WICK - EXTRA LIFE";
            bannerTime = 2;
            cue("extra", v.position, 0.7f, false);
        }
    }
    for (Lamp &l : lamps) {
        if (l.lit) continue;
        if (std::fabs(hero.body.position.x - l.position.x) < 0.9f && hero.body.position.y > l.position.y - 1 && hero.body.position.y < l.position.y + 3) {
            l.lit = true;
            l.flare = 1;
            ++litLamps;
            score += 50;
            respawn = l.position;
            kindle = 0.45f;
            cue("kindle", l.position + Vec2{0, 3.0f}, 0.8f);
            banner = "LAMP LIT";
            bannerTime = 1.2f;
            rnd::Burst b;
            b.count = 14;
            b.position = l.position + Vec2{0, 3.05f};
            b.velocity = Vec2{0, 1};
            b.spread = Vec2{1.5f, 1.5f};
            b.life = 0.7f;
            b.size = 0.1f;
            b.gravity = 3;
            b.frame = frames.spark;
            b.colour = Rgba{1.0f, 0.8f, 0.45f, 1};
            b.endColour = Rgba{1.0f, 0.4f, 0.1f, 0};
            embers.burst(b);
        }
    }
    if (!powerTaken) {
        phys::Box2 near{powerAt - Vec2{0.5f, 0.6f}, powerAt + Vec2{0.5f, 0.6f}};
        if (box.overlaps(near)) {
            powerTaken = true;
            score += 250;
            cue("select", powerAt, 0.8f, false);
            if (plan.power == Power::Coat) {
                hasCoat = true;
                banner = "OILSKIN COAT - HOLD JUMP IN THE AIR TO GLIDE";
            } else if (plan.power == Power::Hook) {
                hasHook = true;
                banner = "GRAPNEL LINE - PRESS X OR CLICK NEAR AN IRON RING";
            } else if (plan.power == Power::Lantern) {
                hasLantern = true;
                banner = "STORM LANTERN - ITS LIGHT SHOWS HIDDEN BOARDS";
            }
            bannerTime = 4;
        }
    }
    for (std::size_t i = 0; i < hidden.size(); ++i) {
        Vec2 centre = hidden[i] + Vec2{0.5f, 0.8f};
        float d = len(centre - (hero.body.position + Vec2{0, 1}));
        float target = hasLantern && d < 5.5f ? 1.0f : 0.0f;
        reveal[i] += (target - reveal[i]) * std::min(1.0f, kStep * 5);
        grid.set(int(hidden[i].x), int(hidden[i].y), reveal[i] > 0.45f ? phys::Cell::OneWay : phys::Cell::Empty);
    }
    for (Vent &v : vents) {
        if (!v.blowing) continue;
        phys::Box2 jet{v.position + Vec2{-0.4f, 0}, v.position + Vec2{0.4f, 3.2f}};
        if (box.overlaps(jet) && invulnerable <= 0) {
            hurt(false);
            return;
        }
    }
    bool goalOpen = !plan.boss || boss.defeated;
    if (goalOpen && std::fabs(hero.body.position.x - goal.x) < 0.9f && std::fabs(hero.body.position.y - goal.y) < 2.5f) {
        if (plan.boss) {
            phase = Phase::Ending;
            endingClock = 0;
            score += 5000 + lives * 500;
            cue("beacon", goal + Vec2{0, 14}, 1, false);
            event = "ending";
            menu = 0;
            buildMenu();
        } else {
            phase = Phase::Cleared;
            timer = 0;
            score += 500 + litLamps * 25;
            event = "cleared";
            cue("beacon", goal + Vec2{0, 4}, 0.9f);
            banner = "THE " + plan.name.substr(4) + " IS LIT";
            bannerTime = 3;
        }
        if (rope.active) releaseRope(false);
        return;
    }
    if (hero.body.position.y < -2) {
        invulnerable = 0;
        hurt(plan.water > 0);
    }
}

void World::throwRope(bool aimed, Vec2 aim) {
    Vec2 g = grip();
    int best = -1;
    float bestScore = 1e9f;
    float facing = hero.facingRight ? 1.0f : -1.0f;
    for (std::size_t i = 0; i < rings.size(); ++i) {
        Vec2 r = rings[i].position;
        float d = len(r - g);
        if (d > 8.5f || r.y < g.y - 0.5f) continue;
        float score = d;
        if (aimed) {
            float off = len(r - aim);
            if (off > 3.5f) continue;
            score = off;
        } else if ((r.x - g.x) * facing < -1.0f) {
            score += 6;
        }
        if (score < bestScore) {
            bestScore = score;
            best = int(i);
        }
    }
    cue("throw", g, 0.6f);
    if (best < 0) {
        event = "missed";
        return;
    }
    rope.active = true;
    rope.flying = true;
    rope.throwTime = 0;
    rope.ring = best;
    rope.anchor = rings[std::size_t(best)].position;
    rope.grip = g;
    rope.velocity = hero.body.velocity;
    rope.length = std::clamp(len(rope.anchor - g), 1.8f, 8.5f);
    gliding = false;
    event = "hooked";
}

void World::releaseRope(bool boost) {
    if (!rope.active) return;
    rope.active = false;
    Vec2 v = rope.velocity;
    if (boost) v.y = std::max(v.y, 0.0f) + 6.0f;
    v.x = std::clamp(v.x, -11.0f, 11.0f);
    hero.body.velocity.x = v.x;
    hero.launch(std::min(v.y, 16.0f), false);
    if (boost) cue("jump", hero.body.position, 0.5f);
    event = "released";
    wasGrounded = false;
}

void World::swing(const Controls &c, bool hookPressed) {
    if (rope.flying) {
        rope.throwTime += kStep;
        if (rope.throwTime > 0.12f) {
            rope.flying = false;
            cue("catch", rope.anchor, 0.8f);
            if (hero.grounded) rope.length = std::clamp(len(grip() - rope.anchor) - 0.7f, 1.8f, 8.5f);
        } else if (hero.grounded) {
            rope.grip = grip();
            if (hookPressed) rope.active = false;
            return;
        }
    }
    Vec2 g = grip();
    Vec2 v = rope.velocity;
    v.y -= 34 * kStep;
    Vec2 r = g - rope.anchor;
    float d = std::max(len(r), 1e-4f);
    Vec2 n = r * (1.0f / d);
    Vec2 tangent{-n.y, n.x};
    if (tangent.x < 0) tangent = tangent * -1.0f;
    v = v + tangent * (c.move * 11.0f * kStep);
    v.x += wind * kStep * 0.8f;
    if (c.up) rope.length = std::max(1.8f, rope.length - 3.0f * kStep);
    if (c.down) rope.length = std::min(8.5f, rope.length + 3.0f * kStep);
    v = v * (1 - 0.12f * kStep);
    Vec2 next = g + v * kStep;
    Vec2 rn = next - rope.anchor;
    float dn = len(rn);
    if (dn > rope.length) {
        Vec2 nn = rn * (1.0f / dn);
        next = rope.anchor + nn * rope.length;
        float out = numen::dot(v, nn);
        if (out > 0) v = v - nn * out;
    }
    Vec2 delta = next - g;
    phys::Contact2 contact = phys::move(hero.body, delta, grid, solids);
    if (contact.left || contact.right) v.x *= -0.2f;
    if (contact.ceiling && v.y > 0) v.y = 0;
    rope.velocity = v;
    hero.body.velocity = v;
    rope.grip = grip();
    if (std::fabs(v.x) > 0.3f) hero.facingRight = v.x > 0;
    if (std::fabs(v.x) > 6 && rng.unit() < kStep * 1.2f) cue("creak", rope.anchor, 0.35f);
    if (contact.hazard) {
        hurt(true);
        return;
    }
    if (contact.ground && v.y <= 0) {
        rope.active = false;
        hero.body.velocity = Vec2{v.x * 0.5f, 0};
        footstep(true);
        event = "landed";
        return;
    }
    if (hookPressed) releaseRope(false);
}

void World::hurt(bool water) {
    if (phase != Phase::Playing) return;
    if (!water && invulnerable > 0) return;
    phase = Phase::Dying;
    timer = 0;
    --lives;
    ++deaths;
    event = water ? "drowned" : "hurt";
    rope.active = false;
    gliding = false;
    cue("hurt", hero.body.position, 0.9f);
    camera.shake(0.5f);
    if (water) {
        cue("splash", hero.body.position, 1);
        rnd::Burst b;
        b.count = 40;
        b.position = Vec2{hero.body.position.x, waterY(hero.body.position.x)};
        b.velocity = Vec2{0, 4};
        b.spread = Vec2{2.5f, 2.5f};
        b.life = 0.8f;
        b.size = 0.09f;
        b.endSize = 0.03f;
        b.gravity = 16;
        b.frame = frames.drop;
        b.colour = Rgba{0.75f, 0.82f, 0.9f, 0.8f};
        b.endColour = Rgba{0.75f, 0.82f, 0.9f, 0};
        spray.burst(b);
        hero.body.velocity = Vec2{0, -1.5f};
    } else {
        hero.body.velocity = Vec2{hero.facingRight ? -4.0f : 4.0f, 9};
    }
}

void World::dying() {
    timer += kStep;
    if (event == "drowned") {
        hero.body.position.y -= 1.2f * kStep;
        hero.body.velocity = Vec2{};
    } else {
        hero.body.velocity.y -= 40 * kStep;
        hero.body.position = hero.body.position + hero.body.velocity * kStep;
    }
    if (timer > 1.6f) {
        if (lives > 0) {
            phase = Phase::Playing;
            spawn(true);
        } else {
            phase = Phase::Over;
            menu = 0;
            buildMenu();
            banner = "THE STORM HAS WON THIS NIGHT";
            bannerTime = 1e9f;
        }
    }
}

void World::clearing() {
    timer += kStep;
    hero.body.velocity = Vec2{};
    kindle = 0.5f;
    if (timer > 0.5f && timer - kStep <= 0.5f) {
        rnd::Burst b;
        b.count = 40;
        b.position = goal + Vec2{0, 4.0f};
        b.velocity = Vec2{0, 2};
        b.spread = Vec2{2, 2};
        b.life = 1.2f;
        b.size = 0.14f;
        b.gravity = -1;
        b.frame = frames.spark;
        b.colour = Rgba{1.0f, 0.75f, 0.35f, 1};
        b.endColour = Rgba{1.0f, 0.3f, 0.05f, 0};
        embers.burst(b);
    }
    if (timer > 3.6f) {
        int next = level + 1;
        if (next >= levelCount()) {
            phase = Phase::Ending;
            endingClock = 0;
            buildMenu();
            return;
        }
        load(next, false);
        phase = Phase::Playing;
    }
}

void World::ending() {
    endingClock += kStep;
    if (endingClock > 2.0f && items.empty()) buildMenu();
}

void World::buildMenu() {
    items.clear();
    float w = hudWidth();
    std::vector<std::string> texts;
    float top = 4.0f;
    switch (phase) {
    case Phase::Title:
        texts = {"BEGIN THE ROUND", "NIGHT " + std::to_string(chosen + 1) + " - " + buildLevel(chosen).name, "LEAVE"};
        top = 3.4f;
        break;
    case Phase::Paused: texts = {"RESUME", "RESTART THIS NIGHT", "TO THE TITLE"}; break;
    case Phase::Over: texts = {"TRY AGAIN", "TO THE TITLE"}; break;
    case Phase::Ending: texts = {"TO THE TITLE"}; top = 1.3f; break;
    default: return;
    }
    for (std::size_t i = 0; i < texts.size(); ++i) {
        float height = 0.42f, width = float(texts[i].size()) * height * 0.62f + 0.6f;
        float y = top - float(i) * 0.8f;
        items.push_back({texts[i], Vec2{w / 2 - width / 2, y - 0.12f}, Vec2{w / 2 + width / 2, y + height + 0.12f}});
    }
    menu = std::clamp(menu, 0, int(items.size()) - 1);
}

void World::choose(int index) {
    if (index < 0 || index >= int(items.size())) return;
    menu = index;
    cue("select", camera.centre, 0.6f, false);
    switch (phase) {
    case Phase::Title:
        if (index == 0) begin(chosen);
        else if (index == 1) {
            chosen = (chosen + 1) % levelCount();
            buildMenu();
        } else {
            quit = true;
        }
        break;
    case Phase::Paused:
        if (index == 0) {
            phase = Phase::Playing;
            items.clear();
        } else if (index == 1) {
            int keepScore = score, keepLives = lives;
            load(level, false);
            score = keepScore;
            lives = keepLives;
            phase = Phase::Playing;
            items.clear();
        } else {
            reset();
        }
        break;
    case Phase::Over:
        if (index == 0) begin(level);
        else reset();
        break;
    case Phase::Ending: reset(); break;
    default: break;
    }
}

void World::menus(const Controls &c) {
    if (items.empty()) return;
    bool up = c.up && !upHeld, down = c.down && !downHeld;
    bool confirm = (c.confirm && !confirmHeld) || (c.jump && !jumpHeld);
    bool side = std::fabs(c.move) > 0.5f && !sideHeld;
    if (up) {
        menu = (menu + int(items.size()) - 1) % int(items.size());
        cue("menu", camera.centre, 0.5f, false);
    }
    if (down) {
        menu = (menu + 1) % int(items.size());
        cue("menu", camera.centre, 0.5f, false);
    }
    if (side && phase == Phase::Title && menu == 1) {
        chosen = (chosen + (c.move > 0 ? 1 : levelCount() - 1)) % levelCount();
        buildMenu();
        cue("menu", camera.centre, 0.5f, false);
    }
    if (confirm) choose(menu);
}

void World::click(Vec2 hud) {
    for (std::size_t i = 0; i < items.size(); ++i) {
        const MenuItem &m = items[i];
        if (hud.x >= m.low.x && hud.x <= m.high.x && hud.y >= m.low.y && hud.y <= m.high.y) {
            choose(int(i));
            return;
        }
    }
}

void World::enemiesStep() {
    phys::MoveOptions options;
    const bool live = phase == Phase::Playing;
    phys::Box2 hb = heroBox();
    Vec2 heroCentre = hero.body.position + Vec2{0, 0.8f};
    for (Enemy &e : enemies) {
        if (!e.alive) {
            e.gone += kStep;
            e.body.velocity.y -= 30 * kStep;
            e.body.position = e.body.position + e.body.velocity * kStep;
            e.angle += kStep * 4 * (e.dir > 0 ? 1.0f : -1.0f);
            continue;
        }
        if (std::fabs(e.body.position.x - camera.centre.x) > 26 && e.kind != Kind::Eel) continue;
        e.hurt = std::max(0.0f, e.hurt - kStep);
        bool stompable = true;
        switch (e.kind) {
        case Kind::Crab: {
            e.timer -= kStep;
            float dx = hero.body.position.x - e.body.position.x;
            bool alert = std::fabs(dx) < 4.5f && std::fabs(hero.body.position.y - e.body.position.y) < 1.5f;
            if (e.squash > 0) {
                e.body.velocity.x = 0;
                e.squash -= kStep;
            } else if (e.timer <= 0) {
                e.squash = 0.8f;
                e.timer = rng.range(2.5f, 4.5f);
                if (std::fabs(e.body.position.x - camera.centre.x) < 14) cue("crab.click", e.body.position, 0.5f);
            } else {
                float speed = alert ? 2.6f : 1.4f;
                if (alert) e.dir = dx > 0 ? 1.0f : -1.0f;
                e.body.velocity.x = e.dir * speed;
            }
            e.anim += std::fabs(e.body.velocity.x) * kStep * 2.2f;
            break;
        }
        case Kind::Whelk: {
            if (e.hurt > 0) {
                e.body.velocity.x = 0;
            } else {
                e.body.velocity.x = e.dir * 0.9f;
                float before = std::floor(e.anim * 2);
                e.anim += kStep * 0.55f;
                if (std::floor(e.anim * 2) != before && std::fabs(e.body.position.x - camera.centre.x) < 16) {
                    cue("clank", e.body.position, 0.55f);
                    if (std::fabs(e.body.position.x - hero.body.position.x) < 8) camera.shake(0.12f);
                    rnd::Burst b;
                    b.count = 3;
                    b.position = e.body.position + Vec2{-e.dir * 0.4f, 1.95f};
                    b.velocity = Vec2{0, 1.2f};
                    b.spread = Vec2{0.4f, 0.3f};
                    b.life = 1.4f;
                    b.size = 0.35f;
                    b.endSize = 1.2f;
                    b.gravity = -0.6f;
                    b.frame = frames.steam;
                    b.colour = Rgba{0.75f, 0.78f, 0.82f, 0.35f};
                    b.endColour = Rgba{0.75f, 0.78f, 0.82f, 0};
                    steam.burst(b);
                }
            }
            break;
        }
        case Kind::Moth: {
            e.timer += kStep;
            Vec2 lure = e.home + Vec2{std::sin(e.timer * 0.9f) * 1.6f, std::sin(e.timer * 1.7f) * 0.7f};
            float d = len(heroCentre - e.body.position);
            float pull = hasLantern ? 8.0f : 5.0f;
            if (d < pull && live) lure = heroCentre + Vec2{std::sin(e.timer * 5) * 0.8f, 0.6f + std::sin(e.timer * 3.1f) * 0.5f};
            Vec2 want = lure - e.body.position;
            float wl = len(want);
            Vec2 accel = wl > 0.01f ? want * (std::min(wl, 3.0f) * 2.2f / wl) : Vec2{};
            e.body.velocity = e.body.velocity + accel * kStep;
            e.body.velocity = e.body.velocity * (1 - 1.2f * kStep);
            float speed = len(e.body.velocity);
            if (speed > 3.2f) e.body.velocity = e.body.velocity * (3.2f / speed);
            e.body.position = e.body.position + e.body.velocity * kStep + Vec2{0, std::sin(e.timer * 18) * 0.004f};
            e.anim += kStep * 11;
            e.dir = e.body.velocity.x >= 0 ? 1.0f : -1.0f;
            if (std::fmod(e.timer, 2.3f) < kStep && std::fabs(e.body.position.x - camera.centre.x) < 12) cue("flutter", e.body.position, 0.4f);
            break;
        }
        case Kind::Eel: {
            stompable = true;
            if (!e.active) {
                e.timer -= kStep;
                if (e.timer <= 0 && std::fabs(e.home.x - hero.body.position.x) < 14) {
                    e.active = true;
                    e.body.position = Vec2{e.home.x, waterY(e.home.x) - 0.3f};
                    float toward = hero.body.position.x > e.home.x ? 1.0f : -1.0f;
                    e.dir = rng.unit() < 0.7f ? toward : -toward;
                    e.body.velocity = Vec2{e.dir * rng.range(1.0f, 2.6f), rng.range(12.5f, 16.0f)};
                    cue("leap", e.body.position, 0.7f);
                } else if (e.timer <= 0) {
                    e.timer = 1;
                }
            } else {
                e.body.velocity.y -= 26 * kStep;
                e.body.position = e.body.position + e.body.velocity * kStep;
                e.angle = std::atan2(e.body.velocity.y, e.body.velocity.x);
                e.anim += kStep * 8;
                if (e.body.velocity.y < 0 && e.body.position.y < waterY(e.body.position.x) - 0.3f) {
                    e.active = false;
                    e.timer = rng.range(2.0f, 4.5f);
                    cue("puddle", e.body.position, 0.8f);
                    rnd::Burst b;
                    b.count = 14;
                    b.position = Vec2{e.body.position.x, waterY(e.body.position.x)};
                    b.velocity = Vec2{0, 3};
                    b.spread = Vec2{1.5f, 1.5f};
                    b.life = 0.6f;
                    b.size = 0.07f;
                    b.gravity = 16;
                    b.frame = frames.drop;
                    b.colour = Rgba{0.75f, 0.82f, 0.9f, 0.7f};
                    b.endColour = Rgba{0.75f, 0.82f, 0.9f, 0};
                    spray.burst(b);
                }
            }
            break;
        }
        }
        if (e.kind == Kind::Crab || e.kind == Kind::Whelk) {
            e.body.velocity.y = std::max(e.body.velocity.y - 40 * kStep, -20.0f);
            phys::Contact2 contact = phys::move(e.body, e.body.velocity * kStep, grid, solids, options);
            e.grounded = contact.ground;
            if (contact.ground && e.body.velocity.y < 0) e.body.velocity.y = 0;
            if (contact.left || contact.right) e.dir = -e.dir;
            if (e.grounded) {
                Vec2 ahead{e.body.position.x + e.dir * (e.body.half.x + 0.15f), e.body.position.y - 0.3f};
                phys::Cell below = grid.atPoint(ahead);
                if (below == phys::Cell::Empty || below == phys::Cell::Hazard) e.dir = -e.dir;
            }
            if (contact.hazard || e.body.position.y < -3) e.alive = false;
        }
        if (!live || (e.kind == Kind::Eel && !e.active)) continue;
        phys::Box2 eb{e.body.position - Vec2{e.body.half.x * 0.85f, e.kind == Kind::Moth || e.kind == Kind::Eel ? e.body.half.y : 0.0f},
                      e.body.position + Vec2{e.body.half.x * 0.85f, e.body.half.y * (e.kind == Kind::Moth || e.kind == Kind::Eel ? 1.0f : 2.0f)}};
        if (!hb.overlaps(eb)) continue;
        bool fromAbove = hero.body.velocity.y < 0.5f && hero.body.position.y > eb.high.y - 0.35f;
        if (stompable && fromAbove && !rope.active) {
            hero.launch(jumpHeld ? 15.5f : 11.0f, true);
            squashX = 0.85f;
            squashY = 1.15f;
            camera.shake(0.2f);
            if (e.kind == Kind::Whelk && e.health > 1) {
                --e.health;
                e.hurt = 1.6f;
                cue("hiss", e.body.position, 0.8f);
                cue("clank", e.body.position, 0.9f);
                score += 50;
            } else {
                e.alive = false;
                e.body.velocity = Vec2{hero.body.velocity.x * 0.3f, 5};
                ++stomps;
                int worth = e.kind == Kind::Whelk ? 200 : (e.kind == Kind::Moth ? 150 : (e.kind == Kind::Eel ? 150 : 100));
                score += worth;
                cue(e.kind == Kind::Moth ? "flutter" : (e.kind == Kind::Whelk ? "blast" : "crack"), e.body.position, 0.9f);
                cue("stomp", e.body.position, 0.8f);
                rnd::Burst b;
                b.count = 12;
                b.position = e.body.position + Vec2{0, 0.4f};
                b.velocity = Vec2{0, 2};
                b.spread = Vec2{2.5f, 2};
                b.life = 0.7f;
                b.size = 0.1f;
                b.gravity = 12;
                b.frame = frames.chip;
                b.colour = Rgba{0.5f, 0.42f, 0.32f, 1};
                b.endColour = Rgba{0.5f, 0.42f, 0.32f, 0};
                spray.burst(b);
            }
        } else if (invulnerable <= 0) {
            hurt(false);
        }
    }
}

void World::bossStep() {
    if (!boss.present) return;
    Boss &b = boss;
    b.timer += kStep;
    b.hurt = std::max(0.0f, b.hurt - kStep);
    float ground = 5.0f;
    Vec2 shoulder = b.hull + Vec2{6.0f, 4.6f};
    Vec2 rest{b.hull.x + 2.0f, 11.0f + std::sin(clock * 0.8f) * 0.4f};
    Vec2 desired = rest;
    float rate = 3;
    bool live = phase == Phase::Playing;
    if (b.state == "waiting") {
        if (live && hero.body.position.x > 12) {
            b.state = "rising";
            b.timer = 0;
            cue("roar", shoulder, 1.0f, true, 30, 300);
            camera.shake(0.6f);
        }
    } else if (b.state == "rising") {
        b.rise = std::min(1.0f, b.timer / 3.0f);
        if (b.timer > 3.2f) {
            b.state = "idle";
            b.timer = 0;
        }
    } else if (b.state == "idle") {
        float want = std::clamp(hero.body.position.x - 7.0f, 6.0f, 30.0f);
        b.hull.x += std::clamp(want - b.hull.x, -1.6f * kStep, 1.6f * kStep);
        if (std::fmod(b.timer, 0.9f) < kStep && std::fabs(want - b.hull.x) > 0.3f) cue("clank", shoulder + Vec2{0, -2}, 0.5f, true, 20, 200);
        float wait = b.health <= 2 ? 1.3f : 2.0f;
        if (b.health <= 2 && b.timer > 0.2f && b.throws == 0 && live) {
            b.throws = 1;
            Enemy e;
            e.kind = Kind::Crab;
            e.body.position = Vec2{rng.range(12, 26), 13};
            e.body.half = {0.55f, 0.32f};
            e.home = e.body.position;
            e.body.velocity = Vec2{-2, 2};
            e.timer = 2;
            enemies.push_back(e);
            cue("crab.click", e.body.position, 0.8f);
        }
        if (b.timer > wait && live) {
            b.state = "windup";
            b.timer = 0;
            b.targetX = std::clamp(hero.body.position.x, std::max(4.0f, shoulder.x - 9.5f), std::min(42.0f, shoulder.x + 3.0f));
            b.throws = 0;
            cue("creak", b.claw, 0.9f, true, 20, 200);
        }
    } else if (b.state == "windup") {
        desired = Vec2{b.targetX, 13.5f};
        rate = 4;
        if (b.timer > 1.0f) {
            b.state = "slam";
            b.timer = 0;
        }
    } else if (b.state == "slam") {
        desired = Vec2{b.targetX, ground + 2.0f};
        rate = 30;
        if (b.timer > 0.22f) {
            b.state = "stuck";
            b.timer = 0;
            b.stuck = true;
            b.claw = desired;
            cue("slam", Vec2{b.targetX, ground}, 1.0f, true, 20, 200);
            camera.shake(0.9f);
            rnd::Burst d;
            d.count = 30;
            d.position = Vec2{b.targetX, ground};
            d.velocity = Vec2{0, 4};
            d.spread = Vec2{4, 2};
            d.life = 1.0f;
            d.size = 0.12f;
            d.gravity = 18;
            d.frame = frames.chip;
            d.colour = Rgba{0.45f, 0.42f, 0.38f, 1};
            d.endColour = Rgba{0.45f, 0.42f, 0.38f, 0};
            spray.burst(d);
            if (live && std::fabs(hero.body.position.x - b.targetX) < 1.7f && hero.body.position.y < ground + 2.6f) hurt(false);
        }
    } else if (b.state == "stuck") {
        desired = b.claw;
        rate = 50;
        bool venting = b.health <= 2 && b.timer > 1.3f && b.timer < 2.1f;
        if (venting && b.steam <= 0) cue("blast", b.claw, 0.9f, true, 20, 200);
        b.steam = venting ? 1.0f : 0.0f;
        if (b.timer > 2.6f) {
            b.steam = 0;
            b.state = "lift";
            b.timer = 0;
            b.stuck = false;
        }
        if (live) {
            phys::Box2 valve{b.claw + Vec2{-0.55f, -0.1f}, b.claw + Vec2{0.55f, 0.6f}};
            phys::Box2 hb = heroBox();
            if (hb.overlaps(valve) && hero.body.velocity.y <= 0.5f && hero.body.position.y > b.claw.y - 0.25f) {
                --b.health;
                b.hurt = 1;
                score += 1000;
                hero.launch(14, false);
                cue("ring", b.claw, 1.0f, true, 20, 200);
                cue("blast", b.claw, 0.9f, true, 20, 200);
                camera.shake(0.5f);
                b.stuck = false;
                b.steam = 0;
                b.state = "recoil";
                b.timer = 0;
                rnd::Burst s;
                s.count = 12;
                s.position = b.claw + Vec2{0, 0.4f};
                s.velocity = Vec2{0, 3};
                s.spread = Vec2{1.5f, 1};
                s.life = 1.6f;
                s.size = 0.5f;
                s.endSize = 1.8f;
                s.gravity = -1;
                s.frame = frames.steam;
                s.colour = Rgba{0.85f, 0.85f, 0.88f, 0.45f};
                s.endColour = Rgba{0.85f, 0.85f, 0.88f, 0};
                steam.burst(s);
            }
        }
    } else if (b.state == "recoil") {
        desired = rest + Vec2{2, 1};
        rate = 5;
        if (b.timer > 0.1f && b.timer - kStep <= 0.1f) cue("roar", shoulder, 1.0f, true, 30, 300);
        if (b.timer > 1.3f) {
            b.state = b.health <= 0 ? "sinking" : "idle";
            b.timer = 0;
            if (b.health <= 0) cue("sink", shoulder, 1.0f, true, 30, 300);
        }
    } else if (b.state == "lift") {
        rate = 3;
        if (b.timer > 0.9f) {
            b.state = "idle";
            b.timer = 0;
        }
    } else if (b.state == "sinking") {
        b.rise = std::max(0.0f, 1 - b.timer / 4.5f);
        desired = rest + Vec2{3, -4 * b.timer};
        rate = 2;
        if (std::fmod(b.timer, 0.6f) < kStep) {
            cue(rng.unit() < 0.5f ? "blast" : "clank", shoulder + Vec2{rng.range(-4, 2), rng.range(-2, 1)}, 0.8f, true, 30, 300);
            rnd::Burst s;
            s.count = 10;
            s.position = b.hull + Vec2{rng.range(1, 8), 5.5f};
            s.velocity = Vec2{0, 2};
            s.spread = Vec2{2, 1};
            s.life = 2;
            s.size = 0.8f;
            s.endSize = 3;
            s.gravity = -0.8f;
            s.frame = frames.steam;
            s.colour = Rgba{0.8f, 0.8f, 0.82f, 0.4f};
            s.endColour = Rgba{0.8f, 0.8f, 0.82f, 0};
            steam.burst(s);
        }
        if (b.timer > 4.6f) {
            b.present = false;
            b.defeated = true;
            b.state = "defeated";
            banner = "THE DREDGEMAW SINKS - LIGHT THE LAMP";
            bannerTime = 4;
            event = "boss defeated";
            score += 2000;
        }
    }
    if (b.state != "stuck") {
        float k = 1 - std::exp(-rate * kStep);
        b.claw = b.claw + (desired - b.claw) * k;
    }
    Vec2 to = b.claw - shoulder;
    float d = std::clamp(len(to), 1.0f, 10.3f);
    float base = std::atan2(to.y, to.x);
    float cosElbow = std::clamp((5.5f * 5.5f + d * d - 5.0f * 5.0f) / (2 * 5.5f * d), -1.0f, 1.0f);
    b.armAngle = base + std::acos(cosElbow);
    Vec2 elbow = shoulder + Vec2{std::cos(b.armAngle), std::sin(b.armAngle)} * 5.5f;
    b.foreAngle = std::atan2(b.claw.y - elbow.y, b.claw.x - elbow.x);
    b.hull.y = -3.0f + 6.0f * b.rise + std::sin(clock * 0.9f) * 0.2f;
    solids.clear();
    if (b.stuck) solids.push_back(phys::Solid2{phys::Box2{b.claw + Vec2{-1.3f, -2.0f}, b.claw + Vec2{1.3f, 0.0f}}, Vec2{}, false, true});
}

void World::weather() {
    float g = 0.5f + 0.5f * std::sin(clock * 0.37f) * std::sin(clock * 0.11f + 1.3f);
    gust = std::clamp(g * g * 1.4f, 0.0f, 1.0f);
    float calm = phase == Phase::Ending ? std::max(0.0f, 1 - endingClock / 8) : 1.0f;
    wind = -plan.wind * (0.5f + 0.9f * gust) * calm;
    Vec2 low = camera.viewLow(aspect), high = camera.viewHigh(aspect);
    float span = high.x - low.x;
    std::size_t live = std::size_t(float(streaks.size()) * (phase == Phase::Ending ? calm : 1.0f));
    for (std::size_t i = 0; i < streaks.size(); ++i) {
        Streak &s = streaks[i];
        s.velocity.x = wind * 7 * (s.depth == 0 ? 0.7f : 1.0f);
        Vec2 before = s.position;
        s.position = s.position + s.velocity * kStep;
        bool respawnIt = s.position.y < low.y - 1 || s.position.x < low.x - 3 || s.position.x > high.x + 3;
        if (s.depth == 1 && !respawnIt) {
            phys::Cell cell = grid.atPoint(s.position);
            if (cell != phys::Cell::Empty && grid.atPoint(before) == phys::Cell::Empty) {
                float y = cell == phys::Cell::Hazard ? waterY(s.position.x) : std::floor(s.position.y) + 1;
                if (cell == phys::Cell::Hazard && s.position.y > y) continue;
                if (i < live && rng.unit() < 0.5f) {
                    rnd::Particle p;
                    p.position = Vec2{s.position.x, y + 0.02f};
                    p.velocity = Vec2{rng.range(-0.8f, 0.8f), rng.range(0.8f, 1.8f)};
                    p.life = rng.range(0.15f, 0.3f);
                    p.size = rng.range(0.03f, 0.05f);
                    p.endSize = 0.01f;
                    p.gravity = 12;
                    p.frame = frames.dot;
                    p.colour = Rgba{0.8f, 0.85f, 0.9f, 0.55f};
                    p.endColour = Rgba{0.8f, 0.85f, 0.9f, 0};
                    spray.emit(p);
                }
                respawnIt = true;
            }
        }
        if (respawnIt) {
            s.position = Vec2{low.x - 2 + rng.unit() * (span + 6), high.y + rng.range(0.0f, 3.0f)};
            s.velocity.y = -rng.range(17, 24) * (s.depth == 0 ? 0.8f : (s.depth == 2 ? 1.2f : 1.0f));
        }
    }
    for (Fog &f : fog) {
        f.position.x += (wind * 0.8f + f.speed * 0.2f) * kStep;
        if (f.position.x < low.x - f.size * 1.5f) f.position.x = high.x + f.size * 1.2f;
        if (f.position.x > high.x + f.size * 1.5f) f.position.x = low.x - f.size * 1.2f;
    }
    for (Vent &v : vents) {
        v.phase += kStep;
        bool was = v.blowing;
        float t = std::fmod(v.phase, 4.0f);
        v.blowing = t > 2.7f;
        if (t > 2.2f && t - kStep <= 2.2f && std::fabs(v.position.x - camera.centre.x) < 14) cue("hiss", v.position, 0.7f);
        if (v.blowing && !was) cue("blast", v.position, 0.6f);
        if (v.blowing || t > 2.2f) {
            rnd::Particle p;
            p.position = v.position + Vec2{rng.range(-0.2f, 0.2f), 0.1f};
            p.velocity = Vec2{wind * 0.3f, v.blowing ? rng.range(5, 7) : rng.range(0.8f, 1.5f)};
            p.life = v.blowing ? 0.7f : 0.8f;
            p.size = 0.3f;
            p.endSize = v.blowing ? 1.4f : 0.7f;
            p.frame = frames.steam;
            p.colour = Rgba{0.8f, 0.82f, 0.85f, v.blowing ? 0.45f : 0.18f};
            p.endColour = Rgba{0.8f, 0.82f, 0.85f, 0};
            if (rng.unit() < 0.6f) steam.emit(p);
        }
    }
    if (boss.steam > 0) {
        float side = rng.unit() < 0.5f ? -1.0f : 1.0f;
        rnd::Particle p;
        p.position = boss.claw + Vec2{side * 1.2f, -1.6f};
        p.velocity = Vec2{side * rng.range(5, 8), rng.range(0.2f, 1.2f)};
        p.life = 0.6f;
        p.size = 0.5f;
        p.endSize = 1.8f;
        p.frame = frames.steam;
        p.colour = Rgba{0.85f, 0.85f, 0.88f, 0.5f};
        p.endColour = Rgba{0.85f, 0.85f, 0.88f, 0};
        steam.emit(p);
        float dx = std::fabs(hero.body.position.x - boss.claw.x);
        if (phase == Phase::Playing && dx > 1.2f && dx < 4.2f && hero.body.position.y < boss.claw.y - 0.6f && invulnerable <= 0) hurt(false);
    }
    for (Lamp &l : lamps) l.flare = std::max(0.0f, l.flare - kStep * 1.5f);
    ambientTimer -= kStep;
    if (ambientTimer <= 0) {
        ambientTimer = rng.range(3, 8);
        Vec2 c = camera.centre;
        if (plan.water > 0 && (level == 0 || level == 3) && rng.unit() < 0.6f) cue("gull", c + Vec2{rng.range(-20, 20), rng.range(6, 14)}, 0.4f, true, 10, 120);
        if (plan.machines) cue(rng.unit() < 0.5f ? "chain" : "drip", c + Vec2{rng.range(-10, 10), rng.range(-2, 6)}, 0.45f, true, 8, 60);
        if (plan.gutters || level == 1) cue("drip", c + Vec2{rng.range(-8, 8), rng.range(-3, 3)}, 0.3f, true, 8, 40);
        if (level == 0 && rng.unit() < 0.4f) cue("creak", c + Vec2{rng.range(-12, 12), float(plan.water)}, 0.35f, true, 8, 60);
    }
    bellTimer -= kStep;
    if (bellTimer <= 0) {
        bellTimer = rng.range(7, 13);
        if (plan.water > 0) cue("bell", camera.centre + Vec2{rng.range(15, 35), float(plan.water) - camera.centre.y}, 0.45f, true, 15, 200);
    }
    hornTimer -= kStep;
    if (hornTimer <= 0) {
        hornTimer = rng.range(25, 40);
        if (level != 4) cue("foghorn", camera.centre + Vec2{120, 10}, 0.5f, true, 60, 2000);
    }
}

void World::lightning() {
    float calm = phase == Phase::Ending ? std::max(0.0f, 1 - endingClock / 6) : 1.0f;
    nextStrike -= kStep;
    if (nextStrike <= 0 && calm > 0.2f) {
        nextStrike = rng.range(5, 13) / (0.4f + plan.storm);
        const float p = 0.08f;
        Vec2 low = camera.viewLow(aspect, Vec2{p, 0.05f}), high = camera.viewHigh(aspect, Vec2{p, 0.05f});
        bolt = Bolt{};
        bolt.x = rng.range(low.x + 2, high.x - 2);
        float top = high.y + 1, bottom = low.y + 4.5f + rng.range(0.0f, 2.0f);
        std::vector<Vec2> pts = {Vec2{bolt.x, top}, Vec2{bolt.x + rng.range(-3, 3), bottom}};
        for (int level2 = 0; level2 < 6; ++level2) {
            std::vector<Vec2> next;
            float jag = 1.6f / float(1 << level2);
            for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
                next.push_back(pts[i]);
                Vec2 m = (pts[i] + pts[i + 1]) * 0.5f;
                m.x += rng.range(-jag, jag);
                m.y += rng.range(-jag, jag) * 0.3f;
                next.push_back(m);
            }
            next.push_back(pts.back());
            pts = next;
        }
        bolt.points = pts;
        int branches = 1 + int(rng.unit() * 3);
        for (int k = 0; k < branches; ++k) {
            std::size_t from = std::size_t(rng.range(0.2f, 0.7f) * float(pts.size()));
            Vec2 a = pts[from];
            Vec2 dir{rng.range(-1, 1), -rng.range(0.6f, 1.2f)};
            std::size_t first = bolt.points.size();
            bolt.points.push_back(a);
            for (int j = 0; j < 12; ++j) {
                a = a + dir * 0.35f + Vec2{rng.range(-0.25f, 0.25f), rng.range(-0.1f, 0.1f)};
                bolt.points.push_back(a);
            }
            bolt.branches.push_back({first, bolt.points.size()});
        }
        bolt.age = 0;
        float distance = rng.range(500, 4800) / (0.5f + plan.storm * 0.6f);
        float delay = distance / 343.0f;
        float offset = (bolt.x - (low.x + high.x) * 0.5f) / (high.x - low.x) * 2;
        Pending t;
        t.delay = delay;
        t.name = distance < 1500 ? "thunder.near" : "thunder.far";
        t.x = camera.centre.x + offset * 40;
        t.y = camera.centre.y + 30;
        t.volume = std::clamp(1.4f - distance / 5000, 0.4f, 1.0f) * calm;
        pending.push_back(t);
        event = "lightning";
    }
    if (!bolt.points.empty()) {
        bolt.age += kStep;
        float a = bolt.age;
        float f = std::exp(-a * 10) + (a > 0.11f ? 0.7f * std::exp(-(a - 0.11f) * 14) : 0) + (a > 0.27f ? 0.45f * std::exp(-(a - 0.27f) * 9) : 0);
        flash = std::clamp(f, 0.0f, 1.0f) * calm;
        if (a > 1.2f) {
            bolt.points.clear();
            flash = 0;
        }
    }
}

void World::particles() {
    spray.update(kStep);
    embers.update(kStep);
    steam.update(kStep);
    if (phase == Phase::Ending || (phase == Phase::Cleared && timer > 0.5f)) {
        Vec2 at = phase == Phase::Ending ? goal + Vec2{0.0f, 13.7f} : goal + Vec2{0, 4.0f};
        if (rng.unit() < 0.4f) {
            rnd::Particle p;
            p.position = at + Vec2{rng.range(-0.3f, 0.3f), 0};
            p.velocity = Vec2{wind * 0.4f + rng.range(-0.3f, 0.3f), rng.range(0.8f, 2.0f)};
            p.life = rng.range(0.6f, 1.4f);
            p.size = 0.06f;
            p.endSize = 0.01f;
            p.frame = frames.spark;
            p.colour = Rgba{1.0f, 0.75f, 0.35f, 1};
            p.endColour = Rgba{1.0f, 0.3f, 0.05f, 0};
            embers.emit(p);
        }
    }
}

std::vector<Light> World::lights() const {
    std::vector<Light> out;
    Vec2 low = camera.viewLow(aspect) - Vec2{6, 6}, high = camera.viewHigh(aspect) + Vec2{6, 6};
    auto visible = [&](Vec2 p) { return p.x > low.x && p.x < high.x && p.y > low.y && p.y < high.y; };
    for (const Lamp &l : lamps) {
        if (!l.lit) continue;
        Vec2 head = l.position + Vec2{0, 3.05f};
        if (!visible(head)) continue;
        float flicker = 0.92f + 0.08f * std::sin(clock * 13 + l.phase) * std::sin(clock * 7.3f + l.phase * 2);
        out.push_back({head, Rgba{1.0f, 0.68f, 0.36f, 1}, 6.5f, (1.25f + l.flare * 1.5f) * flicker, true, 2.2f});
    }
    if (phase == Phase::Playing || phase == Phase::Dying || phase == Phase::Cleared || phase == Phase::Paused) {
        Vec2 tip = hero.body.position + Vec2{hero.facingRight ? 0.8f : -0.8f, 1.95f};
        if (hasLantern) out.push_back({hero.body.position + Vec2{hero.facingRight ? 0.55f : -0.55f, 1.05f}, Rgba{1.0f, 0.78f, 0.5f, 1}, 6.5f, 1.3f, false, 1.4f});
        else out.push_back({tip, Rgba{1.0f, 0.62f, 0.3f, 1}, 3.2f, 0.9f + 0.08f * std::sin(clock * 17), false, 0.9f});
    }
    if (phase == Phase::Cleared && timer > 0.5f) out.push_back({goal + Vec2{0, 4.0f}, Rgba{1.0f, 0.65f, 0.3f, 1}, 9, 2.2f, true, 2.0f});
    for (const Decor &d : decor)
        if (d.prop == Prop::Tank && visible(d.position)) out.push_back({d.position + Vec2{1.5f, 1.2f}, Rgba{1.0f, 0.45f, 0.15f, 1}, 2.8f, 0.8f});
    if (boss.present) {
        Vec2 mouth = boss.hull + Vec2{1.6f, 2.2f};
        out.push_back({mouth, Rgba{1.0f, 0.4f, 0.12f, 1}, 7, 1.2f + 0.3f * std::sin(clock * 5), false, 2.0f});
        if (boss.stuck) out.push_back({boss.claw + Vec2{0, 0.3f}, Rgba{1.0f, 0.35f, 0.1f, 1}, 3, 1.2f});
    }
    if (phase == Phase::Ending) out.push_back({goal + Vec2{0.0f, 13.7f}, Rgba{1.0f, 0.9f, 0.7f, 1}, 16, 2.5f, true, 3.0f});
    return out;
}

Rgba World::lightAt(Vec2 p, const std::vector<Light> &list) const {
    if (deferring) return Rgba{1, 1, 1, 1};
    Rgba a = plan.ambient;
    if (phase == Phase::Ending) {
        float dawn = std::min(endingClock / 10.0f, 1.0f);
        a = Rgba{a.r + 0.25f * dawn, a.g + 0.18f * dawn, a.b + 0.08f * dawn, 1};
    }
    float f = flash * 1.6f;
    Rgba c{a.r + f * 0.85f, a.g + f * 0.9f, a.b + f * 1.05f, 1};
    for (const Light &l : list) {
        Vec2 d = p - l.position;
        float q = numen::dot(d, d) / (l.radius * l.radius);
        if (q >= 1) continue;
        float k = l.strength * (1 - q) * (1 - q) / (1 + q * 4);
        if (l.shadows) k *= visibility(l.position, p);
        if (k <= 0.002f) continue;
        c.r += l.colour.r * k;
        c.g += l.colour.g * k;
        c.b += l.colour.b * k;
    }
    c.r = std::min(c.r, 1.6f);
    c.g = std::min(c.g, 1.6f);
    c.b = std::min(c.b, 1.6f);
    return c;
}

bool World::gpuLit(int layer) const {
    if (!gpuLighting) return false;
    return layer == BackLayer || layer == TileLayerIndex || layer == ActorLayer || layer == HeroLayer;
}

void World::buildMask() {
    const int perUnit = 4;
    numen::procedural::Image &image = mask.image();
    int w = image.width(), h = image.height();
    float unitsW = float(w) / perUnit, unitsH = float(h) / perUnit;
    maskLow = Vec2{std::floor(camera.centre.x - unitsW * 0.5f), std::floor(camera.centre.y - unitsH * 0.5f)};
    std::vector<float> alpha(std::size_t(w) * std::size_t(h), 0);
    auto put = [&](Vec2 low, Vec2 high, float a) {
        int x0 = std::max(0, int(std::floor((low.x - maskLow.x) * perUnit))), x1 = std::min(w, int(std::ceil((high.x - maskLow.x) * perUnit)));
        int y0 = std::max(0, int(std::floor((low.y - maskLow.y) * perUnit))), y1 = std::min(h, int(std::ceil((high.y - maskLow.y) * perUnit)));
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                float &v = alpha[std::size_t(y) * std::size_t(w) + std::size_t(x)];
                v = std::max(v, a);
            }
    };
    int c0 = int(maskLow.x), r0 = int(maskLow.y);
    for (int r = r0; r < r0 + int(unitsH); ++r)
        for (int c = c0; c < c0 + int(unitsW); ++c)
            if (grid.at(c, r) == phys::Cell::Solid) put(Vec2{float(c), float(r)}, Vec2{float(c + 1), float(r + 1)}, 1);
    bool showHero = !heroHidden && (phase == Phase::Playing || phase == Phase::Paused || phase == Phase::Cleared);
    if (showHero) {
        Vec2 p = hero.body.position;
        float lean = gliding ? 0.25f : 0.0f;
        put(p + Vec2{-0.2f, 0.15f}, p + Vec2{0.2f, 1.0f}, 0.75f);
        put(p + Vec2{-0.25f + lean, 0.9f}, p + Vec2{0.25f + lean, 1.5f}, 0.8f);
        put(p + Vec2{-0.12f, 1.5f}, p + Vec2{0.12f, 1.8f}, 0.7f);
    }
    for (const Enemy &e : enemies) {
        if (!e.alive || e.kind == Kind::Moth || e.kind == Kind::Eel) continue;
        Vec2 p = e.body.position;
        if (e.kind == Kind::Whelk) put(p + Vec2{-0.55f, 0.1f}, p + Vec2{0.55f, 1.7f}, 0.9f);
        else put(p + Vec2{-0.6f, 0.1f}, p + Vec2{0.6f, 0.75f}, 0.85f);
    }
    std::uint64_t sum = 1469598103934665603ull;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            float a = alpha[std::size_t(y) * std::size_t(w) + std::size_t(x)];
            image.set(x, y, Rgba{1, 1, 1, a});
            sum = (sum ^ std::uint64_t(a * 255)) * 1099511628211ull;
        }
    sum ^= std::uint64_t(std::int64_t(maskLow.x) * 7919 + std::int64_t(maskLow.y));
    if (sum != maskSum) {
        maskSum = sum;
        ++maskVersion;
    }
}

float World::visibility(Vec2 from, Vec2 to) const {
    Vec2 d = to - from;
    float L = len(d);
    if (L < 0.4f) return 1;
    Vec2 side{-d.y / L * 0.22f, d.x / L * 0.22f};
    float total = 0;
    for (int ray = -1; ray <= 1; ++ray) {
        Vec2 origin = from + side * float(ray);
        Vec2 e = to - origin;
        float le = len(e);
        int steps = int(le * 3) + 1;
        float inside = 0, stepLength = le / float(steps);
        for (int i = 1; i < steps; ++i) {
            float t = float(i) / float(steps);
            if ((1 - t) * le < 0.55f) break;
            if (grid.atPoint(origin + e * t) == phys::Cell::Solid) inside += stepLength;
        }
        total += std::exp(-inside * 2.6f);
    }
    return total / 3;
}

void World::dripping() {
    Vec2 low = camera.viewLow(aspect) - Vec2{1, 1}, high = camera.viewHigh(aspect) + Vec2{1, 1};
    float rate = 0.35f + 0.6f * plan.rain;
    if (phase == Phase::Ending) rate *= std::max(0.0f, 1 - endingClock / 8);
    for (Vec2 source : dripSources) {
        if (source.x < low.x || source.x > high.x || source.y < low.y || source.y > high.y) continue;
        if (fx.unit() < rate * kStep && drips.size() < 160) drips.push_back(Drip{source, Vec2{wind * 0.1f, 0}});
    }
    for (std::size_t i = 0; i < drips.size();) {
        Drip &d = drips[i];
        d.velocity.y -= 24 * kStep;
        d.velocity.x += wind * 0.3f * kStep;
        Vec2 next = d.position + d.velocity * kStep;
        phys::Cell cell = grid.atPoint(next);
        bool water = cell == phys::Cell::Hazard && next.y < waterY(next.x);
        if ((cell == phys::Cell::Solid || cell == phys::Cell::OneWay || water) && d.velocity.y < 0) {
            float y = water ? waterY(next.x) : std::floor(next.y) + 1;
            rnd::Burst b;
            b.count = 3;
            b.position = Vec2{next.x, y + 0.02f};
            b.velocity = Vec2{0, 1.4f};
            b.spread = Vec2{1.2f, 0.6f};
            b.life = 0.25f;
            b.lifeSpread = 0.1f;
            b.size = 0.04f;
            b.endSize = 0.015f;
            b.gravity = 14;
            b.frame = frames.dot;
            b.colour = Rgba{0.8f, 0.85f, 0.9f, 0.6f};
            b.endColour = Rgba{0.8f, 0.85f, 0.9f, 0};
            spray.burst(b);
            if (fx.unit() < 0.05f && std::fabs(next.x - camera.centre.x) < 8) cue("drip", Vec2{next.x, y}, 0.3f, true, 4, 30);
            drips[i] = drips.back();
            drips.pop_back();
            continue;
        }
        if (next.y < -5) {
            drips[i] = drips.back();
            drips.pop_back();
            continue;
        }
        d.position = next;
        ++i;
    }
    if (plan.water > 0) {
        for (float x : seaWalls) {
            if (x < low.x || x > high.x) continue;
            if (fx.unit() > (0.4f + 1.6f * plan.storm) * kStep) continue;
            rnd::Burst b;
            b.count = 5 + int(fx.unit() * 8 * plan.storm);
            b.position = Vec2{x, waterY(x)};
            b.velocity = Vec2{wind * 0.8f, 2.5f + 3.5f * plan.storm};
            b.spread = Vec2{1.6f, 2.0f};
            b.life = 0.9f;
            b.lifeSpread = 0.3f;
            b.size = 0.06f;
            b.endSize = 0.16f;
            b.gravity = 11;
            b.drag = 0.4f;
            b.frame = frames.drop;
            b.colour = Rgba{0.82f, 0.86f, 0.9f, 0.7f};
            b.endColour = Rgba{0.82f, 0.86f, 0.9f, 0};
            spray.burst(b);
        }
    }
}

const char *World::animationName() const {
    static const char *names[] = {"idle", "walk", "run", "air", "takeoff", "landing", "glide", "swing", "kindle", "hurt"};
    return heroSeq >= 0 && heroSeq < 10 ? names[heroSeq] : "none";
}

void World::animate() {
    enum { Idle, Walk, Run, Air, Takeoff, Landing, Glide, Swing, Kindle, Hurt };
    int seq = Idle, frame = frames.idle.empty() ? 0 : frames.idle[0];
    auto pick = [](const std::vector<int> &v, int i) { return v[std::size_t(std::clamp(i, 0, int(v.size()) - 1))]; };
    float vx = std::fabs(hero.body.velocity.x);
    if (phase == Phase::Dying) {
        seq = Hurt;
        frame = event == "drowned" ? frames.fall : frames.hurt;
    } else if (rope.active) {
        seq = Swing;
        Vec2 r = grip() - rope.anchor;
        float a = std::atan2(r.x, -r.y) * (hero.facingRight ? 1.0f : -1.0f);
        frame = pick(frames.swing, int((a / 1.2f + 1) * 0.5f * float(frames.swing.size())));
    } else if (gliding) {
        seq = Glide;
        frame = pick(frames.glide, int(clock * 7) % int(frames.glide.size()));
    } else if ((kindle > 0 && hero.grounded && vx < 1.5f) || phase == Phase::Cleared) {
        seq = Kindle;
        frame = frames.kindle[kindle > 0.22f ? 0 : 1];
    } else if (!hero.grounded) {
        if (hero.airTime < 0.12f && hero.body.velocity.y > 0) {
            seq = Takeoff;
            frame = pick(frames.takeoff, int(hero.airTime / 0.03f));
        } else {
            seq = Air;
            float t = std::clamp((hero.tuning.jumpSpeed * 0.85f - hero.body.velocity.y) / (hero.tuning.jumpSpeed * 0.85f + 12), 0.0f, 1.0f);
            frame = pick(frames.arc, int(t * float(frames.arc.size() - 1) + 0.5f));
        }
    } else if (hero.landing > 0 && vx < 3) {
        seq = Landing;
        float t = 1 - hero.landing / std::max(hero.tuning.landTime, 1e-3f);
        frame = pick(frames.landing, int(t * float(frames.landing.size())));
    } else if (vx > 5.6f) {
        seq = Run;
        frame = pick(frames.run, int(stride / 2.1f * float(frames.run.size())) % int(frames.run.size()));
    } else if (vx > 0.3f) {
        seq = Walk;
        frame = pick(frames.walk, int(stride / 1.44f * float(frames.walk.size())) % int(frames.walk.size()));
    } else {
        frame = pick(frames.idle, int(clock / 3.2f * float(frames.idle.size())) % int(frames.idle.size()));
    }
    bool continuous = (seq == Air && heroSeq == Takeoff) || (seq == Run && heroSeq == Walk) || (seq == Walk && heroSeq == Run);
    if (seq != heroSeq && heroSeq >= 0 && !continuous) {
        heroPrev = heroFrame;
        heroBlend = 1;
    }
    heroSeq = seq;
    heroFrame = frame;
    heroBlend = std::max(0.0f, heroBlend - kStep / 0.12f);
}

Mix World::mix() const {
    Mix m;
    float calm = phase == Phase::Ending ? std::max(0.15f, 1 - endingClock / 8) : 1.0f;
    m.rain = (0.25f + 0.35f * plan.rain) * calm;
    m.downpour = std::max(0.0f, plan.rain - 0.6f) * 0.8f * calm;
    m.wind = (0.12f + 0.3f * plan.wind) * calm;
    m.gale = gust * plan.wind * 0.45f * calm;
    m.sea = plan.water > 0 ? 0.45f : 0.12f;
    m.surf = (level >= 3 ? 0.5f : 0.1f) * (0.5f + 0.5f * plan.storm);
    m.gutter = plan.gutters ? 0.22f : 0.0f;
    m.machines = plan.machines ? 0.3f : 0.0f;
    m.listenerX = camera.centre.x;
    m.listenerY = camera.centre.y;
    m.seaX = camera.centre.x;
    m.seaY = plan.water > 0 ? float(plan.water) : -20.0f;
    switch (phase) {
    case Phase::Title: m.music = 0; break;
    case Phase::Ending: m.music = 6; break;
    default: m.music = plan.music; break;
    }
    m.musicVolume = phase == Phase::Paused ? 0.16f : (phase == Phase::Over ? 0.2f : 0.36f);
    m.quit = quit;
    return m;
}

}
