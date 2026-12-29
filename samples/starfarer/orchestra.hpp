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

class Orchestra {
public:
    explicit Orchestra(int workers = 3, double startSeconds = 0);
    Orchestra(std::shared_ptr<const Sheet> sheet, int workers, double startSeconds);

    int tracks() const;
    std::shared_ptr<nvmen::audio::Generator> player(int track) const;
    Seat seatOf(int track) const;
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
