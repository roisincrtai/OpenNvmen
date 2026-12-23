#include "message.hpp"

#include <cstdio>
#include <cstdlib>
#include <unistd.h>

namespace numen::control {

Request parse(const std::string &line) {
    Request request;
    std::vector<std::string> words;
    std::string word;
    bool inWord = false;
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (quoted) {
            if (c == '\\' && i + 1 < line.size()) {
                word += line[++i];
            } else if (c == '"') {
                quoted = false;
            } else {
                word += c;
            }
        } else if (c == '"') {
            quoted = true;
            inWord = true;
        } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (inWord) words.push_back(std::move(word));
            word.clear();
            inWord = false;
        } else {
            word += c;
            inWord = true;
        }
    }
    if (quoted) return request;
    if (inWord) words.push_back(std::move(word));
    if (words.empty()) return request;
    request.valid = true;
    request.command = std::move(words.front());
    request.arguments.assign(std::make_move_iterator(words.begin() + 1), std::make_move_iterator(words.end()));
    return request;
}

std::string join(const std::vector<std::string> &words) {
    std::string line;
    for (const auto &word : words) {
        if (!line.empty()) line += ' ';
        bool plain = !word.empty() && word.find_first_of(" \t\r\n\"\\") == std::string::npos;
        if (plain) {
            line += word;
            continue;
        }
        line += '"';
        for (char c : word) {
            if (c == '"' || c == '\\') line += '\\';
            if (c == '\n' || c == '\r') c = ' ';
            line += c;
        }
        line += '"';
    }
    return line;
}

std::string escape(std::string_view text) {
    std::string out;
    out.reserve(text.size() + 2);
    for (unsigned char c : text) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char code[8];
                std::snprintf(code, sizeof code, "\\u%04x", c);
                out += code;
            } else {
                out += static_cast<char>(c);
            }
        }
    }
    return out;
}

std::string failure(std::string_view message) { return "{\"ok\":false,\"error\":\"" + escape(message) + "\"}"; }

bool succeeded(std::string_view reply) { return reply.starts_with("{\"ok\":true"); }

bool validSession(const std::string &session) {
    if (session.empty() || session.size() > 40) return false;
    for (char c : session) {
        bool fine = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
        if (!fine) return false;
    }
    return session != "." && session != "..";
}

std::string socketFolder() {
    const char *temporary = std::getenv("TMPDIR");
    std::string folder = temporary && *temporary ? temporary : "/tmp";
    if (!folder.ends_with('/')) folder += '/';
    return folder + "open-numen-" + std::to_string(::getuid());
}

std::string socketPath(const std::string &session) { return socketFolder() + "/" + session + ".sock"; }

}
