#pragma once

#include <cstddef>
#include <functional>
#include <memory>

namespace numen::light {

class Workers {
public:
    using Body = std::function<void(std::size_t begin, std::size_t end)>;

    explicit Workers(unsigned count = 0);
    ~Workers();
    Workers(const Workers &) = delete;
    Workers &operator=(const Workers &) = delete;

    static Workers &shared();

    unsigned size() const;
    void run(std::size_t count, std::size_t grain, const Body &body);

private:
    struct State;
    std::unique_ptr<State> state_;
};

}
