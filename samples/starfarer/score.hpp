#pragma once

#include <cstdint>
#include <vector>

namespace starfarer {

using Samples = std::vector<float>;

inline constexpr int kSections = 8;
inline constexpr int kSectionBars = 8;
inline constexpr int kParts = 9;
inline constexpr double kTempo = 76;
inline constexpr double kBeat = 60.0 / kTempo;
inline constexpr double kBar = 4 * kBeat;
inline constexpr double kSection = kSectionBars * kBar;
inline constexpr double kTail = 4.5;
inline constexpr double kLengthSeconds = kSections * kSection;

enum class Part { Deep, Pulse, Strings, Violins, Horns, Women, Men, Drums, Metal };

Samples stem(int section, int part);
Samples passage(float seconds, std::uint32_t seed);
Samples reactor(float seconds, std::uint32_t seed);
Samples boulder(float seconds, std::uint32_t seed);
Samples discharge(std::uint32_t seed);

}
