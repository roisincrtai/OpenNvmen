#include "../check.hpp"
#include "../programs/driver.hpp"
#include "../programs/image.hpp"

#include <algorithm>
#include <cstring>
#include <functional>
#include <map>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

struct Box {
    double x = 0, y = 0, w = 1, h = 1;
};

struct Feature {
    std::string what;
    std::function<bool(const Image &, std::string &)> holds;
};

struct Nature {
    std::vector<std::string> camera;
    std::string time;
    std::string later;
    std::vector<Feature> features;
    std::string flashTime;
    std::string darkTime;
    Box flashBox;
};

double share(const Image &image, const Box &box, const std::function<bool(int, int, int)> &test) {
    long x0 = long(box.x * double(image.width)), y0 = long(box.y * double(image.height));
    long x1 = std::min(image.width, long((box.x + box.w) * double(image.width)));
    long y1 = std::min(image.height, long((box.y + box.h) * double(image.height)));
    long hits = 0, total = 0;
    for (long y = y0; y < y1; ++y)
        for (long x = x0; x < x1; ++x) {
            const std::uint8_t *c = image.at(x, y);
            hits += test(c[0], c[1], c[2]) ? 1 : 0;
            ++total;
        }
    return total > 0 ? double(hits) / double(total) : 0;
}

std::string text(const Patch &p) {
    char line[96];
    std::snprintf(line, sizeof line, "(%.0f, %.0f, %.0f)", p.red, p.green, p.blue);
    return line;
}

Feature fraction(std::string what, Box box, double least, std::function<bool(int, int, int)> test) {
    return {what, [=](const Image &image, std::string &seen) {
                double s = share(image, box, test);
                seen = std::to_string(s * 100) + "% of the region";
                return s >= least;
            }};
}

Feature patch(std::string what, Box box, std::function<bool(const Patch &)> test) {
    return {what, [=](const Image &image, std::string &seen) {
                Patch p = average(image, box.x, box.y, box.w, box.h);
                seen = text(p);
                return test(p);
            }};
}

const std::map<std::string, Nature> examples = {
    {"volcano",
     {{"-9200", "650", "8800", "0", "1700", "0", "42"},
      "30",
      "37",
      {
          fraction("lava glows red and orange on the mountain", {0.25, 0.3, 0.5, 0.5}, 0.004,
                   [](int r, int g, int b) { return r > 150 && r > g * 1.5 && g > b; }),
          fraction("fountains throw bright yellow lava above the crater", {0.3, 0.1, 0.4, 0.4}, 0.0005,
                   [](int r, int g, int b) { return r > 220 && g > 140 && b < g; }),
          patch("the ash plume above the summit is dark grey against the dusk sky", {0.45, 0.08, 0.1, 0.12},
                [](const Patch &p) { return p.brightness() < 120 && std::fabs(p.red - p.blue) < 60; }),
          patch("the sky is a dusk sky, warm toward the sun", {0.0, 0.32, 0.12, 0.08},
                [](const Patch &p) { return p.red > p.blue && p.brightness() > 40 && p.brightness() < 250; }),
          patch("the sea at the base is dark water", {0.4, 0.9, 0.2, 0.08},
                [](const Patch &p) { return p.brightness() > 4 && p.brightness() < 140; }),
          fraction("steam rises where lava meets the sea", {0.0, 0.45, 1.0, 0.35}, 0.002,
                   [](int r, int g, int b) { return r > 90 && g > 80 && b > 70 && std::abs(r - b) < 70; }),
      },
      "",
      "",
      {0.35, 0.0, 0.3, 0.3}}},
};

constexpr double kFrameBudget = 16.7;
constexpr double kMatchMean = 1.5;
constexpr double kMatchOutliers = 0.01;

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

std::vector<std::string> with(std::string command, std::vector<std::string> arguments) {
    arguments.insert(arguments.begin(), command);
    return arguments;
}

