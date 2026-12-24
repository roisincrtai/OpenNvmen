#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

constexpr double kFrameBudget = 16.7;

struct Pixel {
    double red, green, blue;
    double brightest() const { return std::max(red, std::max(green, blue)); }
    double luma() const { return 0.299 * red + 0.587 * green + 0.114 * blue; }
};

Pixel pixel(const Image &image, long x, long y) {
    const std::uint8_t *p = image.at(std::clamp(x, 0L, image.width - 1), std::clamp(y, 0L, image.height - 1));
    return {double(p[0]), double(p[1]), double(p[2])};
}

double share(const Image &image, const std::function<bool(Pixel)> &test) {
    if (image.empty()) return 0;
    long hits = 0;
    for (long y = 0; y < image.height; ++y)
        for (long x = 0; x < image.width; ++x)
            if (test(pixel(image, x, y))) ++hits;
    return double(hits) / double(image.width * image.height);
}

bool space(Pixel p) { return p.brightest() < 30; }
bool warm(Pixel p) { return p.red > 140 && p.red > p.blue + 45; }
bool cool(Pixel p) { return p.blue > 90 && p.blue > p.red + 20; }
bool pink(Pixel p) { return p.red > 120 && p.blue > p.green + 12 && p.red > p.green + 35; }

std::optional<std::array<double, 2>> pair(const std::string &json, const std::string &key) {
    auto at = json.find("\"" + key + "\":[");
    if (at == std::string::npos) return std::nullopt;
    const char *s = json.c_str() + at + key.size() + 4;
    char *end = nullptr;
    double a = std::strtod(s, &end);
    if (end == s || *end != ',') return std::nullopt;
    double b = std::strtod(end + 1, nullptr);
    return std::array<double, 2>{a, b};
}

struct Blocks {
    long columns = 0, rows = 0, size = 1;
    std::vector<double> luma;
    double at(long c, long r) const { return luma[std::size_t(std::clamp(r, 0L, rows - 1) * columns + std::clamp(c, 0L, columns - 1))]; }
};

Blocks blocks(const Image &image, long size) {
    Blocks b;
    b.size = size;
    b.columns = image.width / size;
    b.rows = image.height / size;
    b.luma.assign(std::size_t(b.columns * b.rows), 0);
    for (long r = 0; r < b.rows; ++r)
        for (long c = 0; c < b.columns; ++c) {
            double sum = 0;
            for (long y = 0; y < size; ++y)
                for (long x = 0; x < size; ++x) sum += pixel(image, c * size + x, r * size + y).luma();
            b.luma[std::size_t(r * b.columns + c)] = sum / double(size * size);
        }
    return b;
}

struct Structure {
    double core = 0, disc = 0, lanes = 0;
    long samples = 0;
};

Structure structure(const Image &image, std::array<double, 2> ndc, double discNdc) {
    Structure out;
    if (image.empty()) return out;
    double cx = (ndc[0] * 0.5 + 0.5) * double(image.width), cy = (0.5 - ndc[1] * 0.5) * double(image.height);
    double radius = std::max(discNdc * 0.5 * double(image.height), 8.0);
    for (long y = -3; y <= 3; ++y)
        for (long x = -3; x <= 3; ++x) out.core = std::max(out.core, pixel(image, long(cx) + x, long(cy) + y).brightest());
    long size = std::max(2L, image.height / 360);
    Blocks b = blocks(image, size);
    long reach = std::max(4L, long(radius / double(size) * 0.2));
    long dark = 0;
    std::vector<double> disc;
    for (long r = 0; r < b.rows; ++r)
        for (long c = 0; c < b.columns; ++c) {
            double x = (double(c) + 0.5) * double(size) - cx, y = (double(r) + 0.5) * double(size) - cy;
            double d = std::sqrt(x * x + y * y) / radius;
            if (d < 0.25 || d > 1.1) continue;
            double around = 0;
            long n = 0;
            for (long j = -reach; j <= reach; j += 2)
                for (long i = -reach; i <= reach; i += 2) {
                    around += b.at(c + i, r + j);
                    ++n;
                }
            around /= double(n);
            if (around < 35) continue;
            ++out.samples;
            disc.push_back(b.at(c, r));
            if (b.at(c, r) < 0.7 * around) ++dark;
        }
    if (!disc.empty()) {
        std::sort(disc.begin(), disc.end());
        out.disc = disc[disc.size() / 2];
    }
    out.lanes = out.samples > 0 ? double(dark) / double(out.samples) : 0;
    return out;
}

