#include "audio/stream.hpp"

#include "audio/sound.hpp"

#include <algorithm>
#include <array>
#include <chrono>

namespace numen::audio {

MusicStream::MusicStream() : ring_(kCapacity * 2, 0.0f) {}

MusicStream::~MusicStream() {
    quit_.store(true);
    wake_.notify_all();
    if (worker_.joinable()) worker_.join();
}

std::shared_ptr<MusicStream> MusicStream::open(const std::string &path, int sampleRate, std::string *error) {
    auto decoder = std::make_unique<Decoder>();
    if (!decoder->open(path, sampleRate)) {
        if (error != nullptr) *error = decoder->error();
        return nullptr;
    }
    std::shared_ptr<MusicStream> stream(new MusicStream());
    stream->begin(std::move(decoder), path, sampleRate);
    return stream;
}

std::shared_ptr<MusicStream> MusicStream::open(std::vector<std::uint8_t> bytes, const std::string &name, int sampleRate,
                                               std::string *error) {
    auto decoder = std::make_unique<Decoder>();
    if (!decoder->open(std::move(bytes), name, sampleRate)) {
        if (error != nullptr) *error = decoder->error();
        return nullptr;
    }
    std::shared_ptr<MusicStream> stream(new MusicStream());
    stream->begin(std::move(decoder), name, sampleRate);
    return stream;
}

bool MusicStream::begin(std::unique_ptr<Decoder> decoder, const std::string &name, int sampleRate) {
    decoder_ = std::move(decoder);
    name_ = name;
    rate_ = sampleRate;
    channels_ = decoder_->channels();
    worker_ = std::thread([this] { run(); });
    return true;
}

void MusicStream::setLoop(bool loop, std::int64_t start, std::int64_t end) {
    loopStart_.store(std::max<std::int64_t>(start, 0));
    loopEnd_.store(std::max<std::int64_t>(end, 0));
    loop_.store(loop);
    wake_.notify_all();
}

bool MusicStream::push(const float *left, const float *right, std::size_t frames) {
    std::size_t done = 0;
    while (done < frames) {
        if (quit_.load()) return false;
        const std::uint64_t head = head_.load(std::memory_order_relaxed);
        const std::uint64_t space = kCapacity - (head - tail_.load(std::memory_order_acquire));
        if (space == 0) {
            std::unique_lock lock(mutex_);
            wake_.wait_for(lock, std::chrono::milliseconds(5));
            continue;
        }
        const std::size_t count = std::min<std::size_t>(static_cast<std::size_t>(space), frames - done);
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t slot = static_cast<std::size_t>((head + i) % kCapacity) * 2;
            ring_[slot] = left[done + i];
            ring_[slot + 1] = right[done + i];
        }
        head_.store(head + count, std::memory_order_release);
        done += count;
    }
    return true;
}

void MusicStream::run() {
    std::array<std::vector<float>, 2> chunk;
    std::int64_t cursor = 0;
    std::int64_t skip = 0;
    std::int64_t pushed = 0;
    constexpr std::size_t kChunk = 4096;
    while (!quit_.load()) {
        chunk[0].clear();
        chunk[1].clear();
        if (!decoder_->read(chunk, kChunk)) {
            error_ = decoder_->error();
            break;
        }
        if (chunk[1].size() < chunk[0].size()) chunk[1] = chunk[0];
        std::size_t from = 0;
        std::size_t count = chunk[0].size();
        if (skip > 0) {
            const auto dropped = static_cast<std::size_t>(std::min<std::int64_t>(skip, static_cast<std::int64_t>(count)));
            from = dropped;
            count -= dropped;
            skip -= static_cast<std::int64_t>(dropped);
            cursor += static_cast<std::int64_t>(dropped);
        }
        const bool looping = loop_.load();
        const std::int64_t end = loopEnd_.load();
        bool restart = false;
        if (looping && end > 0 && cursor + static_cast<std::int64_t>(count) >= end) {
            count = static_cast<std::size_t>(std::max<std::int64_t>(end - cursor, 0));
            restart = true;
        }
        if (count > 0 && !push(chunk[0].data() + from, chunk[1].data() + from, count)) break;
        cursor += static_cast<std::int64_t>(count);
        pushed += static_cast<std::int64_t>(count);
        if (!restart && decoder_->finished()) {
            if (!looping) break;
            restart = true;
        }
        if (restart) {
            if (pushed == 0) break;
            pushed = 0;
            if (!decoder_->rewind()) {
                error_ = decoder_->error();
                break;
            }
            loops_.fetch_add(1);
            cursor = 0;
            skip = loopStart_.load();
        }
    }
    done_.store(true);
}

int MusicStream::read(float *left, float *right, int frames) {
    const std::uint64_t tail = tail_.load(std::memory_order_relaxed);
    const std::uint64_t available = head_.load(std::memory_order_acquire) - tail;
    const auto count = static_cast<int>(std::min<std::uint64_t>(available, static_cast<std::uint64_t>(frames)));
    for (int i = 0; i < count; ++i) {
        const std::size_t slot = static_cast<std::size_t>((tail + static_cast<std::uint64_t>(i)) % kCapacity) * 2;
        left[i] = ring_[slot];
        right[i] = ring_[slot + 1];
    }
    std::fill(left + count, left + frames, 0.0f);
    std::fill(right + count, right + frames, 0.0f);
    tail_.store(tail + static_cast<std::uint64_t>(count), std::memory_order_release);
    if (count < frames && !done_.load()) underruns_.fetch_add(1);
    return count;
}

bool MusicStream::ended() const { return done_.load() && head_.load() == tail_.load(); }

std::size_t MusicStream::buffered() const { return static_cast<std::size_t>(head_.load() - tail_.load()); }

bool MusicStream::waitBuffered(std::size_t frames, int milliseconds) const {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
    while (buffered() < frames && !done_.load()) {
        if (std::chrono::steady_clock::now() > deadline) return false;
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    return buffered() >= frames || done_.load();
}

}
