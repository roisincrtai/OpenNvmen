#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tidewick {

using Samples = std::vector<float>;
using Names = std::vector<std::string>;

Names effectNames();
int effectVariants(const std::string &name);
Samples effect(const std::string &name, int rate, std::uint32_t seed);
Samples music(int piece, int rate);
int musicPieces();
Samples bed(const std::string &name, int rate, std::uint32_t seed);
Names bedNames();

}
