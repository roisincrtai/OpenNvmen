#pragma once

#include "result.hpp"
#include "value.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace numen::json {

struct ParseOptions {
    std::size_t maxDepth = 256;
    bool allowComments = false;
    bool allowTrailingCommas = false;
};

struct Position {
    std::size_t offset = 0;
    std::size_t line = 1;
    std::size_t column = 1;
};

Result<Value> parse(std::string_view text, const ParseOptions &options = {});
Result<Value> parse(std::string_view text, const ParseOptions &options, Position *where);

struct WriteOptions {
    bool pretty = false;
    int indent = 2;
    bool asciiOnly = false;
};

std::string write(const Value &value, const WriteOptions &options = {});
void writeTo(std::string &out, const Value &value, const WriteOptions &options = {});
std::string quote(std::string_view text, bool asciiOnly = false);
std::string number(double value);

bool validUtf8(std::string_view text);

}
