#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace numen::audio {

template <typename Item>
class Queue {
    static_assert(std::is_trivially_copyable_v<Item>);

public:
    explicit Queue(std::size_t capacity) {
        std::size_t size = 2;
        while (size < capacity) size *= 2;
        items_.resize(size);
        mask_ = size - 1;
    }

    Queue(const Queue &) = delete;
    Queue &operator=(const Queue &) = delete;

    bool push(const Item &item) {
        const std::uint64_t head = head_.load(std::memory_order_relaxed);
        if (head - tail_.load(std::memory_order_acquire) > mask_) return false;
        items_[static_cast<std::size_t>(head) & mask_] = item;
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    bool pop(Item &item) {
        const std::uint64_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) return false;
        item = items_[static_cast<std::size_t>(tail) & mask_];
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    std::size_t size() const {
        return static_cast<std::size_t>(head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire));
    }

    std::size_t capacity() const { return mask_ + 1; }

private:
    std::vector<Item> items_;
    std::size_t mask_ = 0;
    alignas(64) std::atomic<std::uint64_t> head_{0};
    alignas(64) std::atomic<std::uint64_t> tail_{0};
};

}
