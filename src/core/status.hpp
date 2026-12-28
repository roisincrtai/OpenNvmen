#pragma once

#include <string>

namespace nvmen {

class JobSystem;

std::string coreStatus(const JobSystem *jobs = nullptr);

}
