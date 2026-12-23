#include "../check.hpp"
#include "clock.hpp"
#include "jobs.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <format>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace {

void tasks() {
    int calls = 0;
    Task small([&calls] { ++calls; });
    check(small && small.storedInline(), "a small task is stored inline");
    small();
    check(calls == 1, "a task runs");
    std::array<char, 200> big{};
    big[199] = 1;
    Task large([big, &calls] { calls += big[199]; });
    check(!large.storedInline(), "a large task is stored on the heap");
    Task moved = std::move(large);
    check(!large && moved, "a task can be moved");
    moved();
    check(calls == 2, "a moved task runs");
    auto owner = std::make_shared<int>(5);
    std::weak_ptr<int> watch = owner;
    {
        Task holding([owner = std::move(owner)] { (void)owner; });
        check(!watch.expired(), "a task keeps what it captured");
        Task other;
        other = std::move(holding);
        check(!watch.expired(), "move assignment keeps the capture");
    }
    check(watch.expired(), "a destroyed task releases its capture");
    std::unique_ptr<int> unique = std::make_unique<int>(9);
    Task moveOnly([u = std::move(unique), &calls] { calls += *u; });
    moveOnly();
    check(calls == 11, "a task can hold move-only captures");
    Task empty;
    check(!empty, "a default task is empty");
}

void basics() {
    JobSystem jobs(JobOptions{3});
    check(jobs.workers() == 3 && jobs.participants() == 4, "a job system with three workers");
    check(jobs.onMainThread() && !jobs.onWorkerThread() && jobs.currentParticipant() == 0, "the creating thread is the main thread");
    check(JobSystem::defaultWorkerCount() == std::max(1, int(std::thread::hardware_concurrency()) - 1),
          "the default is one worker less than the cores");

    std::atomic<int> count{0};
    JobGroup group;
    for (int i = 0; i < 1000; ++i) jobs.submit(group, [&count] { count.fetch_add(1); });
    jobs.wait(group);
    check(count == 1000 && group.done(), "a group waits for all its jobs");
    jobs.wait(group);
    check(group.done(), "waiting on a finished group returns at once");

    std::atomic<bool> onWorker{false};
    std::atomic<int> participant{-1};
    auto handle = jobs.async([&] {
        onWorker = jobs.onWorkerThread();
        participant = jobs.currentParticipant();
    });
    jobs.wait(handle);
    check(handle.done(), "an async job finishes");
    check(onWorker || participant == 0, "a job runs on a worker, or on the main thread while it waits");

    std::atomic<int> detached{0};
    for (int i = 0; i < 100; ++i) jobs.submit([&detached] { ++detached; });
    jobs.waitIdle();
    check(detached == 100 && jobs.outstanding() == 0, "waitIdle waits for detached jobs");

    JobGroup nested;
    std::atomic<int> leaves{0};
    for (int i = 0; i < 20; ++i) {
        jobs.submit(nested, [&jobs, &leaves] {
            JobGroup inner;
            for (int k = 0; k < 50; ++k) jobs.submit(inner, [&leaves] { ++leaves; });
            jobs.wait(inner);
        });
    }
    jobs.wait(nested);
    check(leaves == 1000, "jobs can wait for jobs they started");

    std::set<int> ran;
    std::mutex mutex;
    JobGroup spread;
    for (int i = 0; i < 2000; ++i) {
        jobs.submit(spread, [&] {
            std::this_thread::sleep_for(std::chrono::microseconds(20));
            std::lock_guard lock(mutex);
            ran.insert(jobs.currentParticipant());
        });
    }
    jobs.wait(spread);
    check(ran.size() >= 3, std::format("work spreads over the workers ({} took part)", ran.size()));

    JobStats stats = jobs.stats();
    check(stats.executed >= 3000 && stats.executedBy.size() == 4, "the statistics count executed jobs");
}

