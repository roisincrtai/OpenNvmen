#pragma once

#include "sprites.hpp"

#include <array>
#include <vector>

namespace tidewick {

enum Material { Cobble, Wood, Slate, Brick, Metal, Rock, MaterialCount };

struct TileFrames {
    std::array<int, 6> top{};
    std::array<int, 6> inner{};
    int left = 0;
    int right = 0;
    int under = 0;
};

struct Frames {
    std::array<TileFrames, MaterialCount> tiles{};
    int plank = 0, grating = 0, ghost = 0;

    std::vector<int> idle, run, walk, glide, swing, kindle, arc, landing, takeoff;
    std::vector<int> mirror;
    int jump = 0, fall = 0, land = 0, hurt = 0;
    std::vector<int> crab;
    int crabUp = 0, crabDead = 0;
    std::vector<int> eel;
    std::vector<int> whelk;
    int whelkPort = 0;
    std::vector<int> moth;
    int hull = 0, hullGlow = 0, arm = 0, forearm = 0, claw = 0, stack = 0, furnace = 0;
    int vial = 0, coat = 0, grapnel = 0, lantern = 0, lampIcon = 0;
    int glow = 0, soft = 0, dot = 0, drop = 0, steam = 0, fog = 0, spark = 0, chip = 0, white = 0, shadow = 0, streak = 0;
    std::array<int, 128> font{};
    int logo = 0;

    std::array<int, 3> facade{}, facadeLit{};
    int boat = 0, post = 0, postLit = 0, beacon = 0, beaconLit = 0, bollard = 0, barrel = 0, crate = 0, net = 0, ring = 0;
    int crane = 0, hook = 0, tank = 0, tankLit = 0, pipe = 0, pots = 0, tower = 0, towerLit = 0, rail = 0, vent = 0, chain = 0;
    std::array<int, 2> rock{};

    int sky = 0, far = 0, mid = 0, near = 0;
};

constexpr float kSkyWide = 64, kSkyHigh = 16;
constexpr float kFarWide = 96, kFarHigh = 18;
constexpr float kMidWide = 72, kMidHigh = 16;
constexpr float kNearWide = 60, kNearHigh = 14;

void paintTiles(numen::render::Atlas &atlas, Frames &frames);
void paintProps(numen::render::Atlas &atlas, Frames &frames);
void paintActors(numen::render::Atlas &atlas, Frames &frames);
void paintHero(numen::render::Atlas &atlas, Frames &frames);
void paintScenery(numen::render::Atlas &atlas, Frames &frames, int level);

}
