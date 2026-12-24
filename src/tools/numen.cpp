#include "client.hpp"
#include "message.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

constexpr const char *kUsage =
    "usage: numen [--session NAME] COMMAND [ARGUMENT...]\n"
    "       numen sessions\n"
    "\n"
    "Sends COMMAND to a running Open Numen program through its local socket and prints the answer.\n"
    "The session is \"default\" unless named. Every program answers:\n"
    "  ping                     is the program there\n"
    "  status                   frames, time, window and graphics\n"
    "  pixel X Y                the colour of one drawn pixel\n"
    "  screenshot PATH          save the drawn picture as a PNG file\n"
    "  resize WIDTH HEIGHT      resize the window, in points\n"
    "  quit                     end the program\n"
    "Exit status: 0 answered ok, 1 answered with an error, 2 no program, 3 no answer.\n";

int sessions() {
    std::error_code problem;
    std::vector<std::string> names;
    for (const auto &entry : std::filesystem::directory_iterator(numen::control::socketFolder(), problem)) {
        if (entry.path().extension() != ".sock") continue;
        std::string name = entry.path().stem().string();
        std::string reply;
        if (numen::control::request(name, "ping", reply, 2000) == numen::control::Outcome::Answered) names.push_back(name);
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
    if (!numen::control::validSession(session)) {
        std::fprintf(stderr, "numen: a session name is 1 to 40 letters, digits, '-', '_' or '.'\n");
        return 2;
    }
    std::string reply;
    switch (numen::control::request(session, numen::control::join(words), reply)) {
    case numen::control::Outcome::NoProgram:
        std::fprintf(stderr, "numen: no program is running as session %s\n", session.c_str());
        return 2;
    case numen::control::Outcome::NoAnswer:
        std::fprintf(stderr, "numen: session %s gave no answer\n", session.c_str());
        return 3;
    case numen::control::Outcome::Answered:
        break;
    }
    std::printf("%s\n", reply.c_str());
    return numen::control::succeeded(reply) ? 0 : 1;
}
