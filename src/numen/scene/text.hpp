#pragma once

#include "math.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace numen::scene {

class TextWriter {
public:
    TextWriter &word(std::string_view w);
    TextWriter &newline();
    TextWriter &quoted(std::string_view s);
    TextWriter &number(float f);
    TextWriter &integer(std::int64_t i);
    TextWriter &boolean(bool b);
    TextWriter &vec2(Vec2 v);
    TextWriter &vec3(Vec3 v);
    TextWriter &quat(Quat q);
    TextWriter &transform(const Transform &t);

    const std::string &text() const { return out; }
    std::string take() { return std::move(out); }

private:
    void separate();
    std::string out;
};

class TextReader {
public:
    explicit TextReader(std::string_view text) : rest(text) {}

    bool word(std::string &w);
    bool expect(std::string_view w);
    bool quoted(std::string &s);
    bool number(float &f);
    bool integer(std::int64_t &i);
    bool boolean(bool &b);
    bool vec2(Vec2 &v);
    bool vec3(Vec3 &v);
    bool quat(Quat &q);
    bool transform(Transform &t);
    bool atEnd();
    std::string_view remaining() const { return rest; }

private:
    std::string_view token();
    void skipSpace();
    std::string_view rest;
};

}
