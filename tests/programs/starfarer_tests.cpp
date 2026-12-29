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
    bool playing = false;
    for (const auto deadline = std::chrono::steady_clock::now() + 60s; !playing && std::chrono::steady_clock::now() < deadline; std::this_thread::sleep_for(100ms)) {
        ask({"front"});
        const std::string now = ask({"voyage"});
        playing = number(now, "players").value_or(0) == 60 && number(now, "song").value_or(0) > 0.2;
    }
    check(playing, "sixty players sit down and begin");
    const std::string opening = ask({"voyage"});
    check(std::abs(number(opening, "song").value_or(-9) - number(opening, "time").value_or(9)) < 0.15, "the music keeps time with the picture");
    check(number(opening, "rocks").value_or(0) > 40000, "the belts have their thousands of rocks");
    check(number(opening, "length").value_or(0) > 3600, "the voyage lasts more than an hour");

    struct Stop {
        const char *bar;
        const char *place;
        double darkest;
    };
    for (const Stop &stop : {Stop{"9", "EARTH", 20}, Stop{"71", "MARS", 5}, Stop{"82", "THE ASTEROID BELT", 5}, Stop{"172", "SATURN", 5}, Stop{"562", "THE ORION NEBULA", 10}, Stop{"963", "SAGITTARIUS A*", 5}, Stop{"1015", "THE ANDROMEDA GALAXY", 8},
                             Stop{"1160", "HOMEWARD", 3}}) {
        ask({"front"});
        ask({"voyage", "bar", stop.bar});
        std::this_thread::sleep_for(900ms);
        const std::string status = ask({"voyage"}), at = std::string("bar ") + stop.bar + ", " + stop.place;
        const Image picture = look();
        std::this_thread::sleep_for(700ms);
        const Image later = look();
        check(status.find("\"place\":\"" + std::string(stop.place) + "\"") != std::string::npos, at + ": the place is the one the voyage names");
        check(brightness(picture) > stop.darkest && brightness(picture) < 215, at + ": the picture is lit, brightness " + std::to_string(brightness(picture)));
        check(detail(picture, 0.1, 0.1, 0.8, 0.8) > 0.25, at + ": the picture has detail");
        const double moved = compare(picture, later).mean;
        check(moved > 0.6, at + ": the camera moves, change " + std::to_string(moved));
        keepPicture(nvmen, session, std::string("starfarer-") + stop.bar, graphics);
    }
    const std::string features = ask({"features"});
    check(features.find("DeepSpace") != std::string::npos && features.find("\"failed\":[\"") == std::string::npos, "every feature draws");
    ask({"quit"});
    check(exited(*pid, 20s).value_or(-1) == 0, "it quits cleanly");
    return nvmen::testing::finish("starfarer");
}