void exceptions() {
    JobSystem jobs(JobOptions{2});
    JobGroup group;
    std::atomic<int> after{0};
    jobs.submit(group, [] { throw std::runtime_error("broken"); });
    for (int i = 0; i < 10; ++i) jobs.submit(group, [&after] { ++after; });
    bool caught = false;
    try {
        jobs.wait(group);
    } catch (const std::runtime_error &e) {
        caught = std::string(e.what()) == "broken";
    }
    check(caught && after == 10, "an exception in a job reaches the waiter and other jobs still run");
    bool again = false;
    try {
        jobs.wait(group);
    } catch (...) {
        again = true;
    }
    check(!again, "an exception is reported once");
    jobs.submit([] { throw std::logic_error("detached"); });
    jobs.waitIdle();
    check(true, "an exception in a detached job is logged, not thrown");

    bool parallelCaught = false;
    try {
        jobs.parallelForEach(0, 100, [](std::size_t i) {
            if (i == 77) throw std::out_of_range("77");
        }, 5);
    } catch (const std::out_of_range &) {
        parallelCaught = true;
    }
    check(parallelCaught, "an exception in a parallel loop reaches the caller");
}

void graphs() {
    JobSystem jobs(JobOptions{4});
    std::mutex mutex;
    std::vector<std::string> order;
    auto record = [&](std::string name) {
        return [&, name] {
            std::lock_guard lock(mutex);
            order.push_back(name);
        };
    };
    TaskGraph graph;
    auto load = graph.add(record("load"));
    auto parse = graph.add(record("parse"));
    auto meshes = graph.add(record("meshes"));
    auto textures = graph.add(record("textures"));
    auto ready = graph.add(record("ready"), Priority::High, "ready");
    check(graph.precede(load, parse) && graph.precede(parse, meshes) && graph.precede(parse, textures) &&
              graph.precede(meshes, ready) && graph.precede(textures, ready),
          "edges are added");
    check(!graph.precede(0, 99), "an edge to a missing task is refused");
    check(graph.name(ready) == "ready" && !graph.hasCycle(), "a graph without a cycle");
    auto run = jobs.run(std::move(graph));
    check(run.ok(), "the graph runs");
    jobs.wait(*run);
    auto at = [&](const std::string &name) { return std::find(order.begin(), order.end(), name) - order.begin(); };
    check(order.size() == 5 && at("load") < at("parse") && at("parse") < at("meshes") && at("parse") < at("textures") &&
              at("meshes") < at("ready") && at("textures") < at("ready"),
          "a graph keeps its order");

    TaskGraph cycle;
    auto a = cycle.add([] {});
    auto b = cycle.add([] {});
    cycle.precede(a, b);
    cycle.precede(b, a);
    check(cycle.hasCycle() && !jobs.run(std::move(cycle)).ok(), "a graph with a cycle is refused");
    auto empty = jobs.run(TaskGraph{});
    check(empty.ok() && empty->done(), "an empty graph is done at once");

    TaskGraph wide;
    std::atomic<int> stage1{0};
    std::atomic<bool> orderBroken{false};
    auto root = wide.add([] {});
    auto sink = wide.add([&] {
        if (stage1 != 500) orderBroken = true;
    });
    for (int i = 0; i < 500; ++i) {
        auto middle = wide.add([&] { ++stage1; });
        wide.precede(root, middle);
        wide.precede(middle, sink);
    }
    auto wideRun = jobs.run(std::move(wide));
    jobs.wait(*wideRun);
    check(stage1 == 500 && !orderBroken, "a task after 500 others waits for them all");

    TaskGraph failing;
    std::atomic<bool> laterRan{false};
    auto bad = failing.add([] { throw std::runtime_error("stage failed"); });
    auto later = failing.add([&] { laterRan = true; });
    failing.precede(bad, later);
    auto failingRun = jobs.run(std::move(failing));
    bool threw = false;
    try {
        jobs.wait(*failingRun);
    } catch (const std::runtime_error &) {
        threw = true;
    }
    check(threw && !laterRan, "after a failed task the rest of the graph is skipped");

    std::mt19937 random(21);
    bool allOrdered = true;
    for (int trial = 0; trial < 30; ++trial) {
        TaskGraph dag;
        int n = 50 + int(random() % 100);
        auto finished = std::vector<std::atomic<int>>(std::size_t(n));
        auto before = std::vector<std::vector<int>>(std::size_t(n));
        std::atomic<bool> broken{false};
        for (int i = 0; i < n; ++i) {
            dag.add([&, i] {
                for (int p : before[std::size_t(i)])
                    if (!finished[std::size_t(p)].load()) broken = true;
                finished[std::size_t(i)].store(1);
            }, Priority(random() % 3));
        }
        for (int i = 1; i < n; ++i) {
            int edges = int(random() % 4);
            for (int e = 0; e < edges; ++e) {
                int p = int(random() % std::uint32_t(i));
                before[std::size_t(i)].push_back(p);
                dag.precede(TaskGraph::Id(p), TaskGraph::Id(i));
            }
        }
        auto r = jobs.run(std::move(dag));
        jobs.wait(*r);
        for (auto &f : finished) allOrdered = allOrdered && f.load() == 1;
        allOrdered = allOrdered && !broken;
    }
    check(allOrdered, "thirty random graphs keep every dependency");

    auto dropped = jobs.run([&] {
        TaskGraph g;
        for (int i = 0; i < 100; ++i) g.add([] { std::this_thread::sleep_for(std::chrono::microseconds(50)); });
        return g;
    }());
    dropped = Error(Errc::Cancelled, "dropped");
    jobs.waitIdle();
    check(jobs.outstanding() == 0, "a graph whose handle was dropped still finishes");
}

