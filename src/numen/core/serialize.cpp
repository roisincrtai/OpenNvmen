#include "serialize.hpp"

#include "hash.hpp"
#include "json.hpp"

#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <unordered_map>

namespace numen {

void LoadReport::clear() {
    unknown.clear();
    missing.clear();
    problems.clear();
    upgrades.clear();
}

namespace {

constexpr std::string_view kVersionKey = "$version";

Value floatValue(double d) {
    if (std::isnan(d)) return Value("nan");
    if (std::isinf(d)) return Value(d > 0 ? "inf" : "-inf");
    return Value(d);
}

std::string enumText(const TypeInfo &type, std::int64_t raw, bool &named) {
    named = true;
    if (const EnumValue *e = type.enumerator(raw)) return e->name;
    if (type.bitFlags && raw > 0) {
        std::string text;
        std::uint64_t rest = std::uint64_t(raw);
        for (auto &e : type.enumerators) {
            auto bits = std::uint64_t(e.value);
            if (bits != 0 && (rest & bits) == bits) {
                if (!text.empty()) text.push_back('|');
                text += e.name;
                rest &= ~bits;
            }
        }
        if (rest == 0) return text;
    }
    named = false;
    return {};
}

Value write(const void *object, const TypeInfo &type) {
    switch (type.kind) {
    case TypeKind::Bool: return Value(*static_cast<const bool *>(object));
    case TypeKind::Int8: return Value(int(*static_cast<const std::int8_t *>(object)));
    case TypeKind::Int16: return Value(int(*static_cast<const std::int16_t *>(object)));
    case TypeKind::Int32: return Value(int(*static_cast<const std::int32_t *>(object)));
    case TypeKind::Int64: return Value(static_cast<long long>(*static_cast<const std::int64_t *>(object)));
    case TypeKind::UInt8: return Value(unsigned(*static_cast<const std::uint8_t *>(object)));
    case TypeKind::UInt16: return Value(unsigned(*static_cast<const std::uint16_t *>(object)));
    case TypeKind::UInt32: return Value(unsigned(*static_cast<const std::uint32_t *>(object)));
    case TypeKind::UInt64: return Value(static_cast<unsigned long long>(*static_cast<const std::uint64_t *>(object)));
    case TypeKind::Float: return floatValue(double(*static_cast<const float *>(object)));
    case TypeKind::Double: return floatValue(*static_cast<const double *>(object));
    case TypeKind::String: return Value(*static_cast<const std::string *>(object));
    case TypeKind::Name: return Value(static_cast<const Name *>(object)->view());
    case TypeKind::Enum: {
        std::int64_t raw = type.enumRead(object);
        bool named = false;
        std::string text = enumText(type, raw, named);
        if (named) return Value(std::move(text));
        return Value(static_cast<long long>(raw));
    }
    case TypeKind::Struct: {
        Value::Object members;
        members.reserve(type.fields.size() + 1);
        if (type.version != 1) members.push_back({std::string(kVersionKey), Value(unsigned(type.version))});
        for (auto &field : type.fields) {
            if (field.has(kFieldTransient)) continue;
            members.push_back({field.name, write(field.in(object), *field.type)});
        }
        return Value(std::move(members));
    }
    case TypeKind::Array:
    case TypeKind::FixedArray: {
        Value::Array items;
        std::size_t count = type.arraySize(object);
        items.reserve(count);
        auto *mutableObject = const_cast<void *>(object);
        for (std::size_t i = 0; i < count; ++i) items.push_back(write(type.arrayAt(mutableObject, i), *type.element));
        return Value(std::move(items));
    }
    }
    return Value();
}

class Reader {
public:
    explicit Reader(const LoadOptions &options) : options_(options) {}

