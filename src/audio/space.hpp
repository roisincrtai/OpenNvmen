#pragma once

#include "audio/mixer.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace numen::audio {

struct Pose {
    Vec3 position;
    Vec3 forward{0, 0, -1};
    Vec3 up{0, 1, 0};
};

using Follow = std::function<std::optional<Pose>()>;
using Occluder = std::function<float(Vec3 listener, Vec3 source)>;

enum class Lost : std::uint8_t { Stop, Stay };

struct Attachment {
    Vec3 offset;
    bool rotate = true;
    Lost lost = Lost::Stop;
    float fade = 0.1f;
    float smoothing = 0.05f;
    float teleport = 1000.0f;
};

Emitter worldEmitter(float minDistance = 1.0f, float maxDistance = 10000.0f);
Pose poseOf(const Mat4 &world);
Vec3 local(const Pose &pose, Vec3 offset);
Follow fixed(Pose pose);
Emitter alongPath(const Emitter &emitter, std::span<const Vec3> world, Vec3 listener);

class Space {
public:
    explicit Space(Mixer &mixer);

    void attach(VoiceId voice, Follow follow, const Emitter &emitter = worldEmitter(), const Attachment &attachment = {});
    void place(VoiceId voice, Vec3 position, const Emitter &emitter = worldEmitter());
    void detach(VoiceId voice);
    void setShape(VoiceId voice, Shape shape, Vec3 u, Vec3 v = {});
    void setPath(VoiceId voice, std::vector<Vec3> points);
    void setEmitter(VoiceId voice, const Emitter &emitter);
    void occlude(VoiceId voice, float occlusion);

    void listen(Follow follow, float smoothing = 0.05f);
    void listenAt(const Listener &listener);
    void setOcclusion(Occluder occluder, float smoothing = 0.08f);

    void update(double seconds);

    bool attached(VoiceId voice) const;
    bool following(VoiceId voice) const;
    std::size_t size() const { return items_.size(); }
    const Listener &listener() const { return listener_; }
    std::optional<Emitter> emitter(VoiceId voice) const;
    Mixer &mixer() const { return mixer_; }

private:
    struct Item {
        VoiceId voice = 0;
        Follow follow;
        Emitter emitter;
        Attachment attachment;
        std::vector<Vec3> path;
        Pose pose;
        bool following = true;
        bool moved = false;
        Vec3 velocity;
        float occlusion = 0;
        Emitter sent;
    };

    Item *find(VoiceId voice);
    const Item *find(VoiceId voice) const;
    Emitter shaped(const Item &item) const;

    Mixer &mixer_;
    std::vector<Item> items_;
    Follow listenFollow_;
    float listenSmoothing_ = 0.05f;
    bool listenMoved_ = false;
    Vec3 listenLast_;
    Listener listener_;
    Occluder occluder_;
    float occlusionSmoothing_ = 0.08f;
};

}
