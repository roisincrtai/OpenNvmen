#include "jobs.hpp"

#include "log.hpp"

#include <array>
#include <deque>
#include <format>
#include <pthread.h>

namespace numen {

namespace {

struct Job {
    Task task;
    JobGroup *group = nullptr;
    std::shared_ptr<void> keep;
    Priority priority = Priority::Normal;
    bool tracked = false;
};

class Ring {
public:
    explicit Ring(std::int64_t capacity) : mask_(capacity - 1), slots_(new std::atomic<Job *>[std::size_t(capacity)]) {}
    std::int64_t capacity() const { return mask_ + 1; }
    void put(std::int64_t index, Job *job) { slots_[std::size_t(index & mask_)].store(job, std::memory_order_relaxed); }
    Job *get(std::int64_t index) const { return slots_[std::size_t(index & mask_)].load(std::memory_order_relaxed); }

private:
    std::int64_t mask_;
    std::unique_ptr<std::atomic<Job *>[]> slots_;
};

class WorkDeque {
public:
    explicit WorkDeque(std::size_t capacity) {
        std::int64_t size = 16;
        while (size < std::int64_t(capacity)) size <<= 1;
        ring_.store(new Ring(size), std::memory_order_relaxed);
    }
    ~WorkDeque() {
        delete ring_.load(std::memory_order_relaxed);
        for (auto *old : retired_) delete old;
    }

    void push(Job *job) {
        std::int64_t b = bottom_.load(std::memory_order_relaxed);
        std::int64_t t = top_.load(std::memory_order_acquire);
        Ring *ring = ring_.load(std::memory_order_relaxed);
        if (b - t >= ring->capacity()) ring = grow(ring, t, b);
        ring->put(b, job);
        bottom_.store(b + 1, std::memory_order_seq_cst);
    }

    Job *pop() {
        std::int64_t b = bottom_.load(std::memory_order_relaxed) - 1;
        Ring *ring = ring_.load(std::memory_order_relaxed);
        bottom_.store(b, std::memory_order_seq_cst);
        std::int64_t t = top_.load(std::memory_order_seq_cst);
        if (t <= b) {
            Job *job = ring->get(b);
            if (t == b) {
                if (!top_.compare_exchange_strong(t, t + 1, std::memory_order_seq_cst, std::memory_order_relaxed))
                    job = nullptr;
                bottom_.store(b + 1, std::memory_order_relaxed);
            }
            return job;
        }
        bottom_.store(b + 1, std::memory_order_relaxed);
        return nullptr;
    }

    Job *steal() {
        std::int64_t t = top_.load(std::memory_order_seq_cst);
        std::int64_t b = bottom_.load(std::memory_order_seq_cst);
        if (t >= b) return nullptr;
        Ring *ring = ring_.load(std::memory_order_seq_cst);
        Job *job = ring->get(t);
        if (!top_.compare_exchange_strong(t, t + 1, std::memory_order_seq_cst, std::memory_order_relaxed)) return nullptr;
        return job;
    }

    bool empty() const { return top_.load(std::memory_order_seq_cst) >= bottom_.load(std::memory_order_seq_cst); }

private:
    Ring *grow(Ring *old, std::int64_t t, std::int64_t b) {
        auto *fresh = new Ring(old->capacity() * 2);
        for (std::int64_t i = t; i < b; ++i) fresh->put(i, old->get(i));
        retired_.push_back(old);
        ring_.store(fresh, std::memory_order_seq_cst);
        return fresh;
    }

