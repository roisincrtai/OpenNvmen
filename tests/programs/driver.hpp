#pragma once

#include <chrono>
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

inline bool unfocused(const std::string &status) {
    return status.find("\"active\":false") != std::string::npos && status.find("\"key\":false") != std::string::npos &&
           number(status, "level").value_or(0) < 0;
}

inline std::optional<double> decimal(const std::string &json, const std::string &key) {
    auto at = json.find("\"" + key + "\":");
    if (at == std::string::npos) return std::nullopt;
    return std::strtod(json.c_str() + at + key.size() + 3, nullptr);
}

inline std::optional<pid_t> launch(std::vector<std::string> words) {
    auto argv = pointers(words);
    pid_t pid = 0;
    if (posix_spawn(&pid, argv[0], nullptr, nullptr, argv.data(), *_NSGetEnviron()) != 0) return std::nullopt;
    return pid;
}

}
