#include "../check.hpp"
#include "scene/scene.hpp"
#include "scene/spatial.hpp"
#include "scene/streaming.hpp"

#include <cstring>
#include <string>

using namespace numen;
using namespace numen::scene;
using numen::testing::check;

namespace {

struct Health {
    int points = 0;
};

struct Velocity {
    Vec3 value;
};

struct Tag {};

bool nearMatrix(const Mat4 &a, const Mat4 &b, float tolerance = 1e-4f) {
    for (int i = 0; i < 16; ++i)
        if (!near(a.m[static_cast<std::size_t>(i)], b.m[static_cast<std::size_t>(i)], tolerance)) return false;
    return true;
}

bool nearQuat(Quat a, Quat b, float tolerance = 1e-5f) {
    float d = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return std::fabs(d - 1) <= tolerance;
}

bool sameBits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }

bool sameTransform(const Transform &a, const Transform &b) {
    return sameBits(a.position.x, b.position.x) && sameBits(a.position.y, b.position.y) &&
           sameBits(a.position.z, b.position.z) && sameBits(a.rotation.x, b.rotation.x) &&
           sameBits(a.rotation.y, b.rotation.y) && sameBits(a.rotation.z, b.rotation.z) &&
           sameBits(a.rotation.w, b.rotation.w) && sameBits(a.scale.x, b.scale.x) && sameBits(a.scale.y, b.scale.y) &&
           sameBits(a.scale.z, b.scale.z);
}

void entities() {
    Registry r;
    Entity a = r.create(), b = r.create(), c = r.create();
    check(a.index == 0 && b.index == 1 && c.index == 2, "entities take indices in order");
    check(r.size() == 3 && r.alive(b), "three entities live");
    r.destroy(b);
    check(!r.alive(b) && r.size() == 2, "a destroyed entity is no longer alive");
    Entity d = r.create();
    check(d.index == b.index && d.generation == b.generation + 1, "a reused index carries the next generation");
    check(!r.alive(b) && r.alive(d), "the old handle stays dead after its index is reused");
    r.destroy(b);
    check(r.alive(d), "destroying a stale handle leaves the new entity alone");
    check(!r.alive(kNoEntity), "the empty handle is never alive");
    check(r.entities().size() == 3, "entities lists the living");
    r.clear();
    check(r.size() == 0 && !r.alive(a) && !r.alive(d), "clear ends every entity");
}

void components() {
    Registry r;
    Entity a = r.create(), b = r.create(), c = r.create();
    r.add<Health>(a, 10);
    r.add<Health>(b, 20);
    r.add<Velocity>(b, Vec3{1, 0, 0});
    r.add<Velocity>(c, Vec3{0, 2, 0});
    r.add<Tag>(c);
    check(r.get<Health>(a)->points == 10 && r.get<Health>(b)->points == 20, "components hold their values");
    check(r.get<Health>(c) == nullptr, "a missing component reads as null");
    check(r.has<Tag>(c) && !r.has<Tag>(a), "an empty tag component is present only where added");
    check(r.count<Health>() == 2 && r.count<Velocity>() == 2, "component counts");
    r.add<Health>(a, 15);
    check(r.get<Health>(a)->points == 15 && r.count<Health>() == 2, "adding again replaces the value");
    r.remove<Health>(a);
    check(!r.has<Health>(a) && r.get<Health>(b)->points == 20, "removing keeps the others intact");
    r.destroy(b);
    check(r.count<Health>() == 0 && r.count<Velocity>() == 1, "destroying an entity removes its components");
    Entity reused = r.create();
    check(!r.has<Velocity>(reused) && r.get<Velocity>(b) == nullptr, "a reused index starts without components");
    check(r.get<Velocity>(c)->value == Vec3{0, 2, 0}, "the moved component keeps its value");
}

