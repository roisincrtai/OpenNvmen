#include "../check.hpp"

#include "audio/engine.hpp"
#include "audio/synth.hpp"

#include <cmath>
#include <string>

using namespace numen::audio;
using numen::testing::check;

namespace {

void tones() {
    Tone a;
    a.start = a.end = 1000;
    a.duration = 0.5f;
    a.release = 0;
    a.volume = 0.8f;
    std::vector<float> s = synthesize({a}, 48000);
    check(s.size() >= 24000 && s.size() < 24010, "a tone lasts its duration");
    int zero = crossings(s, 0, 48000 / 4);
    check(std::abs(zero - 500) <= 3, "a 1000 Hz sine crosses zero 2000 times a second: " + std::to_string(zero));
    check(std::fabs(peak(s) - 0.8f) < 0.01f, "a tone reaches its volume");
    check(std::fabs(s.front()) < 1e-3f && std::fabs(s.back()) < 1e-3f, "a tone starts and ends quietly, without a click");
    Tone sweep = a;
    sweep.start = 200;
    sweep.end = 1600;
    std::vector<float> rising = synthesize({sweep}, 48000);
    int first = crossings(rising, 0, 2400), last = crossings(rising, rising.size() - 2400, rising.size());
    check(last > first * 4, "a sweep rises in pitch: " + std::to_string(first) + " then " + std::to_string(last));
    Tone late = a;
    late.delay = 0.25f;
    std::vector<float> both = synthesize({a, late}, 48000);
    check(both.size() > s.size() + 11000, "a delayed tone extends the sound");
    float early = 0;
    for (std::size_t i = 0; i < 11000; ++i) early = std::max(early, std::fabs(both[i]));
    check(early > 0.5f, "tones play together from their own start times");
    check(peak(both) <= 1.0f, "a mix never leaves the -1 to 1 range");
}

void waves() {
    for (Wave w : {Wave::Triangle, Wave::Square, Wave::Saw, Wave::Noise}) {
        Tone t;
        t.wave = w;
        t.duration = 0.1f;
        t.release = 0.05f;
        std::vector<float> s = synthesize({t}, 44100);
        check(peak(s) > 0.3f && peak(s) <= 1.0f, "every wave makes sound within range");
    }
    Tone noise;
    noise.wave = Wave::Noise;
    noise.seed = 5;
    check(synthesize({noise}, 44100) == synthesize({noise}, 44100), "noise with the same seed is the same");
    Tone filtered = noise;
    filtered.lowpass = 300;
    check(crossings(synthesize({filtered}, 44100), 0, 4000) < crossings(synthesize({noise}, 44100), 0, 4000) / 2,
          "a low-pass filter takes the high part out of noise");
}

void engine() {
    Engine audio;
    audio.setSilent(true);
    bool started = audio.start("anull", 48000, 256);
    check(started, "the null device starts");
    Tone t;
    t.start = 600;
    t.end = 900;
    t.duration = 0.1f;
    check(audio.synthesize("blip", {t}, 4), "a synthesised sound is loaded by name");
    check(audio.answer({"sounds"}).find("blip") != std::string::npos, "the synthesised sound is listed");
    check(audio.play("blip", "effects", 1) != 0, "a synthesised sound plays");
    audio.stop();
}

}

int main() {
    tones();
    waves();
    engine();
    return numen::testing::finish("audio synth");
}
