#include "../check.hpp"
#include "json.hpp"
#include "jobs.hpp"
#include "memory.hpp"
#include "status.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <format>
#include <map>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace {

void budgets() {
    MemoryBudget &budget = memoryBudget("tests.budget");
    check(&budget == &memoryBudget("tests.budget"), "a budget name always gives the same budget");
    check(findMemoryBudget("tests.budget") == &budget && findMemoryBudget("tests.none") == nullptr, "budgets can be found");
    budget.setLimit(1000);
    check(budget.tryReserve(600) && budget.bytes() == 600, "a reservation within the limit");
    check(!budget.tryReserve(500) && budget.failures() == 1 && budget.bytes() == 600, "a reservation past the limit fails");
    check(budget.tryReserve(400) && budget.bytes() == 1000, "a reservation up to the limit");
    budget.release(400);
    budget.release(600);
    check(budget.bytes() == 0 && budget.peak() == 1000 && budget.live() == 0, "release lowers bytes but keeps the peak");
    check(budget.allocations() == 2 && budget.frees() == 2, "allocations and frees are counted");
    budget.reserve(5000);
    check(budget.overBudget(), "an unconditional reservation can go over");
    budget.release(5000);
    budget.resetPeak();
    check(budget.peak() == 0, "the peak can be reset");
    check(!budget.tryReserve(std::size_t(-1)), "a huge reservation fails");

    budget.setLimit(0);
    void *p = budgetAllocate(budget, 256, 64);
    check(p && reinterpret_cast<std::uintptr_t>(p) % 64 == 0 && budget.bytes() == 256, "a budgeted allocation is aligned and counted");
    std::memset(p, 0xab, 256);
    budgetFree(budget, p, 256, 64);
    check(budget.bytes() == 0, "a budgeted free is counted");
    check(budgetAllocate(budget, 16, 3) == nullptr, "a bad alignment is refused");

    auto counters = memoryCounters();
    bool listed = std::any_of(counters.begin(), counters.end(), [](const MemoryCounters &c) { return c.name == "tests.budget"; });
    check(listed, "the counters list every budget");
    std::string report = memoryReport();
    check(report.front() == '[' && report.find("\"name\":\"tests.budget\"") != std::string::npos &&
              report.find("\"peak\":") != std::string::npos,
          "the report is JSON for the status command");
    auto parsedReport = json::parse(report);
    check(parsedReport && parsedReport->isArray() && parsedReport->size() >= 1, "the report parses as JSON");
    JobSystem jobs(JobOptions{1});
    auto status = json::parse(coreStatus(&jobs));
    check(status && (*status)["memory"].isArray() && (*status)["jobs"]["workers"].asInt() == 1 && (*status)["names"].isObject() &&
              (*status)["log"].contains("errors"),
          "the core status is one JSON object with memory, jobs, names and log counts");
    check(json::parse(coreStatus()).ok() && !(*json::parse(coreStatus())).contains("jobs"), "the core status without a job system");
}

void containers() {
    MemoryBudget &budget = memoryBudget("tests.containers");
    {
        std::vector<int, BudgetAllocator<int>> numbers{BudgetAllocator<int>(budget)};
        for (int i = 0; i < 1000; ++i) numbers.push_back(i);
        check(budget.bytes() >= 4000, "a vector with a budget allocator is counted");
    }
    check(budget.bytes() == 0, "the vector's memory is returned");
    BudgetResource resource(budget);
    {
        std::pmr::vector<std::pmr::string> strings(&resource);
        for (int i = 0; i < 100; ++i) strings.emplace_back(std::string(100, 'x'));
        check(budget.bytes() >= 100 * 100, "a polymorphic resource is counted");
    }
    check(budget.bytes() == 0, "the polymorphic resource returns everything");
    budget.setLimit(64);
    bool threw = false;
    try {
        std::pmr::vector<char> big(&resource);
        big.resize(1000);
    } catch (const std::bad_alloc &) {
        threw = true;
    }
    check(threw && budget.failures() >= 1, "a resource over its budget throws bad_alloc");
    budget.setLimit(0);
}

