#pragma once

#include "sheet.hpp"

#include <array>
#include <memory>
#include <vector>

namespace starfarer {

struct Text {
    const char *chords;
    const char *tune;
    bool major = false;
};

enum Lead { First = 1, Second = 2, Cello = 4, Horn = 8, Choir = 16, Voice = 32, SoloString = 64, Keys = 128, Trumpet = 256, Wind = 512, Flute = 1024, Fiddle = 2048 };

struct Cue {
    int page, other;
    float force;
    int lead;
    int strings;
    int choir;
    float organ;
    int pulse, drums, harp, keys;
    bool bells;
    int horns, brass;
    bool braam, tamtam;
    int relay = 0;
    bool drive = false;
    float lift = 0;
};

struct Scene {
    std::array<Cue, 2> cues;
    float breath = kSectionBeats;
    bool knell = false;
};

struct Setting {
    int scene;
    int key;
    bool other = false;
};

struct Hush {
    int section;
    float from, to;
};

struct Composition {
    double tempo = 76;
    std::vector<Text> texts;
    std::vector<Scene> scenes;
    std::vector<Setting> settings;
    std::vector<Hush> hushes;
    bool tender = false;
};

std::shared_ptr<const Sheet> arranged(const Composition &composition);

}
