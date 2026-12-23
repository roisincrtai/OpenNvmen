#include "../check.hpp"
#include "driver.hpp"

#include <CoreGraphics/CoreGraphics.h>

#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sstream>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

int windowsOf(pid_t pid) {
    CFArrayRef list = CGWindowListCopyWindowInfo(kCGWindowListOptionAll, kCGNullWindowID);
    if (!list) return -1;
    int count = 0;
    for (CFIndex i = 0; i < CFArrayGetCount(list); ++i) {
        auto info = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(list, i));
        auto owner = static_cast<CFNumberRef>(CFDictionaryGetValue(info, kCGWindowOwnerPID));
        auto layer = static_cast<CFNumberRef>(CFDictionaryGetValue(info, kCGWindowLayer));
        int ownerPid = 0, layerNumber = -1;
        if (owner) CFNumberGetValue(owner, kCFNumberIntType, &ownerPid);
        if (layer) CFNumberGetValue(layer, kCFNumberIntType, &layerNumber);
        if (ownerPid == pid && layerNumber == 0) ++count;
    }
    CFRelease(list);
    return count;
}

std::optional<pid_t> launchLogged(std::vector<std::string> words, const std::string &log) {
    auto argv = pointers(words);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    pid_t pid = 0;
    int spawned = posix_spawn(&pid, argv[0], &actions, nullptr, argv.data(), *_NSGetEnviron());
    posix_spawn_file_actions_destroy(&actions);
    if (spawned != 0) return std::nullopt;
    return pid;
}

std::string slurp(const std::string &path) {
    std::ifstream file(path);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

bool answers(const std::string &numen, const std::string &session, std::chrono::seconds patience) {
    auto deadline = std::chrono::steady_clock::now() + patience;
    while (std::chrono::steady_clock::now() < deadline) {
        if (run({numen, "--session", session, "ping"}).status == 0) return true;
        std::this_thread::sleep_for(50ms);
    }
    return false;
}

void end(const std::string &numen, const std::string &session, pid_t pid) {
    run({numen, "--session", session, "quit"});
    if (!exited(pid, 20s)) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, nullptr, 0);
    }
}

}

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: lock_tests PROGRAM NUMEN\n");
        return 2;
    }
    std::string program = argv[1], numen = argv[2];
    std::string tag = std::to_string(::getpid());
    std::string first = "lock-first-" + tag, second = "lock-second-" + tag;
    std::string log = (std::filesystem::temp_directory_path() / ("lock-second-" + tag + ".log")).string();

    auto one = launch({program, "--session", first, "--size", "320x240"});
    check(one.has_value(), "the first program starts");
    if (!one) return numen::testing::finish("program lock");
    check(answers(numen, first, 30s), "the first program answers");

    auto two = launchLogged({program, "--session", second, "--size", "320x240"}, log);
    check(two.has_value(), "the second program starts");
    if (!two) {
        end(numen, first, *one);
        return numen::testing::finish("program lock");
    }
    std::this_thread::sleep_for(2s);
    check(!exited(*two, 0ms).has_value(), "the second program waits instead of ending");
    check(run({numen, "--session", second, "ping"}).status != 0, "the second program does not answer while the first runs");
    check(windowsOf(*two) == 0, "the second program shows no window while the first runs");
    check(slurp(log).find("waiting for " + std::to_string(*one)) != std::string::npos,
          "the second program says which program it waits for: " + slurp(log));
    check(windowsOf(*one) >= 1, "the first program shows its window");

    end(numen, first, *one);
    check(answers(numen, second, 30s), "the second program starts once the first quits");
    Ran status = run({numen, "--session", second, "status"});
    for (int i = 0; i < 100 && !shown(status.out); ++i) {
        std::this_thread::sleep_for(50ms);
        status = run({numen, "--session", second, "status"});
    }
    check(shown(status.out), "the second program then shows its window: " + status.out);
    end(numen, second, *two);
    std::filesystem::remove(log);
    return numen::testing::finish("program lock");
}
