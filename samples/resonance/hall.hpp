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

numen::render::MeshData basin();
numen::render::MeshData platform();
numen::render::MeshData piers();
numen::render::MeshData stump(float height, unsigned seed);
inline constexpr float kBreach = 3.73f;
bool broken(float angle, float reach);
numen::render::MeshData arcade();
numen::render::MeshData cornice();
numen::render::MeshData column();
numen::render::MeshData dome();
numen::render::MeshData rosette();
numen::render::MeshData oculus();
numen::render::MeshData trough();
numen::render::MeshData plinth();
numen::render::MeshData drumBody();
numen::render::MeshData drumSkin();
numen::render::MeshData drumStuds();
numen::render::MeshData drumFrame();
numen::render::MeshData mallet();
numen::render::MeshData bell();
numen::render::MeshData censer();
numen::render::MeshData coals(float radius);
numen::render::MeshData bowl();
numen::render::MeshData pillar();
numen::render::MeshData singer(int variant);
numen::render::MeshData ember();
numen::render::MeshData chain(float length);
int rosettes();
numen::Transform rosetteAt(int index);
float domeHeight(float radius);

}
