#include "../check.hpp"
#include "../programs/driver.hpp"
#include "../programs/image.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <crt_externs.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

using numen::testing::check;
using namespace std::chrono_literals;

namespace {

struct Ran {
    int status = -1;
    std::string out;
};

Ran run(std::vector<std::string> words) {
    Ran ran;
    int pipe[2];
    if (::pipe(pipe) != 0) return ran;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipe[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipe[0]);
    std::vector<char *> argv;
    for (auto &w : words) argv.push_back(w.data());
    argv.push_back(nullptr);
    pid_t pid = 0;
    const int spawned = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), *_NSGetEnviron());
    posix_spawn_file_actions_destroy(&actions);
    ::close(pipe[1]);
    if (spawned != 0) {
        ::close(pipe[0]);
        return ran;
    }
    char chunk[4096];
    long count;
    while ((count = ::read(pipe[0], chunk, sizeof chunk)) > 0) ran.out.append(chunk, static_cast<std::size_t>(count));
    ::close(pipe[0]);
    int status = 0;
    ::waitpid(pid, &status, 0);
    ran.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    while (!ran.out.empty() && ran.out.back() == '\n') ran.out.pop_back();
    return ran;
}

std::optional<double> number(const std::string &json, const std::string &key, std::size_t from = 0) {
    const auto at = json.find("\"" + key + "\":", from);
    if (at == std::string::npos) return std::nullopt;
    return std::strtod(json.c_str() + at + key.size() + 3, nullptr);
}

std::vector<double> numbers(const std::string &json, const std::string &key, std::size_t from = 0) {
    std::vector<double> out;
    const auto at = json.find("\"" + key + "\":[", from);
    if (at == std::string::npos) return out;
    const char *p = json.c_str() + at + key.size() + 4;
    while (*p && *p != ']') {
        char *end = nullptr;
        out.push_back(std::strtod(p, &end));
        if (end == p) break;
        p = *end == ',' ? end + 1 : end;
    }
    return out;
}

