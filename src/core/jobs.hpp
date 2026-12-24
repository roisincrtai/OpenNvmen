#pragma once

#include "result.hpp"

#include <algorithm>
#include <atomic>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <stop_token>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace numen {

enum class Priority : std::uint8_t { High, Normal, Low };
constexpr int kPriorityCount = 3;

class Task {
public:
    Task() noexcept = default;

    template <class F>
        requires(!std::is_same_v<std::decay_t<F>, Task> && std::is_invocable_r_v<void, std::decay_t<F> &>)
    Task(F &&function) {
        using D = std::decay_t<F>;
        if constexpr (sizeof(D) <= kInline && alignof(D) <= alignof(std::max_align_t) &&
                      std::is_nothrow_move_constructible_v<D>) {
            ::new (static_cast<void *>(storage_)) D(std::forward<F>(function));
            ops_ = &kInlineOps<D>;
        } else {
            ::new (static_cast<void *>(storage_)) D *(new D(std::forward<F>(function)));
            ops_ = &kHeapOps<D>;
        }
    }

    Task(Task &&other) noexcept : ops_(other.ops_) {
        if (ops_) {
            ops_->move(storage_, other.storage_);
            other.ops_ = nullptr;
        }
    }
    Task &operator=(Task &&other) noexcept {
        if (this != &other) {
            reset();
            ops_ = other.ops_;
            if (ops_) {
                ops_->move(storage_, other.storage_);
                other.ops_ = nullptr;
            }
        }
        return *this;
    }
    Task(const Task &) = delete;
    Task &operator=(const Task &) = delete;
    ~Task() { reset(); }

    void operator()() { ops_->invoke(storage_); }
    explicit operator bool() const noexcept { return ops_ != nullptr; }
    bool storedInline() const noexcept { return ops_ && ops_->inlined; }

    void reset() noexcept {
        if (ops_) {
            ops_->destroy(storage_);
            ops_ = nullptr;
        }
    }

    static constexpr std::size_t kInline = 48;

private:
    struct Ops {
        void (*invoke)(void *);
        void (*move)(void *destination, void *source) noexcept;
        void (*destroy)(void *) noexcept;
        bool inlined;
    };

    template <class D>
    static constexpr Ops kInlineOps{
        [](void *p) { (*std::launder(static_cast<D *>(p)))(); },
        [](void *destination, void *source) noexcept {
            D *from = std::launder(static_cast<D *>(source));
            ::new (destination) D(std::move(*from));
            from->~D();
        },
        [](void *p) noexcept { std::launder(static_cast<D *>(p))->~D(); },
        true,
    };

    template <class D>
    static constexpr Ops kHeapOps{
        [](void *p) { (**std::launder(static_cast<D **>(p)))(); },
        [](void *destination, void *source) noexcept {
            ::new (destination) D *(*std::launder(static_cast<D **>(source)));
        },
        [](void *p) noexcept { delete *std::launder(static_cast<D **>(p)); },
        false,
    };

    alignas(std::max_align_t) std::byte storage_[kInline];
    const Ops *ops_ = nullptr;
};

class JobSystem;
struct JobGroupAccess;

class JobGroup {
public:
    JobGroup() = default;
    ~JobGroup();
    JobGroup(const JobGroup &) = delete;
    JobGroup &operator=(const JobGroup &) = delete;

    bool done() const { return pending_.load(std::memory_order_acquire) == 0; }
    std::int64_t pending() const { return pending_.load(std::memory_order_acquire); }
    bool failed() const;

private:
    friend class JobSystem;
    friend struct JobGroupAccess;
    void fail(std::exception_ptr error);
    std::exception_ptr takeError();

    std::atomic<std::int64_t> pending_{0};
    std::atomic<JobSystem *> system_{nullptr};
    mutable std::mutex errorMutex_;
    std::exception_ptr error_;
    std::atomic<bool> failed_{false};
};

