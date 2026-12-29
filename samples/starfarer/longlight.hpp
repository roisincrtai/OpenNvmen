#pragma once

#include "score.hpp"

#include <vector>

namespace starfarer {

enum class Track {
    Violins, SecondViolins, Violas, Cellos, Basses, Horns, Brass, Sopranos, Altos, Men, SoloVoice, SoloCello, Piano, Harp, DrumsLeft, DrumsRight, Timpani, High, Bells, OrganLeft,
    OrganRight, PulseLeft, PulseRight, Deep, Metal
};

inline constexpr int kTracks = 25;

enum class Stroke { None, Tremolo, Taiko, Colossus, Snare, Shime, Rise, Tamtam, Braam };

struct Event {
    float start = 0;
    float length = 1;
    float pitch = 60;
    float level = 1;
    int vowel = 2;
    Stroke stroke = Stroke::None;
};

int lanesOf(Track track);
std::vector<Event> written(int section, Track track, int lane);
float forceAt(double seconds);
const char *movementOf(int place);

}
