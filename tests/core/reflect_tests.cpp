#include "../check.hpp"
#include "reflect.hpp"
#include "serialize.hpp"

#include <cstddef>
#include <format>
#include <thread>
#include <vector>

using namespace numen;
using numen::testing::check;

namespace game {

enum class Element { Fire, Water, Earth = 7 };

struct Stats {
    int strength = 10;
    float speed = 1.5f;
    int seed = 42;

    static void describe(TypeBuilder<Stats> &t) {
        t.name("Stats")
            .field("strength", &Stats::strength)
            .range(0, 100)
            .note("how hard it hits")
            .attribute("editor", "slider")
            .field("speed", &Stats::speed)
            .alias("velocity")
            .field("seed", &Stats::seed)
            .readOnly();
    }
};

struct Constant {
    const int seed = 42;
    static void describe(TypeBuilder<Constant> &t) { t.name("Constant").field("seed", &Constant::seed); }
};

struct Base {
    int baseValue = 1;
    std::string baseName = "base";
    static void describe(TypeBuilder<Base> &t) {
        t.name("Base").field("baseValue", &Base::baseValue).field("baseName", &Base::baseName);
    }
};

struct Derived : Base {
    virtual ~Derived() = default;
    double extra = 2.5;
    static void describe(TypeBuilder<Derived> &t) { t.name("Derived").base<Base>().field("extra", &Derived::extra); }
};

struct Tree {
    std::string label;
    std::vector<Tree> children;
    static void describe(TypeBuilder<Tree> &t) { t.name("Tree").field("label", &Tree::label).field("children", &Tree::children); }
};

struct Everything {
    bool flag = false;
    std::int8_t i8 = 0;
    std::int16_t i16 = 0;
    std::int32_t i32 = 0;
    std::int64_t i64 = 0;
    std::uint8_t u8 = 0;
    std::uint16_t u16 = 0;
    std::uint32_t u32 = 0;
    std::uint64_t u64 = 0;
    float f = 0;
    double d = 0;
    std::string text;
    Name tag;
    Element element = Element::Fire;
    Stats stats;
    std::vector<int> numbers;
    std::array<float, 3> triple{};
    Vec3 position;
    Quat rotation;
    Transform transform;
    int cache = 0;
};

}

template <>
struct numen::Describe<game::Element> {
    static void describe(TypeBuilder<game::Element> &t) {
        t.name("Element").value("fire", game::Element::Fire).value("water", game::Element::Water).value("earth", game::Element::Earth);
    }
};

template <>
struct numen::Describe<game::Everything> {
    static void describe(TypeBuilder<game::Everything> &t) {
        using E = game::Everything;
        t.name("Everything")
            .version(3)
            .typeAttribute("category", "test")
            .field("flag", &E::flag)
            .field("i8", &E::i8)
            .field("i16", &E::i16)
            .field("i32", &E::i32)
            .field("i64", &E::i64)
            .field("u8", &E::u8)
            .field("u16", &E::u16)
            .field("u32", &E::u32)
            .field("u64", &E::u64)
            .field("f", &E::f)
            .field("d", &E::d)
            .field("text", &E::text)
            .field("tag", &E::tag)
            .field("element", &E::element)
            .field("stats", &E::stats)
            .field("numbers", &E::numbers)
            .field("triple", &E::triple)
            .field("position", &E::position)
            .field("rotation", &E::rotation)
            .field("transform", &E::transform)
            .field("cache", &E::cache)
            .transient()
            .hidden();
    }
};

struct Lazy {
    int value = 0;
    static void describe(TypeBuilder<Lazy> &t) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        t.name("Lazy").field("value", &Lazy::value);
    }
};

