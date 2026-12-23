#pragma once

#include "math.hpp"
#include "name.hpp"
#include "value.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace numen {

enum class TypeKind : std::uint8_t {
    Bool,
    Int8,
    Int16,
    Int32,
    Int64,
    UInt8,
    UInt16,
    UInt32,
    UInt64,
    Float,
    Double,
    String,
    Name,
    Enum,
    Struct,
    Array,
    FixedArray,
};

std::string_view typeKindName(TypeKind kind);

enum FieldFlag : std::uint32_t {
    kFieldTransient = 1u << 0,
    kFieldReadOnly = 1u << 1,
    kFieldHidden = 1u << 2,
    kFieldRequired = 1u << 3,
};

struct Attribute {
    std::string key;
    std::string value;
};

struct TypeInfo;

struct FieldInfo {
    std::string name;
    const TypeInfo *type = nullptr;
    std::size_t offset = 0;
    std::uint32_t flags = 0;
    std::vector<std::string> aliases;
    std::vector<Attribute> attributes;
    std::optional<double> minimum;
    std::optional<double> maximum;
    std::string description;

    bool has(std::uint32_t flag) const { return (flags & flag) == flag; }
    const std::string *attribute(std::string_view key) const;
    bool answersTo(std::string_view key) const;
    void *in(void *object) const { return static_cast<std::byte *>(object) + offset; }
    const void *in(const void *object) const { return static_cast<const std::byte *>(object) + offset; }
};

struct EnumValue {
    std::string name;
    std::int64_t value = 0;
};

struct TypeInfo {
    std::string name;
    TypeKind kind = TypeKind::Struct;
    std::size_t size = 0;
    std::size_t alignment = 0;
    std::uint32_t version = 1;
    std::vector<FieldInfo> fields;
    std::vector<EnumValue> enumerators;
    bool bitFlags = false;
    const TypeInfo *element = nullptr;
    std::size_t count = 0;
    std::vector<Attribute> attributes;
    std::vector<std::string> aliases;
    std::function<void(Value &data, std::uint32_t fromVersion)> upgrade;

    void (*construct)(void *) = nullptr;
    void (*destroy)(void *) = nullptr;
    void (*copy)(void *to, const void *from) = nullptr;
    std::size_t (*arraySize)(const void *) = nullptr;
    void (*arrayResize)(void *, std::size_t) = nullptr;
    void *(*arrayAt)(void *, std::size_t) = nullptr;
    std::int64_t (*enumRead)(const void *) = nullptr;
    void (*enumWrite)(void *, std::int64_t) = nullptr;

    const FieldInfo *field(std::string_view key) const;
    const EnumValue *enumerator(std::string_view key) const;
    const EnumValue *enumerator(std::int64_t value) const;
    const std::string *attribute(std::string_view key) const;
    bool isInteger() const { return kind >= TypeKind::Int8 && kind <= TypeKind::UInt64; }
    bool isSigned() const { return kind >= TypeKind::Int8 && kind <= TypeKind::Int64; }
    bool isFloat() const { return kind == TypeKind::Float || kind == TypeKind::Double; }
    bool isNumber() const { return isInteger() || isFloat(); }
    bool answersTo(std::string_view key) const;
};

const TypeInfo *findType(std::string_view name);
std::vector<const TypeInfo *> registeredTypes();

template <class T>
struct Describe {};

template <class T>
class TypeBuilder;

template <class T>
const TypeInfo &typeOf();

namespace reflection {

std::recursive_mutex &mutex();
void registerType(const TypeInfo *type);

template <class T>
constexpr std::string_view prettyName() {
    std::string_view text = __PRETTY_FUNCTION__;
    std::size_t start = text.find("T = ");
    if (start == std::string_view::npos) return "unnamed";
    start += 4;
    std::size_t end = text.find_first_of("];", start);
    return text.substr(start, end - start);
}

template <class T>
struct IsVector : std::false_type {};
template <class E, class A>
struct IsVector<std::vector<E, A>> : std::true_type {
    using Element = E;
};

template <class T>
struct IsArray : std::false_type {};
template <class E, std::size_t N>
struct IsArray<std::array<E, N>> : std::true_type {
    using Element = E;
    static constexpr std::size_t count = N;
};

template <class T>
concept MemberDescribed = requires(TypeBuilder<T> &builder) { T::describe(builder); };

template <class T>
concept SpecializationDescribed = requires(TypeBuilder<T> &builder) { Describe<T>::describe(builder); };

template <class T>
concept Described = MemberDescribed<T> || SpecializationDescribed<T>;

template <class T>
void callDescribe(TypeBuilder<T> &builder) {
    if constexpr (SpecializationDescribed<T>)
        Describe<T>::describe(builder);
    else
        T::describe(builder);
}

template <class T>
void build(TypeInfo &info);

}

template <class T>
class TypeBuilder {
public:
    explicit TypeBuilder(TypeInfo &info) : info_(info) {}

