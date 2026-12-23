#include "json.hpp"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <format>
#include <limits>
#include <locale>
#include <sstream>
#include <system_error>

namespace numen::json {

namespace {

std::size_t utf8Sequence(std::string_view text, std::size_t i, std::uint32_t &codepoint) {
    auto byte = [&](std::size_t k) { return static_cast<unsigned char>(text[k]); };
    unsigned char lead = byte(i);
    if (lead < 0x80) {
        codepoint = lead;
        return 1;
    }
    std::size_t length;
    std::uint32_t minimum;
    if ((lead & 0xe0) == 0xc0) {
        length = 2;
        codepoint = lead & 0x1f;
        minimum = 0x80;
    } else if ((lead & 0xf0) == 0xe0) {
        length = 3;
        codepoint = lead & 0x0f;
        minimum = 0x800;
    } else if ((lead & 0xf8) == 0xf0) {
        length = 4;
        codepoint = lead & 0x07;
        minimum = 0x10000;
    } else {
        return 0;
    }
    if (i + length > text.size()) return 0;
    for (std::size_t k = 1; k < length; ++k) {
        unsigned char c = byte(i + k);
        if ((c & 0xc0) != 0x80) return 0;
        codepoint = (codepoint << 6) | (c & 0x3f);
    }
    if (codepoint < minimum || codepoint > 0x10ffff || (codepoint >= 0xd800 && codepoint <= 0xdfff)) return 0;
    return length;
}

void appendUtf8(std::string &out, std::uint32_t c) {
    if (c < 0x80) {
        out.push_back(char(c));
    } else if (c < 0x800) {
        out.push_back(char(0xc0 | (c >> 6)));
        out.push_back(char(0x80 | (c & 0x3f)));
    } else if (c < 0x10000) {
        out.push_back(char(0xe0 | (c >> 12)));
        out.push_back(char(0x80 | ((c >> 6) & 0x3f)));
        out.push_back(char(0x80 | (c & 0x3f)));
    } else {
        out.push_back(char(0xf0 | (c >> 18)));
        out.push_back(char(0x80 | ((c >> 12) & 0x3f)));
        out.push_back(char(0x80 | ((c >> 6) & 0x3f)));
        out.push_back(char(0x80 | (c & 0x3f)));
    }
}

double toDouble(const char *first, const char *last) {
    std::uint64_t mantissa = 0;
    int digits = 0;
    int exponent = 0;
    bool negative = false;
    const char *p = first;
    if (p < last && *p == '-') {
        negative = true;
        ++p;
    }
    bool exact = true;
    for (; p < last && *p >= '0' && *p <= '9'; ++p) {
        if (digits < 19) {
            mantissa = mantissa * 10 + std::uint64_t(*p - '0');
            if (mantissa) ++digits;
        } else {
            exact = false;
        }
    }
    if (p < last && *p == '.') {
        ++p;
        for (; p < last && *p >= '0' && *p <= '9'; ++p) {
            if (digits < 19) {
                mantissa = mantissa * 10 + std::uint64_t(*p - '0');
                if (mantissa) ++digits;
                --exponent;
            } else if (*p != '0') {
                exact = false;
            }
        }
    }
    if (p < last && (*p == 'e' || *p == 'E')) {
        ++p;
        bool negativeExponent = false;
        if (p < last && (*p == '+' || *p == '-')) negativeExponent = *p++ == '-';
        int e = 0;
        for (; p < last && *p >= '0' && *p <= '9'; ++p)
            if (e < 100000) e = e * 10 + (*p - '0');
        exponent += negativeExponent ? -e : e;
    }
    static constexpr double kPowers[] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
                                         1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};
    if (exact && mantissa < (std::uint64_t(1) << 53) && exponent >= -22 && exponent <= 22) {
        double value = double(mantissa);
        value = exponent < 0 ? value / kPowers[-exponent] : value * kPowers[exponent];
        return negative ? -value : value;
    }
    if (exact && mantissa == 0) return negative ? -0.0 : 0.0;
    std::string copy(first, last);
    char *end = nullptr;
    double parsed = std::strtod(copy.c_str(), &end);
    if (end == copy.c_str() + copy.size()) return parsed;
    std::istringstream stream(copy);
    stream.imbue(std::locale::classic());
    double value = 0;
    stream >> value;
    if (stream.fail()) {
        if (exponent > 0) return negative ? -HUGE_VAL : HUGE_VAL;
        return negative ? -0.0 : 0.0;
    }
    return value;
}

class Parser {
public:
    Parser(std::string_view text, const ParseOptions &options) : text_(text), options_(options) {}

