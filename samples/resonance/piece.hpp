#pragma once

#include "instruments.hpp"
#include "plan.hpp"

#include "audio/mixer.hpp"
#include "math.hpp"

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace resonance {

using numen::Vec3;
using numen::audio::Bus;

inline constexpr double kBar = 8.0 / 3.0;
inline constexpr double kBeat = kBar / 4.0;
inline constexpr double kStepTime = kBar / 16.0;
inline constexpr int kMovements = 8;
inline constexpr int kDrums = 8;
inline constexpr int kBells = 5;
inline constexpr int kBowls = 8;
inline constexpr int kCensers = 2;
inline constexpr int kTongues = 64;
inline constexpr float kDrumRing = 13.0f;
inline constexpr float kTroughRing = 16.5f;
inline constexpr float kCrownRing = 25.0f;
inline constexpr float kPivot = 33.4f;
inline constexpr float kRope = 28.31f;
inline constexpr float kSwing = 0.56f;
inline constexpr float kHead = 2.35f;

enum class Mover { None, Breath, Whisper, Trough, Crown, CenserA, CenserB, Riser, Flight, Orbit, GaleLeft, GaleRight };

struct Hit {
    double at = 0;
    float force = 1;
};

struct Drop {
    double at = 0;
    Vec3 place;
};

struct Cue {
    double heard = 0;
    int sound = 0;
    Bus bus = Bus::Effects;
    float volume = 1;
    float pitch = 1;
    Vec3 place;
    float near = 10;
    float roll = 1;
    float send = 0;
    float spread = 0;
    float air = 0.4f;
    Mover mover = Mover::None;
    double length = 0;
    float fadeIn = 0;
    float fadeOut = 0;
    bool travels = true;
    double emitted = 0;
};

struct Recipe {
    std::string name;
    std::function<Samples()> make;
    bool loop = false;
    double wanted = 1e9;
};

Vec3 ringAt(float radius, float height, float turn);
Vec3 drumPlace(int drum);
Vec3 bellPlace(int bell);
Vec3 bowlPlace(int bowl);
float censerAngle(int censer, double time);
Vec3 censerPlace(int censer, double time);
Vec3 moverPlace(Mover mover, double time);
float troughTurn(double time);
float crownTurn(double time);
float snuffTurn(double time);
double movementStart(int movement);
double pieceLength();
float blaze(double time);
float downpour(double time);

bool outside(double time);
std::vector<std::pair<double, double>> indoors(double from, double to);


struct Piece {
    std::vector<Recipe> recipes;
    std::vector<Cue> cues;
    std::vector<Hit> drums[kDrums];
    std::vector<Hit> bells[kBells];
    std::vector<Drop> drops;
    std::vector<Hit> flashes;
    std::vector<int> drumSounds[kDrums];
    int bellSounds[kBells]{};
    int dropSounds = 0;
    int tickSound = 0;
    std::vector<Cue> herald;

    Piece();

private:
    int add(std::string name, std::function<Samples()> make, bool loop = false);
    Cue &cue(double heard, int sound, Vec3 place, float volume, float near, Bus bus = Bus::Effects);
    void strike(double at, int drum, float force);
    void toll(double at, int bell, float force);
    void announce();
    void water();
    void fire();
    void drumming();
    void censers();
    void bridges();
    void storm();
    void eye();
    void triumph();
    void skyfall();
    void grace();
};

}
