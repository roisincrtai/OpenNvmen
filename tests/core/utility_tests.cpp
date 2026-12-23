#include "../check.hpp"
#include "hash.hpp"
#include "name.hpp"
#include "numeric.hpp"
#include "result.hpp"

#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace {

void hashes() {
    static_assert(hash64("open numen") == hash64("open numen"));
    static_assert(hash64("a") != hash64("b"));
    static_assert(fnv1a64("") == 0xcbf29ce484222325ull);
    static_assert(fnv1a64("a") == 0xaf63dc4c8601ec8cull);
    constexpr std::uint64_t compileTime = hash64("the quick brown fox jumps over the lazy dog");
    std::string text = "the quick brown fox jumps over the lazy dog";
    check(hashBytes(text.data(), text.size()) == compileTime, "the byte hash matches the compile-time text hash");
    check(hash64(std::string_view(text)) == compileTime, "the text hash at run time matches compile time");
    check(hash64("", 0) != hash64("", 1), "the seed changes the hash of empty data");
    check(hashBytes("", 0) != hashBytes("", 1), "a zero byte is not the same as no bytes");
    check(hash64("abc") != hash64("abc", 7), "the seed changes the hash");

    for (std::size_t length = 0; length < 40; ++length) {
        std::string a(length, 'x');
        std::string b = a + '\0';
        check(hashBytes(a.data(), a.size()) != hashBytes(b.data(), b.size()), std::format("a trailing zero changes a {}-byte hash", length));
    }

    std::unordered_set<std::uint64_t> seen;
    bool unique = true;
    for (int i = 0; i < 200000; ++i) {
        std::string key = "entity/" + std::to_string(i);
        unique = seen.insert(hash64(key)).second && unique;
    }
    check(unique, "200000 similar keys have distinct hashes");

    std::mt19937_64 random(7);
    double totalFlips = 0;
    int samples = 0;
    for (int trial = 0; trial < 200; ++trial) {
        std::vector<unsigned char> data(1 + random() % 64);
        for (auto &b : data) b = static_cast<unsigned char>(random());
        std::uint64_t base = hashBytes(data.data(), data.size());
        for (std::size_t bit = 0; bit < data.size() * 8; bit += 3) {
            auto copy = data;
            copy[bit / 8] ^= static_cast<unsigned char>(1u << (bit % 8));
            totalFlips += std::popcount(base ^ hashBytes(copy.data(), copy.size()));
            ++samples;
        }
    }
    double average = totalFlips / samples;
    check(average > 30 && average < 34, std::format("one changed bit changes about half the hash bits ({:.2f})", average));

    std::vector<std::byte> unaligned(100);
    for (std::size_t i = 0; i < unaligned.size(); ++i) unaligned[i] = std::byte(i * 31);
    check(hash64(std::span<const std::byte>(unaligned).subspan(1, 50)) ==
              hash64(std::vector<std::byte>(unaligned.begin() + 1, unaligned.begin() + 51)),
          "the hash does not depend on alignment");

    check(mix64(1) != mix64(2) && mix64(0) == 0, "mix64 spreads values and keeps zero");
    check(hashCombine(1, 2) != hashCombine(2, 1), "hashCombine depends on order");
    check(hashValue(5) != hashValue(6), "integers hash apart");
}

void names() {
    using namespace numen::literals;
    Name empty;
    check(empty.empty() && !empty && empty.view().empty(), "a default name is empty");
    check(Name("").empty(), "the empty text is the empty name");
    Name a("player");
    Name b(std::string("player"));
    check(a == b && a.hash() == b.hash(), "equal texts give equal names");
    check(a.view() == "player" && a.string() == "player", "a name gives back its text");
    check(a != Name("enemy"), "different texts give different names");
    constexpr Name literal = "player"_name;
    check(literal == a, "a compile-time name equals the interned one");
    check(Name::fromHash(Name::hashOf("never interned here")).known() == false, "a name from a hash alone is unknown");
    check(Name::fromHash(12345).view() == "<unknown name>", "an unknown name says so");
    check(Name::lookup(a.hash()).value_or("") == "player", "a hash can be looked up");
    std::size_t before = Name::count();
    Name again("player");
    check(Name::count() == before, "interning a known name adds nothing");
    std::string longText(100000, 'q');
    Name longName(longText);
    check(longName.view() == longText, "a very long name is stored whole");
    std::set<Name> ordered{Name("b"), Name("a"), Name("b")};
    check(ordered.size() == 2, "names can be ordered");
    std::unordered_set<Name> hashed{Name("x"), Name("y"), Name("x")};
    check(hashed.size() == 2, "names can be hashed");

    std::vector<std::thread> threads;
    std::vector<std::vector<Name>> results(8);
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([t, &results] {
            for (int i = 0; i < 5000; ++i) results[std::size_t(t)].push_back(Name("shared/" + std::to_string(i % 1000)));
        });
    }
    for (auto &thread : threads) thread.join();
    bool consistent = true;
    for (int t = 1; t < 8; ++t) consistent = consistent && results[std::size_t(t)] == results[0];
    check(consistent, "names interned on many threads agree");
    bool texts = true;
    for (int i = 0; i < 1000; ++i) texts = texts && results[0][std::size_t(i)].view() == "shared/" + std::to_string(i);
    check(texts, "names interned on many threads keep their texts");
    check(Name::collisions() == 0, "no name hashes collided");
}

