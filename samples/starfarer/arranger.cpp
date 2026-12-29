#include "arranger.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <sstream>
#include <string>

namespace starfarer {

namespace {

int letter(char c) {
    switch (c) {
    case 'C': return 0;
    case 'D': return 2;
    case 'E': return 4;
    case 'F': return 5;
    case 'G': return 7;
    case 'A': return 9;
    default: return 11;
    }
}

int tone(const std::string &text, std::size_t &at) {
    int pc = letter(text[at++]);
    while (at < text.size() && (text[at] == '#' || text[at] == 'b')) pc += text[at++] == '#' ? 1 : -1;
    return (pc + 12) % 12;
}

struct Chord {
    int bass = 38;
    std::array<int, 4> voices{};
};

struct Page {
    std::array<Chord, kSectionBars * 2> chords;
    std::vector<Event> tune;
};



std::array<int, 4> voiced(std::vector<int> pcs, std::array<int, 4> before) {
    constexpr std::array<int, 4> low{48, 53, 57, 62}, high{60, 65, 70, 76};
    while (pcs.size() < 4) pcs.push_back(pcs[0]);
    if (pcs.size() > 4) pcs.erase(pcs.begin());
    std::sort(pcs.begin(), pcs.end());
    std::array<int, 4> best = before;
    int least = std::numeric_limits<int>::max();
    do {
        std::array<int, 4> made{};
        int cost = 0;
        for (std::size_t v = 0; v < 4; ++v) {
            int near = 0, gap = 99;
            for (int p = low[v]; p <= high[v]; ++p)
                if (p % 12 == pcs[v] && std::abs(p - before[v]) < gap) {
                    near = p;
                    gap = std::abs(p - before[v]);
                }
            made[v] = near;
            cost += gap * gap + gap;
        }
        for (std::size_t v = 1; v < 4; ++v)
            if (made[v] - made[v - 1] < 2) cost += 60;
        if (cost < least) {
            least = cost;
            best = made;
        }
    } while (std::next_permutation(pcs.begin(), pcs.end()));
    return best;
}

Chord chord(const std::string &name, std::array<int, 4> before) {
    std::size_t at = 0;
    const int root = tone(name, at);
    const std::size_t slash = name.find('/');
    const std::string kind = name.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
    std::vector<int> steps;
    if (kind == "m") steps = {0, 3, 7};
    else if (kind == "m7") steps = {0, 3, 7, 10};
    else if (kind == "m9") steps = {0, 2, 3, 7};
    else if (kind == "maj7") steps = {0, 4, 7, 11};
    else if (kind == "sus4") steps = {0, 5, 7};
    else steps = {0, 4, 7};
    std::vector<int> pcs;
    for (int s : steps) pcs.push_back((root + s) % 12);
    int bass = root;
    if (slash != std::string::npos) {
        std::size_t k = slash + 1;
        bass = tone(name, k);
    }
    Chord c;
    c.bass = 28 + (bass - 28 % 12 + 12) % 12;
    c.voices = voiced(pcs, before);
    return c;
}

std::vector<Page> pagesOf(const std::vector<Text> &texts) {
    std::vector<Page> made(texts.size());
    for (std::size_t p = 0; p < texts.size(); ++p) {
        std::istringstream words(texts[p].chords);
        std::string word;
        std::array<int, 4> before{50, 57, 62, 65};
        for (std::size_t bar = 0; bar < kSectionBars && words >> word; ++bar) {
            const std::size_t cut = word.find('|');
            made[p].chords[bar * 2] = chord(word.substr(0, cut), before);
            before = made[p].chords[bar * 2].voices;
            made[p].chords[bar * 2 + 1] = cut == std::string::npos ? made[p].chords[bar * 2] : chord(word.substr(cut + 1), before);
            before = made[p].chords[bar * 2 + 1].voices;
        }
        std::istringstream notes(texts[p].tune);
        float beat = 0;
        while (notes >> word) {
            std::size_t at = 0;
            const int pc = tone(word, at), octave = word[at] - '0';
            const float length = std::strtof(word.c_str() + word.find(':') + 1, nullptr);
            Event e;
            e.start = beat;
            e.length = length;
            e.pitch = static_cast<float>(12 * (octave + 1) + pc);
            e.level = 0.8f + 0.2f * std::min(length / 3, 1.0f);
            made[p].tune.push_back(e);
            beat += length;
        }
    }
    return made;
}







struct Work {
    Composition text;
    std::vector<Page> pages;

    explicit Work(const Composition &composition) : text(composition), pages(pagesOf(composition.texts)) {}

    int sections() const { return static_cast<int>(text.settings.size()) * 2; }
    const Setting &settingOf(int section) const { return text.settings[static_cast<std::size_t>(section / 2)]; }
    const Scene &sceneOf(int section) const { return text.scenes[static_cast<std::size_t>(settingOf(section).scene)]; }
    const Cue &cueOf(int section) const { return sceneOf(section).cues[static_cast<std::size_t>(section % 2)]; }
    int pageOf(int section) const { return settingOf(section).other ? cueOf(section).other : cueOf(section).page; }
    bool arrives(int section) const { return section > 0 && section < sections() && cueOf(section).force >= 0.84f && cueOf(section).force - cueOf(section - 1).force >= 0.08f; }
    bool leads(int section) const { return arrives(section + 1); }
    float cutOf(int section) const { return leads(section) ? sceneOf(section + 1).breath : static_cast<float>(kSectionBeats); }
};

using Line = std::vector<Event>;

void arrange(Line &line) {
    std::stable_sort(line.begin(), line.end(), [](const Event &a, const Event &b) { return a.start < b.start; });
}

Line without(const Line &line, float from, float to) {
    Line out;
    for (Event e : line) {
        if (e.start >= from && e.start < to) continue;
        if (e.start < from) e.length = std::min(e.length, from - e.start);
        out.push_back(e);
    }
    return out;
}

struct Book {
    const Work &work;
    const Cue &cue;
    const Page &page;
    float key;
    int section;
    bool major;
    std::uint32_t dice;

    Book(const Work &w, int s) : Book(w, s, w.cueOf(s)) {}

    Book(const Work &w, int s, const Cue &c)
        : work(w), cue(c), page(w.pages[static_cast<std::size_t>(w.pageOf(s))]), key(static_cast<float>(w.settingOf(s).key)), section(s), major(w.text.texts[static_cast<std::size_t>(w.pageOf(s))].major), dice(static_cast<std::uint32_t>(s * 7919 + 17)) {}

    float roll() {
        dice ^= dice << 13;
        dice ^= dice >> 17;
        dice ^= dice << 5;
        return static_cast<float>(dice >> 8) / 16777216.0f;
    }

    const Chord &at(int half) const { return page.chords[static_cast<std::size_t>(std::clamp(half, 0, kSectionBars * 2 - 1))]; }
    const Chord &during(float beat) const { return at(static_cast<int>(beat / 2)); }

    static bool holds(const Chord &c, int pitch) {
        return std::any_of(c.voices.begin(), c.voices.end(), [&](int v) { return (v - pitch) % 12 == 0; });
    }

