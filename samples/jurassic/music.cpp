#include "music.hpp"

#include "../starfarer/arranger.hpp"

namespace jurassic {

using namespace starfarer;

std::shared_ptr<const Sheet> firstLight() {
    static const std::shared_ptr<const Sheet> sheet = [] {
        Composition piece;
        piece.tempo = 60 * kSectionBeats / kPassage;
        piece.texts = {
            {"D D/F# G D Bm G Em7 Asus4|A", "D5:3 A4:1 F#5:3 D5:1 B4:2 D5:1 G5:1 F#5:4 D5:2 E5:1 F#5:1 B5:3 G5:1 E5:2 G5:1 B4:1 D5:2 C#5:2", true},
            {"D G/D D A/C# Bm G D/A A", "D5:1.5 E5:.5 F#5:2 G5:1 B5:2 A5:1 A5:3 F#5:1 E5:2 C#5:1 E5:1 D5:1.5 F#5:.5 B5:2 B5:1 A5:1 G5:1 D5:1 F#5:3 D5:1 E5:3 A4:1", true},
            {"Dm C Dm Am Bb F Gm A", "D5:1 F5:1 E5:1 D5:1 C5:2 G4:1 C5:1 F5:1 A5:1 G5:1 F5:1 E5:3 C5:1 D5:1 F5:1 Bb5:2 A5:2 F5:1 C5:1 G5:1 F5:1 D5:1 Bb4:1 C#5:3 A4:1"},
            {"G D/F# Em7 D G A/G D/F# A", "B4:2 D5:1 G5:1 F#5:3 A4:1 G5:2 E5:1 B4:1 D5:4 B5:2 A5:1 G5:1 A5:1 E5:2 C#5:1 D5:3 F#5:1 E5:4", true},
            {"Dm Dm Bb/D Bb/D Eb/D Dm Gm/D A", "D5:3 Eb5:1 D5:4 F5:3 D5:1 Bb4:4 G5:2 Eb5:2 F5:3 D5:1 Bb4:2 G5:2 E5:2 C#5:2"},
            {"Dm F Gm Bb Dm/F Eb Bb A", "D5:1.5 A4:.5 D5:1 F5:1 A5:2 F5:1 C5:1 Bb5:1.5 A5:.5 G5:1 D5:1 F5:3 D5:1 A5:1.5 F5:.5 D5:1 F5:1 G5:2 Bb5:2 D6:1.5 Bb5:.5 F5:1 D5:1 C#5:2 E5:2"},
            {"Bb F/A Gm7 Dm Bb C F A", "F5:3 D5:1 C5:2 A4:2 Bb4:1 D5:1 F5:2 F5:1 E5:1 D5:2 D5:2 F5:1 Bb5:1 G5:3 E5:1 A5:2 F5:1 C5:1 E5:2 C#5:2"},
            {"D A/C# Bm F#m G D/F# Em7|A D", "F#5:2 A5:2 E5:3 C#5:1 D5:1.5 E5:.5 F#5:1 B5:1 A5:3 F#5:1 B5:1.5 A5:.5 G5:1 D5:1 F#5:2 A5:1 D6:1 B5:1 G5:1 E5:1 C#5:1 D5:4", true},
        };
        piece.scenes = {
            {{{{0, 0, 0.34f, Flute | Horn, 1, 1, 0.1f, 0, 0, 1, 1, false, 1, 0, false, false}, {1, 1, 0.80f, First | Second | Horn, 2, 2, 0.35f, 8, 2, 1, 0, false, 2, 1, false, true}}}, kSectionBeats, false},
            {{{{2, 2, 0.46f, Cello | Wind, 2, 0, 0, 8, 1, 0, 0, false, 1, 0, false, false}, {3, 3, 0.30f, Wind | Flute, 1, 1, 0.1f, 0, 0, 1, 2, false, 0, 0, false, false}}}, kSectionBeats, false},
            {{{{4, 4, 0.50f, Cello, 3, 0, 0, 8, 3, 0, 0, false, 1, 0, false, true}, {5, 5, 0.97f, First | Second | Horn | Trumpet, 2, 3, 0.3f, 16, 5, 0, 0, false, 2, 2, true, true}}}, 31.25f, false},
            {{{{6, 6, 0.42f, Voice | SoloString, 1, 1, 0.2f, 0, 0, 1, 0, false, 1, 0, false, false}, {7, 7, 1.00f, First | Second | Choir | Horn, 2, 3, 0.9f, 16, 4, 1, 0, true, 2, 1, false, true}}}, 30.5f, false},
        };
        piece.settings = {{0, 0}, {1, 0}, {2, 0}, {3, 0}};
        piece.hushes = {{4, 16.75f, 24}};
        return arranged(piece);
    }();
    return sheet;
}

Orchestra players(int workers, double startSeconds) { return Orchestra(firstLight(), workers, startSeconds); }

}
