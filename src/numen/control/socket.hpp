#pragma once

#include <string>
#include <string_view>

namespace numen::control {

class Socket {
public:
    Socket() = default;
    explicit Socket(int handle) : handle_(handle) {}
    Socket(const Socket &) = delete;
    Socket &operator=(const Socket &) = delete;
    Socket(Socket &&other) noexcept : handle_(other.handle_) { other.handle_ = -1; }
    Socket &operator=(Socket &&other) noexcept;
    ~Socket() { close(); }

    static Socket listen(const std::string &path, std::string &error);
    static Socket connect(const std::string &path);

    bool open() const { return handle_ >= 0; }
    void close();
    bool readable(int milliseconds) const;
    Socket accept() const;
    long receive(char *buffer, unsigned long size) const;
    bool sendAll(std::string_view data) const;

private:
    int handle_ = -1;
};

}