int play(const std::string &program, const std::string &numen, const std::string &graphics, const std::string &name) {
    auto found = examples.find(name);
    if (found == examples.end()) {
        std::fprintf(stderr, "no expectations for %s\n", name.c_str());
        return 2;
    }
    const Nature &look = found->second;
    Program p{numen, "nature-" + name + "-" + graphics + "-" + std::to_string(::getpid())};
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "the program starts and answers ping through its socket");
    if (!up) return numen::testing::finish((name + " " + graphics).c_str());

    Ran status = p.waitFrames(30);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"scene\"") != std::string::npos, "the program shows a scene");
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
        refresh = decimal(sample.out, "refresh_hz").value_or(60);
    }
    std::sort(gpus.begin(), gpus.end());
    std::sort(frames.begin(), frames.end());
    std::sort(rates.begin(), rates.end());
    double gpu = gpus[2], frame = frames[2], rate = rates[2];
    std::printf("%s %s playing at 1280x720: %.1f fps at %.0f Hz, gpu %.2f ms, frame interval %.2f ms\n", name.c_str(), graphics.c_str(), rate,
                refresh, gpu, frame);
    check(gpu > 0 && gpu < kFrameBudget, "the GPU draws a frame within 16.7 ms: " + std::to_string(gpu));
    check(rate >= refresh * 0.9 || refresh == 0, "the program holds the display rate: " + std::to_string(rate) + " fps at " + std::to_string(refresh) + " Hz");

    Image moving1 = p.shot("moving1");
    std::this_thread::sleep_for(400ms);
    Image moving2 = p.shot("moving2");
    check(compare(moving1, moving2).mean > 0.2, "the picture changes by itself while the scene plays");

    Ran paused = p.ask({"pause"});
    check(paused.status == 0 && paused.out.find("\"paused\":true") != std::string::npos, "pause is answered: " + paused.out);
    double held = decimal(paused.out, "time").value_or(-1);
    std::this_thread::sleep_for(300ms);
    check(decimal(p.ask({"time"}).out, "time").value_or(-2) == held, "time stands still while paused");

    p.ask({"time", look.time});
    Ran placed = p.ask(with("camera", look.camera));
    check(placed.status == 0 && placed.out.find("\"path\":false") != std::string::npos, "the camera can be placed: " + placed.out);
    Image first = p.shot("first");
    keepPicture(numen, p.session, name, graphics);
    Image again = p.shot("again");
    check(!first.empty() && first.width == 1280 * scale && first.height == 720 * scale, "a screenshot is the whole picture at full pixel density");
    check(compare(first, again).largest <= 1, "the same instant draws the same picture");
    const double lit = brightness(first), grain = detail(first, 0.35, 0.5, 0.3, 0.1);
    std::printf("%s %s picture at time %s: mean brightness %.1f, detail on the mountain %.2f\n", name.c_str(), graphics.c_str(), look.time.c_str(), lit, grain);
    check(lit > 60 && lit < 190, "the picture is neither too dark nor washed out: mean brightness " + std::to_string(lit) + " of 255");
    check(grain > 3.5, "the mountain shows rock, ash and lava fields, not a smooth surface: mean neighbour difference " + std::to_string(grain));
    for (const Feature &feature : look.features) {
        std::string seen;
        bool holds = feature.holds(first, seen);
        check(holds, feature.what + ": " + seen);
    }
    p.ask({"time", look.later});
    Image later = p.shot("later");
    check(compare(first, later).mean > 1.0, "the scene moves between two times: " + std::to_string(compare(first, later).mean));
    p.ask({"time", look.time});
    check(compare(first, p.shot("back")).largest <= 1, "going back to a time draws its picture again");
    if (!look.flashTime.empty()) {
        p.ask({"time", look.darkTime});
        Patch dark = average(p.shot("dark"), look.flashBox.x, look.flashBox.y, look.flashBox.w, look.flashBox.h);
        p.ask({"time", look.flashTime});
        Patch lit = average(p.shot("flash"), look.flashBox.x, look.flashBox.y, look.flashBox.w, look.flashBox.h);
        check(lit.brightness() > dark.brightness() + 12, "lightning lights the cloud: " + text(lit) + " against " + text(dark));
    }

    check(p.ask({"camera", "path"}).out.find("\"path\":true") != std::string::npos, "the camera follows its path again");
    Ran late = p.ask({"status"});
    check(shown(late.out), "the window is still shown after screenshots and scene commands: " + late.out);
    p.ask({"resume"});
    auto code = p.stop();
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    check(p.ask({"ping"}).status == 2, "the session is gone after the program ends");
    return numen::testing::finish((name + " " + graphics).c_str());
}

Image capture(const std::string &program, const std::string &numen, const std::string &graphics, const Nature &look, const std::string &name) {
    Program p{numen, "nature-match-" + name + "-" + graphics + "-" + std::to_string(::getpid())};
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

int match(const std::string &program, const std::string &numen, const std::string &name) {
    auto found = examples.find(name);
    if (found == examples.end()) return 2;
    Image metal = capture(program, numen, "metal", found->second, name);
    Image opengl = capture(program, numen, "opengl", found->second, name);
    check(!metal.empty() && !opengl.empty(), "both back ends give a screenshot");
    Difference d = compare(metal, opengl);
    std::printf("%s metal against opengl: mean absolute difference r %.3f g %.3f b %.3f, %.4f%% of pixels differ by more than 16, largest %d\n",
                name.c_str(), d.channel[0], d.channel[1], d.channel[2], d.outliers * 100, d.largest);
    check(d.channel[0] <= kMatchMean && d.channel[1] <= kMatchMean && d.channel[2] <= kMatchMean,
          "Metal and OpenGL agree within 1.5 levels per channel on average");
    check(d.outliers <= kMatchOutliers, "fewer than 1% of pixels differ by more than 16 levels between Metal and OpenGL");
    return numen::testing::finish((name + " match").c_str());
}

}

int main(int argc, char **argv) {
    if (argc == 5 && std::strcmp(argv[1], "--match") == 0) return match(argv[2], argv[3], argv[4]);
    if (argc == 5) return play(argv[1], argv[2], argv[3], argv[4]);
    std::fprintf(stderr, "usage: nature_tests PROGRAM NUMEN GRAPHICS EXAMPLE | nature_tests --match PROGRAM NUMEN EXAMPLE\n");
    return 2;
}