namespace {

void builtins() {
    check(typeOf<bool>().kind == TypeKind::Bool && typeOf<bool>().name == "bool", "bool");
    check(typeOf<std::int16_t>().kind == TypeKind::Int16 && typeOf<std::uint64_t>().kind == TypeKind::UInt64, "integers");
    check(typeOf<float>().isFloat() && typeOf<int>().isSigned() && !typeOf<unsigned>().isSigned(), "number traits");
    check(typeOf<std::string>().kind == TypeKind::String && typeOf<Name>().kind == TypeKind::Name, "strings and names");
    check(typeOf<const int>().kind == TypeKind::Int32 && &typeOf<const int>() == &typeOf<int>(), "const types are the same type");
    auto &vector = typeOf<std::vector<std::string>>();
    check(vector.kind == TypeKind::Array && vector.element == &typeOf<std::string>() && vector.name == "array<string>",
          "vectors are arrays");
    auto &array = typeOf<std::array<double, 4>>();
    check(array.kind == TypeKind::FixedArray && array.count == 4 && array.name == "array<double,4>", "std::array is a fixed array");
    auto &vec3 = typeOf<Vec3>();
    check(vec3.name == "Vec3" && vec3.fields.size() == 3 && vec3.fields[2].name == "z" && vec3.fields[2].offset == 8,
          "math types are described");
    check(typeOf<Transform>().fields[1].type == &typeOf<Quat>(), "nested math types");
    check(typeOf<Mat4>().fields[0].type->kind == TypeKind::FixedArray, "a matrix is sixteen floats");
}

void structs() {
    using game::Everything;
    auto &type = typeOf<Everything>();
    check(type.name == "Everything" && type.kind == TypeKind::Struct && type.version == 3, "a described struct");
    check(type.size == sizeof(Everything) && type.alignment == alignof(Everything), "size and alignment");
    check(type.fields.size() == 21, "every field is listed");
    check(type.field("i64")->offset == offsetof(Everything, i64) && type.field("text")->offset == offsetof(Everything, text) &&
              type.field("transform")->offset == offsetof(Everything, transform),
          "field offsets match offsetof");
    check(type.field("cache")->has(kFieldTransient) && type.field("cache")->has(kFieldHidden), "field flags");
    check(*type.attribute("category") == "test" && type.attribute("missing") == nullptr, "type attributes");
    check(findType("Everything") == &type, "described types are registered by name");
    check(findType("NoSuchType") == nullptr, "unknown names find nothing");

    auto &stats = typeOf<game::Stats>();
    auto *strength = stats.field("strength");
    check(strength->minimum == 0 && strength->maximum == 100 && strength->description == "how hard it hits", "range and note");
    check(*strength->attribute("editor") == "slider", "field attributes");
    check(stats.field("velocity") == stats.field("speed"), "a field answers to its alias");
    check(stats.field("seed")->has(kFieldReadOnly), "a field can be marked read-only");
    auto &constant = typeOf<game::Constant>();
    check(constant.field("seed")->has(kFieldReadOnly) && constant.copy == nullptr && constant.construct != nullptr,
          "a const field is read-only and its type cannot be copied");

    auto &element = typeOf<game::Element>();
    check(element.kind == TypeKind::Enum && element.enumerators.size() == 3, "an enum lists its values");
    check(element.enumerator("earth")->value == 7 && element.enumerator(1)->name == "water" && !element.enumerator(3),
          "enum values by name and number");
    game::Element e = game::Element::Fire;
    element.enumWrite(&e, 7);
    check(e == game::Element::Earth && element.enumRead(&e) == 7, "enums are read and written through the description");

    auto &derived = typeOf<game::Derived>();
    check(derived.fields.size() == 3 && derived.fields[0].name == "baseValue" && derived.fields[2].name == "extra",
          "a base type's fields come first");
    game::Derived object;
    check(derived.fields[0].in(&object) == static_cast<void *>(&object.baseValue) &&
              derived.fields[1].in(&object) == static_cast<void *>(&object.baseName),
          "base field offsets account for the base's place");

    auto &tree = typeOf<game::Tree>();
    check(tree.fields[1].type->element == &tree, "a type can hold an array of itself");
}

void generic() {
    auto &type = typeOf<game::Everything>();
    alignas(game::Everything) std::byte storage[sizeof(game::Everything)];
    type.construct(storage);
    auto *made = std::launder(reinterpret_cast<game::Everything *>(storage));
    check(made->stats.strength == 10 && made->text.empty(), "a type can be constructed through its description");
    made->text = "copied";
    game::Everything target;
    type.copy(&target, made);
    check(target.text == "copied", "a type can be copied through its description");
    type.destroy(storage);

    game::Everything e;
    e.stats.strength = 33;
    e.position = {1, 2, 3};
    check(fieldValue(&e, type, "stats.strength").asInt() == 33, "a nested field is read by path");
    check(fieldValue(&e, type, "position.y").asDouble() == 2, "a math field is read by path");
    check(fieldValue(&e, type, "stats.nothing").isNull(), "a missing path reads as null");
    check(setFieldValue(&e, type, "stats.strength", Value(50)).ok() && e.stats.strength == 50, "a field is set by path");
    auto outside = setFieldValue(&e, type, "stats.strength", Value(500));
    check(!outside && outside.error().code == Errc::OutOfRange && e.stats.strength == 50, "a value outside the range is refused");
    check(!setFieldValue(&e, type, "stats.seed", Value(1)), "a read-only field cannot be set");
    check(!setFieldValue(&e, type, "stats.strength", Value("strong")), "a value of the wrong kind is refused");
    check(setFieldValue(&e, type, "element", Value("water")).ok() && e.element == game::Element::Water, "an enum is set by name");
    check(setFieldValue(&e, type, "tag", Value("hero")).ok() && e.tag == Name("hero"), "a name is set from text");
    check(!setFieldValue(&e, type, "nothing", Value(1)), "an unknown field cannot be set");
}

void threads() {
    std::vector<std::thread> threads;
    std::vector<const TypeInfo *> seen(16);
    for (int i = 0; i < 16; ++i) threads.emplace_back([&seen, i] { seen[std::size_t(i)] = &typeOf<Lazy>(); });
    for (auto &t : threads) t.join();
    bool same = true;
    for (auto *s : seen) same = same && s == seen[0] && s->fields.size() == 1;
    check(same, "sixteen threads asking for a new type see one complete description");
    int registered = 0;
    for (auto *type : registeredTypes()) registered += type->name == "Lazy" ? 1 : 0;
    check(registered == 1, "a type is registered once");
}

}

int main() {
    builtins();
    structs();
    generic();
    threads();
    return numen::testing::finish("reflect");
}
