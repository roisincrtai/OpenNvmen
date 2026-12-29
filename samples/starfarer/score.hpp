#pragma once

#include <cstdint>
#include <vector>

namespace starfarer {

using Samples = std::vector<float>;

inline constexpr int kPlaces = 72;
inline constexpr int kSections = kPlaces * 2;
inline constexpr int kSectionBars = 8;
inline constexpr double kTempo = 76;
inline constexpr double kBeat = 60.0 / kTempo;
inline constexpr double kBar = 4 * kBeat;
inline constexpr double kSection = kSectionBars * kBar;
inline constexpr int kSectionBeats = kSectionBars * 4;
inline constexpr double kLengthSeconds = kSections * kSection;

Samples passage(float seconds, std::uint32_t seed);
Samples reactor(float seconds, std::uint32_t seed);
Samples boulder(float seconds, std::uint32_t seed);
Samples discharge(std::uint32_t seed);

}
