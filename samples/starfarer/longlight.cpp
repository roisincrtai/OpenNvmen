#include "longlight.hpp"

#include "arranger.hpp"
#include "orchestra.hpp"

#include <array>

namespace starfarer {

namespace {

constexpr std::array<Text, 20> kTexts{{
    {"Dm Dm/C Bb F/A Gm Dm/F Gm/Bb Asus4|A",
     "A4:1 D5:2 E5:1 F5:3 E5:1 D5:3 C5:1 C5:2 A4:2 Bb4:1 D5:2 C5:1 A4:3 F4:1 G4:1 Bb4:2 D5:1 D5:2 C#5:2"},
    {"Dm9 Bbmaj7 F C/E Dm Bbmaj7 Gm7 A",
     "F5:3 E5:1 D5:2 A5:2 A5:1.5 G5:.5 F5:1 C5:1 G5:3 E5:1 F5:1 E5:1 D5:1 A4:1 D5:3 C5:1 Bb4:1 D5:1 F5:1 G5:1 E5:3 C#5:1"},
    {"D A/C# Bm F#m G D/F# Em7 Asus4|A",
     "F#5:2 D5:1 A4:1 E5:3 A4:1 D5:1.5 E5:.5 F#5:1 B5:1 A5:3 F#5:1 G5:2 B4:1 D5:1 A5:1 F#5:2 D5:1 E5:1 G5:2 F#5:1 E5:3 C#5:1", true},
    {"G A Bm Bm/A G A D D",
     "B4:1 D5:2 G5:1 A5:3 E5:1 F#5:1.5 E5:.5 D5:1 F#5:1 B5:3 A5:1 G5:1 A5:1 B5:1 D6:1 C#6:2 A5:1 E5:1 F#5:1 A5:3 D6:4", true},
    {"Dm Dm Bb/D Bb/D Gm/D Gm/D A/C# A",
     "D5:1.5 D5:.5 A5:2 A5:1 G5:1 F5:1 E5:1 F5:1.5 F5:.5 Bb5:2 Bb5:1 A5:1 F5:2 G5:1.5 G5:.5 D6:2 D6:1 C6:1 Bb5:1 G5:1 A5:2 E5:2 E5:1 A5:1 C#6:2"},
    {"Dm F Gm Bb Dm F Eb A",
     "D5:1.5 C5:.5 A4:2 C5:1.5 A4:.5 F4:2 Bb4:1 A4:1 G4:1 Bb4:1 D5:3 F5:1 A5:1.5 G5:.5 F5:1 D5:1 C5:2 F5:2 G5:2 Bb4:1 Eb5:1 E5:2 C#5:2"},
    {"D Dmaj7/C# G/B G D/F# G Em7 A",
     "A4:1 F#5:2 E5:1 D5:1 C#5:2 A4:1 B4:1 D5:2 G4:1 B4:3 A4:1 A4:1 F#5:2 A5:1 G5:1 D5:2 B4:1 G4:1 B4:1 E5:2 C#5:3 A4:1", true},
    {"Dmaj7 E/D Dmaj7 E/D Bm7 Gmaj7 Em9 A",
     "F#5:4 G#5:3 E5:1 A5:4 B5:3 G#5:1 F#5:3 D5:1 D5:2 F#5:2 G5:1 F#5:1 E5:1 B4:1 C#5:4", true},
    {"Bb C Am Dm Bb C F F/E",
     "D5:2 F5:2 E5:1 D5:1 C5:1 G5:1 E5:3 C5:1 D5:1 F5:1 A5:2 Bb5:1 A5:1 F5:1 D5:1 E5:1 G5:2 C5:1 A5:3 G5:1 F5:3 C5:1"},
    {"Bb C A/C# Dm Gm7 C Fmaj7 A",
     "F5:1 D5:1 F5:2 G5:1 E5:1 G5:2 A5:3 G5:.5 E5:.5 F5:2 D5:1 A4:1 Bb4:1 D5:1 G5:2 E5:1 C5:1 G5:1 Bb5:1 A5:3 E5:1 C#5:2 E5:2"},
    {"F C/E Dm Bb F/A Gm7 Csus4|C F",
     "A4:2 C5:1 F5:1 E5:2 G4:1 C5:1 D5:1 F5:1 A4:2 Bb4:2 D5:2 C5:2 A4:1 F5:1 D5:1 Bb4:1 G4:1 F5:1 F5:2 E5:2 F5:4"},
    {"Dm Bb F C Dm Bb Gm|C A",
     "D5:1 A4:1 D5:1 F5:1 F5:3 D5:1 C5:1 F5:1 A5:2 G5:3 E5:1 F5:1 D5:1 F5:1 A5:1 Bb5:3 A5:1 G5:1 Bb5:1 G5:1 E5:1 A5:2 E5:1 C#5:1"},
    {"Dm F#m Dm F#m Bb Dm/A Gm A",
     "F5:4 C#5:3 A4:1 D5:2 F5:2 A5:3 F#5:1 D5:2 F5:1 Bb5:1 A5:3 F5:1 G5:1 D5:1 Bb4:2 C#5:4"},
    {"Bb F/A Gm F Eb Bb/D C Asus4|A",
     "D5:2 Bb4:1 F5:1 C5:3 A4:1 Bb4:1 D5:1 G5:2 F5:2 A5:2 G5:2 Eb5:1 Bb5:1 F5:2 D5:1 F5:1 G5:1 E5:1 C5:1 E5:1 D5:2 C#5:2"},
    {"D G/D D A/C# Bm G D/A A",
     "A4:1 D5:2 F#5:1 G5:3 B4:1 F#5:2 A5:2 E5:3 C#5:1 D5:1 F#5:1 B5:2 B5:1 A5:1 G5:1 D5:1 F#5:2 A5:1 F#5:1 E5:4", true},
    {"G D/F# Em7 D/A G A D D",
     "B4:1 D5:1 G5:2 F#5:2 D5:2 E5:1 G5:1 B5:2 A5:2 F#5:2 G5:1 B5:1 A5:1 G5:1 E5:2 C#5:2 D5:4 D5:4", true},
    {"Dm Am/C Bb F/A Gm Dm/F Asus4 A",
     "D5:2 F5:2 E5:3 C5:1 D5:2 F5:1 D5:1 C5:4 Bb4:2 D5:2 A4:2 F5:2 E5:2 D5:2 C#5:4"},
    {"Dm A/C# F/C G/B Bb Dm/A Gm A",
     "A5:3 F5:1 E5:3 C#5:1 F5:2 A5:1 G5:1 D5:2 G5:2 F5:3 D5:1 F5:2 E5:1 D5:1 Bb5:2 A5:1 G5:1 E5:2 C#5:2"},
    {"D A/C# Bm G D/F# G Em7 A",
     "F#5:3 E5:1 E5:2 C#5:1 A4:1 D5:2 F#5:2 B5:3 A5:1 A5:2 F#5:1 D5:1 G5:2 B5:2 B5:1 A5:1 G5:1 E5:1 C#5:2 E5:2", true},
    {"Dm Bb F C Gm Dm/F Eb A",
     "D5:1.5 E5:.5 F5:2 F5:1.5 G5:.5 Bb5:2 A5:3 F5:1 G5:2 E5:1 C5:1 Bb5:2 D6:2 D6:1 A5:2 F5:1 G5:1.5 Bb5:.5 Eb5:2 E5:1 A5:1 C#6:2"},
}};

enum Mood { Dawn, Farewell, Flight, Wonder, Giant, Elegy, Tempest, Cathedral, Void, Ascent, Triumph, Nocturne, March, Lament, Homecoming, Vigil, Requiem, Apotheosis };

constexpr std::array<std::array<Cue, 2>, 18> kScenes{{
    {{{6, 18, 0.50f, SoloString | Flute, 2, 1, 0.25f, 16, 1, 1, 0, true, 1, 0, false, true, Horn | Choir, true, 0}, {2, 14, 0.92f, First | Horn, 2, 3, 0.50f, 16, 4, 1, 0, true, 2, 3, true, true, First | Trumpet | Choir, true, 0}}},
    {{{0, 16, 0.46f, SoloString, 1, 1, 0.20f, 8, 1, 2, 0, false, 1, 0, false, false, First | Cello, false, 0}, {1, 8, 0.86f, First | Second, 2, 3, 0.40f, 16, 4, 1, 0, false, 2, 1, false, true, First | Horn | Choir, true, 0}}},
    {{{11, 4, 0.80f, Horn | Cello, 2, 0, 0.20f, 16, 3, 0, 0, false, 2, 3, true, false, Trumpet | Horn, true, 0}, {5, 19, 0.97f, First | Second | Horn, 2, 3, 0.30f, 16, 6, 0, 0, false, 2, 3, true, true, First | Trumpet | Choir, true, 2}}},
    {{{7, 6, 0.50f, First | Flute, 1, 1, 0.30f, 8, 1, 1, 0, true, 1, 0, false, false, Horn | Choir, false, 0}, {13, 18, 0.88f, First | Second | Choir, 2, 3, 0.50f, 16, 2, 1, 0, true, 2, 1, false, true, First | Trumpet | Horn, true, 0}}},
    {{{4, 17, 0.74f, Cello | Horn, 3, 2, 0.50f, 16, 5, 0, 0, false, 2, 3, true, true, Horn | Trumpet, true, 0}, {12, 19, 0.98f, Choir | First, 2, 3, 0.80f, 16, 4, 0, 0, true, 2, 3, true, true, First | Second | Trumpet | Choir, true, 0}}},
    {{{8, 17, 0.46f, Voice, 1, 1, 0.25f, 8, 1, 1, 0, false, 1, 0, false, false, Cello | SoloString, false, 0}, {9, 1, 0.86f, First | Second | Choir, 2, 3, 0.40f, 16, 2, 1, 0, true, 2, 1, false, true, First | Horn | Choir, true, 0}}},
    {{{5, 4, 0.88f, Horn | Trumpet, 3, 4, 0.30f, 16, 3, 0, 0, false, 2, 3, true, false, Horn | Cello, true, 0}, {11, 19, 1.00f, First | Second | Choir | Horn, 2, 3, 0.50f, 16, 6, 0, 0, false, 2, 3, true, true, First | Trumpet | Choir, true, 2}}},
    {{{10, 16, 0.55f, Choir, 1, 2, 0.80f, 8, 1, 0, 0, true, 1, 1, false, false, Choir | First | Horn, false, 0}, {3, 18, 0.97f, First | Second | Choir, 2, 3, 1.00f, 16, 4, 1, 0, true, 2, 1, false, true, First | Trumpet | Choir, true, 2}}},
    {{{12, 17, 0.36f, Voice, 1, 1, 0.30f, 8, 1, 0, 0, true, 1, 0, true, true, Fiddle | Horn, false, 0}, {0, 8, 0.62f, Second | SoloString, 1, 2, 0.30f, 16, 1, 2, 0, false, 2, 1, false, false, First | Horn | Choir, false, 0}}},
    {{{13, 9, 0.66f, Cello | Second, 2, 1, 0.30f, 16, 2, 1, 0, false, 1, 1, false, false, Horn | First, true, 0}, {3, 15, 0.96f, First | Second | Horn | Choir, 2, 3, 0.70f, 16, 6, 1, 0, true, 2, 3, false, true, First | Trumpet | Choir, true, 2}}},
    {{{2, 3, 0.86f, First | Horn | Second, 2, 2, 0.40f, 16, 4, 1, 0, false, 2, 3, false, true, Trumpet | Horn, true, 0}, {3, 18, 1.00f, First | Second | Choir | Trumpet, 2, 3, 0.90f, 16, 6, 1, 0, true, 2, 3, false, true, First | Horn | Trumpet | Choir, true, 2}}},
    {{{1, 8, 0.46f, Keys, 1, 1, 0.20f, 8, 1, 2, 1, true, 1, 0, false, false, Flute | SoloString | First, false, 0}, {8, 0, 0.72f, First | Wind, 2, 2, 0.30f, 8, 2, 1, 2, false, 2, 1, false, false, Horn | Choir | Second, false, 0}}},
    {{{4, 5, 0.72f, Horn, 3, 4, 0.20f, 16, 3, 0, 0, false, 2, 2, true, false, Trumpet | Horn, true, 0}, {11, 19, 0.96f, First | Second | Trumpet, 2, 4, 0.30f, 16, 6, 0, 0, false, 2, 3, true, true, First | Horn, true, 0}}},
    {{{0, 17, 0.46f, Wind, 1, 1, 0.25f, 8, 1, 2, 0, false, 1, 0, false, false, Cello | Fiddle, false, 0}, {9, 17, 0.90f, First | Second | Cello, 2, 3, 0.50f, 16, 4, 1, 0, false, 2, 1, false, true, First | Horn | Choir, true, 0}}},
    {{{14, 14, 0.94f, First | Second | Choir, 2, 3, 0.60f, 16, 4, 1, 0, true, 2, 3, false, true, First | Trumpet | Choir | Horn, true, 0}, {15, 15, 0.50f, SoloString | Voice, 1, 2, 0.50f, 8, 1, 1, 1, true, 2, 1, false, false, First | Horn | Choir, false, 0}}},
    {{{17, 0, 0.42f, Fiddle, 1, 1, 0.20f, 8, 1, 0, 0, false, 1, 0, false, false, Cello | Horn, false, 0}, {16, 1, 0.70f, Wind, 2, 2, 0.30f, 16, 1, 2, 0, false, 2, 1, false, false, First | Choir, false, 0}}},
    {{{16, 8, 0.46f, Choir, 1, 2, 0.30f, 8, 1, 0, 0, true, 1, 0, false, true, Voice | Cello, false, 0}, {17, 9, 0.86f, Choir | Second, 2, 3, 0.60f, 16, 4, 1, 0, true, 2, 1, false, true, First | Horn | Choir, true, 0}}},
    {{{19, 11, 0.88f, Horn | Trumpet | Cello, 2, 3, 0.40f, 16, 4, 0, 0, false, 2, 3, true, false, First | Trumpet | Horn, true, 0}, {18, 3, 1.00f, First | Second | Choir | Horn, 2, 3, 1.00f, 16, 6, 1, 0, true, 2, 3, true, true, First | Trumpet | Choir | Horn, true, 2}}},
}};

constexpr std::array<Setting, kPlaces> kSettings{{
    {Dawn, 0},             {Nocturne, 0},         {Ascent, 1},          {Triumph, 0},          {March, 0},           {Flight, 0},          {Vigil, 0},           {Giant, 0},
    {Tempest, 1},          {Elegy, -1},           {Wonder, -1},         {Cathedral, 2},        {Nocturne, 2, true},  {Farewell, 0},        {Ascent, -1, true},   {Giant, -2, true},
    {Vigil, 2, true},      {Lament, 0},           {March, 2, true},     {Void, 0},             {Ascent, 0},          {Flight, 1, true},    {Elegy, 0, true},     {Requiem, -1},
    {Triumph, 1, true},    {Flight, -1},          {March, -1},          {Giant, 1},            {Farewell, -1, true}, {Wonder, 2, true},    {Requiem, 1, true},   {Triumph, 2},
    {Giant, -1, true},     {Lament, -2, true},    {Cathedral, 0},       {Void, 2, true},       {Tempest, 0},         {Wonder, 0},          {Farewell, 1},        {Ascent, 2, true},
    {Elegy, 1},            {March, 1, true},      {Flight, 0, true},    {Apotheosis, 1},       {Vigil, -1},          {Wonder, 1},          {Dawn, -1, true},     {Triumph, 0, true},
    {Requiem, 0},          {Elegy, 2, true},      {Lament, -1},         {Nocturne, 1},         {Farewell, 2},        {Tempest, 2, true},   {Giant, 0},           {Vigil, 1, true},
    {Cathedral, 1, true},  {Tempest, -1},         {Ascent, 1},          {Giant, 2, true},      {Apotheosis, 0, true}, {Flight, 2},         {Wonder, -1},         {Nocturne, -1, true},
    {Cathedral, -1},       {Requiem, 2, true},    {Void, 0},            {March, 0},            {Tempest, 1, true},   {Lament, 0},          {Apotheosis, 2},      {Homecoming, 0},
}};

Composition composition() {
    Composition out;
    out.tempo = kTempo;
    out.texts.assign(kTexts.begin(), kTexts.end());
    for (std::size_t k = 0; k < kScenes.size(); ++k) {
        const bool deep = k == Giant || k == Cathedral || k == Tempest || k == Apotheosis, short_ = k == Lament || k == March;
        out.scenes.push_back({kScenes[k], deep ? 30.5f : short_ ? 31.25f : static_cast<float>(kSectionBeats), k == Requiem || k == Lament});
    }
    out.settings.assign(kSettings.begin(), kSettings.end());
    return out;
}

}

std::shared_ptr<const Sheet> longLight() {
    static const std::shared_ptr<const Sheet> sheet = arranged(composition());
    return sheet;
}

Orchestra::Orchestra(int workers, double startSeconds) : Orchestra(longLight(), workers, startSeconds) {}

std::vector<Event> written(int section, Track track, int lane) { return longLight()->written(section, track, lane); }
float forceAt(double seconds) { return longLight()->forceAt(seconds); }

const char *movementOf(int place) {
    struct Movement { int from; const char *name; };
    constexpr std::array<Movement, 9> movements{{{0, "I. Leaving Home"}, {7, "II. The Great Lamps"}, {14, "III. Cold and Far"}, {20, "IV. Neighbour Suns"}, {34, "V. The Rose Cathedral"}, {48, "VI. What the Stars Leave Behind"},
                                                 {57, "VII. The Heart of Darkness"}, {60, "VIII. Islands of Light"}, {70, "IX. A New Morning"}}};
    const char *name = movements[0].name;
    for (const Movement &m : movements)
        if (place >= m.from) name = m.name;
    return name;
}

}
