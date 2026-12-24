#pragma once

#include "mesh.hpp"

#include <vector>

namespace numen::effects {

inline constexpr int kStreamFloats = 8;

std::vector<float> stream(const render::MeshData &mesh);
int streamVertices(const std::vector<float> &stream);

}
