#include "craft.hpp"
#include "score.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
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

}

int main() {
    using namespace starfarer;
    const Craft ship = craft();
    shape(ship.hull, "the hull");
    shape(ship.ring, "the ring");
    shape(ship.frame, "the frame");
    shape(ship.nozzles, "the nozzles");
    for (std::uint32_t seed : {3u, 17u, 45u}) shape(asteroid(seed, 4, 1), "asteroid " + std::to_string(seed));

    std::array<std::array<Samples, kParts>, kSections> stems;
    std::atomic<int> next{0};
    std::vector<std::thread> hands;
    for (unsigned k = 0; k < std::clamp(std::thread::hardware_concurrency() / 2, 2u, 4u); ++k)
        hands.emplace_back([&] {
            for (int i; (i = next++) < kSections * kParts;) stems[static_cast<std::size_t>(i / kParts)][static_cast<std::size_t>(i % kParts)] = stem(i / kParts, i % kParts);
        });
    for (auto &hand : hands) hand.join();

    const auto section = static_cast<std::size_t>(kSection * kRate);
    std::vector<float> whole(section * kSections + static_cast<std::size_t>(kTail * kRate) + 1, 0.0f);
    std::array<double, kSections> force{};
    for (std::size_t s = 0; s < kSections; ++s) {
        int playing = 0;
        for (const Samples &part : stems[s]) {
            if (part.empty()) continue;
            ++playing;
            check(peak(part) > 0.05 && peak(part) <= 1.0, "a part of section " + std::to_string(s) + " is heard and never clips", peak(part));
            check(level(part, part.size() - 480, part.size()) < 0.01, "it has died away at its end", level(part, part.size() - 480, part.size()));
            for (std::size_t i = 0; i < part.size() && s * section + i < whole.size(); ++i) whole[s * section + i] += part[i];
        }
        check(playing >= 4, "section " + std::to_string(s) + " is an ensemble", playing);
        force[s] = level(whole, s * section + section / 8, (s + 1) * section);
    }
    double quietest = 1;
    for (std::size_t from = 4 * kRate; from + kRate < section * kSections; from += kRate) quietest = std::min(quietest, level(whole, from, from + kRate));
    check(quietest > 0.01, "the music never falls silent before its end", quietest);
    check(force[3] > force[0] * 1.5, "the flight through the stones is stronger than the opening", force[3] / force[0]);
    check(force[4] < force[3] * 0.75, "the silence is quieter than the stones", force[4] / force[3]);
    check(force[6] > force[4] * 1.3, "the open heavens rise above the silence", force[6] / force[4]);

    for (const auto &[name, sound] : {std::pair<const char *, Samples>{"the ship's passage", passage(9, 1)}, {"the drive", reactor(14, 5)}, {"a boulder", boulder(3.4f, 2)}, {"a discharge", discharge(3)}})
        check(peak(sound) > 0.4 && peak(sound) <= 1.0, std::string(name) + " is full and never clips", peak(sound));
    const Samples drive = reactor(14, 5);
    check(std::abs(drive.front() - drive.back()) < 0.12, "the drive's loop closes without a click", std::abs(drive.front() - drive.back()));
    check(discharge(3) == discharge(3), "a sound is the same every time it is made", 1);
    std::printf("starfarer: %d failed\n", failures);
    return failures ? 1 : 0;
}
