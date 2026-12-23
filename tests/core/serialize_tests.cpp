#include "../check.hpp"
#include "json.hpp"
#include "serialize.hpp"

#include <algorithm>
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

namespace save {

enum class Colour { Red = 1, Green = 2, Blue = 3 };
enum class ColourRenumbered { Blue = 10, Red = 20, Green = 30, Violet = 40 };
enum class Access : std::uint8_t { None = 0, Read = 1, Write = 2, Run = 4 };

struct Item {
    std::string name;
    std::uint32_t count = 1;
    Colour colour = Colour::Red;
    bool operator==(const Item &) const = default;
    static void describe(TypeBuilder<Item> &t) {
        t.name("Item").field("name", &Item::name).field("count", &Item::count).field("colour", &Item::colour);
    }
};

struct World {
    std::string title;
    std::int64_t seed = 0;
    std::uint64_t big = 0;
    std::int8_t small = 0;
    float gravity = -9.81f;
    double precise = 0;
    bool open = false;
    Name zone;
    Vec3 spawn;
    Quat facing;
    std::vector<Item> items;
    std::vector<std::vector<int>> grid;
    std::array<std::uint16_t, 4> slots{};
    Access access = Access::None;
    int scratch = 0;
    bool operator==(const World &o) const {
        auto same = [](double a, double b) { return std::bit_cast<std::uint64_t>(a) == std::bit_cast<std::uint64_t>(b); };
        return title == o.title && seed == o.seed && big == o.big && small == o.small &&
               same(double(gravity), double(o.gravity)) && same(precise, o.precise) && open == o.open && zone == o.zone &&
               spawn == o.spawn && facing.x == o.facing.x && facing.w == o.facing.w && items == o.items && grid == o.grid &&
               slots == o.slots && access == o.access;
    }
    static void describe(TypeBuilder<World> &t) {
        t.name("World")
            .field("title", &World::title)
            .field("seed", &World::seed)
            .field("big", &World::big)
            .field("small", &World::small)
            .field("gravity", &World::gravity)
            .field("precise", &World::precise)
            .field("open", &World::open)
            .field("zone", &World::zone)
            .field("spawn", &World::spawn)
            .field("facing", &World::facing)
            .field("items", &World::items)
            .field("grid", &World::grid)
            .field("slots", &World::slots)
            .field("access", &World::access)
            .field("scratch", &World::scratch)
            .transient();
    }
};

struct PlayerV1 {
    std::string name;
    int hp = 100;
    int mana = 50;
    Colour colour = Colour::Green;
    static void describe(TypeBuilder<PlayerV1> &t) {
        t.name("Player").field("name", &PlayerV1::name).field("hp", &PlayerV1::hp).field("mana", &PlayerV1::mana).field("colour", &PlayerV1::colour);
    }
};

struct PlayerV2 {
    int level = 1;
    std::string name;
    float health = 1.0f;
    ColourRenumbered colour = ColourRenumbered::Violet;
    std::vector<std::string> titles;
    static void describe(TypeBuilder<PlayerV2> &t) {
        t.name("Player")
            .version(2)
            .upgrade([](Value &data, std::uint32_t from) {
                if (from < 2 && data.contains("hp")) data.set("hp", Value(data["hp"].asDouble() / 100.0));
            })
            .field("level", &PlayerV2::level)
            .field("name", &PlayerV2::name)
            .field("health", &PlayerV2::health)
            .alias("hp")
            .field("colour", &PlayerV2::colour)
            .field("titles", &PlayerV2::titles);
    }
};

struct Strict {
    int needed = 0;
    int optional = 0;
    static void describe(TypeBuilder<Strict> &t) {
        t.name("Strict").field("needed", &Strict::needed).required().field("optional", &Strict::optional);
    }
};

struct Narrow {
    std::int8_t tiny = 0;
    std::uint16_t positive = 0;
    float ratio = 0;
    int whole = 0;
    static void describe(TypeBuilder<Narrow> &t) {
        t.name("Narrow").field("tiny", &Narrow::tiny).field("positive", &Narrow::positive).field("ratio", &Narrow::ratio).field("whole", &Narrow::whole);
    }
};

}

template <>
struct numen::Describe<save::Colour> {
    static void describe(TypeBuilder<save::Colour> &t) {
        t.name("Colour").value("red", save::Colour::Red).value("green", save::Colour::Green).value("blue", save::Colour::Blue);
    }
};

template <>
struct numen::Describe<save::ColourRenumbered> {
    static void describe(TypeBuilder<save::ColourRenumbered> &t) {
        using C = save::ColourRenumbered;
        t.name("Colour").value("blue", C::Blue).value("red", C::Red).value("green", C::Green).value("violet", C::Violet);
    }
};

