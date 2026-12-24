#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

#include <cstring>
#include <map>

using numen::testing::check;
using namespace numen::testing::programs;

namespace {

const std::vector<std::string> kTimes = {"12", "25", "38", "51"};
constexpr double kChanged = 0.0001;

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

    Image shot(const std::string &name) const {
        std::string path = (std::filesystem::temp_directory_path() / (session + "-" + name + ".png")).string();
        Ran answer = ask({"screenshot", path});
        Image image = answer.status == 0 ? loadPNG(path) : Image{};
        std::filesystem::remove(path);
        return image;
    }

    void stop() {
        ask({"quit"});
        if (!exited(pid, 20s)) {
            ::kill(pid, SIGKILL);
            ::waitpid(pid, nullptr, 0);
        }
    }
};

std::vector<std::string> kinds(const std::string &json) {
    std::vector<std::string> out;
    std::size_t at = 0;
    while ((at = json.find("{\"name\":\"", at)) != std::string::npos) {
        at += 9;
        auto end = json.find('"', at);
        if (end == std::string::npos) break;
        out.push_back(json.substr(at, end - at));
        at = end;
    }
    return out;
}

struct Seen {
    std::string time;
    Image on;
    Image off;
    double changed = 0;
};

std::map<std::string, Seen> look(const std::string &program, const std::string &numen, const std::string &graphics) {
    std::map<std::string, Seen> seen;
    Program p{numen, "features-" + graphics + "-" + std::to_string(::getpid())};
    bool up = p.start(program, graphics);
    check(up, graphics + ": the program starts and answers ping");
    if (!up) return seen;
    p.ask({"pause"});
    std::vector<std::string> names = kinds(p.ask({"features"}).out);
    check(!names.empty(), graphics + ": the scene lists its features");
    for (const std::string &name : names) {
        Seen best;
        auto at = [&](const std::string &time) {
            p.ask({"features", "all", "on"});
            p.ask({"time", time});
            Image on = p.shot("on");
            p.ask({"features", name, "off"});
            Image off = p.shot("off");
            double changed = compare(on, off, 8).outliers;
            if (changed > best.changed || best.on.empty()) best = {time, on, off, changed};
            return changed;
        };
        for (const std::string &time : kTimes) {
            if (at(time) > 0.01) break;
        }
        for (int step = 0; best.changed <= kChanged && step < 120; ++step) {
            char time[16];
            std::snprintf(time, sizeof time, "%.2f", 12.0 + step * 0.25);
            at(time);
        }
        std::printf("%s %s: %.3f%% of pixels change at %s s\n", graphics.c_str(), name.c_str(), best.changed * 100, best.time.c_str());
        check(best.changed > kChanged, graphics + ": " + name + " draws: its pixels change when it is left out");
        seen[name] = best;
    }
    p.ask({"features", "all", "on"});
    p.stop();
    return seen;
}

int play(const std::string &program, const std::string &numen, const std::string &graphics) {
    look(program, numen, graphics);
    return numen::testing::finish(("features " + graphics).c_str());
}

int match(const std::string &program, const std::string &numen) {
    auto metal = look(program, numen, "metal");
    auto opengl = look(program, numen, "opengl");
    check(!metal.empty() && metal.size() == opengl.size(), "both back ends list the same features");
    for (const auto &[name, m] : metal) {
        auto found = opengl.find(name);
        if (found == opengl.end()) {
            check(false, name + " is drawn by both back ends");
            continue;
        }
        const Seen &o = found->second;
        double low = std::min(m.changed, o.changed), high = std::max(m.changed, o.changed);
        std::printf("%s: metal changes %.3f%%, opengl %.3f%% of pixels\n", name.c_str(), m.changed * 100, o.changed * 100);
        check(high > 0 && low / high > 0.5, name + " covers about the same part of the picture on Metal and OpenGL");
        if (m.time == o.time) {
            Difference d = compare(m.on, o.on);
            check(d.mean <= 3 && d.outliers <= 0.03, name + ": Metal and OpenGL draw the same picture with it, within 3 levels on average");
        }
    }
    return numen::testing::finish("features match");
}

}

int main(int argc, char **argv) {
    if (argc == 4 && std::strcmp(argv[1], "--match") == 0) return match(argv[2], argv[3]);
    if (argc == 4) return play(argv[1], argv[2], argv[3]);
    std::fprintf(stderr, "usage: feature_tests PROGRAM NUMEN GRAPHICS | feature_tests --match PROGRAM NUMEN\n");
    return 2;
}
