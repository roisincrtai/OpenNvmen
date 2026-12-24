#include "value.hpp"

#include "hash.hpp"

#include <bit>
#include <cmath>
#include <limits>

namespace numen {

namespace {

const Value &nullValue() {
    static const Value value;
    return value;
}

}

std::string_view valueKindName(Value::Kind kind) {
    switch (kind) {
    case Value::Kind::Null: return "null";
    case Value::Kind::Bool: return "boolean";
    case Value::Kind::Int: return "integer";
    case Value::Kind::UInt: return "unsigned integer";
    case Value::Kind::Double: return "number";
    case Value::Kind::String: return "string";
    case Value::Kind::Array: return "array";
    case Value::Kind::Object: return "object";
    }
    return "unknown";
}

void Value::setUnsigned(std::uint64_t u) {
    if (u <= std::uint64_t(std::numeric_limits<std::int64_t>::max()))
        data_ = std::int64_t(u);
    else
        data_ = u;
}

bool Value::asBool(bool fallback) const { return isBool() ? std::get<bool>(data_) : fallback; }

std::optional<std::int64_t> Value::toInt() const {
    switch (kind()) {
    case Kind::Int: return std::get<std::int64_t>(data_);
    case Kind::UInt: return std::nullopt;
    case Kind::Double: {
        double d = std::get<double>(data_);
        if (!std::isfinite(d) || d != std::trunc(d)) return std::nullopt;
        if (d < -9223372036854775808.0 || d >= 9223372036854775808.0) return std::nullopt;
        return std::int64_t(d);
    }
    default: return std::nullopt;
    }
}

std::optional<std::uint64_t> Value::toUInt() const {
    switch (kind()) {
    case Kind::Int: {
        std::int64_t i = std::get<std::int64_t>(data_);
        if (i < 0) return std::nullopt;
        return std::uint64_t(i);
    }
    case Kind::UInt: return std::get<std::uint64_t>(data_);
    case Kind::Double: {
        double d = std::get<double>(data_);
        if (!std::isfinite(d) || d != std::trunc(d) || d < 0 || d >= 18446744073709551616.0) return std::nullopt;
        return std::uint64_t(d);
    }
    default: return std::nullopt;
    }
}

std::optional<double> Value::toDouble() const {
    switch (kind()) {
    case Kind::Int: return double(std::get<std::int64_t>(data_));
    case Kind::UInt: return double(std::get<std::uint64_t>(data_));
    case Kind::Double: return std::get<double>(data_);
    default: return std::nullopt;
    }
}

std::string_view Value::asString(std::string_view fallback) const {
    return isString() ? std::string_view(std::get<std::string>(data_)) : fallback;
}

std::size_t Value::size() const {
    if (isArray()) return items().size();
    if (isObject()) return members().size();
    return 0;
}

const Value &Value::operator[](std::size_t index) const {
    if (!isArray() || index >= items().size()) return nullValue();
    return items()[index];
}

Value &Value::operator[](std::size_t index) {
    if (!isArray()) data_ = Array{};
    auto &a = items();
    if (index >= a.size()) a.resize(index + 1);
    return a[index];
}

const Value *Value::find(std::string_view key) const {
    if (!isObject()) return nullptr;
    auto &m = members();
    for (auto it = m.rbegin(); it != m.rend(); ++it)
        if (it->key == key) return &it->value;
    return nullptr;
}

Value *Value::find(std::string_view key) {
    if (!isObject()) return nullptr;
    auto &m = members();
    for (auto it = m.rbegin(); it != m.rend(); ++it)
        if (it->key == key) return &it->value;
    return nullptr;
}

const Value &Value::operator[](std::string_view key) const {
    const Value *found = find(key);
    return found ? *found : nullValue();
}

Value &Value::operator[](std::string_view key) {
    if (!isObject()) data_ = Object{};
    if (Value *found = find(key)) return *found;
    members().push_back({std::string(key), Value()});
    return members().back().value;
}

bool Value::erase(std::string_view key) {
    if (!isObject()) return false;
    auto &m = members();
    std::size_t before = m.size();
    std::erase_if(m, [&](const Member &member) { return member.key == key; });
    return m.size() != before;
}

bool Value::rename(std::string_view from, std::string_view to) {
    if (!isObject()) return false;
    bool renamed = false;
    for (auto &member : members()) {
        if (member.key == from) {
            member.key = std::string(to);
            renamed = true;
        }
    }
    return renamed;
}

Value &Value::push(Value value) {
    if (!isArray()) data_ = Array{};
    items().push_back(std::move(value));
    return items().back();
}

Value &Value::set(std::string_view key, Value value) {
    Value &slot = (*this)[key];
    slot = std::move(value);
    return slot;
}

Value &Value::append(std::string_view key, Value value) {
    if (!isObject()) data_ = Object{};
    members().push_back({std::string(key), std::move(value)});
    return members().back().value;
}

bool Value::operator==(const Value &other) const {
    if (isNumber() && other.isNumber() && kind() != other.kind()) {
        if (isDouble() || other.isDouble()) return toDouble() == other.toDouble();
        return false;
    }
    return data_ == other.data_;
}

std::uint64_t Value::hash() const {
    std::uint64_t h = hashValue(int(kind()));
    switch (kind()) {
    case Kind::Null: return h;
    case Kind::Bool: return hashCombine(h, std::get<bool>(data_) ? 1 : 0);
    case Kind::Int: return hashCombine(h, std::uint64_t(std::get<std::int64_t>(data_)));
    case Kind::UInt: return hashCombine(h, std::get<std::uint64_t>(data_));
    case Kind::Double: return hashCombine(h, std::bit_cast<std::uint64_t>(std::get<double>(data_)));
    case Kind::String: return hashCombine(h, hash64(string()));
    case Kind::Array:
        for (auto &item : items()) h = hashCombine(h, item.hash());
        return h;
    case Kind::Object:
        for (auto &member : members()) h = hashCombine(hashCombine(h, hash64(member.key)), member.value.hash());
        return h;
    }
    return h;
}

}