void queries() {
    Registry r;
    std::vector<Entity> all;
    for (int i = 0; i < 100; ++i) {
        Entity e = r.create();
        all.push_back(e);
        if (i % 2 == 0) r.add<Health>(e, i);
        if (i % 3 == 0) r.add<Velocity>(e, Vec3{static_cast<float>(i), 0, 0});
        if (i % 5 == 0) r.add<Tag>(e);
    }
    int both = 0, sum = 0;
    r.each<Health, Velocity>([&](Entity e, Health &h, Velocity &v) {
        ++both;
        sum += h.points;
        check(static_cast<int>(v.value.x) == h.points, "the query pairs components of one entity");
        check(e.index % 6 == 0, "only entities with both components are visited");
    });
    check(both == 17, "17 entities in 0..99 are multiples of 6");
    check(sum == 6 * (16 * 17 / 2), "the visited health values sum to 6 * (0 + ... + 16)");
    int excluded = 0;
    r.each<Health, Velocity>(Without<Tag>{}, [&](Entity e, Health &, Velocity &) {
        ++excluded;
        check(e.index % 5 != 0, "an excluded component skips the entity");
    });
    check(excluded == 17 - 4, "multiples of 6 without multiples of 30");
    std::vector<Entity> tagged = r.select<Tag>();
    check(tagged.size() == 20 && tagged.front() == all[0] && tagged.back() == all[95], "select lists in storage order");
    int removed = 0;
    r.each<Health>([&](Entity e, Health &) {
        if (e.index % 4 == 0) {
            r.remove<Health>(e);
            ++removed;
        }
    });
    check(removed == 25 && r.count<Health>() == 25, "removing the visited component during a query is safe");
    r.each<Health>([&](Entity, Health &h) { h.points = -1; });
    bool allChanged = true;
    r.each<Health>([&](Entity, Health &h) { allChanged = allChanged && h.points == -1; });
    check(allChanged, "a query writes components in place");
    int none = 0;
    Registry empty;
    empty.each<Health, Velocity>([&](Entity, Health &, Velocity &) { ++none; });
    check(none == 0, "a query over a never-used component visits nothing");
}

void hierarchy() {
    Scene s;
    Entity root = s.create("root");
    Entity a = s.create("a", root);
    Entity b = s.create("b", root);
    Entity c = s.create("c", root);
    Entity a1 = s.create("a1", a);
    check(s.children(root) == std::vector<Entity>{a, b, c}, "children keep the order of creation");
    check(s.parent(a1) == a && s.parent(root) == kNoEntity, "parents");
    check(s.depth(a1) == 2 && s.depth(root) == 0, "depths");
    check(s.isAncestor(root, a1) && !s.isAncestor(a1, root), "ancestors");
    check(s.roots() == std::vector<Entity>{root}, "one root");
    check(s.findPath("root/a/a1") == a1 && s.findPath("root/x") == kNoEntity, "paths find entities");
    check(s.path(a1) == "root/a/a1", "an entity's path");
    check(s.find("b") == b, "find by name");
    s.setParent(b, a1);
    check(s.children(root) == std::vector<Entity>{a, c}, "a moved child leaves its old parent");
    check(s.children(a1) == std::vector<Entity>{b}, "and joins the new one");
    s.setParent(root, b);
    check(s.parent(root) == kNoEntity, "a node cannot move under its own descendant");
    s.setParent(a, a);
    check(s.parent(a) == root, "a node cannot be its own parent");
    s.setParent(c, kNoEntity);
    check(s.roots() == std::vector<Entity>{root, c}, "a node moved to the top becomes a root");
    std::vector<Entity> order = s.subtree(root);
    check(order == std::vector<Entity>{root, a, a1, b}, "subtree is depth first in child order");
    s.destroy(a);
    check(!s.alive(a) && !s.alive(a1) && !s.alive(b) && s.alive(root), "destroying a node destroys its subtree");
    check(s.children(root).empty() && s.size() == 2, "the parent forgets the destroyed child");
}

