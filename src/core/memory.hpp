#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <memory_resource>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace numen {

struct MemoryCounters {
    std::string name;
    std::size_t limit = 0;
    std::size_t bytes = 0;
    std::size_t peak = 0;
    std::size_t live = 0;
    std::uint64_t allocations = 0;
    std::uint64_t frees = 0;
    std::uint64_t failures = 0;
};

class MemoryBudget {
public:
    MemoryBudget(std::string name, std::size_t limit = 0);
    MemoryBudget(const MemoryBudget &) = delete;
    MemoryBudget &operator=(const MemoryBudget &) = delete;

    const std::string &name() const { return name_; }
    std::size_t limit() const { return limit_.load(std::memory_order_relaxed); }
    void setLimit(std::size_t bytes) { limit_.store(bytes, std::memory_order_relaxed); }

    bool tryReserve(std::size_t bytes);
    void reserve(std::size_t bytes);
    void release(std::size_t bytes);
    void noteFailure() { failures_.fetch_add(1, std::memory_order_relaxed); }

    std::size_t bytes() const { return bytes_.load(std::memory_order_relaxed); }
    std::size_t peak() const { return peak_.load(std::memory_order_relaxed); }
    std::size_t live() const { return live_.load(std::memory_order_relaxed); }
    std::uint64_t allocations() const { return allocations_.load(std::memory_order_relaxed); }
    std::uint64_t frees() const { return frees_.load(std::memory_order_relaxed); }
    std::uint64_t failures() const { return failures_.load(std::memory_order_relaxed); }
    bool overBudget() const;
    void resetPeak() { peak_.store(bytes(), std::memory_order_relaxed); }

    MemoryCounters counters() const;

private:
    void raisePeak(std::size_t now);

    std::string name_;
    std::atomic<std::size_t> limit_;
    std::atomic<std::size_t> bytes_{0};
    std::atomic<std::size_t> peak_{0};
    std::atomic<std::size_t> live_{0};
    std::atomic<std::uint64_t> allocations_{0};
    std::atomic<std::uint64_t> frees_{0};
    std::atomic<std::uint64_t> failures_{0};
};

MemoryBudget &memoryBudget(std::string_view name);
MemoryBudget *findMemoryBudget(std::string_view name);
std::vector<MemoryCounters> memoryCounters();
std::string memoryReport();

void *budgetAllocate(MemoryBudget &budget, std::size_t size, std::size_t alignment = alignof(std::max_align_t));
void budgetFree(MemoryBudget &budget, void *pointer, std::size_t size,
                std::size_t alignment = alignof(std::max_align_t));

class BudgetResource final : public std::pmr::memory_resource {
public:
    explicit BudgetResource(MemoryBudget &budget, std::pmr::memory_resource *upstream = std::pmr::new_delete_resource())
        : budget_(&budget), upstream_(upstream) {}
    MemoryBudget &budget() const { return *budget_; }

private:
    void *do_allocate(std::size_t bytes, std::size_t alignment) override;
    void do_deallocate(void *pointer, std::size_t bytes, std::size_t alignment) override;
    bool do_is_equal(const std::pmr::memory_resource &other) const noexcept override { return this == &other; }

    MemoryBudget *budget_;
    std::pmr::memory_resource *upstream_;
};

template <class T>
class BudgetAllocator {
public:
    using value_type = T;

    explicit BudgetAllocator(MemoryBudget &budget) noexcept : budget_(&budget) {}
    template <class U>
    BudgetAllocator(const BudgetAllocator<U> &other) noexcept : budget_(&other.budget()) {}

    T *allocate(std::size_t count) {
        if (count > std::size_t(-1) / sizeof(T)) throw std::bad_array_new_length();
        void *p = budgetAllocate(*budget_, count * sizeof(T), alignof(T));
        if (!p) throw std::bad_alloc();
        return static_cast<T *>(p);
    }
    void deallocate(T *pointer, std::size_t count) noexcept { budgetFree(*budget_, pointer, count * sizeof(T), alignof(T)); }

    MemoryBudget &budget() const noexcept { return *budget_; }

    template <class U>
    bool operator==(const BudgetAllocator<U> &other) const noexcept {
        return budget_ == &other.budget();
    }

private:
    MemoryBudget *budget_;
};

