#include "../check.hpp"
#include "ringbuffer.hpp"
#include "slotmap.hpp"
#include "smallvector.hpp"

#include <algorithm>
#include <format>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace {

struct Counted {
    static inline int alive = 0;
    static inline int constructed = 0;
    int value = 0;
    Counted() : value(0) { ++alive, ++constructed; }
    Counted(int v) : value(v) { ++alive, ++constructed; }
    Counted(const Counted &o) : value(o.value) { ++alive, ++constructed; }
    Counted(Counted &&o) noexcept : value(o.value) {
        o.value = -1;
        ++alive, ++constructed;
    }
    Counted &operator=(const Counted &o) = default;
    Counted &operator=(Counted &&o) noexcept {
        value = o.value;
        o.value = -1;
        return *this;
    }
    ~Counted() { --alive; }
    bool operator==(const Counted &o) const { return value == o.value; }
};

void smallVectorBasics() {
    SmallVector<int, 4> v;
    check(v.empty() && v.capacity() == 4 && v.isInline(), "a new small vector is empty and inline");
    for (int i = 0; i < 4; ++i) v.push_back(i);
    check(v.isInline() && v.size() == 4, "four items stay inline");
    v.push_back(4);
    check(!v.isInline() && v.size() == 5 && v.capacity() >= 5, "a fifth item moves to the heap");
    bool order = true;
    for (int i = 0; i < 5; ++i) order = order && v[std::size_t(i)] == i;
    check(order, "items keep their order when moving to the heap");
    v.pop_back();
    v.shrink_to_fit();
    check(v.isInline() && v.size() == 4 && v.back() == 3, "shrink_to_fit returns to inline storage");
    v.insert(v.begin() + 1, 99);
    check(v[1] == 99 && v[2] == 1 && v.size() == 5, "insert in the middle");
    v.erase(v.begin());
    check(v.front() == 99 && v.size() == 4, "erase at the front");
    v.erase(v.begin() + 1, v.begin() + 3);
    check(v.size() == 2 && v[0] == 99 && v[1] == 3, "erase a range");
    v.insert(v.end(), {7, 8, 9});
    check(v.size() == 5 && v.back() == 9, "insert a range at the end");
    std::vector<int> source{1, 2, 3};
    v.insert(v.begin(), source.begin(), source.end());
    check(v.size() == 8 && v[0] == 1 && v[3] == 99, "insert a range at the front");
    v.resize(2);
    check(v.size() == 2, "resize down");
    v.resize(6, 42);
    check(v.size() == 6 && v[5] == 42, "resize up with a value");
    SmallVector<int, 4> w{1, 2, 3};
    SmallVector<int, 4> u{1, 2, 4};
    check(w < u && w != u && w == SmallVector<int, 4>({1, 2, 3}), "comparisons");
    w.push_back(w[0]);
    check(w.back() == 1, "pushing an element of itself");
    for (int i = 0; i < 10; ++i) w.push_back(w[0]);
    check(w.size() == 14 && w.back() == 1, "pushing an element of itself while growing");
    std::reverse(w.begin(), w.end());
    check(w.front() == 1 && w.back() == 1 && w[w.size() - 3] == 3, "works with algorithms");
    SmallVector<std::string, 2> s;
    s.emplace_back(5, 'a');
    s.emplace_back("bee");
    s.emplace_back("sea");
    check(s[0] == "aaaaa" && s[2] == "sea", "emplace builds strings");
    s.clear();
    check(s.empty() && s.capacity() >= 3, "clear keeps the capacity");
}

