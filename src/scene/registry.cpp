#include "scene/registry.hpp"

namespace numen::scene {

std::size_t detail::nextComponentId() {
    static std::size_t next = 0;
    return next++;
}

Entity Registry::create() {
    ++living;
    if (!freeList.empty()) {
        std::uint32_t index = freeList.back();
        freeList.pop_back();
        slots[index].alive = true;
        return {index, slots[index].generation};
    }
    slots.push_back({0, true});
    return {static_cast<std::uint32_t>(slots.size() - 1), 0};
}

void Registry::destroy(Entity e) {
    if (!alive(e)) return;
    for (auto &p : pools)
        if (p) p->erase(e.index);
    slots[e.index].alive = false;
    ++slots[e.index].generation;
    freeList.push_back(e.index);
    --living;
}

std::vector<Entity> Registry::entities() const {
    std::vector<Entity> result;
    result.reserve(living);
    for (std::uint32_t i = 0; i < slots.size(); ++i)
        if (slots[i].alive) result.push_back({i, slots[i].generation});
    return result;
}

void Registry::clear() {
    for (auto &p : pools)
        if (p) p->clear();
    for (std::uint32_t i = 0; i < slots.size(); ++i) {
        if (slots[i].alive) {
            slots[i].alive = false;
            ++slots[i].generation;
            freeList.push_back(i);
        }
    }
    living = 0;
}

}
