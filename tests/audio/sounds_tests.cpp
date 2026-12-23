#include "../check.hpp"

#include "audio/engine.hpp"
#include "audio/music.hpp"
#include "audio/sounds.hpp"
#include "audio/synth.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
#include <string>

using namespace numen::audio;
using numen::testing::check;

namespace {

constexpr int kRate = 48000;

float peakOf(const Samples &s) {
    float most = 0;
    for (float v : s) most = std::max(most, std::fabs(v));
    return most;
}

float rms(const Samples &s, std::size_t from, std::size_t to) {
    double sum = 0;
    to = std::min(to, s.size());
    for (std::size_t i = from; i < to; ++i) sum += double(s[i]) * s[i];
    return to > from ? static_cast<float>(std::sqrt(sum / double(to - from))) : 0.0f;
}

float meanStep(const Samples &s) {
    double sum = 0;
    for (std::size_t i = 1; i < s.size(); ++i) sum += std::fabs(s[i] - s[i - 1]);
    return s.size() > 1 ? static_cast<float>(sum / double(s.size() - 1)) : 0.0f;
}

float perSecond(const Samples &s) { return static_cast<float>(crossings(s, 0, s.size())) / (static_cast<float>(s.size()) / kRate); }

void loops() {
    struct Bed {
        std::string name;
        std::function<Samples(std::uint32_t)> make;
        float seconds;
    };
    std::vector<Bed> beds{
        {"surf", [](std::uint32_t s) { return surf(kRate, 8, s); }, 8},
        {"wind", [](std::uint32_t s) { return wind(kRate, 6, 0.7f, s); }, 6},
        {"lapping", [](std::uint32_t s) { return lapping(kRate, 6, s); }, 6},
        {"rumble", [](std::uint32_t s) { return rumble(kRate, 8, s); }, 8},
        {"bubbling", [](std::uint32_t s) { return bubbling(kRate, 5, s); }, 5},
        {"crackle", [](std::uint32_t s) { return crackle(kRate, 4, s); }, 4},
        {"drone", [](std::uint32_t s) { return drone(kRate, 10, 55, s); }, 10},
        {"hum", [](std::uint32_t s) { return hum(kRate, 6, 50, s); }, 6},
        {"birds", [](std::uint32_t s) { return birds(kRate, 8, s); }, 8},
        {"engine", [](std::uint32_t s) { return engine(kRate, 2, 40, s); }, 2},
        {"stream", [](std::uint32_t s) { return stream(kRate, 5, s); }, 5},
    };
    for (const Bed &bed : beds) {
        Samples a = bed.make(3), b = bed.make(3), c = bed.make(4);
        long expected = std::lround(bed.seconds * kRate);
        check(std::labs(static_cast<long>(a.size()) - expected) <= 2, bed.name + " lasts the seconds asked for: " + std::to_string(a.size()));
        float peak = peakOf(a);
        check(peak > 0.3f && peak <= 1.0f, bed.name + " is loud enough and never clips: " + std::to_string(peak));
        check(a == b, bed.name + " is the same for the same seed");
        check(a != c, bed.name + " changes with the seed");
        float join = std::fabs(a.back() - a.front()), step = meanStep(a);
        check(join <= 8 * step + 0.02f, bed.name + " loops without a click: join " + std::to_string(join) + ", mean step " + std::to_string(step));
    }
    check(perSecond(rumble(kRate, 6, 1)) < 500, "the rumble is deep: " + std::to_string(perSecond(rumble(kRate, 6, 1))) + " crossings a second");
    check(perSecond(drone(kRate, 6, 55, 1)) < 1500, "the space drone is low");
    float leaves = perSecond(chirp(kRate, 2));
    check(leaves > 3000, "a bird's chirp is high: " + std::to_string(leaves) + " crossings a second");
    float w = perSecond(wind(kRate, 6, 0.5f, 1));
    check(w > 300 && w < 4000, "wind sits in the middle: " + std::to_string(w));
}

void events() {
    Samples z = zap(kRate, 1);
    check(std::labs(static_cast<long>(z.size()) - std::lround(0.38 * kRate)) <= 2, "a zap is short");
    check(rms(z, 0, z.size() / 4) > 3 * rms(z, z.size() * 3 / 4, z.size()), "a zap fades out");
    check(blast(kRate, 1.5f, 1).size() > blast(kRate, 0.3f, 1).size(), "a bigger blast lasts longer");
    Samples g = gull(kRate, 5);
    check(g.size() > static_cast<std::size_t>(kRate / 2) && peakOf(g) > 0.5f, "a gull cries more than once");
    Samples bell = chime(kRate, 880, 1);
    check(rms(bell, 0, kRate / 4) > 4 * rms(bell, bell.size() - kRate / 4, bell.size()), "a chime rings and dies away");
    Samples c = creak(kRate, 2), t = thunder(kRate, 3), wh = whoosh(kRate, 0.6f, 1);
    check(peakOf(c) > 0.5f && peakOf(t) > 0.5f && peakOf(wh) > 0.5f, "creak, thunder and whoosh are all made");
    Samples ramp(1000);
    for (std::size_t i = 0; i < ramp.size(); ++i) ramp[i] = std::sin(0.05f * static_cast<float>(i));
    Samples joined = seamless(ramp, 1000, 0.1f);
    check(joined.size() == 900, "seamless trims the overlap from the end");
    check(peakOf(normalised(ramp, 0.5f)) > 0.499f && peakOf(normalised(ramp, 0.5f)) < 0.501f, "normalised sets the peak");
    check(mixed(ramp, joined, 1, 1).size() == 1000, "mixed keeps the longer sound");
}

std::set<int> classes(const std::vector<int> &scale) {
    std::set<int> out;
    for (int s : scale) out.insert(((s % 12) + 12) % 12);
    return out;
}

void songs() {
    const Style styles[] = {Style::Adventure, Style::Calm, Style::Space, Style::Desert, Style::Action, Style::Victory, Style::Night};
    for (Style style : styles) {
        Mood mood;
        mood.style = style;
        mood.minor = style == Style::Night || style == Style::Action;
        mood.seed = 7;
        mood.bars = 8;
        Song song = compose(mood);
        std::string name = "style " + std::to_string(static_cast<int>(style));
        check(song.beats == 32 && !song.tracks.empty(), name + " fills eight bars");
        check(compose(mood).tracks.size() == song.tracks.size(), name + " composes the same song from the same seed");
        std::set<int> allowed = classes(scale(mood.root, mood.minor, style));
        bool inKey = true, inside = true;
        std::size_t notes = 0;
        for (const Track &t : song.tracks) {
            for (const Note &n : t.notes) {
                ++notes;
                if (n.beat < 0 || n.beat >= static_cast<float>(song.beats)) inside = false;
                bool pitched = t.instrument != Instrument::Kick && t.instrument != Instrument::Snare && t.instrument != Instrument::Hat && t.instrument != Instrument::Drum;
                if (pitched && !allowed.count((((n.pitch - mood.root) % 12) + 12) % 12)) inKey = false;
            }
        }
        check(notes > 16, name + " has many notes: " + std::to_string(notes));
        check(inside, name + " keeps every note inside the loop");
        check(inKey, name + " keeps every pitched note in its scale");
    }
    Mood a, b;
    a.seed = 1;
    b.seed = 2;
    Song one = compose(a), two = compose(b);
    bool differs = one.tracks.size() != two.tracks.size();
    for (std::size_t t = 0; !differs && t < one.tracks.size(); ++t) {
        if (one.tracks[t].notes.size() != two.tracks[t].notes.size()) differs = true;
        for (std::size_t n = 0; !differs && n < one.tracks[t].notes.size(); ++n)
            if (one.tracks[t].notes[n].pitch != two.tracks[t].notes[n].pitch || one.tracks[t].notes[n].beat != two.tracks[t].notes[n].beat) differs = true;
    }
    check(differs, "another seed composes another tune");
    Mood desert;
    desert.style = Style::Desert;
    Song d = compose(desert);
    bool frame = false;
    for (const Track &t : d.tracks) frame = frame || t.instrument == Instrument::Drum;
    check(frame, "the desert song plays a frame drum");
    check(classes(scale(57, false, Style::Desert)).count(1) == 1, "the desert scale has its lowered second");
    Mood quick;
    quick.tempo = 120;
    quick.bars = 4;
    Song q = compose(quick);
    Samples audio = render(q, kRate);
    check(std::labs(static_cast<long>(audio.size()) - std::lround(seconds(q) * kRate)) <= 1, "a song renders to its length: " + std::to_string(audio.size()));
    float peak = peakOf(audio);
    check(peak > 0.1f && peak <= 0.86f, "a song is heard and never clips: " + std::to_string(peak));
    check(render(q, kRate) == audio, "a song renders the same twice");
}

void instruments() {
    Samples kick = instrument(Instrument::Kick, 36, 0, 1, kRate, 1), hat = instrument(Instrument::Hat, 42, 0, 1, kRate, 1);
    check(perSecond(kick) < perSecond(hat) / 10, "a kick is far lower than a hat");
    Samples pluck = instrument(Instrument::Pluck, 60, 0.5f, 1, kRate, 1);
    check(rms(pluck, 0, pluck.size() / 10) > 3 * rms(pluck, pluck.size() * 9 / 10, pluck.size()), "a plucked string dies away");
    Samples pad = instrument(Instrument::Pad, 60, 2, 1, kRate, 1);
    check(rms(pad, 0, kRate / 20) < rms(pad, kRate, kRate + kRate / 20), "a pad swells in slowly");
    Samples lead = instrument(Instrument::Lead, 69, 0.5f, 1, kRate, 1);
    float hz = perSecond(Samples(lead.begin() + kRate / 10, lead.begin() + kRate * 4 / 10)) / 2;
    check(std::fabs(hz - 440) < 30, "the lead plays the asked pitch: " + std::to_string(hz) + " Hz");
    check(std::fabs(frequency(69) - 440) < 1e-3f && std::fabs(frequency(81) - 880) < 1e-2f, "note numbers map to frequencies");
}

void engine() {
    Engine e;
    check(e.store("surf", surf(e.sampleRate() > 0 ? e.sampleRate() : kRate, 2, 1), 1), "a computed sound is stored by name");
    std::string sounds = e.answer({"sounds"});
    check(sounds.find("\"surf\"") != std::string::npos, "the stored sound is listed: " + sounds);
    check(e.loop("surf", "ambience", 0.5f, 1) == 0, "without a device nothing loops");
    check(e.emit("missing", "effects", 1, 0, 0, 0, false, 1, 10) == 0, "an unknown sound is not played");
    e.stop(0, 0.1f);
    e.setVolume(0, 1);
    e.setPitch(0, 1);
}

}

int main() {
    loops();
    events();
    songs();
    instruments();
    engine();
    return numen::testing::finish("audio sounds");
}