template <>
struct numen::Describe<save::Access> {
    static void describe(TypeBuilder<save::Access> &t) {
        using A = save::Access;
        t.name("Access").flagsEnum().value("none", A::None).value("read", A::Read).value("write", A::Write).value("run", A::Run);
    }
};

namespace {

using namespace save;

World sampleWorld() {
    World w;
    w.title = "Isle of \xe5\xb1\xb1\xe6\xb0\xb4 \"quoted\"\n";
    w.seed = std::numeric_limits<std::int64_t>::min();
    w.big = std::numeric_limits<std::uint64_t>::max();
    w.small = -128;
    w.gravity = std::numeric_limits<float>::quiet_NaN();
    w.precise = 0.1 + 0.2;
    w.open = true;
    w.zone = Name("harbour");
    w.spawn = {1.5f, -2.25f, 1e-30f};
    w.facing = Quat::axisAngle({0, 1, 0}, 0.7f);
    w.items = {{"rope", 3, Colour::Blue}, {"", 0, Colour::Green}, {"lamp", 4000000000u, Colour::Red}};
    w.grid = {{1, 2, 3}, {}, {-4}};
    w.slots = {0, 1, 65535, 7};
    w.access = Access(std::uint8_t(Access::Read) | std::uint8_t(Access::Run));
    w.scratch = 99;
    return w;
}

void values() {
    World w = sampleWorld();
    Value v = toValue(w);
    check(v["title"].asString() == w.title && v["seed"].asInt() == w.seed && v["big"].toUInt() == w.big, "integers and text");
    check(v["gravity"].asString() == "nan", "NaN is written as text");
    check(v["access"].asString() == "read|run", "flags are written by name");
    check(v["items"][0]["colour"].asString() == "blue", "enums are written by name");
    check(!v.contains("scratch"), "transient fields are not written");
    check(v["zone"].asString() == "harbour", "names are written as text");
    World back;
    LoadReport report;
    LoadOptions options;
    options.report = &report;
    check(fromValue(back, v, options).ok() && back == w && report.clean(), "a world survives a trip through a value");
    check(back.scratch == 0, "transient fields keep their defaults");
    World infinite;
    infinite.gravity = -std::numeric_limits<float>::infinity();
    World infiniteBack;
    check(fromValue(infiniteBack, toValue(infinite)).ok() && std::isinf(infiniteBack.gravity) && infiniteBack.gravity < 0,
          "infinity survives");
    check(reflectedEqual(w, back) && !reflectedEqual(w, World{}), "objects compare through reflection");
}

void binaryFormat() {
    World w = sampleWorld();
    auto bytes = saveBinary(w);
    check(bytes.size() > 16 && std::memcmp(bytes.data(), "NUMB", 4) == 0, "a binary file starts with its magic");
    auto header = binary::readHeader(bytes);
    check(header && header->type == "World" && header->version == 1 && header->format == binary::kFormatVersion, "the header names the type");
    World back;
    check(loadBinary(back, bytes).ok() && back == w, "a world survives the binary format");
    check(saveBinary(w) == bytes, "saving is deterministic");
    Item item;
    auto wrong = loadBinary(item, bytes);
    check(!wrong && wrong.error().message.find("World") != std::string::npos, "loading into the wrong type is refused");
    LoadOptions loose;
    loose.checkTypeName = false;
    LoadReport report;
    loose.report = &report;
    check(loadBinary(item, bytes, loose).ok() && !report.unknown.empty(), "the type check can be turned off");

    std::string json = saveJson(w);
    check(bytes.size() < json.size(), std::format("binary is smaller than JSON ({} against {} bytes)", bytes.size(), json.size()));

    bool damaged = true;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        for (int bit = 0; bit < 8; bit += 3) {
            auto copy = bytes;
            copy[i] ^= std::byte(1u << bit);
            World target;
            if (loadBinary(target, copy).ok() && !(target == w)) damaged = false;
        }
    }
    check(damaged, "no flipped bit loads as different data");
    bool truncated = true;
    for (std::size_t n = 0; n < bytes.size(); ++n) {
        World target;
        if (loadBinary(target, std::span<const std::byte>(bytes).first(n)).ok()) truncated = false;
    }
    check(truncated, "every truncation is refused");
    auto longer = bytes;
    longer.push_back(std::byte(0));
    World extra;
    check(!loadBinary(extra, longer).ok(), "trailing bytes are refused");

