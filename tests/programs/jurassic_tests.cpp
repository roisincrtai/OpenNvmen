#include "../check.hpp"
#include "driver.hpp"
#include "image.hpp"

using nvmen::testing::check;
using namespace nvmen::testing::programs;

int main(int argc, char **argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: jurassic_tests PROGRAM NVMEN metal|opengl\n");
        return 2;
    }
    const std::string program = argv[1], nvmen = argv[2], graphics = argv[3];
    const std::string session = "jurassic-" + graphics + "-" + std::to_string(::getpid());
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
    for (const auto deadline = std::chrono::steady_clock::now() + 40s; !playing && std::chrono::steady_clock::now() < deadline; std::this_thread::sleep_for(100ms)) {
        ask({"front"});
        playing = number(ask({"valley"}), "time").value_or(0) > 0.2;
    }
    check(playing, "the film begins");
    const std::string opening = ask({"valley"});
    check(number(opening, "ready").value_or(99) < 15, "it is ready within seconds: " + std::to_string(number(opening, "ready").value_or(-1)));
    check(number(opening, "animals").value_or(0) == 16, "sixteen animals live there");
    check(number(opening, "plants").value_or(0) > 60000, "the plain is overgrown");
    struct Stop {
        const char *time;
        int shot;
    };
    for (const Stop &stop : {Stop{"12", 0}, Stop{"24", 1}, Stop{"40", 2}, Stop{"65", 4}, Stop{"100", 7}, Stop{"111", 8}, Stop{"126", 10}, Stop{"147", 12}, Stop{"180", 14}}) {
        ask({"front"});
        ask({"valley", "at", stop.time});
        std::this_thread::sleep_for(700ms);
        const std::string status = ask({"valley"}), at = std::string("second ") + stop.time;
        const Image picture = look();
        std::this_thread::sleep_for(500ms);
        const Image later = look();
        check(number(status, "shot").value_or(-1) == stop.shot, at + ": the shot is the one the film names");
        check(number(status, "drawn").value_or(0) > 0, at + ": animals are in the picture");
        check(brightness(picture) > 12 && brightness(picture) < 215, at + ": the picture is lit, brightness " + std::to_string(brightness(picture)));
        check(detail(picture, 0.1, 0.1, 0.8, 0.8) > 1, at + ": the picture has detail");
        const double moved = compare(picture, later).mean;
        check(moved > 0.6, at + ": the picture moves, change " + std::to_string(moved));
        keepPicture(nvmen, session, std::string("jurassic-") + stop.time, graphics);
    }
    ask({"front"});
    ask({"valley", "at", "116.5"});
    std::this_thread::sleep_for(2500ms);
    const std::string after = ask({"valley"});
    check(number(after, "calls").value_or(0) >= 1, "the hunter roars");
    check(number(after, "steps").value_or(0) >= 1, "steps are heard");
    const std::string features = ask({"features"});
    check(features.find("\"failed\":[\"") == std::string::npos, "every feature draws");
    ask({"quit"});
    check(exited(*pid, 20s).value_or(-1) == 0, "it quits cleanly");
    return nvmen::testing::finish("jurassic");
}
