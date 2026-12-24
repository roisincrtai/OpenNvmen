#pragma once

#include "math.hpp"
#include "mesh.hpp"
#include "physics/vehicle.hpp"

namespace dustline {

numen::physics::VehicleSettings carSettings(numen::physics::World &world, numen::Vec3 position, numen::Quat rotation);
numen::render::MeshData carBody();
numen::render::MeshData carWheel();
float carGround();

}
