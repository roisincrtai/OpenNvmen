#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

#include <algorithm>
#include <cstring>
#include <functional>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

constexpr double kFrameBudget = 16.7;
constexpr double kSpeed = 1.25;

struct Pixel {
    double red, green, blue;
    double brightest() const { return std::max(red, std::max(green, blue)); }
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

bool space(Pixel p) { return p.brightest() < 30; }
bool warm(Pixel p) { return p.red > 140 && p.red > p.blue + 45; }
bool cool(Pixel p) { return p.blue > 110 && p.blue > p.red + 25; }
bool bright(Pixel p) { return p.brightest() > 235; }

void giveUp(pid_t pid) {
    if (pid <= 0 || exited(pid, 0ms)) return;
    ::kill(pid, SIGTERM);
    if (exited(pid, 5s)) return;
    ::kill(pid, SIGKILL);
    ::waitpid(pid, nullptr, 0);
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
        giveUp(pid);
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

    double merger(const std::string &key) const { return decimal(ask({"merger"}).out, key).value_or(-1); }

    void reach(double sceneSeconds) const {
        for (int i = 0; i < 40; ++i) {
            double now = merger("time");
            double left = (sceneSeconds - now) / kSpeed;
            if (left <= 0.005) return;
            ask({"step", std::to_string(std::min(left, 6.0))});
        }
    }

    Image shot(const std::string &name, const std::string &keep = "") const {
        std::string path = keep.empty() ? (std::filesystem::temp_directory_path() / (session + "-" + name + ".png")).string() : keep;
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

int play(const std::string &program, const std::string &numen, const std::string &graphics) {
    Program p{numen, "collision-" + graphics.substr(0, 1) + std::to_string(::getpid())};
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "the program starts and answers ping through its socket");
    if (!up) return numen::testing::finish(("collision " + graphics).c_str());

    Ran status = p.waitFrames(30);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"canvas\"") != std::string::npos, "the galaxies are drawn on a canvas");
    check(shown(status.out), "the window is shown at the normal level: " + status.out);
    check(numbers(status.out, "size") == std::vector<long>{1280, 720}, "the window is 1280x720 points");
    check(p.merger("stars") >= 40000, "tens of thousands of stars are simulated");
    check(number(status.out, "sprites").value_or(0) > 30000, "tens of thousands of stars are drawn: " + status.out);

    double before = p.merger("time");
    std::this_thread::sleep_for(600ms);
    double after = p.merger("time");
    check(after > before + 0.4, "the merger runs while it plays: " + std::to_string(before) + " then " + std::to_string(after));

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
    Ran sized = p.ask({"status"});
    auto pixels = numbers(sized.out, "pixels");
    std::printf("collision %s playing at 1280x720 (%ld x %ld pixels): %.1f fps at %.0f Hz, gpu %.2f ms, frame interval %.2f ms\n", graphics.c_str(),
                pixels.size() == 2 ? pixels[0] : 0L, pixels.size() == 2 ? pixels[1] : 0L, rate, refresh, gpu, frame);
    check(rate >= refresh * 0.9 && rate <= refresh * 1.1, "the program draws at the display's refresh rate, within 10%: " + std::to_string(rate));
    check(gpu > 0 && gpu < kFrameBudget, "the GPU draws a frame within 16.7 ms: " + std::to_string(gpu));

    Image moving1 = p.shot("moving1");
    std::this_thread::sleep_for(500ms);
    Image moving2 = p.shot("moving2");
    check(compare(moving1, moving2).mean > 0.2, "the picture changes by itself as the galaxies move: " + std::to_string(compare(moving1, moving2).mean));

    Ran paused = p.ask({"pause"});
    check(paused.status == 0 && paused.out.find("\"paused\":true") != std::string::npos, "pause is answered: " + paused.out);
    double frozen = p.merger("time");
    std::this_thread::sleep_for(400ms);
    check(p.merger("time") == frozen, "the merger stands still while paused");
    check(p.ask({"time", "5"}).status == 1, "a canvas cannot jump back in time");

