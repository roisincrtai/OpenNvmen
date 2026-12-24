#pragma once

#include "audio/space.hpp"
#include "physics/world.hpp"
#include "scene/scene.hpp"

#include "lightning.hpp"
#include "particles.hpp"

#include <functional>
#include <vector>

namespace numen::audio {

Follow follow(const scene::Scene &scene, scene::Entity entity);
scene::Entity activeCamera(const scene::Scene &scene);
Follow camera(const scene::Scene &scene, scene::Entity entity = scene::kNoEntity);
Follow origin(const effects::Emitter &emitter, std::function<float()> time);
std::vector<Vec3> path(const effects::Bolt &bolt, int levels = 0);
Emitter spanOf(const effects::Emitter &emitter, const Emitter &base = worldEmitter());
Occluder occluder(const physics::World &world, float perHit = 0.55f, physics::QueryFilter filter = {});

}
