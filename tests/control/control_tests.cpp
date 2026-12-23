#include "../check.hpp"
#include "client.hpp"
#include "message.hpp"
#include "server.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace numen::control;
using numen::testing::check;

namespace {

std::string unique(const std::string &stem) { return stem + "-" + std::to_string(::getpid()); }

void parsing() {
    Request plain = parse("status");
    check(plain.valid && plain.command == "status" && plain.arguments.empty(), "a bare command");
    Request numbers = parse("pixel 3  4\r");
    check(numbers.valid && numbers.command == "pixel" && numbers.arguments == std::vector<std::string>{"3", "4"}, "arguments split on spaces");
    Request quoted = parse("screenshot \"/a b/c \\\"d\\\".png\"");
    check(quoted.valid && quoted.arguments.size() == 1 && quoted.arguments[0] == "/a b/c \"d\".png", "quoted argument with escapes");
    Request empty = parse("say \"\"");
    check(empty.valid && empty.arguments.size() == 1 && empty.arguments[0].empty(), "an empty quoted argument");
    check(!parse("").valid && !parse("   ").valid, "an empty line is not a command");
    check(!parse("say \"open").valid, "an unclosed quote is not a command");
    std::vector<std::string> words{"screenshot", "/tmp/a b.png", "q\"uote", "back\\slash", ""};
    Request round = parse(join(words));
    std::vector<std::string> back{round.command};
    back.insert(back.end(), round.arguments.begin(), round.arguments.end());
    check(round.valid && back == words, "join and parse round trip");
    check(escape("a\"b\\c\nd\x01") == "a\\\"b\\\\c\\nd\\u0001", "JSON escaping");
    check(succeeded("{\"ok\":true}") && !succeeded(failure("no")), "success is read from the answer");
    check(failure("bad \"x\"") == "{\"ok\":false,\"error\":\"bad \\\"x\\\"\"}", "failure answer");
    check(validSession("game-1.test_2") && !validSession("") && !validSession("a/b") && !validSession("..") &&
              !validSession(std::string(41, 'a')),
          "session names");
}

void answering() {
    std::string session = unique("control-answer");
    Server server;
    check(server.start(session), "the server starts: " + server.error());
    check(std::filesystem::exists(socketPath(session)), "the socket file exists");
    Server second;
    check(!second.start(session) && second.error().find("in use") != std::string::npos, "a session in use is refused");
    std::atomic<bool> done{false};
    std::thread main([&] {
        Server copy = server;
        while (!done) {
            Pending pending = copy.take();
            if (pending.id == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            Request request = parse(pending.line);
            copy.answer(pending.id, "{\"ok\":true,\"echo\":\"" + escape(request.command) + "\",\"count\":" +
                                        std::to_string(request.arguments.size()) + "}");
        }
    });
    std::string reply;
    check(request(session, "hello 1 2", reply) == Outcome::Answered && reply == "{\"ok\":true,\"echo\":\"hello\",\"count\":2}",
          "a request is answered");
    std::vector<std::thread> clients;
    std::atomic<int> answered{0};
    for (int c = 0; c < 6; ++c) {
        clients.emplace_back([&, c] {
            for (int i = 0; i < 25; ++i) {
                std::string mine;
                std::string word = "c" + std::to_string(c) + "i" + std::to_string(i);
                if (request(session, word, mine) == Outcome::Answered && mine.find("\"echo\":\"" + word + "\"") != std::string::npos)
                    ++answered;
            }
        });
    }
    for (auto &client : clients) client.join();
    check(answered == 150, "150 requests from 6 clients at once are each answered with their own reply");
    done = true;
    main.join();
    server.stop();
    check(!std::filesystem::exists(socketPath(session)), "stopping removes the socket file");
    check(request(session, "ping", reply) == Outcome::NoProgram, "nothing answers after stopping");
}

void patience() {
    std::string session = unique("control-patience");
    Server server;
    server.setPatience(200);
    check(server.start(session), "a silent server starts");
    std::string reply;
    auto before = std::chrono::steady_clock::now();
    Outcome outcome = request(session, "ping", reply, 5000);
    auto waited = std::chrono::steady_clock::now() - before;
    check(outcome == Outcome::Answered && !succeeded(reply) && reply.find("no answer in time") != std::string::npos,
          "a program that does not answer gives an error");
    check(waited < std::chrono::seconds(2), "the error comes after the program's patience");
    server.stop();
}

void stale() {
    std::string session = unique("control-stale");
    std::filesystem::create_directories(socketFolder());
    std::ofstream(socketPath(session)) << "left behind";
    Server server;
    check(server.start(session), "a file left by an ended program is replaced: " + server.error());
    server.stop();
    Server badName;
    check(!badName.start("no/slash"), "a bad session name is refused");
}

void stopping() {
    std::string session = unique("control-stopping");
    Server server;
    check(server.start(session), "a server starts again");
    std::string reply;
    std::thread waiting([&] { request(session, "ping", reply, 5000); });
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    server.stop();
    waiting.join();
    check(!succeeded(reply), "a request waiting while the program stops gets an error, not a hang");
    check(server.start(session), "a stopped server can start again");
    server.stop();
}

}

int main() {
    parsing();
    answering();
    patience();
    stale();
    stopping();
    return numen::testing::finish("control");
}
