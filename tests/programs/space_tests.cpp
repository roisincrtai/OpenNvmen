#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

#include <algorithm>
#include <cstring>
#include <functional>
#include <map>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

constexpr double kFrameBudget = 16.7;
constexpr double kMatchMean = 1.5;
constexpr double kMatchOutliers = 0.01;

struct Pixel {
    double red, green, blue;
    double brightest() const { return std::max(red, std::max(green, blue)); }
    double darkest() const { return std::min(red, std::min(green, blue)); }
    double brightness() const { return (red + green + blue) / 3; }
};

struct Feature {
    std::string name;
    std::function<bool(Pixel)> test;
    double least;
    double most;
};

struct Look {
    std::string time;
    std::string later;
    std::vector<Feature> features;
};

bool space(Pixel p) { return p.brightest() < 40; }
bool blazing(Pixel p) { return p.red > 200 && p.green > 120 && p.blue + 50 < p.red; }
bool clouds(Pixel p) { return p.brightness() > 100 && p.brightness() < 240 && p.blue + 20 > p.red; }
bool warm(Pixel p) { return p.red > 120 && p.red > p.blue + 50; }
bool cool(Pixel p) { return p.blue > 90 && p.blue > p.red + 30; }
bool metal(Pixel p) { return p.brightness() > 45 && p.brightness() < 230 && p.brightest() - p.darkest() < 40; }
bool orange(Pixel p) { return p.red > 150 && p.green > 50 && p.blue + 70 < p.red; }
bool cyan(Pixel p) { return p.blue > 150 && p.green > 120 && p.red + 40 < p.blue; }

const std::map<std::string, Look> looks = {
    {"alien-star", {"30", "75", {{"black space between the bodies", space, 0.05, 1},
                                 {"the orange face of the star", blazing, 0.01, 0.5},
                                 {"the glow of the corona around the star", warm, 0.005, 1},
                                 {"the lit cloud bands of the ringed giant", clouds, 0.004, 0.5}}}},
    {"battle-station", {"62", "100", {{"black space around the station", space, 0.03, 1},
                                     {"grey armour plates", metal, 0.08, 1},
                                     {"warm lights in the canyon and on the ribs", warm, 0.0003, 1}}}},
    {"machine-world", {"8", "60", {{"black space around the planet", space, 0.03, 1},
                                   {"grey metal machinery", metal, 0.03, 1},
                                   {"the blue haze of the thin air", cool, 0.002, 1}}}},
    {"star-battle", {"30", "47", {{"black space behind the fight", space, 0.05, 1},
                                  {"orange engines, bolts and fire of one fleet", orange, 0.0002, 1},
                                  {"cyan engines, bolts and shields of the other fleet", cyan, 0.0002, 1}}}},
};

