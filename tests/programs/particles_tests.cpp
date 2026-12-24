#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <map>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

constexpr double kFrameBudget = 16.7;

struct View {
    std::string name;
    std::vector<std::string> camera;
};

const std::vector<View> views = {
    {"sparks", {"-3.6", "1.45", "2.7", "-6", "0.9", "-2.2", "42"}},
    {"smoke", {"-2.2", "2.2", "6.2", "0", "2.3", "0", "50"}},
    {"water", {"6.0", "1.75", "2.3", "6", "0.45", "0", "44"}},
    {"dust", {"10", "4", "10", "2", "2.5", "-14", "56"}},
};

struct Pixel {
    double red, green, blue;
    double brightest() const { return std::max(red, std::max(green, blue)); }
    double darkest() const { return std::min(red, std::min(green, blue)); }
    double luma() const { return 0.2126 * red + 0.7152 * green + 0.0722 * blue; }
};

Pixel pixel(const Image &image, long x, long y) {
    const std::uint8_t *p = image.at(x, y);
    return {double(p[0]), double(p[1]), double(p[2])};
}

double share(const Image &image, double fy0, double fy1, const std::function<bool(Pixel)> &test) {
    if (image.empty()) return 0;
    long hits = 0, all = 0;
    for (long y = long(fy0 * double(image.height)); y < long(fy1 * double(image.height)); ++y)
        for (long x = 0; x < image.width; ++x, ++all)
            if (test(pixel(image, x, y))) ++hits;
    return all > 0 ? double(hits) / double(all) : 0;
}

struct Exposure {
    double luma = 0, clipped = 0, black = 0;
    Patch mean;
};

Exposure exposure(const Image &image) {
    Exposure e;
    if (image.empty()) return e;
    e.mean = average(image, 0, 0, 1, 1);
    e.luma = 0.2126 * e.mean.red + 0.7152 * e.mean.green + 0.0722 * e.mean.blue;
    e.clipped = share(image, 0, 1, [](Pixel p) { return p.darkest() >= 252; });
    e.black = share(image, 0, 1, [](Pixel p) { return p.brightest() <= 3; });
    return e;
}

std::string object(const std::string &json, const std::string &system) {
    auto at = json.find("{\"name\":\"" + system + "\"");
    if (at == std::string::npos) return "";
    auto end = json.find('}', at);
    return json.substr(at, end == std::string::npos ? std::string::npos : end - at + 1);
}

