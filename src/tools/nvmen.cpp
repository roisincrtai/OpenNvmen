#include "client.hpp"
#include "message.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

constexpr const char *kUsage =
    "usage: nvmen [--session NAME] COMMAND [ARGUMENT...]\n"
    "       nvmen sessions\n"
    "\n"
    "Sends COMMAND to a running Open Nvmen program through its local socket and prints the answer.\n"
    "The session is \"default\" unless named. Every program answers:\n"
    "  ping                     is the program there\n"
    "  status                   frames, time, window and graphics\n"
    "  pixel X Y                the colour of one drawn pixel\n"
    "  screenshot PATH          save the drawn picture as a PNG file\n"
    "  resize WIDTH HEIGHT      resize the window, in points\n"
    "  fullscreen [on|off]      enter or leave full screen\n"
    "  front                    put the window before the others; a covered window does not draw\n"
    "  quit                     end the program\n"
    "Exit status: 0 answered ok, 1 answered with an error, 2 no program, 3 no answer.\n";

int sessions() {
    std::error_code problem;
    std::vector<std::string> names;
    for (const auto &entry : std::filesystem::directory_iterator(nvmen::control::socketFolder(), problem)) {
        if (entry.path().extension() != ".sock") continue;
        std::string name = entry.path().stem().string();
        std::string reply;
        if (nvmen::control::request(name, "ping", reply, 2000) == nvmen::control::Outcome::Answered) names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    for (const auto &name : names) std::printf("%s\n", name.c_str());
    return 0;
}

}

int main(int argc, char **argv) {
    std::vector<std::string> words(argv + 1, argv + argc);
    std::string session = "default";
    if (words.size() >= 2 && words[0] == "--session") {
        session = words[1];
        words.erase(words.begin(), words.begin() + 2);
    }
    if (words.empty() || words[0] == "--help" || words[0] == "help") {
        std::fputs(kUsage, words.empty() ? stderr : stdout);
        return words.empty() ? 2 : 0;
    }
    if (words[0] == "sessions" && words.size() == 1) return sessions();
    if (!nvmen::control::validSession(session)) {
        std::fprintf(stderr, "nvmen: a session name is 1 to 40 letters, digits, '-', '_' or '.'\n");
        return 2;
    }
    std::string reply;
    switch (nvmen::control::request(session, nvmen::control::join(words), reply)) {
    case nvmen::control::Outcome::NoProgram:
        std::fprintf(stderr, "nvmen: no program is running as session %s\n", session.c_str());
        return 2;
    case nvmen::control::Outcome::NoAnswer:
        std::fprintf(stderr, "nvmen: session %s gave no answer\n", session.c_str());
        return 3;
    case nvmen::control::Outcome::Answered:
        break;
    }
    std::printf("%s\n", reply.c_str());
    return nvmen::control::succeeded(reply) ? 0 : 1;
}
