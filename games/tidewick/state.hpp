#pragma once

#include "art.hpp"
#include "game.hpp"
#include "physics/platformer.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace tidewick {

using numen::Vec2;
using Rgba = numen::procedural::Rgba;
namespace phys = numen::physics;
namespace rnd = numen::render;

enum class Phase { Title, Playing, Paused, Dying, Cleared, Over, Ending };
enum class Power { Coat, Hook, Lantern, None };
enum class Kind { Crab, Eel, Whelk, Moth };
enum class Prop { Facade0, Facade1, Facade2, Boat, Barrel, Net, Bollard, Tank, Crane, Pipe, Pots, Rail, Tower, Rock0, Rock1, Chain };

struct Random {
    std::uint32_t state = 1;
    explicit Random(std::uint32_t seed = 1) : state(seed ? seed : 1u) {}
    float unit() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return float(state >> 8) / 16777216.0f;
    }
    float range(float a, float b) { return a + (b - a) * unit(); }
};

struct LevelPlan {
    std::string name;
    int columns = 0, rows = 0;
    std::vector<std::string> cells;
    int water = 0;
    Power power = Power::None;
    int music = 1;
    Rgba ambient{0.3f, 0.34f, 0.44f, 1};
    float rain = 0.7f;
    float wind = 0.4f;
    float storm = 0.5f;
    float fogDensity = 0.5f;
    bool boss = false;
    bool machines = false;
    bool gutters = false;

    char at(int c, int r) const {
        if (c < 0 || c >= columns || r < 0 || r >= rows) return ' ';
        return cells[std::size_t(r)][std::size_t(c)];
    }
};

LevelPlan buildLevel(int index);
int levelCount();

struct Lamp {
    Vec2 position;
    bool lit = false;
    float flare = 0;
    float phase = 0;
};

struct Vial {
    Vec2 position;
    bool taken = false;
    float phase = 0;
};

struct Enemy {
    Kind kind = Kind::Crab;
    phys::Body2 body;
    Vec2 home;
    float dir = -1;
    bool alive = true;
    float gone = 0;
    float timer = 1;
    float anim = 0;
    float squash = 0;
    bool grounded = false;
    int health = 1;
    float hurt = 0;
    bool active = true;
    float angle = 0;
};

struct Ring {
    Vec2 position;
};

struct Decor {
    Prop prop;
    Vec2 position;
    float scale = 1;
    bool lit = true;
    float phase = 0;
};

struct Vent {
    Vec2 position;
    float phase = 0;
    bool blowing = false;
};

struct Streak {
    Vec2 position;
    Vec2 velocity;
    int depth = 1;
    float length = 0.6f;
};

struct Drip {
    Vec2 position;
    Vec2 velocity;
};

struct Fog {
    Vec2 position;
    float size = 4;
    float alpha = 0.2f;
    float speed = 1;
    int depth = 0;
};

struct Bolt {
    std::vector<Vec2> points;
    std::vector<std::pair<std::size_t, std::size_t>> branches;
    float age = 0;
    float x = 0;
};

struct Pending {
    float delay = 0;
    std::string name;
    float x = 0, y = 0, volume = 1;
};

struct Boss {
    bool present = false;
    int health = 4;
    std::string state = "absent";
    float timer = 0;
    Vec2 hull;
    float rise = 0;
    float armAngle = 0.4f;
    float foreAngle = -0.6f;
    Vec2 claw;
    Vec2 target;
    float targetX = 15;
    bool stuck = false;
    float hurt = 0;
    float sink = 0;
    bool defeated = false;
    int throws = 0;
    float steam = 0;
};

struct Rope {
    bool active = false;
    bool flying = false;
    float throwTime = 0;
    Vec2 anchor;
    Vec2 grip;
    Vec2 velocity;
    float length = 4;
    int ring = -1;
};

struct Light {
    Vec2 position;
    Rgba colour;
    float radius;
    float strength;
    bool shadows = false;
    float height = 1.2f;
};

struct MenuItem {
    std::string text;
    Vec2 low, high;
};

}
