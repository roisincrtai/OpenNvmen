#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace numen::asset {

class Json {
public:
    enum class Type { Null, Boolean, Number, String, Array, Object };

    Json() = default;
    static Json boolean(bool b);
    static Json number(double n);
    static Json string(std::string s);
    static Json array();
    static Json object();

    static std::optional<Json> parse(std::string_view text, std::string *error = nullptr);

    Type type() const { return kind; }
    bool isNull() const { return kind == Type::Null; }
    bool isBoolean() const { return kind == Type::Boolean; }
    bool isNumber() const { return kind == Type::Number; }
    bool isString() const { return kind == Type::String; }
    bool isArray() const { return kind == Type::Array; }
    bool isObject() const { return kind == Type::Object; }

    bool asBoolean(bool fallback = false) const { return kind == Type::Boolean ? flag : fallback; }
    double asNumber(double fallback = 0) const { return kind == Type::Number ? value : fallback; }
    float asFloat(float fallback = 0) const { return kind == Type::Number ? static_cast<float>(value) : fallback; }
    int asInt(int fallback = -1) const;
    bool isInteger() const;
    const std::string &asString() const { return text; }

    std::size_t size() const { return items.size(); }
    const Json &operator[](std::size_t index) const;
    const Json &operator[](std::string_view key) const;
    bool has(std::string_view key) const;
    const std::vector<Json> &elements() const { return items; }
    const std::vector<std::string> &keys() const { return names; }

    Json &push(Json element);
    Json &set(std::string key, Json element);

    std::string dump() const;

private:
    void dumpInto(std::string &out) const;

    Type kind = Type::Null;
    bool flag = false;
    double value = 0;
    std::string text;
    std::vector<std::string> names;
    std::vector<Json> items;
};

}
