#include "audio/space.hpp"

#include <algorithm>
#include <cmath>

namespace numen::audio {

namespace {

Vec3 axis(const Pose &pose, Vec3 offset) {
    const Vec3 forward = normalize(pose.forward);
    const Vec3 right = normalize(cross(forward, normalize(pose.up)));
    const Vec3 up = cross(right, forward);
    return right * offset.x + up * offset.y - forward * offset.z;
}

float approach(float seconds, float smoothing) {
    if (smoothing <= 0.0f || seconds <= 0.0f) return 1.0f;
    return 1.0f - std::exp(-seconds / smoothing);
}

}

Emitter worldEmitter(float minDistance, float maxDistance) {
    Emitter e;
    e.enabled = true;
    e.model = Attenuation::Inverse;
    e.minDistance = std::max(minDistance, 0.001f);
    e.maxDistance = std::max(maxDistance, e.minDistance * 1.01f);
    e.delay = true;
    e.air = 1.0f;
    return e;
}

Pose poseOf(const Mat4 &world) {
    Pose pose;
    pose.position = {world.at(0, 3), world.at(1, 3), world.at(2, 3)};
    const Vec3 back{world.at(0, 2), world.at(1, 2), world.at(2, 2)};
    const Vec3 up{world.at(0, 1), world.at(1, 1), world.at(2, 1)};
    if (length(back) > 1e-9f) pose.forward = normalize(-back);
    if (length(up) > 1e-9f) pose.up = normalize(up);
    return pose;
}

Vec3 local(const Pose &pose, Vec3 offset) { return pose.position + axis(pose, offset); }

Follow fixed(Pose pose) {
    return [pose] { return std::optional<Pose>(pose); };
}

Emitter alongPath(const Emitter &emitter, std::span<const Vec3> world, Vec3 listener) {
    Emitter e = emitter;
    if (world.empty()) return e;
    if (world.size() == 1) {
        e.shape = Shape::Point;
        e.position = world[0];
        return e;
    }
    std::size_t best = 0;
    float nearest = INFINITY;
    for (std::size_t i = 0; i + 1 < world.size(); ++i) {
        const float d = length(nearestOnSegment(world[i], world[i + 1], listener) - listener);
        if (d < nearest) {
            nearest = d;
            best = i;
        }
    }
    e.shape = Shape::Line;
    e.position = (world[best] + world[best + 1]) * 0.5f;
    e.extentU = (world[best + 1] - world[best]) * 0.5f;
    e.spread = std::max(emitter.spread, spreadOfPath(world, listener));
    return e;
}

Space::Space(Mixer &mixer) : mixer_(mixer) {}

Space::Item *Space::find(VoiceId voice) {
    for (auto &item : items_)
        if (item.voice == voice) return &item;
    return nullptr;
}

const Space::Item *Space::find(VoiceId voice) const {
    for (const auto &item : items_)
        if (item.voice == voice) return &item;
    return nullptr;
}

void Space::attach(VoiceId voice, Follow follow, const Emitter &emitter, const Attachment &attachment) {
    if (voice == 0 || !follow) return;
    Item *item = find(voice);
    if (item == nullptr) {
        items_.emplace_back();
        item = &items_.back();
        item->voice = voice;
    }
    item->follow = std::move(follow);
    item->emitter = emitter;
    item->emitter.enabled = true;
    item->attachment = attachment;
    item->following = true;
    item->moved = false;
    item->velocity = {};
    if (auto pose = item->follow()) {
        item->pose = *pose;
        item->moved = true;
        item->sent = shaped(*item);
        mixer_.setEmitter(voice, item->sent);
    }
}

void Space::place(VoiceId voice, Vec3 position, const Emitter &emitter) {
    Attachment still;
    still.rotate = false;
    attach(voice, fixed({position, {0, 0, -1}, {0, 1, 0}}), emitter, still);
}

void Space::detach(VoiceId voice) {
    if (Item *item = find(voice)) {
        item->following = false;
        item->velocity = {};
        item->sent = shaped(*item);
        mixer_.setEmitter(voice, item->sent);
    }
}

void Space::setShape(VoiceId voice, Shape shape, Vec3 u, Vec3 v) {
    if (Item *item = find(voice)) {
        item->emitter.shape = shape;
        item->emitter.extentU = u;
        item->emitter.extentV = v;
        item->path.clear();
        item->sent = shaped(*item);
        mixer_.setEmitter(voice, item->sent);
    }
}

void Space::setPath(VoiceId voice, std::vector<Vec3> points) {
    if (Item *item = find(voice)) {
        item->path = std::move(points);
        item->sent = shaped(*item);
        mixer_.setEmitter(voice, item->sent);
    }
}

void Space::setEmitter(VoiceId voice, const Emitter &emitter) {
    if (Item *item = find(voice)) {
        item->emitter = emitter;
        item->emitter.enabled = true;
    }
}

void Space::occlude(VoiceId voice, float occlusion) {
    if (Item *item = find(voice)) item->emitter.occlusion = std::clamp(occlusion, 0.0f, 1.0f);
}

void Space::listen(Follow follow, float smoothing) {
    listenFollow_ = std::move(follow);
    listenSmoothing_ = smoothing;
    listenMoved_ = false;
}

void Space::listenAt(const Listener &listener) {
    listenFollow_ = nullptr;
    listener_ = listener;
    mixer_.setListener(listener_);
}

void Space::setOcclusion(Occluder occluder, float smoothing) {
    occluder_ = std::move(occluder);
    occlusionSmoothing_ = smoothing;
}

bool Space::attached(VoiceId voice) const { return find(voice) != nullptr; }

bool Space::following(VoiceId voice) const {
    const Item *item = find(voice);
    return item != nullptr && item->following;
}

std::optional<Emitter> Space::emitter(VoiceId voice) const {
    const Item *item = find(voice);
    if (item == nullptr) return std::nullopt;
    return item->sent;
}

Emitter Space::shaped(const Item &item) const {
    const Pose &pose = item.pose;
    const bool rotate = item.attachment.rotate;
    auto turn = [&](Vec3 v) { return rotate ? axis(pose, v) : v; };
    Emitter e = item.emitter;
    e.enabled = true;
    e.position = pose.position + turn(item.attachment.offset);
    e.velocity = item.velocity;
    e.extentU = turn(item.emitter.extentU);
    e.extentV = turn(item.emitter.extentV);
    if (length(item.emitter.facing) > 1e-9f) e.facing = turn(item.emitter.facing);
    if (!item.path.empty()) {
        std::vector<Vec3> world;
        world.reserve(item.path.size());
        for (Vec3 p : item.path) world.push_back(e.position + turn(p));
        e = alongPath(e, world, listener_.position);
    }
    e.occlusion = std::max(item.emitter.occlusion, item.occlusion);
    return e;
}

void Space::update(double seconds) {
    const float dt = static_cast<float>(std::max(seconds, 0.0));
    if (listenFollow_) {
        if (auto pose = listenFollow_()) {
            Vec3 velocity;
            if (listenMoved_ && dt > 0.0f) {
                const Vec3 raw = (pose->position - listenLast_) / dt;
                velocity = length(raw) > 1000.0f ? Vec3{} : listener_.velocity + (raw - listener_.velocity) * approach(dt, listenSmoothing_);
            }
            listenLast_ = pose->position;
            listenMoved_ = true;
            listener_.position = pose->position;
            listener_.velocity = velocity;
            listener_.forward = normalize(pose->forward);
            listener_.up = normalize(pose->up);
            mixer_.setListener(listener_);
        }
    }
    for (std::size_t i = 0; i < items_.size();) {
        Item &item = items_[i];
        if (!mixer_.playing(item.voice)) {
            items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (item.following) {
            std::optional<Pose> pose = item.follow ? item.follow() : std::nullopt;
            if (!pose) {
                if (item.attachment.lost == Lost::Stop) {
                    mixer_.stop(item.voice, std::max(item.attachment.fade, 0.0f));
                    items_.erase(items_.begin() + static_cast<std::ptrdiff_t>(i));
                    continue;
                }
                item.following = false;
                item.velocity = {};
            } else {
                auto spot = [&](const Pose &p) {
                    return p.position + (item.attachment.rotate ? axis(p, item.attachment.offset) : item.attachment.offset);
                };
                const Vec3 before = spot(item.pose);
                item.pose = *pose;
                const Vec3 now = spot(item.pose);
                if (item.moved && dt > 0.0f) {
                    const Vec3 raw = (now - before) / dt;
                    if (length(raw) > item.attachment.teleport) {
                        item.velocity = {};
                    } else {
                        item.velocity += (raw - item.velocity) * approach(dt, item.attachment.smoothing);
                    }
                }
                item.moved = true;
            }
        }
        Emitter e = shaped(item);
        if (occluder_) {
            const float target = std::clamp(occluder_(listener_.position, heardFrom(e, listener_.position)), 0.0f, 1.0f);
            item.occlusion += (target - item.occlusion) * approach(dt, occlusionSmoothing_);
            e.occlusion = std::max(item.emitter.occlusion, item.occlusion);
        }
        item.sent = e;
        mixer_.setEmitter(item.voice, e);
        ++i;
    }
}

}
