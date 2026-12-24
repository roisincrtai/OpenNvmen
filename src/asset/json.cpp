#include "asset/json.hpp"

#include "scene/number.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>

namespace numen::asset {

namespace {

const Json kNull;

class Parser {
public:
    explicit Parser(std::string_view text) : s(text) {}

    std::optional<Json> run(std::string *error) {
        if (s.substr(0, 3) == "\xEF\xBB\xBF") at = 3;
        Json root;
        if (!parseValue(root, 0)) return report(error);
        skipSpace();
        if (at != s.size()) {
            fail("unexpected text after the value");
            return report(error);
        }
        return root;
    }

private:
    std::optional<Json> report(std::string *error) {
        if (error) {
            std::size_t line = 1, column = 1;
            for (std::size_t i = 0; i < failAt && i < s.size(); ++i) {
                if (s[i] == '\n') {
                    ++line;
                    column = 1;
                } else {
                    ++column;
                }
            }
            *error = "line " + std::to_string(line) + " column " + std::to_string(column) + ": " + message;
        }
        return std::nullopt;
    }

    bool fail(const char *why) {
        if (message.empty()) {
            message = why;
            failAt = at;
        }
        return false;
    }

    void skipSpace() {
        while (at < s.size() && (s[at] == ' ' || s[at] == '\t' || s[at] == '\n' || s[at] == '\r')) ++at;
    }

    bool literal(std::string_view word) {
        if (s.substr(at, word.size()) != word) return fail("unknown word");
        at += word.size();
        return true;
    }

    bool parseValue(Json &out, int depth) {
        if (depth > 512) return fail("nested too deeply");
        skipSpace();
        if (at >= s.size()) return fail("unexpected end of text");
        char c = s[at];
        switch (c) {
        case '{': return parseObject(out, depth);
        case '[': return parseArray(out, depth);
        case '"': {
            std::string str;
            if (!parseString(str)) return false;
            out = Json::string(std::move(str));
            return true;
        }
        case 't':
            out = Json::boolean(true);
            return literal("true");
        case 'f':
            out = Json::boolean(false);
            return literal("false");
        case 'n':
            out = Json();
            return literal("null");
        default:
            if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
            return fail("unexpected character");
        }
    }

    bool parseObject(Json &out, int depth) {
        ++at;
        out = Json::object();
        skipSpace();
        if (at < s.size() && s[at] == '}') {
            ++at;
            return true;
        }
        while (true) {
            skipSpace();
            if (at >= s.size() || s[at] != '"') return fail("expected a key in quotes");
            std::string key;
            if (!parseString(key)) return false;
            skipSpace();
            if (at >= s.size() || s[at] != ':') return fail("expected ':' after a key");
            ++at;
            Json value;
            if (!parseValue(value, depth + 1)) return false;
            out.set(std::move(key), std::move(value));
            skipSpace();
            if (at < s.size() && s[at] == ',') {
                ++at;
                continue;
            }
            if (at < s.size() && s[at] == '}') {
                ++at;
                return true;
            }
            return fail("expected ',' or '}' in an object");
        }
    }

    bool parseArray(Json &out, int depth) {
        ++at;
        out = Json::array();
        skipSpace();
        if (at < s.size() && s[at] == ']') {
            ++at;
            return true;
        }
        while (true) {
            Json value;
            if (!parseValue(value, depth + 1)) return false;
            out.push(std::move(value));
            skipSpace();
            if (at < s.size() && s[at] == ',') {
                ++at;
                continue;
            }
            if (at < s.size() && s[at] == ']') {
                ++at;
                return true;
            }
            return fail("expected ',' or ']' in an array");
        }
    }

    bool hex4(std::uint32_t &code) {
        if (at + 4 > s.size()) return fail("short \\u escape");
        code = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[at++];
            code <<= 4;
            if (c >= '0' && c <= '9') code |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') code |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') code |= static_cast<std::uint32_t>(c - 'A' + 10);
            else return fail("bad hex digit in \\u escape");
        }
        return true;
    }