    TypeBuilder &name(std::string name) {
        info_.name = std::move(name);
        return *this;
    }
    TypeBuilder &version(std::uint32_t version) {
        info_.version = version == 0 ? 1 : version;
        return *this;
    }
    TypeBuilder &upgrade(std::function<void(Value &, std::uint32_t)> function) {
        info_.upgrade = std::move(function);
        return *this;
    }
    TypeBuilder &typeAttribute(std::string key, std::string value = {}) {
        info_.attributes.push_back({std::move(key), std::move(value)});
        return *this;
    }
    TypeBuilder &typeAlias(std::string formerName) {
        info_.aliases.push_back(std::move(formerName));
        return *this;
    }

    template <class M, class C>
        requires std::is_class_v<C>
    TypeBuilder &field(std::string name, M C::*member) {
        static_assert(std::is_same_v<C, T> || std::is_base_of_v<C, T>, "a field must belong to the type or one of its bases");
        static_assert(!std::is_reference_v<M>);
        FieldInfo field;
        field.name = std::move(name);
        field.type = &typeOf<std::remove_cv_t<M>>();
        const T &object = sample();
        field.offset = std::size_t(reinterpret_cast<const std::byte *>(&(object.*member)) -
                                   reinterpret_cast<const std::byte *>(&object));
        if constexpr (std::is_const_v<M>) field.flags |= kFieldReadOnly;
        info_.fields.push_back(std::move(field));
        return *this;
    }

    template <class B>
    TypeBuilder &base() {
        static_assert(std::is_base_of_v<B, T>, "base<B>() needs B to be a base of the type");
        const TypeInfo &baseInfo = typeOf<B>();
        const T &object = sample();
        auto offset = std::size_t(reinterpret_cast<const std::byte *>(static_cast<const B *>(&object)) -
                                  reinterpret_cast<const std::byte *>(&object));
        for (FieldInfo field : baseInfo.fields) {
            field.offset += offset;
            info_.fields.push_back(std::move(field));
        }
        return *this;
    }

    TypeBuilder &alias(std::string formerName) {
        if (auto *f = last()) f->aliases.push_back(std::move(formerName));
        return *this;
    }
    TypeBuilder &flags(std::uint32_t flags) {
        if (auto *f = last()) f->flags |= flags;
        return *this;
    }
    TypeBuilder &transient() { return flags(kFieldTransient); }
    TypeBuilder &required() { return flags(kFieldRequired); }
    TypeBuilder &readOnly() { return flags(kFieldReadOnly); }
    TypeBuilder &hidden() { return flags(kFieldHidden); }
    TypeBuilder &range(double minimum, double maximum) {
        if (auto *f = last()) {
            f->minimum = minimum;
            f->maximum = maximum;
        }
        return *this;
    }
    TypeBuilder &note(std::string text) {
        if (auto *f = last()) f->description = std::move(text);
        return *this;
    }
    TypeBuilder &attribute(std::string key, std::string value = {}) {
        if (auto *f = last()) f->attributes.push_back({std::move(key), std::move(value)});
        return *this;
    }

    TypeBuilder &value(std::string name, T value)
        requires std::is_enum_v<T>
    {
        info_.enumerators.push_back({std::move(name), std::int64_t(value)});
        return *this;
    }
    TypeBuilder &flagsEnum()
        requires std::is_enum_v<T>
    {
        info_.bitFlags = true;
        return *this;
    }

private:
    FieldInfo *last() { return info_.fields.empty() ? nullptr : &info_.fields.back(); }
    const T &sample() {
        if (!sample_) sample_ = std::make_unique<T>();
        return *sample_;
    }

    TypeInfo &info_;
    std::unique_ptr<T> sample_;
};

template <class T>
const TypeInfo &typeOf() {
    using U = std::remove_cv_t<T>;
    if constexpr (!std::is_same_v<U, T>) {
        return typeOf<U>();
    } else {
        static TypeInfo info;
        static std::atomic<int> state{0};
        if (state.load(std::memory_order_acquire) == 2) return info;
        std::lock_guard lock(reflection::mutex());
        if (state.load(std::memory_order_relaxed) == 0) {
            state.store(1, std::memory_order_relaxed);
            reflection::build<U>(info);
            reflection::registerType(&info);
            state.store(2, std::memory_order_release);
        }
        return info;
    }
}

