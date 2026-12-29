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
    {{{0, 16, 0.42f, SoloString, 1, 1, 0.20f, 0, 0, 1, 0, true, 1, 0, false, false, Voice | SoloString, false, 0}, {8, 1, 0.88f, First | Horn, 2, 3, 0.50f, 8, 5, 1, 0, true, 2, 1, false, true, First | Choir | Horn, false, 0}}},
    {{{0, 16, 0.38f, Fiddle, 1, 1, 0.20f, 0, 0, 2, 0, false, 1, 0, false, false, Cello | Fiddle, false, 0}, {1, 8, 0.80f, First | Second, 2, 3, 0.35f, 8, 1, 1, 0, false, 2, 1, false, false, First | Horn | Choir, false, 0}}},
    {{{11, 4, 0.62f, Cello | Horn, 2, 1, 0.20f, 8, 5, 1, 0, false, 2, 0, false, false, First | Horn, false, 0}, {5, 19, 0.92f, First | Second, 2, 3, 0.30f, 8, 5, 1, 0, false, 2, 1, false, true, First | Horn | Choir, false, 0}}},
    {{{8, 16, 0.40f, Flute | SoloString, 1, 1, 0.30f, 0, 0, 1, 0, true, 1, 0, false, false, Voice | First, false, 0}, {13, 9, 0.84f, First | Choir, 2, 3, 0.50f, 8, 1, 1, 0, true, 2, 1, false, false, First | Second | Horn, false, 0}}},
    {{{12, 17, 0.55f, Cello | Horn, 1, 2, 0.50f, 8, 5, 0, 0, false, 2, 1, false, true, Horn | Choir, false, 0}, {4, 19, 0.96f, First | Choir, 2, 3, 0.80f, 8, 5, 0, 0, true, 2, 1, false, true, First | Second | Horn | Choir, false, 0}}},
    {{{8, 17, 0.36f, Voice, 1, 1, 0.25f, 0, 0, 1, 0, false, 1, 0, false, false, SoloString | Voice, false, 0}, {9, 1, 0.80f, First | Second, 2, 3, 0.40f, 0, 1, 1, 0, false, 2, 1, false, false, First | Cello | Choir, false, 0}}},
    {{{5, 4, 0.70f, Horn | Cello, 2, 2, 0.30f, 8, 5, 0, 0, false, 2, 1, true, false, Horn | Second, false, 0}, {11, 19, 0.98f, First | Second | Horn, 2, 3, 0.50f, 8, 4, 0, 0, false, 2, 2, false, true, First | Trumpet | Choir, false, 0}}},
    {{{16, 8, 0.42f, Choir, 1, 2, 0.80f, 0, 0, 0, 0, true, 1, 0, false, false, Choir | SoloString, false, 0}, {17, 12, 0.92f, First | Choir, 2, 3, 1.00f, 8, 5, 1, 0, true, 2, 1, false, true, First | Second | Choir | Horn, false, 0}}},
    {{{12, 17, 0.30f, Voice, 1, 1, 0.30f, 0, 0, 0, 0, false, 1, 0, false, true, Fiddle, false, 0}, {0, 8, 0.55f, SoloString | Second, 1, 2, 0.30f, 0, 1, 2, 0, false, 2, 0, false, false, First | Choir, false, 0}}},
    {{{13, 9, 0.55f, Cello | Second, 1, 1, 0.30f, 8, 1, 1, 0, false, 1, 0, false, false, Horn | First, false, 0}, {17, 1, 0.93f, First | Horn, 2, 3, 0.70f, 8, 5, 1, 0, true, 2, 1, false, true, First | Second | Choir | Horn, false, 0}}},
    {{{8, 13, 0.66f, First | Horn, 2, 2, 0.40f, 8, 5, 1, 0, false, 2, 1, false, false, Horn | Choir, false, 0}, {3, 18, 1.00f, First | Second | Choir, 2, 3, 0.90f, 8, 4, 1, 0, true, 2, 2, false, true, First | Horn | Trumpet | Choir, false, 2}}},
    {{{1, 8, 0.36f, Keys, 1, 1, 0.20f, 0, 0, 2, 1, false, 1, 0, false, false, SoloString | Flute, false, 0}, {8, 0, 0.60f, First | Wind, 1, 2, 0.30f, 0, 0, 1, 2, false, 1, 0, false, false, Second | Horn | Choir, false, 0}}},
    {{{4, 5, 0.60f, Horn, 1, 2, 0.20f, 8, 5, 0, 0, false, 2, 1, false, false, Cello | Horn, false, 0}, {11, 19, 0.90f, First | Second | Horn, 2, 3, 0.30f, 8, 5, 0, 0, false, 2, 1, false, true, First | Choir, false, 0}}},
    {{{0, 17, 0.36f, Wind, 1, 1, 0.25f, 0, 0, 2, 0, false, 1, 0, false, false, Fiddle | Cello, false, 0}, {9, 17, 0.86f, First | Cello, 2, 3, 0.50f, 0, 1, 1, 0, false, 2, 1, false, true, First | Second | Choir, false, 0}}},
    {{{0, 0, 0.90f, First | Second | Choir, 2, 3, 0.60f, 8, 5, 1, 0, true, 2, 1, false, true, First | Choir | Horn, false, 0}, {15, 15, 0.42f, SoloString | Voice, 1, 1, 0.40f, 0, 0, 1, 1, true, 1, 0, false, false, First | Choir, false, 0}}},
    {{{17, 0, 0.32f, Fiddle, 1, 1, 0.20f, 0, 0, 0, 0, false, 1, 0, false, false, SoloString | Horn, false, 0}, {16, 1, 0.60f, Wind | Second, 1, 2, 0.30f, 0, 1, 2, 0, false, 2, 0, false, false, First | Choir, false, 0}}},
    {{{16, 8, 0.36f, Choir, 1, 2, 0.35f, 0, 0, 0, 0, true, 1, 0, false, true, Voice | Cello, false, 0}, {17, 9, 0.86f, Choir | Second, 2, 3, 0.60f, 0, 5, 1, 0, true, 2, 1, false, true, First | Choir | Horn, false, 0}}},
    {{{19, 11, 0.70f, Cello | Horn, 2, 3, 0.40f, 8, 5, 0, 0, false, 2, 1, true, false, First | Horn, false, 0}, {11, 17, 1.00f, First | Second | Choir | Horn, 2, 3, 1.00f, 8, 4, 1, 0, true, 2, 2, false, true, First | Trumpet | Choir | Horn, false, 2}}},
}};

