#pragma once

#include <cstdint>
#include <vector>

namespace numen::audio {

using Samples = std::vector<float>;

Samples seamless(const Samples &samples, int sampleRate, float overlap);
Samples normalised(const Samples &samples, float peak);
Samples mixed(const Samples &a, const Samples &b, float gainA, float gainB);

Samples surf(int sampleRate, float seconds, std::uint32_t seed);
Samples wind(int sampleRate, float seconds, float strength, std::uint32_t seed);
Samples lapping(int sampleRate, float seconds, std::uint32_t seed);
Samples rumble(int sampleRate, float seconds, std::uint32_t seed);
Samples bubbling(int sampleRate, float seconds, std::uint32_t seed);
Samples crackle(int sampleRate, float seconds, std::uint32_t seed);
Samples drone(int sampleRate, float seconds, float base, std::uint32_t seed);
Samples hum(int sampleRate, float seconds, float base, std::uint32_t seed);
Samples birds(int sampleRate, float seconds, std::uint32_t seed);
Samples engine(int sampleRate, float seconds, float pitch, std::uint32_t seed);
Samples stream(int sampleRate, float seconds, std::uint32_t seed);

Samples gull(int sampleRate, std::uint32_t seed);
Samples chirp(int sampleRate, std::uint32_t seed);
Samples zap(int sampleRate, std::uint32_t seed);
Samples blast(int sampleRate, float size, std::uint32_t seed);
Samples creak(int sampleRate, std::uint32_t seed);
Samples thunder(int sampleRate, std::uint32_t seed);
Samples chime(int sampleRate, float pitch, std::uint32_t seed);
Samples whoosh(int sampleRate, float seconds, std::uint32_t seed);
Samples rain(int sampleRate, float seconds, float heaviness, std::uint32_t seed);
Samples footstep(int sampleRate, int surface, std::uint32_t seed);

}
