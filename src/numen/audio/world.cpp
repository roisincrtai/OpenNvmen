#include "audio/world.hpp"

#include <algorithm>
#include <cmath>

namespace numen::audio {

Follow follow(const scene::Scene &scene, scene::Entity entity) {
    const scene::Scene *where = &scene;
    return [where, entity]() -> std::optional<Pose> {
        if (!where->alive(entity)) return std::nullopt;
        return poseOf(where->computeWorld(entity));
    };
}

scene::Entity activeCamera(const scene::Scene &scene) {
    scene::Entity found = scene::kNoEntity;
    const auto *pool = scene.registry.findPool<scene::Camera>();
    if (pool == nullptr) return found;
    for (scene::Entity e : pool->entities()) {
        if (scene.alive(e)) {
            found = e;
            break;
        }
    }
    return found;
}

Follow camera(const scene::Scene &scene, scene::Entity entity) {
    const scene::Scene *where = &scene;
    return [where, entity]() -> std::optional<Pose> {
        const scene::Entity e = entity.valid() ? entity : activeCamera(*where);
        if (!e.valid() || !where->alive(e)) return std::nullopt;
        return poseOf(where->computeWorld(e));
    };
}

Follow origin(const effects::Emitter &emitter, std::function<float()> time) {
    const effects::Emitter *source = &emitter;
    return [source, time = std::move(time)]() -> std::optional<Pose> {
        const float t = time ? time() : 0.0f;
        if (source->once && t > source->stop + source->lifetime) return std::nullopt;
        Pose pose;
        pose.position = source->origin + source->originVelocity * t + source->originGravity * (0.5f * t * t);
        if (length(source->direction) > 1e-9f) {
            pose.forward = normalize(source->direction);
            if (length(cross(pose.forward, pose.up)) < 1e-4f) pose.up = {0, 0, 1};
        }
        return pose;
    };
}

std::vector<Vec3> path(const effects::Bolt &bolt, int levels) {
    std::vector<Vec3> out;
    for (const auto &segment : bolt.segments) {
        if (segment.level > levels) continue;
        if (out.empty() || length(out.back() - segment.a) > 1e-4f) out.push_back(segment.a);
        out.push_back(segment.b);
    }
    return out;
}

Emitter spanOf(const effects::Emitter &emitter, const Emitter &base) {
    Emitter e = base;
    e.position = emitter.origin;
    switch (emitter.shape) {
    case effects::Shape::Line:
        e.shape = Shape::Line;
        e.extentU = emitter.extent * 0.5f;
        break;
    case effects::Shape::Box:
    case effects::Shape::Disc:
        e.shape = Shape::Area;
        e.extentU = {emitter.extent.x, 0, 0};
        e.extentV = {0, 0, emitter.extent.z};
        break;
    case effects::Shape::Sphere:
        e.shape = Shape::Area;
        e.extentU = {emitter.extent.x, 0, 0};
        e.extentV = {0, emitter.extent.y, 0};
        break;
    case effects::Shape::Point: e.shape = Shape::Point; break;
    }
    return e;
}

Occluder occluder(const physics::World &world, float perHit, physics::QueryFilter filter) {
    const physics::World *where = &world;
    const float pass = 1.0f - std::clamp(perHit, 0.0f, 1.0f);
    return [where, pass, filter](Vec3 listener, Vec3 source) {
        const Vec3 offset = source - listener;
        const float distance = length(offset);
        if (distance < 1e-3f) return 0.0f;
        const auto hits = where->rayCastAll(listener, offset / distance, distance, filter);
        return 1.0f - std::pow(pass, static_cast<float>(hits.size()));
    };
}

}
