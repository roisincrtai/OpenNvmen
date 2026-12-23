#include "../check.hpp"

#include <chrono>
#include <crt_externs.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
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

double meter(const std::string &status, const std::string &bus, const std::string &kind) {
    const auto at = status.find("\"" + bus + "\":{");
    if (at == std::string::npos) return -1;
    const auto values = numbers(status, kind, at);
    return values.size() == 2 ? std::max(values[0], values[1]) : -1;
}

double held(const std::string &status, const std::string &bus) { return meter(status, bus, "hold"); }

std::optional<int> exited(pid_t pid, std::chrono::milliseconds patience) {
    const auto deadline = std::chrono::steady_clock::now() + patience;
    while (std::chrono::steady_clock::now() < deadline) {
        int status = 0;
        if (::waitpid(pid, &status, WNOHANG) == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        std::this_thread::sleep_for(20ms);
    }
    return std::nullopt;
}

bool alike(const std::vector<double> &rgba, const std::vector<double> &expected) {
    if (rgba.size() != expected.size()) return false;
    for (std::size_t i = 0; i < rgba.size(); ++i)
        if (std::abs(rgba[i] - expected[i]) > 1) return false;
    return true;
}

}

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: soundscape_tests PROGRAM NUMEN\n");
        return 2;
    }
    const std::string program = argv[1], numen = argv[2];
    const std::string session = "test-soundscape-" + std::to_string(::getpid());
    auto ask = [&](std::vector<std::string> words) {
        words.insert(words.begin(), {numen, "--session", session});
        return run(words);
    };

    std::vector<std::string> words{program, "--session", session, "--size", "480x270"};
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
        check(false, "the soundscape starts");
        return numen::testing::finish("soundscape");
    }
    bool up = false;
    const auto deadline = std::chrono::steady_clock::now() + 30s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (ask({"ping"}).status == 0) {
            up = true;
            break;
        }
        if (exited(pid, 0ms)) break;
        std::this_thread::sleep_for(50ms);
    }
    check(up, "the soundscape answers through its socket");
    if (up) {
        Ran shown;
        for (int i = 0; i < 200; ++i) {
            shown = ask({"status"});
            if (number(shown.out, "frames").value_or(0) >= 10) break;
            std::this_thread::sleep_for(20ms);
        }
        check(shown.out.find("\"visible\":true") != std::string::npos, "the window is shown: " + shown.out);
        check(number(shown.out, "frames").value_or(0) >= 10, "the soundscape draws frames");
        check(shown.out.find("\"active\":false") != std::string::npos, "the soundscape never takes focus");
        check(number(shown.out, "level").value_or(0) < 0, "the soundscape's window sits below every normal window");

        Ran first = ask({"audio", "status"});
        std::printf("%s\n", first.out.c_str());
        check(first.status == 0 && first.out.find("\"running\":true") != std::string::npos, "the audio device is running: " + first.out);
        check(first.out.find("\"silent\":true") != std::string::npos && first.out.find("\"output\":0") != std::string::npos,
              "the test runs silent: nothing reaches the speakers");
        check(first.out.find("\"device\":\"audiotoolbox\"") != std::string::npos || first.out.find("\"device\":\"anull\"") != std::string::npos,
              "audio status names the device");
        check(number(first.out, "rate").value_or(0) >= 8000, "audio status gives the sample rate");
        check(number(first.out, "latency").value_or(0) > 0, "audio status gives the latency");
        check(number(first.out, "voices").value_or(0) >= 2, "the emitter and the wind play: " + first.out);
        check(number(first.out, "music").value_or(0) == 1, "the theme streams");
        std::this_thread::sleep_for(300ms);
        Ran second = ask({"audio", "status"});
        check(number(second.out, "played").value_or(0) > number(first.out, "played").value_or(0) + 4800, "the device keeps playing frames");
        check(number(second.out, "frames").value_or(0) > number(first.out, "frames").value_or(0), "the mixer keeps rendering for the device");
        check(held(second.out, "ambience") > 0.0, "the ambience meter shows the wind");
        check(held(second.out, "music") > 0.0, "the music meter shows the theme");
        check(held(second.out, "voice") == 0.0, "the voice bus is silent before anything plays on it: " + std::to_string(held(second.out, "voice")));

        Ran played = ask({"audio", "play", "chime", "voice"});
        check(played.status == 0 && number(played.out, "voice").value_or(0) > 0, "audio play starts a voice: " + played.out);
        double level = 0;
        Ran after;
        for (int i = 0; i < 100 && level <= 0.01; ++i) {
            std::this_thread::sleep_for(20ms);
            after = ask({"audio", "status"});
            level = held(after.out, "voice");
        }
        check(level > 0.01, "the voice meter responds when the chime plays: " + std::to_string(level));
        check(number(after.out, "started").value_or(0) > number(first.out, "started").value_or(0), "the mixer counts the new voice");
        std::this_thread::sleep_for(2500ms);
        const double later = held(ask({"audio", "status"}).out, "voice");
        check(later < level * 0.5, "the voice meter falls when the chime ends: " + std::to_string(later));

        check(ask({"audio", "play", "thunder"}).status == 1, "playing a missing sound is an error");
        check(ask({"audio", "volume", "attic", "1"}).status == 1, "a missing bus is an error");
        check(ask({"audio", "mute", "music", "on"}).status == 0, "a bus can be muted");
        std::this_thread::sleep_for(200ms);
        check(meter(ask({"audio", "status"}).out, "music", "peak") == 0.0, "a muted bus meters silence");

        Ran a = ask({"scene"});
        std::this_thread::sleep_for(250ms);
        Ran b = ask({"scene"});
        check(number(a.out, "angle") != number(b.out, "angle") && numbers(a.out, "emitter") != numbers(b.out, "emitter"), "the emitter moves around the listener");
        const auto pixels = numbers(shown.out, "pixels");
        if (pixels.size() == 2) {
            Ran centre = ask({"pixel", std::to_string(static_cast<long>(pixels[0] / 2)), std::to_string(static_cast<long>(pixels[1] / 2))});
            check(alike(numbers(centre.out, "rgba"), {99, 102, 241, 255}), "the listener is drawn in the middle: " + centre.out);
        }
        check(ask({"status"}).out.find("\"active\":false") != std::string::npos, "the soundscape has still not taken focus");
        check(ask({"audio", "status"}).out.find("\"output\":0") != std::string::npos, "the soundscape stayed silent to the end");
        check(ask({"quit"}).status == 0, "quit is answered");
    }
    const auto code = exited(pid, 15s);
    check(code.has_value() && *code == 0, "the soundscape ends by itself after quit");
    if (!code) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, nullptr, 0);
    }
    return numen::testing::finish("soundscape");
}