void transforms() {
    Scene s;
    Transform rootLocal{{10, 0, 0}, Quat::axisAngle({0, 1, 0}, kPi / 2), {2, 2, 2}};
    Entity root = s.create("root", kNoEntity, rootLocal);
    Entity arm = s.create("arm", root, {{1, 0, 0}, {}, {1, 1, 1}});
    Entity hand = s.create("hand", arm, {{0, 1, 0}, {}, {1, 1, 1}});
    Entity other = s.create("other");
    s.updateTransforms();
    check(s.lastUpdateCount() == 4, "the first update computes every node");
    check(near(s.worldPosition(arm), Vec3{10, 0, -2}), "a child is rotated, scaled and moved by its parent");
    check(near(s.worldPosition(hand), Vec3{10, 2, -2}), "a grandchild follows both");
    check(nearMatrix(s.world(hand), s.computeWorld(hand)), "the cached world matrix equals the walked one");
    s.updateTransforms();
    check(s.lastUpdateCount() == 0, "nothing changes, nothing is computed");
    s.setPosition(arm, {0, 0, 3});
    s.updateTransforms();
    check(s.lastUpdateCount() == 2, "moving a node recomputes it and its descendants only");
    check(near(s.worldPosition(hand), Vec3{16, 2, 0}), "the descendants move with it");
    s.setPosition(hand, {0, 2, 0});
    s.setRotation(root, {});
    s.setScale(arm, {1, 1, 1});
    s.updateTransforms();
    check(s.lastUpdateCount() == 3, "nested dirty nodes are computed once each");
    check(near(s.worldPosition(hand), Vec3{10, 4, 6}), "the update uses every new local transform");
    Mat4 before = s.world(hand);
    s.setParent(hand, other, true);
    s.updateTransforms();
    check(nearMatrix(s.world(hand), before), "moving with keepWorld keeps the world matrix");
    s.setLocal(other, {{0, -5, 0}, {}, {1, 1, 1}});
    s.updateTransforms();
    check(near(s.worldPosition(hand), Vec3{10, -1, 6}), "the moved node now follows its new parent");
    s.setParent(hand, kNoEntity, false);
    s.updateTransforms();
    check(near(s.worldPosition(hand), Vec3{10, 4, 6}), "without keepWorld the local transform stays as it was");
    check(s.pendingDirty() == 0, "an update leaves nothing dirty");
}

void decomposition() {
    Transform t{{1, -2, 3}, Quat::axisAngle(normalize(Vec3{1, 2, 3}), 1.1f), {2, 3, 4}};
    Transform d = decompose(t.matrix());
    check(near(d.position, t.position) && near(d.scale, t.scale, 1e-4f) && nearQuat(d.rotation, t.rotation),
          "decomposing a matrix gives back its translation, rotation and scale");
    Transform mirrored{{0, 0, 0}, Quat::axisAngle({0, 0, 1}, 0.4f), {-1, 2, 2}};
    check(nearMatrix(decompose(mirrored.matrix()).matrix(), mirrored.matrix()), "a mirrored matrix decomposes to itself");
    for (int i = 0; i < 4; ++i) {
        Vec3 axis = i == 0 ? Vec3{1, 0, 0} : i == 1 ? Vec3{0, 1, 0} : i == 2 ? Vec3{0, 0, 1} : Vec3{1, 1, 0};
        Quat q = Quat::axisAngle(axis, kPi * 0.999f);
        check(nearQuat(quatFromRotationMatrix(Mat4::rotation(q)), q, 1e-4f), "half-turn rotations survive the trip");
    }
    check(distance(Bounds3{{0, 0, 0}, {1, 1, 1}}, {0.5f, 0.5f, 0.5f}) == 0, "a point inside bounds is at distance 0");
    check(near(distance(Bounds3{{0, 0, 0}, {1, 1, 1}}, {4, 5, 0.5f}), 5), "distance to the nearest corner region");
}

