#pragma once

#include "collision.hpp"
#include "sprites.hpp"

#include <cstddef>
#include <vector>

namespace numen::effects {

struct MergerLook {
    float starPixels = 2.4f;
    float reference = 60000;
    float minimumPixels = 1.3f;
    float maximumPixels = 7;
    float brightness = 0.5f;
    float coreBoost = 1.6f;
    float burstBoost = 3;
    Vec3 oldColour{1.0f, 0.8f, 0.55f};
    Vec3 youngColour{0.55f, 0.72f, 1.0f};
    Vec3 burstColour{1.0f, 0.42f, 0.72f};
    Vec3 secondTint{0.9f, 0.96f, 1.1f};
};

struct Projected {
    Vec2 ndc;
    float depth = 0;
    bool visible = false;
};

Projected project(const Mat4 &viewProjection, Vec3 point);

class Merger {
public:
    Merger() = default;
    Merger(const Encounter &encounter, int stars);

    void advanceTo(float time);
    float time() const { return static_cast<float>(steps_) * orbit_.step; }
    int steps() const { return steps_; }
    std::size_t stars() const { return stars_.size(); }
    Vec3 star(std::size_t i) const { return stars_[i].position; }
    int galaxy(std::size_t i) const { return stars_[i].galaxy; }
    Vec3 core(int which, float time) const;
    float separation(float time) const;
    float duration() const { return encounter_.duration; }
    float period() const { return encounter_.period; }
    std::size_t loose(float reach) const;
    std::size_t splat(render::SpriteBatch &batch, const render::Atlas &atlas, int frame, const Mat4 &viewProjection, float width, float height,
                      const MergerLook &look) const;

private:
    Encounter encounter_;
    Orbit orbit_;
    std::vector<StarState> stars_;
    std::vector<Vec3> pulls_;
    std::vector<float> tones_;
    int steps_ = 0;
};

}
