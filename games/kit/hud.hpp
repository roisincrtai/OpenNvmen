#pragma once

#include "camera.hpp"
#include "math.hpp"
#include "mesh.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace numen::games {

float textWidth(const std::string &text, float size);
void addText(render::MeshData &mesh, const std::string &text, Vec2 at, float size, float align, Vec3 colour);
void addPanel(render::MeshData &mesh, Vec2 low, Vec2 high, Vec3 colour);
void addBar(render::MeshData &mesh, Vec2 low, Vec2 high, float fill, Vec3 colour, Vec3 back);
void addArrow(render::MeshData &mesh, Vec2 centre, float size, float angle, Vec3 colour);
Transform hudPlacement(const render::Camera &camera, float distance);
std::string clock(float seconds);
std::string padded(long value, int digits);

}