    void problem(const std::string &path, std::string message) {
        ++problems_;
        if (options_.report) options_.report->problems.push_back(path.empty() ? message : path + ": " + message);
    }
    void unknown(const std::string &path) {
        ++unknown_;
        if (options_.report) options_.report->unknown.push_back(path);
    }
    void missing(const std::string &path, bool required) {
        if (required) problem(path, "a required field is missing");
        if (options_.report) options_.report->missing.push_back(path);
    }
    void upgraded(const TypeInfo &type, std::uint32_t from) {
        if (options_.report) options_.report->upgrades.push_back(std::format("{} {} -> {}", type.name, from, type.version));
    }

    std::size_t problems() const { return problems_; }
    std::size_t unknowns() const { return unknown_; }

    template <class I>
    void integer(void *object, const Value &value, const std::string &path, const TypeInfo &type) {
        if (!value.isNumber()) {
            problem(path, std::format("expected {}, found {}", type.name, valueKindName(value.kind())));
            return;
        }
        if constexpr (std::is_signed_v<I>) {
            auto v = value.toInt();
            if (!v || *v < std::int64_t(std::numeric_limits<I>::min()) || *v > std::int64_t(std::numeric_limits<I>::max())) {
                problem(path, std::format("the value does not fit in {}", type.name));
                return;
            }
            *static_cast<I *>(object) = I(*v);
        } else {
            auto v = value.toUInt();
            if (!v || *v > std::uint64_t(std::numeric_limits<I>::max())) {
                problem(path, std::format("the value does not fit in {}", type.name));
                return;
            }
            *static_cast<I *>(object) = I(*v);
        }
    }

    std::optional<double> number(const Value &value) {
        if (value.isNumber()) return value.toDouble();
        if (value.isString()) {
            auto s = value.asString();
            if (s == "nan") return std::numeric_limits<double>::quiet_NaN();
            if (s == "inf") return std::numeric_limits<double>::infinity();
            if (s == "-inf") return -std::numeric_limits<double>::infinity();
        }
        return std::nullopt;
    }

    void read(void *object, const TypeInfo &type, const Value &value, const std::string &path, std::size_t depth) {
        if (depth > 512) {
            problem(path, "the data is nested too deeply");
            return;
        }
        switch (type.kind) {
        case TypeKind::Bool:
            if (!value.isBool()) {
                problem(path, std::format("expected bool, found {}", valueKindName(value.kind())));
                return;
            }
            *static_cast<bool *>(object) = value.asBool();
            return;
        case TypeKind::Int8: integer<std::int8_t>(object, value, path, type); return;
        case TypeKind::Int16: integer<std::int16_t>(object, value, path, type); return;
        case TypeKind::Int32: integer<std::int32_t>(object, value, path, type); return;
        case TypeKind::Int64: integer<std::int64_t>(object, value, path, type); return;
        case TypeKind::UInt8: integer<std::uint8_t>(object, value, path, type); return;
        case TypeKind::UInt16: integer<std::uint16_t>(object, value, path, type); return;
        case TypeKind::UInt32: integer<std::uint32_t>(object, value, path, type); return;
        case TypeKind::UInt64: integer<std::uint64_t>(object, value, path, type); return;
        case TypeKind::Float:
        case TypeKind::Double: {
            auto d = number(value);
            if (!d) {
                problem(path, std::format("expected a number, found {}", valueKindName(value.kind())));
                return;
            }
            if (type.kind == TypeKind::Float)
                *static_cast<float *>(object) = float(*d);
            else
                *static_cast<double *>(object) = *d;
            return;
        }
        case TypeKind::String:
            if (!value.isString()) {
                problem(path, std::format("expected a string, found {}", valueKindName(value.kind())));
                return;
            }
            *static_cast<std::string *>(object) = value.string();
            return;
        case TypeKind::Name:
            if (!value.isString()) {
                problem(path, std::format("expected a name, found {}", valueKindName(value.kind())));
                return;
            }
            *static_cast<Name *>(object) = Name(value.string());
            return;
        case TypeKind::Enum: readEnum(object, type, value, path); return;
        case TypeKind::Struct: readStruct(object, type, value, path, depth); return;
        case TypeKind::Array: {
            if (!value.isArray()) {
                problem(path, std::format("expected an array, found {}", valueKindName(value.kind())));
                return;
            }
            auto &items = value.items();
            type.arrayResize(object, items.size());
            for (std::size_t i = 0; i < items.size(); ++i)
                read(type.arrayAt(object, i), *type.element, items[i], std::format("{}[{}]", path, i), depth + 1);
            return;
        }
        case TypeKind::FixedArray: {
            if (!value.isArray()) {
                problem(path, std::format("expected an array, found {}", valueKindName(value.kind())));
                return;
            }
            auto &items = value.items();
            if (items.size() != type.count)
                problem(path, std::format("expected {} items, found {}", type.count, items.size()));
            std::size_t n = std::min(items.size(), type.count);
            for (std::size_t i = 0; i < n; ++i)
                read(type.arrayAt(object, i), *type.element, items[i], std::format("{}[{}]", path, i), depth + 1);
            return;
        }
        }
    }