bool sameFloat(float a, float b) { return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b); }

void halves() {
    bool roundTrip = true;
    int nans = 0;
    for (std::uint32_t bits = 0; bits < 65536; ++bits) {
        auto h = std::uint16_t(bits);
        float f = halfToFloat(h);
        std::uint16_t back = floatToHalf(f);
        if (std::isnan(f)) {
            ++nans;
            if ((back & 0x7c00u) != 0x7c00u || (back & 0x3ffu) == 0 || (back & 0x8000u) != (h & 0x8000u)) roundTrip = false;
        } else if (back != h) {
            roundTrip = false;
        }
    }
    check(roundTrip, "every half survives a trip through float");
    check(nans == 2046, "there are 2046 half NaNs");
    check(floatToHalf(1.0f) == 0x3c00, "one");
    check(floatToHalf(-2.0f) == 0xc000, "minus two");
    check(floatToHalf(65504.0f) == 0x7bff, "the largest half");
    check(floatToHalf(65520.0f) == 0x7c00, "rounding past the largest half gives infinity");
    check(floatToHalf(65519.0f) == 0x7bff, "just under the rounding point stays finite");
    check(floatToHalf(1e10f) == 0x7c00 && floatToHalf(-1e10f) == 0xfc00, "overflow gives signed infinity");
    check(floatToHalf(std::numeric_limits<float>::infinity()) == 0x7c00, "infinity");
    check(Half(std::numeric_limits<float>::quiet_NaN()).isNan(), "NaN stays NaN");
    check(Half::fromBits(0x7c00).isInfinite(), "infinity bits");
    check(floatToHalf(Half::smallestSubnormal()) == 0x0001, "the smallest subnormal");
    check(floatToHalf(Half::smallestSubnormal() * 0.5f) == 0x0000, "half the smallest subnormal rounds to even zero");
    check(floatToHalf(Half::smallestSubnormal() * 0.75f) == 0x0001, "three quarters of the smallest subnormal rounds up");
    check(floatToHalf(Half::smallestSubnormal() * 1.5f) == 0x0002, "a tie between subnormals rounds to even");
    check(floatToHalf(Half::smallestNormal()) == 0x0400, "the smallest normal");
    check(floatToHalf(-0.0f) == 0x8000 && sameFloat(halfToFloat(0x8000), -0.0f), "negative zero is kept");
    check(floatToHalf(1.0f + 1.0f / 2048.0f) == 0x3c00, "a tie rounds down to even");
    check(floatToHalf(1.0f + 3.0f / 2048.0f) == 0x3c02, "a tie rounds up to even");
    check(floatToHalf(1e-9f) == 0, "tiny values flush to zero");
    static_assert(halfToFloat(0x3c00) == 1.0f);
    static_assert(floatToHalf(0.5f) == 0x3800);

    std::mt19937 random(3);
    std::uniform_real_distribution<float> range(-60000.0f, 60000.0f);
    bool nearest = true;
    for (int i = 0; i < 100000; ++i) {
        float f = range(random);
        std::uint16_t h = floatToHalf(f);
        float back = halfToFloat(h);
        float up = halfToFloat(std::uint16_t(h + 1));
        float down = halfToFloat(std::uint16_t(h - 1));
        if (std::fabs(back - f) > std::fabs(up - f) || std::fabs(back - f) > std::fabs(down - f)) nearest = false;
    }
    check(nearest, "conversion picks the nearest half");
}

