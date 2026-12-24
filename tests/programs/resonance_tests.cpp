#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

using numen::testing::check;
using namespace numen::testing::programs;

int main(int argc, char **argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: resonance_tests PROGRAM NUMEN metal|opengl\n");
        return 2;
    }
    const std::string program = argv[1], numen = argv[2], graphics = argv[3];
    const std::string session = "resonance-" + graphics + "-" + std::to_string(::getpid());
    const auto ask = [&](std::vector<std::string> words) {
        words.insert(words.begin(), {numen, "--session", session});
        return run(words).out;
    };
    const auto until = [&](std::chrono::seconds patience, auto &&reached) {
        const auto deadline = std::chrono::steady_clock::now() + patience;
        while (std::chrono::steady_clock::now() < deadline) {
            if (reached()) return true;
            std::this_thread::sleep_for(100ms);
        }
        return false;
    };
    const std::string file = (std::filesystem::temp_directory_path() / (session + ".png")).string();
    const auto look = [&] {
        ask({"screenshot", file});
        Image image = loadPNG(file);
        std::error_code ignored;
        std::filesystem::remove(file, ignored);
        return image;
    };

    const auto pid = launch({program, "--session", session, "--graphics", graphics, "--record", "off"});
    check(pid.has_value(), "the program starts");
    if (!pid) return 1;
    check(until(60s, [&] { return ask({"show", "status"}).find("\"opening\":\"splash\"") != std::string::npos; }), "the opening begins");
    std::this_thread::sleep_for(4500ms);
    const Image logo = look();
    check(average(logo, 0.25, 0.25, 0.5, 0.4).brightness() > 6, "the engine's logo has formed");
    check(average(logo, 0, 0, 0.08, 0.2).brightness() < 4, "it stands on black");
    check(until(60s, [&] { return ask({"show", "status"}).find("\"playing\":true") != std::string::npos; }), "the piece starts by itself after the count");

    struct Stop {
        double bar;
        const char *place;
        double darkest;
    };
    for (const Stop &stop : {Stop{2.5, "night", 6}, Stop{12, "hall", 6}, Stop{19, "sea at dusk", 20}, Stop{30, "hall", 15}, Stop{35, "green morning", 40}, Stop{44, "ridge", 40}, Stop{50, "hall", 30}, Stop{54, "desert", 40},
                             Stop{75, "valley", 20}, Stop{100, "hall", 15}, Stop{104, "sea at noon", 40}, Stop{113, "sea at night", 4}, Stop{120, "hall", 15}, Stop{127, "autumn evening", 20}, Stop{139, "day", 40},
                             Stop{156, "storm at sea", 6}, Stop{174, "hall", 8}, Stop{198, "dawn", 25}, Stop{210, "sea at dawn", 25}, Stop{216, "hall", 20}, Stop{236, "dawn glow", 20}}) {
        char bar[16];
        std::snprintf(bar, sizeof bar, "%.1f", stop.bar);
        ask({"show", "bar", bar});
        std::this_thread::sleep_for(2500ms);
        const std::string status = ask({"show", "status"});
        const Image picture = look();
        const std::string at = std::string("bar ") + bar + ", " + stop.place;
        check(status.find("\"place\":\"" + std::string(stop.place) + "\"") != std::string::npos, at + ": the scene is the one the plan names");
        check(brightness(picture) > stop.darkest && brightness(picture) < 215, at + ": the picture is lit, brightness " + std::to_string(brightness(picture)));
        check(detail(picture, 0.1, 0.1, 0.8, 0.8) > 0.25, at + ": the picture has detail");
        keepPicture(numen, session, std::string("resonance-") + bar, graphics);
    }
    const std::string status = ask({"show", "status"});
    check(number(status, "stolen").value_or(-1) == 0, "no voice was stolen");
    check(number(status, "rejected").value_or(-1) == 0, "no voice was refused");
    ask({"quit"});
    check(exited(*pid, 20s).value_or(-1) == 0, "it quits cleanly");
    return numen::testing::finish("resonance");
}