    alignas(64) std::atomic<std::int64_t> top_{0};
    alignas(64) std::atomic<std::int64_t> bottom_{0};
    std::atomic<Ring *> ring_{nullptr};
    std::vector<Ring *> retired_;
};

struct alignas(64) Participant {
    explicit Participant(std::size_t capacity) : queues{WorkDeque(capacity), WorkDeque(capacity), WorkDeque(capacity)} {}
    std::array<WorkDeque, kPriorityCount> queues;
    std::atomic<std::uint64_t> executed{0};
    std::atomic<std::uint64_t> stolen{0};
    std::atomic<std::uint64_t> sleeps{0};
    std::uint64_t random = 0;
};

struct Injection {
    std::mutex mutex;
    std::deque<Job *> jobs;
    std::atomic<std::size_t> count{0};
};

void nameThread(const std::string &name) {
#if defined(__APPLE__)
    pthread_setname_np(name.substr(0, 63).c_str());
#elif defined(__linux__)
    pthread_setname_np(pthread_self(), name.substr(0, 15).c_str());
#else
    (void)name;
#endif
}

thread_local const JobSystem *tlsSystem = nullptr;
thread_local int tlsIndex = -1;

constexpr int kSpins = 128;

}

struct JobSystem::State {
    JobOptions options;
    std::thread::id mainThread;
    std::vector<std::unique_ptr<Participant>> participants;
    std::array<Injection, kPriorityCount> injection;
    std::vector<std::thread> threads;
    alignas(64) std::atomic<std::uint32_t> epoch{0};
    alignas(64) std::atomic<int> sleepers{0};
    alignas(64) std::atomic<std::int64_t> outstanding{0};
    std::atomic<bool> stopping{false};
    JobGroup detached;

    mutable std::mutex mainMutex;
    std::deque<Task> mainQueue;
    std::atomic<std::size_t> mainCount{0};
    std::atomic<std::uint64_t> mainRun{0};

