#pragma once

namespace resonance {

inline constexpr int kVow = 16;
inline constexpr int kFireEnd = 24;
inline constexpr int kDrumsIn = 28;
inline constexpr int kCircle = 36;
inline constexpr int kHush = 40;
inline constexpr int kGrowl = 44;
inline constexpr int kAll = 48;
inline constexpr int kTag = 56;
inline constexpr int kRing = 58;
inline constexpr int kSoar = 62;
inline constexpr int kHigh = 74;
inline constexpr int kRefrain = 82;
inline constexpr int kLand = 94;
inline constexpr int kChant = 98;
inline constexpr int kParley = 106;
inline constexpr int kVowAgain = 110;
inline constexpr int kShout = 118;
inline constexpr int kCensing = 122;
inline constexpr int kPraise = 134;
inline constexpr int kAmen = 144;
inline constexpr int kGather = 148;
inline constexpr int kStorm = 152;
inline constexpr int kStormHush = 168;
inline constexpr int kStormAgain = 172;
inline constexpr int kEye = 180;
inline constexpr int kDawn = 186;
inline constexpr int kTriumph = 196;
inline constexpr int kReturn = 204;
inline constexpr int kCrownOfIt = 212;
inline constexpr int kEnd = 220;
inline constexpr int kBarsInAll = 254;

inline constexpr double kHeraldHit = 2.7;
inline constexpr double kHeraldLeaves = 6.6;
inline constexpr double kHeraldLength = 8.4;

enum class Place { Hall, Night, SeaDusk, Meadow, Ridge, Desert, Valley, SeaNoon, SeaNight, Autumn, Day, SeaStorm, Dawn, SeaDawn, Glow };

struct Trip {
    double from, to;
    Place place;
};

inline constexpr int kTripCount = 14;
inline constexpr Trip kTrips[kTripCount]{
    {0.0, 6.2, Place::Night},
    {kVow, kFireEnd - 1.4, Place::SeaDusk},
    {kDrumsIn + 4.0, kCircle + 2.0, Place::Meadow},
    {kHush + 0.8, kAll, Place::Ridge},
    {kAll + 4.0, kTag, Place::Desert},
    {kSoar - 2.0, kLand + 2.0, Place::Valley},
    {kChant + 4.0, kParley, Place::SeaNoon},
    {kVowAgain, kShout - 0.5, Place::SeaNight},
    {kCensing + 3.0, kCensing + 8.0, Place::Autumn},
    {kPraise, kAmen - 0.5, Place::Day},
    {kGather + 0.6, kStorm + 8.0, Place::SeaStorm},
    {kEye + 4.5, kReturn, Place::Dawn},
    {kReturn + 4.0, kCrownOfIt, Place::SeaDawn},
    {kEnd + 1.6, 100000.0, Place::Glow},
};

}
