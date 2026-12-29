#include "audio/mixer.hpp"
#include "craft.hpp"
#include "longlight.hpp"
#include "orchestra.hpp"
#include "score.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const std::string &what, double value) {
    std::printf("%s %s (%.4f)\n", ok ? "ok  " : "FAIL", what.c_str(), value);
    if (!ok) ++failures;
}

constexpr int kRate = 48000;

double level(const std::vector<float> &x, std::size_t from, std::size_t to) {
    double sum = 0;
    to = std::min(to, x.size());
    for (std::size_t i = from; i < to; ++i) sum += static_cast<double>(x[i]) * x[i];
    return to > from ? std::sqrt(sum / static_cast<double>(to - from)) : 0;
}

double peak(const std::vector<float> &x) {
    double most = 0;
    for (float v : x) most = std::isfinite(v) ? std::max(most, std::abs(static_cast<double>(v))) : 1e9;
    return most;
}

void shape(const nvmen::render::MeshData &mesh, const std::string &name) {
    check(mesh.vertexCount() > 100 && mesh.indices.size() % 3 == 0 && !mesh.indices.empty(), name + " has whole triangles", static_cast<double>(mesh.indices.size() / 3));
    std::size_t outside = 0, crooked = 0;
    for (auto index : mesh.indices) outside += index >= mesh.vertexCount();
    for (std::size_t k = 0; k < mesh.vertexCount(); ++k) {
        const float *v = &mesh.vertices[k * nvmen::render::kVertexFloats];
        const float n = v[3] * v[3] + v[4] * v[4] + v[5] * v[5];
        crooked += !(n > 0.98f && n < 1.02f) || !std::isfinite(v[0] + v[1] + v[2]);
    }
    check(outside == 0, name + " names only its own points", static_cast<double>(outside));
    check(crooked == 0, name + " has unit normals everywhere", static_cast<double>(crooked));
}

using namespace starfarer;

void pages() {
    int notes = 0, outside = 0, crossed = 0, wild = 0;
    std::array<int, kTracks> heard{};
    for (int t = 0; t < kTracks; ++t)
        for (int lane = 0; lane < lanesOf(static_cast<Track>(t)); ++lane)
            for (int s = 0; s < kSections; ++s) {
                const std::vector<Event> page = written(s, static_cast<Track>(t), lane);
                heard[static_cast<std::size_t>(t)] += page.empty() ? 0 : 1;
                for (std::size_t k = 0; k < page.size(); ++k) {
                    const Event &e = page[k];
                    ++notes;
                    outside += e.start < -0.001f || e.start >= kSectionBeats || (!struck(static_cast<Track>(t)) && e.start + e.length > kSectionBeats + 0.01f);
                    wild += !(e.pitch >= 20 && e.pitch <= 108) || !(e.level > 0 && e.level <= 1.001f) || !(e.length > 0);
                    if (k + 1 < page.size() && !struck(static_cast<Track>(t))) crossed += e.start + e.length > page[k + 1].start + 0.01f;
                }
            }
    check(notes > 20000, "the hour is written out in notes", notes);
    check(outside == 0, "every note begins inside its section and sustained ones end there", outside);
    check(wild == 0, "every note has a playable pitch, level and length", wild);
    check(crossed == 0, "a sustained lane never plays two notes at once", crossed);
    check(*std::min_element(heard.begin(), heard.end()) > 0, "every track has something to play", *std::min_element(heard.begin(), heard.end()));
    int silences = 0, broken = 0;
    for (int s = 0; s + 1 < kSections; ++s) {
        float last = 0;
        for (int t = 0; t < kTracks; ++t)
            for (int lane = 0; lane < lanesOf(static_cast<Track>(t)); ++lane)
                for (const Event &e : written(s, static_cast<Track>(t), lane)) last = std::max(last, struck(static_cast<Track>(t)) ? e.start : e.start + e.length);
        if (last > kSectionBeats - 1) continue;
        ++silences;
        broken += forceAt((s + 1.1) * kSection) < 0.75 || forceAt((s + 1.1) * kSection) < forceAt((s + 0.3) * kSection) + 0.04;
    }
    check(silences >= 10, "the orchestra holds its breath before its great arrivals", silences);
    check(broken == 0, "each held breath is answered at full strength", broken);
    check(kTracks == 60, "sixty tracks play", kTracks);
}

