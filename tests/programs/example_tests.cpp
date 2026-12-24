#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

#include <algorithm>
#include <cstring>
#include <map>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

struct Region {
    double x = 0, y = 0, w = 0, h = 0;
};

struct Look {
    std::vector<std::string> camera;
    std::string time;
    std::string later;
    Region sky;
    std::optional<Region> ground;
    std::optional<Region> water;
};

const std::map<std::string, Look> looks = {
    {"ocean", {{"0", "6", "0", "10", "1", "-100", "43"}, "12", "19", {0.45, 0.04, 0.1, 0.04}, std::nullopt, Region{0.4, 0.82, 0.2, 0.1}}},
    {"mountains", {{"9000", "3500", "-9000", "0", "600", "0", "55"}, "20", "60", {0.45, 0.03, 0.1, 0.04}, Region{0.45, 0.86, 0.1, 0.08}, std::nullopt}},
    {"lake", {{"-600", "30", "800", "300", "40", "-1000", "52"}, "15", "40", {0.45, 0.03, 0.1, 0.04}, Region{0.02, 0.5, 0.06, 0.06}, Region{0.45, 0.88, 0.1, 0.08}}},
};

constexpr double kFrameBudget = 16.7;
constexpr double kMatchMean = 1.5;
constexpr double kMatchOutliers = 0.01;

std::string text(const Patch &p) {
    char line[96];
    std::snprintf(line, sizeof line, "(%.0f, %.0f, %.0f)", p.red, p.green, p.blue);
    return line;
}

