#pragma once

#include "audio/sounds.hpp"

#include <cstdint>

namespace jurassic {

nvmen::audio::Samples boom(int rate, float size, std::uint32_t seed);
nvmen::audio::Samples roar(int rate, std::uint32_t seed);
nvmen::audio::Samples growl(int rate, std::uint32_t seed);
nvmen::audio::Samples honk(int rate, std::uint32_t seed);
nvmen::audio::Samples grunt(int rate, std::uint32_t seed);
nvmen::audio::Samples tread(int rate, float tonnes, std::uint32_t seed);
nvmen::audio::Samples katydids(int rate, float seconds, std::uint32_t seed);

}
