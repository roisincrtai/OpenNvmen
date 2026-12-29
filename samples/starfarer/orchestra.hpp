#pragma once

#include "audio/generator.hpp"

#include <memory>

namespace starfarer {

class Sheet;

struct Seat {
    float x = 0, y = 0, z = 0;
    float level = 1;
    float near = 7;
};

struct Hall {
    float x = 0, y = 6, z = -4;
    float inner = 60, outer = 900;
    float size = 2.7f, decay = 5.6f, wet = 0.6f;
    float damping = 0.16f, preDelay = 0.04f, diffusion = 0.72f, drift = 0.0007f, lowCut = 210;
    float halfX = 27, halfY = 18, halfZ = 27;
    float reflectivity = 0.36f, send = 0.5f;
    float threshold = -12, ratio = 2, attack = 0.03f, release = 0.25f, makeup = 3;
    float ceiling = 1.5f;
};

inline constexpr Hall kHall;

class Orchestra {
public:
    explicit Orchestra(int workers = 3, double startSeconds = 0);
    Orchestra(std::shared_ptr<const Sheet> sheet, int workers, double startSeconds);

    int tracks() const;
    std::shared_ptr<nvmen::audio::Generator> player(int track) const;
    Seat seatOf(int track) const;
    Seat seatAt(int track, double seconds) const;
    static bool wanders(int track);
    const char *nameOf(int track) const;

    bool ready() const;
    void follow(double songSeconds, bool playing);
    double position() const;
    float loadOf() const;
    int late() const;

    void perform(int track, float *mono, int frames);
    void jump(double songSeconds);

    struct State;

private:
    std::shared_ptr<State> state_;
    std::shared_ptr<void> life_;
};

}
