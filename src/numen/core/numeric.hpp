#pragma once

#include <bit>
#include <cmath>
#include <compare>
#include <cstdint>
#include <limits>
#include <type_traits>

namespace numen {

constexpr std::uint16_t floatToHalf(float value) {
    std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
    std::uint32_t sign = (bits >> 16) & 0x8000u;
    std::uint32_t exponent = (bits >> 23) & 0xffu;
    std::uint32_t mantissa = bits & 0x7fffffu;
    if (exponent == 0xffu) {
        if (mantissa == 0) return std::uint16_t(sign | 0x7c00u);
        std::uint32_t payload = mantissa >> 13;
        return std::uint16_t(sign | 0x7c00u | 0x200u | payload);
    }
    int e = int(exponent) - 127 + 15;
    if (e >= 31) return std::uint16_t(sign | 0x7c00u);
    if (e <= 0) {
        if (e < -10) return std::uint16_t(sign);
        std::uint32_t full = mantissa | 0x800000u;
        int shift = 14 - e;
        std::uint32_t half = full >> shift;
        std::uint32_t remainder = full & ((1u << shift) - 1u);
        std::uint32_t halfway = 1u << (shift - 1);
        if (remainder > halfway || (remainder == halfway && (half & 1u))) ++half;
        return std::uint16_t(sign | half);
    }
    std::uint32_t half = (std::uint32_t(e) << 10) | (mantissa >> 13);
    std::uint32_t remainder = mantissa & 0x1fffu;
    if (remainder > 0x1000u || (remainder == 0x1000u && (half & 1u))) ++half;
    return std::uint16_t(sign | half);
}

constexpr float halfToFloat(std::uint16_t half) {
    std::uint32_t sign = std::uint32_t(half & 0x8000u) << 16;
    std::uint32_t exponent = (half >> 10) & 0x1fu;
    std::uint32_t mantissa = half & 0x3ffu;
    std::uint32_t bits;
    if (exponent == 0) {
        if (mantissa == 0) {
            bits = sign;
        } else {
            int e = -1;
            do {
                ++e;
                mantissa <<= 1;
            } while ((mantissa & 0x400u) == 0);
            mantissa &= 0x3ffu;
            bits = sign | (std::uint32_t(127 - 15 - e) << 23) | (mantissa << 13);
        }
    } else if (exponent == 0x1fu) {
        bits = sign | 0x7f800000u | (mantissa << 13);
    } else {
        bits = sign | ((exponent + 127 - 15) << 23) | (mantissa << 13);
    }
    return std::bit_cast<float>(bits);
}

struct Half {
    std::uint16_t bits = 0;

    constexpr Half() = default;
    constexpr explicit Half(float value) : bits(floatToHalf(value)) {}
    static constexpr Half fromBits(std::uint16_t raw) {
        Half h;
        h.bits = raw;
        return h;
    }
    constexpr operator float() const { return halfToFloat(bits); }
    constexpr bool isNan() const { return (bits & 0x7c00u) == 0x7c00u && (bits & 0x3ffu) != 0; }
    constexpr bool isInfinite() const { return (bits & 0x7fffu) == 0x7c00u; }
    static constexpr float max() { return 65504.0f; }
    static constexpr float smallestNormal() { return 6.103515625e-05f; }
    static constexpr float smallestSubnormal() { return 5.9604644775390625e-08f; }
};

template <int FractionBits, class Storage = std::int32_t>
class Fixed {
    static_assert(std::is_same_v<Storage, std::int32_t> || std::is_same_v<Storage, std::int64_t>);
    static_assert(FractionBits > 0 && FractionBits < int(sizeof(Storage) * 8) - 1);

    using Unsigned = std::make_unsigned_t<Storage>;

public:
    static constexpr int kFractionBits = FractionBits;
    static constexpr Storage kOne = Storage(1) << FractionBits;

