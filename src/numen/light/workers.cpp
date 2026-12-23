#include "workers.hpp"

#include "jobs.hpp"

#include <algorithm>

namespace numen::light {

Workers &Workers::shared() {
    static Workers workers;
    return workers;
}

unsigned Workers::size() const { return static_cast<unsigned>(std::max(1, numen::JobSystem::engine().participants())); }

void Workers::run(std::size_t count, std::size_t grain, const Body &body) {
    if (count == 0) return;
    grain = std::max<std::size_t>(grain, 1);
    if (count <= grain) {
        body(0, count);
        return;
    }
    numen::JobSystem::engine().parallelFor(0, count, grain, [&body](std::size_t begin, std::size_t end) { body(begin, end); });
}

}
