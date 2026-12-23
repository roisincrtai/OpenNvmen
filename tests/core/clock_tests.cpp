#include "../check.hpp"
#include "clock.hpp"

#include <cmath>
#include <format>
#include <thread>

using namespace numen;
using numen::testing::check;

namespace {

void clocks() {
    std::int64_t a = Clock::nanoseconds();
    std::int64_t b = Clock::nanoseconds();
    check(b >= a, "the clock never goes back");
    check(Clock::resolution() >= 1 && Clock::resolution() <= 1000, "the clock is finer than a microsecond");
    Stopwatch watch;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    double ms = watch.milliseconds();
    check(ms >= 19 && ms < 1000, std::format("a stopwatch measures a sleep ({:.2f} ms)", ms));
    watch.restart();
    check(watch.seconds() < 0.5, "restart starts again");
    bool monotonic = true;
    std::int64_t last = Clock::nanoseconds();
    for (int i = 0; i < 100000; ++i) {
        std::int64_t now = Clock::nanoseconds();
        if (now < last) monotonic = false;
        last = now;
    }
    check(monotonic, "100000 readings never go back");
}

void fixedSteps() {
    GameClock clock(1.0 / 60.0, 5);
    check(clock.stepNanoseconds() == 16666667, "a 60 Hz step");
    check(clock.advance(1.0 / 60.0) == 1 && clock.ticks() == 1, "one frame of time gives one step");
    check(clock.advanceNanoseconds(8333333) == 0 && std::fabs(clock.alpha() - 0.5) < 1e-6, "half a step gives no step and alpha one half");
    check(clock.advanceNanoseconds(8333334) == 1 && clock.alpha() == 0, "the other half gives a step");
    check(clock.advance(10.0 / 60.0) == 5, "a long frame is limited to the most steps");
    check(clock.droppedNanoseconds() > 0 && clock.alpha() < 1, "the excess time is dropped, not carried");
    check(clock.advance(-1.0) == 0, "negative time gives nothing");

    GameClock exact(0.01, 1000);
    int total = 0;
    for (int i = 0; i < 100000; ++i) total += exact.advanceNanoseconds(1'000'000);
    check(total == 10000 && exact.ticks() == 10000, "a million milliseconds give exactly ten thousand 10 ms steps");
    check(std::fabs(exact.simulatedSeconds() - 100.0) < 1e-9, "simulated time is exact");

    GameClock odd(1.0 / 60.0, 1000);
    int steps = 0;
    for (int i = 0; i < 6000; ++i) steps += odd.advance(1.0 / 144.0);
    check(std::abs(steps - 2500) <= 1, std::format("144 Hz frames give the right steps over time ({})", steps));

    GameClock scaled(0.01, 100);
    scaled.setScale(0.5);
    check(scaled.advance(0.1) == 5, "half speed gives half the steps");
    scaled.setScale(2.0);
    check(scaled.advance(0.1) == 20, "double speed gives twice the steps");
    scaled.setScale(-3);
    check(scaled.scale() == 0 && scaled.advance(1.0) == 0, "a negative scale stops time");
    GameClock fractional(1e-6, 100);
    fractional.setScale(0.1);
    int fractionalSteps = 0;
    for (int i = 0; i < 1000000; ++i) fractionalSteps += fractional.advanceNanoseconds(9);
    check(fractionalSteps == 900, std::format("a tenth of the speed loses no time to rounding ({})", fractionalSteps));

    GameClock paused(0.01, 4);
    paused.setPaused(true);
    check(paused.advance(1.0) == 0, "a paused clock does not step");
    paused.stepOnce();
    paused.stepOnce();
    check(paused.advance(1.0) == 2 && paused.ticks() == 2, "single steps run while paused");
    paused.setPaused(false);
    paused.stepOnce();
    check(paused.advance(0.0) == 1, "a single step also runs when not paused");
    paused.reset();
    check(paused.ticks() == 0 && paused.frames() == 0, "reset");

    GameClock interpolation(1.0, 4);
    interpolation.advance(0.25);
    check(std::fabs(interpolation.interpolate(10.0f, 20.0f) - 12.5f) < 1e-5f, "interpolation follows alpha");

    GameClock live(1.0 / 1000.0, 100);
    live.advanceToNow();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    int liveSteps = live.advanceToNow();
    check(liveSteps >= 9 && liveSteps <= 100, std::format("the clock follows real time ({} steps)", liveSteps));
}

}

int main() {
    clocks();
    fixedSteps();
    return numen::testing::finish("clock");
}
