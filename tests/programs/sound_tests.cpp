#include "../check.hpp"
#include "driver.hpp"

#include <sstream>

using namespace numen::testing;
using namespace numen::testing::programs;

namespace {

std::vector<std::string> split(const std::string &text) {
    std::vector<std::string> out;
    std::stringstream stream(text);
    std::string item;
    while (std::getline(stream, item, ','))
        if (!item.empty()) out.push_back(item);
    return out;
}

double held(const std::string &status, const std::string &bus) {
    const auto at = status.find("\"" + bus + "\":{");
    if (at == std::string::npos) return -1;
    const auto hold = status.find("\"hold\":[", at);
    if (hold == std::string::npos) return -1;
    const char *p = status.c_str() + hold + 8;
    char *end = nullptr;
    double left = std::strtod(p, &end);
    double right = *end == ',' ? std::strtod(end + 1, nullptr) : left;
    return std::max(left, right);
}

}

int main(int argc, char **argv) {
    if (argc != 7) {
        std::fprintf(stderr, "usage: sound_tests PROGRAM NUMEN NAME SOUNDS BUSES drag|still\n");
        return 2;
    }
    const std::string program = argv[1], numen = argv[2], name = argv[3];
    const auto sounds = split(argv[4]), buses = split(argv[5]);
    const bool drags = std::string(argv[6]) == "drag";
    const std::string session = "test-sound-" + name + "-" + std::to_string(::getpid());
    auto ask = [&](std::vector<std::string> words) {
        words.insert(words.begin(), {numen, "--session", session});
        return run(words);
    };

    auto started = launch({program, "--session", session, "--size", "640x360"});
    check(started.has_value(), name + " starts");
    if (!started) return finish(("sound " + name).c_str());
    const pid_t pid = *started;
    bool up = false;
    const auto deadline = std::chrono::steady_clock::now() + 120s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (ask({"ping"}).status == 0) {
            up = true;
            break;
        }
        if (exited(pid, 0ms)) break;
        std::this_thread::sleep_for(100ms);
    }
    check(up, name + " answers through its socket");
    if (!up) {
        abandon(pid);
        return finish(("sound " + name).c_str());
    }
    Ran status;
    for (int i = 0; i < 600; ++i) {
        status = ask({"status"});
        if (number(status.out, "frames").value_or(0) >= 10) break;
        std::this_thread::sleep_for(50ms);
    }
    check(shown(status.out), name + " shows its window: " + status.out);
    check(number(status.out, "frames").value_or(0) >= 10, name + " draws frames: " + status.out);

    Ran stored;
    for (int i = 0; i < 300; ++i) {
        stored = ask({"audio", "sounds"});
        bool all = stored.status == 0;
        for (const auto &sound : sounds) all = all && stored.out.find("\"" + sound) != std::string::npos;
        if (all) break;
        std::this_thread::sleep_for(100ms);
    }
    check(stored.status == 0, "audio sounds is answered: " + stored.out);
    for (const auto &sound : sounds)
        check(stored.out.find("\"" + sound) != std::string::npos, name + " has the computed sound " + sound + ": " + stored.out);

    Ran first = ask({"audio", "status"});
    check(first.out.find("\"output\":0") != std::string::npos, name + " runs silent: nothing reaches the speakers: " + first.out);
    check(number(first.out, "voices").value_or(0) >= 1, name + " plays voices: " + first.out);
    std::this_thread::sleep_for(800ms);
    Ran second = ask({"audio", "status"});
    std::printf("%s\n", second.out.c_str());
    for (const auto &bus : buses)
        check(held(second.out, bus) > 0.0, name + " carries sound on the " + bus + " bus: " + std::to_string(held(second.out, bus)));

    if (drags) {
        Ran before = ask({"view"});
        check(before.status == 0 && decimal(before.out, "yaw").value_or(1) == 0, "the view starts unturned: " + before.out);
        Ran dragged = ask({"mouse", "drag", "200", "180", "420", "150", "300"});
        check(dragged.status == 0, "mouse drag is answered: " + dragged.out);
        std::this_thread::sleep_for(200ms);
        Ran after = ask({"view"});
        check(decimal(after.out, "yaw").value_or(0) > 0.5, "dragging to the right turns the view: " + after.out);
        check(decimal(after.out, "pitch").value_or(0) < 0, "dragging up tilts the view: " + after.out);
        Ran scrolled = ask({"mouse", "scroll", "0", "5"});
        check(scrolled.status == 0, "mouse scroll is answered: " + scrolled.out);
        std::this_thread::sleep_for(200ms);
        Ran zoomed = ask({"view"});
        check(decimal(zoomed.out, "zoom").value_or(1) < 1, "scrolling brings the view closer: " + zoomed.out);
        Ran reset = ask({"view", "reset"});
        check(decimal(reset.out, "yaw").value_or(1) == 0 && decimal(reset.out, "zoom").value_or(0) == 1, "view reset returns the camera: " + reset.out);
    }

    check(ask({"audio", "status"}).out.find("\"output\":0") != std::string::npos, name + " stayed silent to the end");
    check(ask({"quit"}).status == 0, "quit is answered");
    const auto code = exited(pid, 15s);
    check(code.has_value() && *code == 0, name + " ends by itself after quit");
    if (!code) abandon(pid);
    return finish(("sound " + name).c_str());
}
