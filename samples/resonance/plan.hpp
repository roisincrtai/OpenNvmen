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
inline constexpr int kBarsInAll = 234;

inline constexpr double kToMountains = kSoar - 2.0;
inline constexpr double kToHall = kLand + 2.0;
inline constexpr double kToDawn = kEye + 4.5;
inline constexpr double kToFinale = kReturn;

}
