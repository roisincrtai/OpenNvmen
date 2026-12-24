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

bool has(const std::string &json, const std::string &text) { return json.find(text) != std::string::npos; }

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

struct Hero {
    double x = 0, y = 0, vx = 0, vy = 0;
    bool grounded = false, rope = false, gliding = false;
    std::string motion, ground;
};

struct State {
    std::string phase, name, json;
    long level = -1, score = -1, lives = -1, vials = -1, lamps = -1, menu = -1, chosen = -1, deaths = -1, stomps = -1, music = -2;
    bool coat = false, grapnel = false, lantern = false;
};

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
        h.grounded = has(answer.out, "\"grounded\":true");
        h.rope = has(answer.out, "\"rope\":true");
        h.gliding = has(answer.out, "\"gliding\":true");
        h.motion = word(answer.out, "motion");
        h.ground = word(answer.out, "ground");
        return h;
    }

    State game() const {
        Ran answer = ask({"game"});
        State s;
        s.json = answer.out;
        s.phase = word(answer.out, "phase");
        s.level = number(answer.out, "level").value_or(-1);
        s.score = number(answer.out, "score").value_or(-1);
        s.lives = number(answer.out, "lives").value_or(-1);
        s.vials = number(answer.out, "vials").value_or(-1);
        s.lamps = number(answer.out, "lamps").value_or(-1);
        s.menu = number(answer.out, "menu").value_or(-1);
        s.chosen = number(answer.out, "chosen").value_or(-1);
        s.deaths = number(answer.out, "deaths").value_or(-1);
        s.stomps = number(answer.out, "stomps").value_or(-1);
        s.music = number(answer.out, "music").value_or(-2);
        s.coat = has(answer.out, "\"coat\":true");
        s.grapnel = has(answer.out, "\"grapnel\":true");
        s.lantern = has(answer.out, "\"lantern\":true");
        return s;
    }

    std::string world() const { return ask({"world"}).out; }

    bool click(std::size_t item) const {
        ask({"mouse"});
        State s = game();
        auto boxes = decimals(s.json, "boxes");
        auto view = decimals(s.json, "view");
        if (boxes.size() < item * 2 + 2 || view.size() != 2) return false;
        double x = (boxes[item * 2] + 1) * 0.5 * view[0], y = (1 - boxes[item * 2 + 1]) * 0.5 * view[1];
        std::string sx = std::to_string(x), sy = std::to_string(y);
        bool moved = ask({"mouse", "move", sx, sy}).status == 0;
        bool down = ask({"mouse", "down", sx, sy}).status == 0;
        bool up = ask({"mouse", "up", sx, sy}).status == 0;
        return moved && down && up;
    }

    void hold(std::vector<std::string> keys, double seconds) const {
        std::vector<std::string> words = {"key", "down"};
        words.insert(words.end(), keys.begin(), keys.end());
        ask(words);
        ask({"step", std::to_string(seconds)});
        ask({"key", "release"});
    }

    void warp(double x, double y) const { ask({"warp", std::to_string(x), std::to_string(y)}); }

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
    Program p{numen, "tidewick-" + graphics + "-" + std::to_string(::getpid())};
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "Tidewick starts and answers ping through its socket");
    if (!up) return numen::testing::finish(("tidewick " + graphics).c_str());

    Ran status = p.waitFrames(30);
    check(has(status.out, "\"graphics\":\"" + graphics + "\""), "status names the graphics: " + status.out);
    check(has(status.out, "\"stage\":\"canvas\""), "Tidewick shows a 2D canvas");
    check(has(status.out, "\"visible\":true") && shown(status.out), "the window is shown: " + status.out);
    check(numbers(status.out, "size") == std::vector<long>{1280, 720}, "the window is 1280x720 points");
    check(number(status.out, "layers").value_or(0) >= 18, "the canvas has sky, parallax, water, tile, actor, rain, glow, shade and HUD layers: " + status.out);
    check(number(status.out, "sprites").value_or(0) > 300, "the title scene draws the harbour, rain and the menu: " + status.out);
    Ran playing = p.waitFrames(number(status.out, "frames").value_or(0) + 90);
    double gpu = decimal(playing.out, "gpu_ms").value_or(1e9), frame = decimal(playing.out, "frame_ms").value_or(1e9);
    std::printf("tidewick %s title at 1280x720: gpu %.2f ms, frame interval %.2f ms, %ld sprites\n", graphics.c_str(), gpu, frame,
                number(playing.out, "sprites").value_or(0));
    check(gpu > 0 && gpu < kFrameBudget, "the GPU draws a frame within the 60 Hz budget: " + std::to_string(gpu));
    check(frame > 0 && frame < 25, "frames follow each other at the display rate: " + std::to_string(frame));
    Image alive1 = p.shot("alive1");
    std::this_thread::sleep_for(400ms);
    Image alive2 = p.shot("alive2");
    check(compare(alive1, alive2).mean > 0.05, "the title moves by itself: rain, the drifting harbour and the flickering lamps");

    State title = p.game();
    check(title.phase == "title", "the game opens on its title screen: " + title.json);
    check(has(title.json, "BEGIN THE ROUND") && has(title.json, "NIGHT 1 - THE QUAY"), "the title menu offers to begin and to choose the night: " + title.json);
    keepPicture(numen, p.session, "tidewick-title", graphics);

    Ran paused = p.ask({"pause"});
    check(paused.status == 0 && has(paused.out, "\"paused\":true"), "the canvas pauses for stepping: " + paused.out);
    check(p.click(1), "the mouse moves and clicks over the night selector");
    State chosen = p.game();
    check(chosen.menu == 1 && chosen.chosen == 1 && has(chosen.json, "NIGHT 2 - THE SLATE ROOFS"), "hovering selects and a click picks the next night: " + chosen.json);
    for (int i = 0; i < 4; ++i) p.click(1);
    check(p.game().chosen == 0, "five clicks go round all five nights");
    check(p.click(0), "the mouse clicks BEGIN THE ROUND");
    State begun = p.game();
    check(begun.phase == "playing" && begun.level == 0 && begun.lives == 3 && begun.score == 0, "a click begins night one with three lives: " + begun.json);
    check(has(begun.json, "THE QUAY"), "the first night is the quay");

    p.ask({"step", "0.6"});
    Hero settled = p.hero();
    check(settled.grounded && settled.ground == "cobble", "the lamplighter stands on the cobbles: " + p.ask({"hero"}).out);
    p.ask({"key", "down", "right"});
    p.ask({"step", "0.6"});
    Hero walking = p.hero();
    check(walking.x > settled.x + 1.5 && walking.motion == "run" && walking.vx > 3.5, "holding right walks the lamplighter to the right");
    std::string heard = p.world();
    check(has(heard, "step.cobble"), "footsteps on the cobbles are called: " + heard);
    std::string gait = p.ask({"hero"}).out;
    check(has(gait, "\"animation\":\"walk\"") || has(gait, "\"animation\":\"run\""), "the lamplighter walks or runs through a long cycle of poses: " + gait);
    check(has(heard, "\"lighting\":\"gpu\"") && number(heard, "normals").value_or(0) == 1, "sprites and tiles are lit per pixel from normal maps made when they are painted: " + heard);
    check(number(heard, "mask").value_or(0) >= 1, "a shadow mask of the tiles, the lamplighter and the foes is made for the lights");
    p.ask({"key", "down", "right", "space"});
    p.ask({"step", "0.15"});
    Hero rising = p.hero();
    check(rising.vy > 0 && !rising.grounded, "space jumps");
    std::string leap = p.ask({"hero"}).out;
    check(has(leap, "\"animation\":\"air\"") || has(leap, "\"animation\":\"takeoff\""), "the jump plays its own poses: " + leap);
    check(has(p.world(), "\"jump\""), "the jump is heard");
    p.ask({"key", "down", "right"});
    p.ask({"step", "1.0"});
    p.ask({"key", "release"});
    p.ask({"step", "0.8"});
    State scored = p.game();
    check(scored.lamps >= 1 && scored.vials >= 1 && scored.score >= 60, "walking past the first lamp lights it and oil vials are collected: " + scored.json);

    Ran flat = p.ask({"lighting", "cpu"});
    check(flat.status == 0 && has(p.world(), "\"lighting\":\"cpu\""), "lighting can fall back to lights worked out per corner on the CPU");
    check(p.ask({"lighting", "gpu"}).status == 0 && has(p.world(), "\"lighting\":\"gpu\""), "and back to per-pixel lighting");
    check(p.ask({"lighting", "sun"}).status == 1, "an unknown lighting is an error");
    p.ask({"hero", "shield", "16"});
    p.warp(18.5, 7.05);
    p.ask({"step", "0.3"});
    p.ask({"strike"});
    p.ask({"step", "0.05"});
    std::string struck = p.world();
    check(decimal(struck, "flash").value_or(0) > 0.1, "lightning flashes the scene: " + struck);
    check(number(struck, "thunderPending").value_or(0) >= 1, "thunder waits for its sound to travel from the strike");
    p.ask({"step", "14"});
    std::string rolled = p.world();
    check(has(rolled, "\"thunder."), "the thunder follows the lightning: " + rolled);

    p.warp(29.4, 5.05);
    p.ask({"hero", "shield", "4"});
    p.ask({"step", "0.2"});
    long before = p.game().lives;
    p.ask({"key", "down", "right"});
    std::string fate;
    for (int i = 0; i < 60; ++i) {
        p.ask({"step", "0.05"});
        State s = p.game();
        if (s.lives < before) {
            fate = s.json;
            break;
        }
    }
    p.ask({"key", "release"});
    check(!fate.empty() && has(fate, "\"event\":\"drowned\""), "walking off the quay into the harbour costs a life: " + fate);
    check(has(p.world(), "\"splash\""), "the fall into the water splashes");
    p.ask({"step", "2"});
    State back = p.game();
    Hero respawned = p.hero();
    check(back.phase == "playing" && back.lives == before - 1 && respawned.x < 26, "the lamplighter comes back at the last lit lamp: " + back.json);

    p.warp(72.6, 7.1);
    p.ask({"step", "0.3"});
    p.hold({"right"}, 0.6);
    State coated = p.game();
    check(coated.coat, "the oilskin coat is picked up on the quay: " + coated.json);
    p.warp(80, 13);
    p.ask({"key", "down", "space"});
    p.ask({"step", "0.6"});
    Hero gliding = p.hero();
    p.ask({"key", "release"});
    check(gliding.gliding && gliding.vy > -3.2 && !gliding.grounded, "holding jump in the air glides on the coat: vy " + std::to_string(gliding.vy));
    check(has(p.world(), "\"flap\""), "the coat flaps in the wind");

    long scoreBefore = p.game().score;
    p.ask({"step", "1.5"});
    p.warp(160.2, 5.05);
    p.ask({"step", "0.2"});
    p.ask({"key", "down", "right"});
    std::string cleared;
    for (int i = 0; i < 60; ++i) {
        p.ask({"step", "0.05"});
        State s = p.game();
        if (s.phase == "cleared") {
            cleared = s.json;
            break;
        }
    }
    p.ask({"key", "release"});
    check(!cleared.empty(), "reaching the district beacon clears the quay");
    check(p.game().score >= scoreBefore + 500, "lighting the beacon adds to the score");
    keepPicture(numen, p.session, "tidewick-beacon", graphics);
    p.ask({"step", "4"});
    State roofs = p.game();
    check(roofs.phase == "playing" && roofs.level == 1 && has(roofs.json, "THE SLATE ROOFS"), "clearing the quay opens the slate roofs: " + roofs.json);
    check(roofs.lives == back.lives, "lives carry over from night to night");

    p.ask({"step", "0.5"});
    p.hold({"right"}, 1.4);
    State hooked = p.game();
    check(hooked.grapnel, "the grapnel line is found on the first roof: " + hooked.json);
    p.warp(14.5, 9.05);
    p.ask({"step", "0.3"});
    p.ask({"key", "down", "x"});
    p.ask({"step", "0.3"});
    p.ask({"key", "release"});
    Hero swinging = p.hero();
    check(swinging.rope, "x throws the grapnel to the iron ring: " + p.ask({"hero"}).out);
    std::string rope = p.world();
    check(has(rope, "\"throw\"") && has(rope, "\"catch\""), "the line whirls out and the hook bites: " + rope);
    p.ask({"key", "down", "right"});
    p.ask({"step", "0.6"});
    p.ask({"key", "down", "right", "space"});
    p.ask({"step", "0.1"});
    p.ask({"key", "release"});
    check(!p.hero().rope, "jump lets go of the line");
    p.ask({"step", "2"});

    check(p.ask({"level", "2"}).status == 0, "the cannery can be opened");
    p.ask({"step", "0.5"});
    p.hold({"right"}, 1.3);
    State lantern = p.game();
    check(lantern.lantern, "the storm lantern waits in the cannery: " + lantern.json);
    p.warp(19.4, 5.05);
    p.ask({"step", "0.8"});
    std::string revealed = p.world();
    check(number(revealed, "revealed").value_or(0) >= 3, "the lantern's light shows hidden boards over the water: " + revealed);
    p.hold({"right"}, 1.2);
    Hero over = p.hero();
    check(over.ground == "metal" || over.ground == "wood" || over.x > 21, "the lamplighter walks out onto the shown boards");
    p.hold({"left"}, 0.4);
    std::string steps = p.world();
    check(has(steps, "step.metal") || has(steps, "land.metal"), "footsteps ring on the cannery's iron: " + steps);
    keepPicture(numen, p.session, "tidewick-cannery", graphics);

    check(p.ask({"level", "3"}).status == 0, "the cliff stair can be opened");
    p.hold({"right"}, 1.0);
    std::string rock = p.world();
    check(has(rock, "step.rock"), "footsteps crunch on the cliff rock: " + rock);
    check(p.ask({"level", "1"}).status == 0, "the roofs can be opened again");
    p.hold({"right"}, 0.8);
    check(has(p.world(), "step.slate"), "footsteps tap on the slates");

    check(p.ask({"level", "4"}).status == 0, "the lighthouse can be opened");
    std::string waiting = p.ask({"boss"}).out;
    check(has(waiting, "\"state\":\"waiting\"") && has(waiting, "\"health\":4"), "the Dredgemaw waits under the water: " + waiting);
    p.warp(13.5, 5.05);
    p.ask({"step", "0.2"});
    check(has(p.ask({"boss"}).out, "\"state\":\"rising\""), "walking out on the jetty wakes the Dredgemaw");
    check(has(p.world(), "\"roar\""), "it roars as it rises");
    bool stomped = false;
    for (int i = 0; i < 400 && !stomped; ++i) {
        p.ask({"step", "0.05"});
        std::string b = p.ask({"boss"}).out;
        if (has(b, "\"state\":\"windup\"")) {
            Hero h = p.hero();
            p.warp(h.x < 20 ? h.x + 5 : h.x - 5, 5.05);
        }
        if (has(b, "\"state\":\"stuck\"")) {
            auto claw = decimals(b, "claw");
            if (claw.size() == 2) {
                p.warp(claw[0], claw[1] + 0.25);
                p.ask({"step", "0.1"});
                stomped = has(p.ask({"boss"}).out, "\"health\":3");
            }
        }
    }
    check(stomped, "stomping the valve on the stuck claw wounds the Dredgemaw: " + p.ask({"boss"}).out);
    check(has(p.world(), "\"slam\""), "the claw slams onto the jetty");
    for (int hit = 0; hit < 3; ++hit) {
        p.ask({"step", "1.5"});
        p.ask({"boss", "hit"});
    }
    p.ask({"step", "1.5"});
    check(has(p.ask({"boss"}).out, "\"state\":\"sinking\""), "after four blows it sinks into the harbour");
    p.ask({"step", "5"});
    std::string sunk = p.ask({"boss"}).out;
    check(has(sunk, "\"defeated\":true"), "the Dredgemaw is defeated: " + sunk);
    keepPicture(numen, p.session, "tidewick-boss", graphics);

    p.warp(6, 5.05);
    p.ask({"key", "down", "left"});
    std::string ending;
    for (int i = 0; i < 80; ++i) {
        p.ask({"step", "0.05"});
        State s = p.game();
        if (s.phase == "ending") {
            ending = s.json;
            break;
        }
    }
    p.ask({"key", "release"});
    check(!ending.empty(), "entering the lighthouse lights its lamp and ends the night: " + p.game().json);
    p.ask({"step", "4"});
    State finale = p.game();
    check(has(finale.json, "TO THE TITLE") && finale.score > 5000, "the ending shows the night's work and offers the title: " + finale.json);
    keepPicture(numen, p.session, "tidewick-ending", graphics);
    check(p.click(0), "the mouse clicks TO THE TITLE");
    check(p.game().phase == "title", "the ending returns to the title");

    check(p.click(0), "a new round begins with the mouse");
    p.ask({"step", "0.5"});
    check(p.ask({"pausemenu"}).status == 0, "the pause menu opens");
    State menu = p.game();
    check(menu.phase == "paused" && has(menu.json, "RESUME") && has(menu.json, "TO THE TITLE"), "the pause menu offers resume, restart and title: " + menu.json);
    check(p.click(0), "the mouse clicks RESUME");
    check(p.game().phase == "playing", "resume returns to the night");

    p.ask({"level", "0"});
    p.hold({"right", "shift"}, 1.5);
    Image first = p.shot("first");
    keepPicture(numen, p.session, "tidewick", graphics);
    Image same = p.shot("same");
    p.ask({"level", "0"});
    p.hold({"right", "shift"}, 1.5);
    Image replay = p.shot("replay");
    const long scale = scaleOf(status.out);
    check(!first.empty() && first.width == 1280 * scale && first.height == 720 * scale, "a screenshot is the whole picture at full pixel density");
    check(compare(first, same).largest <= 1, "a paused game draws the same picture twice");
    check(compare(first, replay).largest <= 1, "the same keys over the same steps replay the same night");
    p.ask({"step", "0.5"});
    check(compare(first, p.shot("later")).mean > 1, "the picture changes as the game steps on");

    {
        Hero h = p.hero();
        std::vector<double> view = decimals(p.world(), "view");
        p.ask({"step", "0.01"});
        Image shown = p.shot("hero-shown");
        check(p.ask({"hero", "hidden", "1"}).status == 0, "the lamplighter can be hidden for a comparison");
        p.ask({"step", "0.01"});
        Image hidden = p.shot("hero-hidden");
        p.ask({"hero", "hidden", "0"});
        p.ask({"step", "0.01"});
        long changed = 0, count = 0;
        double lumShown = 0, lumHidden = 0, lumApart = 0;
        if (view.size() == 4 && !shown.empty() && shown.width == hidden.width && shown.height == hidden.height && view[2] > view[0] && view[3] > view[1]) {
            auto column = [&](double x) { return long((x - view[0]) / (view[2] - view[0]) * double(shown.width)); };
            auto row = [&](double y) { return long((view[3] - y) / (view[3] - view[1]) * double(shown.height)); };
            long x0 = std::max(0L, column(h.x - 0.22)), x1 = std::min(shown.width - 1, column(h.x + 0.22));
            long y0 = std::max(0L, row(h.y + 1.6)), y1 = std::min(shown.height - 1, row(h.y + 0.3));
            for (long y = y0; y <= y1; ++y)
                for (long x = x0; x <= x1; ++x) {
                    const std::uint8_t *a = shown.at(x, y), *b = hidden.at(x, y);
                    int most = 0;
                    for (int c = 0; c < 3; ++c) most = std::max(most, std::abs(int(a[c]) - int(b[c])));
                    double la = 0.2126 * a[0] + 0.7152 * a[1] + 0.0722 * a[2], lb = 0.2126 * b[0] + 0.7152 * b[1] + 0.0722 * b[2];
                    lumShown += la;
                    lumHidden += lb;
                    lumApart += std::fabs(la - lb);
                    changed += most > 20 ? 1 : 0;
                    ++count;
                }
        }
        double cover = count ? double(changed) / double(count) : 0;
        double apart = count ? lumApart / double(count) : 0;
        std::printf("tidewick %s lamplighter: %.0f%% of his pixels differ from what is behind him, luminance %.1f against %.1f, mean change %.1f\n", graphics.c_str(), cover * 100,
                    count ? lumShown / double(count) : 0, count ? lumHidden / double(count) : 0, apart);
        check(count > 100 && cover > 0.5, "the lamplighter is drawn solid, not see-through, over what is behind him: " + std::to_string(cover));
        check(apart > 12, "the lamplighter's brightness stands out from what is behind him: " + std::to_string(apart));
    }

    check(p.ask({"level", "9"}).status == 1, "a missing level is an error");
    check(p.ask({"warp", "1"}).status == 1, "a warp needs two numbers");
    check(p.ask({"power", "wings"}).status == 1, "an unknown power is an error");

    State tuned = p.game();
    check(tuned.music >= 0, "a composed piece plays for the night: " + tuned.json);
    Ran sounds = p.ask({"audio", "sounds"});
    for (const char *name : {"step.cobble", "step.wood", "step.metal", "rain", "wind", "sea", "thunder.near", "kindle", "roar"})
        check(has(sounds.out, std::string("\"") + name), std::string("the computed sound ") + name + " is stored: " + sounds.out);
    p.ask({"resume"});
    p.ask({"key", "down", "right"});
    std::this_thread::sleep_for(1200ms);
    Ran audio = p.ask({"audio", "status"});
    p.ask({"key", "release"});
    check(has(audio.out, "\"output\":0"), "the tests run silent: " + audio.out);
    for (const char *bus : {"ambience", "music", "effects"})
        check(held(audio.out, bus) > 0.0, std::string("the ") + bus + " bus carries sound: " + std::to_string(held(audio.out, bus)));

    Ran late = p.ask({"status"});
    check(shown(late.out), "the window is still shown after the whole run: " + late.out);
    auto code = p.stop();
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    return numen::testing::finish(("tidewick " + graphics).c_str());
}

}

int main(int argc, char **argv) {
    if (argc == 4) return play(argv[1], argv[2], argv[3]);
    std::fprintf(stderr, "usage: tidewick_tests PROGRAM NUMEN GRAPHICS\n");
    return 2;
}