namespace reflection {

template <class T>
void build(TypeInfo &info) {
    info.size = sizeof(T);
    info.alignment = alignof(T);
    if constexpr (std::is_default_constructible_v<T>) info.construct = [](void *p) { ::new (p) T(); };
    info.destroy = [](void *p) { static_cast<T *>(p)->~T(); };
    if constexpr (std::is_copy_assignable_v<T>)
        info.copy = [](void *to, const void *from) { *static_cast<T *>(to) = *static_cast<const T *>(from); };

    if constexpr (std::is_same_v<T, bool>) {
        info.kind = TypeKind::Bool;
        info.name = "bool";
    } else if constexpr (std::is_integral_v<T>) {
        constexpr bool isSigned = std::is_signed_v<T>;
        if constexpr (sizeof(T) == 1) {
            info.kind = isSigned ? TypeKind::Int8 : TypeKind::UInt8;
        } else if constexpr (sizeof(T) == 2) {
            info.kind = isSigned ? TypeKind::Int16 : TypeKind::UInt16;
        } else if constexpr (sizeof(T) == 4) {
            info.kind = isSigned ? TypeKind::Int32 : TypeKind::UInt32;
        } else {
            static_assert(sizeof(T) == 8);
            info.kind = isSigned ? TypeKind::Int64 : TypeKind::UInt64;
        }
        info.name = std::string(typeKindName(info.kind));
    } else if constexpr (std::is_same_v<T, float>) {
        info.kind = TypeKind::Float;
        info.name = "float";
    } else if constexpr (std::is_same_v<T, double>) {
        info.kind = TypeKind::Double;
        info.name = "double";
    } else if constexpr (std::is_same_v<T, std::string>) {
        info.kind = TypeKind::String;
        info.name = "string";
    } else if constexpr (std::is_same_v<T, Name>) {
        info.kind = TypeKind::Name;
        info.name = "name";
    } else if constexpr (std::is_enum_v<T>) {
        info.kind = TypeKind::Enum;
        info.name = std::string(prettyName<T>());
        info.enumRead = [](const void *p) { return std::int64_t(*static_cast<const T *>(p)); };
        info.enumWrite = [](void *p, std::int64_t v) {
            *static_cast<T *>(p) = static_cast<T>(static_cast<std::underlying_type_t<T>>(v));
        };
        if constexpr (Described<T>) {
            TypeBuilder<T> builder(info);
            callDescribe(builder);
        }
    } else if constexpr (IsVector<T>::value) {
        using E = typename IsVector<T>::Element;
        info.kind = TypeKind::Array;
        info.element = &typeOf<E>();
        info.name = "array<" + info.element->name + ">";
        info.arraySize = [](const void *p) { return static_cast<const T *>(p)->size(); };
        info.arrayResize = [](void *p, std::size_t n) { static_cast<T *>(p)->resize(n); };
        info.arrayAt = [](void *p, std::size_t i) -> void * { return &(*static_cast<T *>(p))[i]; };
    } else if constexpr (IsArray<T>::value) {
        using E = typename IsArray<T>::Element;
        info.kind = TypeKind::FixedArray;
        info.element = &typeOf<E>();
        info.count = IsArray<T>::count;
        info.name = "array<" + info.element->name + "," + std::to_string(info.count) + ">";
        info.arraySize = [](const void *) { return IsArray<T>::count; };
        info.arrayAt = [](void *p, std::size_t i) -> void * { return &(*static_cast<T *>(p))[i]; };
    } else if constexpr (Described<T>) {
        info.kind = TypeKind::Struct;
        info.name = std::string(prettyName<T>());
        TypeBuilder<T> builder(info);
        callDescribe(builder);
    } else {
        static_assert(Described<T>, "this type cannot be reflected: give it a static describe(TypeBuilder<T> &) "
                                    "function or specialise numen::Describe<T>");
    }
}

}

template <>
struct Describe<Vec2> {
    static void describe(TypeBuilder<Vec2> &t) { t.name("Vec2").field("x", &Vec2::x).field("y", &Vec2::y); }
};

template <>
struct Describe<Vec3> {
    static void describe(TypeBuilder<Vec3> &t) {
        t.name("Vec3").field("x", &Vec3::x).field("y", &Vec3::y).field("z", &Vec3::z);
    }
};

template <>
struct Describe<Vec4> {
    static void describe(TypeBuilder<Vec4> &t) {
        t.name("Vec4").field("x", &Vec4::x).field("y", &Vec4::y).field("z", &Vec4::z).field("w", &Vec4::w);
    }
};

template <>
struct Describe<Quat> {
    static void describe(TypeBuilder<Quat> &t) {
        t.name("Quat").field("x", &Quat::x).field("y", &Quat::y).field("z", &Quat::z).field("w", &Quat::w);
    }
};

template <>
struct Describe<Mat4> {
    static void describe(TypeBuilder<Mat4> &t) { t.name("Mat4").field("m", &Mat4::m); }
};

template <>
struct Describe<Transform> {
    static void describe(TypeBuilder<Transform> &t) {
        t.name("Transform")
            .field("position", &Transform::position)
            .field("rotation", &Transform::rotation)
            .field("scale", &Transform::scale);
    }
};

template <>
struct Describe<Bounds3> {
    static void describe(TypeBuilder<Bounds3> &t) {
        t.name("Bounds3").field("lower", &Bounds3::lower).field("upper", &Bounds3::upper);
    }
};

}
