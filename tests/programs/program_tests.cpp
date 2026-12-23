#include "../check.hpp"

#include <chrono>
#include <crt_externs.h>
#include <csignal>
#include <cstdio>
#include <filesystem>
#include <fstream>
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

std::vector<char *> pointers(std::vector<std::string> &words) {
    std::vector<char *> list;
    for (auto &word : words) list.push_back(word.data());
    list.push_back(nullptr);
    return list;
}

Ran run(std::vector<std::string> words) {
    Ran ran;
    int pipe[2];
    if (::pipe(pipe) != 0) return ran;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipe[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipe[0]);
    auto argv = pointers(words);
    pid_t pid = 0;
    int spawned = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), *_NSGetEnviron());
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

std::optional<long> number(const std::string &json, const std::string &key) {
    auto at = json.find("\"" + key + "\":");
    if (at == std::string::npos) return std::nullopt;
    return std::strtol(json.c_str() + at + key.size() + 3, nullptr, 10);
}

std::vector<long> numbers(const std::string &json, const std::string &key) {
    std::vector<long> out;
    auto at = json.find("\"" + key + "\":[");
    if (at == std::string::npos) return out;
    const char *p = json.c_str() + at + key.size() + 4;
    while (*p && *p != ']') {
        char *end = nullptr;
        out.push_back(std::strtol(p, &end, 10));
        if (end == p) break;
        p = *end == ',' ? end + 1 : end;
    }
    return out;
}

bool alike(const std::vector<long> &rgba, const std::vector<long> &expected) {
    if (rgba.size() != expected.size()) return false;
    for (std::size_t i = 0; i < rgba.size(); ++i)
        if (std::labs(rgba[i] - expected[i]) > 1) return false;
    return true;
}

std::optional<int> exited(pid_t pid, std::chrono::milliseconds patience) {
    auto deadline = std::chrono::steady_clock::now() + patience;
    while (std::chrono::steady_clock::now() < deadline) {
        int status = 0;
        if (::waitpid(pid, &status, WNOHANG) == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        std::this_thread::sleep_for(20ms);
    }
    return std::nullopt;
}

bool pngOf(const std::string &path, long width, long height) {
    std::ifstream file(path, std::ios::binary);
    unsigned char head[24] = {};
    if (!file.read(reinterpret_cast<char *>(head), sizeof head)) return false;
    const unsigned char signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    for (int i = 0; i < 8; ++i)
        if (head[i] != signature[i]) return false;
    auto big = [&](int at) { return (long(head[at]) << 24) | (long(head[at + 1]) << 16) | (long(head[at + 2]) << 8) | long(head[at + 3]); };
    return big(16) == width && big(20) == height;
}

}

