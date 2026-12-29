#include "../check.hpp"
#include "music.hpp"
#include "valley.hpp"
#include "voices.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <map>
#include <string>
#include <thread>
#include <vector>

using nvmen::testing::check;
using namespace jurassic;

namespace {

constexpr float kFrame = 1.0f / 30;
const char *kNames[] = {"Allosaurus", "Brachiosaurus", "Stegosaurus", "Dryosaurus"};

void animals() {
    const float lengths[][2] = {{7.2f, 9.5f}, {15, 24}, {5.8f, 7.6f}, {3.4f, 5}};
    const float heights[][2] = {{2.4f, 3.4f}, {11.5f, 13.5f}, {2.8f, 4}, {1.3f, 1.9f}};
    for (int k = 0; k < kKinds; ++k) {
        const Beast made = beast(static_cast<Kind>(k), 7, 0.5f);
        const std::string name = kNames[k];
        nvmen::Bounds3 box;
        for (const auto *part : {&made.skin.mesh, &made.hard.mesh})
            for (std::size_t i = 0; i < part->vertexCount(); ++i) box.include(part->vertex(i).position);
        const Vec3 size = box.extent();
        check(size.z > lengths[k][0] && size.z < lengths[k][1], name + " has the length of its kind: " + std::to_string(size.z));
        check(box.upper.y > heights[k][0] && box.upper.y < heights[k][1], name + " has the height of its kind: " + std::to_string(box.upper.y));
        check(std::fabs(box.lower.y) < 0.05f, name + " stands on the ground: " + std::to_string(box.lower.y));
        std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
        bool finite = true, whole = made.skin.weights.size() == made.skin.mesh.vertexCount() && made.hard.weights.size() == made.hard.mesh.vertexCount();
        for (const float v : made.skin.mesh.vertices) finite = finite && std::isfinite(v);
        for (const Weights &w : made.skin.weights) {
            float sum = 0;
            for (float a : w.amounts) sum += a;
            whole = whole && std::fabs(sum - 1) < 1e-3f;
        }
        check(finite, name + " has only finite numbers");
        check(whole, name + ": every point hangs on its bones with a full weight");
        std::size_t outward = 0;
        for (std::size_t t = 0; t + 2 < made.skin.mesh.indices.size(); t += 3) {
            const auto a = made.skin.mesh.vertex(made.skin.mesh.indices[t]), b = made.skin.mesh.vertex(made.skin.mesh.indices[t + 1]), c = made.skin.mesh.vertex(made.skin.mesh.indices[t + 2]);
            outward += nvmen::dot(nvmen::cross(b.position - a.position, c.position - a.position), a.normal + b.normal + c.normal) > 0 ? 1 : 0;
        }
        const double share = static_cast<double>(outward) / static_cast<double>(made.skin.mesh.triangleCount());
        check(share > 0.975 || share < 0.025, name + ": the skin faces one way, share " + std::to_string(share));
    }
}

void story() {
    Valley valley(0.3f);
    check(valley.actors() == 16, "sixteen animals live in the valley");
    int trees = 0;
    bool dry = true;
    for (const Growth &g : valley.growth()) {
        trees += g.kind == Plant::Conifer ? 1 : 0;
        dry = dry && (g.kind == Plant::Horsetail || g.kind == Plant::Boulder || g.place.y > 0);
    }
    check(trees > 2000 && valley.growth().size() > 40000, "the forest is a forest: " + std::to_string(trees) + " conifers, " + std::to_string(valley.growth().size()) + " plants");
    check(dry, "land plants stand on dry land");
    const auto count = static_cast<std::size_t>(valley.actors());
    std::vector<float> strain(count, 0), slip(count, 0), sink(count, 0);
    std::vector<std::vector<Vec3>> before(count);
    float nearest = 1e9f, lowest = 1e9f, wettest = 1e9f, closest = 1e9f, fastest = 0;
    std::string pair, blocked;
    Eye last = valley.eye(0);
    for (int frame = 0; static_cast<float>(frame) * kFrame < valley.length(); ++frame) {
        const float t = static_cast<float>(frame) * kFrame;
        valley.pose(t);
        for (std::size_t k = 0; k < count; ++k) {
            const Actor &actor = valley.actor(static_cast<int>(k));
            const Walker &walker = *actor.walker;
            strain[k] = std::max(strain[k], walker.strain() / walker.size());
            std::vector<Vec3> now;
            for (std::size_t leg = 0; leg < walker.beast().legs.size(); ++leg) now.push_back(walker.sole(static_cast<int>(leg)));
            for (std::size_t leg = 0; leg < now.size(); ++leg) {
                const float ground = valley.ground().sample({now[leg].x, now[leg].z});
                sink[k] = std::max(sink[k], ground - now[leg].y);
                if (!before[k].empty() && now[leg].y - ground < 0.004f && before[k][leg].y - valley.ground().sample({before[k][leg].x, before[k][leg].z}) < 0.004f) slip[k] = std::max(slip[k], nvmen::length(now[leg] - before[k][leg]));
            }
            before[k] = now;
        }
        for (int a = 0; a < valley.actors(); ++a)
            for (int b = a + 1; b < valley.actors(); ++b) {
                const Beast &first = valley.actor(a).walker->beast(), &second = valley.actor(b).walker->beast();
                for (const std::vector<int> *one : {&first.spine, &first.tail})
                    for (const std::vector<int> *two : {&second.spine, &second.tail})
                        for (int i : *one)
                            for (int j : *two) {
                                const float gap = nvmen::length(valley.actor(a).walker->joints()[static_cast<std::size_t>(i)].to - valley.actor(b).walker->joints()[static_cast<std::size_t>(j)].to);
                                if (gap < nearest) {
                                    nearest = gap;
                                    pair = std::to_string(a) + " and " + std::to_string(b) + " at " + std::to_string(t);
                                }
                            }
            }
        const Eye eye = valley.eye(t);
        lowest = std::min(lowest, eye.place.y - valley.ground().sample({eye.place.x, eye.place.z}));
        wettest = std::min(wettest, eye.place.y);
        if (eye.shot == last.shot && frame > 0) fastest = std::max(fastest, nvmen::length(eye.place - last.place) / kFrame);
        last = eye;
        for (int a = 0; a < valley.actors(); ++a) {
            const Walker &walker = *valley.actor(a).walker;
            const Beast &b = walker.beast();
            for (std::size_t bone = 0; bone < b.bones.size(); ++bone) {
                const Vec3 from = walker.place(static_cast<int>(bone), b.bones[bone].head), to = walker.place(static_cast<int>(bone), b.bones[bone].tail), way = to - from;
                const float s = std::clamp(nvmen::dot(eye.place - from, way) / std::max(nvmen::dot(way, way), 1e-6f), 0.0f, 1.0f), away = nvmen::length(eye.place - (from + way * s));
                if (away < closest) {
                    closest = away;
                    blocked = std::to_string(a) + " " + b.bones[bone].name + " at " + std::to_string(t);
                }
            }
        }
    }
    for (std::size_t k = 0; k < count; ++k) {
        const std::string name = std::string(kNames[static_cast<int>(valley.kindOf(static_cast<int>(k)))]) + " " + std::to_string(k);
        check(strain[k] < 0.06f, name + ": the legs reach the ground they stand on, short by " + std::to_string(strain[k]));
        check(slip[k] < 0.03f, name + ": a planted foot stays where it is, slip per frame " + std::to_string(slip[k]));
        check(sink[k] < 0.08f, name + ": no foot sinks into the ground: " + std::to_string(sink[k]));
    }
    check(nearest > 0.9f, "no two animals walk through each other: " + std::to_string(nearest) + " m between " + pair);
    check(lowest > 0.4f && wettest > 0.4f, "the camera stays above the ground and the water: " + std::to_string(lowest) + ", " + std::to_string(wettest));
    check(closest > 0.6f, "the camera never enters an animal: " + std::to_string(closest) + " m from " + blocked);
    check(fastest < 40, "the camera moves like a camera: " + std::to_string(fastest) + " m/s at most");
    check(valley.eye(0).shot == 0 && valley.eye(valley.length()).shot == valley.shots() - 1 && valley.shots() >= 12, "the film has its shots");
    const Actor &runner = valley.actor(9);
    check(runner.at(125).speed > 7 && runner.at(100).speed < 0.1f, "the herd bolts after the roar, not before");
    float gap = 1e9f;
    for (float t = 143; t < 156; t += 0.5f) {
        valley.pose(t);
        gap = std::min(gap, nvmen::length(valley.middle(5) - valley.middle(15)));
    }
    check(gap > 5 && gap < 14, "the second hunter comes face to face with the armoured one: " + std::to_string(gap) + " m");
    check(!valley.treads(10, 11).empty() || valley.treads(10, 10.4f).size() > 0, "walking makes footfalls");
}

void sounds() {
    struct Sound {
        const char *name;
        nvmen::audio::Samples samples;
        float low, high, seconds;
    };
    constexpr int kRate = 48000;
    const Sound all[] = {{"boom", boom(kRate, 1, 3), 30, 160, 3.5f}, {"roar", roar(kRate, 3), 60, 1400, 3}, {"growl", growl(kRate, 3), 25, 700, 2}, {"honk", honk(kRate, 3), 300, 2200, 0.4f}, {"grunt", grunt(kRate, 3), 50, 900, 0.9f},
                         {"katydids", katydids(kRate, 6, 3), 5000, 7600, 5.9f}};
    for (const Sound &s : all) {
        const std::string name = s.name;
        double power = 0, change = 0;
        float peak = 0;
        bool finite = true;
        for (std::size_t i = 1; i < s.samples.size(); ++i) {
            finite = finite && std::isfinite(s.samples[i]);
            peak = std::max(peak, std::fabs(s.samples[i]));
            power += static_cast<double>(s.samples[i]) * s.samples[i];
            change += std::pow(static_cast<double>(s.samples[i]) - s.samples[i - 1], 2);
        }
        const double pitch = std::sqrt(change / std::max(power, 1e-12)) * kRate / 6.2831853;
        check(finite && peak > 0.4f && peak <= 0.95f, name + " is heard and does not clip: " + std::to_string(peak));
        check(static_cast<float>(s.samples.size()) / kRate > s.seconds, name + " lasts");
        check(pitch > s.low && pitch < s.high, name + " sits where it should, about " + std::to_string(pitch) + " Hz");
        check(std::fabs(s.samples.front()) < 0.02f && std::fabs(s.samples.back()) < 0.2f, name + " begins without a click");
    }
    const auto deep = [](const nvmen::audio::Samples &s) {
        double all = 0, low = 0, one = 0, two = 0;
        for (const float v : s) {
            one += 0.0259 * (v - one);
            two += 0.0259 * (one - two);
            all += static_cast<double>(v) * v;
            low += two * two;
        }
        return low / std::max(all, 1e-12);
    };
    const double giant = deep(tread(kRate, 38, 3)), plated = deep(tread(kRate, 3.5f, 3)), runner = deep(tread(kRate, 0.09f, 3));
    check(giant > 0.45 && giant > plated && plated > runner, "the heavier the animal, the deeper its tread: " + std::to_string(giant) + ", " + std::to_string(plated) + ", " + std::to_string(runner));
    for (std::uint32_t seed = 1; seed < 9; ++seed)
        for (const auto &s : {boom(kRate, 1, seed), roar(kRate, seed), growl(kRate, seed), honk(kRate, seed), grunt(kRate, seed), tread(kRate, 38, seed), tread(kRate, 0.09f, seed)}) {
            float peak = 0;
            bool whole = true;
            for (const float v : s) {
                whole = whole && std::isfinite(v);
                peak = std::max(peak, std::fabs(v));
            }
            check(whole && peak > 0.4f, "every take of every voice is heard, seed " + std::to_string(seed));
        }
    check(boom(kRate, 1, 3) == boom(kRate, 1, 3) && roar(kRate, 3) != roar(kRate, 4), "a voice is the same for the same seed and new for another");
}

void music() {
    constexpr int kRate = 48000, kSpan = 13 * kRate;
    const Valley valley(0.2f);
    check(std::fabs(firstLight()->length() - valley.length()) < 0.001, "the music is as long as the film");
    struct Stretch {
        const char *name;
        double at;
        std::array<double, starfarer::kTracks> power{}, peak{};
    };
    std::array<Stretch, 4> all{{{"dawn", 1, {}, {}}, {"giants", 30, {}, {}}, {"chase", 129, {}, {}}, {"finale", 183, {}, {}}}};
    std::array<double, starfarer::kTracks> roar{};
    std::atomic<int> next{0};
    std::vector<std::thread> hands;
    for (int h = 0; h < 4; ++h)
        hands.emplace_back([&] {
            for (int job; (job = next++) < starfarer::kTracks * 5;) {
                const auto t = static_cast<std::size_t>(job / 5);
                const int k = job % 5;
                const auto orchestra = players(0, k < 4 ? all[static_cast<std::size_t>(k)].at : 118.8);
                std::vector<float> sound(static_cast<std::size_t>(k < 4 ? kSpan : 2 * kRate));
                starfarer::Orchestra(orchestra).perform(static_cast<int>(t), sound.data(), static_cast<int>(sound.size()));
                double power = 0, peak = 0;
                for (const float v : sound) {
                    power += static_cast<double>(v) * v / static_cast<double>(sound.size());
                    peak = std::isfinite(v) ? std::max(peak, std::fabs(static_cast<double>(v))) : 1e9;
                }
                if (k < 4) {
                    all[static_cast<std::size_t>(k)].power[t] = power;
                    all[static_cast<std::size_t>(k)].peak[t] = peak;
                } else roar[t] = power;
            }
        });
    for (auto &hand : hands) hand.join();
    const auto sum = [](const auto &x) {
        double s = 0;
        for (const double v : x) s += v;
        return s;
    };
    int heard = 0;
    double most = 0;
    for (std::size_t t = 0; t < starfarer::kTracks; ++t) {
        bool any = false;
        for (const Stretch &s : all) {
            any = any || s.power[t] > 1e-7;
            most = std::max(most, s.peak[t]);
        }
        heard += any ? 1 : 0;
    }
    check(heard >= 50, "most of the orchestra plays in these four stretches: " + std::to_string(heard) + " of 60 tracks");
    int written = 0;
    for (int t = 0; t < starfarer::kTracks; ++t) {
        std::size_t notes = 0;
        for (int section = 0; section < firstLight()->sections(); ++section)
            for (int lane = 0; lane < starfarer::lanesOf(static_cast<starfarer::Track>(t)); ++lane) notes += firstLight()->written(section, static_cast<starfarer::Track>(t), lane).size();
        written += notes > 0 ? 1 : 0;
    }
    check(written == starfarer::kTracks, "every one of the sixty tracks has notes: " + std::to_string(written));
    check(most < 1, "no track clips: " + std::to_string(most));
    check(sum(all[0].power) * 5 < sum(all[1].power), "the giants' theme rises out of a quiet dawn");
    check(sum(roar) * 20 < sum(all[2].power), "the orchestra holds its breath for the roar and breaks loose for the chase");
    check(sum(all[3].power) > sum(all[1].power), "the finale is the greatest of all");
}

}

int main() {
    animals();
    story();
    sounds();
    music();
    return nvmen::testing::finish("jurassic valley");
}