    constexpr Fixed() = default;
    static constexpr Fixed fromRaw(Storage raw) {
        Fixed f;
        f.raw_ = raw;
        return f;
    }
    static constexpr Fixed fromInt(std::int64_t value) { return fromRaw(Storage(Unsigned(value) << FractionBits)); }
    static constexpr Fixed fromDouble(double value) {
        double scaled = value * double(kOne);
        if (!(scaled == scaled)) return Fixed{};
        if (scaled >= double(std::numeric_limits<Storage>::max())) return max();
        if (scaled <= double(std::numeric_limits<Storage>::min())) return min();
        double rounded = scaled < 0 ? -std::floor(-scaled + 0.5) : std::floor(scaled + 0.5);
        return fromRaw(Storage(rounded));
    }
    static constexpr Fixed fromFloat(float value) { return fromDouble(double(value)); }
    static constexpr Fixed fromRatio(std::int64_t numerator, std::int64_t denominator) {
        return fromInt(numerator) / fromInt(denominator);
    }
    static constexpr Fixed max() { return fromRaw(std::numeric_limits<Storage>::max()); }
    static constexpr Fixed min() { return fromRaw(std::numeric_limits<Storage>::min()); }
    static constexpr Fixed epsilon() { return fromRaw(1); }

    constexpr Storage raw() const { return raw_; }
    constexpr double toDouble() const { return double(raw_) / double(kOne); }
    constexpr float toFloat() const { return float(toDouble()); }
    constexpr Storage toInt() const { return floorDivide(raw_); }

    constexpr Fixed operator+(Fixed o) const { return fromRaw(Storage(Unsigned(raw_) + Unsigned(o.raw_))); }
    constexpr Fixed operator-(Fixed o) const { return fromRaw(Storage(Unsigned(raw_) - Unsigned(o.raw_))); }
    constexpr Fixed operator-() const { return fromRaw(Storage(Unsigned(0) - Unsigned(raw_))); }
    constexpr Fixed operator*(Fixed o) const { return fromRaw(multiply(raw_, o.raw_)); }
    constexpr Fixed operator/(Fixed o) const { return fromRaw(divide(raw_, o.raw_)); }
    constexpr Fixed &operator+=(Fixed o) { return *this = *this + o; }
    constexpr Fixed &operator-=(Fixed o) { return *this = *this - o; }
    constexpr Fixed &operator*=(Fixed o) { return *this = *this * o; }
    constexpr Fixed &operator/=(Fixed o) { return *this = *this / o; }
    constexpr auto operator<=>(const Fixed &) const = default;
    constexpr bool operator==(const Fixed &) const = default;

    constexpr Fixed floor() const { return fromRaw(Storage(Unsigned(raw_) & ~Unsigned(kOne - 1))); }
    constexpr Fixed ceil() const { return (*this + fromRaw(kOne - 1)).floor(); }
    constexpr Fixed round() const { return (*this + fromRaw(kOne / 2)).floor(); }
    constexpr Fixed fraction() const { return *this - floor(); }
    constexpr Fixed abs() const { return raw_ < 0 ? -*this : *this; }

    constexpr Fixed sqrt() const {
        if (raw_ <= 0) return Fixed{};
        using Wide = std::uint64_t;
        if constexpr (sizeof(Storage) == 4) {
            Wide value = Wide(raw_) << FractionBits;
            return fromRaw(Storage(isqrt(value)));
        } else {
            Wide high = FractionBits == 0 ? 0 : Wide(raw_) >> (64 - FractionBits);
            Wide low = Wide(raw_) << FractionBits;
            return fromRaw(Storage(isqrt128(high, low)));
        }
    }

    friend constexpr Fixed lerp(Fixed a, Fixed b, Fixed t) { return a + (b - a) * t; }

private:
    static constexpr Storage floorDivide(Storage raw) {
        return raw >= 0 ? Storage(raw >> FractionBits) : Storage(-((-(raw + 1)) >> FractionBits) - 1);
    }

    static constexpr std::uint64_t isqrt(std::uint64_t value) {
        std::uint64_t result = 0;
        std::uint64_t bit = std::uint64_t(1) << 62;
        while (bit > value) bit >>= 2;
        while (bit != 0) {
            if (value >= result + bit) {
                value -= result + bit;
                result = (result >> 1) + bit;
            } else {
                result >>= 1;
            }
            bit >>= 2;
        }
        return result;
    }

    static constexpr std::uint64_t isqrt128(std::uint64_t high, std::uint64_t low) {
        std::uint64_t remHigh = 0, remLow = 0, root = 0;
        for (int i = 63; i >= 0; --i) {
            int position = 2 * i;
            std::uint64_t pair = position >= 64 ? (high >> (position - 64)) & 3u : (low >> position) & 3u;
            remHigh = (remHigh << 2) | (remLow >> 62);
            remLow = (remLow << 2) | pair;
            std::uint64_t trialHigh = root >> 62;
            std::uint64_t trialLow = (root << 2) | 1u;
            root <<= 1;
            if (remHigh > trialHigh || (remHigh == trialHigh && remLow >= trialLow)) {
                std::uint64_t borrow = remLow < trialLow ? 1 : 0;
                remLow -= trialLow;
                remHigh -= trialHigh + borrow;
                root |= 1u;
            }
        }
        return root;
    }