    std::array<bool, 12> scale(const Chord &c) const {
        std::array<bool, 12> on{};
        for (int pc : major ? std::array<int, 7>{2, 4, 6, 7, 9, 11, 1} : std::array<int, 7>{2, 4, 5, 7, 9, 10, 0}) on[static_cast<std::size_t>(pc)] = true;
        for (int v : c.voices) {
            const int pc = v % 12;
            if (on[static_cast<std::size_t>(pc)]) continue;
            on[static_cast<std::size_t>(pc)] = true;
            for (int side : {11, 1})
                if (const int other = (pc + side) % 12; !holds(c, other)) on[static_cast<std::size_t>(other)] = false;
        }
        return on;
    }

    int stepped(int pitch, int way, const Chord &c) const {
        const auto on = scale(c);
        for (int k = 0; k < 4; ++k) {
            pitch += way;
            if (on[static_cast<std::size_t>(((pitch % 12) + 12) % 12)]) return pitch;
        }
        return pitch;
    }

    static int nearest(const Chord &c, int pitch, int low, int high) {
        int best = pitch, gap = 99;
        for (int p = low; p <= high; ++p)
            if (holds(c, p) && std::abs(p - pitch) < gap) {
                gap = std::abs(p - pitch);
                best = p;
            }
        return best;
    }

    Line tune(float low, float high, int vowel = 2) const {
        Line out = page.tune;
        float most = 0, least = 200;
        for (Event &e : out) {
            e.pitch += key;
            most = std::max(most, e.pitch);
            least = std::min(least, e.pitch);
        }
        float shift = 0;
        while (most + shift > high) shift -= 12;
        while (least + shift < low && most + shift + 12 <= high) shift += 12;
        for (Event &e : out) {
            e.pitch += shift;
            e.vowel = vowel;
            e.consonant = e.length >= 1 ? Consonant::Tongue : Consonant::None;
        }
        return out;
    }

    Line lifted(float low, float high, float most) const {
        Line out = tune(low, high);
        float top = 0;
        for (const Event &e : out) top = std::max(top, e.pitch);
        if (cue.force >= 0.9f && top + 12 <= most)
            for (Event &e : out)
                if (e.start >= 16) e.pitch += 12;
        return out;
    }

    Line beneath(const Line &melody, float level = 0.8f) const {
        Line out;
        for (Event e : melody) {
            const Chord &c = during(e.start);
            const int from = static_cast<int>(std::lround(e.pitch - key)) - 3;
            e.pitch = static_cast<float>(nearest(c, from, from - 7, from)) + key;
            e.level *= level;
            const float turn = 2 * (std::floor(e.start / 2) + 1);
            if (e.start + e.length > turn + 0.01f && !holds(during(turn), static_cast<int>(std::lround(e.pitch - key)))) {
                Event later = e;
                later.start = turn;
                later.length = e.start + e.length - turn;
                later.pitch = static_cast<float>(nearest(during(turn), from, from - 7, from)) + key;
                later.consonant = Consonant::None;
                e.length = turn - e.start;
                out.push_back(e);
                out.push_back(later);
            } else out.push_back(e);
        }
        return out;
    }

    Line voice(int v, float shift = 0, float level = 0.8f, int vowel = 2, Stroke stroke = Stroke::None) const {
        Line out;
        for (int half = 0; half < kSectionBars * 2; ++half) {
            const float pitch = static_cast<float>(at(half).voices[static_cast<std::size_t>(v)]) + key + shift;
            if (!out.empty() && out.back().pitch == pitch && half % 4 != 0) out.back().length += 2;
            else out.push_back({static_cast<float>(half * 2), 2, pitch, level, vowel, stroke, half % 4 == 0 ? Consonant::Hum : Consonant::None});
        }
        return out;
    }

    Line bass(float shift, float level = 0.9f, int vowel = 2) const {
        Line out;
        for (int half = 0; half < kSectionBars * 2; ++half) {
            const float pitch = static_cast<float>(at(half).bass) + key + shift;
            if (!out.empty() && out.back().pitch == pitch) out.back().length += 2;
            else out.push_back({static_cast<float>(half * 2), 2, pitch, level, vowel, Stroke::None, Consonant::Hum});
        }
        return out;
    }

    Line answer(int low, int high, float level = 0.82f) const {
        Line out;
        const auto put = [&](float start, float length, int pitch, float loud) {
            const float p = static_cast<float>(pitch) + key;
            if (!out.empty() && out.back().pitch == p && out.back().length < 5) out.back().length += length;
            else out.push_back({start, length, p, level * loud, 2, Stroke::None, Consonant::None});
        };
        int now = nearest(at(0), (low + high) / 2, low, high);
        for (int bar = 0; bar < kSectionBars; ++bar) {
            const float beat = static_cast<float>(bar * 4);
            int busy = 0;
            for (const Event &e : page.tune) busy += e.start >= beat && e.start < beat + 4;
            const Chord &c = at(bar * 2), &d = at(bar * 2 + 1), &n = at(bar * 2 + 2);
            const int centre = (low + high) / 2, lean = now > centre + 4 ? -4 : now < centre - 4 ? 4 : bar % 2 == 0 ? 3 : -3;
            const int goal = nearest(n, now + lean, low, high);
            if (bar > 0 && !holds(c, now) && holds(c, stepped(now, -1, c)) && now - 2 > low) {
                put(beat, 1, now, 1);
                now = stepped(now, -1, c);
                put(beat + 1, 1, now, 0.85f);
            } else {
                now = holds(c, now) ? now : nearest(c, now, low, high);
                put(beat, 2, now, 0.95f);
            }
            if (busy >= 5) {
                now = nearest(d, now, low, high);
                put(beat + 2, 2, now, 0.8f);
                continue;
            }
            const int way = goal >= now ? 1 : -1, pieces = busy <= 2 ? 4 : 2;
            for (int k = 0; k < pieces; ++k) {
                if (now != goal) now = stepped(now, way, d);
                now = std::clamp(now, low, high);
                put(beat + 2 + static_cast<float>(k) * 2 / static_cast<float>(pieces), 2 / static_cast<float>(pieces), now, 0.8f + 0.06f * static_cast<float>(k));
            }
        }
        return out;
    }

    Line call(bool second, float shift, int part) const {
        Line out;
        for (int bar = 0; bar < kSectionBars; ++bar) {
            const float beat = static_cast<float>(bar * 4);
            const Chord &c = at(bar * 2), &d = at(bar * 2 + 1);
            const auto pick = [&](const Chord &x, int v) { return static_cast<float>(x.voices[static_cast<std::size_t>(std::clamp(v - part, 0, 3))]) + key + shift; };
            if ((bar % 4 == 1) != second && (bar % 4 == 3) == second) {
                out.push_back({beat, 1, pick(c, 1), 0.7f, 2, Stroke::None, Consonant::None});
                out.push_back({beat + 1.5f, 0.45f, pick(c, 1), 0.85f, 2, Stroke::None, Consonant::None});
                out.push_back({beat + 2, 0.7f, pick(d, 2), 0.95f, 2, Stroke::None, Consonant::None});
                out.push_back({beat + 2.75f, 1.25f, pick(d, 3), 1.0f, 2, Stroke::None, Consonant::None});
            } else {
                out.push_back({beat, 2, pick(c, 2), 0.62f, 2, Stroke::None, Consonant::None});
                out.push_back({beat + 2, 2, pick(d, 2), 0.62f, 2, Stroke::None, Consonant::None});
            }
        }
        return out;
    }