    mutable std::mutex servicesMutex;
    std::vector<std::jthread> services;
};

namespace {

struct Access {
    static int participant(const JobSystem &system, const JobSystem::State &state) {
        if (tlsSystem == &system) return tlsIndex;
        if (std::this_thread::get_id() == state.mainThread) return 0;
        return -1;
    }
};

void wakeOne(JobSystem::State &state) {
    if (state.sleepers.load(std::memory_order_seq_cst) > 0) {
        state.epoch.fetch_add(1, std::memory_order_seq_cst);
        state.epoch.notify_one();
    }
}

void wakeAll(JobSystem::State &state) {
    if (state.sleepers.load(std::memory_order_seq_cst) > 0) {
        state.epoch.fetch_add(1, std::memory_order_seq_cst);
        state.epoch.notify_all();
    }
}

void push(JobSystem::State &state, int self, Job *job) {
    auto level = std::size_t(job->priority);
    if (self >= 0) {
        state.participants[std::size_t(self)]->queues[level].push(job);
    } else {
        auto &injection = state.injection[level];
        std::lock_guard lock(injection.mutex);
        injection.jobs.push_back(job);
        injection.count.fetch_add(1, std::memory_order_seq_cst);
    }
    wakeOne(state);
}

Job *popInjection(JobSystem::State &state, std::size_t level) {
    auto &injection = state.injection[level];
    if (injection.count.load(std::memory_order_seq_cst) == 0) return nullptr;
    std::lock_guard lock(injection.mutex);
    if (injection.jobs.empty()) return nullptr;
    Job *job = injection.jobs.front();
    injection.jobs.pop_front();
    injection.count.fetch_sub(1, std::memory_order_seq_cst);
    return job;
}

std::uint64_t nextRandom(std::uint64_t &seed) {
    seed ^= seed << 13;
    seed ^= seed >> 7;
    seed ^= seed << 17;
    return seed;
}

Job *find(JobSystem::State &state, int self, bool &stolen) {
    std::size_t count = state.participants.size();
    std::uint64_t local = 0x9e3779b97f4a7c15ull ^ std::uint64_t(reinterpret_cast<std::uintptr_t>(&local));
    std::uint64_t &seed = self >= 0 ? state.participants[std::size_t(self)]->random : local;
    if (seed == 0) seed = 0x2545f4914f6cdd1dull + std::uint64_t(self + 1) * 0x9e3779b97f4a7c15ull;
    for (std::size_t level = 0; level < std::size_t(kPriorityCount); ++level) {
        if (self >= 0) {
            if (Job *job = state.participants[std::size_t(self)]->queues[level].pop()) {
                stolen = false;
                return job;
            }
        }
        if (Job *job = popInjection(state, level)) {
            stolen = false;
            return job;
        }
        std::size_t start = std::size_t(nextRandom(seed) % count);
        for (std::size_t k = 0; k < count; ++k) {
            std::size_t victim = (start + k) % count;
            if (int(victim) == self) continue;
            if (Job *job = state.participants[victim]->queues[level].steal()) {
                stolen = true;
                return job;
            }
        }
    }
    return nullptr;
}

bool anyWork(const JobSystem::State &state) {
    for (auto &participant : state.participants)
        for (auto &queue : participant->queues)
            if (!queue.empty()) return true;
    for (auto &injection : state.injection)
        if (injection.count.load(std::memory_order_seq_cst) != 0) return true;
    return false;
}

void finishGroup(JobSystem::State &state, std::atomic<std::int64_t> &pending) {
    if (pending.fetch_sub(1, std::memory_order_seq_cst) == 1) wakeAll(state);
}

}

struct JobGroupAccess {
    static std::atomic<std::int64_t> &pending(JobGroup &group) { return group.pending_; }
    static void fail(JobGroup &group, std::exception_ptr error) { group.fail(std::move(error)); }
    static std::atomic<JobSystem *> &system(JobGroup &group) { return group.system_; }
};

namespace {

void execute(JobSystem::State &state, int self, Job *job, bool stolen) {
    try {
        job->task();
    } catch (...) {
        if (job->group == &state.detached) {
            try {
                throw;
            } catch (const std::exception &e) {
                logError("jobs", "a job ended with an exception: {}", e.what());
            } catch (...) {
                logError("jobs", "a job ended with an exception");
            }
        } else if (job->group) {
            JobGroupAccess::fail(*job->group, std::current_exception());
        }
    }
    JobGroup *group = job->group;
    std::shared_ptr<void> keep = std::move(job->keep);
    bool tracked = job->tracked;
    delete job;
    if (self >= 0) {
        auto &participant = *state.participants[std::size_t(self)];
        participant.executed.fetch_add(1, std::memory_order_relaxed);
        if (stolen) participant.stolen.fetch_add(1, std::memory_order_relaxed);
    }
    if (group) finishGroup(state, JobGroupAccess::pending(*group));
    keep.reset();
    if (tracked && state.outstanding.fetch_sub(1, std::memory_order_seq_cst) == 1) wakeAll(state);
}

bool runOneJob(JobSystem::State &state, int self) {
    bool stolen = false;
    Job *job = find(state, self, stolen);
    if (!job) return false;
    execute(state, self, job, stolen);
    return true;
}

bool runOneMain(JobSystem::State &state) {
    if (state.mainCount.load(std::memory_order_seq_cst) == 0) return false;
    Task task;
    {
        std::lock_guard lock(state.mainMutex);
        if (state.mainQueue.empty()) return false;
        task = std::move(state.mainQueue.front());
        state.mainQueue.pop_front();
        state.mainCount.fetch_sub(1, std::memory_order_seq_cst);
    }
    try {
        task();
    } catch (const std::exception &e) {
        logError("jobs", "a main-thread task ended with an exception: {}", e.what());
    } catch (...) {
        logError("jobs", "a main-thread task ended with an exception");
    }
    state.mainRun.fetch_add(1, std::memory_order_relaxed);
    return true;
}

template <class Done>
void helpUntil(JobSystem::State &state, int self, bool main, Done done) {
    int idle = 0;
    while (!done()) {
        if (main && runOneMain(state)) {
            idle = 0;
            continue;
        }
        if (runOneJob(state, self)) {
            idle = 0;
            continue;
        }
        if (++idle < kSpins) {
            if (idle > kSpins / 2) std::this_thread::yield();
            continue;
        }
        std::uint32_t seen = state.epoch.load(std::memory_order_seq_cst);
        state.sleepers.fetch_add(1, std::memory_order_seq_cst);
        if (!done() && !anyWork(state) && !(main && state.mainCount.load(std::memory_order_seq_cst) != 0)) {
            if (self >= 0) state.participants[std::size_t(self)]->sleeps.fetch_add(1, std::memory_order_relaxed);
            state.epoch.wait(seen, std::memory_order_seq_cst);
        }
        state.sleepers.fetch_sub(1, std::memory_order_seq_cst);
        idle = 0;
    }
}

void workerLoop(JobSystem *system, JobSystem::State *state, int index) {
    tlsSystem = system;
    tlsIndex = index;
    nameThread(std::format("{}-worker-{}", state->options.name, index));
    helpUntil(*state, index, false, [state] { return state->stopping.load(std::memory_order_seq_cst); });
    tlsSystem = nullptr;
    tlsIndex = -1;
}

}

JobGroup::~JobGroup() {
    if (pending_.load(std::memory_order_acquire) != 0) {
        if (JobSystem *system = system_.load(std::memory_order_acquire)) {
            try {
                system->wait(*this);
            } catch (...) {
            }
        }
    }
}

bool JobGroup::failed() const { return failed_.load(std::memory_order_acquire); }

void JobGroup::fail(std::exception_ptr error) {
    std::lock_guard lock(errorMutex_);
    if (!error_) error_ = std::move(error);
    failed_.store(true, std::memory_order_release);
}

std::exception_ptr JobGroup::takeError() {
    std::lock_guard lock(errorMutex_);
    std::exception_ptr error = std::move(error_);
    error_ = nullptr;
    failed_.store(false, std::memory_order_release);
    return error;
}

TaskGraph::Id TaskGraph::add(Task task, Priority priority, std::string name) {
    Node node;
    node.task = std::move(task);
    node.priority = priority;
    node.name = std::move(name);
    nodes_.push_back(std::move(node));
    return Id(nodes_.size() - 1);
}

bool TaskGraph::precede(Id before, Id after) {
    if (before >= nodes_.size() || after >= nodes_.size()) return false;
    nodes_[before].next.push_back(after);
    ++nodes_[after].inputs;
    return true;
}

bool TaskGraph::hasCycle() const {
    std::vector<std::uint32_t> inputs(nodes_.size());
    std::vector<Id> ready;
    for (Id i = 0; i < nodes_.size(); ++i) {
        inputs[i] = nodes_[i].inputs;
        if (inputs[i] == 0) ready.push_back(i);
    }
    std::size_t visited = 0;
    while (!ready.empty()) {
        Id id = ready.back();
        ready.pop_back();
        ++visited;
        for (Id next : nodes_[id].next)
            if (--inputs[next] == 0) ready.push_back(next);
    }
    return visited != nodes_.size();
}

int JobSystem::defaultWorkerCount() {
    unsigned cores = std::thread::hardware_concurrency();
    return cores > 1 ? int(cores) - 1 : 1;
}

JobSystem::JobSystem(JobOptions options) : state_(std::make_unique<State>()) {
    auto &state = *state_;
    state.options = std::move(options);
    if (state.options.workers < 0) state.options.workers = defaultWorkerCount();
    state.mainThread = std::this_thread::get_id();
    JobGroupAccess::system(state.detached).store(this, std::memory_order_release);
    int count = state.options.workers + 1;
    for (int i = 0; i < count; ++i) state.participants.push_back(std::make_unique<Participant>(state.options.queueCapacity));
    for (int i = 1; i < count; ++i) state.threads.emplace_back(workerLoop, this, state_.get(), i);
}

JobSystem::~JobSystem() {
    auto &state = *state_;
    {
        std::lock_guard lock(state.servicesMutex);
        for (auto &service : state.services) service.request_stop();
    }
    for (auto &service : state.services)
        if (service.joinable()) service.join();
    int self = currentParticipant();
    bool main = onMainThread();
    helpUntil(state, self, main, [&state] {
        return state.outstanding.load(std::memory_order_seq_cst) == 0 && !anyWork(state);
    });
    if (main)
        while (runOneMain(state)) {
        }
    state.stopping.store(true, std::memory_order_seq_cst);
    state.epoch.fetch_add(1, std::memory_order_seq_cst);
    state.epoch.notify_all();
    for (auto &thread : state.threads) thread.join();
    while (runOneJob(state, self) || (main && runOneMain(state))) {
    }
    JobGroupAccess::system(state.detached).store(nullptr, std::memory_order_release);
}

JobSystem &JobSystem::engine() {
    static JobSystem system(JobOptions{-1, 1024, "numen"});
    return system;
}

int JobSystem::workers() const { return state_->options.workers; }

int JobSystem::participants() const { return int(state_->participants.size()); }

int JobSystem::currentParticipant() const { return Access::participant(*this, *state_); }

bool JobSystem::onMainThread() const { return std::this_thread::get_id() == state_->mainThread; }

bool JobSystem::onWorkerThread() const { return tlsSystem == this && tlsIndex > 0; }

void JobSystem::submit(Task task, Priority priority) { submit(state_->detached, std::move(task), priority); }

void JobSystem::submit(JobGroup &group, Task task, Priority priority) {
    auto &state = *state_;
    auto *job = new Job;
    job->task = std::move(task);
    job->group = &group;
    job->priority = priority;
    JobGroupAccess::system(group).store(this, std::memory_order_relaxed);
    JobGroupAccess::pending(group).fetch_add(1, std::memory_order_relaxed);
    if (&group == &state.detached) {
        job->tracked = true;
        state.outstanding.fetch_add(1, std::memory_order_relaxed);
    }
    push(state, currentParticipant(), job);
}

JobHandle JobSystem::async(Task task, Priority priority) {
    auto group = std::make_shared<JobGroup>();
    auto &state = *state_;
    auto *job = new Job;
    job->task = std::move(task);
    job->group = group.get();
    job->keep = group;
    job->priority = priority;
    job->tracked = true;
    JobGroupAccess::system(*group).store(this, std::memory_order_relaxed);
    JobGroupAccess::pending(*group).fetch_add(1, std::memory_order_relaxed);
    state.outstanding.fetch_add(1, std::memory_order_relaxed);
    push(state, currentParticipant(), job);
    return JobHandle(std::move(group));
}

namespace {

struct GraphRun {
    std::vector<Task> tasks;
    std::vector<Priority> priorities;
    std::vector<std::vector<TaskGraph::Id>> next;
    std::unique_ptr<std::atomic<std::uint32_t>[]> remaining;
    std::shared_ptr<JobGroup> group;
    std::atomic<bool> failed{false};
};

}

struct GraphLauncher {
    static void launch(JobSystem &system, JobSystem::State &state, std::shared_ptr<GraphRun> run, TaskGraph::Id id) {
        auto *job = new Job;
        job->priority = run->priorities[id];
        job->group = run->group.get();
        job->keep = run->group;
        job->tracked = true;
        JobSystem *owner = &system;
        JobSystem::State *shared = &state;
        job->task = [run = std::move(run), owner, shared, id] {
            if (!run->failed.load(std::memory_order_acquire)) {
                try {
                    run->tasks[id]();
                } catch (...) {
                    run->failed.store(true, std::memory_order_release);
                    JobGroupAccess::fail(*run->group, std::current_exception());
                }
            }
            run->tasks[id].reset();
            for (TaskGraph::Id next : run->next[id])
                if (run->remaining[next].fetch_sub(1, std::memory_order_acq_rel) == 1) launch(*owner, *shared, run, next);
        };
        state.outstanding.fetch_add(1, std::memory_order_relaxed);
        push(state, system.currentParticipant(), job);
    }
};

Result<JobHandle> JobSystem::run(TaskGraph graph) {
    if (graph.hasCycle()) return Error(Errc::Invalid, "the task graph has a cycle");
    auto run = std::make_shared<GraphRun>();
    std::size_t count = graph.nodes_.size();
    run->group = std::make_shared<JobGroup>();
    if (count == 0) return JobHandle(run->group);
    run->remaining = std::make_unique<std::atomic<std::uint32_t>[]>(count);
    for (std::size_t i = 0; i < count; ++i) {
        auto &node = graph.nodes_[i];
        run->tasks.push_back(std::move(node.task));
        run->priorities.push_back(node.priority);
        run->next.push_back(std::move(node.next));
        run->remaining[i].store(node.inputs, std::memory_order_relaxed);
    }
    JobGroupAccess::system(*run->group).store(this, std::memory_order_relaxed);
    JobGroupAccess::pending(*run->group).fetch_add(std::int64_t(count), std::memory_order_relaxed);
    for (std::size_t i = 0; i < count; ++i)
        if (graph.nodes_[i].inputs == 0) GraphLauncher::launch(*this, *state_, run, TaskGraph::Id(i));
    return JobHandle(run->group);
}

void JobSystem::wait(JobGroup &group) {
    auto &state = *state_;
    int self = currentParticipant();
    bool main = onMainThread();
    auto &pending = JobGroupAccess::pending(group);
    helpUntil(state, self, main, [&pending] { return pending.load(std::memory_order_seq_cst) == 0; });
    if (group.failed()) {
        if (std::exception_ptr error = group.takeError()) std::rethrow_exception(error);
    }
}

void JobSystem::wait(const JobHandle &handle) {
    if (handle.group_) wait(*handle.group_);
}

void JobSystem::waitIdle() {
    auto &state = *state_;
    int self = currentParticipant();
    bool main = onMainThread();
    helpUntil(state, self, main, [&state] { return state.outstanding.load(std::memory_order_seq_cst) == 0; });
}

bool JobSystem::runOne() {
    auto &state = *state_;
    if (onMainThread() && runOneMain(state)) return true;
    return runOneJob(state, currentParticipant());
}

void JobSystem::runOnMain(Task task) {
    auto &state = *state_;
    {
        std::lock_guard lock(state.mainMutex);
        state.mainQueue.push_back(std::move(task));
        state.mainCount.fetch_add(1, std::memory_order_seq_cst);
    }
    wakeAll(state);
}

std::size_t JobSystem::pumpMain(std::size_t limit) {
    if (!onMainThread()) return 0;
    std::size_t done = 0;
    while (done < limit && runOneMain(*state_)) ++done;
    return done;
}

std::size_t JobSystem::mainQueued() const { return state_->mainCount.load(std::memory_order_acquire); }

void JobSystem::service(std::string name, std::function<void(std::stop_token)> body) {
    auto &state = *state_;
    std::lock_guard lock(state.servicesMutex);
    std::string threadName = std::format("{}-{}", state.options.name, name);
    state.services.emplace_back([threadName, body = std::move(body)](std::stop_token token) {
        nameThread(threadName);
        try {
            body(token);
        } catch (const std::exception &e) {
            logError("jobs", "the service {} ended with an exception: {}", threadName, e.what());
        } catch (...) {
            logError("jobs", "the service {} ended with an exception", threadName);
        }
    });
}

std::size_t JobSystem::services() const {
    std::lock_guard lock(state_->servicesMutex);
    return state_->services.size();
}

JobStats JobSystem::stats() const {
    JobStats stats;
    for (auto &participant : state_->participants) {
        std::uint64_t executed = participant->executed.load(std::memory_order_relaxed);
        stats.executed += executed;
        stats.executedBy.push_back(executed);
        stats.stolen += participant->stolen.load(std::memory_order_relaxed);
        stats.sleeps += participant->sleeps.load(std::memory_order_relaxed);
    }
    stats.mainTasks = state_->mainRun.load(std::memory_order_relaxed);
    return stats;
}

std::int64_t JobSystem::outstanding() const { return state_->outstanding.load(std::memory_order_acquire); }

}
