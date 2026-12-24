#pragma once

#include <string>

namespace numen::control {

enum class Outcome { Answered, NoProgram, NoAnswer };

Outcome request(const std::string &session, const std::string &line, std::string &reply, int milliseconds = 30000);

}