    Line chant(int v, float shift) const {
        Line out;
        for (int bar = 0; bar < kSectionBars; ++bar) {
            int k = 0;
            for (const auto &[beat, length] : {std::pair{0.0f, 0.9f}, {1.0f, 0.45f}, {1.5f, 0.45f}, {2.0f, 0.9f}, {3.0f, 0.45f}, {3.5f, 0.45f}}) {
                const Chord &c = at(bar * 2 + (beat >= 2 ? 1 : 0));
                const float pitch = static_cast<float>(v < 0 ? c.bass + 12 : c.voices[static_cast<std::size_t>(v)]) + key + shift;
                out.push_back({static_cast<float>(bar * 4) + beat, length, pitch, beat == 0 ? 1.0f : 0.78f, k % 3 == 0 ? 2 : 1, Stroke::None, k % 2 == 0 ? Consonant::Bite : Consonant::Tongue});
                ++k;
            }
        }
        return out;
    }

    Line run(float target, float end, int count, float spacing, float level) const {
        Line out;
        int pitch = static_cast<int>(std::lround(target - key));
        for (int k = count - 1; k >= 0; --k) {
            const float start = end - static_cast<float>(count - k) * spacing;
            pitch = stepped(pitch, -1, during(start));
            out.push_back({start, spacing, static_cast<float>(pitch) + key, level * (0.55f + 0.45f * static_cast<float>(k) / static_cast<float>(count)), 2, Stroke::None, Consonant::None});
        }
        arrange(out);
        return out;
    }

    bool tender() const { return work.text.tender; }

    Line rushing(Line line, float low, float high, float offset = 0) const {
        if (tender() && section + 1 < work.sections() && work.cueOf(section + 1).force < 0.95f) return line;
        if (!work.leads(section) || work.cueOf(section + 1).force < 0.9f) return line;
        const Book next(work, section + 1);
        const float target = next.tune(low, high).front().pitch + offset;
        Line rushed = run(target, work.cutOf(section), 12, 0.25f, 1.0f);
        std::erase_if(rushed, [&](const Event &e) { return e.pitch < low - 2 + offset / 2; });
        if (rushed.size() < 4) return line;
        Line out = without(line, rushed.front().start, 99);
        out.insert(out.end(), rushed.begin(), rushed.end());
        return out;
    }

    Line fanfare(int part) const {
        Line out;
        for (int bar = 0; bar < kSectionBars; ++bar)
            for (const auto &[beat, length] : {std::pair{0.0f, 0.8f}, {1.5f, 0.24f}, {1.75f, 0.24f}, {2.0f, 0.7f}, {3.0f, 0.45f}, {3.5f, 0.45f}}) {
                if (bar % 2 == 1 && beat > 2) continue;
                const Chord &c = at(bar * 2 + (beat >= 2 ? 1 : 0));
                const int pitch = part < 0 ? c.bass + 12 : c.voices[static_cast<std::size_t>(part)];
                out.push_back({static_cast<float>(bar * 4) + beat, length, static_cast<float>(pitch) + key, beat == 0 ? 1.0f : 0.78f, 2, Stroke::None, Consonant::None});
            }
        return out;
    }

    Line stabs(int part) const {
        Line out;
        for (int bar = 0; bar < kSectionBars; ++bar) {
            const auto pitch = [&](int half) {
                const Chord &c = at(bar * 2 + half);
                return static_cast<float>(part < 0 ? c.bass + 12 : c.voices[static_cast<std::size_t>(part)]) + key;
            };
            if (bar % 4 == 3) {
                out.push_back({static_cast<float>(bar * 4), 1.9f, pitch(0), 0.92f, 2, Stroke::None, Consonant::None});
                out.push_back({static_cast<float>(bar * 4 + 2), 1.9f, pitch(1), 1.0f, 2, Stroke::None, Consonant::None});
                continue;
            }
            for (const auto &[beat, length, level] : {std::array{0.0f, 1.1f, 1.0f}, {1.5f, 1.1f, 0.84f}, {3.0f, 0.8f, 0.92f}})
                out.push_back({static_cast<float>(bar * 4) + beat, length, pitch(beat >= 2 ? 1 : 0), level, 2, Stroke::None, Consonant::None});
        }
        return out;
    }

    Line brass(int part) const {
        if (cue.brass == 2) return fanfare(part);
        if (part < 1) return stabs(part);
        Line out = without(stabs(part), 16, 32);
        for (const Event &e : fanfare(part))
            if (e.start >= 16) out.push_back(e);
        return out;
    }