void smallVectorLifetimes() {
    Counted::alive = 0;
    {
        SmallVector<Counted, 3> v;
        for (int i = 0; i < 10; ++i) v.emplace_back(i);
        check(Counted::alive == 10, "growth does not leak or lose objects");
        SmallVector<Counted, 3> copy = v;
        check(Counted::alive == 20 && copy == v, "a copy holds its own objects");
        SmallVector<Counted, 3> moved = std::move(copy);
        check(Counted::alive == 20 && copy.empty() && moved.size() == 10, "moving a heap vector steals its storage");
        SmallVector<Counted, 3> small{Counted(1), Counted(2)};
        SmallVector<Counted, 3> movedSmall = std::move(small);
        check(movedSmall.size() == 2 && movedSmall[1].value == 2 && small.empty(), "moving an inline vector moves its items");
        moved.erase(moved.begin() + 2, moved.begin() + 5);
        check(moved.size() == 7 && moved[2].value == 5, "erase destroys the removed items");
        moved.insert(moved.begin(), Counted(77));
        check(moved.front().value == 77 && moved.size() == 8, "insert a moved object");
        v.swap(moved);
        check(v.size() == 8 && moved.size() == 10, "swap");
        v = movedSmall;
        check(v.size() == 2, "copy assignment from a smaller vector");
        movedSmall = std::move(v);
        check(movedSmall.size() == 2, "move assignment");
    }
    check(Counted::alive == 0, "every object is destroyed");

    std::mt19937 random(5);
    SmallVector<Counted, 8> fuzz;
    std::vector<int> model;
    bool same = true;
    for (int step = 0; step < 20000; ++step) {
        int op = int(random() % 6);
        if (op <= 1) {
            int value = int(random() % 1000);
            fuzz.emplace_back(value);
            model.push_back(value);
        } else if (op == 2 && !model.empty()) {
            fuzz.pop_back();
            model.pop_back();
        } else if (op == 3) {
            std::size_t at = model.empty() ? 0 : random() % (model.size() + 1);
            int value = int(random() % 1000);
            fuzz.insert(fuzz.begin() + std::ptrdiff_t(at), Counted(value));
            model.insert(model.begin() + std::ptrdiff_t(at), value);
        } else if (op == 4 && !model.empty()) {
            std::size_t at = random() % model.size();
            fuzz.erase(fuzz.begin() + std::ptrdiff_t(at));
            model.erase(model.begin() + std::ptrdiff_t(at));
        } else if (op == 5 && random() % 50 == 0) {
            fuzz.shrink_to_fit();
        }
        if (fuzz.size() != model.size()) same = false;
    }
    for (std::size_t i = 0; same && i < model.size(); ++i) same = fuzz[i].value == model[i];
    check(same, "a small vector matches std::vector over 20000 random steps");
    fuzz.clear();
    check(Counted::alive == 0, "the random steps leave no objects behind");

    SmallVector<std::unique_ptr<int>, 2> owners;
    for (int i = 0; i < 5; ++i) owners.push_back(std::make_unique<int>(i));
    check(*owners[4] == 4, "move-only items");
}

void slotMaps() {
    SlotMap<std::string> map;
    auto a = map.insert("alpha");
    auto b = map.insert("beta");
    auto c = map.emplace(3, 'c');
    check(map.size() == 3 && *map.get(a) == "alpha" && *map.get(c) == "ccc", "insert and get");
    check(map.erase(b) && !map.contains(b) && map.get(b) == nullptr, "erase removes");
    check(!map.erase(b), "a second erase does nothing");
    auto d = map.insert("delta");
    check(d.index == b.index && d.generation != b.generation, "a freed slot is reused with a new generation");
    check(map.get(b) == nullptr && *map.get(d) == "delta", "an old handle cannot reach the new value");
    Handle<std::string> none;
    check(!none && map.get(none) == nullptr, "the default handle is invalid");
    Handle<std::string> wild{999, 1};
    check(map.get(wild) == nullptr, "an out-of-range handle is refused");
    std::vector<std::string> values(map.begin(), map.end());
    std::sort(values.begin(), values.end());
    check(values == std::vector<std::string>{"alpha", "ccc", "delta"}, "dense iteration sees every value");
    int visited = 0;
    map.forEach([&](auto handle, std::string &value) {
        visited += map.get(handle) == &value ? 1 : 0;
    });
    check(visited == 3, "forEach pairs handles with values");
    check(Handle<std::string>::fromBits(d.bits()) == d, "handles pack into 64 bits");
    map.clear();
    check(map.empty() && !map.contains(a) && !map.contains(d), "clear invalidates every handle");

    SlotMap<int> retire;
    auto h = retire.insert(1);
    retire.setGenerationForTesting(h.index, 0xffffffffu);
    Handle<int> last{h.index, 0xffffffffu};
    check(retire.erase(last), "erase at the last generation");
    check(retire.retiredSlots() == 1, "a slot that ran out of generations is retired");
    auto fresh = retire.insert(2);
    check(fresh.index != h.index, "a retired slot is never reused");

    std::mt19937 random(9);
    SlotMap<int> fuzz;
    std::map<std::uint64_t, int> model;
    std::vector<Handle<int>> live;
    std::vector<Handle<int>> dead;
    bool ok = true;
    for (int step = 0; step < 50000; ++step) {
        if (live.empty() || random() % 3 != 0) {
            int value = int(random());
            auto handle = fuzz.insert(value);
            if (model.count(handle.bits())) ok = false;
            model[handle.bits()] = value;
            live.push_back(handle);
        } else {
            std::size_t at = random() % live.size();
            auto handle = live[at];
            live[at] = live.back();
            live.pop_back();
            if (!fuzz.erase(handle)) ok = false;
            dead.push_back(handle);
            model.erase(handle.bits());
        }
    }
    for (auto &[bits, value] : model) {
        const int *found = fuzz.get(Handle<int>::fromBits(bits));
        if (!found || *found != value) ok = false;
    }
    for (auto handle : dead)
        if (fuzz.contains(handle)) ok = false;
    check(ok && fuzz.size() == model.size(), "a slot map matches a model over 50000 random steps");

    HandlePool<struct Tag> pool;
    auto p = pool.allocate();
    auto q = pool.allocate();
    check(pool.alive(p) && pool.alive(q) && pool.size() == 2, "a handle pool hands out live handles");
    check(pool.release(p) && !pool.alive(p) && !pool.release(p), "a released handle is dead");
    auto r = pool.allocate();
    check(r.index == p.index && !pool.alive(p) && pool.alive(r), "a handle pool reuses indices with new generations");
    std::unordered_set<Handle<struct Tag>> set{q, r};
    check(set.size() == 2, "handles can be hashed");
}

