#pragma once

#include "math.hpp"
#include "mesh.hpp"

namespace resonance {

inline constexpr int kBays = 24;
inline constexpr float kColumnRing = 24.5f;
inline constexpr float kWallRing = 28.0f;
inline constexpr float kSpring = 17.0f;
inline constexpr float kDomeRise = 17.5f;
inline constexpr float kOculus = 7.0f;

nvmen::render::MeshData basin();
nvmen::render::MeshData platform();
nvmen::render::MeshData piers();
nvmen::render::MeshData stump(float height, unsigned seed);
inline constexpr float kBreach = 3.73f;
bool broken(float angle, float reach);
nvmen::render::MeshData arcade();
nvmen::render::MeshData cornice();
nvmen::render::MeshData column();
nvmen::render::MeshData dome();
nvmen::render::MeshData rosette();
nvmen::render::MeshData oculus();
nvmen::render::MeshData trough();
nvmen::render::MeshData plinth();
nvmen::render::MeshData drumBody();
nvmen::render::MeshData drumSkin();
nvmen::render::MeshData drumStuds();
nvmen::render::MeshData drumFrame();
nvmen::render::MeshData mallet();
nvmen::render::MeshData bell();
nvmen::render::MeshData censer();
nvmen::render::MeshData coals(float radius);
nvmen::render::MeshData bowl();
nvmen::render::MeshData pillar();
nvmen::render::MeshData singer(int variant);
nvmen::render::MeshData ember();
nvmen::render::MeshData chain(float length);
int rosettes();
nvmen::Transform rosetteAt(int index);
float domeHeight(float radius);

}