void linear() {
    LinearAllocator arena(1024);
    check(arena.capacity() == 1024 && arena.used() == 0, "a new arena is empty");
    void *a = arena.allocate(10, 1);
    void *b = arena.allocate(8, 8);
    check(a && b && reinterpret_cast<std::uintptr_t>(b) % 8 == 0, "allocations are aligned");
    check(arena.owns(a) && arena.owns(b) && !arena.owns(&arena), "an arena knows its memory");
    auto marker = arena.mark();
    auto *numbers = arena.allocateArray<std::uint32_t>(100).data();
    check(numbers && numbers[99] == 0, "arrays are zeroed");
    arena.rewind(marker);
    check(arena.used() == marker.offset, "rewind returns to a marker");
    check(arena.allocate(2000) == nullptr && arena.failures() == 1, "an allocation larger than the arena fails");
    check(arena.allocate(16, 3) == nullptr, "a bad alignment is refused");
    check(arena.allocateArray<std::uint64_t>(std::size_t(-1) / 4).empty(), "an overflowing array is refused");
    struct Point {
        float x, y;
    };
    Point *point = arena.create<Point>(Point{1, 2});
    check(point && point->y == 2, "create builds an object");
    void *aligned = arena.allocate(1, 256);
    check(aligned && reinterpret_cast<std::uintptr_t>(aligned) % 256 == 0, "large alignments are honoured");
    arena.reset();
    check(arena.used() == 0 && arena.highWater() > 0, "reset empties the arena and keeps the high water mark");
    while (arena.allocate(16)) {
    }
    check(arena.remaining() < 16, "an arena fills up exactly");

    std::byte buffer[256];
    LinearAllocator external(buffer);
    void *inside = external.allocate(32);
    check(inside >= static_cast<void *>(buffer) && inside < static_cast<void *>(buffer + 256), "an arena over a given buffer");
    LinearAllocator empty(0);
    check(empty.allocate(1) == nullptr && empty.allocate(0) != nullptr, "an empty arena gives only empty allocations");

    MemoryBudget &budget = memoryBudget("tests.linear");
    budget.setLimit(10000);
    {
        LinearAllocator counted(4096, &budget);
        check(budget.bytes() == 4096, "an arena reserves its capacity from a budget");
        LinearAllocator refused(8192, &budget);
        check(refused.capacity() == 0 && refused.allocate(1) == nullptr, "an arena over budget gets no memory");
    }
    check(budget.bytes() == 0, "an arena returns its capacity");

    LinearAllocator shared(1 << 20);
    std::vector<std::thread> threads;
    std::vector<std::vector<std::pair<std::byte *, std::size_t>>> taken(8);
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&, t] {
            std::mt19937 random{unsigned(t)};
            for (int i = 0; i < 2000; ++i) {
                std::size_t size = 1 + random() % 48;
                std::size_t alignment = std::size_t(1) << (random() % 5);
                auto *p = static_cast<std::byte *>(shared.allocate(size, alignment));
                if (!p) break;
                if (reinterpret_cast<std::uintptr_t>(p) % alignment != 0) taken[std::size_t(t)].push_back({nullptr, 0});
                std::memset(p, t + 1, size);
                taken[std::size_t(t)].push_back({p, size});
            }
        });
    }
    for (auto &thread : threads) thread.join();
    std::vector<std::pair<std::byte *, std::size_t>> all;
    bool contents = true;
    for (int t = 0; t < 8; ++t) {
        for (auto &[p, size] : taken[std::size_t(t)]) {
            if (!p) contents = false;
            else
                for (std::size_t k = 0; k < size; ++k) contents = contents && p[k] == std::byte(t + 1);
            all.push_back({p, size});
        }
    }
    std::sort(all.begin(), all.end());
    bool disjoint = true;
    for (std::size_t i = 1; i < all.size(); ++i) disjoint = disjoint && all[i - 1].first + all[i - 1].second <= all[i].first;
    check(all.size() == 16000 && disjoint && contents, "eight threads share an arena without overlapping");
}

void frames() {
    FrameAllocator frames(1024, 2);
    auto *first = static_cast<int *>(frames.allocate(sizeof(int)));
    *first = 7;
    frames.nextFrame();
    auto *second = static_cast<int *>(frames.allocate(sizeof(int)));
    *second = 8;
    check(*first == 7 && first != second, "memory from the last frame is still valid");
    frames.nextFrame();
    check(frames.current().used() == 0 && frames.frame() == 2, "a frame's memory is reused two frames later");
    auto *third = static_cast<int *>(frames.allocate(sizeof(int)));
    check(third == first, "the oldest frame's memory comes back");
    for (int f = 0; f < 100; ++f) {
        for (int i = 0; i < 10; ++i) frames.create<std::uint64_t>(std::uint64_t(i));
        frames.nextFrame();
    }
    check(frames.highWater() >= 80 && frames.highWater() < 1024, "the high water mark covers a frame");
    check(frames.framesInFlight() == 2, "frames in flight");
    FrameAllocator triple(64, 3);
    check(triple.framesInFlight() == 3 && triple.allocateArray<char>(64).size() == 64 && triple.allocate(1) == nullptr,
          "a frame has a fixed size");
}