    void readEnum(void *object, const TypeInfo &type, const Value &value, const std::string &path) {
        if (value.isString()) {
            std::string_view text = value.asString();
            if (const EnumValue *e = type.enumerator(text)) {
                type.enumWrite(object, e->value);
                return;
            }
            if (type.bitFlags) {
                std::int64_t combined = 0;
                std::size_t start = 0;
                while (start <= text.size()) {
                    std::size_t bar = text.find('|', start);
                    std::string_view part = text.substr(start, bar == std::string_view::npos ? std::string_view::npos : bar - start);
                    const EnumValue *e = type.enumerator(part);
                    if (!e) {
                        problem(path, std::format("{} has no value named {}", type.name, part));
                        return;
                    }
                    combined |= e->value;
                    if (bar == std::string_view::npos) break;
                    start = bar + 1;
                }
                type.enumWrite(object, combined);
                return;
            }
            problem(path, std::format("{} has no value named {}", type.name, text));
            return;
        }
        if (value.isInteger()) {
            auto v = value.toInt();
            if (v && (type.bitFlags || type.enumerators.empty() || type.enumerator(*v))) {
                type.enumWrite(object, *v);
                return;
            }
            problem(path, std::format("{} has no value {}", type.name, value.asInt()));
            return;
        }
        problem(path, std::format("expected {}, found {}", type.name, valueKindName(value.kind())));
    }

