#pragma once

#include <string>

namespace numen::light {

enum class Pass { Path = 0, Hybrid = 1, Raster = 2, Guide = 3, Temporal = 4, Variance = 5, Atrous = 6, Composite = 7, Rays = 8, Blit = 9, Gbuffer = 10 };

std::string metalSource(bool hardware);
std::string openglFragmentSource(Pass pass);
std::string openglVertexSource(Pass pass);

}
