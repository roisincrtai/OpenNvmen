#pragma once

#include "math.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace numen::scene {

struct PrefabComponent {
    std::string type;
    std::string data;
    bool operator==(const PrefabComponent &) const = default;
};

struct PrefabNode {
    std::string name;
    int parent = -1;
    Transform transform;
    std::vector<PrefabComponent> components;
};

struct Prefab {
    std::vector<PrefabNode> nodes;

    std::size_t rootCount() const;
    bool valid() const;
};

std::string writePrefab(const Prefab &prefab);
std::optional<Prefab> readPrefab(std::string_view text, std::string *error = nullptr);

}
