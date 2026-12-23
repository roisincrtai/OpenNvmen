#pragma once

#include "result.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace numen {

enum class LogLevel : std::uint8_t { Trace, Debug, Info, Warning, Error, Fatal, Off };

std::string_view logLevelName(LogLevel level);
bool parseLogLevel(std::string_view text, LogLevel &level);

std::uint32_t threadNumber();

struct LogRecord {
    LogLevel level = LogLevel::Info;
    std::string_view category;
    std::string_view message;
    std::int64_t nanoseconds = 0;
    std::uint32_t thread = 0;
};

std::string formatLogRecord(const LogRecord &record);

class LogSink {
public:
    virtual ~LogSink() = default;
    virtual void write(const LogRecord &record) = 0;
    virtual void flush() {}
};

class ConsoleSink final : public LogSink {
public:
    void write(const LogRecord &record) override;
    void flush() override;
};

class MemorySink final : public LogSink {
public:
    struct Line {
        LogLevel level;
        std::string category;
        std::string message;
        std::uint32_t thread;
    };

    explicit MemorySink(std::size_t capacity = 4096);
    void write(const LogRecord &record) override;
    std::vector<Line> lines() const;
    std::size_t count() const;
    std::size_t dropped() const;
    bool contains(std::string_view text) const;
    void clear();

private:
    mutable std::mutex mutex_;
    std::vector<Line> lines_;
    std::size_t capacity_;
    std::size_t start_ = 0;
    std::size_t dropped_ = 0;
};

class FileSink final : public LogSink {
public:
    static Result<std::shared_ptr<FileSink>> open(const std::filesystem::path &path, bool append = true);
    ~FileSink() override;
    void write(const LogRecord &record) override;
    void flush() override;

    FileSink(const FileSink &) = delete;
    FileSink &operator=(const FileSink &) = delete;

private:
    explicit FileSink(int descriptor) : descriptor_(descriptor) {}
    std::mutex mutex_;
    int descriptor_;
};

class Logger {
public:
    Logger();

    using SinkId = std::uint32_t;
    SinkId addSink(std::shared_ptr<LogSink> sink, LogLevel minimum = LogLevel::Trace);
    bool removeSink(SinkId id);
    void clearSinks();
    std::size_t sinkCount() const;

    void setLevel(LogLevel level);
    LogLevel level() const { return level_.load(std::memory_order_relaxed); }
    void setCategoryLevel(std::string_view category, LogLevel level);
    void clearCategoryLevels();

    bool enabled(LogLevel level, std::string_view category = {}) const;
    void write(LogLevel level, std::string_view category, std::string_view message);
    void flush();

    std::uint64_t written(LogLevel level) const;

    template <class... Arguments>
    void log(LogLevel level, std::string_view category, std::format_string<Arguments...> format, Arguments &&...arguments) {
        if (!enabled(level, category)) return;
        write(level, category, std::format(format, std::forward<Arguments>(arguments)...));
    }

private:
    struct Entry {
        SinkId id;
        LogLevel minimum;
        std::shared_ptr<LogSink> sink;
    };
    struct Override {
        std::string category;
        LogLevel level;
    };

    LogLevel effective(std::string_view category) const;

    mutable std::mutex mutex_;
    std::vector<Entry> sinks_;
    std::vector<Override> overrides_;
    std::atomic<LogLevel> level_{LogLevel::Info};
    std::atomic<LogLevel> lowestOverride_{LogLevel::Off};
    std::atomic<bool> hasOverrides_{false};
    std::array<std::atomic<std::uint64_t>, 7> counts_{};
    SinkId next_ = 1;
};

Logger &logger();

template <class... Arguments>
void logTrace(std::string_view category, std::format_string<Arguments...> format, Arguments &&...arguments) {
    logger().log(LogLevel::Trace, category, format, std::forward<Arguments>(arguments)...);
}
template <class... Arguments>
void logDebug(std::string_view category, std::format_string<Arguments...> format, Arguments &&...arguments) {
    logger().log(LogLevel::Debug, category, format, std::forward<Arguments>(arguments)...);
}
template <class... Arguments>
void logInfo(std::string_view category, std::format_string<Arguments...> format, Arguments &&...arguments) {
    logger().log(LogLevel::Info, category, format, std::forward<Arguments>(arguments)...);
}
template <class... Arguments>
void logWarning(std::string_view category, std::format_string<Arguments...> format, Arguments &&...arguments) {
    logger().log(LogLevel::Warning, category, format, std::forward<Arguments>(arguments)...);
}
template <class... Arguments>
void logError(std::string_view category, std::format_string<Arguments...> format, Arguments &&...arguments) {
    logger().log(LogLevel::Error, category, format, std::forward<Arguments>(arguments)...);
}
template <class... Arguments>
void logFatal(std::string_view category, std::format_string<Arguments...> format, Arguments &&...arguments) {
    logger().log(LogLevel::Fatal, category, format, std::forward<Arguments>(arguments)...);
}

}