void cameras() {
    Camera c;
    c.verticalFov = kPi / 2;
    c.aspect = 2;
    c.nearPlane = 1;
    c.farPlane = 100;
    Mat4 p = c.projectionMatrix(ClipDepth::ZeroToOne);
    Vec3 atNear = p.transformPoint({0, 0, -1});
    Vec3 atFar = p.transformPoint({0, 0, -100});
    check(near(atNear.z, 0) && near(atFar.z, 1, 1e-4f), "zero-to-one depth maps near to 0 and far to 1");
    Mat4 g = c.projectionMatrix(ClipDepth::MinusOneToOne);
    check(near(g.transformPoint({0, 0, -1}).z, -1) && near(g.transformPoint({0, 0, -100}).z, 1, 1e-4f),
          "minus-one-to-one depth maps near to -1 and far to 1");
    check(near(p.transformPoint({2, 1, -1}).x, 1) && near(p.transformPoint({2, 1, -1}).y, 1),
          "a 90 degree view at aspect 2 reaches x = 2z and y = z at the corner");
    Camera infinite = c;
    infinite.farPlane = INFINITY;
    Mat4 ip = infinite.projectionMatrix(ClipDepth::ZeroToOne);
    check(near(ip.transformPoint({0, 0, -1}).z, 0) && ip.transformPoint({0, 0, -1e6f}).z < 1.0f &&
              ip.transformPoint({0, 0, -1e6f}).z > 0.999f,
          "an infinite far plane keeps distant points inside depth 1");
    Camera o;
    o.projection = Projection::Orthographic;
    o.orthographicHeight = 4;
    o.aspect = 1.5f;
    o.nearPlane = 0;
    o.farPlane = 10;
    Mat4 op = o.projectionMatrix(ClipDepth::ZeroToOne);
    Vec3 corner = op.transformPoint({3, 2, -10});
    check(near(corner.x, 1) && near(corner.y, 1) && near(corner.z, 1), "orthographic corners map to the clip box");
    Mat4 cameraWorld = Transform{{0, 0, 10}, {}, {1, 1, 1}}.matrix();
    Frustum f = c.frustum(cameraWorld, ClipDepth::ZeroToOne);
    check(f.contains({0, 0, 0}) && !f.contains({0, 0, 20}) && !f.contains({0, 0, -95}), "frustum near and far");
    check(f.contains({17, 0, 0}) && !f.contains({0, 12, 0}), "frustum sides follow the field of view and aspect");
    check(f.intersects(Bounds3{{0, 10.5f, -1}, {1, 13, 1}}) && !f.intersects(Bounds3{{0, 12, 5}, {1, 13, 6}}),
          "boxes that touch the view intersect, boxes beside it do not");
    check(f.intersects(Sphere{{0, 11, 0}, 1.5f}) && !f.intersects(Sphere{{0, 30, 0}, 1}), "spheres against a frustum");
    Ray centre = viewRay(c, cameraWorld, 0, 0);
    Ray corner2 = viewRay(c, cameraWorld, 1, 1);
    check(near(centre.origin, Vec3{0, 0, 10}) && near(centre.direction, Vec3{0, 0, -1}), "the centre ray looks down -z");
    check(near(corner2.direction, normalize(Vec3{2, 1, -1})), "a corner ray goes through the corner of the view");
    check(nearMatrix(viewMatrix(cameraWorld) * cameraWorld, Mat4::identity()), "the view matrix undoes the camera");
}

