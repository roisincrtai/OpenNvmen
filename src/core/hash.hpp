#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <type_traits>

namespace numen {

namespace hashing {

constexpr std::uint64_t kPrime0 = 0x9e3779b97f4a7c15ull;
constexpr std::uint64_t kPrime1 = 0xc2b2ae3d27d4eb4full;
constexpr std::uint64_t kPrime2 = 0x165667b19e3779f9ull;
constexpr std::uint64_t kPrime3 = 0xff51afd7ed558ccdull;

constexpr std::uint64_t rotate(std::uint64_t x, int bits) { return (x << bits) | (x >> (64 - bits)); }

constexpr std::uint64_t round(std::uint64_t h, std::uint64_t word) {
    word *= kPrime1;
    word = rotate(word, 31);
    word *= kPrime0;
    h ^= word;
    return rotate(h, 27) * kPrime0 + kPrime2;
}

constexpr std::uint64_t swapBytes(std::uint64_t x) {
    x = ((x & 0x00ff00ff00ff00ffull) << 8) | ((x >> 8) & 0x00ff00ff00ff00ffull);
    x = ((x & 0x0000ffff0000ffffull) << 16) | ((x >> 16) & 0x0000ffff0000ffffull);
    return (x << 32) | (x >> 32);
}

inline std::uint64_t loadWord(const unsigned char *bytes) {
    std::uint64_t word;
    std::memcpy(&word, bytes, 8);
    if constexpr (std::endian::native == std::endian::big) word = swapBytes(word);
    return word;
}

template <class Byte>
constexpr std::uint64_t loadPartial(const Byte *bytes, std::size_t count) {
    std::uint64_t word = 0;
    for (std::size_t i = 0; i < count; ++i) word |= std::uint64_t(static_cast<unsigned char>(bytes[i])) << (8 * i);
    return word;
}

}

constexpr std::uint64_t mix64(std::uint64_t x) {
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ull;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebull;
    x ^= x >> 31;
    return x;
}

constexpr std::uint64_t hashCombine(std::uint64_t seed, std::uint64_t value) {
    return mix64(seed ^ (value + hashing::kPrime0 + (seed << 6) + (seed >> 2)));
}

constexpr std::uint64_t fnv1a64(std::string_view text) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (char c : text) {
        h ^= static_cast<unsigned char>(c);
        h *= 0x100000001b3ull;
    }
    return h;
}

template <class Byte>
constexpr std::uint64_t hash64Generic(const Byte *bytes, std::size_t size, std::uint64_t seed) {
    std::uint64_t h = seed ^ (std::uint64_t(size) * hashing::kPrime3) ^ hashing::kPrime2;
    std::size_t i = 0;
    for (; i + 8 <= size; i += 8) {
        if constexpr (std::is_same_v<Byte, unsigned char>) {
            if (!std::is_constant_evaluated()) {
                h = hashing::round(h, hashing::loadWord(bytes + i));
                continue;
            }
        }
        h = hashing::round(h, hashing::loadPartial(bytes + i, 8));
    }
    std::uint64_t tail = hashing::loadPartial(bytes + i, size - i);
    h = hashing::round(h, tail ^ (std::uint64_t(size - i) << 59));
    return mix64(h ^ std::uint64_t(size));
}

constexpr std::uint64_t hash64(std::string_view text, std::uint64_t seed = 0) {
    return hash64Generic(text.data(), text.size(), seed);
}

inline std::uint64_t hashBytes(const void *data, std::size_t size, std::uint64_t seed = 0) {
    return hash64Generic(static_cast<const unsigned char *>(data), size, seed);
}

inline std::uint64_t hash64(std::span<const std::byte> bytes, std::uint64_t seed = 0) {
    return hashBytes(bytes.data(), bytes.size(), seed);
}

template <class T>
    requires std::is_integral_v<T> || std::is_enum_v<T>
constexpr std::uint64_t hashValue(T value) {
    return mix64(static_cast<std::uint64_t>(value) + hashing::kPrime0);
}

}