std::vector<int> chosen(int track) {
    int first = -1, strongest = -1;
    for (int s = 0; s < kSections; ++s) {
        std::size_t count = 0;
        for (int lane = 0; lane < lanesOf(static_cast<Track>(track)); ++lane) count += written(s, static_cast<Track>(track), lane).size();
        if (count == 0) continue;
        if (first < 0) first = s;
        if (strongest < 0 || forceAt((s + 0.5) * kSection) > forceAt((strongest + 0.5) * kSection)) strongest = s;
    }
    return first == strongest ? std::vector<int>{first} : std::vector<int>{first, strongest};
}

void playing() {
    struct Result {
        double peak = 0, level = 0;
        int section = 0;
    };
    std::array<std::vector<Result>, kTracks> results;
    std::atomic<int> next{0};
    std::vector<std::thread> hands;
    for (int k = 0; k < 4; ++k)
        hands.emplace_back([&] {
            for (int t; (t = next++) < kTracks;)
                for (int s : chosen(t)) {
                    if (s < 0) continue;
                    Orchestra orchestra(0, s * kSection);
                    std::vector<float> sound(static_cast<std::size_t>(kSection * kRate));
                    orchestra.perform(t, sound.data(), static_cast<int>(sound.size()));
                    results[static_cast<std::size_t>(t)].push_back({peak(sound), level(sound, 0, sound.size()), s});
                }
        });
    for (auto &hand : hands) hand.join();
    const Orchestra names(0);
    for (int t = 0; t < kTracks; ++t)
        for (const Result &r : results[static_cast<std::size_t>(t)])
            check(r.level > 0.0004 && r.peak > 0.01 && r.peak < 1.0, std::string(names.nameOf(t)) + " are heard and never clip in section " + std::to_string(r.section), r.peak);
}

void seeking() {
    const auto strikesFirst = [](int s, Track track) {
        const std::vector<Event> page = written(s, track, 0);
        return std::any_of(page.begin(), page.end(), [](const Event &e) { return e.start == 0 && e.level > 0.3f && e.stroke != Stroke::Rise; });
    };
    int section = -1;
    for (int s = 2; s < kSections && section < 0; ++s)
        if (strikesFirst(s, Track::DrumFrontLeft) && strikesFirst(s, Track::Timpani)) section = s;
    check(section > 0, "drums and timpani begin a section together", section);
    if (section < 0) return;
    Orchestra orchestra(0);
    std::vector<float> before(8 * 512);
    for (int t = kTracks - 1; t >= 0; --t) orchestra.perform(t, before.data(), static_cast<int>(before.size()));
    orchestra.jump(section * kSection - 0.05);
    std::array<std::vector<float>, 2> after;
    for (std::size_t k = 0; k < 2; ++k) {
        after[k].resize(kRate);
        orchestra.perform(static_cast<int>(k == 0 ? Track::DrumFrontLeft : Track::Timpani), after[k].data(), kRate);
    }
    std::array<int, 2> onset{};
    for (std::size_t k = 0; k < 2; ++k) {
        const auto loudest = [&](int from, int to) {
            float most = 0;
            for (int i = from; i < to; ++i) most = std::max(most, std::abs(after[k][static_cast<std::size_t>(i)]));
            return most;
        };
        const float ringing = loudest(0, kRate / 25), struck = loudest(kRate / 25, kRate / 5);
        check(struck > ringing * 1.5f, "the first beat stands out of what still rings", struck / std::max(ringing, 0.0001f));
        while (onset[k] < kRate && std::abs(after[k][static_cast<std::size_t>(onset[k])]) < std::max(0.02f, ringing * 1.1f)) ++onset[k];
    }
    for (int at : onset) check(std::abs(at - kRate / 20) < kRate / 100, "a track strikes on the beat it was sent to", static_cast<double>(at - kRate / 20) / kRate);
}