    static void appendUtf8(std::string &out, std::uint32_t code) {
        if (code < 0x80) {
            out += static_cast<char>(code);
        } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
        } else if (code < 0x10000) {
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (code >> 18));
            out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
        }
    }

    bool parseString(std::string &out) {
        ++at;
        while (true) {
            if (at >= s.size()) return fail("unterminated string");
            char c = s[at];
            if (c == '"') {
                ++at;
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) return fail("control character in a string");
            if (c != '\\') {
                out += c;
                ++at;
                continue;
            }
            ++at;
            if (at >= s.size()) return fail("unterminated escape");
            char e = s[at++];
            switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                std::uint32_t code;
                if (!hex4(code)) return false;
                if (code >= 0xD800 && code <= 0xDBFF) {
                    if (s.substr(at, 2) != "\\u") return fail("a high surrogate without its low half");
                    at += 2;
                    std::uint32_t low;
                    if (!hex4(low)) return false;
                    if (low < 0xDC00 || low > 0xDFFF) return fail("a high surrogate without its low half");
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                } else if (code >= 0xDC00 && code <= 0xDFFF) {
                    return fail("a low surrogate on its own");
                }
                appendUtf8(out, code);
                break;
            }
            default: return fail("unknown escape");
            }
        }
    }

    bool parseNumber(Json &out) {
        std::size_t start = at;
        if (s[at] == '-') ++at;
        if (at >= s.size()) return fail("a number needs digits");
        if (s[at] == '0') {
            ++at;
        } else if (s[at] >= '1' && s[at] <= '9') {
            while (at < s.size() && s[at] >= '0' && s[at] <= '9') ++at;
        } else {
            return fail("a number needs digits");
        }
        if (at < s.size() && s[at] == '.') {
            ++at;
            if (at >= s.size() || s[at] < '0' || s[at] > '9') return fail("a fraction needs digits");
            while (at < s.size() && s[at] >= '0' && s[at] <= '9') ++at;
        }
        if (at < s.size() && (s[at] == 'e' || s[at] == 'E')) {
            ++at;
            if (at < s.size() && (s[at] == '+' || s[at] == '-')) ++at;
            if (at >= s.size() || s[at] < '0' || s[at] > '9') return fail("an exponent needs digits");
            while (at < s.size() && s[at] >= '0' && s[at] <= '9') ++at;
        }
        double v = 0;
        if (!scene::parseNumber(s.substr(start, at - start), v)) return fail("bad number");
        out = Json::number(v);
        return true;
    }

    std::string_view s;
    std::size_t at = 0;
    std::size_t failAt = 0;
    std::string message;
};

void quote(std::string &out, const std::string &s) {
    out += '"';
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        default:
            if (static_cast<unsigned char>(c) < 0x20) {
                const char *digits = "0123456789abcdef";
                out += "\\u00";
                out += digits[(c >> 4) & 0xF];
                out += digits[c & 0xF];
            } else {
                out += c;
            }
        }
    }
    out += '"';
}

}

Json Json::boolean(bool b) {
    Json j;
    j.kind = Type::Boolean;
    j.flag = b;
    return j;
}

Json Json::number(double n) {
    Json j;
    j.kind = Type::Number;
    j.value = n;
    return j;
}

Json Json::string(std::string s) {
    Json j;
    j.kind = Type::String;
    j.text = std::move(s);
    return j;
}

Json Json::array() {
    Json j;
    j.kind = Type::Array;
    return j;
}

Json Json::object() {
    Json j;
    j.kind = Type::Object;
    return j;
}

std::optional<Json> Json::parse(std::string_view text, std::string *error) { return Parser(text).run(error); }

bool Json::isInteger() const { return kind == Type::Number && std::floor(value) == value && std::fabs(value) < 9.0e15; }

int Json::asInt(int fallback) const {
    if (!isInteger() || value > 2147483647.0 || value < -2147483648.0) return fallback;
    return static_cast<int>(value);
}

const Json &Json::operator[](std::size_t index) const {
    if (kind != Type::Array || index >= items.size()) return kNull;
    return items[index];
}

const Json &Json::operator[](std::string_view key) const {
    if (kind != Type::Object) return kNull;
    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i] == key) return items[i];
    return kNull;
}

bool Json::has(std::string_view key) const {
    if (kind != Type::Object) return false;
    for (const std::string &n : names)
        if (n == key) return true;
    return false;
}

Json &Json::push(Json element) {
    items.push_back(std::move(element));
    return items.back();
}

Json &Json::set(std::string key, Json element) {
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == key) {
            items[i] = std::move(element);
            return items[i];
        }
    }
    names.push_back(std::move(key));
    items.push_back(std::move(element));
    return items.back();
}

std::string Json::dump() const {
    std::string out;
    dumpInto(out);
    return out;
}

void Json::dumpInto(std::string &out) const {
    switch (kind) {
    case Type::Null: out += "null"; break;
    case Type::Boolean: out += flag ? "true" : "false"; break;
    case Type::Number: {
        if (!std::isfinite(value)) {
            out += "null";
            break;
        }
        char buffer[40];
        auto result = isInteger() ? std::to_chars(buffer, buffer + sizeof buffer, static_cast<long long>(value))
                                  : std::to_chars(buffer, buffer + sizeof buffer, value);
        out.append(buffer, result.ptr);
        break;
    }
    case Type::String: quote(out, text); break;
    case Type::Array:
        out += '[';
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i) out += ',';
            items[i].dumpInto(out);
        }
        out += ']';
        break;
    case Type::Object:
        out += '{';
        for (std::size_t i = 0; i < items.size(); ++i) {
            if (i) out += ',';
            quote(out, names[i]);
            out += ':';
            items[i].dumpInto(out);
        }
        out += '}';
        break;
    }
}

}
