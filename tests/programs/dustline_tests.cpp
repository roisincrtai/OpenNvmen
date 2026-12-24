#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

constexpr double kFrameBudget = 16.7;

std::string word(const std::string &json, const std::string &key) {
    auto at = json.find("\"" + key + "\":\"");
    if (at == std::string::npos) return {};
    auto start = at + key.size() + 4;
    return json.substr(start, json.find('"', start) - start);
}

std::vector<double> decimals(const std::string &json, const std::string &key) {
    std::vector<double> out;
    auto at = json.find("\"" + key + "\":[");
    if (at == std::string::npos) return out;
    const char *p = json.c_str() + at + key.size() + 4;
    while (*p && *p != ']') {
        if (*p == ',') {
            ++p;
            continue;
        }
        char *end = nullptr;
        double value = std::strtod(p, &end);
        if (end == p) break;
        out.push_back(value);
        p = end;
    }
    return out;
}

double peak(const std::string &json, const std::string &bus) {
    auto at = json.find("\"" + bus + "\":{");
    if (at == std::string::npos) return 0;
    std::string rest = json.substr(at);
    auto values = decimals(rest.substr(0, rest.find('}')), "peak");
    double best = 0;
    for (double v : values) best = std::max(best, v);
    return best;
}

struct Program {
    std::string numen, session;
    pid_t pid = 0;

    Ran ask(std::vector<std::string> words) const {
        words.insert(words.begin(), {numen, "--session", session});
        return run(words);
    }

    bool start(const std::string &program, const std::string &graphics) {
        auto started = launch({program, "--session", session, "--graphics", graphics, "--size", "1280x720"});
        if (!started) return false;
        pid = *started;
        auto deadline = std::chrono::steady_clock::now() + 60s;
        while (std::chrono::steady_clock::now() < deadline) {
            if (ask({"ping"}).status == 0) return true;
            if (exited(pid, 0ms)) return false;
            std::this_thread::sleep_for(50ms);
        }
        abandon(pid);
        return false;
    }

    Ran waitFrames(long frames) const {
        Ran status;
        for (int i = 0; i < 800; ++i) {
            status = ask({"status"});
            if (number(status.out, "frames").value_or(0) >= frames) break;
            std::this_thread::sleep_for(25ms);
        }
        return status;
    }

    Image shot(const std::string &name) const {
        std::string path = (std::filesystem::temp_directory_path() / (session + "-" + name + ".png")).string();
        Ran answer = ask({"screenshot", path});
        Image image = answer.status == 0 ? loadPNG(path) : Image{};
        std::filesystem::remove(path);
        return image;
    }

    std::optional<int> stop() {
        Ran quit = ask({"quit"});
        check(quit.status == 0, "quit is answered: " + quit.out);
        auto code = exited(pid, 20s);
        if (!code) {
            ::kill(pid, SIGKILL);
            ::waitpid(pid, nullptr, 0);
        }
        return code;
    }
};

