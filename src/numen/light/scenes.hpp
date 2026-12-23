#pragma once

#include "world.hpp"

namespace numen::light {

struct CornellOptions {
    bool glass = false;
    bool metal = false;
};

void buildCornell(World &world, const CornellOptions &options = {});

}