double share(const Image &image, const std::function<bool(Pixel)> &test) {
    if (image.empty()) return 0;
    long hits = 0;
    for (long y = 0; y < image.height; ++y)
        for (long x = 0; x < image.width; ++x) {
            const std::uint8_t *p = image.at(x, y);
            if (test({double(p[0]), double(p[1]), double(p[2])})) ++hits;
        }
    return double(hits) / double(image.width * image.height);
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

    Image shot(const std::string &name, const std::string &keep = "") const {
        std::string path = keep.empty() ? shotPath(session, name) : keep;
        Ran answer = ask({"screenshot", path});
        Image image = answer.status == 0 ? loadPNG(path) : Image{};
        if (keep.empty()) std::filesystem::remove(path);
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

int play(const std::string &program, const std::string &numen, const std::string &graphics, const std::string &example) {
    auto found = looks.find(example);
    if (found == looks.end()) {
        std::fprintf(stderr, "no expectations for %s\n", example.c_str());
        return 2;
    }
    const Look &look = found->second;
    Program p{numen, "s-" + example + "-" + graphics.substr(0, 1) + std::to_string(::getpid())};
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "the program starts and answers ping through its socket");
    if (!up) return numen::testing::finish((example + " " + graphics).c_str());

    Ran status = p.waitFrames(30);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"scene\"") != std::string::npos, "the program shows a scene");
        check(shown(status.out), "the window is shown at the normal level: " + status.out);
    check(numbers(status.out, "size") == std::vector<long>{1280, 720}, "the window is 1280x720 points");
    check(number(status.out, "triangles").value_or(0) > 10000, "the scene is built from many generated triangles: " + status.out);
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
    std::printf("%s %s playing at 1280x720: %.1f fps at %.0f Hz, gpu %.2f ms, frame interval %.2f ms\n", example.c_str(), graphics.c_str(), rate, refresh, gpu, frame);
    check(refresh >= 30, "status reports the display's refresh rate: " + std::to_string(refresh));
    check(rate >= refresh * 0.9 && rate <= refresh * 1.1, "the program draws at the display's refresh rate, within 10%: " +
          std::to_string(rate) + " fps at " + std::to_string(refresh) + " Hz");
    check(gpu > 0 && gpu < kFrameBudget, "the GPU draws a frame within 16.7 ms: " + std::to_string(gpu));
    check(frame > 0 && frame < 25, "frames follow each other closely while another app has focus: " + std::to_string(frame));

    Image moving1 = p.shot("moving1");
    std::this_thread::sleep_for(400ms);
    Image moving2 = p.shot("moving2");
    check(compare(moving1, moving2).mean > 0.2, "the picture changes by itself while the scene plays");

    Ran paused = p.ask({"pause"});
    check(paused.status == 0 && paused.out.find("\"paused\":true") != std::string::npos, "pause is answered: " + paused.out);
    Ran set = p.ask({"time", look.time});
    check(set.status == 0, "time can be set: " + set.out);
    const char *keep = std::getenv("NUMEN_SPACE_SHOTS");
    std::string kept = keep ? std::string(keep) + "/" + example + "-" + graphics + ".png" : "";
    Image first = p.shot("first", kept);
    keepPicture(numen, p.session, example, graphics);
    const long scale = scaleOf(status.out);
    check(!first.empty() && first.width == 1280 * scale && first.height == 720 * scale, "a screenshot is the whole picture at full pixel density");
    for (const Feature &feature : look.features) {
        double part = share(first, feature.test);
        std::printf("%s %s: %s cover %.4f of the picture\n", example.c_str(), graphics.c_str(), feature.name.c_str(), part);
        check(part >= feature.least && part <= feature.most, "the picture shows " + feature.name + ": " + std::to_string(part));
    }
    p.ask({"time", look.later});
    Image later = p.shot("later");
    check(compare(first, later).mean > 1.0, "the picture changes between two times");
    p.ask({"time", look.time});
    check(compare(first, p.shot("back")).largest <= 1, "going back to a time draws its picture again");
    Ran resumed = p.ask({"resume"});
    check(resumed.out.find("\"paused\":false") != std::string::npos, "resume is answered: " + resumed.out);
    check(shown(p.ask({"status"}).out), "the window is still shown after screenshots and scene commands");

    auto code = p.stop();
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    check(p.ask({"ping"}).status == 2, "the session is gone after the program ends");
    return numen::testing::finish((example + " " + graphics).c_str());
}

Image capture(const std::string &program, const std::string &numen, const std::string &graphics, const Look &look, const std::string &example) {
    Program p{numen, "m-" + example + "-" + graphics.substr(0, 1) + std::to_string(::getpid())};
    Image image;
    bool up = p.start(program, graphics);
    check(up, graphics + " starts");
    if (!up) return image;
    p.waitFrames(10);
    p.ask({"pause"});
    p.ask({"time", look.time});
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
    std::fprintf(stderr, "usage: space_tests PROGRAM NUMEN GRAPHICS EXAMPLE | space_tests --match PROGRAM NUMEN EXAMPLE\n");
    return 2;
}