    void readStruct(void *object, const TypeInfo &type, const Value &value, const std::string &path, std::size_t depth) {
        if (!value.isObject()) {
            problem(path, std::format("expected {}, found {}", type.name, valueKindName(value.kind())));
            return;
        }
        std::uint32_t version = 1;
        if (const Value *v = value.find(kVersionKey)) {
            auto parsed = v->toUInt();
            if (!parsed || *parsed == 0 || *parsed > std::numeric_limits<std::uint32_t>::max())
                problem(path, "the version is not a positive whole number");
            else
                version = std::uint32_t(*parsed);
        }
        const Value *source = &value;
        Value upgradedCopy;
        if (version < type.version && type.upgrade) {
            upgradedCopy = value;
            type.upgrade(upgradedCopy, version);
            upgraded(type, version);
            source = &upgradedCopy;
        } else if (version > type.version) {
            problem(path, std::format("the data is version {} of {}, newer than version {}", version, type.name, type.version));
        }
        std::vector<bool> seen(type.fields.size(), false);
        for (auto &member : source->members()) {
            if (member.key == kVersionKey) continue;
            std::string childPath = path.empty() ? member.key : path + "." + member.key;
            const FieldInfo *field = type.field(member.key);
            if (!field) {
                unknown(childPath);
                continue;
            }
            seen[std::size_t(field - type.fields.data())] = true;
            if (field->has(kFieldTransient)) continue;
            read(field->in(object), *field->type, member.value, childPath, depth + 1);
        }
        for (std::size_t i = 0; i < type.fields.size(); ++i) {
            auto &field = type.fields[i];
            if (seen[i] || field.has(kFieldTransient)) continue;
            missing(path.empty() ? field.name : path + "." + field.name, field.has(kFieldRequired));
        }
    }

private:
    const LoadOptions &options_;
    std::size_t problems_ = 0;
    std::size_t unknown_ = 0;
};

const FieldInfo *walk(const TypeInfo *&type, std::string_view path, std::size_t &offset) {
    const FieldInfo *found = nullptr;
    offset = 0;
    std::size_t start = 0;
    while (start <= path.size()) {
        std::size_t dot = path.find('.', start);
        std::string_view part = path.substr(start, dot == std::string_view::npos ? std::string_view::npos : dot - start);
        if (type->kind != TypeKind::Struct) return nullptr;
        found = type->field(part);
        if (!found) return nullptr;
        offset += found->offset;
        type = found->type;
        if (dot == std::string_view::npos) break;
        start = dot + 1;
    }
    return found;
}

}

Value toValue(const void *object, const TypeInfo &type) { return write(object, type); }

Status fromValue(void *object, const TypeInfo &type, const Value &value, const LoadOptions &options) {
    if (type.kind == TypeKind::Struct && !value.isObject())
        return Error(Errc::Invalid, std::format("expected {}, found {}", type.name, valueKindName(value.kind())));
    Reader reader(options);
    reader.read(object, type, value, "", 0);
    if (options.strict && (reader.problems() || reader.unknowns()))
        return Error(Errc::Invalid, std::format("{} problems and {} unknown fields while loading {}", reader.problems(),
                                                reader.unknowns(), type.name));
    return {};
}

Value fieldValue(const void *object, const TypeInfo &type, std::string_view path) {
    const TypeInfo *current = &type;
    std::size_t offset = 0;
    if (!walk(current, path, offset)) return Value();
    return write(static_cast<const std::byte *>(object) + offset, *current);
}

Status setFieldValue(void *object, const TypeInfo &type, std::string_view path, const Value &value) {
    const TypeInfo *current = &type;
    std::size_t offset = 0;
    const FieldInfo *field = walk(current, path, offset);
    if (!field) return Error(Errc::NotFound, std::format("{} has no field {}", type.name, path));
    if (field->has(kFieldReadOnly)) return Error(Errc::Invalid, std::format("the field {} cannot be changed", path));
    if (current->isNumber() && field->minimum && field->maximum) {
        auto d = value.toDouble();
        if (d && (*d < *field->minimum || *d > *field->maximum))
            return Error(Errc::OutOfRange, std::format("{} must be between {} and {}", path, *field->minimum, *field->maximum));
    }
    LoadOptions options;
    options.strict = true;
    LoadReport report;
    options.report = &report;
    Reader reader(options);
    reader.read(static_cast<std::byte *>(object) + offset, *current, value, std::string(path), 0);
    if (reader.problems()) return Error(Errc::Invalid, report.problems.front());
    return {};
}

namespace binary {

namespace {

enum Tag : std::uint8_t {
    kNull = 0,
    kFalse = 1,
    kTrue = 2,
    kInt = 3,
    kUInt = 4,
    kDouble = 5,
    kString = 6,
    kArray = 7,
    kObject = 8,
};

constexpr std::byte kMagic[4] = {std::byte('N'), std::byte('U'), std::byte('M'), std::byte('B')};

class Writer {
public:
    void byte(std::uint8_t b) { out.push_back(std::byte(b)); }
    void varint(std::uint64_t v) {
        while (v >= 0x80) {
            byte(std::uint8_t(v) | 0x80);
            v >>= 7;
        }
        byte(std::uint8_t(v));
    }
    void fixed64(std::uint64_t v) {
        for (int i = 0; i < 8; ++i) byte(std::uint8_t(v >> (8 * i)));
    }
    void text(std::string_view s) {
        varint(s.size());
        auto *p = reinterpret_cast<const std::byte *>(s.data());
        out.insert(out.end(), p, p + s.size());
    }

