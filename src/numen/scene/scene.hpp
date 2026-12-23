#pragma once

#include "math.hpp"
#include "scene/camera.hpp"
#include "scene/light.hpp"
#include "scene/prefab.hpp"
#include "scene/registry.hpp"
#include "scene/text.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace numen::scene {

struct Name {
    std::string value;
};

struct Node {
    Entity parent;
    Entity firstChild;
    Entity lastChild;
    Entity previousSibling;
    Entity nextSibling;
    bool dirty = true;
};

struct WorldMatrix {
    Mat4 matrix;
};

class Scene {
public:
    Scene();

    Registry registry;

    Entity create(std::string_view name = {}, Entity parent = kNoEntity, const Transform &local = {});
    void destroy(Entity e);
    bool alive(Entity e) const { return registry.alive(e) && registry.has<Node>(e); }
    std::size_t size() const { return registry.count<Node>(); }
    void clear();

    void setParent(Entity child, Entity parent, bool keepWorld = false);
    Entity parent(Entity e) const;
    Entity firstChild(Entity e) const;
    Entity nextSibling(Entity e) const;
    std::vector<Entity> children(Entity e) const;
    std::vector<Entity> roots() const;
    bool isAncestor(Entity ancestor, Entity e) const;
    std::size_t depth(Entity e) const;

    const std::string &name(Entity e) const;
    void setName(Entity e, std::string_view name);
    Entity find(std::string_view name) const;
    Entity findPath(std::string_view path, Entity from = kNoEntity) const;
    std::string path(Entity e) const;

    const Transform &local(Entity e) const;
    void setLocal(Entity e, const Transform &t);
    void setPosition(Entity e, Vec3 position);
    void setRotation(Entity e, Quat rotation);
    void setScale(Entity e, Vec3 scale);
    void markDirty(Entity e);

    void updateTransforms();
    const Mat4 &world(Entity e) const;
    Mat4 computeWorld(Entity e) const;
    Vec3 worldPosition(Entity e) const;
    std::size_t lastUpdateCount() const { return updated; }
    std::size_t pendingDirty() const { return dirtyList.size(); }

    void visit(Entity root, const std::function<void(Entity)> &f) const;
    std::vector<Entity> subtree(Entity root) const;

    template <class T>
    void registerComponent(std::string type, std::function<void(const T &, TextWriter &)> save,
                           std::function<bool(T &, TextReader &)> load) {
        Codec codec;
        codec.type = std::move(type);
        codec.save = [save](const Registry &r, Entity e, std::string &out) {
            const T *c = r.get<T>(e);
            if (!c) return false;
            TextWriter w;
            save(*c, w);
            out = w.take();
            return true;
        };
        codec.load = [load](Registry &r, Entity e, std::string_view data) {
            T value{};
            TextReader reader(data);
            if (!load(value, reader) || !reader.atEnd()) return false;
            r.add<T>(e, std::move(value));
            return true;
        };
        for (Codec &existing : codecs) {
            if (existing.type == codec.type) {
                existing = std::move(codec);
                return;
            }
        }
        codecs.push_back(std::move(codec));
    }
    bool hasCodec(std::string_view type) const;

    Prefab capture(Entity root = kNoEntity) const;
    std::vector<Entity> instantiate(const Prefab &prefab, Entity parent = kNoEntity, std::string *error = nullptr);
    std::string save() const;
    bool load(std::string_view text, std::string *error = nullptr);

private:
    struct Codec {
        std::string type;
        std::function<bool(const Registry &, Entity, std::string &)> save;
        std::function<bool(Registry &, Entity, std::string_view)> load;
    };

    Node &node(Entity e);
    const Node &node(Entity e) const;
    void link(Entity child, Entity parent);
    void unlink(Entity child);
    void captureInto(Entity e, int parentIndex, Prefab &prefab) const;

    Node rootList;
    std::vector<Entity> dirtyList;
    std::vector<Entity> stack;
    std::vector<Codec> codecs;
    std::size_t updated = 0;
};

void saveCamera(const Camera &c, TextWriter &w);
bool loadCamera(Camera &c, TextReader &r);
void saveLight(const Light &l, TextWriter &w);
bool loadLight(Light &l, TextReader &r);

}