    Result<Value> run(Position *where) {
        Value root;
        bool ok = skipSpace() && parseValue(root, 0) && skipSpace();
        if (ok && i_ != text_.size()) ok = failAt("unexpected text after the value");
        if (!ok) {
            Position at = position(errorOffset_);
            if (where) *where = at;
            return Error(Errc::Invalid, std::format("{} at line {}, column {}", error_, at.line, at.column));
        }
        if (where) *where = position(i_);
        return root;
    }

private:
    Position position(std::size_t offset) const {
        Position p;
        p.offset = offset;
        for (std::size_t k = 0; k < offset && k < text_.size(); ++k) {
            if (text_[k] == '\n') {
                ++p.line;
                p.column = 1;
            } else if ((static_cast<unsigned char>(text_[k]) & 0xc0) != 0x80) {
                ++p.column;
            }
        }
        return p;
    }

    bool failAt(std::string message) { return failAt(std::move(message), i_); }
    bool failAt(std::string message, std::size_t offset) {
        if (error_.empty()) {
            error_ = std::move(message);
            errorOffset_ = offset;
        }
        return false;
    }

    bool atEnd() const { return i_ >= text_.size(); }
    char peek() const { return text_[i_]; }

    bool skipSpace() {
        while (!atEnd()) {
            char c = peek();
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++i_;
            } else if (c == '/' && options_.allowComments && i_ + 1 < text_.size()) {
                if (text_[i_ + 1] == '/') {
                    while (!atEnd() && peek() != '\n') ++i_;
                } else if (text_[i_ + 1] == '*') {
                    std::size_t start = i_;
                    i_ += 2;
                    while (i_ + 1 < text_.size() && !(text_[i_] == '*' && text_[i_ + 1] == '/')) ++i_;
                    if (i_ + 1 >= text_.size()) return failAt("a comment is not closed", start);
                    i_ += 2;
                } else {
                    return true;
                }
            } else {
                return true;
            }
        }
        return true;
    }

    bool literal(std::string_view word) {
        if (text_.substr(i_, word.size()) != word) return failAt("unknown word");
        i_ += word.size();
        return true;
    }

    bool parseValue(Value &out, std::size_t depth) {
        if (atEnd()) return failAt("the text ends where a value was expected");
        switch (peek()) {
        case '{': return parseObject(out, depth + 1);
        case '[': return parseArray(out, depth + 1);
        case '"': {
            std::string s;
            if (!parseString(s)) return false;
            out = Value(std::move(s));
            return true;
        }
        case 't':
            if (!literal("true")) return false;
            out = Value(true);
            return true;
        case 'f':
            if (!literal("false")) return false;
            out = Value(false);
            return true;
        case 'n':
            if (!literal("null")) return false;
            out = Value();
            return true;
        default:
            if (peek() == '-' || (peek() >= '0' && peek() <= '9')) return parseNumber(out);
            return failAt("unexpected character");
        }
    }

