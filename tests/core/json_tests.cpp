#include "../check.hpp"
#include "json.hpp"
#include "value.hpp"

#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <random>
#include <string>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace {

Value parsed(std::string_view text) {
    auto r = json::parse(text);
    return r ? *r : Value("<error>");
}

bool accepts(std::string_view text) { return json::parse(text).ok(); }

void values() {
    Value v = Value::object();
    v["name"] = "lamp";
    v["count"] = 3;
    v["list"].push(1);
    v["list"].push(2.5);
    check(v.isObject() && v.size() == 3 && v["name"].asString() == "lamp", "build an object");
    check(v["list"][1].asDouble() == 2.5 && v["list"][9].isNull(), "arrays index safely");
    check(v["missing"].isNull() && v.contains("missing") && v.erase("missing"), "a missing key read through a mutable object is added");
    const Value &constant = v;
    check(constant["nothing"].isNull() && !v.contains("nothing"), "const lookup does not insert");
    check(v.rename("count", "number") && v["number"].asInt() == 3, "rename a key");
    check(v.erase("number") && !v.contains("number"), "erase a key");
    check(Value(5) == Value(5.0) && Value(5) != Value(6) && Value("a") != Value(1), "numbers compare by value");
    check(Value(std::uint64_t(1) << 63).isUInt() && Value(std::uint64_t(5)).isInt(), "large unsigned values keep their kind");
    check(!Value(-1).toUInt() && Value(-1).toInt() == -1, "negative numbers are not unsigned");
    check(Value(3.0).toInt() == 3 && !Value(3.5).toInt() && !Value(1e30).toInt(), "doubles convert to integers only when whole");
    check(Value(true).asBool() && !Value(1).asBool(), "only booleans are booleans");
    check(Value(1).hash() == Value(1).hash() && Value(1).hash() != Value(2).hash() && Value("x").hash() != Value(1).hash(),
          "values hash");
    Value copy = v;
    check(copy == v, "a copy is equal");
    copy["name"] = "chair";
    check(copy != v, "a changed copy is different");
    check(valueKindName(Value::Kind::Array) == "array", "kind names");
}

void accepted() {
    const char *good[] = {
        "null", "true", "false", "0", "-0", "1", "-1", "123456789", "1.5", "-1.5e10", "1E5", "1e-5", "1e+5", "0.0",
        "\"\"", "\"a\"", "[]", "{}", "[1,2,3]", "{\"a\":1}", " \t\n\r[ 1 , 2 ] \n", "{\"a\":{\"b\":[{\"c\":null}]}}",
        "\"\\u0041\\u00e9\\u4e2d\\ud83d\\ude00\"", "\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"", "\"caf\xc3\xa9\"", "\"\xf0\x9f\x98\x80\"",
        "18446744073709551615", "-9223372036854775808", "1e308", "5e-324", "123456789012345678901234567890",
        "{\"a\":1,\"a\":2}", "[[[[[[[[[[]]]]]]]]]]",
    };
    for (auto *text : good) check(accepts(text), std::format("accepts {}", text));
}

void rejected() {
    const char *bad[] = {
        "", " ", "nul", "tru", "falsey", "01", "-", "+1", "1.", ".5", "1e", "1e+", "--1", "0x10", "Infinity", "NaN",
        "\"", "\"abc", "\"\\x\"", "\"\\u12\"", "\"\\u12g4\"", "\"\\ud800\"", "\"\\udc00\"", "\"\\ud800\\u0041\"",
        "\"a\nb\"", "\"\x01\"", "[", "[1", "[1,", "[1,]", "[,1]", "{", "{\"a\"", "{\"a\":", "{\"a\":1,}", "{a:1}",
        "{\"a\" 1}", "{1:2}", "[1 2]", "1 2", "[]]", "{}}", "\"\xff\"", "\"\xc3\"", "\"\xc0\xaf\"", "\"\xed\xa0\x80\"",
        "\"\xf4\x90\x80\x80\"", "1e999", "-1e999", "[1]x", "/* comment */ 1", "// x\n1",
    };
    for (auto *text : bad) check(!accepts(text), std::format("rejects {}", json::quote(text, true)));
}

