#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

#include <cmath>
#include <cstring>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

constexpr double kFrameBudget = 16.7;

struct Hero {
    double x = 0, y = 0, vx = 0, vy = 0;
    bool grounded = false;
    long lives = 0, score = 0, seeds = 0, level = 0, deaths = 0, stomps = 0, springs = 0;
    std::string phase, state;
};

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
    int depth = 1;
    while (*p && depth > 0) {
        if (*p == '[' || *p == ']' || *p == ',') {
            depth += *p == '[' ? 1 : (*p == ']' ? -1 : 0);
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
        auto deadline = std::chrono::steady_clock::now() + 30s;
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
        for (int i = 0; i < 400; ++i) {
            status = ask({"status"});
            if (number(status.out, "frames").value_or(0) >= frames) break;
            std::this_thread::sleep_for(25ms);
        }
        return status;
    }

    Hero hero() const {
        Ran answer = ask({"hero"});
        Hero h;
        auto p = decimals(answer.out, "position"), v = decimals(answer.out, "velocity");
        if (p.size() == 2) h.x = p[0], h.y = p[1];
        if (v.size() == 2) h.vx = v[0], h.vy = v[1];
        h.grounded = answer.out.find("\"grounded\":true") != std::string::npos;
        h.lives = number(answer.out, "lives").value_or(-1);
        h.score = number(answer.out, "score").value_or(-1);
        h.seeds = number(answer.out, "seeds").value_or(-1);
        h.level = number(answer.out, "level").value_or(-1);
        h.deaths = number(answer.out, "deaths").value_or(-1);
        h.stomps = number(answer.out, "stomps").value_or(-1);
        h.springs = number(answer.out, "springs").value_or(-1);
        h.phase = word(answer.out, "phase");
        h.state = word(answer.out, "state");
        return h;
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

struct Route {
    bool reached = false;
    Hero last;
    long jumps = 0;
    double seconds = 0;
};

Route playLevelOne(const Program &p, double stopAt = 1e9) {
    const double triggers[] = {14.4, 30.7, 88.5, 94.3, 110.2};
    Route route;
    p.ask({"key", "release"});
    p.ask({"step", "0.5"});
    p.ask({"key", "down", "right", "shift"});
    bool jumping = false, waiting = false, crossed = false;
    double held = 0, slow = 0;
    const double tick = 1.0 / 30;
    for (int i = 0; i < 30 * 90; ++i) {
        Hero h = p.hero();
        route.last = h;
        if (h.phase == "cleared" || h.level == 2) {
            route.reached = true;
            break;
        }
        if (h.phase == "over" || h.x > stopAt) break;
        std::string world = p.ask({"world"}).out;
        auto movers = decimals(world, "movers");
        auto enemies = decimals(world, "enemies");
        bool jump = false;
        if (h.grounded && !jumping) {
            for (double t : triggers)
                if (h.x > t - 0.7 && h.x < t) jump = true;
            for (std::size_t e = 0; e + 2 < enemies.size(); e += 3) {
                double dx = enemies[e] - h.x, dy = enemies[e + 1] - h.y;
                if (enemies[e + 2] > 0.5 && dx > 0.4 && dx < 2.8 && std::fabs(dy) < 1.5) jump = true;
            }
            slow = h.vx < 1.5 ? slow + tick : 0;
            if (slow > 0.15) jump = true;
        }
        double top = -1, rising = 0;
        for (std::size_t m = 0; m + 2 < movers.size(); m += 3)
            if (movers[m] > 60 && movers[m] < 72) top = movers[m + 1], rising = movers[m + 2];
        if (!crossed && top > 0) {
            if (h.x > 60.6 && h.x < 63 && h.grounded && !waiting) {
                waiting = true;
                p.ask({"key", "up", "right", "shift"});
            }
            if (waiting) {
                jump = false;
                slow = 0;
                if (top > 4.2 && top < 5.0 && rising > 0) {
                    waiting = false;
                    crossed = true;
                    p.ask({"key", "down", "right", "shift"});
                    p.ask({"step", "0.12"});
                    jump = true;
                }
            }
        }
        if (crossed && h.x > 65 && h.x < 69.5 && h.grounded && top > 5.2) jump = true;
        if (jump) {
            p.ask({"key", "down", "space"});
            jumping = true;
            held = 0;
            ++route.jumps;
        } else if (jumping) {
            held += tick;
            if (held > 0.28) {
                p.ask({"key", "up", "space"});
                jumping = false;
            }
        }
        p.ask({"step", "0.0333333"});
        route.seconds += tick;
    }
    p.ask({"key", "release"});
    return route;
}

int play(const std::string &program, const std::string &numen, const std::string &graphics) {
    Program p{numen, "platformer-" + graphics + "-" + std::to_string(::getpid())};
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "the platformer starts and answers ping through its socket");
    if (!up) return numen::testing::finish(("platformer " + graphics).c_str());

    Ran status = p.waitFrames(30);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"canvas\"") != std::string::npos, "the platformer shows a 2D canvas");
    check(status.out.find("\"visible\":true") != std::string::npos, "the window is shown");
    check(shown(status.out), "the window is shown at the normal level: " + status.out);
    check(numbers(status.out, "size") == std::vector<long>{1280, 720}, "the window is 1280x720 points");
    check(number(status.out, "sprites").value_or(0) > 150, "the canvas draws a whole scene of sprites: " + status.out);
    check(number(status.out, "layers").value_or(0) >= 8, "the canvas has parallax, world, glow and HUD layers");

    Ran playing = p.waitFrames(number(status.out, "frames").value_or(0) + 90);
    double gpu = decimal(playing.out, "gpu_ms").value_or(1e9), frame = decimal(playing.out, "frame_ms").value_or(1e9);
    std::printf("platformer %s playing at 1280x720: gpu %.2f ms, frame interval %.2f ms\n", graphics.c_str(), gpu, frame);
    check(gpu > 0 && gpu < kFrameBudget, "the GPU draws a frame within the 60 Hz budget: " + std::to_string(gpu));
    check(frame > 0 && frame < 25, "frames follow each other at the display rate: " + std::to_string(frame));
    Image alive1 = p.shot("alive1");
    std::this_thread::sleep_for(400ms);
    Image alive2 = p.shot("alive2");
    check(compare(alive1, alive2).mean > 0.05, "the picture moves by itself: fireflies, leaves and the idle hero");

    Ran paused = p.ask({"pause"});
    check(paused.status == 0 && paused.out.find("\"paused\":true") != std::string::npos, "pause is answered: " + paused.out);
    check(p.ask({"level", "1"}).status == 0, "level 1 can be started fresh");
    Hero start = p.hero();
    check(start.lives == 3 && start.score == 0 && start.seeds == 0 && start.level == 1, "a fresh level starts with three lives and no score");
    check(start.state == "idle" || start.state == "fall" || start.state == "land", "the hero starts at rest: " + start.state);
    p.ask({"step", "0.5"});
    Hero settled = p.hero();
    check(settled.grounded && settled.state == "idle", "the hero stands on the ground: " + settled.state);

    p.ask({"key", "down", "right"});
    p.ask({"step", "0.6"});
    Hero walking = p.hero();
    check(walking.x > settled.x + 2 && walking.state == "run" && walking.vx > 5, "holding right runs the hero to the right");
    p.ask({"key", "down", "space"});
    p.ask({"step", "0.15"});
    Hero rising = p.hero();
    check(rising.state == "jump" && rising.vy > 0 && !rising.grounded, "space makes the hero jump: " + rising.state);
    p.ask({"key", "release"});
    p.ask({"step", "1"});
    Hero landed = p.hero();
    check(landed.grounded && landed.seeds >= 1 && landed.score >= 10, "the hero lands and has collected seeds on the way");

    p.ask({"level", "1"});
    Route route = playLevelOne(p);
    std::printf("platformer %s route: %.1f s, %ld jumps, x %.1f, %ld seeds, score %ld, lives %ld, stomps %ld, springs %ld\n", graphics.c_str(),
                route.seconds, route.jumps, route.last.x, route.last.seeds, route.last.score, route.last.lives, route.last.stomps, route.last.springs);
    check(route.reached, "a scripted route through level 1 reaches the goal: stopped at x " + std::to_string(route.last.x) + " in phase " + route.last.phase);
    check(route.last.seeds >= 25, "the route collects seeds: " + std::to_string(route.last.seeds));
    check(route.last.score > route.last.seeds * 10, "seeds, stomps and the goal add to the score: " + std::to_string(route.last.score));
    check(route.last.springs >= 1, "the route bounces on a spring");
    p.ask({"step", "3.5"});
    Hero next = p.hero();
    check(next.level == 2 && next.phase == "playing", "clearing level 1 opens level 2, the crystal cave");
    Image cave = p.shot("cave");
    check(!cave.empty(), "the cave can be pictured");

    p.ask({"level", "1"});
    p.ask({"key", "down", "right"});
    long lives = 3;
    for (int i = 0; i < 300 && lives == 3; ++i) {
        p.ask({"step", "0.05"});
        lives = p.hero().lives;
    }
    Hero lost = p.hero();
    check(lives == 2 && lost.deaths == 1, "running right without jumping loses a life: " + std::to_string(lives));
    p.ask({"key", "release"});
    p.ask({"step", "2"});
    Hero again = p.hero();
    check(again.phase == "playing" && again.x < 6 && again.lives == 2, "the hero comes back at the start with one life fewer");

    p.ask({"level", "1"});
    p.ask({"key", "down", "right", "shift"});
    p.ask({"step", "1.5"});
    Image first = p.shot("first");
    keepPicture(numen, p.session, "platformer", graphics);
    Image same = p.shot("same");
    p.ask({"key", "release"});
    p.ask({"level", "1"});
    p.ask({"key", "down", "right", "shift"});
    p.ask({"step", "1.5"});
    Image replay = p.shot("replay");
    const long scale = scaleOf(status.out);
    check(!first.empty() && first.width == 1280 * scale && first.height == 720 * scale, "a screenshot is the whole picture at full pixel density");
    check(compare(first, same).largest <= 1, "a paused game draws the same picture twice");
    check(compare(first, replay).largest <= 1, "the same keys over the same steps replay the same game");
    p.ask({"step", "0.5"});
    check(compare(first, p.shot("later")).mean > 1, "the picture changes as the game steps on");
    p.ask({"key", "release"});

    check(p.ask({"key", "down", "nosuchkey"}).status == 1, "an unknown key is an error");
    check(p.ask({"step", "-1"}).status == 1, "a negative step is an error");
    check(p.ask({"time", "5"}).status == 1, "a canvas cannot jump to a time");
    check(p.ask({"level", "9"}).status == 1, "a missing level is an error");
    check(p.ask({"camera", "1", "2", "3", "0", "0", "0"}).status == 1, "a canvas has no 3D camera");
    Ran audio = p.ask({"audio", "status"});
    check(audio.out.find("\"output\":0") != std::string::npos, "the tests run silent: " + audio.out);
    check(p.ask({"audio", "sounds"}).out.find("jump") != std::string::npos, "the synthesised sounds are loaded");
    Ran late = p.ask({"status"});
    check(shown(late.out), "the window is still shown after the whole run: " + late.out);
    Ran resumed = p.ask({"resume"});
    check(resumed.out.find("\"paused\":false") != std::string::npos, "resume is answered");

    auto code = p.stop();
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    return numen::testing::finish(("platformer " + graphics).c_str());
}

