#include "scene/streaming.hpp"

#include "scene/spatial.hpp"

#include <algorithm>

namespace numen::scene {

std::size_t LevelStreamer::add(Level level) {
    level.loadDistance = std::max(level.loadDistance, 0.0f);
    level.unloadDistance = std::max(level.unloadDistance, level.loadDistance);
    Entry entry;
    entry.desc = std::move(level);
    levels.push_back(std::move(entry));
    return levels.size() - 1;
}

void LevelStreamer::emit(LevelEvent event) {
    for (auto &listener : listeners) listener(event);
    events.push_back(std::move(event));
}

std::vector<LevelEvent> LevelStreamer::takeEvents() {
    std::vector<LevelEvent> taken;
    taken.swap(events);
    return taken;
}

std::size_t LevelStreamer::loadedCount() const {
    std::size_t n = 0;
    for (const Entry &e : levels)
        if (e.state == LevelState::Loaded) ++n;
    return n;
}

void LevelStreamer::unload(std::size_t index) {
    Entry &entry = levels[index];
    if (entry.state == LevelState::Queued || entry.state == LevelState::Failed) {
        entry.state = LevelState::Unloaded;
        return;
    }
    if (entry.state != LevelState::Loaded) return;
    Entity root = entry.root;
    std::size_t entities = entry.entities;
    scene.destroy(root);
    entry.state = LevelState::Unloaded;
    entry.root = kNoEntity;
    entry.entities = 0;
    ++unloads;
    emit({LevelEvent::Kind::Unloaded, index, entry.desc.name, root, entities, {}});
}

void LevelStreamer::update(Vec3 viewer) {
    std::vector<std::pair<float, std::size_t>> wanted;
    for (std::size_t i = 0; i < levels.size(); ++i) {
        Entry &entry = levels[i];
        float d = distance(entry.desc.bounds, viewer);
        if (entry.state != LevelState::Unloaded && d > entry.desc.unloadDistance) {
            unload(i);
        } else if (entry.state == LevelState::Unloaded && d <= entry.desc.loadDistance) {
            entry.state = LevelState::Queued;
            wanted.push_back({d, i});
        } else if (entry.state == LevelState::Queued) {
            wanted.push_back({d, i});
        }
    }
    std::sort(wanted.begin(), wanted.end(), [&](const auto &a, const auto &b) {
        int pa = levels[a.second].desc.priority, pb = levels[b.second].desc.priority;
        if (pa != pb) return pa > pb;
        if (a.first != b.first) return a.first < b.first;
        return a.second < b.second;
    });
    std::size_t done = 0;
    for (const auto &[d, i] : wanted) {
        if (loadsPerUpdate != 0 && done >= loadsPerUpdate) break;
        Entry &entry = levels[i];
        ++done;
        Prefab prefab = entry.desc.source ? entry.desc.source() : Prefab{};
        Entity root = scene.create(entry.desc.name);
        std::string error;
        std::vector<Entity> created = scene.instantiate(prefab, root, &error);
        if (created.size() != prefab.nodes.size()) {
            scene.destroy(root);
            entry.state = LevelState::Failed;
            emit({LevelEvent::Kind::Failed, i, entry.desc.name, kNoEntity, 0, error});
            continue;
        }
        entry.state = LevelState::Loaded;
        entry.root = root;
        entry.entities = created.size() + 1;
        ++loads;
        emit({LevelEvent::Kind::Loaded, i, entry.desc.name, root, entry.entities, {}});
    }
}

void LevelStreamer::unloadAll() {
    for (std::size_t i = 0; i < levels.size(); ++i) unload(i);
}

}
