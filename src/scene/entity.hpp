#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

namespace nvmen::scene {

struct Entity {
    static constexpr std::uint32_t kNoIndex = 0xffffffffu;

    std::uint32_t index = kNoIndex;
    std::uint32_t generation = 0;

    constexpr bool valid() const { return index != kNoIndex; }
    constexpr bool operator==(const Entity &) const = default;
};

inline constexpr Entity kNoEntity{};

}

template <> struct std::hash<nvmen::scene::Entity> {
    std::size_t operator()(nvmen::scene::Entity e) const noexcept {
        return (static_cast<std::size_t>(e.generation) << 32) ^ static_cast<std::size_t>(e.index);
    }
};