Image capture(const std::string &program, const std::string &numen, const std::string &graphics) {
    Program p{numen, "platformer-match-" + graphics + "-" + std::to_string(::getpid())};
    Image image;
    bool up = p.start(program, graphics);
    check(up, graphics + " starts");
    if (!up) return image;
    p.waitFrames(10);
    p.ask({"pause"});
    p.ask({"level", "1"});
    p.ask({"key", "down", "right", "shift"});
    p.ask({"step", "1.2"});
    p.ask({"key", "down", "space"});
    p.ask({"step", "0.25"});
    image = p.shot("match");
    auto code = p.stop();
    check(code.has_value() && *code == 0, graphics + " ends after quit");
    return image;
}

int match(const std::string &program, const std::string &numen) {
    Image metal = capture(program, numen, "metal");
    Image opengl = capture(program, numen, "opengl");
    check(!metal.empty() && !opengl.empty(), "both back ends give a screenshot");
    Difference d = compare(metal, opengl);
    std::printf("platformer metal against opengl: mean absolute difference r %.3f g %.3f b %.3f, %.4f%% of pixels differ by more than 16, largest %d\n",
                d.channel[0], d.channel[1], d.channel[2], d.outliers * 100, d.largest);
    check(d.channel[0] <= 1.5 && d.channel[1] <= 1.5 && d.channel[2] <= 1.5, "Metal and OpenGL agree within 1.5 levels per channel on average");
    check(d.outliers <= 0.01, "fewer than 1% of pixels differ by more than 16 levels between Metal and OpenGL");
    return numen::testing::finish("platformer match");
}

}