void lights() {
    Light point;
    point.intensity = 100;
    point.range = 10;
    check(near(point.distanceAttenuation(5), (1 - 0.0625f) * (1 - 0.0625f) / 25), "range window times inverse square");
    check(point.distanceAttenuation(10) == 0 && point.distanceAttenuation(12) == 0, "nothing at or beyond the range");
    Light unbounded;
    check(near(unbounded.distanceAttenuation(2), 0.25f), "no range is plain inverse square");
    Light spot;
    spot.kind = LightKind::Spot;
    spot.innerConeAngle = 0.2f;
    spot.outerConeAngle = 0.4f;
    check(spot.coneAttenuation(1) == 1 && spot.coneAttenuation(std::cos(0.5f)) == 0, "inside and outside the cone");
    float middle = (std::cos(0.2f) + std::cos(0.4f)) / 2;
    check(near(spot.coneAttenuation(middle), 0.25f), "half way across the edge is a quarter, as in KHR_lights_punctual");
    Light area;
    area.kind = LightKind::Area;
    area.size = {2, 3};
    check(near(area.area(), 6), "a rectangle's area");
    area.shape = AreaShape::Disc;
    area.size = {2, 2};
    check(near(area.area(), kPi), "a disc's area");
    Mat4 down = Transform{{0, 10, 0}, Quat::axisAngle({1, 0, 0}, -kPi / 2), {1, 1, 1}}.matrix();
    check(near(lightDirection(down), Vec3{0, -1, 0}), "a light points down its -z axis");
    Light sun;
    sun.kind = LightKind::Directional;
    sun.colour = {1, 0.5f, 0.25f};
    sun.intensity = 4;
    check(near(lightAt(sun, down, {100, -50, 3}), Vec3{4, 2, 1}), "sunlight is the same everywhere");
    Vec3 under = lightAt(point, down, {0, 5, 0});
    check(near(under.x, 100 * point.distanceAttenuation(5)), "a point light at a point");
    area.intensity = 1;
    check(near(lightAt(area, down, {0, 8, 0}).x, kPi / 4) && lightAt(area, down, {0, 12, 0}).x == 0,
          "a one-sided area light lights only in front");
}

void text() {
    TextWriter w;
    w.word("hello").quoted("a \"quoted\"\\ line\nnext\ttab").number(0.1f).number(-3.4028235e38f).number(INFINITY);
    w.integer(-42).boolean(true).vec3({1.5f, 2.25f, -0.125f});
    TextReader r(w.text());
    std::string word, quoted;
    float a = 0, b = 0, c = 0;
    std::int64_t i = 0;
    bool flag = false;
    Vec3 v;
    check(r.word(word) && word == "hello", "read a word");
    check(r.quoted(quoted) && quoted == "a \"quoted\"\\ line\nnext\ttab", "a quoted string keeps every character");
    check(r.number(a) && sameBits(a, 0.1f), "a float survives exactly");
    check(r.number(b) && sameBits(b, -3.4028235e38f), "the largest float survives");
    check(r.number(c) && std::isinf(c), "infinity survives");
    check(r.integer(i) && i == -42 && r.boolean(flag) && flag, "integers and booleans");
    check(r.vec3(v) && v == Vec3{1.5f, 2.25f, -0.125f} && r.atEnd(), "vectors, then the end");
    TextReader bad("1.5x");
    float f;
    check(!bad.number(f), "a number with junk after it is refused");
}