    Line ripple(int phase, float shift, float level) const {
        constexpr std::array<int, 8> wave{0, 1, 2, 3, 2, 3, 2, 1};
        Line out;
        for (int bar = 0; bar < kSectionBars; ++bar)
            for (int k = 0; k < 8; ++k) {
                const Chord &c = at(bar * 2 + k / 4);
                out.push_back({static_cast<float>(bar * 4) + static_cast<float>(k) / 2, 0.5f, static_cast<float>(c.voices[static_cast<std::size_t>(wave[static_cast<std::size_t>((k + phase) % 8)])]) + key + shift,
                               level * (k % 4 == 0 ? 1.0f : 0.78f), 2, Stroke::None, Consonant::None});
            }
        return out;
    }
};

constexpr std::array<Track, 4> kCircle{Track::DrumFrontLeft, Track::DrumFrontRight, Track::DrumRearRight, Track::DrumRearLeft};

Line drums(Book &book, Track track) {
    Line out;
    const Cue &cue = book.cue;
    const auto seat = static_cast<std::size_t>(std::find(kCircle.begin(), kCircle.end(), track) - kCircle.begin());
    constexpr std::array<std::array<const char *, 4>, 7> beats{{
        {"................", "................", "................", "................"},
        {"x...............", "........x.......", "................", "................"},
        {"x..x..x.x..x..xx", "....x..x....x..x", "..........x...x.", "......x.......x."},
        {"x..xx..xx..xx.xx", "..x...x...x..x.x", "......x...x..x..", "....x..x......xx"},
        {"x.....x...x.x...", "...x..x.x....xxx", "....x.xx..x.x...", "..x...x...x...xx"},
        {"x...............", "............x.xx", "........x.......", "....x.......x..."},
        {"x..x..x.x..x..x.", "x.....x.....x.xx", "..x..x...x.x..x.", "x..x....x..x..xx"},
    }};
    const char *row = beats[static_cast<std::size_t>(cue.drums)][seat];
    const float cut = book.work.cutOf(book.section);
    const bool gathers = book.work.leads(book.section);
    for (int bar = 0; bar < kSectionBars; ++bar) {
        const float build = 0.75f + 0.25f * static_cast<float>(bar) / (kSectionBars - 1);
        for (int k = 0; k < 16; ++k) {
            const float beat = static_cast<float>(bar * 4) + static_cast<float>(k) / 4;
            float level = row[k] == 'x' ? build * (k == 0 || (cue.drive && k % 6 == 0) ? 1.0f : 0.5f + 0.3f * book.roll()) : 0;
            if (book.tender()) level *= 0.72f;
            if (gathers && beat >= cut - 4 && book.tender()) level = seat == static_cast<std::size_t>(k / 4) && k % 4 == 0 ? 0.2f + 0.06f * (beat - cut + 4) : 0;
            else if (gathers && beat >= cut - 4) level = static_cast<std::size_t>(std::lround((beat - cut + 4) * 4)) % 4 == seat ? 0.35f + 0.16f * (beat - cut + 4) : 0;
            else if (!book.tender() && bar % 4 == 3 && cue.drums > 1 && k >= 12 && static_cast<std::size_t>(k % 4) == seat) level = std::max(level, 0.5f + 0.08f * static_cast<float>(k - 12));
            const float skin = seat == 0 ? 50.0f : seat == 1 ? 62.0f : seat == 2 ? 72.0f : 56.0f;
            if (level > 0) out.push_back({k == 0 ? beat : beat + 0.012f * book.roll(), 1, skin + 5 * book.roll(), level, 0, Stroke::Taiko, Consonant::None});
        }
    }
    return out;
}

Line pulse(Book &book, Track track) {
    Line out;
    const Cue &cue = book.cue;
    if (cue.pulse == 0) return out;
    constexpr std::array<std::array<int, 16>, 4> figures{{
        {0, 2, 1, 2, 3, 2, 1, 2, 0, 2, 1, 2, 3, 2, 1, 3},
        {0, 1, 2, 3, 2, 1, 2, 3, 0, 1, 2, 3, 2, 3, 2, 1},
        {0, 0, 2, 0, 3, 0, 2, 0, 0, 0, 1, 0, 3, 2, 1, 2},
        {0, 3, 2, 3, 1, 3, 2, 3, 0, 3, 2, 3, 1, 3, 2, 1},
    }};
    const auto leaning = [&](int step) { return step == 0 || step == 3 || step == 6 || step == 8 || step == 11 || step == 14; };
    const auto &figure = figures[static_cast<std::size_t>((book.section * 5 + book.section / 2) % 4)];
    for (int bar = 0; bar < kSectionBars; ++bar) {
        const float build = 0.72f + 0.28f * static_cast<float>(bar) / (kSectionBars - 1);
        if (track == Track::PulseCentre && cue.drive) {
            for (int k = 0; k < 16; ++k) {
                const Chord &c = book.at(bar * 2 + k / 8);
                const float low = static_cast<float>(c.bass + 12) + book.key;
                out.push_back({static_cast<float>(bar * 4) + static_cast<float>(k) / 4, 0.2f, k == 6 || k == 14 ? low + 12 : low, build * (leaning(k) ? 1.0f : 0.46f), 2, Stroke::None, Consonant::None});
            }
            continue;
        }
        if (track == Track::PulseCentre) {
            for (int k = 0; k < 8; ++k) {
                const Chord &c = book.at(bar * 2 + k / 4);
                const float low = static_cast<float>(c.bass + 12) + book.key;
                out.push_back({static_cast<float>(bar * 4) + static_cast<float>(k) / 2, 0.4f, k % 4 == 3 ? low + 7 : k % 4 == 2 ? low + 12 : low, build * (k % 4 == 0 ? 1.0f : 0.62f), 2, Stroke::None, Consonant::None});
            }
            continue;
        }
        const bool right = track == Track::PulseRight;
        for (int k = 0; k < cue.pulse; ++k) {
            const int step = cue.pulse == 16 ? k : k * 2;
            const bool mine = cue.pulse == 16 ? (step / 2) % 2 == (right ? 1 : 0) : k % 2 == (right ? 1 : 0);
            const Chord &c = book.at(bar * 2 + step / 8);
            const float accent = cue.drive ? (leaning(step) ? 1.0f : 0.5f) : step % 8 == 0 ? 1.0f : step % 4 == 0 ? 0.8f : 0.58f;
            float pitch = static_cast<float>(c.voices[static_cast<std::size_t>(figure[static_cast<std::size_t>(step)])]) + book.key + (cue.force > 0.9f && book.section % 4 == 1 ? 12.0f : 0.0f);
            if (!right && pitch < 56) pitch += 12;
            if (mine) out.push_back({static_cast<float>(bar * 4) + static_cast<float>(step) / 4, 0.22f * 16 / static_cast<float>(cue.pulse), pitch, accent * build, 2, Stroke::None, Consonant::None});
        }
    }
    return out;
}

Line lonely(Line line, float level) {
    for (Event &e : line) e.level *= level;
    return line;
}

Line page(Book &book, Track track, int lane) {
    const Cue &cue = book.cue;
    const int section = book.section;
    const bool leading = book.work.leads(section), arriving = book.work.arrives(section), full = cue.force >= 0.9f, chanting = cue.choir == 4;
    const float cut = book.work.cutOf(section);
    const Stroke bow = cue.strings == 3 ? Stroke::Tremolo : Stroke::None;
    const int vowel = cue.choir == 1 ? 0 : cue.choir == 2 ? 1 : 2;
    const float soft = cue.drive ? 0.6f : cue.strings == 1 ? 0.7f : cue.strings == 4 ? 0.62f : 0.85f;
    const bool high = cue.strings != 0 && cue.strings != 4, low = book.tender() && cue.force < 0.95f;
    switch (track) {
    case Track::ViolinsFront:
        if (cue.lead & First && low) return book.rushing(book.tune(57, 83), 57, 83);
        if (cue.lead & First) return book.rushing(book.lifted(64, 91, 98), 64, 91);
        return high ? book.rushing(book.voice(3, 12, soft * 0.8f, 2, bow), 64, 91) : Line{};
    case Track::ViolinsMiddle:
        if (cue.lead & First && low) return book.rushing(book.tune(57, 83), 57, 83);
        if (cue.lead & First) return book.rushing(book.tune(64, 91), 64, 91);
        return high && cue.force > 0.4f ? book.rushing(book.voice(2, 12, soft * 0.72f, 2, bow), 64, 91) : Line{};
    case Track::ViolinsBack:
        if (cue.lead & First && low) return book.beneath(book.tune(57, 83));
        if (cue.lead & First) return cue.force > 0.5f ? book.rushing(book.beneath(book.tune(64, 91)), 58, 82) : book.voice(3, 12, 0.45f);
        return high ? book.voice(3, 0, soft * 0.7f, 2, bow) : Line{};
    case Track::SecondsFront:
        if (cue.lead & Second) return cue.lead & First ? book.rushing(book.tune(57, 81), 57, 81) : book.tune(57, 81);
        return high ? book.voice(3, 0, soft, 2, bow) : Line{};
    case Track::SecondsBack:
        if (cue.lead & Second) return book.beneath(book.tune(57, 81), 0.75f);
        return high ? (cue.force > 0.5f && cue.strings == 2 ? book.answer(58, 76, 0.75f) : book.voice(2, 0, soft, 2, bow)) : Line{};
    case Track::ViolasFront: return cue.strings == 0 ? Line{} : cue.strings == 2 && cue.force > 0.55f ? book.answer(53, 70, 0.85f) : book.voice(2, 0, soft, 2, bow);
    case Track::ViolasBack: return cue.strings == 0 ? Line{} : book.voice(1, 0, soft, 2, bow);
    case Track::CellosFront:
        if (cue.lead & Cello) return book.tune(45, 72);
        return cue.strings == 0 ? Line{} : cue.strings == 3 ? book.voice(0, 0, soft, 2, bow) : book.answer(45, 62, soft);
    case Track::CellosBack:
        if (cue.strings == 0) return {};
        return cue.lead & Cello ? book.answer(41, 57, 0.8f) : book.bass(12, soft);
    case Track::BassesFront: return cue.strings == 0 && cue.force < 0.4f ? Line{} : book.bass(0, soft);
    case Track::BassesBack: return cue.strings == 0 || cue.force < 0.28f ? Line{} : book.bass(cue.force > 0.8f ? 0 : 12, soft * 0.9f);
    case Track::HornOne:
        if (cue.lead & Horn) return book.tune(48, 74);
        return cue.horns == 0 ? Line{} : cue.brass == 3 ? book.brass(2) : book.call(false, 0, 0);
    case Track::HornTwo:
        if (cue.lead & Horn) return cue.force > 0.7f ? book.tune(48, 74) : book.beneath(book.tune(48, 74), 0.75f);
        return cue.horns == 0 ? Line{} : cue.brass == 3 ? book.brass(1) : book.call(false, 0, 1);
    case Track::HornThree:
        if (cue.horns == 0) return {};
        return cue.lead & Horn ? book.answer(50, 67, 0.85f) : book.call(true, 0, 0);
    case Track::HornFour:
        if (cue.horns == 0) return {};
        return cue.lead & Horn ? book.voice(0, 0, 0.7f) : book.call(true, 0, 1);
    case Track::TrumpetOne:
        if (cue.lead & Trumpet) return book.tune(58, 82);
        return cue.brass >= 2 ? book.brass(3) : cue.brass == 1 && full ? book.call(section % 4 == 1, 0, 0) : Line{};
    case Track::TrumpetTwo:
        if (cue.lead & Trumpet) return book.beneath(book.tune(58, 82));
        return cue.brass >= 2 ? book.brass(2) : cue.brass == 1 && full ? book.call(section % 4 == 1, 0, 1) : Line{};
    case Track::TrumpetThree: return cue.brass >= 2 ? book.brass(cue.lead & Trumpet ? 2 : 1) : cue.brass == 1 && full ? book.voice(2, 0, 0.65f) : Line{};
    case Track::TromboneOne: return cue.brass == 0 ? Line{} : cue.brass >= 2 ? book.brass(1) : book.voice(1, 0, 0.78f);
    case Track::TromboneTwo: return cue.brass == 0 ? Line{} : cue.brass >= 2 ? book.brass(0) : book.voice(0, 0, 0.78f);
    case Track::BassTrombone: return cue.brass == 0 ? Line{} : cue.brass >= 2 ? book.brass(-1) : book.bass(12, 0.85f);
    case Track::Tuba: return cue.brass == 0 && cue.horns < 2 ? Line{} : cue.brass == 3 ? book.stabs(-1) : book.bass(cue.force > 0.8f ? 0 : 12, 0.85f);
    case Track::Flutes: {
        if (cue.lead & Flute) return lane == 0 ? book.tune(72, 96) : cue.lead & First ? book.beneath(book.tune(72, 96), 0.6f) : Line{};
        if (cue.strings == 0 || cue.strings == 4 || cue.strings == 3) return {};
        if (full) {
            Line out = book.rushing(book.voice(lane == 0 ? 3 : 2, 12, book.tender() ? 0.5f : 0.7f, 2, book.tender() ? Stroke::None : Stroke::Trill), 72, 96);
            if (cue.lead & First && book.tender()) out = lane == 0 ? lonely(book.tune(69, 93), 0.75f) : book.voice(3, 12, 0.4f);
            else if (cue.lead & First) out = lane == 0 ? book.tune(74, 98) : book.beneath(book.tune(74, 98), 0.8f);
            return out;
        }
        if (book.tender() && cue.lead & First) return lane == 0 ? lonely(book.tune(69, 93), 0.7f) : Line{};
        if (cue.force > 0.5f && cue.lead & First) return book.rushing(lane == 0 ? book.tune(74, 97) : book.voice(3, 12, 0.5f), 74, 97, lane == 0 ? 0.0f : -12.0f);
        return cue.harp && section % 2 == 1 ? book.voice(lane == 0 ? 3 : 2, 12, 0.42f) : Line{};
    }
    case Track::Oboe:
        if (cue.lead & Wind) return book.tune(cue.force < 0.4f ? 52.0f : 58.0f, cue.force < 0.4f ? 77.0f : 86.0f);
        if (cue.strings == 0 || cue.strings == 3 || cue.strings == 4 || cue.lead & (Voice | Fiddle)) return {};
        if (book.tender()) return cue.force > 0.45f ? book.answer(60, 77, 0.55f) : Line{};
        return cue.force > 0.75f ? book.tune(60, 86) : cue.force > 0.45f ? book.answer(64, 79, 0.65f) : Line{};
    case Track::Clarinets:
        if (cue.strings == 0 || cue.strings == 4) return {};
        if (cue.strings == 3) return book.voice(lane == 0 ? 2 : 1, 0, 0.6f);
        if (full) return book.rushing(lane == 0 ? book.tune(60, 86) : book.answer(56, 74, 0.8f), 60, 86, lane == 0 ? 0.0f : -12.0f);
        return cue.harp == 1 || cue.pulse == 8 ? book.ripple(lane == 0 ? 0 : 4, lane == 0 ? 0.0f : 0.0f, 0.5f) : book.voice(lane == 0 ? 2 : 1, 0, 0.5f);
    case Track::Bassoons:
        if (cue.strings == 0) return {};
        if (lane == 0) return cue.lead & Cello ? book.tune(45, 70) : cue.force > 0.4f ? book.answer(48, 64, 0.7f) : book.voice(0, 0, 0.4f);
        return book.bass(12, 0.55f + 0.3f * cue.force);
    case Track::SopranosLeft:
        if (cue.choir == 0) return {};
        if (chanting) return book.chant(3, 0);
        return cue.lead & Choir ? book.tune(60, 83, vowel) : book.voice(3, 0, 0.75f, vowel);
    case Track::SopranosRight:
        if (cue.choir == 0) return {};
        if (chanting) return without(book.chant(3, 0), 0, 4);
        if (cue.lead & Choir) return cue.force > 0.5f ? book.beneath(book.tune(60, 83, vowel), 0.85f) : book.voice(3, 0, 0.55f, vowel);
        return book.voice(2, 0, 0.7f, vowel);
    case Track::AltosLeft:
        if (cue.choir == 0) return {};
        return chanting ? book.chant(2, 0) : book.voice(2, 0, 0.75f, vowel);
    case Track::AltosRight: {
        if (cue.choir == 0) return {};
        if (chanting) return without(book.chant(1, 0), 0, 4);
        Line out = cue.force > 0.6f || cue.strings == 0 ? book.answer(55, 71, 0.75f) : book.voice(1, 0, 0.7f, vowel);
        for (Event &e : out) e.vowel = vowel;
        return out;
    }
    case Track::TenorsLeft:
        if (cue.choir == 0 || (cue.choir == 1 && cue.strings != 0)) return {};
        if (chanting) return book.chant(1, 0);
        return full && cue.lead & Choir ? lonely(book.tune(48, 70, vowel), 0.9f) : book.voice(1, 0, 0.75f, vowel);
    case Track::TenorsRight: {
        if (cue.choir == 0 || (cue.choir == 1 && cue.strings != 0)) return {};
        if (chanting) return without(book.chant(1, 0), 0, 4);
        Line out = book.answer(50, 66, 0.72f);
        for (Event &e : out) e.vowel = vowel;
        return out;
    }
    case Track::BassVoicesLeft:
        if (cue.choir == 0 || (cue.choir == 1 && cue.strings != 0)) return {};
        return chanting ? book.chant(-1, 0) : book.bass(12, 0.8f, vowel);
    case Track::BassVoicesRight:
        if (cue.choir == 0 || (cue.choir == 1 && cue.strings != 0)) return {};
        return chanting ? without(book.chant(0, 0), 0, 4) : cue.force > 0.8f ? book.bass(12, 0.8f, vowel) : book.voice(0, 0, 0.7f, vowel);
    case Track::FarChoir: {
        if (chanting) return {};
        if (full && cue.choir == 3) return book.voice(3, 12, 0.7f, 2);
        if (section % 2 == 1 && cue.bells && cue.choir) return book.voice(3, 12, 0.5f, 0);
        return cue.force < 0.35f && cue.choir == 0 && (cue.bells || cue.lead & Voice) ? without(book.voice(3, 12, 0.42f, 0), 0, 12) : Line{};
    }
    case Track::SoloVoice: return cue.lead & Voice ? book.tune(62, 82, 2) : Line{};
    case Track::SoloViolin:
        if (cue.lead & Fiddle) return book.tender() ? book.tune(56, 82) : book.tune(62, 88);
        return cue.lead & Wind && cue.force < 0.4f ? without(book.answer(69, 84, 0.6f), 0, 16) : Line{};
    case Track::SoloCello:
        if (cue.lead & SoloString) return book.tune(48, 72);
        return cue.lead & Fiddle ? without(book.answer(48, 64, 0.7f), 0, 16) : Line{};
    case Track::Piano: {
        Line out;
        if (cue.keys == 0) return out;
        constexpr std::array<int, 8> rolling{-1, 0, 1, 2, 3, 2, 1, 0};
        for (int bar = 0; bar < kSectionBars; ++bar)
            for (int k = 0; k < (cue.keys == 1 ? 8 : 4); ++k) {
                const int step = cue.keys == 1 ? k : k * 2;
                const Chord &c = book.at(bar * 2 + step / 4);
                const int v = rolling[static_cast<std::size_t>(step)];
                out.push_back({static_cast<float>(bar * 4) + static_cast<float>(step) / 2 + 0.02f * book.roll(), 2, static_cast<float>(v < 0 ? c.bass + 12 : c.voices[static_cast<std::size_t>(v)]) + book.key, k == 0 ? 0.5f : 0.3f + 0.08f * book.roll(), 0, Stroke::None, Consonant::None});
            }
        if (cue.lead & Keys)
            for (Event e : book.tune(69, 93)) {
                e.level *= 0.85f;
                out.push_back(e);
            }
        return out;
    }
    case Track::Harp: {
        Line out;
        if (cue.harp) {
            constexpr std::array<int, 8> wave{0, 1, 2, 3, 4, 3, 2, 1};
            for (int bar = 0; bar < kSectionBars; ++bar)
                for (int k = 0; k < (cue.harp == 1 ? 8 : 4); ++k) {
                    const Chord &c = book.at(bar * 2 + (cue.harp == 1 ? k / 4 : k / 2));
                    const int v = cue.harp == 1 ? wave[static_cast<std::size_t>(k)] : k;
                    const int pitch = v == 4 ? c.voices[1] + 12 : c.voices[static_cast<std::size_t>(v)];
                    out.push_back({static_cast<float>(bar * 4) + static_cast<float>(k) * (cue.harp == 1 ? 0.5f : 1.0f) + 0.015f * book.roll(), 1, static_cast<float>(pitch) + book.key + (section % 4 < 2 ? 0.0f : 12.0f), k == 0 ? 0.8f : 0.5f + 0.15f * book.roll(), 0, Stroke::None, Consonant::None});
                }
        }
        if (leading && cue.force < 0.8f) {
            out = without(out, cut - 2, 99);
            for (Event e : book.run(98 + book.key, cut, 24, 1.0f / 12, 0.7f)) out.push_back(e);
        }
        return out;
    }
    case Track::Celesta: {
        Line out;
        if (!cue.bells) return out;
        const int per = cue.force > 0.5f && !book.tender() ? 8 : 4;
        for (int bar = section == 0 ? 2 : 0; bar < kSectionBars; ++bar)
            for (int k = 0; k < per; ++k) {
                const Chord &c = book.at(bar * 2 + k * 2 / per);
                float pitch = static_cast<float>(c.voices[static_cast<std::size_t>((k * (per == 8 ? 3 : 1) + bar) % 4)] + (k % 4 == 3 ? 36 : 24)) + book.key;
                if (pitch > 105) pitch -= 12;
                out.push_back({static_cast<float>(bar * 4) + static_cast<float>(k * 4) / static_cast<float>(per) + 0.02f * book.roll(), per == 8 ? 1.4f : 2.6f, pitch, (0.5f + 0.4f * book.roll()) * (book.tender() ? 0.6f : 1.0f), 0, Stroke::None, Consonant::None});
            }
        return out;
    }
    case Track::TubularBells: {
        Line out;
        const bool toll = cue.organ >= 0.6f || (arriving && full), knell = cue.force < 0.35f && (cue.tamtam || book.work.sceneOf(section).knell);
        if (!toll && !knell) return out;
        for (int bar = 0; bar < kSectionBars; bar += knell || book.tender() ? 4 : full ? 1 : 2)
            out.push_back({static_cast<float>(bar * 4), 4, static_cast<float>(book.at(bar * 2).voices[knell ? 0 : static_cast<std::size_t>(bar % 3 + 1)]) + book.key, knell ? 0.4f : bar % 4 == 0 ? 0.9f : 0.65f, 0, Stroke::None, Consonant::None});
        return out;
    }
    case Track::OrganLeft:
        if (cue.organ <= 0) return {};
        return lane == 0 ? book.voice(1, 0, cue.organ * 0.8f) : book.voice(3, 0, cue.organ * 0.8f);
    case Track::OrganRight:
        if (cue.organ <= 0) return {};
        return lane == 0 ? book.voice(0, 0, cue.organ * 0.8f) : book.voice(2, cue.organ > 0.6f ? 12.0f : 0.0f, cue.organ * 0.7f);
    case Track::OrganPedal: return cue.organ < 0.3f ? Line{} : book.bass(0, cue.organ);
    case Track::Timpani: {
        Line out;
        const auto drum = [&](int bar) {
            const float root = static_cast<float>(book.at(bar * 2).bass) + 12 + book.key;
            return root > 50 ? root - 12 : root;
        };
        if (cue.force >= 0.55f && book.tender()) {
            for (int bar = 0; bar < kSectionBars; bar += full ? 2 : 4) out.push_back({static_cast<float>(bar * 4), 3, drum(bar), bar == 0 ? 0.8f : 0.55f, 0, Stroke::None, Consonant::None});
        } else if (cue.force >= 0.55f)
            for (int bar = 0; bar < kSectionBars; ++bar) {
                out.push_back({static_cast<float>(bar * 4), 2, drum(bar), 0.9f, 0, Stroke::None, Consonant::None});
                if (cue.drive)
                    for (const auto &[beat, level] : {std::pair{1.5f, 0.66f}, {3.0f, 0.78f}}) out.push_back({static_cast<float>(bar * 4) + beat, 1, drum(bar), level, 0, Stroke::None, Consonant::None});
                if (!cue.drive && cue.drums > 1 && bar % 2 == 1)
                    for (int k = 0; k < 4; ++k) out.push_back({static_cast<float>(bar * 4 + 3) + static_cast<float>(k) / 4, 0.5f, drum(bar), 0.4f + 0.12f * static_cast<float>(k), 0, Stroke::None, Consonant::None});
            }
        if (leading) {
            out = without(out, cut - 5, 99);
            for (int k = 0; k < 40; ++k) out.push_back({cut - 5 + static_cast<float>(k) / 8, 0.3f, drum(kSectionBars - 1), (0.12f + 0.022f * static_cast<float>(k)) * (book.tender() ? 0.55f : 1.0f), 0, Stroke::None, Consonant::None});
        }
        return out;
    }
    case Track::DrumFrontLeft:
    case Track::DrumFrontRight:
    case Track::DrumRearLeft:
    case Track::DrumRearRight: return drums(book, track);
    case Track::BassDrum: {
        Line out;
        if (cue.drums > 1)
            for (int bar = 0; bar < kSectionBars; ++bar)
                if (book.tender() ? bar % 4 == 0 : bar % 2 == 0 || cue.drums > 3)
                    out.push_back({static_cast<float>(bar * 4), 2, 40, bar % 4 != 0 ? 0.6f : full ? 1.0f : 0.8f, 0, full && bar % (book.tender() ? 8 : 4) == 0 ? Stroke::Colossus : Stroke::BassDrum, Consonant::None});
        if (leading) {
            out = without(out, cut - 8, 99);
            for (int k = 0; k < 32; ++k) out.push_back({cut - 8 + static_cast<float>(k) / 4, 0.5f, 38, (0.08f + 0.013f * static_cast<float>(k)) * (book.tender() ? 0.6f : 1.0f), 0, Stroke::BassDrum, Consonant::None});
        } else if (cue.drums == 1 && section % 2 == 1) out.push_back({0, 2, 38, 0.4f, 0, Stroke::BassDrum, Consonant::None});
        return out;
    }
    case Track::SideDrum: {
        Line out;
        if (book.tender()) {
            if (leading && book.work.cueOf(section + 1).force >= 0.98f)
                for (int k = 0; k < 32; ++k) out.push_back({cut - 4 + static_cast<float>(k) / 8, 0.12f, 60, 0.03f + 0.006f * static_cast<float>(k), 0, Stroke::Snare, Consonant::None});
            return out;
        }
        if (cue.drums >= 2 && cue.drums != 5) {
            const char *row = cue.drums == 3 ? "x.xxx.xxx.xxxxxx" : "x.xxx.x.x.xxx.xx";
            for (int bar = 0; bar < kSectionBars; ++bar)
                for (int k = 0; k < 16; ++k) {
                    const float grow = 0.5f + 0.5f * static_cast<float>(bar * 16 + k) / (kSectionBars * 16), beat = static_cast<float>(bar * 4) + static_cast<float>(k) / 4 + 0.01f * book.roll();
                    if (row[k] == 'x') out.push_back({beat, 0.2f, 60, grow * (k % 4 == 0 ? 0.62f : 0.2f + 0.16f * book.roll()), 0, Stroke::Snare, Consonant::None});
                    if (cue.drums == 3 && k % 2 == 0) out.push_back({beat, 0.2f, 60, grow * (0.3f + 0.2f * book.roll()), 0, Stroke::Shime, Consonant::None});
                }
        }
        if (leading && cue.force > 0.5f) {
            out = without(out, cut - 4, 99);
            for (int k = 0; k < 48; ++k) out.push_back({cut - 4 + static_cast<float>(k) / 12, 0.1f, 60, (0.08f + 0.013f * static_cast<float>(k)) * (0.85f + 0.3f * book.roll()), 0, Stroke::Snare, Consonant::None});
        }
        return out;
    }
    case Track::Cymbals: {
        Line out;
        if (book.tender()) {
            if (arriving && full) out.push_back({0, 8, 60, 0.45f, 0, Stroke::Crash, Consonant::None});
            if (leading) out.push_back({cut - 6, 6, 60, 0.26f * book.work.cueOf(section + 1).force, 0, Stroke::Roll, Consonant::None});
            return out;
        }
        if (arriving) out.push_back({0, 6, 60, 1, 0, Stroke::Crash, Consonant::None});
        if (full && cue.drums > 1) out.push_back({16, 6, 60, 0.75f, 0, Stroke::Crash, Consonant::None});
        if (leading) out.push_back({cut - 7, 7, 60, 0.55f + 0.45f * book.work.cueOf(section + 1).force, 0, Stroke::Roll, Consonant::None});
        else if (cue.harp == 1 && cue.force < 0.8f) out.push_back({12, 4, 60, 0.3f, 0, Stroke::Roll, Consonant::None});
        return out;
    }
    case Track::Tamtam: {
        Line out;
        if (cue.tamtam) out.push_back({0, 8, 60, (cue.force < 0.4f ? 0.3f : 0.7f) * (book.tender() ? 0.6f : 1.0f), 0, Stroke::Tamtam, Consonant::None});
        return out;
    }
    case Track::PulseLeft:
    case Track::PulseCentre:
    case Track::PulseRight: return book.tender() ? lonely(pulse(book, track), 0.42f) : pulse(book, track);
    case Track::Deep: return book.bass(0, 0.6f + 0.4f * cue.force);
    case Track::Braam: {
        Line out;
        if (cue.braam)
            for (int bar : {0, 4}) out.push_back({static_cast<float>(bar * 4), 6.8f, static_cast<float>(book.at(bar * 2).bass) + book.key, book.tender() ? 0.45f : 0.8f, 0, Stroke::Braam, Consonant::None});
        return out;
    }
    case Track::Rise: {
        Line out;
        if (section + 1 < book.work.sections() && book.work.cueOf(section + 1).force > cue.force + 0.05f) out.push_back({cut - 4, 4, 60, (0.3f + 0.5f * book.work.cueOf(section + 1).force) * (book.tender() ? 0.35f : 1.0f), 0, Stroke::Rise, Consonant::None});
        return out;
    }
    }
    return {};
}

float entryOf(const Work &work, int section, Track track) {
    const Cue &cue = work.cueOf(section);
    if (section % 2 == 1 || cue.force >= 0.78f || work.cueOf(section + 1).force - cue.force < 0.16f) return 0;
    switch (track) {
    case Track::SecondsBack:
    case Track::ViolasFront:
    case Track::Flutes: return 8;
    case Track::HornThree:
    case Track::HornFour:
    case Track::Clarinets:
    case Track::AltosRight:
    case Track::TenorsRight:
    case Track::PulseCentre:
    case Track::OrganRight: return cue.force > 0.3f ? 8 : 12;
    case Track::ViolinsBack:
    case Track::Oboe:
    case Track::DrumFrontRight:
    case Track::DrumRearLeft:
    case Track::PulseRight: return 16;
    case Track::BassesBack:
    case Track::TromboneOne:
    case Track::TromboneTwo:
    case Track::BassTrombone:
    case Track::Tuba:
    case Track::TrumpetThree:
    case Track::OrganPedal:
    case Track::DrumRearRight: return 16;
    case Track::SideDrum: return 20;
    default: return 0;
    }
}

float lowestOf(Track track) {
    if (track <= Track::SecondsBack || track == Track::SoloViolin || track == Track::PulseLeft) return 55;
    if (track <= Track::ViolasBack || track == Track::PulseRight) return 48;
    if (track >= Track::TrumpetOne && track <= Track::TrumpetThree) return 52;
    if (track == Track::TromboneOne || track == Track::TromboneTwo) return 40;
    if (track == Track::Flutes) return 60;
    if (track == Track::Oboe) return 52;
    if (track == Track::Clarinets) return 50;
    if (track == Track::SopranosLeft || track == Track::SopranosRight || track == Track::SoloVoice) return 57;
    if (track == Track::AltosLeft || track == Track::AltosRight) return 52;
    if (track == Track::TenorsLeft || track == Track::TenorsRight) return 45;
    return 0;
}

bool withdraws(Track track) {
    switch (track) {
    case Track::TrumpetOne:
    case Track::TrumpetTwo:
    case Track::TrumpetThree:
    case Track::TromboneOne:
    case Track::TromboneTwo:
    case Track::BassTrombone:
    case Track::Tuba:
    case Track::SopranosRight:
    case Track::TenorsRight:
    case Track::BassVoicesRight:
    case Track::FarChoir:
    case Track::OrganRight:
    case Track::OrganPedal:
    case Track::DrumFrontRight:
    case Track::DrumRearLeft:
    case Track::DrumRearRight:
    case Track::BassDrum:
    case Track::SideDrum: return true;
    default: return false;
    }
}

float shapeOf(const Work &work, int section, float beat) {
    const float force = work.cueOf(section).force, u = beat / kSectionBeats;
    if (section % 2 == 0 && section + 1 < work.sections() && work.cueOf(section + 1).force - force >= 0.08f) return 0.74f + 0.26f * u;
    if (force >= 0.84f) return beat < 7 ? 1.0f : beat < 16 ? 0.62f + 0.18f * (beat - 7) / 9 : 0.84f + 0.16f * std::min((beat - 16) / 8, 1.0f);
    return 0.86f + 0.14f * std::sin(3.14159f * std::min(u * 1.1f, 1.0f));
}

}

int lanesOf(Track track) {
    switch (track) {
    case Track::Flutes:
    case Track::Clarinets:
    case Track::Bassoons:
    case Track::OrganLeft:
    case Track::OrganRight: return 2;
    default: return 1;
    }
}

bool struck(Track track) {
    switch (track) {
    case Track::Piano:
    case Track::Harp:
    case Track::Celesta:
    case Track::TubularBells:
    case Track::Timpani:
    case Track::DrumFrontLeft:
    case Track::DrumFrontRight:
    case Track::DrumRearLeft:
    case Track::DrumRearRight:
    case Track::BassDrum:
    case Track::SideDrum:
    case Track::Cymbals:
    case Track::Tamtam:
    case Track::Braam:
    case Track::Rise: return true;
    default: return false;
    }
}

namespace {

class Arranged final : public Sheet {
public:
    explicit Arranged(const Composition &composition) : work_(composition) {}

