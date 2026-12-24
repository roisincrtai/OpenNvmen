#pragma once

#include <cstdint>

namespace numen {

constexpr std::int64_t kNanosecondsPerSecond = 1'000'000'000;

struct Clock {
    static std::int64_t nanoseconds();
    static double seconds();
    static std::int64_t resolution();
};

class Stopwatch {
public:
    Stopwatch();
    void restart();
    std::int64_t nanoseconds() const;
    double seconds() const;
    double milliseconds() const;

private:
    std::int64_t start_;
};

class GameClock {
public:
    explicit GameClock(double stepSeconds = 1.0 / 60.0, int maxStepsPerFrame = 8);

    int advance(double realSeconds);
    int advanceNanoseconds(std::int64_t realNanoseconds);
    int advanceToNow();

    void setPaused(bool paused);
    bool paused() const { return paused_; }
    void stepOnce();

    void setScale(double scale);
    double scale() const { return scale_; }

    void setStep(double stepSeconds);
    double stepSeconds() const { return double(step_) / double(kNanosecondsPerSecond); }
    std::int64_t stepNanoseconds() const { return step_; }
    void setMaxSteps(int steps);
    int maxSteps() const { return maxSteps_; }

    double alpha() const;
    std::uint64_t ticks() const { return ticks_; }
    std::uint64_t frames() const { return frames_; }
    double simulatedSeconds() const;
    std::int64_t simulatedNanoseconds() const { return std::int64_t(ticks_) * step_; }
    std::int64_t droppedNanoseconds() const { return dropped_; }
    std::int64_t pendingNanoseconds() const { return accumulator_; }

    template <class T>
    T interpolate(const T &previous, const T &current) const {
        float t = float(alpha());
        return previous + (current - previous) * t;
    }

    void reset();

private:
    std::int64_t step_;
    int maxSteps_;
    double scale_ = 1.0;
    double carry_ = 0.0;
    bool paused_ = false;
    int queuedSteps_ = 0;
    std::int64_t accumulator_ = 0;
    std::int64_t dropped_ = 0;
    std::uint64_t ticks_ = 0;
    std::uint64_t frames_ = 0;
    std::int64_t last_ = -1;
};

}