void prefabs() {
    Scene s;
    s.registerComponent<Health>(
        "health", [](const Health &h, TextWriter &w) { w.integer(h.points); },
        [](Health &h, TextReader &r) {
            std::int64_t p;
            if (!r.integer(p)) return false;
            h.points = static_cast<int>(p);
            return true;
        });
    Entity tower = s.create("tower", kNoEntity, {{1, 2, 3}, Quat::axisAngle({0, 1, 0}, 0.3f), {1, 1, 1}});
    Entity top = s.create("top \"light\"", tower, {{0, 10, 0}, {}, {1, 1, 1}});
    Entity door = s.create("door", tower, {{0.1f, 0, 1.0f / 3}, {}, {1, 2, 1}});
    Light lamp;
    lamp.kind = LightKind::Spot;
    lamp.colour = {1, 0.9f, 0.7f};
    lamp.intensity = 800;
    lamp.range = 25;
    s.registry.add<Light>(top, lamp);
    s.registry.add<Health>(door, 75);
    Prefab prefab = s.capture(tower);
    check(prefab.nodes.size() == 3 && prefab.rootCount() == 1, "a captured prefab holds the subtree");
    check(prefab.nodes[1].components.size() == 1 && prefab.nodes[1].components[0].type == "light", "with components");
    Entity parent = s.create("street", kNoEntity, {{100, 0, 0}, {}, {1, 1, 1}});
    std::vector<Entity> copy = s.instantiate(prefab, parent);
    check(copy.size() == 3 && s.parent(copy[0]) == parent, "an instance is placed under the given parent");
    check(*s.registry.get<Light>(copy[1]) == lamp, "the instance has an equal light");
    check(s.registry.get<Health>(copy[2])->points == 75, "and an equal custom component");
    s.updateTransforms();
    check(near(s.worldPosition(copy[1]), s.worldPosition(top) + Vec3{100, 0, 0}, 1e-4f),
          "the instance sits where the original sits, moved with its parent");
    Camera eye;
    eye.verticalFov = 0.7f;
    eye.farPlane = INFINITY;
    s.registry.add<Camera>(parent, eye);
    std::string saved = s.save();
    Scene loaded;
    loaded.registerComponent<Health>(
        "health", [](const Health &h, TextWriter &w) { w.integer(h.points); },
        [](Health &h, TextReader &r) {
            std::int64_t p;
            if (!r.integer(p)) return false;
            h.points = static_cast<int>(p);
            return true;
        });
    std::string error;
    check(loaded.load(saved, &error), "a saved scene loads: " + error);
    check(loaded.size() == s.size(), "with every node");
    check(loaded.save() == saved, "saving the loaded scene gives the same text");
    std::vector<Entity> original = s.subtree(kNoEntity), restored = loaded.subtree(kNoEntity);
    bool same = original.size() == restored.size();
    for (std::size_t k = 0; same && k < original.size(); ++k) {
        same = s.name(original[k]) == loaded.name(restored[k]) &&
               sameTransform(s.local(original[k]), loaded.local(restored[k]));
    }
    check(same, "names and transforms round-trip bit for bit");
    Entity loadedStreet = loaded.find("street");
    check(loaded.registry.get<Camera>(loadedStreet) && *loaded.registry.get<Camera>(loadedStreet) == eye,
          "a camera with an infinite far plane round-trips");
    Scene plain;
    check(!plain.load(saved, &error) && error.find("unknown component health") != std::string::npos,
          "loading without a component's codec says which one");
    check(plain.size() == 0, "and leaves nothing half made");
    check(!readPrefab("numen-scene 2\n", &error) && error == "line 1: unknown version 2", "versions are checked");
    check(!readPrefab("numen-scene 1\nnode \"a\" 3\nend\n", &error) && error.find("line 2") == 0,
          "parents must come first");
    check(!readPrefab("numen-scene 1\nnode \"a\" -1\ntransform 1 2\nend\n", &error) && error.find("line 3") == 0,
          "short transforms are refused");
    check(!readPrefab("numen-scene 1\nnode \"a\" -1\n", &error) && error.find("no end") != std::string::npos,
          "an unfinished node is refused");
    std::optional<Prefab> commented = readPrefab("# a comment\nnumen-scene 1\n\nnode \"x\" -1\nend\n");
    check(commented && commented->nodes.size() == 1 && sameTransform(commented->nodes[0].transform, Transform{}),
          "comments and blank lines are skipped and the transform defaults to identity");
}

Prefab block(int count, float x) {
    Prefab p;
    p.nodes.push_back({"block", -1, {{x, 0, 0}, {}, {1, 1, 1}}, {}});
    for (int i = 1; i < count; ++i) p.nodes.push_back({"part", 0, {{0, static_cast<float>(i), 0}, {}, {1, 1, 1}}, {}});
    return p;
}