    int sections() const override { return work_.sections(); }
    double beat() const override { return 60 / work_.text.tempo; }

    std::vector<Event> written(int section, Track track, int lane) const override {
        if (section < 0 || section >= sections()) return {};
        const auto read = [&](const Cue &cue) {
            Book book(work_, section, cue);
            book.dice += static_cast<std::uint32_t>(track) * 104729u + static_cast<std::uint32_t>(lane) * 1299709u;
            return page(book, track, lane);
        };
        const Cue &cue = work_.cueOf(section);
        Line raw = read(cue), out;
        if (cue.relay) {
            Cue later = cue;
            later.lead = cue.relay;
            raw = without(raw, kSectionBeats / 2, 2 * kSectionBeats);
            for (const Event &e : without(read(later), 0, kSectionBeats / 2)) raw.push_back(e);
        }
        if (cue.lift != 0) {
            Line split;
            for (Event e : raw) {
                if (!struck(track) && e.start < kSectionBeats / 2 && e.start + e.length > kSectionBeats / 2) {
                    Event rest = e;
                    rest.start = kSectionBeats / 2;
                    rest.length = e.start + e.length - rest.start;
                    e.length = rest.start - e.start;
                    split.push_back(e);
                    e = rest;
                }
                if (e.start >= kSectionBeats / 2 && e.stroke != Stroke::Rise && e.stroke != Stroke::Taiko) e.pitch += cue.lift;
                split.push_back(e);
            }
            raw = split;
        }
        const bool hit = struck(track);
        if (work_.arrives(section) && withdraws(track) && !(cue.lead & Trumpet && track <= Track::TrumpetTwo)) raw = without(raw, 8, 16);
        const float cut = work_.cutOf(section), entry = entryOf(work_, section, track);
        for (const Hush &h : work_.text.hushes)
            if (h.section == section) raw = without(raw, h.from, h.to);
        const bool closing = section == sections() - 1;
        for (Event e : raw) {
            if (e.start >= cut || e.start + (hit ? 0.0f : e.length) <= entry + (hit ? -0.01f : 0.01f)) continue;
            while (!hit && e.pitch < lowestOf(track)) e.pitch += 12;
            if (!hit) {
                const float end = std::min(e.start + e.length, cut);
                e.start = std::max(e.start, entry);
                e.length = end - e.start;
                if (e.length < 0.06f) continue;
            }
            e.level = std::min(e.level * shapeOf(work_, section, e.start) * (entry > 0 ? 0.7f + 0.3f * std::min((e.start - entry) / 6, 1.0f) : 1.0f), 1.0f);
            if (closing) e.level *= 1 - 0.45f * std::clamp((e.start - 20) / 12, 0.0f, 1.0f);
            if (e.level > 0.004f) out.push_back(e);
        }
        arrange(out);
        return out;
    }

