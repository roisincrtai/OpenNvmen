#pragma once

#include <cstdint>
#include <memory>
#include <string>

namespace numen::control {

struct Pending {
    std::uint64_t id = 0;
    std::string line;
};

class Server {
public:
    Server();

    bool start(const std::string &session);
    void stop();
    bool running() const;
    std::string path() const;
    std::string error() const;
    void setPatience(int milliseconds);

    Pending take();
    void answer(std::uint64_t id, const std::string &reply);

private:
    struct State;
    std::shared_ptr<State> state_;
};

}