std::string shotPath(const std::string &session, const std::string &name) {
    return (std::filesystem::temp_directory_path() / (session + "-" + name + ".png")).string();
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

    Image shot(const std::string &name) const {
        std::string path = shotPath(session, name);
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

struct Afloat {
    double x = 0, y = 0, z = 0, surface = 0;
    double up[3] = {0, 0, 0}, waveUp[3] = {0, 0, 0};
};

std::vector<double> triple(const std::string &json, std::size_t from, const std::string &key) {
    std::vector<double> out;
    auto at = json.find("\"" + key + "\":[", from);
    if (at == std::string::npos) return out;
    const char *p = json.c_str() + at + key.size() + 4;
    for (int i = 0; i < 3; ++i) {
        char *end = nullptr;
        out.push_back(std::strtod(p, &end));
        if (end == p) break;
        p = *end == ',' ? end + 1 : end;
    }
    return out;
}

std::vector<Afloat> fleet(const std::string &json) {
    std::vector<Afloat> out;
    std::size_t at = 0;
    while ((at = json.find("{\"design\":", at)) != std::string::npos) {
        Afloat ship;
        auto position = triple(json, at, "position"), up = triple(json, at, "up"), wave = triple(json, at, "wave_up");
        if (position.size() < 3 || up.size() < 3 || wave.size() < 3) break;
        ship.x = position[0];
        ship.y = position[1];
        ship.z = position[2];
        ship.surface = decimal(json.substr(at), "surface").value_or(1e9);
        for (int i = 0; i < 3; ++i) {
            ship.up[i] = up[static_cast<std::size_t>(i)];
            ship.waveUp[i] = wave[static_cast<std::size_t>(i)];
        }
        out.push_back(ship);
        at += 10;
    }
    return out;
}

void checkFleet(const Program &p, const Image &shown, const std::string &later, const std::string &now) {
    std::vector<Afloat> ships = fleet(p.ask({"ships"}).out);
    check(ships.size() == 4, "the ocean has its fleet of four ships");
    bool floating = true, following = true;
    for (const Afloat &ship : ships) {
        floating = floating && std::fabs(ship.y - ship.surface) < 1.0;
        double along = ship.up[0] * ship.waveUp[0] + ship.up[1] * ship.waveUp[1] + ship.up[2] * ship.waveUp[2];
        following = following && along > std::cos(6.0 * 3.14159265 / 180);
    }
    check(floating, "every ship rides the wave surface, neither sunk nor lifted by more than a metre");
    check(following, "every ship leans with the waves beneath it, within 6 degrees");
    p.ask({"time", later});
    std::vector<Afloat> afterwards = fleet(p.ask({"ships"}).out);
    bool moved = afterwards.size() == ships.size(), turned = false;
    for (std::size_t i = 0; moved && i < ships.size(); ++i) {
        moved = std::hypot(afterwards[i].x - ships[i].x, afterwards[i].z - ships[i].z) > 1.0;
        turned = turned || std::fabs(afterwards[i].up[0] - ships[i].up[0]) + std::fabs(afterwards[i].up[2] - ships[i].up[2]) > 0.005;
    }
    check(moved, "the ships sail on between two times");
    check(turned, "the ships pitch and roll as the waves pass");
    p.ask({"time", now});
    p.ask({"ships", "hide"});
    Image hidden = p.shot("hidden");
    p.ask({"ships", "show"});
    Difference d = compare(shown, hidden);
    check(d.outliers > 0.002, "the ships appear in the picture: " + std::to_string(d.outliers * 100) + "% of pixels change without them");
    check(compare(shown, p.shot("shown")).largest <= 1, "showing the ships again draws the same picture");
}

std::vector<std::string> with(std::string command, std::vector<std::string> arguments) {
    arguments.insert(arguments.begin(), command);
    return arguments;
}

int play(const std::string &program, const std::string &numen, const std::string &graphics, const std::string &example) {
    auto found = looks.find(example);
    if (found == looks.end()) {
        std::fprintf(stderr, "no expectations for %s\n", example.c_str());
        return 2;
    }
    const Look &look = found->second;
    Program p{numen, "scene-" + example + "-" + graphics + "-" + std::to_string(::getpid())};
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "the program starts and answers ping through its socket");
    if (!up) return numen::testing::finish((example + " " + graphics).c_str());

    Ran status = p.waitFrames(30);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"scene\"") != std::string::npos, "the program shows a scene");
    check(decimal(status.out, "fps").has_value() && decimal(status.out, "gpu_ms").has_value() && status.out.find("\"overlay\":true") != std::string::npos,
          "status reports fps, GPU time and the overlay, which is on by default: " + status.out);
    check(status.out.find("\"visible\":true") != std::string::npos, "the window is shown");
    check(shown(status.out), "the window is shown at the normal level: " + status.out);
    check(numbers(status.out, "size") == std::vector<long>{1280, 720}, "the window is 1280x720 points");
    const long scale = scaleOf(status.out);
    check(numbers(status.out, "pixels") == std::vector<long>{1280 * scale, 720 * scale}, "a scene draws at the display's full pixel density by default: " + status.out);
    check(number(status.out, "triangles").value_or(0) > 1000, "the scene has meshes: " + status.out);
    check(status.out.find("\"paused\":false") != std::string::npos, "the scene plays from the start");

    double before = decimal(p.ask({"time"}).out, "time").value_or(-1);
    std::this_thread::sleep_for(600ms);
    double after = decimal(p.ask({"time"}).out, "time").value_or(-1);
    check(after > before + 0.3, "scene time runs while it plays: " + std::to_string(before) + " then " + std::to_string(after));

    p.waitFrames(number(status.out, "frames").value_or(0) + 90);
    std::vector<double> gpus, frames, rates;
    double refresh = 0;
    for (int i = 0; i < 5; ++i) {
        std::this_thread::sleep_for(500ms);
        Ran sample = p.ask({"status"});
        gpus.push_back(decimal(sample.out, "gpu_ms").value_or(1e9));
        frames.push_back(decimal(sample.out, "frame_ms").value_or(1e9));
        rates.push_back(decimal(sample.out, "fps").value_or(0));
        refresh = decimal(sample.out, "refresh_hz").value_or(0);
    }
    std::sort(gpus.begin(), gpus.end());
    std::sort(frames.begin(), frames.end());
    std::sort(rates.begin(), rates.end());
    double gpu = gpus[2], frame = frames[2], rate = rates[2];
    check(refresh >= 30, "status reports the display's refresh rate: " + std::to_string(refresh));
    check(rate >= refresh * 0.9 && rate <= refresh * 1.1, "the program draws at the display's refresh rate, within 10%: " +
          std::to_string(rate) + " fps at " + std::to_string(refresh) + " Hz");
    std::printf("%s %s playing at 1280x720: %.1f fps at %.0f Hz, gpu %.2f ms, frame interval %.2f ms\n", example.c_str(), graphics.c_str(), rate, refresh, gpu, frame);
    check(gpu > 0 && gpu < kFrameBudget, "the GPU draws a frame within the 60 Hz budget of 16.7 ms (median of five 60-frame averages): " + std::to_string(gpu));
    check(frame > 0 && frame < 25, "frames follow each other at close to 60 Hz: " + std::to_string(frame));
    std::this_thread::sleep_for(2500ms);
    Ran pacing = p.ask({"status"});
    double gap = decimal(pacing.out, "gap_max_ms").value_or(1e9), blocked = decimal(pacing.out, "draw_max_ms").value_or(1e9);
    std::printf("%s %s over the last 5 s: longest gap between frames %.2f ms, longest draw on the main thread %.2f ms, %ld frames skipped\n",
                example.c_str(), graphics.c_str(), gap, blocked, number(pacing.out, "skipped").value_or(-1));
    std::printf("%s %s longest parts of a draw over the last 5 s: scene clock %.2f ms, scene update %.2f ms, graphics %.2f ms\n", example.c_str(),
                graphics.c_str(), decimal(pacing.out, "advance_max_ms").value_or(-1), decimal(pacing.out, "prepare_max_ms").value_or(-1),
                decimal(pacing.out, "render_max_ms").value_or(-1));
    if (gap == 0 && pacing.out.find("\"drawing\":false") != std::string::npos) {
        std::printf("%s %s: another window covered this one, so frame pacing was not measured\n", example.c_str(), graphics.c_str());
    } else {
        check(gap > 0 && gap <= 3000.0 / std::max(refresh, 30.0), "over 5 s no gap between presented frames is longer than 3 refresh periods: " + std::to_string(gap));
        check(blocked >= 0 && blocked < 50, "over 5 s drawing never blocks the main thread for 50 ms: " + std::to_string(blocked));
    }

    Image moving1 = p.shot("moving1");
    std::this_thread::sleep_for(400ms);
    Image moving2 = p.shot("moving2");
    check(compare(moving1, moving2).mean > 0.2, "the picture changes by itself while the scene plays");
    if (look.ground) {
        double moving = detail(moving1, 0.1, 0.8, 0.8, 0.18);
        check(moving > 2.5, "the near terrain keeps its texture while the camera moves along its path: mean neighbour difference " + std::to_string(moving));
    }

    Ran paused = p.ask({"pause"});
    check(paused.status == 0 && paused.out.find("\"paused\":true") != std::string::npos, "pause is answered: " + paused.out);
    double held = decimal(paused.out, "time").value_or(-1);
    std::this_thread::sleep_for(300ms);
    check(decimal(p.ask({"time"}).out, "time").value_or(-2) == held, "time stands still while paused");

    Ran set = p.ask({"time", look.time});
    check(set.status == 0 && std::fabs(decimal(set.out, "time").value_or(-1) - std::stod(look.time)) < 1e-3, "time can be set: " + set.out);
    Image first = p.shot("first");
    keepPicture(numen, p.session, example, graphics);
    check(p.ask({"overlay", "off"}).out.find("\"overlay\":false") != std::string::npos, "the frame rate overlay can be hidden");
    Image again = p.shot("again");
    check(p.ask({"overlay", "on"}).out.find("\"overlay\":true") != std::string::npos, "the frame rate overlay can be shown again");
    check(!first.empty() && first.width == 1280 * scale && first.height == 720 * scale, "a screenshot is the whole picture at full pixel density");
    const double lit = brightness(first), grain = detail(first, 0.1, 0.8, 0.8, 0.18);
    std::printf("%s %s picture at time %s: mean brightness %.1f, near detail %.2f\n", example.c_str(), graphics.c_str(), look.time.c_str(), lit, grain);
    check(lit > 60 && lit < 190, "the picture is neither too dark nor washed out: mean brightness " + std::to_string(lit) + " of 255");
    check(grain > 2.5, "the near part of the picture shows texture, not a smear: mean neighbour difference " + std::to_string(grain));
    check(compare(first, again).largest <= 1, "the same instant draws the same picture, and the frame rate overlay is not in it");
    p.ask({"time", look.later});
    Image later = p.shot("later");
    Difference change = compare(first, later);
    check(change.mean > 1.0, "the picture changes between two times: mean difference " + std::to_string(change.mean));
    p.ask({"time", look.time});
    check(compare(first, p.shot("back")).largest <= 1, "going back to a time draws its picture again");
    if (example == "ocean") checkFleet(p, first, look.later, look.time);

    Ran camera = p.ask(with("camera", look.camera));
    check(camera.status == 0 && camera.out.find("\"path\":false") != std::string::npos, "the camera can be placed: " + camera.out);
    Image placed = p.shot("placed");
    check(compare(first, placed).mean > 1.0, "placing the camera changes the view");
    Patch sky = average(placed, look.sky.x, look.sky.y, look.sky.w, look.sky.h);
    check(sky.blue >= sky.red && sky.blue >= sky.green - 8 && sky.brightness() > 80 && sky.brightness() < 250,
          "the top of the picture is sky-coloured: " + text(sky));
    if (look.ground) {
        Patch ground = average(placed, look.ground->x, look.ground->y, look.ground->w, look.ground->h);
        double apart = std::fabs(ground.red - sky.red) + std::fabs(ground.green - sky.green) + std::fabs(ground.blue - sky.blue);
        check(apart > 60 && ground.blue < sky.blue, "the terrain is not sky: " + text(ground) + " against " + text(sky));
    }
    if (look.water) {
        Patch water = average(placed, look.water->x, look.water->y, look.water->w, look.water->h);
        check(water.blue >= water.red && water.green >= water.red && water.brightness() > 15 && water.brightness() < 220,
              "the water shows the blue-green range of reflected sky and deep water: " + text(water));
    }

    Ran sun = p.ask({"sun", "90", "35"});
    check(sun.status == 0 && sun.out.find("\"elevation\":35.000") != std::string::npos, "the sun can be moved: " + sun.out);
    check(compare(placed, p.shot("sun")).mean > 0.5, "moving the sun changes the light");

    check(p.ask({"camera", "path"}).out.find("\"path\":true") != std::string::npos, "the camera can follow its path again");
    check(p.ask({"time", "-1"}).status == 1, "a negative time is an error");
    check(p.ask({"camera", "1", "2"}).status == 1, "a camera without a target is an error");
    check(p.ask({"sun", "0", "95"}).status == 1, "a sun above the zenith is an error");
    p.ask({"resize", "1000", "600"});
    p.ask({"resize", "1280", "720"});
    Ran late = p.ask({"status"});
    check(shown(late.out), "the window is still shown after screenshots, resizes and scene commands: " + late.out);
    Ran resumed = p.ask({"resume"});
    check(resumed.out.find("\"paused\":false") != std::string::npos, "resume is answered: " + resumed.out);
    double start = decimal(resumed.out, "time").value_or(-1);
    std::this_thread::sleep_for(400ms);
    check(decimal(p.ask({"time"}).out, "time").value_or(-1) > start + 0.15, "time runs again after resume");

    auto code = p.stop();
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    check(p.ask({"ping"}).status == 2, "the session is gone after the program ends");
    return numen::testing::finish((example + " " + graphics).c_str());
}

