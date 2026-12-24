#include "server.hpp"

#include "message.hpp"
#include "socket.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace numen::control {

struct Server::State {
    struct Connection {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };

    mutable std::mutex mutex;
    std::condition_variable answered;
    std::deque<Pending> queue;
    std::map<std::uint64_t, std::optional<std::string>> answers;
    std::uint64_t nextId = 1;
    std::atomic<bool> stopping{false};
    std::atomic<int> patience{10000};
    Socket listener;
    std::string path;
    std::string error;
    std::thread acceptor;
    std::vector<Connection> connections;
    bool started = false;

    ~State() { stop(); }

    void stop() {
        if (!started) return;
        stopping = true;
        answered.notify_all();
        if (acceptor.joinable()) acceptor.join();
        std::vector<Connection> finishing;
        {
            std::lock_guard lock(mutex);
            finishing.swap(connections);
        }
        for (auto &connection : finishing)
            if (connection.thread.joinable()) connection.thread.join();
        listener.close();
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
        started = false;
    }

    void accepting() {
        while (!stopping) {
            if (!listener.readable(100)) continue;
            Socket client = listener.accept();
            if (!client.open()) continue;
            auto done = std::make_shared<std::atomic<bool>>(false);
            std::lock_guard lock(mutex);
            for (auto it = connections.begin(); it != connections.end();) {
                if (*it->done) {
                    it->thread.join();
                    it = connections.erase(it);
                } else {
                    ++it;
                }
            }
            connections.push_back({std::thread([this, socket = std::move(client), done]() mutable {
                                       serving(socket);
                                       *done = true;
                                   }),
                                   done});
        }
    }

    std::string ask(const std::string &line) {
        std::unique_lock lock(mutex);
        std::uint64_t id = nextId++;
        queue.push_back({id, line});
        answers[id];
        bool replied = answered.wait_for(lock, std::chrono::milliseconds(patience.load()),
                                         [&] { return answers[id].has_value() || stopping; });
        std::string reply;
        if (answers[id].has_value()) {
            reply = std::move(*answers[id]);
        } else {
            reply = failure(replied ? "the program is stopping" : "the program gave no answer in time");
            for (auto it = queue.begin(); it != queue.end(); ++it) {
                if (it->id == id) {
                    queue.erase(it);
                    break;
                }
            }
        }
        answers.erase(id);
        return reply;
    }

    void serving(Socket &socket) {
        std::string buffer;
        while (!stopping) {
            if (!socket.readable(100)) continue;
            char chunk[4096];
            long count = socket.receive(chunk, sizeof chunk);
            if (count <= 0) break;
            buffer.append(chunk, static_cast<std::size_t>(count));
            if (buffer.size() > (1u << 20)) break;
            std::size_t end;
            while ((end = buffer.find('\n')) != std::string::npos) {
                std::string line = buffer.substr(0, end);
                buffer.erase(0, end + 1);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (!socket.sendAll(ask(line) + "\n")) return;
            }
        }
    }
};

Server::Server() : state_(std::make_shared<State>()) {}

bool Server::start(const std::string &session) {
    State &s = *state_;
    if (s.started) {
        s.error = "already started";
        return false;
    }
    if (!validSession(session)) {
        s.error = "a session name is 1 to 40 letters, digits, '-', '_' or '.'";
        return false;
    }
    std::error_code problem;
    std::filesystem::create_directories(socketFolder(), problem);
    std::filesystem::permissions(socketFolder(), std::filesystem::perms::owner_all, problem);
    s.path = socketPath(session);
    if (std::filesystem::exists(s.path)) {
        Socket probe = Socket::connect(s.path);
        if (probe.open()) {
            s.error = "session " + session + " is already in use";
            return false;
        }
        std::filesystem::remove(s.path, problem);
    }
    s.listener = Socket::listen(s.path, s.error);
    if (!s.listener.open()) return false;
    s.stopping = false;
    s.started = true;
    s.acceptor = std::thread([&s] { s.accepting(); });
    return true;
}

void Server::stop() { state_->stop(); }

bool Server::running() const { return state_->started; }

std::string Server::path() const { return state_->path; }

std::string Server::error() const { return state_->error; }

void Server::setPatience(int milliseconds) { state_->patience = milliseconds; }

Pending Server::take() {
    std::lock_guard lock(state_->mutex);
    if (state_->queue.empty()) return {};
    Pending pending = std::move(state_->queue.front());
    state_->queue.pop_front();
    return pending;
}

void Server::answer(std::uint64_t id, const std::string &reply) {
    {
        std::lock_guard lock(state_->mutex);
        auto it = state_->answers.find(id);
        if (it == state_->answers.end()) return;
        it->second = reply;
    }
    state_->answered.notify_all();
}

}
