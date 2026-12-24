#include "client.hpp"

#include "message.hpp"
#include "socket.hpp"

#include <chrono>

namespace numen::control {

Outcome request(const std::string &session, const std::string &line, std::string &reply, int milliseconds) {
    reply.clear();
    if (!validSession(session)) return Outcome::NoProgram;
    Socket socket = Socket::connect(socketPath(session));
    if (!socket.open()) return Outcome::NoProgram;
    if (!socket.sendAll(line + "\n")) return Outcome::NoAnswer;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
    std::string buffer;
    while (std::chrono::steady_clock::now() < deadline) {
        if (!socket.readable(50)) continue;
        char chunk[4096];
        long count = socket.receive(chunk, sizeof chunk);
        if (count <= 0) return Outcome::NoAnswer;
        buffer.append(chunk, static_cast<std::size_t>(count));
        auto end = buffer.find('\n');
        if (end != std::string::npos) {
            reply = buffer.substr(0, end);
            return Outcome::Answered;
        }
    }
    return Outcome::NoAnswer;
}

}
