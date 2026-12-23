#include "workers.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

namespace numen::light {

namespace {
thread_local bool insideWorker = false;
}

struct Workers::State {
    std::vector<std::thread> threads;
    std::mutex lock;
    std::mutex single;
    std::condition_variable wake;
    std::condition_variable done;
    const Body *body = nullptr;
    std::size_t count = 0;
    std::size_t grain = 1;
    std::atomic<std::size_t> next{0};
    std::size_t busy = 0;
    std::size_t arrived = 0;
    std::uint64_t generation = 0;
    bool stopping = false;

    void work() {
        while (true) {
            std::size_t begin = next.fetch_add(grain);
            if (begin >= count) return;
            (*body)(begin, std::min(begin + grain, count));
        }
    }

    void loop() {
        insideWorker = true;
        std::uint64_t seen = 0;
        while (true) {
            {
                std::unique_lock<std::mutex> guard(lock);
                wake.wait(guard, [&] { return stopping || generation != seen; });
                if (stopping) return;
                seen = generation;
                ++busy;
                ++arrived;
            }
            work();
            {
                std::lock_guard<std::mutex> guard(lock);
                --busy;
            }
            done.notify_all();
        }
    }
};

Workers::Workers(unsigned count) : state_(std::make_unique<State>()) {
    if (count == 0) count = std::max(1u, std::thread::hardware_concurrency());
    for (unsigned i = 1; i < count; ++i) state_->threads.emplace_back([this] { state_->loop(); });
}

Workers::~Workers() {
    {
        std::lock_guard<std::mutex> guard(state_->lock);
        state_->stopping = true;
    }
    state_->wake.notify_all();
    for (auto &thread : state_->threads) thread.join();
}

Workers &Workers::shared() {
    static Workers workers;
    return workers;
}

unsigned Workers::size() const { return static_cast<unsigned>(state_->threads.size()) + 1; }

void Workers::run(std::size_t count, std::size_t grain, const Body &body) {
    if (count == 0) return;
    grain = std::max<std::size_t>(grain, 1);
    if (insideWorker || state_->threads.empty() || count <= grain) {
        for (std::size_t begin = 0; begin < count; begin += grain) body(begin, std::min(begin + grain, count));
        return;
    }
    std::lock_guard<std::mutex> one(state_->single);
    {
        std::lock_guard<std::mutex> guard(state_->lock);
        state_->body = &body;
        state_->count = count;
        state_->grain = grain;
        state_->next = 0;
        state_->arrived = 0;
        ++state_->generation;
    }
    state_->wake.notify_all();
    insideWorker = true;
    state_->work();
    insideWorker = false;
    std::unique_lock<std::mutex> guard(state_->lock);
    state_->done.wait(guard, [&] { return state_->busy == 0 && state_->arrived == state_->threads.size(); });
    state_->body = nullptr;
}

}