std::optional<int> exited(pid_t pid, std::chrono::milliseconds patience) {
    const auto deadline = std::chrono::steady_clock::now() + patience;
    while (std::chrono::steady_clock::now() < deadline) {
        int status = 0;
        if (::waitpid(pid, &status, WNOHANG) == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        std::this_thread::sleep_for(20ms);
    }
    return std::nullopt;
}

struct Voice {
    bool found = false;
    bool attached = false;
    bool delayed = false;
    double delay = 0, distance = 0, spread = 0, started = -1, arrived = -1;
    std::vector<double> gain, level, heard;
};

Voice voiceIn(const std::string &space, long id) {
    Voice v;
    const auto at = space.find("{\"voice\":" + std::to_string(id) + ",");
    if (at == std::string::npos) return v;
    const auto end = space.find('}', at);
    const std::string item = space.substr(at, end == std::string::npos ? std::string::npos : end - at + 1);
    v.found = true;
    v.attached = item.find("\"attached\":true") != std::string::npos;
    v.delayed = item.find("\"delayed\":true") != std::string::npos;
    v.delay = number(item, "delay").value_or(0);
    v.distance = number(item, "distance").value_or(0);
    v.spread = number(item, "spread").value_or(0);
    v.started = number(item, "started").value_or(-1);
    v.arrived = number(item, "arrived").value_or(-1);
    v.gain = numbers(item, "gain");
    v.level = numbers(item, "level");
    v.heard = numbers(item, "heard");
    return v;
}

double side(const std::vector<double> &point, const std::vector<double> &listener, const std::vector<double> &forward) {
    if (point.size() != 3 || listener.size() != 3 || forward.size() != 3) return 0;
    const double rx = -forward[2], rz = forward[0];
    const double length = std::sqrt(rx * rx + rz * rz);
    if (length < 1e-6) return 0;
    return ((point[0] - listener[0]) * rx + (point[2] - listener[2]) * rz) / length;
}

}

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: storm_tests PROGRAM NUMEN\n");
        return 2;
    }
    const std::string program = argv[1], numen = argv[2];
    const std::string session = "test-storm-" + std::to_string(::getpid());
    auto ask = [&](std::vector<std::string> words) {
        words.insert(words.begin(), {numen, "--session", session});
        return run(words);
    };

    std::vector<std::string> words{program, "--session", session, "--graphics", "metal", "--size", "1280x720"};
    std::vector<char *> list;
    for (auto &w : words) list.push_back(w.data());
    list.push_back(nullptr);
    std::vector<std::string> environment{"NUMEN_AUDIO_SILENT=1"};
    for (char **e = *_NSGetEnviron(); *e != nullptr; ++e)
        if (std::string(*e).rfind("NUMEN_AUDIO_SILENT=", 0) != 0) environment.emplace_back(*e);
    std::vector<char *> envp;
    for (auto &e : environment) envp.push_back(e.data());
    envp.push_back(nullptr);
    pid_t pid = 0;
    if (posix_spawn(&pid, list[0], nullptr, nullptr, list.data(), envp.data()) != 0) {
        check(false, "the storm starts");
        return numen::testing::finish("storm");
    }
    numen::testing::programs::waitForTurn(pid);
    bool up = false;
    const auto deadline = std::chrono::steady_clock::now() + 60s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (ask({"ping"}).status == 0) {
            up = true;
            break;
        }
        if (exited(pid, 0ms)) break;
        std::this_thread::sleep_for(50ms);
    }
    check(up, "the storm answers through its socket");
    if (up) {
        Ran shown;
        const auto drawing = std::chrono::steady_clock::now() + 90s;
        while (std::chrono::steady_clock::now() < drawing) {
            shown = ask({"status"});
            if (number(shown.out, "frames").value_or(0) >= 30) break;
            std::this_thread::sleep_for(50ms);
        }
        std::printf("status: %s\n", shown.out.c_str());
        check(number(shown.out, "frames").value_or(0) >= 30, "the storm draws frames: " + shown.out);
        check(shown.out.find("\"paused\":false") != std::string::npos, "the storm plays from the start");
        numen::testing::programs::keepPicture(numen, session, "storm", "metal");
        const std::string shotPath = (std::filesystem::temp_directory_path() / (session + "-ground.png")).string();
        const Ran shot = ask({"screenshot", shotPath});
        const auto picture = numen::testing::programs::loadPNG(shotPath);
        std::filesystem::remove(shotPath);
        check(shot.status == 0 && !picture.empty(), "the storm can be photographed: " + shot.out);
        if (!picture.empty()) {
            auto luma = [&](long x, long y) {
                const std::uint8_t *p = picture.at(x, y);
                return 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            };
            const long top = picture.height * 82 / 100, bottom = picture.height * 97 / 100;
            double sum = 0, detail = 0;
            long count = 0;
            for (long y = top; y < bottom - 1; ++y)
                for (long x = 0; x + 1 < picture.width; ++x) {
                    const double l = luma(x, y);
                    sum += l;
                    detail += std::fabs(luma(x + 1, y) - l) + std::fabs(luma(x, y + 1) - l);
                    ++count;
                }
            const double mean = count ? sum / count : 0, texture = count ? detail / count : 0;
            std::printf("near ground: mean %.1f, detail %.2f\n", mean, texture);
            check(mean > 10 && mean < 170, "the near ground is neither black nor washed out under the storm: " + std::to_string(mean));
            check(texture > 2.0, "the near ground shows grass and texture, not a smear: " + std::to_string(texture));
        }
        const Ran audio = ask({"audio", "status"});
        check(audio.out.find("\"running\":true") != std::string::npos && audio.out.find("\"output\":0") != std::string::npos,
              "the audio runs silent: " + audio.out);

        int checked = 0, balanced = 0, timed = 0, moved = 0;
        std::vector<long> seen;
        const auto until = std::chrono::steady_clock::now() + 120s;
        auto report = std::chrono::steady_clock::now();
        while (checked < 3 && std::chrono::steady_clock::now() < until) {
            std::this_thread::sleep_for(100ms);
            const Ran storm = ask({"storm"});
            if (std::chrono::steady_clock::now() >= report) {
                std::printf("storm: %s\n", storm.out.c_str());
                report = std::chrono::steady_clock::now() + 10s;
            }
            const long id = static_cast<long>(number(storm.out, "voice").value_or(0));
            if (id == 0 || std::find(seen.begin(), seen.end(), id) != seen.end()) continue;
            const double since = number(storm.out, "since").value_or(99);
            if (since > 0.5) continue;
            seen.push_back(id);
            const double distance = number(storm.out, "distance").value_or(0);
            const auto nearest = numbers(storm.out, "nearest");
            const auto listener = numbers(storm.out, "listener");
            const auto forward = numbers(storm.out, "forward");
            const Ran first = ask({"audio", "space"});
            const Voice before = voiceIn(first.out, id);
            const double rate = number(first.out, "rate").value_or(48000);
            const double speed = number(first.out, "speed").value_or(343.3);
            std::printf("strike %ld at %.0f m: %s\n", id, distance, storm.out.c_str());
            check(before.found && before.attached && before.delayed, "the thunder of a strike is a delayed voice attached to its bolt: " + first.out);
            if (!before.found) continue;
            ++checked;
            check(std::fabs(before.distance - distance) < std::max(30.0, distance * 0.03),
                  "the thunder is first heard from the nearest point of the bolt: " + std::to_string(before.distance) + " m against " +
                      std::to_string(distance));
            check(before.arrived < 0, "no thunder is heard with the flash");
            const double lateral = side(nearest, listener, forward);
            if (before.gain.size() == 2 && std::fabs(lateral) > 0.15 * distance) {
                const bool right = before.gain[1] > before.gain[0];
                check(right == (lateral > 0), "the thunder is on the side of the bolt: side " + std::to_string(lateral) + " m, gain " +
                                                  std::to_string(before.gain[0]) + " " + std::to_string(before.gain[1]));
                ++balanced;
            }
            Voice later;
            std::vector<double> sides;
            const auto wait = std::chrono::steady_clock::now() + std::chrono::milliseconds(static_cast<long>(distance / speed * 1000) + 6000);
            while (std::chrono::steady_clock::now() < wait) {
                std::this_thread::sleep_for(100ms);
                later = voiceIn(ask({"audio", "space"}).out, id);
                if (!later.found) break;
                if (later.arrived >= 0) {
                    sides.push_back(side(later.heard, listener, forward));
                    if (later.gain.size() == 2 && std::fabs(sides.back()) > 0.2 * later.distance && std::fabs(later.gain[1] - later.gain[0]) > 1e-3)
                        check((later.gain[1] > later.gain[0]) == (sides.back() > 0), "the thunder pans with where it is heard from");
                    if (sides.size() >= 25) break;
                }
            }
            if (later.found && later.arrived >= 0) {
                const double travel = (later.arrived - later.started) / rate;
                check(std::fabs(travel - distance / speed) < 0.06,
                      "the thunder arrives when sound from the nearest point of the bolt does: " + std::to_string(travel) + " s against " +
                          std::to_string(distance / speed));
                check(std::fabs(later.delay - distance / speed) < std::max(0.1, distance / speed * 0.03), "the voice's delay is its distance over the speed of sound");
                ++timed;
                if (sides.size() >= 2) {
                    const auto [low, high] = std::minmax_element(sides.begin(), sides.end());
                    if (*high - *low > 200) ++moved;
                }
            }
        }
        check(checked >= 2, "the storm strikes and its thunder is heard: " + std::to_string(checked));
        check(balanced >= 1, "a strike to one side is heard on that side");
        check(timed >= 2, "the thunder of each strike arrives by the speed of sound");
        check(moved >= 1, "the thunder moves across the sky as sound from further along the bolt arrives");
        check(ask({"audio", "status"}).out.find("\"output\":0") != std::string::npos, "the storm stayed silent to the end");
        check(ask({"quit"}).status == 0, "quit is answered");
    }
    const auto code = exited(pid, 15s);
    check(code.has_value() && *code == 0, "the storm ends by itself after quit");
    if (!code) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, nullptr, 0);
    }
    return numen::testing::finish("storm");
}
