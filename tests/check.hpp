#pragma once

#include <cstdio>
#include <string>

namespace numen::testing {

inline int failures = 0;
inline int checks = 0;

inline void check(bool condition, const std::string &description) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAILED: %s\n", description.c_str());
    }
}

inline int finish(const char *suite) {
    std::printf("%s: %d checks, %d failed\n", suite, checks, failures);
    return failures == 0 ? 0 : 1;
}

}
