#pragma once

#include "score.hpp"
#include "sheet.hpp"

#include <memory>
#include <vector>

namespace starfarer {

std::shared_ptr<const Sheet> longLight();
std::vector<Event> written(int section, Track track, int lane);
float forceAt(double seconds);
const char *movementOf(int place);

}
