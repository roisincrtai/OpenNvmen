#pragma once

#include "sounds.hpp"

#include <cstdint>
#include <vector>

namespace numen::audio {

enum class Instrument { Lead, Bass, Pad, Pluck, Bell, Kick, Snare, Hat, Drum, Organ };

struct Note {
    float beat = 0;
    float length = 1;
    int pitch = 60;
    float velocity = 0.8f;
};

struct Track {
    Instrument instrument = Instrument::Lead;
    float volume = 0.5f;
    std::vector<Note> notes;
};

struct Song {
    float tempo = 120;
    int beats = 32;
    std::vector<Track> tracks;
};

enum class Style { Adventure, Calm, Space, Desert, Action, Victory, Night };

struct Mood {
    Style style = Style::Adventure;
    int root = 57;
    bool minor = false;
    float tempo = 120;
    int bars = 8;
    float energy = 0.6f;
    std::uint32_t seed = 1;
};

float frequency(int pitch);
std::vector<int> scale(int root, bool minor, Style style);
Song compose(const Mood &mood);
Samples render(const Song &song, int sampleRate);
Samples instrument(Instrument instrument, int pitch, float seconds, float velocity, int sampleRate, std::uint32_t seed);
float seconds(const Song &song);

}