void priorities() {
    JobSystem jobs(JobOptions{1});
    std::atomic<bool> started{false};
    std::atomic<bool> release{false};
    JobGroup blocker;
    jobs.submit(blocker, [&] {
        started = true;
        while (!release) std::this_thread::yield();
    });
    while (!started) std::this_thread::yield();
    std::vector<int> order;
    std::mutex mutex;
    JobGroup group;
    std::thread outside([&] {
        for (int i = 0; i < 5; ++i)
            jobs.submit(group, [&, i] {
                std::lock_guard lock(mutex);
                order.push_back(100 + i);
            }, Priority::Low);
        for (int i = 0; i < 5; ++i)
            jobs.submit(group, [&, i] {
                std::lock_guard lock(mutex);
                order.push_back(i);
            }, Priority::High);
    });
    outside.join();
    release = true;
    while (!group.done()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    jobs.wait(blocker);
    jobs.wait(group);
    bool highFirst = order.size() == 10;
    for (int i = 0; highFirst && i < 5; ++i) highFirst = order[std::size_t(i)] < 100;
    check(highFirst, "high priority jobs run before low priority ones");
}

void mainThread() {
    JobSystem jobs(JobOptions{2});
    std::atomic<int> onMain{0};
    std::atomic<int> elsewhere{0};
    JobGroup group;
    for (int i = 0; i < 50; ++i) {
        jobs.submit(group, [&] {
            jobs.runOnMain([&] {
                if (jobs.onMainThread())
                    ++onMain;
                else
                    ++elsewhere;
            });
        });
    }
    jobs.wait(group);
    jobs.pumpMain();
    check(onMain == 50 && elsewhere == 0 && jobs.mainQueued() == 0, "main-thread tasks run only on the main thread");

    std::atomic<int> fromThread{0};
    std::thread other([&] { check(jobs.pumpMain() == 0, "only the main thread pumps its queue"); });
    other.join();
    jobs.runOnMain([&] { ++fromThread; });
    check(jobs.pumpMain(0) == 0 && jobs.mainQueued() == 1, "a pump limit of zero runs nothing");
    check(jobs.pumpMain(1) == 1 && fromThread == 1, "a pump limit");

    JobGroup waitingForMain;
    std::atomic<bool> mainRan{false};
    std::atomic<bool> started{false};
    jobs.submit(waitingForMain, [&] {
        started = true;
        jobs.runOnMain([&] { mainRan = true; });
        while (!mainRan) std::this_thread::yield();
    });
    while (!started) std::this_thread::yield();
    jobs.wait(waitingForMain);
    check(mainRan, "a waiting main thread runs main-thread tasks");
    jobs.runOnMain([] { throw std::runtime_error("main task"); });
    check(jobs.pumpMain() == 1, "a failing main-thread task is logged and counted");
}

void parallelLoops() {
    JobSystem jobs(JobOptions{5});
    std::vector<int> data(100000);
    jobs.parallelForEach(0, data.size(), [&](std::size_t i) { data[i] = int(i % 7); }, 1000);
    long sum = std::accumulate(data.begin(), data.end(), 0L);
    long expected = 0;
    for (std::size_t i = 0; i < data.size(); ++i) expected += long(i % 7);
    check(sum == expected, "a parallel loop touches every index once");

    std::vector<std::atomic<int>> hits(1000);
    jobs.parallelFor(0, 1000, 0, [&](std::size_t first, std::size_t last) {
        for (std::size_t i = first; i < last; ++i) hits[i].fetch_add(1);
    });
    check(std::all_of(hits.begin(), hits.end(), [](const std::atomic<int> &h) { return h.load() == 1; }),
          "a parallel loop with an automatic grain");
    int single = 0;
    jobs.parallelFor(5, 6, 100, [&](std::size_t first, std::size_t last) { single += int(last - first); });
    check(single == 1, "a one-chunk loop runs inline");
    int none = 0;
    jobs.parallelFor(6, 5, 1, [&](std::size_t, std::size_t) { ++none; });
    check(none == 0, "an empty range runs nothing");

    std::atomic<long> nestedSum{0};
    jobs.parallelForEach(0, 64, [&](std::size_t outer) {
        jobs.parallelForEach(0, 64, [&](std::size_t inner) { nestedSum += long(outer * 64 + inner); }, 8);
    }, 4);
    check(nestedSum == 4096L * 4095L / 2, "parallel loops nest");
}

void services() {
    std::atomic<int> ticks{0};
    std::atomic<bool> stopped{false};
    {
        JobSystem jobs(JobOptions{1, 64, "svc"});
        jobs.service("ticker", [&](std::stop_token token) {
            while (!token.stop_requested()) {
                ++ticks;
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            stopped = true;
        });
        check(jobs.services() == 1, "a service is started");
        while (ticks < 3) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    check(stopped && ticks >= 3, "a service runs until the job system ends");
}

void stress() {
    JobSystem jobs;
    std::atomic<long> total{0};
    std::vector<std::thread> producers;
    for (int p = 0; p < 4; ++p) {
        producers.emplace_back([&, p] {
            JobGroup group;
            for (int i = 0; i < 50000; ++i) jobs.submit(group, [&total, i] { total += i % 3; }, Priority(i % 3));
            jobs.wait(group);
            (void)p;
        });
    }
    JobGroup mainGroup;
    for (int i = 0; i < 50000; ++i) {
        jobs.submit(mainGroup, [&jobs, &total, i] {
            if (i % 100 == 0) {
                JobGroup child;
                for (int k = 0; k < 10; ++k) jobs.submit(child, [&total] { total += 1; });
                jobs.wait(child);
            }
        });
    }
    jobs.wait(mainGroup);
    for (auto &producer : producers) producer.join();
    long perProducer = 0;
    for (int i = 0; i < 50000; ++i) perProducer += i % 3;
    long expected = 4 * perProducer + 5000;
    check(total == expected, std::format("work from five threads at once is all done ({} of {})", total.load(), expected));

    for (int round = 0; round < 200; ++round) {
        std::atomic<int> done{0};
        JobSystem shortLived(JobOptions{3});
        for (int i = 0; i < 20; ++i) shortLived.submit([&done] { ++done; });
        if (round % 2) shortLived.waitIdle();
        if (round % 2 && done != 20) check(false, "a short-lived job system finished its work");
    }
    check(true, "two hundred job systems start and stop");

    std::atomic<int> grouped{0};
    std::atomic<int> spawned{0};
    {
        JobGroup group;
        JobSystem ending(JobOptions{2});
        for (int i = 0; i < 1000; ++i) {
            ending.submit(group, [&ending, &grouped, &spawned] {
                ++grouped;
                ending.submit([&spawned] { ++spawned; });
            });
        }
    }
    check(grouped == 1000 && spawned == 1000, "a job system that ends runs every job still queued, and the jobs they start");

    JobSystem idle(JobOptions{4});
    Stopwatch settle;
    while (idle.stats().sleeps < 4 && settle.seconds() < 5) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    check(idle.stats().sleeps >= 4, "idle workers sleep instead of spinning");
    std::atomic<bool> ranOnWorker{false};
    std::thread outsider([&] {
        Stopwatch wake;
        auto h = idle.async([&] { ranOnWorker = idle.onWorkerThread(); });
        while (!h.done()) std::this_thread::yield();
        check(wake.milliseconds() < 500, std::format("sleeping workers wake for new work ({:.3f} ms)", wake.milliseconds()));
    });
    outsider.join();
    check(ranOnWorker, "work from outside is run by a woken worker");
}

}

int main() {
    tasks();
    basics();
    exceptions();
    graphs();
    priorities();
    mainThread();
    parallelLoops();
    services();
    stress();
    JobSystem &engine = JobSystem::engine();
    check(&engine == &JobSystem::engine() && engine.workers() == JobSystem::defaultWorkerCount(), "there is one engine job system");
    return numen::testing::finish("jobs");
}