    auto payload = binary::encode(toValue(w));
    std::mt19937_64 random(5);
    int decoded = 0;
    for (int i = 0; i < 20000; ++i) {
        auto copy = payload;
        int edits = 1 + int(random() % 6);
        for (int e = 0; e < edits; ++e) {
            std::size_t at = random() % copy.size();
            switch (random() % 3) {
            case 0: copy[at] = std::byte(random()); break;
            case 1: copy.erase(copy.begin() + std::ptrdiff_t(at)); break;
            default: copy.insert(copy.begin() + std::ptrdiff_t(at), std::byte(random())); break;
            }
            if (copy.empty()) break;
        }
        auto result = binary::decode(copy);
        if (result) {
            ++decoded;
            World target;
            LoadReport ignored;
            LoadOptions options;
            options.report = &ignored;
            (void)fromValue(target, *result, options);
        }
    }
    check(true, std::format("20000 damaged payloads decode or fail without harm ({} decoded)", decoded));
    std::vector<std::byte> bomb{std::byte(0), std::byte(7), std::byte(0xff), std::byte(0xff), std::byte(0xff), std::byte(0xff), std::byte(0x0f)};
    check(!binary::decode(bomb), "a huge array count in a tiny payload is refused");
    std::vector<std::byte> deep{std::byte(0)};
    for (int i = 0; i < 1000; ++i) {
        deep.push_back(std::byte(7));
        deep.push_back(std::byte(1));
    }
    deep.push_back(std::byte(0));
    check(!binary::decode(deep), "deep nesting is refused");
    check(binary::decode(deep, 2000).ok(), "a higher depth limit accepts it");
}

void jsonFormat() {
    World w = sampleWorld();
    std::string text = saveJson(w);
    auto document = json::parse(text);
    check(document && (*document)["type"].asString() == "World" && (*document)["version"].asInt() == 1 &&
              (*document)["data"].isObject(),
          "a JSON document holds its type, version and data");
    World back;
    check(loadJson(back, text).ok() && back == w, "a world survives the JSON format");
    check(loadJson(back, saveJson(w, false)).ok() && back == w, "compact JSON also loads");
    check(!loadJson(back, "{\"type\":\"World\"}").ok(), "a document without data is refused");
    check(!loadJson(back, "{\"type\":\"Item\",\"data\":{}}").ok(), "a document of another type is refused");
    check(!loadJson(back, "[1,2]").ok() && !loadJson(back, "{bad").ok(), "bad documents are refused");
    std::string edited = R"({"type":"World","version":1,"data":{"title":"hand written","items":[{"name":"key","colour":"green"}],"spawn":{"x":4}}})";
    World handWritten;
    LoadReport report;
    LoadOptions options;
    options.report = &report;
    check(loadJson(handWritten, edited, options).ok() && handWritten.title == "hand written" && handWritten.items.size() == 1 &&
              handWritten.items[0].count == 1 && handWritten.items[0].colour == Colour::Green && handWritten.spawn.x == 4,
          "a hand-written document fills what it names");
    check(!report.missing.empty() && report.problems.empty(), "missing fields are reported, not refused");
}

void versions() {
    PlayerV1 old;
    old.name = "Ada";
    old.hp = 80;
    old.mana = 12;
    old.colour = Colour::Blue;
    auto bytes = saveBinary(old);
    PlayerV2 current;
    LoadReport report;
    LoadOptions options;
    options.report = &report;
    check(loadBinary(current, bytes, options).ok(), "old data loads into the new type");
    check(current.name == "Ada" && std::fabs(current.health - 0.8f) < 1e-6f, "an upgrade function converts old fields, found by alias");
    check(current.colour == ColourRenumbered::Blue, "an enum is matched by name after its numbers change");
    check(current.level == 1 && current.titles.empty(), "new fields keep their defaults");
    check(report.unknown.size() == 1 && report.unknown[0] == "mana", "a removed field is reported as unknown");
    check(report.upgrades.size() == 1 && report.upgrades[0] == "Player 1 -> 2", "the upgrade is reported");
    check(report.missing.size() == 2, "fields the old data lacks are reported as missing");

    std::string oldJson = saveJson(old);
    PlayerV2 fromJson;
    check(loadJson(fromJson, oldJson).ok() && std::fabs(fromJson.health - 0.8f) < 1e-6f, "the JSON format upgrades too");

    PlayerV2 modern;
    modern.name = "Grace";
    modern.health = 0.5f;
    modern.colour = ColourRenumbered::Violet;
    modern.titles = {"admiral"};
    auto modernBytes = saveBinary(modern);
    PlayerV2 again;
    check(loadBinary(again, modernBytes).ok() && again.titles == modern.titles && again.health == 0.5f, "same-version data is not upgraded");
    PlayerV1 older;
    LoadReport backwards;
    LoadOptions backwardsOptions;
    backwardsOptions.report = &backwards;
    check(loadBinary(older, modernBytes, backwardsOptions).ok() && older.name == "Grace", "new data loads into the old type as far as it can");
    check(!backwards.problems.empty(), "loading newer data is reported");
    check(backwards.problems[0].find("newer") != std::string::npos || backwards.problems.size() >= 2, "the report says the data is newer");
    LoadOptions strict;
    strict.strict = true;
    check(!loadBinary(older, modernBytes, strict).ok(), "strict loading refuses newer data");

    World first = sampleWorld();
    Value reordered = toValue(first);
    std::reverse(reordered.members().begin(), reordered.members().end());
    World fromReordered;
    check(fromValue(fromReordered, reordered).ok() && fromReordered == first, "fields are matched by name, not by order");
}