    double start = p.merger("separation");
    p.reach(60);
    double closer = p.merger("separation");
    check(closer < start * 0.6, "the two galaxies fall towards each other: " + std::to_string(start) + " then " + std::to_string(closer));
    Image approach = p.shot("approach");
    check(!approach.empty(), "a screenshot is taken");
    check(approach.width >= 1280 && approach.height >= 720 && approach.width * 720 == approach.height * 1280, "a screenshot is the whole 16:9 picture");
    check(share(approach, space) > 0.4, "black space surrounds the galaxies: " + std::to_string(share(approach, space)));
    check(share(approach, warm) > 0.0005, "old stars glow warm in the cores: " + std::to_string(share(approach, warm)));
    check(share(approach, cool) > 0.0005, "young stars shine blue in the discs: " + std::to_string(share(approach, cool)));
    check(share(approach, bright) > 0.0002, "the cores burn bright: " + std::to_string(share(approach, bright)));
    check(compare(approach, p.shot("again")).largest <= 1, "a paused merger draws the same picture twice");

    double before1 = p.merger("loose");
    p.reach(115);
    double tails = p.merger("loose"), stars = p.merger("stars");
    check(tails > before1 && tails > stars * 0.03, "the passage throws tidal tails out of both discs: " + std::to_string(tails) + " of " + std::to_string(stars));
    Image tailed = p.shot("tails");
    check(compare(approach, tailed).mean > 1, "the picture changes as the galaxies tear each other apart");
    p.reach(172);
    check(p.merger("separation") < start * 0.1, "by the end the cores have merged: " + std::to_string(p.merger("separation")));

    check(p.ask({"camera", "1", "2", "3", "0", "0", "0"}).status == 1, "a canvas has no 3D camera command");
    Ran resumed = p.ask({"resume"});
    check(resumed.out.find("\"paused\":false") != std::string::npos, "resume is answered: " + resumed.out);
    check(shown(p.ask({"status"}).out), "the window is still shown after screenshots and steps");
    auto code = p.stop();
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    check(p.ask({"ping"}).status == 2, "the session is gone after the program ends");
    return numen::testing::finish(("collision " + graphics).c_str());
}

Image capture(const std::string &program, const std::string &numen, const std::string &graphics, double at, const std::string &keep) {
    Program p{numen, "collision-m" + graphics.substr(0, 1) + std::to_string(::getpid())};
    Image image;
    bool up = p.start(program, graphics);
    check(up, graphics + " starts");
    if (!up) return image;
    p.waitFrames(10);
    p.ask({"pause"});
    p.ask({"overlay", "off"});
    p.reach(at);
    image = p.shot("match", keep);
    auto code = p.stop();
    check(code.has_value() && *code == 0, graphics + " ends after quit");
    return image;
}

int match(const std::string &program, const std::string &numen) {
    Image metal = capture(program, numen, "metal", 40, "");
    Image opengl = capture(program, numen, "opengl", 40, "");
    check(!metal.empty() && !opengl.empty(), "both back ends give a screenshot");
    Difference d = compare(metal, opengl);
    std::printf("collision metal against opengl: mean absolute difference r %.3f g %.3f b %.3f, %.4f%% of pixels differ by more than 16, largest %d\n",
                d.channel[0], d.channel[1], d.channel[2], d.outliers * 100, d.largest);
    check(d.channel[0] <= 1.5 && d.channel[1] <= 1.5 && d.channel[2] <= 1.5, "Metal and OpenGL agree within 1.5 levels per channel on average");
    check(d.outliers <= 0.01, "fewer than 1% of pixels differ by more than 16 levels between Metal and OpenGL");
    return numen::testing::finish("collision match");
}

int shoot(const std::string &program, const std::string &numen, const std::string &graphics, const std::string &path) {
    Image image = capture(program, numen, graphics, 100, path);
    check(!image.empty(), "the screenshot is written");
    return numen::testing::finish("collision shoot");
}

}

int main(int argc, char **argv) {
    if (argc == 4 && std::strcmp(argv[1], "--match") == 0) return match(argv[2], argv[3]);
    if (argc == 6 && std::strcmp(argv[1], "--shoot") == 0) return shoot(argv[2], argv[3], argv[4], argv[5]);
    if (argc == 4) return play(argv[1], argv[2], argv[3]);
    std::fprintf(stderr, "usage: collision_tests PROGRAM NUMEN GRAPHICS | --match PROGRAM NUMEN | --shoot PROGRAM NUMEN GRAPHICS PATH\n");
    return 2;
}