    bool parseObject(Value &out, std::size_t depth) {
        if (depth > options_.maxDepth) return failAt("the values are nested too deeply");
        ++i_;
        Value::Object members;
        if (!skipSpace()) return false;
        if (!atEnd() && peek() == '}') {
            ++i_;
            out = Value(std::move(members));
            return true;
        }
        while (true) {
            if (!skipSpace()) return false;
            if (atEnd()) return failAt("an object is not closed");
            if (peek() == '}' && options_.allowTrailingCommas && !members.empty()) {
                ++i_;
                break;
            }
            if (peek() != '"') return failAt("a key must be a string");
            std::string key;
            if (!parseString(key)) return false;
            if (!skipSpace()) return false;
            if (atEnd() || peek() != ':') return failAt("expected ':' after a key");
            ++i_;
            if (!skipSpace()) return false;
            Value value;
            if (!parseValue(value, depth)) return false;
            members.push_back({std::move(key), std::move(value)});
            if (!skipSpace()) return false;
            if (atEnd()) return failAt("an object is not closed");
            if (peek() == ',') {
                ++i_;
                continue;
            }
            if (peek() == '}') {
                ++i_;
                break;
            }
            return failAt("expected ',' or '}' in an object");
        }
        out = Value(std::move(members));
        return true;
    }

    bool parseArray(Value &out, std::size_t depth) {
        if (depth > options_.maxDepth) return failAt("the values are nested too deeply");
        ++i_;
        Value::Array items;
        if (!skipSpace()) return false;
        if (!atEnd() && peek() == ']') {
            ++i_;
            out = Value(std::move(items));
            return true;
        }
        while (true) {
            if (!skipSpace()) return false;
            if (atEnd()) return failAt("an array is not closed");
            if (peek() == ']' && options_.allowTrailingCommas && !items.empty()) {
                ++i_;
                break;
            }
            Value value;
            if (!parseValue(value, depth)) return false;
            items.push_back(std::move(value));
            if (!skipSpace()) return false;
            if (atEnd()) return failAt("an array is not closed");
            if (peek() == ',') {
                ++i_;
                continue;
            }
            if (peek() == ']') {
                ++i_;
                break;
            }
            return failAt("expected ',' or ']' in an array");
        }
        out = Value(std::move(items));
        return true;
    }

    bool hex4(std::uint32_t &value) {
        if (i_ + 4 > text_.size()) return failAt("a \\u escape needs four hexadecimal digits");
        value = 0;
        for (int k = 0; k < 4; ++k) {
            char c = text_[i_ + std::size_t(k)];
            value <<= 4;
            if (c >= '0' && c <= '9')
                value |= std::uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f')
                value |= std::uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F')
                value |= std::uint32_t(c - 'A' + 10);
            else
                return failAt("a \\u escape needs four hexadecimal digits", i_ + std::size_t(k));
        }
        i_ += 4;
        return true;
    }