constexpr std::size_t alignUp(std::size_t value, std::size_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

constexpr bool isPowerOfTwo(std::size_t value) { return value != 0 && (value & (value - 1)) == 0; }

class LinearAllocator {
public:
    struct Marker {
        std::size_t offset = 0;
    };

    explicit LinearAllocator(std::size_t capacity, MemoryBudget *budget = nullptr);
    explicit LinearAllocator(std::span<std::byte> buffer);
    ~LinearAllocator();
    LinearAllocator(const LinearAllocator &) = delete;
    LinearAllocator &operator=(const LinearAllocator &) = delete;

    void *allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t));

    template <class T, class... Arguments>
    T *create(Arguments &&...arguments) {
        static_assert(std::is_trivially_destructible_v<T>, "a linear allocator never runs destructors");
        void *place = allocate(sizeof(T), alignof(T));
        return place ? ::new (place) T(std::forward<Arguments>(arguments)...) : nullptr;
    }

    template <class T>
    std::span<T> allocateArray(std::size_t count) {
        static_assert(std::is_trivially_destructible_v<T>, "a linear allocator never runs destructors");
        if (count > capacity_ / (sizeof(T) ? sizeof(T) : 1)) return {};
        void *place = allocate(sizeof(T) * count, alignof(T));
        if (!place) return {};
        T *items = static_cast<T *>(place);
        for (std::size_t i = 0; i < count; ++i) ::new (items + i) T();
        return {items, count};
    }

    Marker mark() const { return {offset_.load(std::memory_order_acquire)}; }
    void rewind(Marker marker);
    void reset();

    std::size_t used() const { return offset_.load(std::memory_order_relaxed); }
    std::size_t capacity() const { return capacity_; }
    std::size_t remaining() const { return capacity_ - std::min(capacity_, used()); }
    std::size_t highWater() const { return highWater_.load(std::memory_order_relaxed); }
    std::uint64_t allocations() const { return allocations_.load(std::memory_order_relaxed); }
    std::uint64_t failures() const { return failures_.load(std::memory_order_relaxed); }
    bool owns(const void *pointer) const;

private:
    std::byte *base_;
    std::size_t capacity_;
    MemoryBudget *budget_;
    bool owned_;
    std::atomic<std::size_t> offset_{0};
    std::atomic<std::size_t> highWater_{0};
    std::atomic<std::uint64_t> allocations_{0};
    std::atomic<std::uint64_t> failures_{0};
};

class FrameAllocator {
public:
    FrameAllocator(std::size_t bytesPerFrame, int framesInFlight = 2, MemoryBudget *budget = nullptr);

    void *allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t)) {
        return frames_[current_]->allocate(size, alignment);
    }
    template <class T, class... Arguments>
    T *create(Arguments &&...arguments) {
        return frames_[current_]->create<T>(std::forward<Arguments>(arguments)...);
    }
    template <class T>
    std::span<T> allocateArray(std::size_t count) {
        return frames_[current_]->allocateArray<T>(count);
    }

    void nextFrame();
    std::uint64_t frame() const { return frame_; }
    int framesInFlight() const { return int(frames_.size()); }
    const LinearAllocator &current() const { return *frames_[current_]; }
    std::size_t highWater() const;

private:
    std::vector<std::unique_ptr<LinearAllocator>> frames_;
    std::size_t current_ = 0;
    std::uint64_t frame_ = 0;
};

class PoolAllocator {
public:
    PoolAllocator(std::size_t blockSize, std::size_t blockAlignment = alignof(std::max_align_t),
                  std::size_t blocksPerChunk = 256, MemoryBudget *budget = nullptr, std::size_t maxBlocks = 0);
    ~PoolAllocator();
    PoolAllocator(const PoolAllocator &) = delete;
    PoolAllocator &operator=(const PoolAllocator &) = delete;

    void *allocate();
    void free(void *pointer);
    bool owns(const void *pointer) const;

    std::size_t blockSize() const { return blockSize_; }
    std::size_t live() const { return live_.load(std::memory_order_relaxed); }
    std::size_t peak() const { return peak_.load(std::memory_order_relaxed); }
    std::size_t capacity() const;
    std::size_t chunks() const;
    std::uint64_t allocations() const { return allocations_.load(std::memory_order_relaxed); }
    std::uint64_t failures() const { return failures_.load(std::memory_order_relaxed); }

private:
    struct FreeBlock {
        FreeBlock *next;
    };

    bool addChunk();
    void lock() const;
    void unlock() const;

    std::size_t blockSize_;
    std::size_t blockAlignment_;
    std::size_t blocksPerChunk_;
    std::size_t maxBlocks_;
    MemoryBudget *budget_;
    mutable std::atomic_flag locked_ = ATOMIC_FLAG_INIT;
    FreeBlock *free_ = nullptr;
    struct Chunk {
        std::byte *base;
        std::size_t blocks;
    };
    std::vector<Chunk> chunks_;
    std::size_t total_ = 0;
    std::atomic<std::size_t> live_{0};
    std::atomic<std::size_t> peak_{0};
    std::atomic<std::uint64_t> allocations_{0};
    std::atomic<std::uint64_t> failures_{0};
};

template <class T>
class ObjectPool {
public:
    explicit ObjectPool(std::size_t blocksPerChunk = 256, MemoryBudget *budget = nullptr, std::size_t maxObjects = 0)
        : pool_(sizeof(T) < sizeof(void *) ? sizeof(void *) : sizeof(T), alignof(T) < alignof(void *) ? alignof(void *) : alignof(T),
                blocksPerChunk, budget, maxObjects) {}

    template <class... Arguments>
    T *create(Arguments &&...arguments) {
        void *place = pool_.allocate();
        if (!place) return nullptr;
        try {
            return ::new (place) T(std::forward<Arguments>(arguments)...);
        } catch (...) {
            pool_.free(place);
            throw;
        }
    }
    void destroy(T *object) {
        if (!object) return;
        object->~T();
        pool_.free(object);
    }

    std::size_t live() const { return pool_.live(); }
    const PoolAllocator &pool() const { return pool_; }

private:
    PoolAllocator pool_;
};

}