void parsing() {
    check(parsed("\"\\u0041\\u00e9\\u4e2d\\ud83d\\ude00\"").asString() == "A\xc3\xa9\xe4\xb8\xad\xf0\x9f\x98\x80", "escapes decode to UTF-8");
    check(parsed("18446744073709551615").toUInt() == std::numeric_limits<std::uint64_t>::max(), "the largest unsigned integer");
    check(parsed("-9223372036854775808").toInt() == std::numeric_limits<std::int64_t>::min(), "the smallest integer");
    check(parsed("18446744073709551616").isDouble(), "a larger integer becomes a double");
    check(parsed("-0").isInt() && parsed("-0.0").isDouble() && std::signbit(parsed("-0.0").asDouble()), "negative zero");
    check(parsed("5e-324").asDouble() == std::numeric_limits<double>::denorm_min(), "the smallest subnormal");
    check(parsed("2.2250738585072014e-308").asDouble() == std::numeric_limits<double>::min(), "the smallest normal");
    check(parsed("1.7976931348623157e308").asDouble() == std::numeric_limits<double>::max(), "the largest double");
    check(parsed("0.1").asDouble() == 0.1 && parsed("1e23").asDouble() == 1e23, "decimal fractions round correctly");
    check(parsed("9007199254740993").isInt() && parsed("9007199254740993.0").asDouble() == 9007199254740992.0,
          "an integer past 2^53 keeps its digits; as a double it rounds to even");
    check(parsed("0.000000000000000000000000000001").asDouble() == 1e-30, "many leading zeros");
    check(parsed("123456789012345678901234567890").asDouble() == 1.2345678901234568e29, "many digits");
    check(parsed("{\"a\":1,\"a\":2}")["a"].asInt() == 2, "the last duplicate key wins");
    check(parsed("{\"a\":1,\"b\":2}").members()[1].key == "b", "objects keep their order");

    json::Position where;
    auto bad = json::parse("{\n  \"a\": [1, 2,\n  ]\n}", {}, &where);
    check(!bad && where.line == 3 && where.column == 3, std::format("an error names its line and column ({}:{})", where.line, where.column));
    check(bad.error().message.find("line 3") != std::string::npos, "the message names the line");

    json::ParseOptions relaxed;
    relaxed.allowComments = true;
    relaxed.allowTrailingCommas = true;
    auto loose = json::parse("// settings\n{\n  \"a\": [1, 2,], /* two */\n  \"b\": 3,\n}", relaxed);
    check(loose && (*loose)["a"].size() == 2 && (*loose)["b"].asInt() == 3, "comments and trailing commas when allowed");
    check(!json::parse("/* open", relaxed), "an unclosed comment");

    std::string deep(100000, '[');
    check(!accepts(deep), "very deep nesting is refused without running out of stack");
    std::string ok(200, '[');
    ok += std::string(200, ']');
    check(accepts(ok), "nesting within the limit");
    json::ParseOptions shallow;
    shallow.maxDepth = 3;
    check(json::parse("[[[1]]]", shallow).ok() && !json::parse("[[[[1]]]]", shallow).ok(), "the depth limit is exact");
    std::string zero("\"a\0b\"", 5);
    check(!accepts(zero), "a raw zero byte in a string is refused");
    check(parsed("\"\\u0000\"").asString() == std::string("\0", 1), "an escaped zero byte is kept");
}

void writing() {
    check(json::write(Value()) == "null" && json::write(Value(true)) == "true", "write literals");
    check(json::write(Value(-12)) == "-12" && json::write(Value(std::uint64_t(-1))) == "18446744073709551615", "write integers");
    check(json::write(Value(1.0)) == "1.0" && json::write(Value(0.1)) == "0.1" && json::write(Value(1e300)) == "1e+300",
          "doubles keep a point and use the shortest digits");
    check(json::write(Value(std::nan(""))) == "null" && json::write(Value(INFINITY)) == "null", "non-finite numbers are null");
    check(json::write(Value("a\"b\\c\n\x01")) == "\"a\\\"b\\\\c\\n\\u0001\"", "strings are escaped");
    check(json::write(Value("caf\xc3\xa9")) == "\"caf\xc3\xa9\"", "UTF-8 passes through");
    check(json::quote("caf\xc3\xa9\xf0\x9f\x98\x80", true) == "\"caf\\u00e9\\ud83d\\ude00\"", "ASCII output escapes everything else");
    check(json::write(Value("\xff")) == "\"\xef\xbf\xbd\"", "invalid UTF-8 is replaced");
    Value v = Value::object();
    v["a"] = Value::array({1, 2});
    v["b"] = Value::object();
    v["c"] = Value::array();
    check(json::write(v) == "{\"a\":[1,2],\"b\":{},\"c\":[]}", "compact output");
    json::WriteOptions pretty;
    pretty.pretty = true;
    check(json::write(v, pretty) == "{\n  \"a\": [\n    1,\n    2\n  ],\n  \"b\": {},\n  \"c\": []\n}", "pretty output");
    check(json::validUtf8("caf\xc3\xa9") && !json::validUtf8("\xc3"), "UTF-8 validation");
}