    bool parseString(std::string &out) {
        std::size_t start = i_;
        ++i_;
        while (true) {
            if (atEnd()) return failAt("a string is not closed", start);
            unsigned char c = static_cast<unsigned char>(peek());
            if (c == '"') {
                ++i_;
                return true;
            }
            if (c < 0x20) return failAt("a control character must be escaped in a string");
            if (c == '\\') {
                ++i_;
                if (atEnd()) return failAt("a string is not closed", start);
                char e = peek();
                ++i_;
                switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    std::uint32_t code;
                    if (!hex4(code)) return false;
                    if (code >= 0xd800 && code <= 0xdbff) {
                        if (i_ + 2 > text_.size() || text_[i_] != '\\' || text_[i_ + 1] != 'u')
                            return failAt("a high surrogate must be followed by a low surrogate");
                        i_ += 2;
                        std::uint32_t low;
                        if (!hex4(low)) return false;
                        if (low < 0xdc00 || low > 0xdfff) return failAt("a high surrogate must be followed by a low surrogate");
                        code = 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00);
                    } else if (code >= 0xdc00 && code <= 0xdfff) {
                        return failAt("a low surrogate without a high surrogate");
                    }
                    appendUtf8(out, code);
                    break;
                }
                default: return failAt("unknown escape in a string", i_ - 1);
                }
                continue;
            }
            if (c < 0x80) {
                std::size_t run = i_;
                while (run < text_.size()) {
                    unsigned char r = static_cast<unsigned char>(text_[run]);
                    if (r == '"' || r == '\\' || r < 0x20 || r >= 0x80) break;
                    ++run;
                }
                out.append(text_.substr(i_, run - i_));
                i_ = run;
                continue;
            }
            std::uint32_t codepoint;
            std::size_t length = utf8Sequence(text_, i_, codepoint);
            if (length == 0) return failAt("a string is not valid UTF-8");
            out.append(text_.substr(i_, length));
            i_ += length;
        }
    }

    bool parseNumber(Value &out) {
        std::size_t start = i_;
        bool negative = false;
        if (peek() == '-') {
            negative = true;
            ++i_;
        }
        if (atEnd()) return failAt("a number has no digits", start);
        if (peek() == '0') {
            ++i_;
            if (!atEnd() && peek() >= '0' && peek() <= '9') return failAt("a number cannot start with 0", start);
        } else if (peek() >= '1' && peek() <= '9') {
            while (!atEnd() && peek() >= '0' && peek() <= '9') ++i_;
        } else {
            return failAt("a number has no digits", start);
        }
        bool integer = true;
        if (!atEnd() && peek() == '.') {
            integer = false;
            ++i_;
            if (atEnd() || peek() < '0' || peek() > '9') return failAt("a number needs digits after '.'", start);
            while (!atEnd() && peek() >= '0' && peek() <= '9') ++i_;
        }
        if (!atEnd() && (peek() == 'e' || peek() == 'E')) {
            integer = false;
            ++i_;
            if (!atEnd() && (peek() == '+' || peek() == '-')) ++i_;
            if (atEnd() || peek() < '0' || peek() > '9') return failAt("a number needs digits in its exponent", start);
            while (!atEnd() && peek() >= '0' && peek() <= '9') ++i_;
        }
        const char *first = text_.data() + start;
        const char *last = text_.data() + i_;
        if (integer) {
            if (negative) {
                std::int64_t v;
                auto [p, ec] = std::from_chars(first, last, v);
                if (ec == std::errc() && p == last) {
                    out = Value(v);
                    return true;
                }
            } else {
                std::uint64_t v;
                auto [p, ec] = std::from_chars(first, last, v);
                if (ec == std::errc() && p == last) {
                    out = Value(v);
                    return true;
                }
            }
        }
        double d = toDouble(first, last);
        if (!std::isfinite(d)) return failAt("a number is too large", start);
        out = Value(d);
        return true;
    }

    std::string_view text_;
    const ParseOptions &options_;
    std::size_t i_ = 0;
    std::string error_;
    std::size_t errorOffset_ = 0;
};

void newline(std::string &out, const WriteOptions &options, int depth) {
    if (!options.pretty) return;
    out.push_back('\n');
    out.append(std::size_t(std::max(0, options.indent) * depth), ' ');
}

void quoteInto(std::string &out, std::string_view text, bool asciiOnly) {
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back('"');
    std::size_t i = 0;
    while (i < text.size()) {
        auto c = static_cast<unsigned char>(text[i]);
        if (c >= 0x20 && c < 0x80 && c != '"' && c != '\\') {
            std::size_t run = i;
            while (run < text.size()) {
                auto r = static_cast<unsigned char>(text[run]);
                if (r < 0x20 || r >= 0x80 || r == '"' || r == '\\') break;
                ++run;
            }
            out.append(text.substr(i, run - i));
            i = run;
            continue;
        }
        switch (c) {
        case '"': out += "\\\""; ++i; continue;
        case '\\': out += "\\\\"; ++i; continue;
        case '\b': out += "\\b"; ++i; continue;
        case '\f': out += "\\f"; ++i; continue;
        case '\n': out += "\\n"; ++i; continue;
        case '\r': out += "\\r"; ++i; continue;
        case '\t': out += "\\t"; ++i; continue;
        default: break;
        }
        if (c < 0x20) {
            out += "\\u00";
            out.push_back(kHex[c >> 4]);
            out.push_back(kHex[c & 15]);
            ++i;
            continue;
        }
        std::uint32_t codepoint;
        std::size_t length = utf8Sequence(text, i, codepoint);
        if (length == 0) {
            codepoint = 0xfffd;
            length = 1;
            if (!asciiOnly) {
                appendUtf8(out, codepoint);
                i += length;
                continue;
            }
        }
        if (asciiOnly) {
            auto unit = [&](std::uint32_t u) {
                out += "\\u";
                for (int shift = 12; shift >= 0; shift -= 4) out.push_back(kHex[(u >> shift) & 15]);
            };
            if (codepoint >= 0x10000) {
                std::uint32_t v = codepoint - 0x10000;
                unit(0xd800 + (v >> 10));
                unit(0xdc00 + (v & 0x3ff));
            } else {
                unit(codepoint);
            }
        } else {
            out.append(text.substr(i, length));
        }
        i += length;
    }
    out.push_back('"');
}