void fixedPoint() {
    using F = Fixed16;
    static_assert(F::fromInt(3).raw() == 3 << 16);
    static_assert((F::fromInt(2) * F::fromInt(3)).toInt() == 6);
    check(F::fromDouble(1.5).toDouble() == 1.5, "1.5 is exact");
    check((F::fromDouble(1.5) + F::fromDouble(2.25)).toDouble() == 3.75, "addition");
    check((F::fromDouble(1.5) - F::fromDouble(2.25)).toDouble() == -0.75, "subtraction");
    check((F::fromDouble(1.5) * F::fromDouble(-2.0)).toDouble() == -3.0, "multiplication");
    check((F::fromInt(7) / F::fromInt(2)).toDouble() == 3.5, "division");
    check((F::fromInt(1) / F::fromInt(3)).raw() == 21845, "division truncates");
    check(F::fromInt(1) / F::fromInt(0) == F::max() && F::fromInt(-1) / F::fromInt(0) == F::min(), "division by zero saturates");
    check(F::fromInt(0) / F::fromInt(0) == F::fromInt(0), "zero over zero is zero");
    check(F::fromInt(30000) * F::fromInt(30000) == F::max(), "multiplication saturates");
    check(F::fromInt(-30000) * F::fromInt(30000) == F::min(), "negative multiplication saturates");
    check(F::fromDouble(1e12) == F::max() && F::fromDouble(-1e12) == F::min(), "conversion saturates");
    check(F::fromDouble(std::nan("")) == F{}, "NaN converts to zero");
    check(F::fromDouble(-2.5).floor().toDouble() == -3 && F::fromDouble(-2.5).ceil().toDouble() == -2, "floor and ceil below zero");
    check(F::fromDouble(2.5).round().toDouble() == 3 && F::fromDouble(-2.25).round().toDouble() == -2, "round");
    check(F::fromDouble(-2.75).toInt() == -3, "toInt floors");
    check(F::fromDouble(-1.25).abs().toDouble() == 1.25, "abs");
    check(F::fromDouble(3.75).fraction().toDouble() == 0.75, "fraction");
    check(F::fromInt(16).sqrt() == F::fromInt(4), "square root of 16");
    check(std::fabs(F::fromInt(2).sqrt().toDouble() - std::sqrt(2.0)) < 1.0 / 65536, "square root of 2");
    check(F::fromInt(-4).sqrt() == F{}, "square root of a negative is zero");
    check(lerp(F::fromInt(0), F::fromInt(10), F::fromDouble(0.25)) == F::fromDouble(2.5), "lerp");
    check(F::fromDouble(0.1) < F::fromDouble(0.2) && F::fromDouble(-0.1) < F::fromDouble(0), "ordering");
    check(F::fromRatio(1, 4) == F::fromDouble(0.25), "ratio");

    using W = Fixed32;
    check(W::fromDouble(1.5).toDouble() == 1.5, "wide 1.5 is exact");
    check((W::fromInt(40000) * W::fromInt(50000)).toDouble() == 2e9, "wide multiplication past 32 bits");
    check((W::fromInt(-3) * W::fromDouble(0.5)).toDouble() == -1.5, "wide negative multiplication");
    check((W::fromInt(1) / W::fromInt(3)).raw() == 1431655765, "wide division");
    check((W::fromInt(-7) / W::fromInt(2)).toDouble() == -3.5, "wide negative division");
    check(W::fromInt(1) / W::fromInt(0) == W::max(), "wide division by zero saturates");
    check(W::fromInt(2000000000) * W::fromInt(2000000000) == W::max(), "wide multiplication saturates");
    check(W::fromInt(1000000) / W::fromDouble(1.0 / 4294967296.0) == W::max(), "wide division saturates");
    check(W::fromInt(1 << 20).sqrt() == W::fromInt(1 << 10), "wide square root");
    check(std::fabs(W::fromInt(2).sqrt().toDouble() - std::sqrt(2.0)) < 1e-9, "wide square root of 2");
    check(std::fabs(W::fromDouble(12345.678).sqrt().toDouble() - std::sqrt(12345.678)) < 1e-8, "wide square root precision");

    std::mt19937 random(11);
    std::uniform_int_distribution<std::int32_t> values(-2000000, 2000000);
    bool matches = true;
    for (int i = 0; i < 20000; ++i) {
        std::int32_t a = values(random), b = values(random);
        F fa = F::fromRaw(a), fb = F::fromRaw(b);
        double product = std::floor(double(a) * double(b) / 65536.0);
        if (product <= 2147483647.0 && product >= -2147483648.0 && (fa * fb).raw() != std::int32_t(product)) matches = false;
        W wa = W::fromRaw(std::int64_t(a) << 16), wb = W::fromRaw(std::int64_t(b) << 16);
        double wide = (double(a) / 65536.0) * (double(b) / 65536.0);
        if (std::fabs((wa * wb).toDouble() - wide) > 1e-6 * std::max(1.0, std::fabs(wide))) matches = false;
    }
    check(matches, "fixed multiplication matches exact arithmetic");
}

Result<int> half(int value) {
    if (value % 2) return Error(Errc::Invalid, "odd");
    return value / 2;
}

Status needEven(int value) {
    auto r = half(value);
    if (!r) return r.error();
    return {};
}

void results() {
    auto good = half(8);
    check(good.ok() && *good == 4 && good.value() == 4, "a result holds its value");
    auto bad = half(3);
    check(!bad && bad.error().code == Errc::Invalid && bad.error().message == "odd", "a result holds its error");
    check(bad.valueOr(-1) == -1 && good.valueOr(-1) == 4, "valueOr");
    check(good.error().message.empty(), "a good result has an empty error");
    check(needEven(2).ok() && !needEven(3).ok(), "a status passes errors on");
    Result<std::string> text("hello");
    check(text->size() == 5, "arrow reaches the value");
    Result<std::vector<int>> moved(std::vector<int>{1, 2, 3});
    auto taken = std::move(moved).value();
    check(taken.size() == 3, "a value can be moved out");
    check(errcName(Errc::NotFound) == "not found", "error codes have names");
    check(fail("x").code == Errc::Failed && fail(Errc::Io, "y").code == Errc::Io, "fail helpers");
}

}

int main() {
    hashes();
    names();
    halves();
    fixedPoint();
    results();
    return numen::testing::finish("utility");
}