Value randomValue(std::mt19937_64 &random, int depth) {
    int kind = int(random() % (depth > 4 ? 6 : 8));
    switch (kind) {
    case 0: return Value();
    case 1: return Value(random() % 2 == 0);
    case 2: return Value(static_cast<long long>(random()));
    case 3: {
        double d;
        do {
            d = std::bit_cast<double>(random());
        } while (!std::isfinite(d));
        return Value(d);
    }
    case 4: return Value(static_cast<unsigned long long>(random() | (std::uint64_t(1) << 63)));
    case 5: {
        std::string s;
        int n = int(random() % 12);
        for (int i = 0; i < n; ++i) {
            int pick = int(random() % 6);
            if (pick == 0) s += "\xe4\xb8\xad";
            else if (pick == 1) s += "\xf0\x9f\x98\x80";
            else if (pick == 2) s.push_back(char(random() % 32));
            else s.push_back(char(32 + random() % 95));
        }
        return Value(s);
    }
    case 6: {
        Value a = Value::array();
        int n = int(random() % 5);
        for (int i = 0; i < n; ++i) a.push(randomValue(random, depth + 1));
        return a;
    }
    default: {
        Value o = Value::object();
        int n = int(random() % 5);
        for (int i = 0; i < n; ++i) o.append(std::format("k{}", random() % 100), randomValue(random, depth + 1));
        return o;
    }
    }
}

bool identical(const Value &a, const Value &b) {
    if (a.kind() != b.kind()) return false;
    switch (a.kind()) {
    case Value::Kind::Double: return std::bit_cast<std::uint64_t>(a.asDouble()) == std::bit_cast<std::uint64_t>(b.asDouble());
    case Value::Kind::Array:
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i)
            if (!identical(a[i], b[i])) return false;
        return true;
    case Value::Kind::Object:
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i)
            if (a.members()[i].key != b.members()[i].key || !identical(a.members()[i].value, b.members()[i].value)) return false;
        return true;
    default: return a == b;
    }
}

void roundTrips() {
    std::mt19937_64 random(1234);
    bool all = true;
    for (int i = 0; i < 3000; ++i) {
        Value v = randomValue(random, 0);
        json::WriteOptions options;
        options.pretty = i % 2;
        options.asciiOnly = i % 3 == 0;
        auto back = json::parse(json::write(v, options));
        if (!back || !identical(v, *back)) {
            all = false;
            break;
        }
    }
    check(all, "3000 random documents survive writing and reading exactly");

    bool numbers = true;
    for (int i = 0; i < 200000; ++i) {
        double d = std::bit_cast<double>(random());
        if (!std::isfinite(d)) continue;
        auto back = json::parse(json::number(d));
        if (!back || std::bit_cast<std::uint64_t>(back->asDouble()) != std::bit_cast<std::uint64_t>(d)) {
            numbers = false;
            break;
        }
    }
    check(numbers, "200000 random doubles survive writing and reading bit for bit");

    bool decimals = true;
    std::uniform_real_distribution<double> range(-1e6, 1e6);
    for (int i = 0; i < 100000; ++i) {
        double d = std::round(range(random) * 1000) / 1000;
        auto back = json::parse(std::format("{:.3f}", d));
        if (!back || back->asDouble() != d) decimals = false;
    }
    check(decimals, "short decimals read back as the nearest double");
}

void fuzz() {
    std::mt19937_64 random(99);
    std::vector<std::string> seeds;
    for (int i = 0; i < 50; ++i) seeds.push_back(json::write(randomValue(random, 0)));
    seeds.push_back("{\"a\":[1,2,{\"b\":\"\\u00e9\\ud83d\\ude00\"}],\"c\":-1.5e-7,\"d\":true,\"e\":null}");
    int parsedCount = 0, refused = 0;
    bool stable = true;
    const char alphabet[] = "{}[]\",:\\/0123456789.eE+-tfnrulasbu \n\t\x01\x7f\xc3\xa9\xff";
    for (int i = 0; i < 100000; ++i) {
        std::string text = seeds[random() % seeds.size()];
        int edits = 1 + int(random() % 4);
        for (int e = 0; e < edits && !text.empty(); ++e) {
            std::size_t at = random() % text.size();
            switch (random() % 4) {
            case 0: text[at] = alphabet[random() % (sizeof alphabet - 1)]; break;
            case 1: text.erase(at, 1 + random() % 3); break;
            case 2: text.insert(at, 1, alphabet[random() % (sizeof alphabet - 1)]); break;
            default: text = text.substr(0, at); break;
            }
        }
        auto result = json::parse(text);
        if (result) {
            ++parsedCount;
            auto again = json::parse(json::write(*result));
            if (!again || !identical(*result, *again)) stable = false;
        } else {
            ++refused;
            if (result.error().message.find("line") == std::string::npos) stable = false;
        }
    }
    check(stable, std::format("100000 damaged documents are read or refused cleanly ({} read, {} refused)", parsedCount, refused));
    check(parsedCount > 1000 && refused > 1000, "the fuzzing reaches both outcomes");

    int noise = 0;
    for (int i = 0; i < 20000; ++i) {
        std::string text(random() % 64, '\0');
        for (auto &c : text) c = char(random());
        if (json::parse(text)) ++noise;
    }
    check(noise < 20000, "random bytes are almost never JSON");
}

}

int main() {
    values();
    accepted();
    rejected();
    parsing();
    writing();
    roundTrips();
    fuzz();
    return numen::testing::finish("json");
}
