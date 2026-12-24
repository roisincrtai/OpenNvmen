#pragma once

#include "math.hpp"
#include "scene/prefab.hpp"
#include "scene/scene.hpp"

#include <functional>
#include <string>
#include <vector>

namespace numen::scene {

enum class LevelState { Unloaded, Queued, Loaded, Failed };

struct Level {
    std::string name;
    Bounds3 bounds;
    float loadDistance = 100;
    float unloadDistance = 120;
    int priority = 0;
    std::function<Prefab()> source;
};

struct LevelEvent {
    enum class Kind { Loaded, Unloaded, Failed };

    Kind kind = Kind::Loaded;
    std::size_t level = 0;
    std::string name;
    Entity root;
    std::size_t entities = 0;
    std::string error;
};

class LevelStreamer {
public:
    explicit LevelStreamer(Scene &scene) : scene(scene) {}

    std::size_t add(Level level);
    void update(Vec3 viewer);
    void unloadAll();

    void setLoadsPerUpdate(std::size_t n) { loadsPerUpdate = n; }
    void onEvent(std::function<void(const LevelEvent &)> listener) { listeners.push_back(std::move(listener)); }
    std::vector<LevelEvent> takeEvents();

    std::size_t count() const { return levels.size(); }
    LevelState state(std::size_t level) const { return levels[level].state; }
    Entity root(std::size_t level) const { return levels[level].root; }
    const Level &level(std::size_t level) const { return levels[level].desc; }
    std::size_t loadedCount() const;
    std::size_t loadsTotal() const { return loads; }
    std::size_t unloadsTotal() const { return unloads; }

private:
    struct Entry {
        Level desc;
        LevelState state = LevelState::Unloaded;
        Entity root;
        std::size_t entities = 0;
    };

    void emit(LevelEvent event);
    void unload(std::size_t index);

    Scene &scene;
    std::vector<Entry> levels;
    std::vector<LevelEvent> events;
    std::vector<std::function<void(const LevelEvent &)>> listeners;
    std::size_t loadsPerUpdate = 0;
    std::size_t loads = 0;
    std::size_t unloads = 0;
};

}
