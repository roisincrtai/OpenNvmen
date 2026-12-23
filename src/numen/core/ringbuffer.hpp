#pragma once

#include <atomic>
#include <cstddef>
#include <memory>
#include <new>
#include <optional>
#include <utility>

namespace numen {

template <class T>
class RingBuffer {
public:
    explicit RingBuffer(std::size_t capacity = 16) : capacity_(capacity == 0 ? 1 : capacity) {
        storage_ = static_cast<T *>(::operator new(capacity_ * sizeof(T), std::align_val_t(alignof(T))));
    }
    RingBuffer(const RingBuffer &other) : RingBuffer(other.capacity_) {
        for (std::size_t i = 0; i < other.size_; ++i) push_back(other[i]);
    }
    RingBuffer(RingBuffer &&other) noexcept
        : storage_(other.storage_), capacity_(other.capacity_), head_(other.head_), size_(other.size_) {
        other.storage_ = nullptr;
        other.size_ = 0;
        other.head_ = 0;
    }
    RingBuffer &operator=(RingBuffer other) noexcept {
        std::swap(storage_, other.storage_);
        std::swap(capacity_, other.capacity_);
        std::swap(head_, other.head_);
        std::swap(size_, other.size_);
        return *this;
    }
    ~RingBuffer() {
        clear();
        if (storage_) ::operator delete(storage_, std::align_val_t(alignof(T)));
    }

    std::size_t size() const { return size_; }
    std::size_t capacity() const { return capacity_; }
    bool empty() const { return size_ == 0; }
    bool full() const { return size_ == capacity_; }

    template <class... Arguments>
    bool emplace_back(Arguments &&...arguments) {
        if (full()) return false;
        std::construct_at(storage_ + slot(size_), std::forward<Arguments>(arguments)...);
        ++size_;
        return true;
    }
    bool push_back(const T &value) { return emplace_back(value); }
    bool push_back(T &&value) { return emplace_back(std::move(value)); }

    template <class U>
    void pushOverwrite(U &&value) {
        if (full()) pop_front();
        emplace_back(std::forward<U>(value));
    }

    bool push_front(T value) {
        if (full()) return false;
        head_ = (head_ + capacity_ - 1) % capacity_;
        std::construct_at(storage_ + head_, std::move(value));
        ++size_;
        return true;
    }

    std::optional<T> pop_front() {
        if (empty()) return std::nullopt;
        T value = std::move(storage_[head_]);
        std::destroy_at(storage_ + head_);
        head_ = (head_ + 1) % capacity_;
        --size_;
        return value;
    }
    std::optional<T> pop_back() {
        if (empty()) return std::nullopt;
        std::size_t index = slot(size_ - 1);
        T value = std::move(storage_[index]);
        std::destroy_at(storage_ + index);
        --size_;
        return value;
    }

    T &front() { return storage_[head_]; }
    const T &front() const { return storage_[head_]; }
    T &back() { return storage_[slot(size_ - 1)]; }
    const T &back() const { return storage_[slot(size_ - 1)]; }
    T &operator[](std::size_t i) { return storage_[slot(i)]; }
    const T &operator[](std::size_t i) const { return storage_[slot(i)]; }

    void clear() {
        for (std::size_t i = 0; i < size_; ++i) std::destroy_at(storage_ + slot(i));
        size_ = 0;
        head_ = 0;
    }

private:
    std::size_t slot(std::size_t i) const { return (head_ + i) % capacity_; }

    T *storage_ = nullptr;
    std::size_t capacity_;
    std::size_t head_ = 0;
    std::size_t size_ = 0;
};

template <class T>
class SpscQueue {
public:
    explicit SpscQueue(std::size_t capacity) {
        std::size_t size = 2;
        while (size < capacity + 1) size <<= 1;
        mask_ = size - 1;
        slots_ = std::make_unique<std::optional<T>[]>(size);
    }

    std::size_t capacity() const { return mask_; }

    bool push(T value) {
        std::size_t tail = tail_.load(std::memory_order_relaxed);
        std::size_t next = (tail + 1) & mask_;
        if (next == headCache_) {
            headCache_ = head_.load(std::memory_order_acquire);
            if (next == headCache_) return false;
        }
        slots_[tail].emplace(std::move(value));
        tail_.store(next, std::memory_order_release);
        return true;
    }

    std::optional<T> pop() {
        std::size_t head = head_.load(std::memory_order_relaxed);
        if (head == tailCache_) {
            tailCache_ = tail_.load(std::memory_order_acquire);
            if (head == tailCache_) return std::nullopt;
        }
        std::optional<T> value = std::move(slots_[head]);
        slots_[head].reset();
        head_.store((head + 1) & mask_, std::memory_order_release);
        return value;
    }

    bool empty() const { return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire); }

private:
    std::unique_ptr<std::optional<T>[]> slots_;
    std::size_t mask_ = 0;
    alignas(64) std::atomic<std::size_t> head_{0};
    std::size_t tailCache_ = 0;
    alignas(64) std::atomic<std::size_t> tail_{0};
    std::size_t headCache_ = 0;
};

}
