#pragma once

#include <string>

namespace numen {

class JobSystem;

std::string coreStatus(const JobSystem *jobs = nullptr);

}
