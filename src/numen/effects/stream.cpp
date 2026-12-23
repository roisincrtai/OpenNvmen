#include "stream.hpp"

namespace numen::effects {

std::vector<float> stream(const render::MeshData &mesh) {
    std::vector<float> out;
    out.reserve(mesh.indexCount() * kStreamFloats);
    for (std::uint32_t index : mesh.indices) {
        render::Vertex v = mesh.vertex(index);
        const float values[kStreamFloats] = {v.position.x, v.position.y, v.position.z, v.depth, v.normal.x, v.normal.y, v.normal.z, v.occlusion};
        out.insert(out.end(), values, values + kStreamFloats);
    }
    return out;
}

int streamVertices(const std::vector<float> &stream) { return static_cast<int>(stream.size() / kStreamFloats); }

}
