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
        broken += forceAt((s + 1.1) * kSection) < 0.75 || forceAt((s + 1.1) * kSection) < forceAt((s + 0.3) * kSection) + 0.1;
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
            check(r.level > 0.001 && r.peak > 0.01 && r.peak < 1.0, std::string(names.nameOf(t)) + " are heard and never clip in section " + std::to_string(r.section), r.peak);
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
    for (std::size_t k = 0; k < 2; ++k)
        while (onset[k] < kRate && std::abs(after[k][static_cast<std::size_t>(onset[k])]) < 0.02f) ++onset[k];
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

void hall() {
    using namespace nvmen::audio;
    std::array<double, 2> loud{};
    for (std::size_t k = 0; k < 2; ++k) {
        MixerSettings settings;
        settings.sampleRate = kRate;
        settings.maxVoices = 160;
        settings.delayLines = 96;
        Mixer mixer(settings);
        ReverbZone zone;
        zone.inner = 200;
        zone.outer = 400;
        zone.settings.decay = 3.2f;
        zone.settings.wet = 1;
        zone.room = {17, 11, 28};
        zone.reflectivity = 0.62f;
        mixer.setZones(std::span<const ReverbZone>(&zone, 1));
        mixer.setBusReverbSend(Bus::Music, 0.32f);
        const int section = k == 0 ? 0 : 9, frames = kRate * 8 / 256 * 256;
        std::array<std::shared_ptr<Told>, kTracks> tracks;
        std::atomic<int> next{0};
        std::vector<std::thread> hands;
        Orchestra orchestra(0, section * kSection);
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
        for (int t = 0; t < kTracks; ++t) {
            const Seat seat = orchestra.seatOf(t);
            PlayOptions options;
            options.bus = Bus::Music;
            options.volume = seat.level;
            options.emitter.enabled = true;
            options.emitter.delay = true;
            options.emitter.position = {seat.x, seat.y, seat.z};
            options.emitter.minDistance = seat.near;
            options.emitter.maxDistance = 400;
            mixer.play(std::shared_ptr<Generator>(tracks[static_cast<std::size_t>(t)]), options);
        }
        std::vector<float> mixed(static_cast<std::size_t>(frames) * 2);
        for (int i = 0; i < frames; i += 256) mixer.render(mixed.data() + 2 * i, 256, 2);
        double left = 0, right = 0, both = 0;
        for (std::size_t i = 0; i + 1 < mixed.size(); i += 2) {
            left += static_cast<double>(mixed[i]) * mixed[i];
            right += static_cast<double>(mixed[i + 1]) * mixed[i + 1];
            both += static_cast<double>(mixed[i]) * mixed[i + 1];
        }
        const double alike = both / std::sqrt(left * right + 1e-20);
        check(alike < 0.8, "the two ears hear different halves of the hall in section " + std::to_string(section), alike);
        check(peak(mixed) < 1.4, "the whole orchestra stays within the headroom of the master volume", peak(mixed));
        loud[k] = level(mixed, 0, mixed.size());
    }
    check(loud[1] > loud[0] * 2.5, "the full orchestra towers over the opening", loud[1] / loud[0]);
}

}

int main() {
    const Craft ship = craft();
    shape(ship.hull, "the hull");
    shape(ship.ring, "the ring");
    shape(ship.frame, "the frame");
    shape(ship.nozzles, "the nozzles");
    for (std::uint32_t seed : {3u, 17u, 45u}) shape(asteroid(seed, 4, 1), "asteroid " + std::to_string(seed));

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
