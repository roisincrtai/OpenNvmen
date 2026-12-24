#include "../check.hpp"
#include "../programs/driver.hpp"
#include "../programs/image.hpp"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <algorithm>
#include <map>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

struct Budget {
    const char *mode;
    double metal;
    double opengl;
};

constexpr Budget kBudgets[] = {{"raster", 20.0, 20.0}, {"hybrid", 20.0, 70.0}, {"path", 1000.0, 1500.0}};

struct Region {
    double x, y, w, h;
};

struct Look {
    const char *time;
    const char *place;
    Region sky;
    Region colour;
    const char *colourName;
    Region shade;
    double darkest;
    double brightest;
};

struct Show {
    std::string name;
    long triangles;
    std::vector<Look> looks;
};

Show showNamed(const std::string &name) {
    if (name == "palace") return {"palace", 100000, {{"20", "atrium", {0.56, 0.30, 0.04, 0.08}, {0.29, 0.38, 0.03, 0.08}, "the red fresco panels", {0.32, 0.70, 0.3, 0.1}, 40, 175}}};
    return {"pharaoh",
            200000,
            {{"20", "outside", {0.30, 0.08, 0.1, 0.06}, {0.42, 0.50, 0.03, 0.04}, "the painted portico capitals", {0.10, 0.88, 0.3, 0.1}, 40, 175},
             {"100", "hall", {0.0, 0.0, 0.0, 0.0}, {0.47, 0.55, 0.06, 0.08}, "the gilded throne", {0.30, 0.80, 0.4, 0.15}, 10, 105}}};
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

    long frames() const { return number(ask({"status"}).out, "frames").value_or(0); }

    void waitFrames(long count) const {
        long until = frames() + count;
        for (int i = 0; i < 2400 && frames() < until; ++i) std::this_thread::sleep_for(25ms);
    }

    long accumulated() const { return number(ask({"light"}).out, "accumulated").value_or(0); }

    void waitAccumulated(long samples) const {
        for (int i = 0; i < 4800 && accumulated() < samples; ++i) std::this_thread::sleep_for(25ms);
    }

    Image shot(const std::string &name, const std::string &keep = "") const {
        std::string path = (std::filesystem::temp_directory_path() / (session + "-" + name + ".png")).string();
        Ran answer = ask({"screenshot", path});
        Image image = answer.status == 0 ? loadPNG(path) : Image{};
        if (!keep.empty() && answer.status == 0) std::filesystem::copy_file(path, keep, std::filesystem::copy_options::overwrite_existing);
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

std::string text(const Patch &p) {
    char line[96];
    std::snprintf(line, sizeof line, "(%.0f, %.0f, %.0f)", p.red, p.green, p.blue);
    return line;
}

double brightness(const Image &image, double x, double y, double w, double h) { return average(image, x, y, w, h).brightness(); }

double nearWhite(const Image &image) {
    long n = 0;
    for (long y = 0; y < image.height; ++y)
        for (long x = 0; x < image.width; ++x) {
            const std::uint8_t *c = image.at(x, y);
            if (c[0] >= 245 && c[1] >= 245 && c[2] >= 245) ++n;
        }
    return image.empty() ? 1.0 : double(n) / double(image.width * image.height);
}

int play(const Show &show, const std::string &program, const std::string &numen, const std::string &graphics) {
    const std::string &name = show.name;
    Program p{numen, name + "-" + graphics + "-" + std::to_string(::getpid())};
    const char *keep = std::getenv("NUMEN_SCREENSHOTS");
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "the " + name + " starts and answers ping through its socket");
    if (!up) return numen::testing::finish((name + " " + graphics).c_str());

    p.waitFrames(20);
    Ran status = p.ask({"status"});
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"light\"") != std::string::npos, "the program shows a light-traced stage");
    check(status.out.find("\"visible\":true") != std::string::npos, "the window is shown");
    check(shown(status.out), "the window is on screen at the normal level: " + status.out);
    check(numbers(status.out, "size") == std::vector<long>{1280, 720}, "the window is 1280x720 points");
    check(numbers(status.out, "pixels") == std::vector<long>{1280, 720}, "the light draws one pixel per point");
    Ran light = p.ask({"light"});
    check(light.out.find("\"mode\":\"hybrid\"") != std::string::npos, "the " + name + " starts in hybrid mode: " + light.out);
    check(number(light.out, "triangles").value_or(0) > show.triangles, "the " + name + " has all its carved and painted parts: " + light.out);
    check(light.out.find("\"paused\":false") != std::string::npos, "the " + name + " plays from the start");

    double before = decimal(p.ask({"light"}).out, "time").value_or(-1);
    Image moving1 = p.shot("moving1");
    std::this_thread::sleep_for(1500ms);
    double after = decimal(p.ask({"light"}).out, "time").value_or(-1);
    Image moving2 = p.shot("moving2");
    check(after > before + 0.5, "time runs while the " + name + " plays: " + std::to_string(before) + " then " + std::to_string(after));
    check(compare(moving1, moving2).mean > 0.3, "the picture changes by itself as the camera walks and the light moves");

    Ran paused = p.ask({"pause"});
    check(paused.status == 0 && paused.out.find("\"paused\":true") != std::string::npos, "pause is answered: " + paused.out);

    for (const Look &look : show.looks) {
        Ran set = p.ask({"time", look.time});
        check(set.status == 0 && std::fabs(decimal(set.out, "time").value_or(-1) - std::atof(look.time)) < 1e-3, "time can be set: " + set.out);
        std::map<std::string, Image> shots;
        for (const Budget &budget : kBudgets) {
            std::string mode = budget.mode;
            double allowed = graphics == "metal" ? budget.metal : budget.opengl;
            Ran chosen = p.ask({"light", "mode", mode});
            check(chosen.status == 0 && chosen.out.find("\"mode\":\"" + mode + "\"") != std::string::npos, "the mode can be chosen: " + chosen.out);
            p.waitFrames(40);
            Ran timing = p.ask({"status"});
            double gpu = decimal(timing.out, "gpu_ms").value_or(-1), interval = decimal(timing.out, "frame_ms").value_or(1e9);
            std::printf("%s %s %s %s at 1280x720: frame interval %.2f ms, gpu %.2f ms, light %s\n", name.c_str(), look.place, mode.c_str(), graphics.c_str(),
                        interval, gpu, p.ask({"light"}).out.c_str());
            check(interval > 0 && interval < allowed, mode + " keeps a frame every " + std::to_string(allowed) + " ms or better: " + std::to_string(interval));
            if (mode == "path") p.waitAccumulated(256);
            std::string keepAs = keep ? std::string(keep) + "/" + name + "-" + look.place + "-" + mode + "-" + graphics + ".png" : "";
            Image image = p.shot(mode, keepAs);
            if (mode == "raster" && &look == &show.looks.front()) keepPicture(p.numen, p.session, name, graphics);
            check(image.width == 1280 && image.height == 720, "a " + mode + " screenshot is the whole 1280x720 picture");
            double white = nearWhite(image), mean = brightness(image);
            check(white < 0.03, mode + " is not blown out at the " + std::string(look.place) + ": near-white share " + std::to_string(white));
            check(mean > look.darkest && mean < look.brightest, mode + " keeps the " + std::string(look.place) + " between " + std::to_string(look.darkest) + " and " +
                                                                    std::to_string(look.brightest) + " in mean brightness: " + std::to_string(mean));
            if (look.sky.w > 0) {
                Patch sky = average(image, look.sky.x, look.sky.y, look.sky.w, look.sky.h);
                check(sky.blue > sky.red && sky.brightness() > 120, mode + " shows the sky over the " + look.place + ": " + text(sky));
            }
            Patch colour = average(image, look.colour.x, look.colour.y, look.colour.w, look.colour.h);
            double strongest = std::max({colour.red, colour.green, colour.blue}), weakest = std::min({colour.red, colour.green, colour.blue});
            check(strongest > weakest + 15 && colour.brightness() > 40, mode + " shows " + look.colourName + ": " + text(colour));
            shots[mode] = image;
        }
        Image again = p.shot("again");
        check(compare(shots["path"], again).mean < 1.0, "a converged path picture holds still while paused");
        Difference shadows = compare(shots["raster"], shots["hybrid"]);
        check(shadows.mean > 4.0, "hybrid adds shadows and reflections that raster does not draw at the " + std::string(look.place) + ": mean difference " +
                                      std::to_string(shadows.mean));
        const Region &r = look.shade;
        double rasterShade = brightness(shots["raster"], r.x, r.y, r.w, r.h), hybridShade = brightness(shots["hybrid"], r.x, r.y, r.w, r.h);
        check(hybridShade < rasterShade + 3, "traced shadows and occlusion keep the shaded ground at least as dark as raster: " + std::to_string(hybridShade) +
                                                 " against " + std::to_string(rasterShade));
        Difference indirect = compare(shots["hybrid"], shots["path"]);
        check(indirect.mean > 1.5, "path tracing adds bounced light that hybrid only approximates: mean difference " + std::to_string(indirect.mean));
    }

    p.ask({"light", "mode", "path"});
    p.ask({"light", "denoise", "off"});
    p.ask({"light", "samples", "2"});
    p.ask({"time", show.looks.front().time});
    p.waitFrames(2);
    std::vector<long> counts{4, 16, 64, 256};
    std::vector<Image> steps;
    for (long n : counts) {
        p.waitAccumulated(n);
        steps.push_back(p.shot("converge" + std::to_string(n)));
    }
    std::vector<double> changes;
    for (std::size_t i = 0; i + 1 < steps.size(); ++i) changes.push_back(compare(steps[i], steps[i + 1]).mean);
    std::printf("%s path %s noise between 4, 16, 64 and 256 samples: %.3f %.3f %.3f\n", name.c_str(), graphics.c_str(), changes[0], changes[1], changes[2]);
    check(changes[0] > changes[1] && changes[1] > changes[2], "path noise falls as samples build up");
    check(changes[2] < changes[0] * 0.5, "the picture settles: four times the samples halve the change at least twice over");
    p.ask({"light", "denoise", "on"});
    p.ask({"light", "samples", "1"});

    check(p.ask({"light", "mode", "photon"}).status == 1, "an unknown mode is an error");
    check(p.ask({"light", "samples", "0"}).status == 1, "zero samples is an error");
    check(p.ask({"time", "-1"}).status == 1, "a negative time is an error");
    Ran late = p.ask({"status"});
    check(shown(late.out), "the window is still on screen after screenshots and mode changes: " + late.out);
    Ran resumed = p.ask({"resume"});
    check(resumed.out.find("\"paused\":false") != std::string::npos, "resume is answered: " + resumed.out);

    auto code = p.stop();
    check(code.has_value() && *code == 0, "the " + name + " ends by itself after quit");
    check(p.ask({"ping"}).status == 2, "the session is gone after the program ends");
    return numen::testing::finish((name + " " + graphics).c_str());
}

}

int main(int argc, char **argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: numen_light_show_tests palace|pharaoh PROGRAM NUMEN metal|opengl\n");
        return 2;
    }
    return play(showNamed(argv[1]), argv[2], argv[3], argv[4]);
}
