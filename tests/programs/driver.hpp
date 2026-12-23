#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <crt_externs.h>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <optional>
#include <spawn.h>
#include <string>
#include <sys/file.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace numen::testing::programs {

using namespace std::chrono_literals;

struct Ran {
    int status = -1;
    std::string out;
};

inline std::vector<char *> pointers(std::vector<std::string> &words) {
    std::vector<char *> list;
    for (auto &word : words) list.push_back(word.data());
    list.push_back(nullptr);
    return list;
}

inline Ran run(std::vector<std::string> words) {
    Ran ran;
    int pipe[2];
    if (::pipe(pipe) != 0) return ran;
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipe[1], STDOUT_FILENO);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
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

inline std::optional<long> number(const std::string &json, const std::string &key) {
    auto at = json.find("\"" + key + "\":");
    if (at == std::string::npos) return std::nullopt;
    return std::strtol(json.c_str() + at + key.size() + 3, nullptr, 10);
}

inline std::vector<long> numbers(const std::string &json, const std::string &key) {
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

inline bool alike(const std::vector<long> &rgba, const std::vector<long> &expected) {
    if (rgba.size() != expected.size()) return false;
    for (std::size_t i = 0; i < rgba.size(); ++i)
        if (std::labs(rgba[i] - expected[i]) > 1) return false;
    return true;
}

inline std::optional<int> exited(pid_t pid, std::chrono::milliseconds patience) {
    auto deadline = std::chrono::steady_clock::now() + patience;
    while (std::chrono::steady_clock::now() < deadline) {
        int status = 0;
        if (::waitpid(pid, &status, WNOHANG) == pid) return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        std::this_thread::sleep_for(20ms);
    }
    return std::nullopt;
}

inline bool pngOf(const std::string &path, long width, long height) {
    std::ifstream file(path, std::ios::binary);
    unsigned char head[24] = {};
    if (!file.read(reinterpret_cast<char *>(head), sizeof head)) return false;
    const unsigned char signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    for (int i = 0; i < 8; ++i)
        if (head[i] != signature[i]) return false;
    auto big = [&](int at) { return (long(head[at]) << 24) | (long(head[at + 1]) << 16) | (long(head[at + 2]) << 8) | long(head[at + 3]); };
    return big(16) == width && big(20) == height;
}

inline bool shown(const std::string &status) {
    return status.find("\"visible\":true") != std::string::npos && number(status, "level").value_or(-1) == 0;
}

inline std::optional<double> decimal(const std::string &json, const std::string &key) {
    auto at = json.find("\"" + key + "\":");
    if (at == std::string::npos) return std::nullopt;
    return std::strtod(json.c_str() + at + key.size() + 3, nullptr);
}

inline long scaleOf(const std::string &status) {
    return std::max(1L, std::lround(decimal(status, "scale").value_or(1)));
}

inline std::filesystem::path programLock() {
    return std::filesystem::temp_directory_path() / ("open-numen-" + std::to_string(::getuid())) / "program.lock";
}

inline std::optional<pid_t> lockHolder() {
    int descriptor = ::open(programLock().c_str(), O_RDONLY | O_CLOEXEC);
    if (descriptor < 0) return std::nullopt;
    std::optional<pid_t> holder;
    if (::flock(descriptor, LOCK_SH | LOCK_NB) == 0) {
        ::flock(descriptor, LOCK_UN);
    } else {
        char text[32] = {};
        ssize_t count = ::pread(descriptor, text, sizeof text - 1, 0);
        holder = count > 0 ? static_cast<pid_t>(std::atol(text)) : 0;
    }
    ::close(descriptor);
    return holder;
}

inline void waitForTurn(pid_t pid) {
    auto deadline = std::chrono::steady_clock::now() + 20min;
    while (std::chrono::steady_clock::now() < deadline) {
        siginfo_t info = {};
        if (::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOHANG | WNOWAIT) != 0 || info.si_pid == pid) return;
        auto holder = lockHolder();
        if (!holder || *holder == pid) return;
        std::this_thread::sleep_for(100ms);
    }
}

inline void keepPicture(const std::string &numen, const std::string &session, const std::string &name, const std::string &graphics) {
    const char *folder = std::getenv("NUMEN_SCREENSHOTS");
    if (folder == nullptr || *folder == 0) return;
    std::error_code ignored;
    std::filesystem::create_directories(folder, ignored);
    std::string path = (std::filesystem::path(folder) / (name + "-" + graphics + ".png")).string();
    run({numen, "--session", session, "screenshot", path});
}

inline void abandon(pid_t pid) {
    if (pid <= 0) return;
    ::kill(pid, SIGTERM);
    auto deadline = std::chrono::steady_clock::now() + 5s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (::waitpid(pid, nullptr, WNOHANG) == pid) return;
        std::this_thread::sleep_for(50ms);
    }
    ::kill(pid, SIGKILL);
    ::waitpid(pid, nullptr, 0);
}

inline std::optional<pid_t> launch(std::vector<std::string> words) {
    auto argv = pointers(words);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], nullptr, nullptr, argv.data(), *_NSGetEnviron()) != 0) return std::nullopt;
    waitForTurn(pid);
    return pid;
}

}
