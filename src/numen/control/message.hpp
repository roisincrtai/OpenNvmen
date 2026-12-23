#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace numen::control {

struct Request {
    bool valid = false;
    std::string command;
    std::vector<std::string> arguments;
};

Request parse(const std::string &line);
std::string join(const std::vector<std::string> &words);
std::string escape(std::string_view text);
std::string failure(std::string_view message);
bool succeeded(std::string_view reply);

bool validSession(const std::string &session);
std::string socketFolder();
std::string socketPath(const std::string &session);

}