double field(const std::string &json, const std::string &system, const std::string &key) {
    return decimal(object(json, system), key).value_or(-1);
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
        for (int i = 0; i < 600; ++i) {
            status = ask({"status"});
            if (number(status.out, "frames").value_or(0) >= frames) break;
            std::this_thread::sleep_for(25ms);
        }
        return status;
    }

    std::string features() const {
        std::string answer;
        for (int i = 0; i < 300; ++i) {
            answer = ask({"features"}).out;
            std::string mine = answer.substr(std::min(answer.size(), answer.find("\"ParticleSystems\"")));
            if (mine.find("\"ready\":true") < mine.find('}')) break;
            std::this_thread::sleep_for(100ms);
        }
        return answer;
    }

    std::string particles() const {
        ask({"particles"});
        std::this_thread::sleep_for(400ms);
        return ask({"particles"}).out;
    }

    Image shot(const std::string &name) const {
        std::string path = (std::filesystem::temp_directory_path() / (session + "-" + name + ".png")).string();
        Ran answer = ask({"screenshot", path});
        Image image = answer.status == 0 ? loadPNG(path) : Image{};
        std::filesystem::remove(path);
        return image;
    }

    Image look(const View &view, double settle) const {
        std::vector<std::string> words{"camera"};
        words.insert(words.end(), view.camera.begin(), view.camera.end());
        ask(words);
        std::this_thread::sleep_for(std::chrono::milliseconds(long(settle * 1000)));
        return shot(view.name);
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

void pacing(const Program &p, const std::string &graphics) {
    std::vector<double> gpus, rates, gaps;
    double refresh = 0;
    for (int i = 0; i < 5; ++i) {
        std::this_thread::sleep_for(500ms);
        Ran sample = p.ask({"status"});
        gpus.push_back(decimal(sample.out, "gpu_ms").value_or(1e9));
        rates.push_back(decimal(sample.out, "fps").value_or(0));
        gaps.push_back(decimal(sample.out, "gap_max_ms").value_or(1e9));
        refresh = decimal(sample.out, "refresh_hz").value_or(0);
    }
    std::sort(gpus.begin(), gpus.end());
    std::sort(rates.begin(), rates.end());
    std::sort(gaps.begin(), gaps.end());
    std::printf("particles %s at 1280x720: %.1f fps at %.0f Hz, gpu %.2f ms, longest gap %.1f ms\n", graphics.c_str(), rates[2], refresh, gpus[2], gaps[2]);
    std::printf("particles %s passes: %s\n", graphics.c_str(), p.ask({"status"}).out.c_str());
    check(gpus[2] > 0 && gpus[2] < kFrameBudget, "the GPU simulates and draws every system within 16.7 ms: " + std::to_string(gpus[2]));
    check(rates[2] >= refresh * 0.9, "the program draws at the display's refresh rate, within 10%: " + std::to_string(rates[2]));
    check(gaps[2] < 3 * 1000 / std::max(refresh, 1.0), "frame pacing holds: no gap longer than three refreshes: " + std::to_string(gaps[2]));
}

void systems(const Program &p) {
    std::string s = p.particles();
    std::printf("particles: %s\n", s.c_str());
    for (const char *name : {"sparks", "fragments", "fire", "smoke", "embers", "water", "dust"})
        check(field(s, name, "alive") > 0, std::string("the ") + name + " system has live particles on the GPU: " + object(s, name));
    check(field(s, "sparks", "alive") > 1000, "the grinder keeps a shower of sparks in the air: " + std::to_string(field(s, "sparks", "alive")));
    check(field(s, "sparks", "hit") > 20, "sparks strike the wall and the bench: " + std::to_string(field(s, "sparks", "hit")));
    check(field(s, "sparks", "away") > 5, "struck sparks bounce back off the wall: " + std::to_string(field(s, "sparks", "away")));
    check(field(s, "sparks", "bottom") > -0.01, "no spark falls through the floor: " + std::to_string(field(s, "sparks", "bottom")));
    check(field(s, "fragments", "alive") > 100, "each strike throws smaller sparks: " + std::to_string(field(s, "fragments", "alive")));
    check(field(s, "smoke", "alive") > 2000 && field(s, "smoke", "top") > 3, "smoke rises in a column above the drum: " + object(s, "smoke"));
    check(field(s, "fire", "top") < 2.2, "the flames stay low over the drum: " + std::to_string(field(s, "fire", "top")));
    check(field(s, "dust", "alive") > 50000, "the storm carries tens of thousands of dust motes: " + std::to_string(field(s, "dust", "alive")));
    check(field(s, "dust", "bottom") > -0.01, "dust does not sink into the ground: " + std::to_string(field(s, "dust", "bottom")));
}

void water(const Program &p) {
    p.ask({"particles", "pour"});
    std::this_thread::sleep_for(1500ms);
    std::string poured = p.particles();
    double alive = field(poured, "water", "alive");
    check(alive == field(poured, "water", "capacity"), "the pour fills every water particle: " + object(poured, "water"));
    check(field(poured, "water", "inside") == alive, "the water stays inside its tank while it splashes: " + object(poured, "water"));
    check(field(poured, "water", "energy") > 0.05, "the column of water collapses and splashes: " + std::to_string(field(poured, "water", "energy")));
    std::this_thread::sleep_for(9s);
    std::string settled = p.particles();
    double rest = decimal(settled, "rest_density").value_or(1000), density = field(settled, "water", "density");
    std::printf("water settled: %s\n", object(settled, "water").c_str());
    check(field(settled, "water", "alive") == alive && field(settled, "water", "inside") == alive, "no water is lost or leaks out: " + object(settled, "water"));
    check(field(settled, "water", "energy") < 0.02, "the water comes to rest: " + std::to_string(field(settled, "water", "energy")));
    double top = field(settled, "water", "top");
    check(top > 0.3 && top < 0.75, "the settled water fills the tank to the depth its volume gives (about 0.45 m): " + std::to_string(top));
    check(density > 0.8 * rest && density < 1.25 * rest, "the settled water keeps its rest density, so its volume: " + std::to_string(density));
}

void looks(const Program &p, const std::string &graphics) {
    p.ask({"overlay", "off"});
    p.ask({"particles", "pour"});
    for (const View &view : views) {
        double wait = view.name == "water" ? 0.6 : 2.0;
        Image image = p.look(view, wait);
        Exposure e = exposure(image);
        std::printf("particles %s %s: mean (%.1f, %.1f, %.1f), luma %.1f, clipped %.3f%%, black %.3f%%\n", graphics.c_str(), view.name.c_str(), e.mean.red,
                    e.mean.green, e.mean.blue, e.luma, e.clipped * 100, e.black * 100);
        check(!image.empty() && image.width * 720 == image.height * 1280, "the " + view.name + " picture is the whole 16:9 frame");
        check(e.luma > 30 && e.luma < 200, "the " + view.name + " picture is neither dark nor washed out: " + std::to_string(e.luma));
        check(e.clipped < 0.03, "only highlights clip in the " + view.name + " picture: " + std::to_string(e.clipped));
        check(e.black < 0.02, "no part of the " + view.name + " picture is black: " + std::to_string(e.black));
        if (view.name == "sparks") {
            double hot = share(image, 0, 1, [](Pixel x) { return x.red > 200 && x.red > x.blue + 70; });
            check(hot > 0.0003, "hot orange sparks stand out: " + std::to_string(hot));
        } else if (view.name == "smoke") {
            double grey = share(image, 0, 0.5, [](Pixel x) { return x.brightest() - x.darkest() < 18 && x.brightest() > 40 && x.brightest() < 200; });
            check(grey > 0.03, "grey smoke fills part of the sky over the drum: " + std::to_string(grey));
        } else if (view.name == "water") {
            Image later = p.shot("water-later");
            check(compare(image, later).mean > 0.3, "the splash moves: " + std::to_string(compare(image, later).mean));
        } else if (view.name == "dust") {
            Patch top = average(image, 0, 0, 1, 0.5);
            check(top.red > top.blue + 4, "the dust storm tints the air ochre: " + std::to_string(top.red - top.blue));
        }
        keepPicture(p.numen, p.session, "particles-" + view.name, graphics);
    }
    p.ask({"camera", "path"});
}

int play(const std::string &program, const std::string &numen, const std::string &graphics) {
    Program p{numen, "particles-" + graphics.substr(0, 1) + std::to_string(::getpid())};
    check(p.ask({"ping"}).status == 2, "no program runs as the session before the start");
    bool up = p.start(program, graphics);
    check(up, "the program starts and answers ping through its socket");
    if (!up) return numen::testing::finish(("particles " + graphics).c_str());

    Ran status = p.waitFrames(60);
    check(status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
    check(status.out.find("\"stage\":\"scene\"") != std::string::npos, "the yard is drawn as a GPU scene");
    check(shown(status.out), "the window is shown at the normal level: " + status.out);
    std::string features = p.features();
    std::string mine = features.substr(std::min(features.size(), features.find("\"ParticleSystems\"")));
    mine = mine.substr(0, mine.find('}') + 1);
    check(!mine.empty() && mine.find("\"on\":true") != std::string::npos, "the particle systems are a feature of the scene: " + features);
    check(mine.find("\"ready\":true") != std::string::npos, "every particle program is compiled: " + mine);
    check(mine.find("\"failed\":[]") != std::string::npos, "every particle kernel and draw program compiled and linked: " + mine);
    check(p.ask({"audio", "status"}).status == 0, "the yard's sound answers the audio command");

    long before = number(p.ask({"status"}).out, "frames").value_or(0);
    std::this_thread::sleep_for(1s);
    long after = number(p.ask({"status"}).out, "frames").value_or(0);
    check(after > before + 30, "frames are drawn: " + std::to_string(after - before) + " in a second");

    systems(p);
    water(p);
    pacing(p, graphics);
    looks(p, graphics);

    check(shown(p.ask({"status"}).out), "the window is still shown after screenshots");
    auto code = p.stop();
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    check(p.ask({"ping"}).status == 2, "the session is gone after the program ends");
    return numen::testing::finish(("particles " + graphics).c_str());
}

std::map<std::string, Exposure> capture(const std::string &program, const std::string &numen, const std::string &graphics) {
    std::map<std::string, Exposure> seen;
    Program p{numen, "particles-m" + graphics.substr(0, 1) + std::to_string(::getpid())};
    bool up = p.start(program, graphics);
    check(up, graphics + " starts");
    if (!up) return seen;
    p.waitFrames(60);
    p.features();
    p.ask({"overlay", "off"});
    p.ask({"particles", "pour"});
    for (const View &view : views) seen[view.name] = exposure(p.look(view, view.name == "water" ? 0.6 : 2.0));
    auto code = p.stop();
    check(code.has_value() && *code == 0, graphics + " ends after quit");
    return seen;
}

int match(const std::string &program, const std::string &numen) {
    auto metal = capture(program, numen, "metal");
    auto opengl = capture(program, numen, "opengl");
    for (const View &view : views) {
        const Exposure &a = metal[view.name], &b = opengl[view.name];
        std::printf("particles %s: metal (%.1f, %.1f, %.1f) luma %.1f, opengl (%.1f, %.1f, %.1f) luma %.1f\n", view.name.c_str(), a.mean.red, a.mean.green,
                    a.mean.blue, a.luma, b.mean.red, b.mean.green, b.mean.blue, b.luma);
        check(a.luma > 0 && b.luma > 0, "both back ends draw the " + view.name);
        check(std::fabs(a.luma - b.luma) <= 0.08 * std::max(a.luma, b.luma), "Metal and OpenGL light the " + view.name + " alike: " + std::to_string(a.luma) +
                                                                                   " and " + std::to_string(b.luma));
        check(std::fabs(a.mean.red - b.mean.red) <= 8 && std::fabs(a.mean.green - b.mean.green) <= 8 && std::fabs(a.mean.blue - b.mean.blue) <= 8,
              "Metal and OpenGL give the " + view.name + " the same colour, within 8 levels per channel");
    }
    return numen::testing::finish("particles match");
}

}

int main(int argc, char **argv) {
    if (argc == 4 && std::strcmp(argv[1], "--match") == 0) return match(argv[2], argv[3]);
    if (argc == 4) return play(argv[1], argv[2], argv[3]);
    std::fprintf(stderr, "usage: particles_tests PROGRAM NUMEN GRAPHICS | --match PROGRAM NUMEN\n");
    return 2;
}