void streaming() {
    Scene s;
    LevelStreamer streamer(s);
    int sourced = 0;
    for (int i = 0; i < 4; ++i) {
        Level level;
        level.name = "cell" + std::to_string(i);
        level.bounds = {{i * 100.0f, -10, -50}, {i * 100.0f + 100, 10, 50}};
        level.loadDistance = 20;
        level.unloadDistance = 40;
        level.source = [&sourced, i] {
            ++sourced;
            return block(i + 2, i * 100.0f + 50);
        };
        streamer.add(level);
    }
    std::vector<std::string> log;
    streamer.onEvent([&](const LevelEvent &e) {
        log.push_back((e.kind == LevelEvent::Kind::Loaded ? "+" : "-") + e.name);
    });
    streamer.update({50, 0, 0});
    check(streamer.state(0) == LevelState::Loaded && streamer.state(1) == LevelState::Unloaded,
          "the cell the viewer stands in loads, a far one does not");
    check(s.size() == 3 && s.name(streamer.root(0)) == "cell0", "its prefab sits under a root named for the level");
    streamer.update({115, 0, 0});
    check(streamer.state(0) == LevelState::Loaded && streamer.state(1) == LevelState::Loaded,
          "within the unload distance the old cell stays while the new loads");
    streamer.update({145, 0, 0});
    check(streamer.state(0) == LevelState::Unloaded, "beyond the unload distance it goes");
    streamer.update({130, 0, 0});
    check(streamer.state(0) == LevelState::Unloaded, "coming back inside the unload distance does not reload it");
    streamer.update({115, 0, 0});
    check(streamer.state(0) == LevelState::Loaded, "coming back inside the load distance does");
    std::vector<LevelEvent> events = streamer.takeEvents();
    check(events.size() == 4 && streamer.takeEvents().empty(), "events are taken once");
    check(log == std::vector<std::string>{"+cell0", "+cell1", "-cell0", "+cell0"}, "load and unload events in order");
    check(events[2].kind == LevelEvent::Kind::Unloaded && events[2].entities == 3, "an unload event says how much went");
    check(sourced == 3, "each load asks the source once");
    streamer.unloadAll();
    check(s.size() == 0 && streamer.loadedCount() == 0, "unloading everything empties the scene");
    streamer.setLoadsPerUpdate(1);
    Level wide;
    wide.name = "sky";
    wide.bounds = {{-1000, -1000, -1000}, {1000, 1000, 1000}};
    wide.priority = 1;
    wide.source = [] { return block(1, 0); };
    std::size_t sky = streamer.add(wide);
    streamer.update({100, 0, 0});
    check(streamer.state(sky) == LevelState::Loaded && streamer.state(0) == LevelState::Queued &&
              streamer.state(1) == LevelState::Queued,
          "with a budget of one load, the higher priority level loads first and the rest wait");
    streamer.update({100, 0, 0});
    check(streamer.state(0) == LevelState::Loaded && streamer.state(1) == LevelState::Queued,
          "then the nearest by index on a tie");
    streamer.update({100, 0, 0});
    check(streamer.loadedCount() == 3, "until all wanted levels are in");
    streamer.update({1500, 0, 0});
    check(streamer.loadedCount() == 0 && s.size() == 0, "walking far away unloads all of them");
    Level broken;
    broken.name = "broken";
    broken.bounds = {{0, 0, 0}, {1, 1, 1}};
    broken.source = [] {
        Prefab p;
        p.nodes.push_back({"x", -1, {}, {{"nonsense", "1"}}});
        return p;
    };
    std::size_t b = streamer.add(broken);
    streamer.takeEvents();
    for (int i = 0; i < 5; ++i) streamer.update({0, 0, 0});
    std::vector<LevelEvent> failed = streamer.takeEvents();
    std::size_t failures = 0;
    for (const LevelEvent &e : failed)
        if (e.kind == LevelEvent::Kind::Failed && e.level == b) ++failures;
    check(failures == 1 && streamer.state(b) == LevelState::Failed, "a level that cannot load fails once");
    check(!s.alive(s.find("broken")), "and leaves nothing behind");
}

}

int main() {
    entities();
    components();
    queries();
    hierarchy();
    transforms();
    decomposition();
    cameras();
    lights();
    text();
    prefabs();
    streaming();
    return numen::testing::finish("scene");
}