Image capture(const std::string &program, const std::string &numen, const std::string &graphics, const Look &look, const std::string &example) {
    Program p{numen, "match-" + example + "-" + graphics + "-" + std::to_string(::getpid())};
    Image image;
    bool up = p.start(program, graphics);
    check(up, graphics + " starts");
    if (!up) return image;
    p.waitFrames(10);
    p.ask({"pause"});
    p.ask({"time", look.time});
    p.ask(with("camera", look.camera));
    image = p.shot("match");
    auto code = p.stop();
    check(code.has_value() && *code == 0, graphics + " ends after quit");
    return image;
}

int match(const std::string &program, const std::string &numen, const std::string &example) {
    auto found = looks.find(example);
    if (found == looks.end()) return 2;
    Image metal = capture(program, numen, "metal", found->second, example);
    Image opengl = capture(program, numen, "opengl", found->second, example);
    check(!metal.empty() && !opengl.empty(), "both back ends give a screenshot");
    Difference d = compare(metal, opengl);
    std::printf("%s metal against opengl: mean absolute difference r %.3f g %.3f b %.3f, %.4f%% of pixels differ by more than 16, largest %d\n",
                example.c_str(), d.channel[0], d.channel[1], d.channel[2], d.outliers * 100, d.largest);
    check(d.channel[0] <= kMatchMean && d.channel[1] <= kMatchMean && d.channel[2] <= kMatchMean,
          "Metal and OpenGL agree within 1.5 levels per channel on average");
    check(d.outliers <= kMatchOutliers, "fewer than 1% of pixels differ by more than 16 levels between Metal and OpenGL");
    return numen::testing::finish((example + " match").c_str());
}

}

int main(int argc, char **argv) {
    if (argc == 5 && std::strcmp(argv[1], "--match") == 0) return match(argv[2], argv[3], argv[4]);
    if (argc == 5) return play(argv[1], argv[2], argv[3], argv[4]);
    std::fprintf(stderr, "usage: example_tests PROGRAM NUMEN GRAPHICS EXAMPLE | scene_tests --match PROGRAM NUMEN EXAMPLE\n");
    return 2;
}
