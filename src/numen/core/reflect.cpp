#include "reflect.hpp"

#include <algorithm>

namespace numen {

namespace {

struct Registry {
    std::mutex mutex;
    std::vector<const TypeInfo *> types;
};

Registry &registry() {
    static Registry *instance = new Registry();
    return *instance;
}

}

std::string_view typeKindName(TypeKind kind) {
    switch (kind) {
    case TypeKind::Bool: return "bool";
    case TypeKind::Int8: return "int8";
    case TypeKind::Int16: return "int16";
    case TypeKind::Int32: return "int32";
    case TypeKind::Int64: return "int64";
    case TypeKind::UInt8: return "uint8";
    case TypeKind::UInt16: return "uint16";
    case TypeKind::UInt32: return "uint32";
    case TypeKind::UInt64: return "uint64";
    case TypeKind::Float: return "float";
    case TypeKind::Double: return "double";
    case TypeKind::String: return "string";
    case TypeKind::Name: return "name";
    case TypeKind::Enum: return "enum";
    case TypeKind::Struct: return "struct";
    case TypeKind::Array: return "array";
    case TypeKind::FixedArray: return "fixed array";
    }
    return "unknown";
}

const std::string *FieldInfo::attribute(std::string_view key) const {
    for (auto &a : attributes)
        if (a.key == key) return &a.value;
    return nullptr;
}

bool FieldInfo::answersTo(std::string_view key) const {
    if (name == key) return true;
    return std::find(aliases.begin(), aliases.end(), key) != aliases.end();
}

const FieldInfo *TypeInfo::field(std::string_view key) const {
    for (auto &f : fields)
        if (f.name == key) return &f;
    for (auto &f : fields)
        if (f.answersTo(key)) return &f;
    return nullptr;
}

const EnumValue *TypeInfo::enumerator(std::string_view key) const {
    for (auto &e : enumerators)
        if (e.name == key) return &e;
    return nullptr;
}

const EnumValue *TypeInfo::enumerator(std::int64_t value) const {
    for (auto &e : enumerators)
        if (e.value == value) return &e;
    return nullptr;
}

const std::string *TypeInfo::attribute(std::string_view key) const {
    for (auto &a : attributes)
        if (a.key == key) return &a.value;
    return nullptr;
}

bool TypeInfo::answersTo(std::string_view key) const {
    if (name == key) return true;
    return std::find(aliases.begin(), aliases.end(), key) != aliases.end();
}

const TypeInfo *findType(std::string_view name) {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    for (auto *type : r.types)
        if (type->name == name) return type;
    for (auto *type : r.types)
        if (type->answersTo(name)) return type;
    return nullptr;
}

std::vector<const TypeInfo *> registeredTypes() {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    return r.types;
}

namespace reflection {

std::recursive_mutex &mutex() {
    static std::recursive_mutex *instance = new std::recursive_mutex();
    return *instance;
}

void registerType(const TypeInfo *type) {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    r.types.push_back(type);
}

}

}
