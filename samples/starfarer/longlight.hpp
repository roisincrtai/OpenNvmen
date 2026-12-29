#pragma once

#include "score.hpp"

#include <vector>

namespace starfarer {

enum class Track {
    ViolinsFront, ViolinsMiddle, ViolinsBack, SecondsFront, SecondsBack, ViolasFront, ViolasBack, CellosFront, CellosBack, BassesFront, BassesBack,
    HornOne, HornTwo, HornThree, HornFour, TrumpetOne, TrumpetTwo, TrumpetThree, TromboneOne, TromboneTwo, BassTrombone, Tuba,
    Flutes, Oboe, Clarinets, Bassoons,
    SopranosLeft, SopranosRight, AltosLeft, AltosRight, TenorsLeft, TenorsRight, BassVoicesLeft, BassVoicesRight, FarChoir,
    SoloVoice, SoloViolin, SoloCello,
    Piano, Harp, Celesta, TubularBells, OrganLeft, OrganRight, OrganPedal,
    Timpani, DrumFrontLeft, DrumFrontRight, DrumRearLeft, DrumRearRight, BassDrum, SideDrum, Cymbals, Tamtam,
    PulseLeft, PulseCentre, PulseRight, Deep, Braam, Rise
};

inline constexpr int kTracks = 60;

enum class Stroke { None, Tremolo, Trill, Taiko, Colossus, BassDrum, Snare, Shime, Roll, Crash, Tamtam, Braam, Rise };
enum class Consonant { None, Hum, Tongue, Bite };

struct Event {
    float start = 0;
    float length = 1;
    float pitch = 60;
    float level = 1;
    int vowel = 2;
    Stroke stroke = Stroke::None;
    Consonant consonant = Consonant::None;
};

int lanesOf(Track track);
bool struck(Track track);
std::vector<Event> written(int section, Track track, int lane);
float forceAt(double seconds);
const char *movementOf(int place);

}