    struct Wide128 {
        std::uint64_t high, low;
    };

    static constexpr Wide128 multiplyUnsigned(std::uint64_t a, std::uint64_t b) {
        std::uint64_t aLow = a & 0xffffffffu, aHigh = a >> 32;
        std::uint64_t bLow = b & 0xffffffffu, bHigh = b >> 32;
        std::uint64_t ll = aLow * bLow, lh = aLow * bHigh, hl = aHigh * bLow, hh = aHigh * bHigh;
        std::uint64_t middle = (ll >> 32) + (lh & 0xffffffffu) + (hl & 0xffffffffu);
        std::uint64_t low = (middle << 32) | (ll & 0xffffffffu);
        std::uint64_t high = hh + (lh >> 32) + (hl >> 32) + (middle >> 32);
        return {high, low};
    }

    static constexpr Storage saturate(bool negative) {
        return negative ? std::numeric_limits<Storage>::min() : std::numeric_limits<Storage>::max();
    }

    static constexpr Storage multiply(Storage a, Storage b) {
        if constexpr (sizeof(Storage) == 4) {
            std::int64_t product = std::int64_t(a) * std::int64_t(b);
            std::int64_t shifted = product >> FractionBits;
            if (shifted > std::numeric_limits<Storage>::max()) return saturate(false);
            if (shifted < std::numeric_limits<Storage>::min()) return saturate(true);
            return Storage(shifted);
        } else {
            bool negative = (a < 0) != (b < 0);
            std::uint64_t ua = a < 0 ? std::uint64_t(0) - std::uint64_t(a) : std::uint64_t(a);
            std::uint64_t ub = b < 0 ? std::uint64_t(0) - std::uint64_t(b) : std::uint64_t(b);
            Wide128 p = multiplyUnsigned(ua, ub);
            std::uint64_t shiftedLow = (p.low >> FractionBits) | (p.high << (64 - FractionBits));
            std::uint64_t shiftedHigh = p.high >> FractionBits;
            std::uint64_t limit = negative ? (std::uint64_t(1) << 63) : (std::uint64_t(1) << 63) - 1;
            if (shiftedHigh != 0 || shiftedLow > limit) return saturate(negative);
            if (negative) {
                std::uint64_t rounded = shiftedLow + ((p.low & ((std::uint64_t(1) << FractionBits) - 1)) ? 1 : 0);
                return Storage(std::uint64_t(0) - rounded);
            }
            return Storage(shiftedLow);
        }
    }

    static constexpr Storage divide(Storage a, Storage b) {
        if (b == 0) return a == 0 ? Storage(0) : saturate(a < 0);
        if constexpr (sizeof(Storage) == 4) {
            std::int64_t quotient = (std::int64_t(a) * (std::int64_t(1) << FractionBits)) / std::int64_t(b);
            if (quotient > std::numeric_limits<Storage>::max()) return saturate(false);
            if (quotient < std::numeric_limits<Storage>::min()) return saturate(true);
            return Storage(quotient);
        } else {
            bool negative = (a < 0) != (b < 0);
            std::uint64_t ua = a < 0 ? std::uint64_t(0) - std::uint64_t(a) : std::uint64_t(a);
            std::uint64_t ub = b < 0 ? std::uint64_t(0) - std::uint64_t(b) : std::uint64_t(b);
            std::uint64_t quotient = ua / ub;
            std::uint64_t remainder = ua % ub;
            for (int i = 0; i < FractionBits; ++i) {
                if (quotient >> 63) return saturate(negative);
                quotient <<= 1;
                bool carry = remainder >> 63;
                remainder <<= 1;
                if (carry || remainder >= ub) {
                    remainder -= ub;
                    quotient |= 1;
                }
            }
            std::uint64_t limit = negative ? (std::uint64_t(1) << 63) : (std::uint64_t(1) << 63) - 1;
            if (quotient > limit) return saturate(negative);
            return negative ? Storage(std::uint64_t(0) - quotient) : Storage(quotient);
        }
    }

    Storage raw_ = 0;
};

using Fixed16 = Fixed<16, std::int32_t>;
using Fixed32 = Fixed<32, std::int64_t>;

}
