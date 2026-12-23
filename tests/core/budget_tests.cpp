#include "../check.hpp"
#include "clock.hpp"
#include "jobs.hpp"
#include "json.hpp"
#include "memory.hpp"
#include "serialize.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <format>
#include <functional>
#include <string>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace {

double best(int rounds, const std::function<void()> &work) {
    double fastest = 1e30;
    for (int i = 0; i < rounds; ++i) {
        Stopwatch watch;
        work();
        fastest = std::min(fastest, watch.milliseconds());
    }
    return fastest;
}

void within(const std::string &what, double milliseconds, double budget) {
    std::printf("budget: %-52s %9.2f ms (budget %7.0f ms)\n", what.c_str(), milliseconds, budget);
    check(milliseconds <= budget, std::format("{} within {} ms ({:.2f} ms)", what, budget, milliseconds));
}

struct Record {
    std::string name;
    std::int32_t value = 0;
    double weight = 0;
    std::vector<std::uint16_t> tags;
    static void describe(TypeBuilder<Record> &t) {
        t.name("Record").field("name", &Record::name).field("value", &Record::value).field("weight", &Record::weight).field("tags", &Record::tags);
    }
};

struct Table {
    std::vector<Record> records;
    static void describe(TypeBuilder<Table> &t) { t.name("Table").field("records", &Table::records); }
};

}

int main() {
    JobSystem jobs;
    std::printf("budget: %d workers on %u cores\n", jobs.workers(), std::thread::hardware_concurrency());

    std::atomic<std::uint64_t> sum{0};
    double single = best(3, [&] {
        JobGroup group;
        for (int i = 0; i < 1'000'000; ++i) jobs.submit(group, [&sum, i] { sum.fetch_add(std::uint64_t(i & 3), std::memory_order_relaxed); });
        jobs.wait(group);
    });
    check(sum == 3ull * 1'500'000, "every one of the million jobs ran");
    within("1,000,000 small jobs from one thread", single, 1500);

    sum = 0;
    double spread = best(3, [&] {
        JobGroup group;
        for (int p = 0; p < 1000; ++p) {
            jobs.submit(group, [&jobs, &group, &sum] {
                for (int c = 0; c < 999; ++c) jobs.submit(group, [&sum] { sum.fetch_add(1, std::memory_order_relaxed); });
            });
        }
        jobs.wait(group);
    });
    check(sum == 3ull * 999'000, "every spawned job ran");
    within("1,000,000 small jobs spawned from 1,000 jobs", spread, 1500);

    std::vector<float> data(16'000'000, 1.0f);
    double loop = best(3, [&] {
        jobs.parallelForEach(0, data.size(), [&](std::size_t i) { data[i] = data[i] * 1.0001f + 0.5f; }, 65536);
    });
    within("parallel loop over 16,000,000 floats", loop, 200);

    double graph = best(3, [&] {
        TaskGraph g;
        std::vector<TaskGraph::Id> previous;
        for (int layer = 0; layer < 100; ++layer) {
            std::vector<TaskGraph::Id> current;
            for (int k = 0; k < 100; ++k) {
                auto id = g.add([&sum] { sum.fetch_add(1, std::memory_order_relaxed); });
                if (!previous.empty()) g.precede(previous[std::size_t(k)], id);
                current.push_back(id);
            }
            previous = std::move(current);
        }
        jobs.wait(*jobs.run(std::move(g)));
    });
    within("task graph of 10,000 tasks in 100 layers", graph, 300);

    PoolAllocator pool(64, 16, 4096);
    double pooled = best(3, [&] {
        std::vector<void *> held(1000);
        for (int round = 0; round < 2000; ++round) {
            for (auto &p : held) p = pool.allocate();
            for (auto *p : held) pool.free(p);
        }
    });
    within("2,000,000 pool allocations and frees", pooled, 400);

    LinearAllocator arena(64 << 20);
    double linear = best(3, [&] {
        for (int round = 0; round < 10; ++round) {
            for (int i = 0; i < 400'000; ++i) (void)arena.allocate(16, 16);
            arena.reset();
        }
    });
    within("4,000,000 linear allocations", linear, 300);

    Table table;
    for (int i = 0; i < 100'000; ++i) table.records.push_back({std::format("record {}", i), i, i * 0.25, {1, 2, 3}});
    std::vector<std::byte> bytes;
    double saveBytes = best(3, [&] { bytes = saveBinary(table); });
    within("save 100,000 records in the binary format", saveBytes, 1000);
    Table loaded;
    double loadBytes = best(3, [&] { (void)loadBinary(loaded, bytes); });
    check(loaded.records.size() == table.records.size() && loaded.records.back().name == "record 99999", "the records load back");
    within("load 100,000 records from the binary format", loadBytes, 1000);
    std::string text;
    double saveText = best(3, [&] { text = saveJson(table, false); });
    within("save 100,000 records as JSON", saveText, 1000);
    double parse = best(3, [&] { (void)json::parse(text); });
    within(std::format("parse {:.1f} MB of JSON", double(text.size()) / 1e6), parse, 1000);

    return numen::testing::finish("budget");
}
