#include "scene/number.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace numen::scene {

namespace {

struct Big {
    std::vector<std::uint32_t> limbs;

    void trim() {
        while (!limbs.empty() && limbs.back() == 0) limbs.pop_back();
    }
    void multiplyAdd(std::uint32_t factor, std::uint32_t addend) {
        std::uint64_t carry = addend;
        for (std::uint32_t &limb : limbs) {
            std::uint64_t v = static_cast<std::uint64_t>(limb) * factor + carry;
            limb = static_cast<std::uint32_t>(v);
            carry = v >> 32;
        }
        if (carry) limbs.push_back(static_cast<std::uint32_t>(carry));
        trim();
    }
    void shiftLeft(std::size_t bits) {
        if (limbs.empty() || bits == 0) return;
        std::size_t whole = bits / 32, part = bits % 32;
        if (part) {
            std::uint32_t carry = 0;
            for (std::uint32_t &limb : limbs) {
                std::uint32_t next = limb >> (32 - part);
                limb = (limb << part) | carry;
                carry = next;
            }
            if (carry) limbs.push_back(carry);
        }
        limbs.insert(limbs.begin(), whole, 0);
    }
    std::size_t bitLength() const {
        if (limbs.empty()) return 0;
        return (limbs.size() - 1) * 32 + static_cast<std::size_t>(std::bit_width(limbs.back()));
    }
};

int compare(const Big &a, const Big &b) {
    if (a.limbs.size() != b.limbs.size()) return a.limbs.size() < b.limbs.size() ? -1 : 1;
    for (std::size_t i = a.limbs.size(); i-- > 0;)
        if (a.limbs[i] != b.limbs[i]) return a.limbs[i] < b.limbs[i] ? -1 : 1;
    return 0;
}

void subtract(Big &a, const Big &b) {
    std::int64_t borrow = 0;
    for (std::size_t i = 0; i < a.limbs.size(); ++i) {
        std::int64_t v = static_cast<std::int64_t>(a.limbs[i]) - borrow - (i < b.limbs.size() ? b.limbs[i] : 0);
        borrow = v < 0 ? 1 : 0;
        a.limbs[i] = static_cast<std::uint32_t>(v + (borrow << 32));
    }
    a.trim();
}

void multiplyPow10(Big &b, int n) {
    while (n >= 9) {
        b.multiplyAdd(1000000000u, 0);
        n -= 9;
    }
    std::uint32_t factor = 1;
    while (n-- > 0) factor *= 10;
    b.multiplyAdd(factor, 0);
}

struct Decimal {
    bool negative = false;
    bool infinite = false;
    bool notANumber = false;
    std::string digits;
    int exponent = 0;
};

bool equalsIgnoringCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c != b[i]) return false;
    }
    return true;
}

bool scan(std::string_view text, Decimal &d) {
    std::size_t i = 0;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) d.negative = text[i++] == '-';
    std::string_view word = text.substr(i);
    if (equalsIgnoringCase(word, "inf") || equalsIgnoringCase(word, "infinity")) {
        d.infinite = true;
        return true;
    }
    if (equalsIgnoringCase(word, "nan")) {
        d.notANumber = true;
        return true;
    }
    bool any = false;
    int pointShift = 0;
    bool point = false;
    std::size_t dropped = 0;
    bool droppedNonZero = false;
    for (; i < text.size(); ++i) {
        char c = text[i];
        if (c == '.') {
            if (point) return false;
            point = true;
            continue;
        }
        if (c < '0' || c > '9') break;
        any = true;
        if (point) --pointShift;
        if (d.digits.empty() && c == '0') continue;
        if (d.digits.size() < 800) {
            d.digits += c;
        } else {
            ++dropped;
            droppedNonZero = droppedNonZero || c != '0';
        }
    }
    if (!any) return false;
    long long exponent = 0;
    if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
        ++i;
        bool negativeExponent = false;
        if (i < text.size() && (text[i] == '+' || text[i] == '-')) negativeExponent = text[i++] == '-';
        bool exponentDigits = false;
        for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; ++i) {
            exponentDigits = true;
            if (exponent < 100000) exponent = exponent * 10 + (text[i] - '0');
        }
        if (!exponentDigits) return false;
        if (negativeExponent) exponent = -exponent;
    }
    if (i != text.size()) return false;
    exponent += pointShift + static_cast<long long>(dropped);
    if (droppedNonZero) {
        d.digits += '1';
        --exponent;
    }
    if (exponent > 100000) exponent = 100000;
    if (exponent < -100000) exponent = -100000;
    d.exponent = static_cast<int>(exponent);
    return true;
}