void writeValue(std::string &out, const Value &value, const WriteOptions &options, int depth) {
    switch (value.kind()) {
    case Value::Kind::Null: out += "null"; return;
    case Value::Kind::Bool: out += value.asBool() ? "true" : "false"; return;
    case Value::Kind::Int: {
        char buffer[32];
        auto [p, ec] = std::to_chars(buffer, buffer + sizeof buffer, *value.toInt());
        out.append(buffer, p);
        return;
    }
    case Value::Kind::UInt: {
        char buffer[32];
        auto [p, ec] = std::to_chars(buffer, buffer + sizeof buffer, *value.toUInt());
        out.append(buffer, p);
        return;
    }
    case Value::Kind::Double: out += number(*value.toDouble()); return;
    case Value::Kind::String: quoteInto(out, value.string(), options.asciiOnly); return;
    case Value::Kind::Array: {
        auto &items = value.items();
        if (items.empty()) {
            out += "[]";
            return;
        }
        out.push_back('[');
        for (std::size_t k = 0; k < items.size(); ++k) {
            if (k) out.push_back(',');
            newline(out, options, depth + 1);
            writeValue(out, items[k], options, depth + 1);
        }
        newline(out, options, depth);
        out.push_back(']');
        return;
    }
    case Value::Kind::Object: {
        auto &members = value.members();
        if (members.empty()) {
            out += "{}";
            return;
        }
        out.push_back('{');
        for (std::size_t k = 0; k < members.size(); ++k) {
            if (k) out.push_back(',');
            newline(out, options, depth + 1);
            quoteInto(out, members[k].key, options.asciiOnly);
            out += options.pretty ? ": " : ":";
            writeValue(out, members[k].value, options, depth + 1);
        }
        newline(out, options, depth);
        out.push_back('}');
        return;
    }
    }
}

}

Result<Value> parse(std::string_view text, const ParseOptions &options) { return parse(text, options, nullptr); }

Result<Value> parse(std::string_view text, const ParseOptions &options, Position *where) {
    Parser parser(text, options);
    return parser.run(where);
}

std::string number(double value) {
    if (!std::isfinite(value)) return "null";
    char buffer[64];
    auto [p, ec] = std::to_chars(buffer, buffer + sizeof buffer, value);
    std::string text(buffer, p);
    if (text.find_first_of(".eE") == std::string::npos) text += ".0";
    return text;
}

std::string quote(std::string_view text, bool asciiOnly) {
    std::string out;
    quoteInto(out, text, asciiOnly);
    return out;
}

void writeTo(std::string &out, const Value &value, const WriteOptions &options) { writeValue(out, value, options, 0); }

std::string write(const Value &value, const WriteOptions &options) {
    std::string out;
    writeValue(out, value, options, 0);
    return out;
}

bool validUtf8(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size()) {
        std::uint32_t codepoint;
        std::size_t length = utf8Sequence(text, i, codepoint);
        if (length == 0) return false;
        i += length;
    }
    return true;
}

}
