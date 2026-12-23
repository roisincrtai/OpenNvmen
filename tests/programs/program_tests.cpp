#include "../check.hpp"
#include "driver.hpp"

using numen::testing::check;
using namespace numen::testing::programs;

int main(int argc, char **argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: program_tests PROGRAM NUMEN GRAPHICS\n");
        return 2;
    }
    std::string program = argv[1], numen = argv[2], graphics = argv[3];
    std::string session = "test-" + graphics + "-" + std::to_string(::getpid());
    auto ask = [&](std::vector<std::string> words) {
        words.insert(words.begin(), {numen, "--session", session});
        return run(words);
    };

    Ran nobody = ask({"ping"});
    check(nobody.status == 2, "the command line says when no program runs as the session");
    check(run({numen, "--session", "bad/name", "ping"}).status == 2, "the command line refuses a bad session name");

    std::vector<std::string> words{program, "--session", session, "--graphics", graphics, "--size", "320x240"};
    auto argvList = pointers(words);
    pid_t pid = 0;
    if (posix_spawn(&pid, argvList[0], nullptr, nullptr, argvList.data(), *_NSGetEnviron()) != 0) {
        check(false, "the program starts");
        return numen::testing::finish(graphics.c_str());
    }

    bool up = false;
    auto deadline = std::chrono::steady_clock::now() + 20s;
    while (std::chrono::steady_clock::now() < deadline) {
        if (ask({"ping"}).status == 0) {
            up = true;
            break;
        }
        if (exited(pid, 0ms)) break;
        std::this_thread::sleep_for(50ms);
    }
    check(up, "the program answers ping through its socket");
    if (up) {
        Ran status;
        for (int i = 0; i < 200; ++i) {
            status = ask({"status"});
            if (number(status.out, "frames").value_or(0) >= 5) break;
            std::this_thread::sleep_for(20ms);
        }
        check(status.status == 0 && status.out.find("\"graphics\":\"" + graphics + "\"") != std::string::npos, "status names the graphics: " + status.out);
        check(number(status.out, "frames").value_or(0) >= 5, "the program draws frames");
        check(status.out.find("\"visible\":true") != std::string::npos, "the window is shown");
        check(status.out.find("\"active\":false") != std::string::npos, "the program never takes focus from the active window");
        check(number(status.out, "level").value_or(0) < 0, "the window sits below every normal window, so it never covers another program's window");
        check(unfocused(status.out), "the program does not take focus from the app in front: " + status.out);
        auto size = numbers(status.out, "size");
        auto pixels = numbers(status.out, "pixels");
        check(size == std::vector<long>{320, 240}, "the window has the asked size");
        check(pixels.size() == 2 && pixels[0] >= 320 && pixels[1] >= 240, "the picture has at least one pixel per point");
        if (pixels.size() == 2) {
            Ran corner = ask({"pixel", "2", "2"});
            check(alike(numbers(corner.out, "rgba"), {18, 23, 41, 255}), "the corner shows the clear colour: " + corner.out);
            Ran centre = ask({"pixel", std::to_string(pixels[0] / 2), std::to_string(pixels[1] / 2)});
            check(alike(numbers(centre.out, "rgba"), {99, 102, 241, 255}), "the centre shows the triangle: " + centre.out);
            long smallX = static_cast<long>(pixels[0] * 0.2375), smallY = static_cast<long>(pixels[1] * 0.725);
            Ran small = ask({"pixel", std::to_string(smallX), std::to_string(smallY)});
            check(alike(numbers(small.out, "rgba"), {34, 211, 238, 255}), "the small triangle is drawn over the big one: " + small.out);
            Ran outside = ask({"pixel", std::to_string(pixels[0]), "0"});
            check(outside.status == 1 && outside.out.find("outside") != std::string::npos, "a pixel outside the picture is an error");
            std::string shot = (std::filesystem::temp_directory_path() / (session + " shot.png")).string();
            Ran screenshot = ask({"screenshot", shot});
            check(screenshot.status == 0 && pngOf(shot, pixels[0], pixels[1]), "a screenshot is a PNG of the whole picture: " + screenshot.out);
            std::filesystem::remove(shot);
        }
        Ran resize = ask({"resize", "400", "300"});
        check(resize.status == 0, "the window can be resized");
        Ran after;
        for (int i = 0; i < 100; ++i) {
            after = ask({"status"});
            if (numbers(after.out, "size") == std::vector<long>{400, 300}) break;
            std::this_thread::sleep_for(20ms);
        }
        check(numbers(after.out, "size") == std::vector<long>{400, 300}, "the new size is reported: " + after.out);
        check(unfocused(after.out), "the program still has no focus after a screenshot and a resize");
        auto bigger = numbers(after.out, "pixels");
        if (bigger.size() == 2) {
            Ran centre = ask({"pixel", std::to_string(bigger[0] / 2), std::to_string(bigger[1] / 2)});
            check(alike(numbers(centre.out, "rgba"), {99, 102, 241, 255}), "the picture follows the new size");
        }
        Ran unknown = ask({"fly"});
        check(unknown.status == 1 && unknown.out.find("unknown command fly") != std::string::npos, "an unknown command is an error");
        Ran bad = ask({"pixel", "x"});
        check(bad.status == 1, "a command with wrong arguments is an error");
        check(ask({"status"}).out.find("\"active\":false") != std::string::npos, "the program still has not taken focus after every command");
        Ran listed = run({numen, "sessions"});
        check(listed.out.find(session) != std::string::npos, "the running program is listed among sessions");
        Ran last = ask({"status"});
        check(unfocused(last.out), "the program still has no focus after every command");
        check(number(last.out, "frames").value_or(0) > number(after.out, "frames").value_or(0), "an unfocused window keeps drawing");
        Ran quit = ask({"quit"});
        check(quit.status == 0, "quit is answered: " + quit.out);
    }
    auto code = exited(pid, 15s);
    check(code.has_value() && *code == 0, "the program ends by itself after quit");
    if (!code) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, nullptr, 0);
    }
    check(ask({"ping"}).status == 2, "the session is gone after the program ends");
    return numen::testing::finish(graphics.c_str());
}
