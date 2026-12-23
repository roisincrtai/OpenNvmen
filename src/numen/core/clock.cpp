#include "clock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace numen {

std::int64_t Clock::nanoseconds() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double Clock::seconds() { return double(nanoseconds()) / double(kNanosecondsPerSecond); }

std::int64_t Clock::resolution() {
    using Period = std::chrono::steady_clock::period;
    std::int64_t tick = std::int64_t(Period::num) * kNanosecondsPerSecond / std::int64_t(Period::den);
    return std::max<std::int64_t>(1, tick);
}

Stopwatch::Stopwatch() : start_(Clock::nanoseconds()) {}

void Stopwatch::restart() { start_ = Clock::nanoseconds(); }

std::int64_t Stopwatch::nanoseconds() const { return Clock::nanoseconds() - start_; }

double Stopwatch::seconds() const { return double(nanoseconds()) / double(kNanosecondsPerSecond); }

double Stopwatch::milliseconds() const { return double(nanoseconds()) / 1e6; }

namespace {

std::int64_t toNanoseconds(double seconds) {
    if (!(seconds > 0)) return 0;
    double ns = seconds * double(kNanosecondsPerSecond);
    if (ns > 9.0e18) return std::int64_t(9'000'000'000'000'000'000);
    return std::int64_t(std::llround(ns));
}

}

GameClock::GameClock(double stepSeconds, int maxStepsPerFrame) : step_(1), maxSteps_(1) {
    setStep(stepSeconds);
    setMaxSteps(maxStepsPerFrame);
}

void GameClock::setStep(double stepSeconds) { step_ = std::max<std::int64_t>(1, toNanoseconds(stepSeconds)); }

void GameClock::setMaxSteps(int steps) { maxSteps_ = std::max(1, steps); }

void GameClock::setScale(double scale) { scale_ = std::isfinite(scale) && scale > 0 ? scale : 0.0; }

void GameClock::setPaused(bool paused) { paused_ = paused; }

void GameClock::stepOnce() { ++queuedSteps_; }

int GameClock::advance(double realSeconds) { return advanceNanoseconds(toNanoseconds(realSeconds)); }

int GameClock::advanceToNow() {
    std::int64_t now = Clock::nanoseconds();
    std::int64_t delta = last_ < 0 ? 0 : now - last_;
    last_ = now;
    return advanceNanoseconds(delta);
}

int GameClock::advanceNanoseconds(std::int64_t realNanoseconds) {
    ++frames_;
    int steps = 0;
    if (paused_) {
        steps = std::min(queuedSteps_, maxSteps_);
        queuedSteps_ -= steps;
        ticks_ += std::uint64_t(steps);
        return steps;
    }
    if (realNanoseconds > 0 && scale_ > 0) {
        double scaled = double(realNanoseconds) * scale_ + carry_;
        double whole = std::floor(scaled);
        carry_ = scaled - whole;
        accumulator_ += std::int64_t(std::min(whole, 9.0e18));
    }
    std::int64_t available = accumulator_ / step_;
    std::int64_t limit = maxSteps_;
    if (available > limit) {
        dropped_ += (available - limit) * step_;
        accumulator_ -= (available - limit) * step_;
        available = limit;
    }
    accumulator_ -= available * step_;
    steps = int(available);
    int queued = std::min(queuedSteps_, maxSteps_ - steps);
    queuedSteps_ -= queued;
    steps += queued;
    ticks_ += std::uint64_t(steps);
    return steps;
}

double GameClock::alpha() const { return std::clamp(double(accumulator_) / double(step_), 0.0, 1.0); }

double GameClock::simulatedSeconds() const {
    return double(ticks_) * double(step_) / double(kNanosecondsPerSecond);
}

void GameClock::reset() {
    accumulator_ = 0;
    dropped_ = 0;
    ticks_ = 0;
    frames_ = 0;
    carry_ = 0;
    queuedSteps_ = 0;
    last_ = -1;
}

}