void live() {
    using namespace std::chrono;
    Orchestra orchestra(3);
    const auto waiting = [&] {
        const auto from = steady_clock::now();
        while (!orchestra.ready() && steady_clock::now() - from < seconds(10)) std::this_thread::sleep_for(milliseconds(1));
        return duration<double>(steady_clock::now() - from).count();
    };
    const double first = waiting();
    check(orchestra.ready(), "the orchestra is ready to begin", first);
    std::vector<std::shared_ptr<nvmen::audio::Generator>> players;
    for (int t = 0; t < orchestra.tracks(); ++t) players.push_back(orchestra.player(t));
    std::vector<float> block(256);
    double song = 0, heard = 0;
    const auto listen = [&](double length, bool playing) {
        heard = 0;
        for (int k = 0; k < static_cast<int>(length * kRate / 256); ++k) {
            if (k % 16 == 0) {
                waiting();
                orchestra.follow(song, playing);
            }
            for (auto &player : players) {
                player->render(block.data(), 256, kRate);
                heard = std::max(heard, peak(block));
            }
            if (playing) song += 256.0 / kRate;
        }
    };
    listen(2, true);
    check(std::abs(orchestra.position() - song) < 0.02, "the music keeps to the voyage", orchestra.position() - song);
    song = 9 * kSection;
    listen(2, true);
    check(std::abs(orchestra.position() - song) < 0.02, "it follows a leap", orchestra.position() - song);
    check(heard > 0.05, "it sounds after the leap", heard);
    listen(3, false);
    listen(0.5, false);
    check(heard < 0.001, "it rests when the voyage is paused", heard);
    listen(2, true);
    check(heard > 0.05 && std::abs(orchestra.position() - song) < 0.02, "it returns afterwards", heard);
    check(orchestra.late() == 0, "no track was ever late", orchestra.late());
}

struct Told final : nvmen::audio::Generator {
    std::vector<float> sound;
    std::size_t at = 0;
    void render(float *mono, int frames, int) override {
        for (int i = 0; i < frames; ++i) mono[i] = at < sound.size() ? sound[at++] : 0.0f;
    }
};

double alikeAbove(const std::vector<float> &x, double cutoff) {
    std::array<nvmen::audio::Biquad, 2> filters;
    for (auto &f : filters) f.set(nvmen::audio::BiquadCoefficients::highPass(kRate, cutoff, 0.7071));
    double left = 0, right = 0, both = 0;
    for (std::size_t i = 0; i + 1 < x.size(); i += 2) {
        const double l = filters[0].process(x[i]), r = filters[1].process(x[i + 1]);
        left += l * l;
        right += r * r;
        both += l * r;
    }
    return both / std::sqrt(left * right + 1e-20);
}

std::vector<float> atTheEars(const std::vector<float> &speakers, float halfAngle) {
    using namespace nvmen::audio;
    const Head head;
    std::array<Ears, 2> ears;
    for (std::size_t k = 0; k < 2; ++k) {
        ears[k].configure(head, kRate);
        ears[k].place(binaural(head, directionOf({}, {std::sin(halfAngle) * (k == 0 ? -1.0f : 1.0f), 0, -std::cos(halfAngle)}), 0), 1);
    }
    std::vector<float> out(speakers.size());
    for (std::size_t i = 0; i + 1 < out.size(); i += 2) {
        float a = 0, b = 0, c = 0, d = 0;
        ears[0].process(speakers[i], a, b);
        ears[1].process(speakers[i + 1], c, d);
        out[i] = a + c;
        out[i + 1] = b + d;
    }
    return out;
}

std::array<std::shared_ptr<Told>, kTracks> performed(double from, int frames) {
    std::array<std::shared_ptr<Told>, kTracks> tracks;
    std::atomic<int> next{0};
    std::vector<std::thread> hands;
    Orchestra orchestra(0, from);
    for (int h = 0; h < 4; ++h)
        hands.emplace_back([&] {
            for (int t; (t = next++) < kTracks;) {
                auto told = std::make_shared<Told>();
                told->sound.resize(static_cast<std::size_t>(frames));
                orchestra.perform(t, told->sound.data(), frames);
                tracks[static_cast<std::size_t>(t)] = told;
            }
        });
    for (auto &hand : hands) hand.join();
    return tracks;
}

