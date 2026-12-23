#pragma once

#include "reflect.hpp"
#include "result.hpp"
#include "value.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace numen {

struct LoadReport {
    std::vector<std::string> unknown;
    std::vector<std::string> missing;
    std::vector<std::string> problems;
    std::vector<std::string> upgrades;

    bool clean() const { return unknown.empty() && missing.empty() && problems.empty(); }
    void clear();
};

struct LoadOptions {
    bool strict = false;
    bool checkTypeName = true;
    LoadReport *report = nullptr;
};

Value toValue(const void *object, const TypeInfo &type);
Status fromValue(void *object, const TypeInfo &type, const Value &value, const LoadOptions &options = {});

template <class T>
Value toValue(const T &object) {
    return toValue(&object, typeOf<T>());
}

template <class T>
Status fromValue(T &object, const Value &value, const LoadOptions &options = {}) {
    return fromValue(&object, typeOf<T>(), value, options);
}

Value fieldValue(const void *object, const TypeInfo &type, std::string_view path);
Status setFieldValue(void *object, const TypeInfo &type, std::string_view path, const Value &value);

namespace binary {

constexpr std::uint16_t kFormatVersion = 1;
constexpr std::size_t kMaxDepth = 256;

std::vector<std::byte> encode(const Value &value);
Result<Value> decode(std::span<const std::byte> bytes, std::size_t maxDepth = kMaxDepth);

struct Header {
    std::uint16_t format = 0;
    std::string type;
    std::uint32_t version = 0;
    std::size_t payloadSize = 0;
    std::uint64_t payloadHash = 0;
    std::size_t headerSize = 0;
};

std::vector<std::byte> wrap(std::string_view typeName, std::uint32_t version, const Value &value);
Result<Header> readHeader(std::span<const std::byte> bytes);
Result<Value> unwrap(std::span<const std::byte> bytes, Header *header = nullptr);

}

std::vector<std::byte> saveBinary(const void *object, const TypeInfo &type);
Status loadBinary(void *object, const TypeInfo &type, std::span<const std::byte> bytes, const LoadOptions &options = {});

std::string saveJson(const void *object, const TypeInfo &type, bool pretty = true);
Status loadJson(void *object, const TypeInfo &type, std::string_view text, const LoadOptions &options = {});

template <class T>
std::vector<std::byte> saveBinary(const T &object) {
    return saveBinary(&object, typeOf<T>());
}
template <class T>
Status loadBinary(T &object, std::span<const std::byte> bytes, const LoadOptions &options = {}) {
    return loadBinary(&object, typeOf<T>(), bytes, options);
}
template <class T>
std::string saveJson(const T &object, bool pretty = true) {
    return saveJson(&object, typeOf<T>(), pretty);
}
template <class T>
Status loadJson(T &object, std::string_view text, const LoadOptions &options = {}) {
    return loadJson(&object, typeOf<T>(), text, options);
}

template <class T>
bool reflectedEqual(const T &a, const T &b) {
    return toValue(a) == toValue(b);
}

}