int main(int argc, char **argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: program_tests PROGRAM NUMEN GRAPHICS\n");
        return 2;
    }
    std::string program = argv[1], numen = argv[2], graphics = argv[3];
    std::string session = "test-" + graphics + "-" + std::to_string(::getpid());
    auto ask = [&](std::vector<std::string> words) {
        words.insert(words.begin(), {numen, "--session", session});
        return run(words);
    };

    Ran nobody = ask({"ping"});
    check(nobody.status == 2, "the command line says when no program runs as the session");
    check(run({numen, "--session", "bad/name", "ping"}).status == 2, "the command line refuses a bad session name");

    std::vector<std::string> words{program, "--session", session, "--graphics", graphics, "--size", "320x240"};
    auto argvList = pointers(words);
    pid_t pid = 0;
    if (posix_spawn(&pid, argvList[0], nullptr, nullptr, argvList.data(), *_NSGetEnviron()) != 0) {
        check(false, "the program starts");
        return numen::testing::finish(graphics.c_str());
    }

    bool up = false;
    auto deadline = std::chrono::steady_clock::now() + 20s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (ask({"ping"}).status == 0) {
            up = true;
            break;
        }
        if (exited(pid, 0ms)) break;
        std::this_thread::sleep_for(50ms);
    }
    check(up, "the program answers ping through its socket");
    if (up) {
        Ran status;
        for (int i = 0; i < 200; ++i) {
            status = ask({"status"});
            if (number(status.out, "frames").value_or(0) >= 5) break;
            std::this_thread::sleep_for(20ms);
        }
        check(status.status == 0 && status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
        check(number(status.out, "frames").value_or(0) >= 5, "the program draws frames");
        check(status.out.find("\"visible\":true") != std::string::npos, "the window is shown");
        check(status.out.find("\"active\":false") != std::string::npos, "the program never takes focus from the active window");
        check(number(status.out, "level").value_or(0) < 0, "the window sits below every normal window, so it never covers another program's window");
        auto size = numbers(status.out, "size");
        auto pixels = numbers(status.out, "pixels");
        check(size == std::vector<long>{320, 240}, "the window has the asked size");
        check(pixels.size() == 2 && pixels[0] >= 320 && pixels[1] >= 240, "the picture has at least one pixel per point");
        if (pixels.size() == 2) {
            Ran corner = ask({"pixel", "2", "2"});
            check(alike(numbers(corner.out, "rgba"), {18, 23, 41, 255}), "the corner shows the clear colour: " + corner.out);
            Ran centre = ask({"pixel", std::to_string(pixels[0] / 2), std::to_string(pixels[1] / 2)});
            check(alike(numbers(centre.out, "rgba"), {99, 102, 241, 255}), "the centre shows the triangle: " + centre.out);
            long smallX = static_cast<long>(pixels[0] * 0.2375), smallY = static_cast<long>(pixels[1] * 0.725);
            Ran small = ask({"pixel", std::to_string(smallX), std::to_string(smallY)});
            check(alike(numbers(small.out, "rgba"), {34, 211, 238, 255}), "the small triangle is drawn over the big one: " + small.out);
            Ran outside = ask({"pixel", std::to_string(pixels[0]), "0"});
            check(outside.status == 1 && outside.out.find("outside") != std::string::npos, "a pixel outside the picture is an error");
            std::string shot = (std::filesystem::temp_directory_path() / (session + " shot.png")).string();
            Ran screenshot = ask({"screenshot", shot});
            check(screenshot.status == 0 && pngOf(shot, pixels[0], pixels[1]), "a screenshot is a PNG of the whole picture: " + screenshot.out);
            std::filesystem::remove(shot);
        }
        Ran resize = ask({"resize", "400", "300"});
        check(resize.status == 0, "the window can be resized");
        Ran after;
        for (int i = 0; i < 100; ++i) {
            after = ask({"status"});
            if (numbers(after.out, "size") == std::vector<long>{400, 300}) break;
            std::this_thread::sleep_for(20ms);
        }
        check(numbers(after.out, "size") == std::vector<long>{400, 300}, "the new size is reported: " + after.out);
        auto bigger = numbers(after.out, "pixels");
        if (bigger.size() == 2) {
            Ran centre = ask({"pixel", std::to_string(bigger[0] / 2), std::to_string(bigger[1] / 2)});
            check(alike(numbers(centre.out, "rgba"), {99, 102, 241, 255}), "the picture follows the new size");
        }
        Ran unknown = ask({"fly"});
        check(unknown.status == 1 && unknown.out.find("unknown command fly") != std::string::npos, "an unknown command is an error");
        Ran bad = ask({"pixel", "x"});
        check(bad.status == 1, "a command with wrong arguments is an error");
        check(ask({"status"}).out.find("\"active\":false") != std::string::npos, "the program still has not taken focus after every command");
        Ran listed = run({numen, "sessions"});
        check(listed.out.find(session) != std::string::npos, "the running program is listed among sessions");
        Ran quit = ask({"quit"});
        check(quit.status == 0, "quit is answered: " + quit.out);
    }
    auto code = exited(pid, 15s);
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    if (!code) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, nullptr, 0);
    }
    check(ask({"ping"}).status == 2, "the session is gone after the program ends");
    return numen::testing::finish(graphics.c_str());
}