void ringBuffers() {
    RingBuffer<int> ring(3);
    check(ring.empty() && ring.capacity() == 3, "a new ring is empty");
    check(ring.push_back(1) && ring.push_back(2) && ring.push_back(3), "fill the ring");
    check(ring.full() && !ring.push_back(4), "a full ring refuses more");
    check(ring.pop_front() == 1 && ring.size() == 2, "pop from the front");
    check(ring.push_back(4) && ring[0] == 2 && ring[2] == 4, "wrap around");
    ring.pushOverwrite(5);
    check(ring.front() == 3 && ring.back() == 5, "overwrite drops the oldest");
    check(ring.pop_back() == 5 && ring.back() == 4, "pop from the back");
    check(ring.push_front(9) && ring.front() == 9 && ring.size() == 3, "push at the front");
    ring.clear();
    check(ring.empty() && !ring.pop_front(), "clear empties the ring");
    RingBuffer<int> zero(0);
    check(zero.capacity() == 1, "a ring holds at least one item");

    Counted::alive = 0;
    {
        RingBuffer<Counted> objects(4);
        for (int i = 0; i < 100; ++i) objects.pushOverwrite(Counted(i));
        check(objects.size() == 4 && objects.front().value == 96, "a ring of objects keeps the newest");
        RingBuffer<Counted> copy = objects;
        check(copy.size() == 4 && copy[3].value == 99, "a ring can be copied");
        RingBuffer<Counted> moved = std::move(copy);
        check(moved.size() == 4, "a ring can be moved");
    }
    check(Counted::alive == 0, "a ring destroys its objects");

    SpscQueue<std::uint64_t> queue(1000);
    check(queue.capacity() >= 1000 && queue.empty(), "a queue has the asked capacity");
    constexpr std::uint64_t kCount = 1'000'000;
    std::uint64_t sum = 0;
    bool inOrder = true;
    std::thread consumer([&] {
        std::uint64_t expected = 0;
        while (expected < kCount) {
            if (auto v = queue.pop()) {
                if (*v != expected) inOrder = false;
                sum += *v;
                ++expected;
            } else {
                std::this_thread::yield();
            }
        }
    });
    for (std::uint64_t i = 0; i < kCount;) {
        if (queue.push(i))
            ++i;
        else
            std::this_thread::yield();
    }
    consumer.join();
    check(inOrder && sum == kCount * (kCount - 1) / 2, "a million items cross threads in order");
    check(queue.empty() && !queue.pop(), "the queue ends empty");
}

}

int main() {
    smallVectorBasics();
    smallVectorLifetimes();
    slotMaps();
    ringBuffers();
    return numen::testing::finish("containers");
}
