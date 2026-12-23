#pragma once

#include "hash.hpp"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace numen {

class Name {
public:
    constexpr Name() = default;
    explicit Name(std::string_view text);
    Name(const char *text) : Name(std::string_view(text)) {}
    Name(const std::string &text) : Name(std::string_view(text)) {}

    static constexpr std::uint64_t hashOf(std::string_view text) {
        if (text.empty()) return 0;
        std::uint64_t h = hash64(text, kSeed);
        return h == 0 ? 1 : h;
    }
    static constexpr Name fromHash(std::uint64_t hash) {
        Name n;
        n.hash_ = hash;
        return n;
    }

    constexpr std::uint64_t hash() const { return hash_; }
    constexpr bool empty() const { return hash_ == 0; }
    constexpr explicit operator bool() const { return hash_ != 0; }

    std::string_view view() const;
    std::string string() const { return std::string(view()); }
    bool known() const;

    constexpr bool operator==(const Name &) const = default;
    constexpr auto operator<=>(const Name &) const = default;

    static std::optional<std::string_view> lookup(std::uint64_t hash);
    static std::size_t count();
    static std::size_t collisions();
    static std::size_t bytes();

private:
    static constexpr std::uint64_t kSeed = 0x4e554d454e4e414dull;
    std::uint64_t hash_ = 0;
};

namespace literals {

consteval Name operator""_name(const char *text, std::size_t size) { return Name::fromHash(Name::hashOf({text, size})); }

}

}

template <>
struct std::hash<numen::Name> {
    std::size_t operator()(const numen::Name &name) const noexcept { return std::size_t(name.hash()); }
};