    std::vector<std::byte> out;
};

void collectKeys(const Value &value, std::unordered_map<std::string_view, std::uint32_t> &keys,
                 std::vector<std::string_view> &order) {
    if (value.isArray()) {
        for (auto &item : value.items()) collectKeys(item, keys, order);
    } else if (value.isObject()) {
        for (auto &member : value.members()) {
            if (keys.emplace(member.key, std::uint32_t(order.size())).second) order.push_back(member.key);
            collectKeys(member.value, keys, order);
        }
    }
}

void encodeValue(Writer &w, const Value &value, const std::unordered_map<std::string_view, std::uint32_t> &keys) {
    switch (value.kind()) {
    case Value::Kind::Null: w.byte(kNull); return;
    case Value::Kind::Bool: w.byte(value.asBool() ? kTrue : kFalse); return;
    case Value::Kind::Int: {
        std::int64_t i = *value.toInt();
        w.byte(kInt);
        w.varint((std::uint64_t(i) << 1) ^ std::uint64_t(i >> 63));
        return;
    }
    case Value::Kind::UInt:
        w.byte(kUInt);
        w.varint(*value.toUInt());
        return;
    case Value::Kind::Double:
        w.byte(kDouble);
        w.fixed64(std::bit_cast<std::uint64_t>(*value.toDouble()));
        return;
    case Value::Kind::String:
        w.byte(kString);
        w.text(value.string());
        return;
    case Value::Kind::Array:
        w.byte(kArray);
        w.varint(value.items().size());
        for (auto &item : value.items()) encodeValue(w, item, keys);
        return;
    case Value::Kind::Object:
        w.byte(kObject);
        w.varint(value.members().size());
        for (auto &member : value.members()) {
            w.varint(keys.at(member.key));
            encodeValue(w, member.value, keys);
        }
        return;
    }
}

class Decoder {
public:
    Decoder(std::span<const std::byte> bytes, std::size_t maxDepth) : bytes_(bytes), maxDepth_(maxDepth) {}

    Result<Value> run() {
        std::uint64_t keyCount;
        if (!varint(keyCount)) return failure();
        if (keyCount > remaining()) return Error(Errc::Corrupt, "the key table is larger than the data");
        keys_.reserve(std::size_t(keyCount));
        for (std::uint64_t i = 0; i < keyCount; ++i) {
            std::string key;
            if (!text(key)) return failure();
            keys_.push_back(std::move(key));
        }
        Value root;
        if (!value(root, 0)) return failure();
        if (at_ != bytes_.size()) return Error(Errc::Corrupt, "the data goes on after the value");
        return root;
    }

private:
    Error failure() const { return Error(Errc::Corrupt, error_.empty() ? "the data ends too soon" : error_); }
    std::size_t remaining() const { return bytes_.size() - at_; }

    bool fail(std::string message) {
        if (error_.empty()) error_ = std::move(message);
        return false;
    }

    bool byte(std::uint8_t &b) {
        if (at_ >= bytes_.size()) return fail("the data ends too soon");
        b = std::uint8_t(bytes_[at_++]);
        return true;
    }

    bool varint(std::uint64_t &v) {
        v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            std::uint8_t b;
            if (!byte(b)) return false;
            if (shift == 63 && (b & 0x7e)) return fail("a number is too long");
            v |= std::uint64_t(b & 0x7f) << shift;
            if (!(b & 0x80)) return true;
        }
        return fail("a number is too long");
    }

    bool text(std::string &s) {
        std::uint64_t size;
        if (!varint(size)) return false;
        if (size > remaining()) return fail("a string is longer than the data");
        s.assign(reinterpret_cast<const char *>(bytes_.data() + at_), std::size_t(size));
        at_ += std::size_t(size);
        return true;
    }