Difference coarse(const Image &a, const Image &b, long size) {
    Difference d;
    if (a.empty() || a.width != b.width || a.height != b.height) {
        d.mean = 255;
        d.outliers = 1;
        d.largest = 255;
        return d;
    }
    long columns = a.width / size, rows = a.height / size, far = 0;
    for (long r = 0; r < rows; ++r)
        for (long c = 0; c < columns; ++c) {
            double sa[3] = {0, 0, 0}, sb[3] = {0, 0, 0};
            for (long y = 0; y < size; ++y)
                for (long x = 0; x < size; ++x) {
                    const std::uint8_t *p = a.at(c * size + x, r * size + y), *q = b.at(c * size + x, r * size + y);
                    for (int k = 0; k < 3; ++k) {
                        sa[k] += p[k];
                        sb[k] += q[k];
                    }
                }
            int most = 0;
            for (int k = 0; k < 3; ++k) {
                double e = std::fabs(sa[k] - sb[k]) / double(size * size);
                d.channel[k] += e;
                most = std::max(most, int(e + 0.5));
            }
            if (most > 16) ++far;
            d.largest = std::max(d.largest, most);
        }
    for (double &c : d.channel) c /= double(columns * rows);
    d.mean = (d.channel[0] + d.channel[1] + d.channel[2]) / 3;
    d.outliers = double(far) / double(columns * rows);
    return d;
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

    std::string merger() const { return ask({"merger"}).out; }
    double merger(const std::string &key) const { return decimal(merger(), key).value_or(-1); }

    void reach(double sceneSeconds) const {
        for (int i = 0; i < 80; ++i) {
            double left = sceneSeconds - merger("time");
            if (left <= 0.005) return;
            ask({"step", std::to_string(std::min(left, 6.0))});
        }
    }

    std::array<double, 2> points(const std::string &key) const {
        auto ndc = pair(merger(), key).value_or(std::array<double, 2>{0, 0});
        return {(ndc[0] * 0.5 + 0.5) * 1280, (0.5 - ndc[1] * 0.5) * 720};
    }

    void waitDrag() const {
        for (int i = 0; i < 200; ++i) {
            if (ask({"mouse"}).out.find("\"scripted\":false") != std::string::npos) return;
            std::this_thread::sleep_for(20ms);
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

std::string coordinate(double v) { return std::to_string(int(std::lround(v))); }

void pacing(const Program &p, const std::string &graphics) {
    std::this_thread::sleep_for(3s);
    std::vector<double> gpus, frames, rates, gaps;
    double refresh = 0;
    for (int i = 0; i < 5; ++i) {
        std::this_thread::sleep_for(500ms);
        Ran sample = p.ask({"status"});
        gpus.push_back(decimal(sample.out, "gpu_ms").value_or(1e9));
        frames.push_back(decimal(sample.out, "frame_ms").value_or(1e9));
        rates.push_back(decimal(sample.out, "fps").value_or(0));
        gaps.push_back(decimal(sample.out, "gap_max_ms").value_or(1e9));
        refresh = decimal(sample.out, "refresh_hz").value_or(0);
    }
    std::sort(gpus.begin(), gpus.end());
    std::sort(frames.begin(), frames.end());
    std::sort(rates.begin(), rates.end());
    std::sort(gaps.begin(), gaps.end());
    auto pixels = numbers(p.ask({"status"}).out, "pixels");
    std::printf("collision %s at 1280x720 (%ld x %ld pixels): %.1f fps at %.0f Hz, gpu %.2f ms, frame interval %.2f ms, longest gap %.1f ms\n",
                graphics.c_str(), pixels.size() == 2 ? pixels[0] : 0L, pixels.size() == 2 ? pixels[1] : 0L, rates[2], refresh, gpus[2], frames[2], gaps[2]);
    check(pixels.size() == 2 && pixels[1] >= 1440, "the galaxies are drawn at full Retina density: " + std::to_string(pixels.size() == 2 ? pixels[1] : 0));
    check(rates[2] >= refresh * 0.9 && rates[2] <= refresh * 1.1, "the program draws at the display's refresh rate, within 10%: " + std::to_string(rates[2]));
    check(gpus[2] > 0 && gpus[2] < kFrameBudget, "the GPU draws a frame within 16.7 ms: " + std::to_string(gpus[2]));
    check(gaps[2] < 3 * 1000 / std::max(refresh, 1.0), "frame pacing holds: no gap longer than three refreshes: " + std::to_string(gaps[2]));
}

void mouse(const Program &p) {
    double yaw = p.merger("yaw"), zoom = p.merger("zoom");
    auto from = p.points("first_ndc");
    std::array<double, 2> to{std::clamp(from[0] + 220, 80.0, 1200.0), std::clamp(from[1] - 120, 80.0, 640.0)};
    check(p.ask({"mouse", "down", coordinate(from[0]), coordinate(from[1])}).status == 0, "the pointer presses on the first galaxy");
    for (int i = 1; i <= 12; ++i) {
        double t = double(i) / 12;
        p.ask({"mouse", "move", coordinate(from[0] + (to[0] - from[0]) * t), coordinate(from[1] + (to[1] - from[1]) * t)});
        std::this_thread::sleep_for(30ms);
    }
    check(p.merger("grabbed") == 0, "a drag on a galaxy picks it up");
    std::this_thread::sleep_for(1500ms);
    auto held = p.points("first_ndc");
    double length = std::hypot(to[0] - from[0], to[1] - from[1]), off = std::hypot(held[0] - to[0], held[1] - to[1]);
    std::printf("collision drag: from (%.0f, %.0f) to (%.0f, %.0f), the core is held at (%.0f, %.0f)\n", from[0], from[1], to[0], to[1], held[0], held[1]);
    check(off < 0.3 * length, "the dragged galaxy follows the pointer: " + std::to_string(off) + " points off over " + std::to_string(length));
    check(p.merger("bound_first") > 0.75, "its stars follow it through the dynamics: " + std::to_string(p.merger("bound_first")));
    check(std::fabs(p.merger("yaw") - yaw) < 1e-3, "dragging a galaxy leaves the camera alone");
    p.ask({"mouse", "up", coordinate(to[0]), coordinate(to[1])});
    check(p.merger("grabbed") == -1, "the galaxy is let go when the button comes up");

    p.ask({"mouse", "drag", "40", "690", "300", "690", "300"});
    p.waitDrag();
    double turned = p.merger("yaw") - yaw;
    check(std::fabs(turned) > 0.5, "a drag on empty space orbits the camera: " + std::to_string(turned));
    check(p.merger("grabbed") == -1, "orbiting picks up no galaxy");
    p.ask({"mouse", "scroll", "0", "40"});
    check(p.merger("zoom") < zoom * 0.8, "scrolling zooms in: " + std::to_string(p.merger("zoom")));

    double cycle = p.merger("cycle"), epoch = p.merger("epoch");
    p.ask({"key", "down", "r"});
    std::this_thread::sleep_for(150ms);
    p.ask({"key", "up", "r"});
    std::this_thread::sleep_for(150ms);
    std::string after = p.merger();
    check(decimal(after, "epoch").value_or(0) > epoch && decimal(after, "cycle").value_or(0) > cycle, "the R key starts the encounter again: " + after);
    check(decimal(after, "time").value_or(99) < 1, "after the reset the clock is back near zero");
    check(std::fabs(decimal(after, "zoom").value_or(0) - 1) < 1e-3 && std::fabs(decimal(after, "yaw").value_or(1)) < 1e-3, "the reset brings the camera back");
}

int play(const std::string &program, const std::string &numen, const std::string &graphics) {
    Program p{numen, "collision-" + graphics.substr(0, 1) + std::to_string(::getpid())};
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "the program starts and answers ping through its socket");
    if (!up) return numen::testing::finish(("collision " + graphics).c_str());

    Ran status = p.waitFrames(30);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"scene\"") != std::string::npos, "the galaxies are drawn as a GPU scene");
    check(shown(status.out), "the window is shown at the normal level: " + status.out);
    check(numbers(status.out, "size") == std::vector<long>{1280, 720}, "the window is 1280x720 points");
    check(p.ask({"features"}).out.find("GalaxyMerger") != std::string::npos, "the galaxies are a feature of the scene");
    check(p.merger("stars") >= 1000000, "a million and more stars are simulated on the GPU: " + std::to_string(p.merger("stars")));
    check(p.merger("sampled") >= 8000, "thousands of stars are followed on the processor for measurements");
    check(p.ask({"audio", "status"}).status == 0, "the ambience answers the audio command");

    double before = p.merger("time");
    std::this_thread::sleep_for(600ms);
    double after = p.merger("time");
    check(after > before + 0.4, "the merger runs while it plays: " + std::to_string(before) + " then " + std::to_string(after));

    pacing(p, graphics);

    Image moving1 = p.shot("moving1");
    std::this_thread::sleep_for(500ms);
    Image moving2 = p.shot("moving2");
    check(compare(moving1, moving2).mean > 0.05, "the picture changes by itself as the galaxies turn: " + std::to_string(compare(moving1, moving2).mean));

    mouse(p);

    Ran paused = p.ask({"pause"});
    check(paused.status == 0 && paused.out.find("\"paused\":true") != std::string::npos, "pause is answered: " + paused.out);
    p.ask({"overlay", "off"});
    double frozen = p.merger("time");
    std::this_thread::sleep_for(400ms);
    check(p.merger("time") == frozen, "the merger stands still while paused");

    double start = p.merger("separation"), calm = p.merger("swell");
    p.reach(31);
    double close = p.merger("separation");
    std::this_thread::sleep_for(2500ms);
    double swell = p.merger("swell");
    check(close < start * 0.35, "the two galaxies fall towards each other: " + std::to_string(start) + " then " + std::to_string(close));
    check(swell > calm + 0.2, "the ambience swells with the tidal stress of the passage: " + std::to_string(calm) + " then " + std::to_string(swell));

    p.reach(60);
    check(p.merger("separation") < start * 0.65, "after the passage they stay bound: " + std::to_string(p.merger("separation")));
    check(p.merger("arms_first") > 0.15, "the passage raises two tidal arms in the disc: " + std::to_string(p.merger("arms_first")));
    std::string state = p.merger();
    Image encounter = p.shot("encounter");
    check(!encounter.empty(), "a screenshot is taken");
    check(encounter.width >= 1280 && encounter.height >= 720 && encounter.width * 720 == encounter.height * 1280, "a screenshot is the whole 16:9 picture");
    check(share(encounter, space) > 0.35, "black space surrounds the galaxies: " + std::to_string(share(encounter, space)));
    check(share(encounter, warm) > 0.0005, "old stars glow yellow-red in the bulges: " + std::to_string(share(encounter, warm)));
    check(share(encounter, cool) > 0.0005, "young stars shine blue in the arms and tails: " + std::to_string(share(encounter, cool)));
    check(share(encounter, pink) > 0.00005, "star-forming knots glow pink: " + std::to_string(share(encounter, pink)));
    Structure first = structure(encounter, pair(state, "first_ndc").value_or(std::array<double, 2>{0, 0}), decimal(state, "first_disc").value_or(0.1));
    std::printf("collision %s first galaxy: core %.0f, disc median %.1f, dark lanes in %.1f%% of %ld disc samples\n", graphics.c_str(), first.core,
                first.disc, first.lanes * 100, first.samples);
    check(first.core >= 250, "the core is HDR-bright, clipped white by the tone curve: " + std::to_string(first.core));
    check(first.disc > 0 && first.core > 2.5 * first.disc, "the core stands far above the disc: " + std::to_string(first.core) + " against " + std::to_string(first.disc));
    check(first.samples > 50 && first.lanes > 0.02, "dark dust lanes cut through the bright disc: " + std::to_string(first.lanes));
    check(compare(encounter, p.shot("again")).largest <= 1, "a paused merger draws the same picture twice");
    keepPicture(numen, p.session, "collision", graphics);

    double before1 = p.merger("loose");
    p.reach(115);
    double tails = p.merger("loose"), stars = p.merger("stars");
    check(tails > before1 * 0.8 && tails > stars * 0.03, "the passages throw tidal tails out of both discs: " + std::to_string(tails) + " of " + std::to_string(stars));
    Image tailed = p.shot("tails");
    check(compare(encounter, tailed).mean > 1, "the picture changes as the galaxies tear each other apart");
    p.reach(172);
    check(p.merger("separation") < start * 0.1, "by the end the cores have merged: " + std::to_string(p.merger("separation")));

    Ran resumed = p.ask({"resume"});
    check(resumed.out.find("\"paused\":false") != std::string::npos, "resume is answered: " + resumed.out);
    check(shown(p.ask({"status"}).out), "the window is still shown after screenshots, drags and steps");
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
    p.ask({"time", "0"});
    p.waitFrames(20);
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
    Difference d = coarse(metal, opengl, std::max(8L, metal.height / 90));
    std::printf("collision metal against opengl, in blocks: mean absolute difference r %.3f g %.3f b %.3f, %.3f%% of blocks differ by more than 16, largest %d\n",
                d.channel[0], d.channel[1], d.channel[2], d.outliers * 100, d.largest);
    check(d.channel[0] <= 3 && d.channel[1] <= 3 && d.channel[2] <= 3, "Metal and OpenGL agree within 3 levels per channel on average over blocks");
    check(d.outliers <= 0.02, "fewer than 2% of blocks differ by more than 16 levels between Metal and OpenGL");
    double a = share(metal, [](Pixel x) { return x.brightest() > 60; }), b = share(opengl, [](Pixel x) { return x.brightest() > 60; });
    check(std::fabs(a - b) <= 0.15 * std::max(a, b), "Metal and OpenGL light the same area of galaxy: " + std::to_string(a) + " and " + std::to_string(b));
    return numen::testing::finish("collision match");
}

int shoot(const std::string &program, const std::string &numen, const std::string &graphics, const std::string &path) {
    Image image = capture(program, numen, graphics, 60, path);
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
