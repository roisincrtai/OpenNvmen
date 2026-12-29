#pragma once

#include "audio/generator.hpp"
#include "score.hpp"

#include <memory>

namespace starfarer {

inline constexpr int kDrives = 6;
inline constexpr int kStones = 8;
inline constexpr float kMetres = 0.1f;

struct State;

class Motion {
public:
    Motion();

    std::shared_ptr<nvmen::audio::Generator> drive(int set, int index) const;
    std::shared_ptr<nvmen::audio::Generator> stone(int slot) const;

    void setDrive(int set, int index, float throttle, float aft, float metres, float level) const;
    void setStone(int slot, float size, float speed, float metres, float level) const;

private:
    std::shared_ptr<State> state_;
};

Samples bolt(float x, float y, float z, std::uint32_t seed);
float boltDelay(float x, float y, float z);

}
