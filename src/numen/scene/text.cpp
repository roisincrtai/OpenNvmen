#include "scene/text.hpp"

#include "scene/number.hpp"

#include <charconv>
#include <cmath>

namespace numen::scene {

void TextWriter::separate() {
    if (!out.empty() && out.back() != '\n') out += ' ';
}

TextWriter &TextWriter::word(std::string_view w) {
    separate();
    out += w;
    return *this;
}

TextWriter &TextWriter::newline() {
    out += '\n';
    return *this;
}

TextWriter &TextWriter::quoted(std::string_view s) {
    separate();
    out += '"';
    for (char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default: out += c;
        }
    }
    out += '"';
    return *this;
}

TextWriter &TextWriter::number(float f) {
    separate();
    if (std::isnan(f)) {
        out += "nan";
        return *this;
    }
    char buffer[32];
    auto result = std::to_chars(buffer, buffer + sizeof buffer, f);
    out.append(buffer, result.ptr);
    return *this;
}

TextWriter &TextWriter::integer(std::int64_t i) {
    separate();
    char buffer[24];
    auto result = std::to_chars(buffer, buffer + sizeof buffer, i);
    out.append(buffer, result.ptr);
    return *this;
}

TextWriter &TextWriter::boolean(bool b) { return word(b ? "true" : "false"); }
TextWriter &TextWriter::vec2(Vec2 v) { return number(v.x).number(v.y); }
TextWriter &TextWriter::vec3(Vec3 v) { return number(v.x).number(v.y).number(v.z); }
TextWriter &TextWriter::quat(Quat q) { return number(q.x).number(q.y).number(q.z).number(q.w); }
TextWriter &TextWriter::transform(const Transform &t) { return vec3(t.position).quat(t.rotation).vec3(t.scale); }

void TextReader::skipSpace() {
    while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t' || rest.front() == '\n' || rest.front() == '\r'))
        rest.remove_prefix(1);
}

std::string_view TextReader::token() {
    skipSpace();
    std::size_t n = 0;
    while (n < rest.size() && rest[n] != ' ' && rest[n] != '\t' && rest[n] != '\n' && rest[n] != '\r') ++n;
    std::string_view t = rest.substr(0, n);
    rest.remove_prefix(n);
    return t;
}

bool TextReader::atEnd() {
    skipSpace();
    return rest.empty();
}

bool TextReader::word(std::string &w) {
    std::string_view t = token();
    if (t.empty()) return false;
    w.assign(t);
    return true;
}

bool TextReader::expect(std::string_view w) {
    std::string_view saved = rest;
    if (token() == w) return true;
    rest = saved;
    return false;
}

bool TextReader::quoted(std::string &s) {
    skipSpace();
    if (rest.empty() || rest.front() != '"') return false;
    std::size_t i = 1;
    s.clear();
    while (i < rest.size()) {
        char c = rest[i++];
        if (c == '"') {
            rest.remove_prefix(i);
            return true;
        }
        if (c == '\\') {
            if (i >= rest.size()) return false;
            char e = rest[i++];
            switch (e) {
            case 'n': s += '\n'; break;
            case 'r': s += '\r'; break;
            case 't': s += '\t'; break;
            case '"': s += '"'; break;
            case '\\': s += '\\'; break;
            default: return false;
            }
        } else {
            s += c;
        }
    }
    return false;
}

bool TextReader::number(float &f) {
    std::string_view t = token();
    if (t.empty()) return false;
    return parseNumber(t, f);
}

bool TextReader::integer(std::int64_t &i) {
    std::string_view t = token();
    if (t.empty()) return false;
    auto result = std::from_chars(t.data(), t.data() + t.size(), i);
    return result.ec == std::errc() && result.ptr == t.data() + t.size();
}

bool TextReader::boolean(bool &b) {
    std::string_view t = token();
    if (t == "true") b = true;
    else if (t == "false") b = false;
    else return false;
    return true;
}

bool TextReader::vec2(Vec2 &v) { return number(v.x) && number(v.y); }
bool TextReader::vec3(Vec3 &v) { return number(v.x) && number(v.y) && number(v.z); }
bool TextReader::quat(Quat &q) { return number(q.x) && number(q.y) && number(q.z) && number(q.w); }
bool TextReader::transform(Transform &t) { return vec3(t.position) && quat(t.rotation) && vec3(t.scale); }

}
