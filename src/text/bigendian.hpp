#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace nvmen::text {

class BigEndian {
public:
    explicit BigEndian(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

    std::size_t size() const { return bytes_.size(); }
    bool has(std::size_t at, std::size_t count) const { return at <= bytes_.size() && count <= bytes_.size() - at; }
    std::uint8_t u8(std::size_t at) const { return at < bytes_.size() ? bytes_[at] : 0; }
    std::int8_t i8(std::size_t at) const { return static_cast<std::int8_t>(u8(at)); }
    std::uint16_t u16(std::size_t at) const { return static_cast<std::uint16_t>(sized(at, 2)); }
    std::int16_t i16(std::size_t at) const { return static_cast<std::int16_t>(u16(at)); }
    std::uint32_t u32(std::size_t at) const { return sized(at, 4); }
    std::uint32_t sized(std::size_t at, int width) const {
        std::uint32_t value = 0;
        if (!has(at, static_cast<std::size_t>(width))) return value;
        for (int i = 0; i < width; ++i) value = value << 8 | bytes_[at + static_cast<std::size_t>(i)];
        return value;
    }

private:
    std::span<const std::uint8_t> bytes_;
};

}
