#pragma once

#include "math.hpp"
#include "mesh.hpp"
#include "texture.hpp"
#include "physics/vehicle.hpp"

namespace dustline {

numen::physics::VehicleSettings carSettings(numen::physics::World &world, numen::Vec3 position, numen::Quat rotation);
numen::render::MeshData carBody(float dirt, int part);
numen::render::MeshData carWheel(int part);
numen::render::SurfaceMaps tyreMaps();
float carGround();

}