std::vector<float> mixed(const std::array<std::shared_ptr<Told>, kTracks> &tracks, double from, int frames, float speakers) {
    using namespace nvmen::audio;
    const Orchestra names(0);
    MixerSettings settings;
    settings.sampleRate = kRate;
    settings.maxVoices = 160;
    settings.delayLines = 96;
    Mixer mixer(settings);
    ReverbZone zone;
    zone.centre = {kHall.x, kHall.y, kHall.z};
    zone.inner = kHall.inner;
    zone.outer = kHall.outer;
    zone.settings = {kHall.size, kHall.decay, kHall.damping, kHall.preDelay, kHall.wet, kHall.diffusion, kHall.drift, kHall.lowCut};
    zone.room = {kHall.halfX, kHall.halfY, kHall.halfZ};
    zone.reflectivity = kHall.reflectivity;
    mixer.setZones(std::span<const ReverbZone>(&zone, 1));
    mixer.setBusReverbSend(Bus::Music, kHall.send);
    mixer.setSpeakers(speakers);
    CompressorSettings even, ceiling;
    even.enabled = ceiling.enabled = ceiling.limiter = true;
    even.threshold = kHall.threshold;
    even.ratio = kHall.ratio;
    even.knee = 8;
    even.attack = kHall.attack;
    even.release = kHall.release;
    even.makeup = kHall.makeup;
    ceiling.threshold = kHall.ceiling;
    ceiling.attack = 0.0015f;
    ceiling.release = 0.12f;
    mixer.setBusCompressor(Bus::Music, even);
    mixer.setBusCompressor(Bus::Master, ceiling);
    for (int t = 0; t < kTracks; ++t) {
        const Seat seat = names.seatAt(t, from);
        PlayOptions options;
        options.bus = Bus::Music;
        options.volume = seat.level;
        options.emitter.enabled = true;
        options.emitter.delay = true;
        options.emitter.position = {seat.x, seat.y, seat.z};
        options.emitter.minDistance = seat.near;
        options.emitter.maxDistance = 400;
        tracks[static_cast<std::size_t>(t)]->at = 0;
        mixer.play(std::shared_ptr<Generator>(tracks[static_cast<std::size_t>(t)]), options);
    }
    std::vector<float> out(static_cast<std::size_t>(frames) * 2);
    for (int i = 0; i < frames; i += 256) mixer.render(out.data() + 2 * i, 256, 2);
    return out;
}

void hall() {
    constexpr float kLaptop = 13 * 3.14159265f / 180;
    std::array<double, 2> loud{};
    int great = 1;
    while (great < kSections - 1 && forceAt((great + 0.1) * kSection) < 0.9) ++great;
    for (std::size_t k = 0; k < 2; ++k) {
        const int section = k == 0 ? 0 : great, frames = kRate * 8 / 256 * 256;
        const auto tracks = performed(section * kSection, frames);
        const std::vector<float> plain = mixed(tracks, section * kSection, frames, 0), wide = mixed(tracks, section * kSection, frames, kLaptop);
        const std::string where = " in section " + std::to_string(section);
        const double before = alikeAbove(atTheEars(plain, kLaptop), 300), after = alikeAbove(atTheEars(wide, kLaptop), 300);
        check(alikeAbove(plain, 200) < 0.4, "the two sides of the hall play different music" + where, alikeAbove(plain, 200));
        check(before > after + 0.25, "close speakers alone would melt the hall together at the ears" + where, before);
        check(after < 0.45, "the ears hear a wide hall from a laptop's speakers" + where, after);
        check(peak(plain) * 0.72 < 0.98 && peak(wide) * 0.72 < 0.98, "the whole orchestra stays within the headroom of the master volume", std::max(peak(plain), peak(wide)));
        loud[k] = level(plain, 0, plain.size());
    }
    check(loud[1] > loud[0] * 1.5, "the full orchestra towers over the opening", loud[1] / loud[0]);
}

constexpr std::array<std::pair<const char *, std::array<int, 2>>, 14> kFamilies{{
    {"violins", {0, 4}}, {"low strings", {5, 10}}, {"horns", {11, 14}}, {"trumpets", {15, 17}}, {"low brass", {18, 21}}, {"woodwinds", {22, 25}}, {"choir", {26, 34}}, {"soloists", {35, 37}},
    {"piano and harp", {38, 41}}, {"organ", {42, 44}}, {"drums", {45, 50}}, {"snare and cymbals", {51, 53}}, {"running strings", {54, 56}}, {"deep brass", {57, 59}},
}};

