#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

using nvmen::testing::check;
using namespace nvmen::testing::programs;

int main(int argc, char **argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: starfarer_tests PROGRAM NVMEN metal|opengl\n");
        return 2;
    }
    const std::string program = argv[1], nvmen = argv[2], graphics = argv[3];
    const std::string session = "starfarer-" + graphics + "-" + std::to_string(::getpid());
    const auto ask = [&](std::vector<std::string> words) {
        words.insert(words.begin(), {nvmen, "--session", session});
        return run(words).out;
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
    bool composed = false;
    for (const auto deadline = std::chrono::steady_clock::now() + 60s; !composed && std::chrono::steady_clock::now() < deadline; std::this_thread::sleep_for(100ms))
        composed = number(ask({"voyage"}), "composed").value_or(0) >= 8;
    check(composed, "the whole score is composed");
    check(number(ask({"voyage"}), "rocks").value_or(0) > 5000, "the belt has its thousands of rocks");

    struct Stop {
        const char *bar;
        const char *act;
        double darkest;
    };
    for (const Stop &stop : {Stop{"6.5", "First light", 8}, Stop{"9", "The rose sea", 15}, Stop{"21.5", "The belt", 5}, Stop{"30", "Through the stones", 5}, Stop{"37", "Silence", 8}, Stop{"45.5", "The storm", 15},
                             Stop{"52", "Open heavens", 10}, Stop{"58", "Onward", 10}}) {
        ask({"voyage", "bar", stop.bar});
        std::this_thread::sleep_for(1200ms);
        const std::string status = ask({"voyage"});
        const Image picture = look();
        const std::string at = std::string("bar ") + stop.bar + ", " + stop.act;
        check(status.find("\"act\":\"" + std::string(stop.act) + "\"") != std::string::npos, at + ": the act is the one the voyage names");
        check(brightness(picture) > stop.darkest && brightness(picture) < 200, at + ": the picture is lit, brightness " + std::to_string(brightness(picture)));
        check(detail(picture, 0.1, 0.1, 0.8, 0.8) > 0.25, at + ": the picture has detail");
        keepPicture(nvmen, session, std::string("starfarer-") + stop.bar, graphics);
    }
    const std::string features = ask({"features"});
    check(features.find("DeepSpace") != std::string::npos && features.find("\"failed\":[\"") == std::string::npos, "every feature draws");
    ask({"quit"});
    check(exited(*pid, 20s).value_or(-1) == 0, "it quits cleanly");
    return nvmen::testing::finish("starfarer");
}