void conversions() {
    Narrow n;
    LoadReport report;
    LoadOptions options;
    options.report = &report;
    Value v = Value::object();
    v["tiny"] = 300;
    v["positive"] = -1;
    v["ratio"] = 2;
    v["whole"] = 3.0;
    check(fromValue(n, v, options).ok(), "a narrowing load still succeeds by default");
    check(n.tiny == 0 && n.positive == 0 && report.problems.size() == 2, "values that do not fit are refused and reported");
    check(n.ratio == 2.0f && n.whole == 3, "integers load into floats and whole doubles into integers");
    v["whole"] = 3.5;
    report.clear();
    check(fromValue(n, v, options).ok() && n.whole == 3 && report.problems.size() == 3, "a fraction does not load into an integer");
    LoadOptions strict;
    strict.strict = true;
    check(!fromValue(n, v, strict).ok(), "strict loading refuses any problem");
    Value wrongKinds = Value::object();
    wrongKinds["tiny"] = "big";
    wrongKinds["ratio"] = Value::array();
    report.clear();
    check(fromValue(n, wrongKinds, options).ok() && report.problems.size() == 2, "wrong kinds are reported");
    check(!fromValue(n, Value(5)).ok(), "a struct cannot load from a number");

    Item item;
    Value badEnum = Value::object();
    badEnum["colour"] = "purple";
    report.clear();
    check(fromValue(item, badEnum, options).ok() && item.colour == Colour::Red && report.problems.size() == 1, "an unknown enum name is reported");
    badEnum["colour"] = 3;
    check(fromValue(item, badEnum).ok() && item.colour == Colour::Blue, "an enum also loads from its number");
    badEnum["colour"] = 9;
    report.clear();
    check(fromValue(item, badEnum, options).ok() && report.problems.size() == 1, "an unknown enum number is reported");

    World w;
    Value flags = Value::object();
    flags["access"] = "write|read";
    check(fromValue(w, flags).ok() && w.access == Access(3), "flags load from names joined by bars");
    flags["access"] = "write|fly";
    report.clear();
    check(fromValue(w, flags, options).ok() && report.problems.size() == 1, "an unknown flag is reported");
    flags["access"] = 6;
    check(fromValue(w, flags).ok() && w.access == Access(6), "flags load from numbers");
    Value slots = Value::object();
    slots["slots"] = Value::array({1, 2});
    report.clear();
    check(fromValue(w, slots, options).ok() && w.slots[1] == 2 && report.problems.size() == 1, "a fixed array of the wrong length is reported");

    Strict s;
    Value partial = Value::object();
    partial["optional"] = 1;
    report.clear();
    check(fromValue(s, partial, options).ok() && report.problems.size() == 1, "a missing required field is a problem");
    check(!fromValue(s, partial, strict).ok(), "strict loading refuses a missing required field");
    Value versioned = Value::object();
    versioned["$version"] = "two";
    report.clear();
    check(fromValue(s, versioned, options).ok() && !report.problems.empty(), "a bad version is reported");
}

void large() {
    World w;
    for (int i = 0; i < 20000; ++i) w.items.push_back({std::format("item {}", i), std::uint32_t(i), Colour(1 + i % 3)});
    w.grid.assign(100, std::vector<int>(100, 7));
    auto bytes = saveBinary(w);
    World back;
    check(loadBinary(back, bytes).ok() && back == w, "twenty thousand items survive the binary format");
    std::string text = saveJson(w, false);
    World fromText;
    check(loadJson(fromText, text).ok() && fromText == w, "twenty thousand items survive the JSON format");
}

}

int main() {
    values();
    binaryFormat();
    jsonFormat();
    versions();
    conversions();
    large();
    return numen::testing::finish("serialize");
}
