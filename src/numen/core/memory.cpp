#include "memory.hpp"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <format>
#include <mutex>
#include <thread>

namespace numen {

MemoryBudget::MemoryBudget(std::string name, std::size_t limit) : name_(std::move(name)), limit_(limit) {}

void MemoryBudget::raisePeak(std::size_t now) {
    std::size_t peak = peak_.load(std::memory_order_relaxed);
    while (now > peak && !peak_.compare_exchange_weak(peak, now, std::memory_order_relaxed)) {
    }
}

bool MemoryBudget::tryReserve(std::size_t bytes) {
    std::size_t limit = limit_.load(std::memory_order_relaxed);
    std::size_t now;
    if (limit == 0) {
        now = bytes_.fetch_add(bytes, std::memory_order_relaxed) + bytes;
    } else {
        std::size_t current = bytes_.load(std::memory_order_relaxed);
        do {
            if (bytes > limit || current > limit - bytes) {
                failures_.fetch_add(1, std::memory_order_relaxed);
                return false;
            }
        } while (!bytes_.compare_exchange_weak(current, current + bytes, std::memory_order_relaxed));
        now = current + bytes;
    }
    allocations_.fetch_add(1, std::memory_order_relaxed);
    live_.fetch_add(1, std::memory_order_relaxed);
    raisePeak(now);
    return true;
}

void MemoryBudget::reserve(std::size_t bytes) {
    std::size_t now = bytes_.fetch_add(bytes, std::memory_order_relaxed) + bytes;
    allocations_.fetch_add(1, std::memory_order_relaxed);
    live_.fetch_add(1, std::memory_order_relaxed);
    raisePeak(now);
}

void MemoryBudget::release(std::size_t bytes) {
    bytes_.fetch_sub(bytes, std::memory_order_relaxed);
    frees_.fetch_add(1, std::memory_order_relaxed);
    live_.fetch_sub(1, std::memory_order_relaxed);
}

bool MemoryBudget::overBudget() const {
    std::size_t limit = limit_.load(std::memory_order_relaxed);
    return limit != 0 && bytes() > limit;
}

MemoryCounters MemoryBudget::counters() const {
    return {name_, limit(), bytes(), peak(), live(), allocations(), frees(), failures()};
}

namespace {

struct Registry {
    std::mutex mutex;
    std::deque<MemoryBudget> budgets;
};

Registry &registry() {
    static Registry *instance = new Registry();
    return *instance;
}

std::string escapeJson(std::string_view text) {
    std::string out;
    for (char c : text) {
        auto u = static_cast<unsigned char>(c);
        if (c == '"' || c == '\\') {
            out.push_back('\\');
            out.push_back(c);
        } else if (u < 0x20) {
            out += std::format("\\u{:04x}", unsigned(u));
        } else {
            out.push_back(c);
        }
    }
    return out;
}

}

MemoryBudget &memoryBudget(std::string_view name) {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    for (auto &budget : r.budgets)
        if (budget.name() == name) return budget;
    return r.budgets.emplace_back(std::string(name), 0);
}

MemoryBudget *findMemoryBudget(std::string_view name) {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    for (auto &budget : r.budgets)
        if (budget.name() == name) return &budget;
    return nullptr;
}

std::vector<MemoryCounters> memoryCounters() {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    std::vector<MemoryCounters> all;
    for (auto &budget : r.budgets) all.push_back(budget.counters());
    std::sort(all.begin(), all.end(), [](const MemoryCounters &a, const MemoryCounters &b) { return a.name < b.name; });
    return all;
}

std::string memoryReport() {
    std::string out = "[";
    bool first = true;
    for (auto &c : memoryCounters()) {
        if (!first) out.push_back(',');
        first = false;
        out += std::format(
            "{{\"name\":\"{}\",\"limit\":{},\"bytes\":{},\"peak\":{},\"live\":{},\"allocations\":{},\"frees\":{},\"failures\":{}}}",
            escapeJson(c.name), c.limit, c.bytes, c.peak, c.live, c.allocations, c.frees, c.failures);
    }
    out.push_back(']');
    return out;
}

void *budgetAllocate(MemoryBudget &budget, std::size_t size, std::size_t alignment) {
    if (!isPowerOfTwo(alignment)) return nullptr;
    if (!budget.tryReserve(size)) return nullptr;
    void *pointer = ::operator new(size == 0 ? 1 : size, std::align_val_t(alignment), std::nothrow);
    if (!pointer) {
        budget.release(size);
        budget.noteFailure();
    }
    return pointer;
}

void budgetFree(MemoryBudget &budget, void *pointer, std::size_t size, std::size_t alignment) {
    if (!pointer) return;
    ::operator delete(pointer, std::align_val_t(alignment));
    budget.release(size);
}

void *BudgetResource::do_allocate(std::size_t bytes, std::size_t alignment) {
    if (!budget_->tryReserve(bytes)) throw std::bad_alloc();
    try {
        return upstream_->allocate(bytes, alignment);
    } catch (...) {
        budget_->release(bytes);
        budget_->noteFailure();
        throw;
    }
}

void BudgetResource::do_deallocate(void *pointer, std::size_t bytes, std::size_t alignment) {
    upstream_->deallocate(pointer, bytes, alignment);
    budget_->release(bytes);
}

LinearAllocator::LinearAllocator(std::size_t capacity, MemoryBudget *budget)
    : base_(nullptr), capacity_(capacity), budget_(budget), owned_(true) {
    if (budget_ && !budget_->tryReserve(capacity)) {
        capacity_ = 0;
        budget_ = nullptr;
        return;
    }
    base_ = static_cast<std::byte *>(::operator new(capacity == 0 ? 1 : capacity, std::align_val_t(64), std::nothrow));
    if (!base_) {
        if (budget_) budget_->release(capacity);
        budget_ = nullptr;
        capacity_ = 0;
    }
}

LinearAllocator::LinearAllocator(std::span<std::byte> buffer)
    : base_(buffer.data()), capacity_(buffer.size()), budget_(nullptr), owned_(false) {}

LinearAllocator::~LinearAllocator() {
    if (owned_ && base_) ::operator delete(base_, std::align_val_t(64));
    if (budget_) budget_->release(capacity_);
}

void *LinearAllocator::allocate(std::size_t size, std::size_t alignment) {
    if (!isPowerOfTwo(alignment) || !base_) {
        failures_.fetch_add(1, std::memory_order_relaxed);
        return nullptr;
    }
    auto baseAddress = reinterpret_cast<std::uintptr_t>(base_);
    std::size_t offset = offset_.load(std::memory_order_relaxed);
    std::size_t start, end;
    do {
        start = std::size_t(alignUp(baseAddress + offset, alignment) - baseAddress);
        if (start < offset || start > capacity_ || size > capacity_ - start) {
            failures_.fetch_add(1, std::memory_order_relaxed);
            return nullptr;
        }
        end = start + size;
    } while (!offset_.compare_exchange_weak(offset, end, std::memory_order_acq_rel, std::memory_order_relaxed));
    allocations_.fetch_add(1, std::memory_order_relaxed);
    std::size_t high = highWater_.load(std::memory_order_relaxed);
    while (end > high && !highWater_.compare_exchange_weak(high, end, std::memory_order_relaxed)) {
    }
    return base_ + start;
}

void LinearAllocator::rewind(Marker marker) {
    if (marker.offset <= offset_.load(std::memory_order_relaxed)) offset_.store(marker.offset, std::memory_order_release);
}

void LinearAllocator::reset() { offset_.store(0, std::memory_order_release); }

bool LinearAllocator::owns(const void *pointer) const {
    auto p = static_cast<const std::byte *>(pointer);
    return base_ && p >= base_ && p < base_ + capacity_;
}

FrameAllocator::FrameAllocator(std::size_t bytesPerFrame, int framesInFlight, MemoryBudget *budget) {
    int count = std::max(1, framesInFlight);
    for (int i = 0; i < count; ++i) frames_.push_back(std::make_unique<LinearAllocator>(bytesPerFrame, budget));
}

void FrameAllocator::nextFrame() {
    current_ = (current_ + 1) % frames_.size();
    frames_[current_]->reset();
    ++frame_;
}

std::size_t FrameAllocator::highWater() const {
    std::size_t high = 0;
    for (auto &frame : frames_) high = std::max(high, frame->highWater());
    return high;
}

PoolAllocator::PoolAllocator(std::size_t blockSize, std::size_t blockAlignment, std::size_t blocksPerChunk,
                             MemoryBudget *budget, std::size_t maxBlocks)
    : blockAlignment_(std::max(isPowerOfTwo(blockAlignment) ? blockAlignment : alignof(std::max_align_t), alignof(FreeBlock))),
      blocksPerChunk_(std::max<std::size_t>(1, blocksPerChunk)),
      maxBlocks_(maxBlocks),
      budget_(budget) {
    blockSize_ = alignUp(std::max(blockSize, sizeof(FreeBlock)), blockAlignment_);
}

PoolAllocator::~PoolAllocator() {
    for (auto &chunk : chunks_) {
        ::operator delete(chunk.base, std::align_val_t(blockAlignment_));
        if (budget_) budget_->release(blockSize_ * chunk.blocks);
    }
}

void PoolAllocator::lock() const {
    int spins = 0;
    while (locked_.test_and_set(std::memory_order_acquire)) {
        if (++spins > 64) {
            std::this_thread::yield();
            spins = 0;
        }
    }
}

void PoolAllocator::unlock() const { locked_.clear(std::memory_order_release); }

bool PoolAllocator::addChunk() {
    std::size_t count = blocksPerChunk_;
    if (maxBlocks_ != 0) {
        if (total_ >= maxBlocks_) return false;
        count = std::min(count, maxBlocks_ - total_);
    }
    std::size_t bytes = blockSize_ * count;
    if (budget_ && !budget_->tryReserve(bytes)) return false;
    auto *chunk = static_cast<std::byte *>(::operator new(bytes, std::align_val_t(blockAlignment_), std::nothrow));
    if (!chunk) {
        if (budget_) {
            budget_->release(bytes);
            budget_->noteFailure();
        }
        return false;
    }
    chunks_.push_back({chunk, count});
    total_ += count;
    for (std::size_t i = count; i-- > 0;) {
        auto *block = reinterpret_cast<FreeBlock *>(chunk + i * blockSize_);
        block->next = free_;
        free_ = block;
    }
    return true;
}

void *PoolAllocator::allocate() {
    lock();
    if (!free_ && !addChunk()) {
        unlock();
        failures_.fetch_add(1, std::memory_order_relaxed);
        return nullptr;
    }
    FreeBlock *block = free_;
    free_ = block->next;
    unlock();
    allocations_.fetch_add(1, std::memory_order_relaxed);
    std::size_t now = live_.fetch_add(1, std::memory_order_relaxed) + 1;
    std::size_t peak = peak_.load(std::memory_order_relaxed);
    while (now > peak && !peak_.compare_exchange_weak(peak, now, std::memory_order_relaxed)) {
    }
    return block;
}

void PoolAllocator::free(void *pointer) {
    if (!pointer) return;
    auto *block = static_cast<FreeBlock *>(pointer);
    lock();
    block->next = free_;
    free_ = block;
    unlock();
    live_.fetch_sub(1, std::memory_order_relaxed);
}

bool PoolAllocator::owns(const void *pointer) const {
    auto p = static_cast<const std::byte *>(pointer);
    lock();
    bool found = false;
    for (auto &chunk : chunks_) {
        if (p >= chunk.base && p < chunk.base + blockSize_ * chunk.blocks) {
            found = std::size_t(p - chunk.base) % blockSize_ == 0;
            break;
        }
    }
    unlock();
    return found;
}

std::size_t PoolAllocator::capacity() const {
    lock();
    std::size_t total = total_;
    unlock();
    return total;
}

std::size_t PoolAllocator::chunks() const {
    lock();
    std::size_t total = chunks_.size();
    unlock();
    return total;
}

}