double convert(const Decimal &d, int precision, int minExponent, int limitBits) {
    const int magnitude = static_cast<int>(d.digits.size()) + d.exponent;
    if (magnitude > 400) return INFINITY;
    if (magnitude < -400) return 0;
    Big n;
    for (char c : d.digits) n.multiplyAdd(10, static_cast<std::uint32_t>(c - '0'));
    Big den;
    den.limbs = {1};
    if (d.exponent >= 0) multiplyPow10(n, d.exponent);
    else multiplyPow10(den, -d.exponent);
    int e2 = static_cast<int>(n.bitLength()) - static_cast<int>(den.bitLength()) - precision;
    for (int attempt = 0; attempt < 8; ++attempt) {
        if (e2 < minExponent) e2 = minExponent;
        Big num = n, divisor = den;
        if (e2 >= 0) divisor.shiftLeft(static_cast<std::size_t>(e2));
        else num.shiftLeft(static_cast<std::size_t>(-e2));
        if (static_cast<int>(num.bitLength()) > static_cast<int>(divisor.bitLength()) + precision + 1) {
            ++e2;
            continue;
        }
        std::uint64_t q = 0;
        for (int b = precision + 1; b >= 0; --b) {
            Big shifted = divisor;
            shifted.shiftLeft(static_cast<std::size_t>(b));
            if (compare(num, shifted) >= 0) {
                subtract(num, shifted);
                q |= std::uint64_t{1} << b;
            }
        }
        if (q >= (std::uint64_t{1} << precision)) {
            ++e2;
            continue;
        }
        if (q < (std::uint64_t{1} << (precision - 1)) && e2 > minExponent) {
            --e2;
            continue;
        }
        num.shiftLeft(1);
        int c = compare(num, divisor);
        if (c > 0 || (c == 0 && (q & 1))) ++q;
        if (q != 0 && e2 + std::bit_width(q) > limitBits) return INFINITY;
        return std::ldexp(static_cast<double>(q), e2);
    }
    return std::ldexp(0.0, 0);
}

constexpr double kPowers[] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
                              1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};

bool fast(const Decimal &d, double &value) {
    if (d.digits.size() > 15 || d.exponent > 22 || d.exponent < -22) return false;
    std::uint64_t m = 0;
    for (char c : d.digits) m = m * 10 + static_cast<std::uint64_t>(c - '0');
    double x = static_cast<double>(m);
    value = d.exponent >= 0 ? x * kPowers[d.exponent] : x / kPowers[-d.exponent];
    return true;
}

}

bool parseNumber(std::string_view text, double &value) {
    Decimal d;
    if (!scan(text, d)) return false;
    double magnitude;
    if (d.notANumber) magnitude = std::numeric_limits<double>::quiet_NaN();
    else if (d.infinite) magnitude = INFINITY;
    else if (d.digits.empty()) magnitude = 0;
    else if (!fast(d, magnitude)) magnitude = convert(d, 53, -1074, 1024);
    value = d.negative ? -magnitude : magnitude;
    return true;
}

bool parseNumber(std::string_view text, float &value) {
    Decimal d;
    if (!scan(text, d)) return false;
    float magnitude;
    double wide;
    if (d.notANumber) {
        magnitude = std::numeric_limits<float>::quiet_NaN();
    } else if (d.infinite) {
        magnitude = INFINITY;
    } else if (d.digits.empty()) {
        magnitude = 0;
    } else if (fast(d, wide) && wide >= 0x1p-126 && wide <= 0x1.fffffep127 &&
               (std::bit_cast<std::uint64_t>(wide) & 0x1fffffffu) != 0x10000000u) {
        magnitude = static_cast<float>(wide);
    } else {
        magnitude = static_cast<float>(convert(d, 24, -149, 128));
    }
    value = d.negative ? -magnitude : magnitude;
    return true;
}

}
