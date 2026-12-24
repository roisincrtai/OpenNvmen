#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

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
    Program p{numen, "farlight-" + graphics + "-" + std::to_string(::getpid())};
    std::string suite = "farlight " + graphics;
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "Farlight starts and answers ping through its socket");
    if (!up) return numen::testing::finish(suite.c_str());

    Ran status = p.waitFrames(30);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"scene\"") != std::string::npos, "Farlight draws a 3D scene: " + status.out);
    check(shown(status.out), "the window is shown at the normal level: " + status.out);

    Ran title = p.ask({"game"});
    check(word(title.out, "phase") == "title", "the game opens on its title screen: " + title.out);
    check(number(title.out, "bodies").value_or(0) > 60, "the station, its ring and the ice field are in the physics world: " + title.out);
    double angle1 = decimal(title.out, "ring_angle").value_or(0);
    Image title1 = p.shot("title1");
    std::this_thread::sleep_for(600ms);
    Image title2 = p.shot("title2");
    check(compare(title1, title2).mean > 0.03, "the title flight around the station moves by itself");
    double angle2 = decimal(p.ask({"game"}).out, "ring_angle").value_or(0);
    check(std::fabs(angle2 - angle1) > 0.05, "the habitat ring spins");

    Ran started = p.ask({"game", "start"});
    check(word(started.out, "phase") == "briefing", "game start shows the briefing: " + started.out);
    check(number(started.out, "lives").value_or(0) == 3 && decimal(started.out, "station").value_or(0) == 100,
          "the run starts with three interceptors and a whole station: " + started.out);
    Ran wave = p.ask({"game", "wave"});
    check(word(wave.out, "phase") == "playing" && number(wave.out, "wave").value_or(0) == 1, "the first wave arrives: " + wave.out);
    check(number(wave.out, "raiders").value_or(0) >= 4, "the wave has raiders: " + wave.out);

    Ran playing = p.waitFrames(number(p.ask({"status"}).out, "frames").value_or(0) + 120);
    double gpu = decimal(playing.out, "gpu_ms").value_or(1e9), frame = decimal(playing.out, "frame_ms").value_or(1e9);
    auto pixels = numbers(playing.out, "pixels");
    std::printf("farlight %s in flight at 1280x720: gpu %.2f ms, frame interval %.2f ms, %ldx%ld pixels\n", graphics.c_str(), gpu, frame,
                pixels.size() == 2 ? pixels[0] : 0L, pixels.size() == 2 ? pixels[1] : 0L);
    check(gpu > 0 && gpu < kFrameBudget, "the GPU draws a frame within the 60 Hz budget: " + std::to_string(gpu));
    check(frame > 0 && frame < 25, "frames follow each other at the display rate: " + std::to_string(frame));

    Ran before = p.ask({"game"});
    p.ask({"key", "down", "w"});
    std::this_thread::sleep_for(1500ms);
    p.ask({"key", "release"});
    Ran faster = p.ask({"game"});
    check(decimal(faster.out, "set_speed").value_or(0) > decimal(before.out, "set_speed").value_or(0) + 30, "w opens the throttle: " + faster.out);
    check(decimal(faster.out, "speed").value_or(0) > decimal(before.out, "speed").value_or(0) + 10, "the interceptor speeds up: " + faster.out);

    std::string heading1 = faster.out;
    p.ask({"key", "down", "up"});
    std::this_thread::sleep_for(700ms);
    p.ask({"key", "release"});
    Ran turned = p.ask({"game"});
    check(decimal(turned.out, "climb").value_or(0) < decimal(heading1, "climb").value_or(0) - 0.15, "the up arrow pitches the nose down: " + turned.out);

    long shots = number(turned.out, "shots").value_or(0);
    p.ask({"key", "down", "space"});
    std::this_thread::sleep_for(800ms);
    p.ask({"key", "release"});
    Ran fired = p.ask({"game"});
    check(number(fired.out, "shots").value_or(0) >= shots + 5, "space fires the cannon: " + fired.out);
    check(number(fired.out, "effects").value_or(0) > number(turned.out, "effects").value_or(0), "the cannon sounds: " + fired.out);

    Ran audio = p.ask({"audio", "status"});
    check(number(audio.out, "started").value_or(0) >= 8, "the engine, cabin, space and tone sounds are started: " + audio.out);
    check(audio.out.find("\"output\":0") != std::string::npos, "the tests run silent: " + audio.out);
    check(number(audio.out, "voices").value_or(0) >= 5, "the ship's sounds play: " + audio.out);
    check(peak(audio.out, "effects") > 0.001, "the engine reaches the effects bus: " + audio.out);
    check(peak(audio.out, "music") > 0.001, "the battle music plays: " + audio.out);
    check(peak(audio.out, "ambience") > 0.001, "the cabin hum plays: " + audio.out);
    Ran sounds = p.ask({"audio", "sounds"});
    for (const char *name : {"thrust", "rcs", "cabin", "cannon.0", "hostile.0", "launch", "blast.0", "big", "clang.0", "alarm", "lock.held"})
        check(sounds.out.find(name) != std::string::npos, std::string("the synthesised sound is stored: ") + name);

    Ran demo = p.ask({"game", "demo", "on"});
    check(demo.out.find("\"demo\":true") != std::string::npos, "demo mode starts: " + demo.out);
    p.ask({"game", "start"});
    p.ask({"game", "wave"});
    long kills = 0;
    std::string last;
    for (int i = 0; i < 240 && kills < 1; ++i) {
        std::this_thread::sleep_for(500ms);
        last = p.ask({"game"}).out;
        kills = number(last, "kills").value_or(0);
    }
    check(kills >= 1, "the demo pilot shoots down a raider: " + last);
    check(number(last, "score").value_or(0) >= 100, "a kill scores: " + last);
    check(number(last, "hostile_shots").value_or(0) > 0, "the raiders fire back: " + last);
    std::this_thread::sleep_for(300ms);
    Ran after = p.ask({"game"});
    check(number(after.out, "shards").value_or(0) > 0, "the wreck breaks into tumbling pieces: " + after.out);
    check(number(after.out, "fireballs").value_or(0) > 0, "the kill blows up as a raymarched fireball: " + after.out);
    Image moving1 = p.shot("demo1");
    std::this_thread::sleep_for(400ms);
    Image moving2 = p.shot("demo2");
    check(compare(moving1, moving2).mean > 0.03, "the picture follows the fight");
    keepPicture(numen, p.session, "farlight", graphics);

    auto code = p.stop();
    check(code && *code == 0, "Farlight quits cleanly");
    return numen::testing::finish(suite.c_str());
}

}

int main(int argc, char **argv) {
    if (argc == 4) return play(argv[1], argv[2], argv[3]);
    std::fprintf(stderr, "usage: farlight_tests PROGRAM NUMEN GRAPHICS\n");
    return 2;
}
