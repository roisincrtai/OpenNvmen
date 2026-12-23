#include "log.hpp"

#include "clock.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

namespace numen {

namespace {

constexpr std::array<std::string_view, 7> kLevelNames{"trace", "debug", "info", "warning", "error", "fatal", "off"};

const std::int64_t kStart = Clock::nanoseconds();

}

std::string_view logLevelName(LogLevel level) {
    auto index = std::size_t(level);
    return index < kLevelNames.size() ? kLevelNames[index] : "unknown";
}

bool parseLogLevel(std::string_view text, LogLevel &level) {
    for (std::size_t i = 0; i < kLevelNames.size(); ++i) {
        if (kLevelNames[i] == text) {
            level = LogLevel(i);
            return true;
        }
    }
    if (text == "warn") {
        level = LogLevel::Warning;
        return true;
    }
    return false;
}

std::uint32_t threadNumber() {
    static std::atomic<std::uint32_t> next{0};
    thread_local std::uint32_t number = next.fetch_add(1, std::memory_order_relaxed);
    return number;
}

std::string formatLogRecord(const LogRecord &record) {
    double seconds = double(record.nanoseconds - kStart) / 1e9;
    if (record.category.empty())
        return std::format("[{:10.6f}] [{}] [t{}] {}", seconds, logLevelName(record.level), record.thread, record.message);
    return std::format("[{:10.6f}] [{}] [t{}] [{}] {}", seconds, logLevelName(record.level), record.thread, record.category,
                       record.message);
}

void ConsoleSink::write(const LogRecord &record) {
    std::string line = formatLogRecord(record);
    line.push_back('\n');
    std::FILE *stream = record.level >= LogLevel::Warning ? stderr : stdout;
    std::fwrite(line.data(), 1, line.size(), stream);
}

void ConsoleSink::flush() {
    std::fflush(stdout);
    std::fflush(stderr);
}

MemorySink::MemorySink(std::size_t capacity) : capacity_(std::max<std::size_t>(1, capacity)) {}

void MemorySink::write(const LogRecord &record) {
    Line line{record.level, std::string(record.category), std::string(record.message), record.thread};
    std::lock_guard lock(mutex_);
    if (lines_.size() < capacity_) {
        lines_.push_back(std::move(line));
    } else {
        lines_[start_] = std::move(line);
        start_ = (start_ + 1) % capacity_;
        ++dropped_;
    }
}

std::vector<MemorySink::Line> MemorySink::lines() const {
    std::lock_guard lock(mutex_);
    std::vector<Line> ordered;
    ordered.reserve(lines_.size());
    for (std::size_t i = 0; i < lines_.size(); ++i) ordered.push_back(lines_[(start_ + i) % lines_.size()]);
    return ordered;
}

std::size_t MemorySink::count() const {
    std::lock_guard lock(mutex_);
    return lines_.size();
}

std::size_t MemorySink::dropped() const {
    std::lock_guard lock(mutex_);
    return dropped_;
}

bool MemorySink::contains(std::string_view text) const {
    std::lock_guard lock(mutex_);
    return std::any_of(lines_.begin(), lines_.end(), [&](const Line &line) {
        return line.message.find(text) != std::string::npos;
    });
}

void MemorySink::clear() {
    std::lock_guard lock(mutex_);
    lines_.clear();
    start_ = 0;
    dropped_ = 0;
}

Result<std::shared_ptr<FileSink>> FileSink::open(const std::filesystem::path &path, bool append) {
    int flags = O_WRONLY | O_CREAT | O_CLOEXEC | (append ? O_APPEND : O_TRUNC);
    int descriptor = ::open(path.c_str(), flags, 0644);
    if (descriptor < 0) return Error(Errc::Io, std::format("cannot open {}: {}", path.string(), std::strerror(errno)));
    return std::shared_ptr<FileSink>(new FileSink(descriptor));
}

FileSink::~FileSink() {
    if (descriptor_ >= 0) ::close(descriptor_);
}

void FileSink::write(const LogRecord &record) {
    std::string line = formatLogRecord(record);
    line.push_back('\n');
    std::lock_guard lock(mutex_);
    std::size_t done = 0;
    while (done < line.size()) {
        ssize_t count = ::write(descriptor_, line.data() + done, line.size() - done);
        if (count < 0) {
            if (errno == EINTR) continue;
            return;
        }
        done += std::size_t(count);
    }
}

void FileSink::flush() {
    std::lock_guard lock(mutex_);
    ::fsync(descriptor_);
}

Logger::Logger() = default;

Logger::SinkId Logger::addSink(std::shared_ptr<LogSink> sink, LogLevel minimum) {
    std::lock_guard lock(mutex_);
    SinkId id = next_++;
    sinks_.push_back({id, minimum, std::move(sink)});
    return id;
}

bool Logger::removeSink(SinkId id) {
    std::lock_guard lock(mutex_);
    auto it = std::find_if(sinks_.begin(), sinks_.end(), [&](const Entry &e) { return e.id == id; });
    if (it == sinks_.end()) return false;
    sinks_.erase(it);
    return true;
}

void Logger::clearSinks() {
    std::lock_guard lock(mutex_);
    sinks_.clear();
}

std::size_t Logger::sinkCount() const {
    std::lock_guard lock(mutex_);
    return sinks_.size();
}

void Logger::setLevel(LogLevel level) { level_.store(level, std::memory_order_relaxed); }

void Logger::setCategoryLevel(std::string_view category, LogLevel level) {
    std::lock_guard lock(mutex_);
    auto it = std::find_if(overrides_.begin(), overrides_.end(), [&](const Override &o) { return o.category == category; });
    if (it != overrides_.end())
        it->level = level;
    else
        overrides_.push_back({std::string(category), level});
    LogLevel lowest = LogLevel::Off;
    for (auto &o : overrides_) lowest = std::min(lowest, o.level);
    lowestOverride_.store(lowest, std::memory_order_relaxed);
    hasOverrides_.store(true, std::memory_order_release);
}

void Logger::clearCategoryLevels() {
    std::lock_guard lock(mutex_);
    overrides_.clear();
    lowestOverride_.store(LogLevel::Off, std::memory_order_relaxed);
    hasOverrides_.store(false, std::memory_order_release);
}

LogLevel Logger::effective(std::string_view category) const {
    std::lock_guard lock(mutex_);
    for (auto &o : overrides_)
        if (o.category == category) return o.level;
    return level_.load(std::memory_order_relaxed);
}

bool Logger::enabled(LogLevel level, std::string_view category) const {
    if (level >= LogLevel::Off) return false;
    if (!hasOverrides_.load(std::memory_order_acquire)) return level >= level_.load(std::memory_order_relaxed);
    if (level < level_.load(std::memory_order_relaxed) && level < lowestOverride_.load(std::memory_order_relaxed)) return false;
    return level >= effective(category);
}

void Logger::write(LogLevel level, std::string_view category, std::string_view message) {
    if (level >= LogLevel::Off) return;
    LogRecord record{level, category, message, Clock::nanoseconds(), threadNumber()};
    counts_[std::size_t(level)].fetch_add(1, std::memory_order_relaxed);
    std::lock_guard lock(mutex_);
    for (auto &entry : sinks_)
        if (level >= entry.minimum) entry.sink->write(record);
}

void Logger::flush() {
    std::lock_guard lock(mutex_);
    for (auto &entry : sinks_) entry.sink->flush();
}

std::uint64_t Logger::written(LogLevel level) const {
    auto index = std::size_t(level);
    return index < counts_.size() ? counts_[index].load(std::memory_order_relaxed) : 0;
}

Logger &logger() {
    static Logger *instance = [] {
        auto *created = new Logger();
        created->addSink(std::make_shared<ConsoleSink>(), LogLevel::Trace);
        return created;
    }();
    return *instance;
}

}