    bool value(Value &out, std::size_t depth) {
        if (depth > maxDepth_) return fail("the data is nested too deeply");
        std::uint8_t tag;
        if (!byte(tag)) return false;
        switch (tag) {
        case kNull: out = Value(); return true;
        case kFalse: out = Value(false); return true;
        case kTrue: out = Value(true); return true;
        case kInt: {
            std::uint64_t z;
            if (!varint(z)) return false;
            out = Value(static_cast<long long>((z >> 1) ^ (~(z & 1) + 1)));
            return true;
        }
        case kUInt: {
            std::uint64_t u;
            if (!varint(u)) return false;
            out = Value(static_cast<unsigned long long>(u));
            return true;
        }
        case kDouble: {
            if (remaining() < 8) return fail("the data ends too soon");
            std::uint64_t bits = 0;
            for (int i = 0; i < 8; ++i) bits |= std::uint64_t(bytes_[at_ + std::size_t(i)]) << (8 * i);
            at_ += 8;
            out = Value(std::bit_cast<double>(bits));
            return true;
        }
        case kString: {
            std::string s;
            if (!text(s)) return false;
            out = Value(std::move(s));
            return true;
        }
        case kArray: {
            std::uint64_t count;
            if (!varint(count)) return false;
            if (count > remaining()) return fail("an array is longer than the data");
            Value::Array items;
            items.reserve(std::size_t(count));
            for (std::uint64_t i = 0; i < count; ++i) {
                Value item;
                if (!value(item, depth + 1)) return false;
                items.push_back(std::move(item));
            }
            out = Value(std::move(items));
            return true;
        }
        case kObject: {
            std::uint64_t count;
            if (!varint(count)) return false;
            if (count > remaining() / 2) return fail("an object is longer than the data");
            Value::Object members;
            members.reserve(std::size_t(count));
            for (std::uint64_t i = 0; i < count; ++i) {
                std::uint64_t key;
                if (!varint(key)) return false;
                if (key >= keys_.size()) return fail("a key is not in the key table");
                Value item;
                if (!value(item, depth + 1)) return false;
                members.push_back({keys_[std::size_t(key)], std::move(item)});
            }
            out = Value(std::move(members));
            return true;
        }
        default: return fail(std::format("unknown tag {}", tag));
        }
    }

    std::span<const std::byte> bytes_;
    std::size_t maxDepth_;
    std::size_t at_ = 0;
    std::vector<std::string> keys_;
    std::string error_;
};

bool readVarint(std::span<const std::byte> bytes, std::size_t &at, std::uint64_t &v) {
    v = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (at >= bytes.size()) return false;
        auto b = std::uint8_t(bytes[at++]);
        if (shift == 63 && (b & 0x7e)) return false;
        v |= std::uint64_t(b & 0x7f) << shift;
        if (!(b & 0x80)) return true;
    }
    return false;
}

}

std::vector<std::byte> encode(const Value &value) {
    std::unordered_map<std::string_view, std::uint32_t> keys;
    std::vector<std::string_view> order;
    collectKeys(value, keys, order);
    Writer w;
    w.varint(order.size());
    for (auto key : order) w.text(key);
    encodeValue(w, value, keys);
    return std::move(w.out);
}

Result<Value> decode(std::span<const std::byte> bytes, std::size_t maxDepth) {
    Decoder decoder(bytes, maxDepth);
    return decoder.run();
}

std::vector<std::byte> wrap(std::string_view typeName, std::uint32_t version, const Value &value) {
    std::vector<std::byte> payload = encode(value);
    Writer w;
    w.out.insert(w.out.end(), std::begin(kMagic), std::end(kMagic));
    w.byte(std::uint8_t(kFormatVersion & 0xff));
    w.byte(std::uint8_t(kFormatVersion >> 8));
    w.byte(0);
    w.byte(0);
    w.text(typeName);
    w.varint(version);
    w.varint(payload.size());
    w.fixed64(hash64(payload));
    w.out.insert(w.out.end(), payload.begin(), payload.end());
    return std::move(w.out);
}

