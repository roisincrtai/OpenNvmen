#pragma once

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace numen {

struct Member;

class Value {
public:
    enum class Kind : std::uint8_t { Null, Bool, Int, UInt, Double, String, Array, Object };

    using Array = std::vector<Value>;
    using Object = std::vector<Member>;

    Value();
    Value(std::nullptr_t);
    Value(bool b);
    Value(int i);
    Value(long i);
    Value(long long i);
    Value(unsigned i);
    Value(unsigned long u);
    Value(unsigned long long u);
    Value(double d);
    Value(float f);
    Value(const char *s);
    Value(std::string_view s);
    Value(std::string s);
    Value(Array a);
    Value(Object o);
    Value(const Value &other);
    Value(Value &&other) noexcept;
    Value &operator=(const Value &other);
    Value &operator=(Value &&other) noexcept;
    ~Value();

    static Value array();
    static Value object();
    static Value array(std::initializer_list<Value> items);

    Kind kind() const { return Kind(data_.index()); }
    bool isNull() const { return kind() == Kind::Null; }
    bool isBool() const { return kind() == Kind::Bool; }
    bool isInt() const { return kind() == Kind::Int; }
    bool isUInt() const { return kind() == Kind::UInt; }
    bool isInteger() const { return isInt() || isUInt(); }
    bool isDouble() const { return kind() == Kind::Double; }
    bool isNumber() const { return isInteger() || isDouble(); }
    bool isString() const { return kind() == Kind::String; }
    bool isArray() const { return kind() == Kind::Array; }
    bool isObject() const { return kind() == Kind::Object; }

    bool asBool(bool fallback = false) const;
    std::optional<std::int64_t> toInt() const;
    std::optional<std::uint64_t> toUInt() const;
    std::optional<double> toDouble() const;
    std::int64_t asInt(std::int64_t fallback = 0) const { return toInt().value_or(fallback); }
    std::uint64_t asUInt(std::uint64_t fallback = 0) const { return toUInt().value_or(fallback); }
    double asDouble(double fallback = 0) const { return toDouble().value_or(fallback); }
    std::string_view asString(std::string_view fallback = {}) const;

    const std::string &string() const { return std::get<std::string>(data_); }
    std::string &string() { return std::get<std::string>(data_); }
    const Array &items() const { return std::get<Array>(data_); }
    Array &items() { return std::get<Array>(data_); }
    const Object &members() const { return std::get<Object>(data_); }
    Object &members() { return std::get<Object>(data_); }

    std::size_t size() const;
    const Value &operator[](std::size_t index) const;
    Value &operator[](std::size_t index);
    const Value *find(std::string_view key) const;
    Value *find(std::string_view key);
    const Value &operator[](std::string_view key) const;
    Value &operator[](std::string_view key);
    bool contains(std::string_view key) const { return find(key) != nullptr; }
    bool erase(std::string_view key);
    bool rename(std::string_view from, std::string_view to);

    Value &push(Value value);
    Value &set(std::string_view key, Value value);
    Value &append(std::string_view key, Value value);

    bool operator==(const Value &other) const;

    std::uint64_t hash() const;

private:
    void setUnsigned(std::uint64_t u);
    std::variant<std::monostate, bool, std::int64_t, std::uint64_t, double, std::string, Array, Object> data_;
};

struct Member {
    std::string key;
    Value value;
    bool operator==(const Member &) const = default;
};

inline Value::Value() = default;
inline Value::Value(std::nullptr_t) {}
inline Value::Value(bool b) : data_(b) {}
inline Value::Value(int i) : data_(std::int64_t(i)) {}
inline Value::Value(long i) : data_(std::int64_t(i)) {}
inline Value::Value(long long i) : data_(std::int64_t(i)) {}
inline Value::Value(unsigned i) : data_(std::int64_t(i)) {}
inline Value::Value(unsigned long u) { setUnsigned(std::uint64_t(u)); }
inline Value::Value(unsigned long long u) { setUnsigned(std::uint64_t(u)); }
inline Value::Value(double d) : data_(d) {}
inline Value::Value(float f) : data_(double(f)) {}
inline Value::Value(const char *s) : data_(std::string(s)) {}
inline Value::Value(std::string_view s) : data_(std::string(s)) {}
inline Value::Value(std::string s) : data_(std::move(s)) {}
inline Value::Value(Array a) : data_(std::move(a)) {}
inline Value::Value(Object o) : data_(std::move(o)) {}
inline Value::Value(const Value &other) = default;
inline Value::Value(Value &&other) noexcept = default;
inline Value &Value::operator=(const Value &other) = default;
inline Value &Value::operator=(Value &&other) noexcept = default;
inline Value::~Value() = default;
inline Value Value::array() { return Value(Array{}); }
inline Value Value::object() { return Value(Object{}); }
inline Value Value::array(std::initializer_list<Value> items) { return Value(Array(items)); }

std::string_view valueKindName(Value::Kind kind);

}