class JobHandle {
public:
    JobHandle() = default;
    bool valid() const { return group_ != nullptr; }
    bool done() const { return !group_ || group_->done(); }

private:
    friend class JobSystem;
    explicit JobHandle(std::shared_ptr<JobGroup> group) : group_(std::move(group)) {}
    std::shared_ptr<JobGroup> group_;
};

class TaskGraph {
public:
    using Id = std::uint32_t;

    Id add(Task task, Priority priority = Priority::Normal, std::string name = {});
    bool precede(Id before, Id after);
    std::size_t size() const { return nodes_.size(); }
    bool empty() const { return nodes_.empty(); }
    bool hasCycle() const;
    const std::string &name(Id id) const { return nodes_[id].name; }

private:
    friend class JobSystem;
    struct Node {
        Task task;
        Priority priority = Priority::Normal;
        std::string name;
        std::vector<Id> next;
        std::uint32_t inputs = 0;
    };
    std::vector<Node> nodes_;
};

struct JobOptions {
    int workers = -1;
    std::size_t queueCapacity = 1024;
    std::string name = "numen";
};

struct JobStats {
    std::uint64_t executed = 0;
    std::uint64_t stolen = 0;
    std::uint64_t sleeps = 0;
    std::uint64_t mainTasks = 0;
    std::vector<std::uint64_t> executedBy;
};

class JobSystem {
public:
    explicit JobSystem(JobOptions options = {});
    ~JobSystem();
    JobSystem(const JobSystem &) = delete;
    JobSystem &operator=(const JobSystem &) = delete;

    static JobSystem &engine();
    static int defaultWorkerCount();

    int workers() const;
    int participants() const;
    int currentParticipant() const;
    bool onMainThread() const;
    bool onWorkerThread() const;

    void submit(Task task, Priority priority = Priority::Normal);
    void submit(JobGroup &group, Task task, Priority priority = Priority::Normal);
    JobHandle async(Task task, Priority priority = Priority::Normal);
    Result<JobHandle> run(TaskGraph graph);

    void wait(JobGroup &group);
    void wait(const JobHandle &handle);
    void waitIdle();
    bool runOne();

    void runOnMain(Task task);
    std::size_t pumpMain(std::size_t limit = std::size_t(-1));
    std::size_t mainQueued() const;

    void service(std::string name, std::function<void(std::stop_token)> body);
    std::size_t services() const;

    JobStats stats() const;
    std::int64_t outstanding() const;

    template <class Body>
        requires std::invocable<Body &, std::size_t, std::size_t>
    void parallelFor(std::size_t begin, std::size_t end, std::size_t grain, Body &&body,
                     Priority priority = Priority::Normal) {
        if (end <= begin) return;
        std::size_t count = end - begin;
        if (grain == 0) grain = std::max<std::size_t>(1, count / (std::size_t(participants()) * 4));
        std::size_t chunks = (count + grain - 1) / grain;
        if (chunks <= 1) {
            body(begin, end);
            return;
        }
        JobGroup group;
        auto *target = &body;
        for (std::size_t c = 1; c < chunks; ++c) {
            std::size_t first = begin + c * grain;
            std::size_t last = std::min(end, first + grain);
            submit(group, [target, first, last] { (*target)(first, last); }, priority);
        }
        std::exception_ptr inlineError;
        try {
            body(begin, std::min(end, begin + grain));
        } catch (...) {
            inlineError = std::current_exception();
        }
        wait(group);
        if (inlineError) std::rethrow_exception(inlineError);
    }

    template <class Body>
        requires std::invocable<Body &, std::size_t>
    void parallelForEach(std::size_t begin, std::size_t end, Body &&body, std::size_t grain = 0,
                         Priority priority = Priority::Normal) {
        parallelFor(begin, end, grain, [&body](std::size_t first, std::size_t last) {
            for (std::size_t i = first; i < last; ++i) body(i);
        }, priority);
    }

    struct State;

private:
    std::unique_ptr<State> state_;
};

}