Result<Header> readHeader(std::span<const std::byte> bytes) {
    if (bytes.size() < 8 || std::memcmp(bytes.data(), kMagic, 4) != 0)
        return Error(Errc::Corrupt, "the data is not in the Open Numen binary format");
    Header header;
    header.format = std::uint16_t(std::uint16_t(bytes[4]) | (std::uint16_t(bytes[5]) << 8));
    if (header.format == 0 || header.format > kFormatVersion)
        return Error(Errc::Unsupported, std::format("binary format {} is newer than this program reads", header.format));
    std::size_t at = 8;
    std::uint64_t nameSize;
    if (!readVarint(bytes, at, nameSize) || nameSize > bytes.size() - at) return Error(Errc::Corrupt, "the header is cut short");
    header.type.assign(reinterpret_cast<const char *>(bytes.data() + at), std::size_t(nameSize));
    at += std::size_t(nameSize);
    std::uint64_t version, size;
    if (!readVarint(bytes, at, version) || version > std::numeric_limits<std::uint32_t>::max())
        return Error(Errc::Corrupt, "the header is cut short");
    if (!readVarint(bytes, at, size)) return Error(Errc::Corrupt, "the header is cut short");
    if (bytes.size() - at < 8) return Error(Errc::Corrupt, "the header is cut short");
    std::uint64_t hash = 0;
    for (int i = 0; i < 8; ++i) hash |= std::uint64_t(bytes[at + std::size_t(i)]) << (8 * i);
    at += 8;
    if (size != bytes.size() - at) return Error(Errc::Corrupt, "the data has the wrong length");
    header.version = std::uint32_t(version);
    header.payloadSize = std::size_t(size);
    header.payloadHash = hash;
    header.headerSize = at;
    return header;
}

Result<Value> unwrap(std::span<const std::byte> bytes, Header *out) {
    auto header = readHeader(bytes);
    if (!header) return header.error();
    auto payload = bytes.subspan(header->headerSize);
    if (hash64(payload) != header->payloadHash) return Error(Errc::Corrupt, "the data does not match its checksum");
    auto value = decode(payload);
    if (!value) return value.error();
    if (out) *out = *header;
    return value;
}

}

namespace {

bool typeMatches(const TypeInfo &type, std::string_view stored) { return type.answersTo(stored); }

}

std::vector<std::byte> saveBinary(const void *object, const TypeInfo &type) {
    return binary::wrap(type.name, type.version, toValue(object, type));
}

Status loadBinary(void *object, const TypeInfo &type, std::span<const std::byte> bytes, const LoadOptions &options) {
    binary::Header header;
    auto value = binary::unwrap(bytes, &header);
    if (!value) return value.error();
    if (options.checkTypeName && !typeMatches(type, header.type))
        return Error(Errc::Invalid, std::format("the data holds {}, not {}", header.type, type.name));
    return fromValue(object, type, *value, options);
}

std::string saveJson(const void *object, const TypeInfo &type, bool pretty) {
    Value document = Value::object();
    document.append("type", Value(type.name));
    document.append("version", Value(unsigned(type.version)));
    document.append("data", toValue(object, type));
    json::WriteOptions options;
    options.pretty = pretty;
    std::string text = json::write(document, options);
    if (pretty) text.push_back('\n');
    return text;
}

Status loadJson(void *object, const TypeInfo &type, std::string_view text, const LoadOptions &options) {
    auto parsed = json::parse(text);
    if (!parsed) return parsed.error();
    const Value &document = *parsed;
    if (!document.isObject() || !document.contains("data"))
        return Error(Errc::Invalid, "a saved document is an object with type, version and data");
    std::string_view stored = document["type"].asString();
    if (options.checkTypeName && !typeMatches(type, stored))
        return Error(Errc::Invalid, std::format("the data holds {}, not {}", stored, type.name));
    const Value &data = document["data"];
    if (type.kind == TypeKind::Struct && data.isObject() && !data.contains("$version") && document.contains("version")) {
        Value copy = data;
        auto version = document["version"].toUInt();
        if (version && *version != 1) copy.members().insert(copy.members().begin(), {"$version", Value(static_cast<unsigned long long>(*version))});
        return fromValue(object, type, copy, options);
    }
    return fromValue(object, type, data, options);
}

}
