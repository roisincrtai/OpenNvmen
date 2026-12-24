#include "scene/scene.hpp"

#include "scene/spatial.hpp"

namespace numen::scene {

namespace {

const std::string kEmptyName;
const Transform kIdentityTransform;
const Mat4 kIdentityMatrix;

const char *projectionWord(Projection p) { return p == Projection::Perspective ? "perspective" : "orthographic"; }

const char *lightWord(LightKind k) {
    switch (k) {
    case LightKind::Directional: return "directional";
    case LightKind::Point: return "point";
    case LightKind::Spot: return "spot";
    case LightKind::Area: return "area";
    }
    return "point";
}

}

void saveCamera(const Camera &c, TextWriter &w) {
    w.word(projectionWord(c.projection))
        .number(c.verticalFov)
        .number(c.orthographicHeight)
        .number(c.nearPlane)
        .number(c.farPlane)
        .number(c.aspect);
}

bool loadCamera(Camera &c, TextReader &r) {
    std::string kind;
    if (!r.word(kind)) return false;
    if (kind == "perspective") c.projection = Projection::Perspective;
    else if (kind == "orthographic") c.projection = Projection::Orthographic;
    else return false;
    return r.number(c.verticalFov) && r.number(c.orthographicHeight) && r.number(c.nearPlane) && r.number(c.farPlane) &&
           r.number(c.aspect);
}

void saveLight(const Light &l, TextWriter &w) {
    w.word(lightWord(l.kind))
        .vec3(l.colour)
        .number(l.intensity)
        .number(l.range)
        .number(l.innerConeAngle)
        .number(l.outerConeAngle)
        .word(l.shape == AreaShape::Disc ? "disc" : "rectangle")
        .vec2(l.size)
        .boolean(l.twoSided)
        .boolean(l.castsShadows);
}

bool loadLight(Light &l, TextReader &r) {
    std::string kind, shape;
    if (!r.word(kind)) return false;
    if (kind == "directional") l.kind = LightKind::Directional;
    else if (kind == "point") l.kind = LightKind::Point;
    else if (kind == "spot") l.kind = LightKind::Spot;
    else if (kind == "area") l.kind = LightKind::Area;
    else return false;
    if (!r.vec3(l.colour) || !r.number(l.intensity) || !r.number(l.range) || !r.number(l.innerConeAngle) ||
        !r.number(l.outerConeAngle) || !r.word(shape))
        return false;
    if (shape == "disc") l.shape = AreaShape::Disc;
    else if (shape == "rectangle") l.shape = AreaShape::Rectangle;
    else return false;
    return r.vec2(l.size) && r.boolean(l.twoSided) && r.boolean(l.castsShadows);
}

Scene::Scene() {
    registerComponent<Camera>("camera", saveCamera, loadCamera);
    registerComponent<Light>("light", saveLight, loadLight);
}

Node &Scene::node(Entity e) { return e.valid() ? *registry.get<Node>(e) : rootList; }
const Node &Scene::node(Entity e) const { return e.valid() ? *registry.get<Node>(e) : rootList; }

Entity Scene::create(std::string_view name, Entity parentEntity, const Transform &local) {
    Entity e = registry.create();
    registry.add<Name>(e, std::string(name));
    registry.add<Transform>(e, local);
    registry.add<WorldMatrix>(e);
    registry.add<Node>(e);
    link(e, alive(parentEntity) ? parentEntity : kNoEntity);
    dirtyList.push_back(e);
    return e;
}

void Scene::link(Entity child, Entity parentEntity) {
    Node &p = node(parentEntity);
    Entity last = p.lastChild;
    Node &c = node(child);
    c.parent = parentEntity;
    c.previousSibling = last;
    c.nextSibling = kNoEntity;
    if (last.valid()) node(last).nextSibling = child;
    else p.firstChild = child;
    p.lastChild = child;
}

void Scene::unlink(Entity child) {
    Node &c = node(child);
    Node &p = node(c.parent);
    if (c.previousSibling.valid()) node(c.previousSibling).nextSibling = c.nextSibling;
    else p.firstChild = c.nextSibling;
    if (c.nextSibling.valid()) node(c.nextSibling).previousSibling = c.previousSibling;
    else p.lastChild = c.previousSibling;
    c.parent = c.previousSibling = c.nextSibling = kNoEntity;
}

void Scene::destroy(Entity e) {
    if (!alive(e)) return;
    std::vector<Entity> doomed = subtree(e);
    unlink(e);
    for (Entity d : doomed) registry.destroy(d);
}

void Scene::clear() {
    registry.clear();
    rootList = {};
    dirtyList.clear();
}

void Scene::setParent(Entity child, Entity parentEntity, bool keepWorld) {
    if (!alive(child)) return;
    if (parentEntity.valid() && (!alive(parentEntity) || parentEntity == child || isAncestor(child, parentEntity))) return;
    if (keepWorld) {
        Mat4 childWorld = computeWorld(child);
        Mat4 parentWorld = parentEntity.valid() ? computeWorld(parentEntity) : Mat4::identity();
        *registry.get<Transform>(child) = decompose(inverseOrIdentity(parentWorld) * childWorld);
    }
    unlink(child);
    link(child, parentEntity);
    markDirty(child);
}

Entity Scene::parent(Entity e) const { return alive(e) ? node(e).parent : kNoEntity; }
Entity Scene::firstChild(Entity e) const { return alive(e) ? node(e).firstChild : kNoEntity; }
Entity Scene::nextSibling(Entity e) const { return alive(e) ? node(e).nextSibling : kNoEntity; }

std::vector<Entity> Scene::children(Entity e) const {
    std::vector<Entity> result;
    if (e.valid() && !alive(e)) return result;
    for (Entity c = node(e).firstChild; c.valid(); c = node(c).nextSibling) result.push_back(c);
    return result;
}

std::vector<Entity> Scene::roots() const { return children(kNoEntity); }

bool Scene::isAncestor(Entity ancestor, Entity e) const {
    if (!alive(ancestor) || !alive(e)) return false;
    for (Entity p = node(e).parent; p.valid(); p = node(p).parent)
        if (p == ancestor) return true;
    return false;
}

std::size_t Scene::depth(Entity e) const {
    std::size_t d = 0;
    if (!alive(e)) return d;
    for (Entity p = node(e).parent; p.valid(); p = node(p).parent) ++d;
    return d;
}

const std::string &Scene::name(Entity e) const {
    const Name *n = registry.get<Name>(e);
    return n ? n->value : kEmptyName;
}

void Scene::setName(Entity e, std::string_view n) {
    if (Name *c = registry.get<Name>(e)) c->value = std::string(n);
}

Entity Scene::find(std::string_view n) const {
    const Pool<Name> *names = registry.findPool<Name>();
    if (!names) return kNoEntity;
    Entity best = kNoEntity;
    const auto &entities = names->entities();
    for (std::size_t i = 0; i < entities.size(); ++i) {
        if (names->values()[i].value == n && (!best.valid() || entities[i].index < best.index)) best = entities[i];
    }
    return best;
}

Entity Scene::findPath(std::string_view p, Entity from) const {
    Entity current = from;
    if (current.valid() && !alive(current)) return kNoEntity;
    while (!p.empty()) {
        std::size_t slash = p.find('/');
        std::string_view part = p.substr(0, slash);
        p.remove_prefix(slash == std::string_view::npos ? p.size() : slash + 1);
        if (part.empty()) continue;
        Entity match = kNoEntity;
        for (Entity c = node(current).firstChild; c.valid(); c = node(c).nextSibling) {
            if (name(c) == part) {
                match = c;
                break;
            }
        }
        if (!match.valid()) return kNoEntity;
        current = match;
    }
    return current;
}

std::string Scene::path(Entity e) const {
    if (!alive(e)) return {};
    std::string result = name(e);
    for (Entity p = node(e).parent; p.valid(); p = node(p).parent) result = name(p) + "/" + result;
    return result;
}

const Transform &Scene::local(Entity e) const {
    const Transform *t = alive(e) ? registry.get<Transform>(e) : nullptr;
    return t ? *t : kIdentityTransform;
}

void Scene::setLocal(Entity e, const Transform &t) {
    if (!alive(e)) return;
    *registry.get<Transform>(e) = t;
    markDirty(e);
}

void Scene::setPosition(Entity e, Vec3 position) {
    if (!alive(e)) return;
    registry.get<Transform>(e)->position = position;
    markDirty(e);
}

void Scene::setRotation(Entity e, Quat rotation) {
    if (!alive(e)) return;
    registry.get<Transform>(e)->rotation = rotation;
    markDirty(e);
}

void Scene::setScale(Entity e, Vec3 scale) {
    if (!alive(e)) return;
    registry.get<Transform>(e)->scale = scale;
    markDirty(e);
}

void Scene::markDirty(Entity e) {
    if (!alive(e)) return;
    Node &n = node(e);
    if (n.dirty) return;
    n.dirty = true;
    dirtyList.push_back(e);
}

void Scene::updateTransforms() {
    updated = 0;
    Pool<Node> &nodes = registry.pool<Node>();
    Pool<Transform> &locals = registry.pool<Transform>();
    Pool<WorldMatrix> &worlds = registry.pool<WorldMatrix>();
    for (Entity e : dirtyList) {
        if (!alive(e)) continue;
        Node *n = nodes.find(e.index);
        if (!n->dirty) continue;
        bool blocked = false;
        for (Entity p = n->parent; p.valid(); p = nodes.find(p.index)->parent) {
            if (nodes.find(p.index)->dirty) {
                blocked = true;
                break;
            }
        }
        if (blocked) continue;
        stack.clear();
        stack.push_back(e);
        while (!stack.empty()) {
            Entity x = stack.back();
            stack.pop_back();
            Node *nx = nodes.find(x.index);
            Mat4 localMatrix = composeMatrix(*locals.find(x.index));
            Mat4 &target = worlds.find(x.index)->matrix;
            target = nx->parent.valid() ? multiplyAffine(worlds.find(nx->parent.index)->matrix, localMatrix) : localMatrix;
            nx->dirty = false;
            ++updated;
            for (Entity c = nx->firstChild; c.valid(); c = nodes.find(c.index)->nextSibling) stack.push_back(c);
        }
    }
    dirtyList.clear();
}

const Mat4 &Scene::world(Entity e) const {
    const WorldMatrix *w = alive(e) ? registry.get<WorldMatrix>(e) : nullptr;
    return w ? w->matrix : kIdentityMatrix;
}

Mat4 Scene::computeWorld(Entity e) const {
    if (!alive(e)) return Mat4::identity();
    Mat4 m = composeMatrix(local(e));
    for (Entity p = node(e).parent; p.valid(); p = node(p).parent) m = multiplyAffine(composeMatrix(local(p)), m);
    return m;
}

Vec3 Scene::worldPosition(Entity e) const { return translationOf(world(e)); }

void Scene::visit(Entity root, const std::function<void(Entity)> &f) const {
    for (Entity e : subtree(root)) f(e);
}

std::vector<Entity> Scene::subtree(Entity root) const {
    std::vector<Entity> result;
    std::vector<Entity> pending;
    if (root.valid()) {
        if (!alive(root)) return result;
        pending.push_back(root);
    } else {
        std::vector<Entity> top = roots();
        pending.assign(top.rbegin(), top.rend());
    }
    while (!pending.empty()) {
        Entity e = pending.back();
        pending.pop_back();
        result.push_back(e);
        std::vector<Entity> kids = children(e);
        for (auto it = kids.rbegin(); it != kids.rend(); ++it) pending.push_back(*it);
    }
    return result;
}

bool Scene::hasCodec(std::string_view type) const {
    for (const Codec &c : codecs)
        if (c.type == type) return true;
    return false;
}

void Scene::captureInto(Entity e, int parentIndex, Prefab &prefab) const {
    PrefabNode n;
    n.name = name(e);
    n.parent = parentIndex;
    n.transform = local(e);
    for (const Codec &codec : codecs) {
        PrefabComponent c;
        if (codec.save(registry, e, c.data)) {
            c.type = codec.type;
            n.components.push_back(std::move(c));
        }
    }
    prefab.nodes.push_back(std::move(n));
    int index = static_cast<int>(prefab.nodes.size() - 1);
    for (Entity c = node(e).firstChild; c.valid(); c = node(c).nextSibling) captureInto(c, index, prefab);
}

Prefab Scene::capture(Entity root) const {
    Prefab prefab;
    if (root.valid()) {
        if (alive(root)) captureInto(root, -1, prefab);
    } else {
        for (Entity r : roots()) captureInto(r, -1, prefab);
    }
    return prefab;
}

std::vector<Entity> Scene::instantiate(const Prefab &prefab, Entity parentEntity, std::string *error) {
    std::vector<Entity> created;
    if (!prefab.valid()) {
        if (error) *error = "a node's parent is not an earlier node";
        return created;
    }
    if (parentEntity.valid() && !alive(parentEntity)) {
        if (error) *error = "the parent entity is not alive";
        return created;
    }
    created.reserve(prefab.nodes.size());
    for (std::size_t i = 0; i < prefab.nodes.size(); ++i) {
        const PrefabNode &n = prefab.nodes[i];
        Entity p = n.parent < 0 ? parentEntity : created[static_cast<std::size_t>(n.parent)];
        Entity e = create(n.name, p, n.transform);
        created.push_back(e);
        for (const PrefabComponent &c : n.components) {
            const Codec *codec = nullptr;
            for (const Codec &candidate : codecs)
                if (candidate.type == c.type) codec = &candidate;
            std::string problem;
            if (!codec) problem = "unknown component " + c.type;
            else if (!codec->load(registry, e, c.data)) problem = "component " + c.type + " cannot read: " + c.data;
            if (!problem.empty()) {
                if (error) *error = "node " + std::to_string(i) + " (" + n.name + "): " + problem;
                for (std::size_t k = 0; k < created.size(); ++k)
                    if (prefab.nodes[k].parent < 0) destroy(created[k]);
                return {};
            }
        }
    }
    return created;
}

std::string Scene::save() const { return writePrefab(capture()); }

bool Scene::load(std::string_view text, std::string *error) {
    std::optional<Prefab> prefab = readPrefab(text, error);
    if (!prefab) return false;
    clear();
    std::vector<Entity> created = instantiate(*prefab, kNoEntity, error);
    return created.size() == prefab->nodes.size();
}

}
