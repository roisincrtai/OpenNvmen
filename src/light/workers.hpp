#pragma once

#include <cstddef>
#include <functional>

namespace nvmen::light {

class Workers {
public:
    using Body = std::function<void(std::size_t begin, std::size_t end)>;

    static Workers &shared();

    unsigned size() const;
    void run(std::size_t count, std::size_t grain, const Body &body);
};

}