int play(const std::string &program, const std::string &numen, const std::string &graphics) {
    Program p{numen, "dustline-" + graphics + "-" + std::to_string(::getpid())};
    std::string suite = "dustline " + graphics;
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "Dustline starts and answers ping through its socket");
    if (!up) return numen::testing::finish(suite.c_str());

    Ran status = p.waitFrames(30);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"scene\"") != std::string::npos, "Dustline draws a 3D scene: " + status.out);
    check(shown(status.out), "the window is shown at the normal level: " + status.out);

    Ran title = p.ask({"game"});
    check(word(title.out, "phase") == "title", "the game opens on its title screen: " + title.out);
    check(number(title.out, "props").value_or(0) > 60, "the stage has stacks and fences to knock down: " + title.out);
    check(decimal(title.out, "length").value_or(0) > 1500, "the stage is a long gravel loop: " + title.out);
    Image title1 = p.shot("title1");
    std::this_thread::sleep_for(500ms);
    Image title2 = p.shot("title2");
    check(compare(title1, title2).mean > 0.05, "the title flight over the quarry moves by itself");

    Ran started = p.ask({"game", "start"});
    check(word(started.out, "phase") == "countdown", "game start begins the countdown: " + started.out);
    std::this_thread::sleep_for(500ms);
    Ran grid = p.ask({"game"});
    check(number(grid.out, "wheels").value_or(0) == 4, "the car stands on all four wheels: " + grid.out);
    check(std::fabs(decimal(grid.out, "speed").value_or(9)) < 0.5, "the car waits at the start: " + grid.out);
    std::string phase;
    for (int i = 0; i < 40 && phase != "racing"; ++i) {
        std::this_thread::sleep_for(100ms);
        phase = word(p.ask({"game"}).out, "phase");
    }
    check(phase == "racing", "the stage starts after the countdown");

    Ran playing = p.waitFrames(number(p.ask({"status"}).out, "frames").value_or(0) + 120);
    double gpu = decimal(playing.out, "gpu_ms").value_or(1e9), frame = decimal(playing.out, "frame_ms").value_or(1e9);
    auto pixels = numbers(playing.out, "pixels");
    std::printf("dustline %s racing at 1280x720: gpu %.2f ms, frame interval %.2f ms, %ldx%ld pixels\n", graphics.c_str(), gpu, frame,
                pixels.size() == 2 ? pixels[0] : 0L, pixels.size() == 2 ? pixels[1] : 0L);
    check(gpu > 0 && gpu < kFrameBudget, "the GPU draws a frame within the 60 Hz budget: " + std::to_string(gpu));
    check(frame > 0 && frame < 25, "frames follow each other at the display rate: " + std::to_string(frame));

    double before = decimal(p.ask({"game"}).out, "progress").value_or(0);
    p.ask({"key", "down", "w"});
    std::this_thread::sleep_for(3000ms);
    Ran driving = p.ask({"game"});
    double dust = decimal(driving.out, "dust").value_or(0);
    for (int i = 0; i < 20 && dust <= 1; ++i) {
        std::this_thread::sleep_for(100ms);
        dust = std::max(dust, decimal(p.ask({"game"}).out, "dust").value_or(0));
    }
    p.ask({"key", "release"});
    check(decimal(driving.out, "speed").value_or(0) > 8, "holding w accelerates the car: " + driving.out);
    check(decimal(driving.out, "rpm").value_or(0) > 2000, "the engine revs: " + driving.out);
    check(number(driving.out, "gear").value_or(0) >= 2, "the gearbox changes up: " + driving.out);
    check(decimal(driving.out, "progress").value_or(0) > before + 15, "the car drives along the stage: " + driving.out);
    check(dust > 1, "the tyres raise dust while the wheels are on the ground: " + std::to_string(dust) + " " + driving.out);
    check(decimal(driving.out, "dirt").value_or(0) > 0, "dust starts to settle on the car: " + driving.out);
    long firedBefore = number(driving.out, "firings").value_or(0);
    std::this_thread::sleep_for(500ms);
    long firedAfter = number(p.ask({"game"}).out, "firings").value_or(0);
    check(firedAfter - firedBefore > 20, "the engine sound is made live, one pulse per cylinder firing: " + std::to_string(firedAfter - firedBefore));

    Ran audio = p.ask({"audio", "status"});
    check(number(audio.out, "started").value_or(0) >= 8, "the live engine, gravel and wind sounds are started: " + audio.out);
    check(audio.out.find("\"output\":0") != std::string::npos, "the tests run silent: " + audio.out);
    check(number(audio.out, "voices").value_or(0) >= 6, "the car's sounds play: " + audio.out);
    check(peak(audio.out, "effects") > 0.001, "the engine reaches the effects bus: " + audio.out);
    check(peak(audio.out, "music") > 0.001, "the stage music plays: " + audio.out);
    Ran sounds = p.ask({"audio", "sounds"});
    for (const char *name : {"gravel", "scrub", "steel.0", "straw.0", "snap"})
        check(sounds.out.find(name) != std::string::npos, std::string("the synthesised sound is stored: ") + name);

    long effectsBefore = number(p.ask({"game"}).out, "effects").value_or(0);
    Ran aimed = p.ask({"game", "aim", "0"});
    check(aimed.out.find("\"ok\":true") != std::string::npos, "the car can be lined up with a stack: " + aimed.out);
    p.ask({"key", "down", "w"});
    std::string smash;
    long knocked = 0;
    for (int i = 0; i < 30 && knocked < 1; ++i) {
        std::this_thread::sleep_for(200ms);
        smash = p.ask({"game"}).out;
        knocked = number(smash, "knocked").value_or(0);
    }
    std::this_thread::sleep_for(800ms);
    p.ask({"key", "release"});
    smash = p.ask({"game"}).out;
    check(number(smash, "knocked").value_or(0) >= 2, "driving into a stack knocks it down: " + smash);
    check(number(smash, "impacts").value_or(0) >= 1, "the stack's pieces hit each other and the car: " + smash);
    check(number(smash, "effects").value_or(0) > effectsBefore, "the impacts sound: " + smash);

    Ran demo = p.ask({"game", "demo", "on"});
    check(demo.out.find("\"demo\":true") != std::string::npos, "demo mode starts: " + demo.out);
    p.ask({"game", "start"});
    long gates = 0;
    std::string last;
    for (int i = 0; i < 180 && gates < 1; ++i) {
        std::this_thread::sleep_for(500ms);
        last = p.ask({"game"}).out;
        gates = number(last, "gates").value_or(0);
    }
    check(gates >= 1, "the demo driver reaches the first checkpoint: " + last);
    check(number(last, "resets").value_or(9) <= 1, "the demo driver stays on the road: " + last);
    Image moving1 = p.shot("demo1");
    std::this_thread::sleep_for(400ms);
    Image moving2 = p.shot("demo2");
    check(compare(moving1, moving2).mean > 0.05, "the picture follows the car along the stage");
    Ran dusty = p.ask({"game", "dirt", "0.55"});
    check(std::fabs(decimal(dusty.out, "dirt").value_or(0) - 0.55) < 0.01, "game dirt sets how dusty the car is: " + dusty.out);
    std::this_thread::sleep_for(400ms);
    keepPicture(numen, p.session, "dustline", graphics);

    auto code = p.stop();
    check(code && *code == 0, "Dustline quits cleanly");
    return numen::testing::finish(suite.c_str());
}

}

int main(int argc, char **argv) {
    if (argc == 4) return play(argv[1], argv[2], argv[3]);
    std::fprintf(stderr, "usage: dustline_tests PROGRAM NUMEN GRAPHICS\n");
    return 2;
}
