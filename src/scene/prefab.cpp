#include "scene/prefab.hpp"

#include "scene/text.hpp"

namespace numen::scene {

std::size_t Prefab::rootCount() const {
    std::size_t n = 0;
    for (const PrefabNode &node : nodes)
        if (node.parent < 0) ++n;
    return n;
}

bool Prefab::valid() const {
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].parent >= static_cast<int>(i) || nodes[i].parent < -1) return false;
    return true;
}

std::string writePrefab(const Prefab &prefab) {
    TextWriter w;
    w.word("numen-scene").integer(1).newline();
    for (const PrefabNode &node : prefab.nodes) {
        w.word("node").quoted(node.name).integer(node.parent).newline();
        w.word("transform").transform(node.transform).newline();
        for (const PrefabComponent &c : node.components) {
            w.word("component").word(c.type);
            if (!c.data.empty()) w.word(c.data);
            w.newline();
        }
        w.word("end").newline();
    }
    return w.take();
}

namespace {

bool fail(std::string *error, std::size_t line, const std::string &message) {
    if (error) *error = "line " + std::to_string(line) + ": " + message;
    return false;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

}

std::optional<Prefab> readPrefab(std::string_view text, std::string *error) {
    Prefab prefab;
    std::size_t lineNumber = 0;
    bool header = false;
    bool inNode = false;
    while (!text.empty()) {
        std::size_t end = text.find('\n');
        std::string_view line = trim(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        ++lineNumber;
        if (line.empty() || line.front() == '#') continue;
        TextReader r(line);
        std::string keyword;
        r.word(keyword);
        if (!header) {
            std::int64_t version = 0;
            if (keyword != "numen-scene" || !r.integer(version) || !r.atEnd()) {
                fail(error, lineNumber, "expected numen-scene 1");
                return std::nullopt;
            }
            if (version != 1) {
                fail(error, lineNumber, "unknown version " + std::to_string(version));
                return std::nullopt;
            }
            header = true;
            continue;
        }
        if (keyword == "node") {
            if (inNode) {
                fail(error, lineNumber, "node before end");
                return std::nullopt;
            }
            PrefabNode node;
            std::int64_t parent = -1;
            if (!r.quoted(node.name) || !r.integer(parent) || !r.atEnd()) {
                fail(error, lineNumber, "expected node \"NAME\" PARENT");
                return std::nullopt;
            }
            if (parent < -1 || parent >= static_cast<std::int64_t>(prefab.nodes.size())) {
                fail(error, lineNumber, "parent " + std::to_string(parent) + " is not an earlier node");
                return std::nullopt;
            }
            node.parent = static_cast<int>(parent);
            prefab.nodes.push_back(std::move(node));
            inNode = true;
        } else if (!inNode) {
            fail(error, lineNumber, "expected node, found " + keyword);
            return std::nullopt;
        } else if (keyword == "transform") {
            if (!r.transform(prefab.nodes.back().transform) || !r.atEnd()) {
                fail(error, lineNumber, "expected transform with 10 numbers");
                return std::nullopt;
            }
        } else if (keyword == "component") {
            PrefabComponent c;
            if (!r.word(c.type)) {
                fail(error, lineNumber, "expected component TYPE");
                return std::nullopt;
            }
            c.data = std::string(trim(r.remaining()));
            prefab.nodes.back().components.push_back(std::move(c));
        } else if (keyword == "end") {
            inNode = false;
        } else {
            fail(error, lineNumber, "unknown keyword " + keyword);
            return std::nullopt;
        }
    }
    if (!header) {
        fail(error, lineNumber, "empty scene text");
        return std::nullopt;
    }
    if (inNode) {
        fail(error, lineNumber, "last node has no end");
        return std::nullopt;
    }
    return prefab;
}

}
