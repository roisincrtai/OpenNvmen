#pragma once

#include "plan.hpp"

#include "math.hpp"

#include <memory>
#include <string>
#include <vector>

namespace resonance {

using Words = std::vector<std::string>;

class Show {
public:
    Show();

    bool start();
    void stop();
    float prepared() const;
    std::string error() const;

    void play(double from);
    void jump(int movement);
    void pause(bool on);
    bool paused() const;
    bool playing() const;
    double time() const;
    int movement() const;
    void setLatency(double seconds);
    void setHead(float yaw, float pitch);
    void setHeadphones(bool on);
    bool headphones() const;

    void hitDrum(int drum);
    void hitBell(int bell);
    float drumMotion(int drum) const;
    float drumGlow(int drum) const;
    float drumArm(int drum) const;
    float bellMotion(int bell) const;
    float bowlFlame(int bowl) const;
    float troughFlame(int tongue) const;
    float crownFlame(int tongue) const;
    float censerFlame(int censer) const;
    float flash() const;
    int flashCount() const;
    float rain() const;
    bool outside() const;
    bool ready() const;
    void tick(int count) const;
    bool heralded() const;
    void setOpening(int stage) const;
    void herald() const;
    int dropCount() const;
    numen::Vec3 dropPlace(int index) const;
    double dropTime(int index) const;
    float loudness() const;
    void record(double seconds) const;
    int recorded(float *samples, int frames) const;
    double recordedFor() const;

    std::string answer(const Words &words);
    std::string command(const Words &words);

private:
    struct State;
    std::shared_ptr<State> state_;
};

int drums();
int bells();
int bowls();
int tongues();
numen::Vec3 drumAt(int drum);
numen::Vec3 bellAt(int bell);
numen::Vec3 bowlAt(int bowl);
float censerTilt(int censer, double time);
numen::Vec3 censerAt(int censer, double time);
float pivotHeight();
float headHeight();

std::vector<float> perform(double from, double to, bool headphones, float yaw);
std::vector<float> performHerald();
double barAt(double index);
bool outside(double time);
int tripAt(double time);
Place tripPlace(int trip);
double tripFrom(int trip);
double tripTo(int trip);
double showLength();
const char *placeName(int trip);

}