int shoot(const std::string &program, const std::string &numen, const std::string &graphics, const std::string &path) {
    Program p{numen, "platformer-shoot-" + graphics + "-" + std::to_string(::getpid())};
    bool up = p.start(program, graphics);
    check(up, graphics + " starts");
    if (!up) return numen::testing::finish("platformer shoot");
    p.waitFrames(10);
    p.ask({"pause"});
    p.ask({"overlay", "off"});
    p.ask({"level", "1"});
    playLevelOne(p, 52.4);
    Ran answer = p.ask({"screenshot", path});
    check(answer.status == 0, "the screenshot is written: " + answer.out);
    auto code = p.stop();
    check(code.has_value() && *code == 0, graphics + " ends after quit");
    return numen::testing::finish("platformer shoot");
}

int main(int argc, char **argv) {
    if (argc == 6 && std::strcmp(argv[1], "--shoot") == 0) return shoot(argv[2], argv[3], argv[4], argv[5]);
    if (argc == 4 && std::strcmp(argv[1], "--match") == 0) return match(argv[2], argv[3]);
    if (argc == 4) return play(argv[1], argv[2], argv[3]);
    std::fprintf(stderr, "usage: platformer_tests PROGRAM NUMEN GRAPHICS | platformer_tests --match PROGRAM NUMEN | platformer_tests --shoot PROGRAM NUMEN GRAPHICS PATH\n");
    return 2;
}
