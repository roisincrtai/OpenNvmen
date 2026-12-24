#include "socket.hpp"

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace numen::control {

namespace {

bool address(const std::string &path, sockaddr_un &out) {
    std::memset(&out, 0, sizeof out);
    out.sun_family = AF_UNIX;
    if (path.size() + 1 > sizeof out.sun_path) return false;
    std::memcpy(out.sun_path, path.c_str(), path.size() + 1);
    return true;
}

void quiet(int handle) {
    int on = 1;
    ::setsockopt(handle, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
}

}

Socket &Socket::operator=(Socket &&other) noexcept {
    if (this != &other) {
        close();
        handle_ = other.handle_;
        other.handle_ = -1;
    }
    return *this;
}

Socket Socket::listen(const std::string &path, std::string &error) {
    sockaddr_un where;
    if (!address(path, where)) {
        error = "the socket path is too long: " + path;
        return {};
    }
    Socket socket(::socket(AF_UNIX, SOCK_STREAM, 0));
    if (!socket.open()) {
        error = std::string("no socket: ") + std::strerror(errno);
        return {};
    }
    if (::bind(socket.handle_, reinterpret_cast<sockaddr *>(&where), sizeof where) != 0) {
        error = "cannot bind " + path + ": " + std::strerror(errno);
        return {};
    }
    ::chmod(path.c_str(), S_IRUSR | S_IWUSR);
    if (::listen(socket.handle_, 16) != 0) {
        error = std::string("cannot listen: ") + std::strerror(errno);
        return {};
    }
    return socket;
}

Socket Socket::connect(const std::string &path) {
    sockaddr_un where;
    if (!address(path, where)) return {};
    Socket socket(::socket(AF_UNIX, SOCK_STREAM, 0));
    if (!socket.open()) return {};
    quiet(socket.handle_);
    if (::connect(socket.handle_, reinterpret_cast<sockaddr *>(&where), sizeof where) != 0) return {};
    return socket;
}

void Socket::close() {
    if (handle_ >= 0) ::close(handle_);
    handle_ = -1;
}

bool Socket::readable(int milliseconds) const {
    pollfd watch{handle_, POLLIN, 0};
    return ::poll(&watch, 1, milliseconds) > 0;
}

Socket Socket::accept() const {
    Socket client(::accept(handle_, nullptr, nullptr));
    if (client.open()) quiet(client.handle_);
    return client;
}

long Socket::receive(char *buffer, unsigned long size) const {
    for (;;) {
        long count = ::recv(handle_, buffer, size, 0);
        if (count < 0 && errno == EINTR) continue;
        return count;
    }
}

bool Socket::sendAll(std::string_view data) const {
    while (!data.empty()) {
        long count = ::send(handle_, data.data(), data.size(), 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        data.remove_prefix(static_cast<std::size_t>(count));
    }
    return true;
}

}
