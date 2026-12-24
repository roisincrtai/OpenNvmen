#pragma once

#include "scene/entity.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace numen::scene {

namespace detail {

std::size_t nextComponentId();

}

template <class T> std::size_t componentId() {
    static const std::size_t id = detail::nextComponentId();
    return id;
}

class SparseSet {
public:
    static constexpr std::uint32_t kPageSize = 4096;
    static constexpr std::uint32_t kAbsent = 0xffffffffu;

    virtual ~SparseSet() = default;

    bool contains(std::uint32_t index) const { return slot(index) != kAbsent; }
    std::uint32_t slot(std::uint32_t index) const {
        std::size_t page = index / kPageSize;
        if (page >= pages.size() || !pages[page]) return kAbsent;
        return (*pages[page])[index % kPageSize];
    }
    std::size_t size() const { return dense.size(); }
    bool empty() const { return dense.empty(); }
    const std::vector<Entity> &entities() const { return dense; }

    virtual void erase(std::uint32_t index) = 0;
    virtual void clear() = 0;

protected:
    std::uint32_t &sparse(std::uint32_t index) {
        std::size_t page = index / kPageSize;
        if (page >= pages.size()) pages.resize(page + 1);
        if (!pages[page]) {
            pages[page] = std::make_unique<std::array<std::uint32_t, kPageSize>>();
            pages[page]->fill(kAbsent);
        }
        return (*pages[page])[index % kPageSize];
    }

    std::vector<Entity> dense;
    std::vector<std::unique_ptr<std::array<std::uint32_t, kPageSize>>> pages;
};

template <class T> class Pool final : public SparseSet {
public:
    template <class... A> T &emplace(Entity e, A &&...arguments) {
        std::uint32_t &s = sparse(e.index);
        if (s != kAbsent) {
            data[s] = T{std::forward<A>(arguments)...};
            dense[s] = e;
            return data[s];
        }
        s = static_cast<std::uint32_t>(dense.size());
        dense.push_back(e);
        data.push_back(T{std::forward<A>(arguments)...});
        return data.back();
    }

    void erase(std::uint32_t index) override {
        std::uint32_t s = slot(index);
        if (s == kAbsent) return;
        std::uint32_t last = static_cast<std::uint32_t>(dense.size() - 1);
        if (s != last) {
            dense[s] = dense[last];
            data[s] = std::move(data[last]);
            sparse(dense[s].index) = s;
        }
        dense.pop_back();
        data.pop_back();
        sparse(index) = kAbsent;
    }

    void clear() override {
        dense.clear();
        data.clear();
        pages.clear();
    }

    T *find(std::uint32_t index) {
        std::uint32_t s = slot(index);
        return s == kAbsent ? nullptr : &data[s];
    }
    const T *find(std::uint32_t index) const {
        std::uint32_t s = slot(index);
        return s == kAbsent ? nullptr : &data[s];
    }
    T &at(std::uint32_t denseSlot) { return data[denseSlot]; }
    std::vector<T> &values() { return data; }
    const std::vector<T> &values() const { return data; }

private:
    std::vector<T> data;
};

template <class... T> struct Without {};

class Registry {
public:
    Entity create();
    void destroy(Entity e);
    bool alive(Entity e) const {
        return e.index < slots.size() && slots[e.index].alive && slots[e.index].generation == e.generation;
    }
    std::size_t size() const { return living; }
    std::size_t capacity() const { return slots.size(); }
    std::vector<Entity> entities() const;
    void clear();

    template <class T, class... A> T &add(Entity e, A &&...arguments) {
        return pool<T>().emplace(e, std::forward<A>(arguments)...);
    }
    template <class T> void remove(Entity e) {
        if (Pool<T> *p = findPool<T>(); p && alive(e)) p->erase(e.index);
    }
    template <class T> T *get(Entity e) {
        Pool<T> *p = findPool<T>();
        return p && alive(e) ? p->find(e.index) : nullptr;
    }
    template <class T> const T *get(Entity e) const {
        const Pool<T> *p = findPool<T>();
        return p && alive(e) ? p->find(e.index) : nullptr;
    }
    template <class T> bool has(Entity e) const { return get<T>(e) != nullptr; }
    template <class T> std::size_t count() const {
        const Pool<T> *p = findPool<T>();
        return p ? p->size() : 0;
    }

    template <class T> Pool<T> &pool() {
        std::size_t id = componentId<T>();
        if (id >= pools.size()) pools.resize(id + 1);
        if (!pools[id]) pools[id] = std::make_unique<Pool<T>>();
        return static_cast<Pool<T> &>(*pools[id]);
    }
    template <class T> Pool<T> *findPool() {
        std::size_t id = componentId<T>();
        return id < pools.size() ? static_cast<Pool<T> *>(pools[id].get()) : nullptr;
    }
    template <class T> const Pool<T> *findPool() const {
        std::size_t id = componentId<T>();
        return id < pools.size() ? static_cast<const Pool<T> *>(pools[id].get()) : nullptr;
    }

    template <class... T, class F> void each(F &&visit) { each<T...>(Without<>{}, std::forward<F>(visit)); }

    template <class... T, class... U, class F> void each(Without<U...>, F &&visit) {
        static_assert(sizeof...(T) > 0, "a query names at least one component");
        std::tuple<Pool<T> *...> included{findPool<T>()...};
        bool missing = false;
        std::apply([&](auto *...p) { missing = ((p == nullptr) || ...); }, included);
        if (missing) return;
        std::array<const SparseSet *, sizeof...(U)> excluded{findPool<U>()...};
        const SparseSet *smallest = nullptr;
        std::apply(
            [&](auto *...p) {
                ((smallest = (smallest == nullptr || p->size() < smallest->size()) ? p : smallest), ...);
            },
            included);
        const std::vector<Entity> &driver = smallest->entities();
        for (std::size_t i = driver.size(); i-- > 0;) {
            if (i >= driver.size()) continue;
            Entity e = driver[i];
            bool skip = false;
            for (const SparseSet *x : excluded)
                if (x && x->contains(e.index)) skip = true;
            if (skip) continue;
            std::apply(
                [&](auto *...p) {
                    if ((p->contains(e.index) && ...)) visit(e, *p->find(e.index)...);
                },
                included);
        }
    }

    template <class... T, class... U> std::vector<Entity> select(Without<U...> without = {}) {
        std::vector<Entity> found;
        each<T...>(without, [&](Entity e, T &...) { found.push_back(e); });
        std::reverse(found.begin(), found.end());
        return found;
    }

private:
    struct Slot {
        std::uint32_t generation = 0;
        bool alive = false;
    };

    std::vector<Slot> slots;
    std::vector<std::uint32_t> freeList;
    std::vector<std::unique_ptr<SparseSet>> pools;
    std::size_t living = 0;
};

}