constexpr std::array<Setting, kPlaces> kSettings{{
    {Dawn, 0},             {Nocturne, 0},         {Ascent, 1},          {Triumph, 0},          {March, 0},           {Flight, 0},          {Vigil, 0},           {Giant, 0},
    {Tempest, 1},          {Elegy, -1},           {Wonder, -1},         {Cathedral, 2},        {Nocturne, 2, true},  {Farewell, 0},        {Ascent, -1, true},   {Giant, -2, true},
    {Vigil, 2, true},      {Lament, 0},           {March, 2, true},     {Elegy, -2, true},    {Void, 0},             {Ascent, 0},          {Flight, 1, true},    {Elegy, 0, true},     {Requiem, -1},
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
    out.tender = true;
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
    constexpr std::array<Movement, 9> movements{{{0, "I. Leaving Home"}, {7, "II. The Great Lamps"}, {14, "III. Cold and Far"}, {21, "IV. Neighbour Suns"}, {35, "V. The Rose Cathedral"}, {49, "VI. What the Stars Leave Behind"},
                                                 {58, "VII. The Heart of Darkness"}, {61, "VIII. Islands of Light"}, {71, "IX. A New Morning"}}};
    const char *name = movements[0].name;
    for (const Movement &m : movements)
        if (place >= m.from) name = m.name;
    return name;
}

}
