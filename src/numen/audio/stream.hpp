#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace numen::audio {

class Decoder;

class MusicStream {
public:
    static constexpr std::size_t kCapacity = 1 << 17;

    static std::shared_ptr<MusicStream> open(const std::string &path, int sampleRate, std::string *error = nullptr);
    static std::shared_ptr<MusicStream> open(std::vector<std::uint8_t> bytes, const std::string &name, int sampleRate,
                                             std::string *error = nullptr);
    ~MusicStream();
    MusicStream(const MusicStream &) = delete;
    MusicStream &operator=(const MusicStream &) = delete;

    void setLoop(bool loop, std::int64_t start = 0, std::int64_t end = 0);
    int read(float *left, float *right, int frames);
    bool ended() const;
    std::size_t buffered() const;
    bool waitBuffered(std::size_t frames, int milliseconds) const;
    std::int64_t underruns() const { return underruns_.load(); }
    std::int64_t loops() const { return loops_.load(); }
    int channels() const { return channels_; }
    int sampleRate() const { return rate_; }
    const std::string &name() const { return name_; }
    const std::string &error() const { return error_; }

private:
    MusicStream();
    bool begin(std::unique_ptr<Decoder> decoder, const std::string &name, int sampleRate);
    void run();
    bool push(const float *left, const float *right, std::size_t frames);

    std::unique_ptr<Decoder> decoder_;
    std::string name_;
    std::string error_;
    int rate_ = 48000;
    int channels_ = 2;
    std::vector<float> ring_;
    std::atomic<std::uint64_t> head_{0};
    std::atomic<std::uint64_t> tail_{0};
    std::atomic<bool> loop_{false};
    std::atomic<std::int64_t> loopStart_{0};
    std::atomic<std::int64_t> loopEnd_{0};
    std::atomic<bool> done_{false};
    std::atomic<bool> quit_{false};
    std::atomic<std::int64_t> underruns_{0};
    std::atomic<std::int64_t> loops_{0};
    std::mutex mutex_;
    std::condition_variable wake_;
    std::thread worker_;
};

}