void pools() {
    PoolAllocator pool(24, 8, 4);
    check(pool.blockSize() == 24, "a pool rounds blocks to their alignment");
    std::vector<void *> blocks;
    for (int i = 0; i < 10; ++i) blocks.push_back(pool.allocate());
    check(pool.live() == 10 && pool.chunks() == 3 && pool.capacity() == 12, "a pool grows in chunks");
    std::set<void *> distinct(blocks.begin(), blocks.end());
    check(distinct.size() == 10 && !distinct.count(nullptr), "every block is distinct");
    bool aligned = std::all_of(blocks.begin(), blocks.end(), [](void *p) { return reinterpret_cast<std::uintptr_t>(p) % 8 == 0; });
    check(aligned, "blocks are aligned");
    check(pool.owns(blocks[3]) && !pool.owns(&pool) && !pool.owns(static_cast<std::byte *>(blocks[3]) + 1), "a pool knows its blocks");
    pool.free(blocks[3]);
    void *again = pool.allocate();
    check(again == blocks[3], "a freed block is reused first");
    for (auto *p : blocks) pool.free(p);
    check(pool.live() == 0 && pool.peak() == 10, "live and peak counts");
    pool.free(nullptr);

    PoolAllocator limited(16, 16, 4, nullptr, 6);
    std::vector<void *> some;
    while (void *p = limited.allocate()) some.push_back(p);
    check(some.size() == 6 && limited.failures() == 1 && limited.capacity() == 6, "a pool stops at its block limit");
    for (auto *p : some) limited.free(p);

    MemoryBudget &budget = memoryBudget("tests.pool");
    budget.setLimit(1000);
    {
        PoolAllocator budgeted(96, 8, 4, &budget);
        int count = 0;
        while (budgeted.allocate()) ++count;
        check(count == 8 && budget.bytes() == 768 && budget.failures() == 1, "a pool stops at its budget");
    }
    check(budget.bytes() == 0, "a pool returns its chunks to the budget");

    struct Thing {
        std::string name;
        int value;
        Thing(std::string n, int v) : name(std::move(n)), value(v) {}
    };
    ObjectPool<Thing> things(8);
    Thing *thing = things.create("lamp", 3);
    check(thing && thing->name == "lamp" && things.live() == 1, "an object pool builds objects");
    things.destroy(thing);
    check(things.live() == 0, "an object pool destroys objects");

    PoolAllocator shared(64, 16, 128);
    std::atomic<int> errors{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&, t] {
            std::mt19937 random{unsigned(t) * 77u};
            std::vector<std::uint64_t *> mine;
            for (int i = 0; i < 50000; ++i) {
                if (mine.size() < 64 && (mine.empty() || random() % 2)) {
                    auto *p = static_cast<std::uint64_t *>(shared.allocate());
                    if (!p) {
                        ++errors;
                        continue;
                    }
                    for (int k = 0; k < 8; ++k) p[k] = std::uint64_t(t) << 32 | std::uint64_t(i);
                    mine.push_back(p);
                } else {
                    std::size_t at = random() % mine.size();
                    auto *p = mine[at];
                    for (int k = 1; k < 8; ++k)
                        if (p[k] != p[0] || (p[0] >> 32) != std::uint64_t(t)) ++errors;
                    shared.free(p);
                    mine[at] = mine.back();
                    mine.pop_back();
                }
            }
            for (auto *p : mine) shared.free(p);
        });
    }
    for (auto &thread : threads) thread.join();
    check(errors == 0 && shared.live() == 0, "eight threads share a pool without handing out a block twice");
    check(shared.peak() <= 8 * 64 && shared.allocations() > 100000, "the pool counted the shared work");
}

}

int main() {
    budgets();
    containers();
    linear();
    frames();
    pools();
    return numen::testing::finish("memory");
}
