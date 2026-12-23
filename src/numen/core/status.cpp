#include "status.hpp"

#include "jobs.hpp"
#include "log.hpp"
#include "memory.hpp"
#include "name.hpp"

#include <format>

namespace numen {

std::string coreStatus(const JobSystem *jobs) {
    std::string out = "{\"memory\":" + memoryReport();
    if (jobs) {
        JobStats stats = jobs->stats();
        out += std::format(",\"jobs\":{{\"workers\":{},\"executed\":{},\"stolen\":{},\"sleeps\":{},\"mainTasks\":{},\"outstanding\":{},"
                           "\"mainQueued\":{}}}",
                           jobs->workers(), stats.executed, stats.stolen, stats.sleeps, stats.mainTasks, jobs->outstanding(),
                           jobs->mainQueued());
    }
    out += std::format(",\"names\":{{\"count\":{},\"bytes\":{},\"collisions\":{}}}", Name::count(), Name::bytes(), Name::collisions());
    auto &log = logger();
    out += std::format(",\"log\":{{\"warnings\":{},\"errors\":{},\"fatal\":{}}}}}", log.written(LogLevel::Warning),
                       log.written(LogLevel::Error), log.written(LogLevel::Fatal));
    return out;
}

}
