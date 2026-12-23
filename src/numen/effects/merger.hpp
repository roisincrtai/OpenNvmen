#pragma once

#include "collision.hpp"
#include "sprites.hpp"

#include <cstddef>
#include <memory>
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
    Merger();
    Merger(const Encounter &encounter, int stars);

    void advanceTo(float time);
    float time() const;
    int steps() const;
    std::size_t stars() const;
    Vec3 star(std::size_t i) const;
    int galaxy(std::size_t i) const;
    Vec3 core(int which, float time) const;
    float separation(float time) const;
    float duration() const;
    float period() const;
    std::size_t loose(float reach) const;
    std::size_t splat(render::SpriteBatch &batch, const render::Atlas &atlas, int frame, const Mat4 &viewProjection, float width, float height,
                      const MergerLook &look) const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

}
