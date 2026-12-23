#include "../check.hpp"
#include "log.hpp"

#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace {

void levels() {
    LogLevel level = LogLevel::Info;
    check(parseLogLevel("debug", level) && level == LogLevel::Debug, "parse a level");
    check(parseLogLevel("warn", level) && level == LogLevel::Warning, "warn is warning");
    check(!parseLogLevel("loud", level), "unknown levels are refused");
    check(logLevelName(LogLevel::Error) == "error", "level names");

    Logger log;
    auto memory = std::make_shared<MemorySink>();
    log.addSink(memory);
    check(log.sinkCount() == 1, "a sink is added");
    log.log(LogLevel::Debug, "core", "hidden {}", 1);
    log.log(LogLevel::Info, "core", "shown {}", 2);
    log.log(LogLevel::Error, "", "plain");
    check(memory->count() == 2, "the default level hides debug");
    auto lines = memory->lines();
    check(lines[0].message == "shown 2" && lines[0].category == "core" && lines[0].level == LogLevel::Info, "a line keeps its parts");
    check(log.written(LogLevel::Info) == 1 && log.written(LogLevel::Debug) == 0, "written lines are counted by level");

    log.setLevel(LogLevel::Warning);
    log.setCategoryLevel("render", LogLevel::Trace);
    check(log.enabled(LogLevel::Trace, "render") && !log.enabled(LogLevel::Info, "audio"), "a category can be louder");
    log.setCategoryLevel("audio", LogLevel::Off);
    check(!log.enabled(LogLevel::Fatal, "audio"), "a category can be silenced");
    log.log(LogLevel::Trace, "render", "trace line");
    check(memory->contains("trace line"), "a louder category is written");
    log.clearCategoryLevels();
    check(!log.enabled(LogLevel::Trace, "render"), "clearing categories restores the level");
    check(!log.enabled(LogLevel::Off), "off is never written");

    auto errorsOnly = std::make_shared<MemorySink>();
    auto id = log.addSink(errorsOnly, LogLevel::Error);
    log.log(LogLevel::Warning, "core", "warning");
    log.log(LogLevel::Error, "core", "error");
    check(errorsOnly->count() == 1 && errorsOnly->contains("error"), "a sink has its own minimum");
    check(log.removeSink(id) && !log.removeSink(id), "a sink can be removed once");
}

void records() {
    LogRecord record{LogLevel::Warning, "files", "cannot open", 0, 7};
    std::string text = formatLogRecord(record);
    check(text.find("[warning]") != std::string::npos && text.find("[files]") != std::string::npos &&
              text.find("[t7]") != std::string::npos && text.find("cannot open") != std::string::npos,
          "a formatted line holds level, category, thread and message");

    MemorySink ring(3);
    for (int i = 0; i < 5; ++i) ring.write({LogLevel::Info, "c", std::to_string(i), 0, 0});
    auto lines = ring.lines();
    check(lines.size() == 3 && lines[0].message == "2" && lines[2].message == "4" && ring.dropped() == 2,
          "a memory sink keeps the newest lines");
    ring.clear();
    check(ring.count() == 0, "a memory sink can be cleared");
}

void files() {
    auto path = std::filesystem::temp_directory_path() / std::format("numen-log-{}.txt", ::getpid());
    {
        auto sink = FileSink::open(path, false);
        check(sink.ok(), "a file sink opens");
        Logger log;
        log.addSink(*sink);
        log.log(LogLevel::Info, "save", "saved slot {}", 3);
        log.flush();
    }
    std::ifstream in(path);
    std::stringstream contents;
    contents << in.rdbuf();
    check(contents.str().find("saved slot 3") != std::string::npos, "a file sink writes lines");
    std::filesystem::remove(path);
    auto bad = FileSink::open("/nonexistent-folder-for-numen/log.txt");
    check(!bad && bad.error().code == Errc::Io, "a file sink in a missing folder fails");
}

void threads() {
    Logger log;
    auto memory = std::make_shared<MemorySink>(100000);
    log.addSink(memory);
    std::vector<std::thread> workers;
    for (int t = 0; t < 8; ++t)
        workers.emplace_back([&log, t] {
            for (int i = 0; i < 2000; ++i) log.log(LogLevel::Info, "stress", "{} {}", t, i);
        });
    for (auto &w : workers) w.join();
    check(memory->count() == 16000, "lines from many threads all arrive");
    auto lines = memory->lines();
    std::vector<int> next(8, 0);
    bool ordered = true;
    for (auto &line : lines) {
        int t = 0, i = 0;
        std::sscanf(line.message.c_str(), "%d %d", &t, &i);
        if (next[std::size_t(t)] != i) ordered = false;
        next[std::size_t(t)] = i + 1;
    }
    check(ordered, "each thread's lines keep their order");
    check(threadNumber() == threadNumber(), "a thread keeps its number");
    std::uint32_t other = 0;
    std::thread([&] { other = threadNumber(); }).join();
    check(other != threadNumber(), "threads have different numbers");
}

}

int main() {
    levels();
    records();
    files();
    threads();
    logger().setLevel(LogLevel::Info);
    logInfo("test", "the global logger writes to the console {}", 1);
    check(logger().written(LogLevel::Info) >= 1, "the global logger counts lines");
    return numen::testing::finish("log");
}