struct Heard {
    double families = 0, least = 0, loud = 0, shrill = 0, strikes = 0;
    std::array<double, kFamilies.size()> share{};
};

Heard heardIn(int section) {
    constexpr int kBands = 5, kWindows = 25;
    using Bands = std::array<std::array<double, kBands>, kWindows>;
    std::array<Bands, kFamilies.size()> energy{};
    Orchestra orchestra(0, section * kSection);
    std::vector<float> sound(static_cast<std::size_t>(kWindows * kRate)), whole(sound.size());
    for (std::size_t f = 0; f < kFamilies.size(); ++f)
        for (int t = kFamilies[f].second[0]; t <= kFamilies[f].second[1]; ++t) {
            orchestra.perform(t, sound.data(), static_cast<int>(sound.size()));
            const Seat seat = orchestra.seatOf(t);
            const double away = std::sqrt(static_cast<double>(seat.x * seat.x + seat.y * seat.y + seat.z * seat.z)), gain = seat.level * std::min(seat.near / std::max(away, 0.1), 1.0);
            std::array<std::array<nvmen::audio::Biquad, 2>, kBands> filters;
            for (int b = 0; b < kBands; ++b) {
                filters[static_cast<std::size_t>(b)][0].set(nvmen::audio::BiquadCoefficients::highPass(kRate, 212.0 * std::pow(2.0, b), 0.7071));
                filters[static_cast<std::size_t>(b)][1].set(nvmen::audio::BiquadCoefficients::lowPass(kRate, 424.0 * std::pow(2.0, b), 0.7071));
            }
            for (std::size_t i = 0; i < sound.size(); ++i) whole[i] += static_cast<float>(sound[i] * gain);
            for (std::size_t i = 0; i < sound.size(); ++i)
                for (std::size_t b = 0; b < kBands; ++b) {
                    const double y = filters[b][1].process(filters[b][0].process(static_cast<float>(sound[i] * gain)));
                    energy[f][i / kRate][b] += y * y;
                }
        }
    Heard out;
    double high = 0, all = 0;
    nvmen::audio::Biquad top;
    top.set(nvmen::audio::BiquadCoefficients::highPass(kRate, 3500, 0.7071));
    for (float v : whole) {
        const double y = top.process(v);
        high += y * y;
        all += static_cast<double>(v) * v;
    }
    out.shrill = high / (all + 1e-12);
    for (int t = 0; t < kTracks; ++t)
        if (struck(static_cast<Track>(t)) || (t >= static_cast<int>(Track::PulseLeft) && t <= static_cast<int>(Track::PulseRight))) out.strikes += static_cast<double>(written(section, static_cast<Track>(t), 0).size()) / kSection;
    out.least = 99;
    for (std::size_t w = 0; w < kWindows; ++w) {
        int count = 0;
        std::array<double, kBands> sums{};
        for (const Bands &e : energy)
            for (std::size_t b = 0; b < kBands; ++b) sums[b] += e[w][b];
        for (double e : sums) out.loud += e;
        for (std::size_t f = 0; f < kFamilies.size(); ++f) {
            bool on = false;
            for (std::size_t b = 0; b < kBands; ++b) on = on || (sums[b] > 1e-3 && energy[f][w][b] > 0.08 * sums[b]);
            count += on;
            out.share[f] += on / static_cast<double>(kWindows);
        }
        out.families += count / static_cast<double>(kWindows);
        out.least = std::min(out.least, static_cast<double>(count));
    }
    out.loud = std::sqrt(out.loud / (kWindows * static_cast<double>(kRate)));
    return out;
}

