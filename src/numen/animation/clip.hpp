#pragma once

#include "animation/skeleton.hpp"
#include "math.hpp"

#include <string>
#include <vector>

namespace numen::animation {

enum class Interpolation { Step, Linear, CubicSpline };

template <class T> struct Keys {
    Interpolation interpolation = Interpolation::Linear;
    std::vector<float> times;
    std::vector<T> values;

    bool empty() const { return times.empty(); }
    float end() const { return times.empty() ? 0 : times.back(); }
};

Vec3 sample(const Keys<Vec3> &keys, float time);
Quat sample(const Keys<Quat> &keys, float time);
float sample(const Keys<float> &keys, float time);

struct WeightKeys {
    Interpolation interpolation = Interpolation::Linear;
    std::size_t targets = 0;
    std::vector<float> times;
    std::vector<float> values;

    bool empty() const { return times.empty() || targets == 0; }
};

void sample(const WeightKeys &keys, float time, std::vector<float> &weights);

struct JointTrack {
    int joint = -1;
    Keys<Vec3> translation;
    Keys<Quat> rotation;
    Keys<Vec3> scale;
};

struct ClipEvent {
    float time = 0;
    std::string name;
};

struct Clip {
    std::string name;
    float duration = 0;
    std::vector<JointTrack> tracks;
    WeightKeys weights;
    std::vector<ClipEvent> events;

    void fitDuration();
    const JointTrack *track(int joint) const;
};

float clipTime(const Clip &clip, float time, bool loop);
void sampleClip(const Clip &clip, float time, bool loop, Pose &pose);
void sampleWeights(const Clip &clip, float time, bool loop, std::vector<float> &weights);
void clipEvents(const Clip &clip, float from, float to, bool loop, std::vector<const ClipEvent *> &out);

struct RootMotion {
    Vec3 translation;
    Quat rotation;
};

RootMotion rootMotion(const Clip &clip, int rootJoint, float from, float to, bool loop);
void stripRootMotion(const Clip &clip, int rootJoint, Pose &pose, bool keepVertical = true);

}
