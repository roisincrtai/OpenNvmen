#pragma once

#include <string_view>

namespace nvmen::scene {

bool parseNumber(std::string_view text, double &value);
bool parseNumber(std::string_view text, float &value);

}