void bright(int section) {
    Orchestra orchestra(0, section * kSection);
    std::vector<float> sound(static_cast<std::size_t>(20 * kRate));
    std::vector<std::pair<double, std::string>> all;
    double sum = 0;
    for (int t = 0; t < kTracks; ++t) {
        orchestra.perform(t, sound.data(), static_cast<int>(sound.size()));
        const Seat seat = orchestra.seatOf(t);
        const double away = std::sqrt(static_cast<double>(seat.x * seat.x + seat.y * seat.y + seat.z * seat.z)), gain = seat.level * std::min(seat.near / std::max(away, 0.1), 1.0);
        nvmen::audio::Biquad top;
        top.set(nvmen::audio::BiquadCoefficients::highPass(kRate, 3500, 0.7071));
        double high = 0, whole = 0;
        for (float v : sound) {
            const double y = top.process(v);
            high += y * y * gain * gain;
            whole += static_cast<double>(v) * v * gain * gain;
        }
        sum += high;
        all.emplace_back(high, std::string(orchestra.nameOf(t)) + " (" + std::to_string(static_cast<int>(100 * high / (whole + 1e-12))) + "% of its own)");
    }
    std::sort(all.rbegin(), all.rend());
    for (int k = 0; k < 14; ++k) std::printf("section %d: %4.1f%% %s\n", section, 100 * all[static_cast<std::size_t>(k)].first / sum, all[static_cast<std::size_t>(k)].second.c_str());
}

void report(int first, int last) {
    std::vector<Heard> all(static_cast<std::size_t>(last - first));
    std::atomic<int> next{0};
    std::vector<std::thread> hands;
    for (int h = 0; h < 4; ++h)
        hands.emplace_back([&] {
            for (int k; (k = next++) < last - first;) all[static_cast<std::size_t>(k)] = heardIn(first + k);
        });
    for (auto &hand : hands) hand.join();
    for (int k = 0; k < last - first; ++k) {
        const Heard &h = all[static_cast<std::size_t>(k)];
        std::printf("section %3d force %.2f loud %.4f above 3.5 kHz %.1f%% strikes %.1f/s families %.1f least %.0f:", first + k, forceAt((first + k + 0.5) * kSection), h.loud, 100 * h.shrill, h.strikes, h.families, h.least);
        for (std::size_t f = 0; f < kFamilies.size(); ++f)
            if (h.share[f] > 0.05) std::printf(" %s %.0f%%", kFamilies[f].first, 100 * h.share[f]);
        std::printf("\n");
    }
}

void balance() {
    std::array<std::array<double, 2>, kTracks> found{};
    std::atomic<int> next{0};
    std::vector<std::thread> hands;
    for (int h = 0; h < 4; ++h)
        hands.emplace_back([&] {
            for (int t; (t = next++) < kTracks;) {
                const std::vector<int> best = chosen(t);
                if (best.back() < 0) continue;
                Orchestra orchestra(0, best.back() * kSection);
                std::vector<float> sound(static_cast<std::size_t>(kSection * kRate));
                orchestra.perform(t, sound.data(), static_cast<int>(sound.size()));
                std::vector<double> windows;
                for (std::size_t i = 0; i + kRate / 2 <= sound.size(); i += kRate / 2) windows.push_back(level(sound, i, i + kRate / 2));
                std::sort(windows.begin(), windows.end());
                const Seat seat = orchestra.seatOf(t);
                const double away = std::sqrt(static_cast<double>(seat.x * seat.x + seat.y * seat.y + seat.z * seat.z)), gain = seat.level * std::min(seat.near / std::max(away, 0.1), 1.0);
                found[static_cast<std::size_t>(t)] = {windows[windows.size() * 8 / 10] * gain, peak(sound) * gain};
            }
        });
    for (auto &hand : hands) hand.join();
    const Orchestra names(0);
    for (int t = 0; t < kTracks; ++t) std::printf("track %2d %.5f peak %.4f %s\n", t, found[static_cast<std::size_t>(t)][0], found[static_cast<std::size_t>(t)][1], names.nameOf(t));
}

