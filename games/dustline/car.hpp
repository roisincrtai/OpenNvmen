#pragma once

#include "math.hpp"
#include "mesh.hpp"
#include "texture.hpp"
#include "physics/vehicle.hpp"

namespace dustline {

nvmen::physics::VehicleSettings carSettings(nvmen::physics::World &world, nvmen::Vec3 position, nvmen::Quat rotation);
nvmen::render::MeshData carBody(float dirt, int part);
nvmen::render::MeshData carWheel(int part);
nvmen::render::SurfaceMaps tyreMaps();
float carGround();

}