    float forceAt(double seconds) const override {
        const double at = std::clamp(seconds / (kSectionBeats * beat()), 0.0, static_cast<double>(sections()) - 1e-6);
        const int k = static_cast<int>(at);
        const float u = static_cast<float>(at - k), now = work_.cueOf(k).force, next = k + 1 < sections() ? work_.cueOf(k + 1).force : 0.15f, before = k > 0 ? work_.cueOf(k - 1).force : 0.1f;
        const float settle = std::clamp(1 - u / 0.06f, 0.0f, 1.0f);
        const auto eased = [](float x) {
            const float t = std::clamp(x, 0.0f, 1.0f);
            return t * t * (3 - 2 * t);
        };
        const float turn = next > now ? 0.6f * eased((u - 0.45f) / 0.55f) : 0.45f * eased((u - 0.84f) / 0.16f);
        return now * (0.88f + 0.12f * u) * (1 - turn) + next * turn + (work_.arrives(k) ? 0.0f : (before - now) * 0.25f * settle * settle);
    }

    float softens(Track track) const override {
        if (!work_.text.tender) return 0;
        if (track <= Track::SecondsBack) return 3000;
        switch (track) {
        case Track::SoloViolin: return 3400;
        case Track::Oboe:
        case Track::Flutes: return 3600;
        case Track::TrumpetOne:
        case Track::TrumpetTwo:
        case Track::TrumpetThree: return 3200;
        case Track::PulseLeft:
        case Track::PulseCentre:
        case Track::PulseRight: return 2600;
        case Track::Cymbals:
        case Track::Tamtam: return 5000;
        default: return 0;
        }
    }

private:
    Work work_;
};

}

std::shared_ptr<const Sheet> arranged(const Composition &composition) { return std::make_shared<Arranged>(composition); }

}