void middle(int section) {
    const int frames = kRate * 8 / 256 * 256;
    const auto tracks = performed(section * kSection, frames);
    const Orchestra names(0);
    double whole = 0;
    std::vector<std::tuple<double, double, int>> all;
    for (int t = 0; t < kTracks; ++t) {
        std::array<std::shared_ptr<Told>, kTracks> alone;
        for (auto &told : alone) {
            told = std::make_shared<Told>();
            told->sound.assign(static_cast<std::size_t>(frames), 0.0f);
        }
        alone[static_cast<std::size_t>(t)] = tracks[static_cast<std::size_t>(t)];
        const std::vector<float> sound = mixed(alone, section * kSection, frames, 0);
        std::array<nvmen::audio::Biquad, 2> high;
        for (auto &h : high) h.set(nvmen::audio::BiquadCoefficients::highPass(kRate, 200, 0.7071));
        double both = 0, energy = 0;
        for (std::size_t i = 0; i < sound.size(); i += 2) {
            const double l = high[0].process(sound[i]), r = high[1].process(sound[i + 1]);
            both += l * r;
            energy += 0.5 * (l * l + r * r);
        }
        whole += energy;
        all.emplace_back(both, energy, t);
    }
    std::sort(all.rbegin(), all.rend());
    for (std::size_t k = 0; k < 10; ++k) std::printf("%6.3f of likeness, %5.3f of energy: %s\n", std::get<0>(all[k]) / whole, std::get<1>(all[k]) / whole, names.nameOf(std::get<2>(all[k])));
}

void recorded(double from, double seconds, const char *file) {
    const int frames = static_cast<int>(seconds * kRate) / 256 * 256;
    const std::vector<float> sound = mixed(performed(from, frames), from, frames, 0);
    std::FILE *out = std::fopen(file, "wb");
    if (!out) return;
    const auto word = [&](std::uint32_t v, int bytes) {
        for (int k = 0; k < bytes; ++k) std::fputc(static_cast<int>(v >> (8 * k) & 255), out);
    };
    const auto size = static_cast<std::uint32_t>(sound.size() * 2);
    std::fputs("RIFF", out);
    word(36 + size, 4);
    std::fputs("WAVEfmt ", out);
    word(16, 4);
    word(1, 2);
    word(2, 2);
    word(kRate, 4);
    word(kRate * 4, 4);
    word(4, 2);
    word(16, 2);
    std::fputs("data", out);
    word(size, 4);
    for (float v : sound) word(static_cast<std::uint32_t>(static_cast<std::int32_t>(std::lround(std::clamp(v * 0.72f, -1.0f, 1.0f) * 32767))), 2);
    std::fclose(out);
}

}

int main(int argc, char **argv) {
    if (argc == 2 && std::string(argv[1]) == "balance") return balance(), 0;
    if (argc == 3 && std::string(argv[1]) == "middle") return middle(std::atoi(argv[2])), 0;
    if (argc == 5 && std::string(argv[1]) == "record") return recorded(std::atof(argv[2]), std::atof(argv[3]), argv[4]), 0;
    if (argc == 3 && std::string(argv[1]) == "bright") return bright(std::atoi(argv[2])), 0;
    if (argc == 2 && std::string(argv[1]) == "hall") {
        hall();
        return failures ? 1 : 0;
    }
    if (argc == 4 && std::string(argv[1]) == "report") {
        report(std::atoi(argv[2]), std::atoi(argv[3]));
        return 0;
    }
    const Craft ship = craft();
    shape(ship.hull, "the hull");
    shape(ship.ring, "the ring");
    shape(ship.frame, "the frame");
    shape(ship.nozzles, "the nozzles");
    for (std::uint32_t seed : {3u, 17u, 45u}) shape(asteroid(seed, 4), "asteroid " + std::to_string(seed));

    pages();
    playing();
    seeking();
    live();
    hall();

    for (const auto &[name, sound] : {std::pair<const char *, Samples>{"the ship's passage", passage(9, 1)}, {"the drive", reactor(14, 5)}, {"a boulder", boulder(3.4f, 2)}, {"a discharge", discharge(3)}})
        check(peak(sound) > 0.4 && peak(sound) <= 1.0, std::string(name) + " is full and never clips", peak(sound));
    const Samples drive = reactor(14, 5);
    check(std::abs(drive.front() - drive.back()) < 0.12, "the drive's loop closes without a click", std::abs(drive.front() - drive.back()));
    check(discharge(3) == discharge(3), "a sound is the same every time it is made", 1);
    std::printf("starfarer: %d failed\n", failures);
    return failures ? 1 : 0;
}
