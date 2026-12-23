#include "../check.hpp"
#include "animation/skinning.hpp"
#include "asset/base64.hpp"
#include "asset/gltf.hpp"
#include "asset/import.hpp"
#include "asset/json.hpp"
#include "asset/mesh_processing.hpp"
#include "scene/number.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>

using namespace numen;
using namespace numen::asset;
using numen::testing::check;

namespace {

std::filesystem::path data;

bool nearQuat(Quat a, Quat b, float tolerance = 1e-5f) {
    float d = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return std::fabs(d - 1) <= tolerance;
}

bool near4(Vec4 a, Vec4 b, float tolerance = 1e-5f) {
    return near(a.x, b.x, tolerance) && near(a.y, b.y, tolerance) && near(a.z, b.z, tolerance) && near(a.w, b.w, tolerance);
}

bool contains(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

void json() {
    std::string error;
    auto j = Json::parse(R"({"a": [1, 2.5, -0.5e2, true, false, null], "b": {"c": "d\n\u00e9\ud83d\ude00"}, "e": {}})", &error);
    check(j && j->isObject(), "a JSON object parses: " + error);
    check((*j)["a"].size() == 6 && (*j)["a"][0].asInt() == 1 && (*j)["a"][1].asNumber() == 2.5 &&
              (*j)["a"][2].asNumber() == -50,
          "numbers in an array");
    check((*j)["a"][3].asBoolean() && !(*j)["a"][4].asBoolean(true) && (*j)["a"][5].isNull(), "literals");
    check((*j)["b"]["c"].asString() == "d\n\xC3\xA9\xF0\x9F\x98\x80", "escapes and a surrogate pair become UTF-8");
    check((*j)["e"].isObject() && (*j)["e"].size() == 0 && (*j)["missing"]["deeper"].isNull(), "empty and missing members");
    check((*j)["a"][1].asInt(-7) == -7 && (*j)["a"][0].isInteger(), "only whole numbers are integers");
    auto again = Json::parse(j->dump());
    check(again && again->dump() == j->dump(), "dumping and parsing again gives the same JSON");
    auto exact = Json::parse("[0.1, 2.2250738585072014e-308, 9007199254740993, 1.7976931348623157e308, 4.9e-324, 1e400, 123456789012345678901234567890]");
    check(exact && (*exact)[0].asNumber() == 0.1 && (*exact)[1].asNumber() == 2.2250738585072014e-308,
          "decimal numbers read to the nearest double");
    check((*exact)[2].asNumber() == 9007199254740992.0, "a tie rounds to even");
    check((*exact)[3].asNumber() == 1.7976931348623157e308 && (*exact)[4].asNumber() == 4.9e-324,
          "the largest and the smallest doubles");
    check(std::isinf((*exact)[5].asNumber()) && (*exact)[6].asNumber() == 1.2345678901234568e29, "huge numbers");
    struct Bad {
        const char *text;
        const char *message;
    };
    for (Bad bad : {Bad{"[1, 2,]", "unexpected character"}, Bad{"{\"a\" 1}", "expected ':'"},
                    Bad{"\"\\q\"", "unknown escape"}, Bad{"\"a\nb\"", "control character"}, Bad{"01", "unexpected text"},
                    Bad{"\"\\udc00\"", "low surrogate"}, Bad{"[1 2]", "expected ','"}, Bad{"{\"a\":1}x", "after the value"},
                    Bad{"-", "needs digits"}, Bad{"1.", "fraction needs digits"}, Bad{"tru", "unknown word"},
                    Bad{"", "end of text"}}) {
        error.clear();
        check(!Json::parse(bad.text, &error) && contains(error, bad.message),
              std::string("bad JSON is refused: ") + bad.text + " -> " + error);
    }
    Json::parse("{\n  \"a\": [1,\n  2,,]\n}", &error);
    check(contains(error, "line 3 column 5"), "errors say where: " + error);
    float f = 0;
    check(scene::parseNumber("3.4028235e38", f) && f == 3.4028235e38f, "the largest float");
    check(scene::parseNumber("1e-45", f) && f == 1e-45f && f > 0, "the smallest float");
    check(scene::parseNumber("1.17549435e-38", f) && f == 1.17549435e-38f, "the smallest normal float");
    check(scene::parseNumber("0.33333334", f) && f == 1.0f / 3, "a nine-digit float");
    check(scene::parseNumber("16777217", f) && f == 16777216.0f, "a float tie rounds to even");
    check(scene::parseNumber("1e39", f) && std::isinf(f), "too large for a float");
    check(!scene::parseNumber("1e", f) && !scene::parseNumber("abc", f) && !scene::parseNumber("", f), "not numbers");
}

void base64() {
    std::vector<std::uint8_t> man{'M', 'a', 'n'}, ma{'M', 'a'}, m{'M'};
    check(encodeBase64(man) == "TWFu" && encodeBase64(ma) == "TWE=" && encodeBase64(m) == "TQ==", "encoding with padding");
    check(decodeBase64("TWFu") == man && decodeBase64("TWE=") == ma && decodeBase64("TQ==") == m, "decoding with padding");
    check(decodeBase64("TWE") == ma, "padding may be left out");
    check(!decodeBase64("TW$u") && !decodeBase64("T") && !decodeBase64("TQ=x"), "bad base64 is refused");
    std::vector<std::uint8_t> all(256);
    for (int i = 0; i < 256; ++i) all[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
    check(decodeBase64(encodeBase64(all)) == all, "every byte value survives");
    auto uri = decodeDataUri("data:application/octet-stream;base64,AAEC/w==");
    check(uri && uri->mimeType == "application/octet-stream" && uri->bytes == std::vector<std::uint8_t>{0, 1, 2, 255},
          "a base64 data URI");
    auto plain = decodeDataUri("data:text/plain,a%20b");
    check(plain && std::string(plain->bytes.begin(), plain->bytes.end()) == "a b", "a percent-encoded data URI");
    check(decodePercent("cube%20orm.png") == "cube orm.png", "percent decoding");
}

void nodeTree() {
    std::string error;
    auto doc = loadGltf(data / "node_tree.gltf", &error);
    check(doc.has_value(), "the node tree loads: " + error);
    if (!doc) return;
    check(doc->nodes.size() == 8 && doc->scenes.size() == 2 && doc->defaultScene == 0, "nodes and scenes");
    check(doc->generator == "Open Numen test data" && doc->version == "2.0", "asset information");
    check(doc->nodes[3].parent == 1 && doc->nodes[1].parent == 0 && doc->nodes[0].parent == -1 && doc->nodes[7].parent == 6,
          "parents come from children lists");
    const Node &post = doc->nodes[5];
    check(post.fromMatrix && near(post.transform.position, Vec3{3, 0, -2}) && near(post.transform.scale, Vec3{2, 2, 2}) &&
              nearQuat(post.transform.rotation, Quat{}),
          "a node matrix is decomposed");
    check(nearQuat(doc->nodes[1].transform.rotation, Quat::axisAngle({0, 1, 0}, kPi / 2)), "a node rotation");
    const scene::Camera &eye = doc->cameras[0].camera;
    check(eye.projection == scene::Projection::Perspective && eye.verticalFov == 0.8f && eye.aspect == 1.5f &&
              eye.nearPlane == 0.05f && eye.farPlane == 500,
          "a perspective camera's values");
    const scene::Camera &map = doc->cameras[1].camera;
    check(map.projection == scene::Projection::Orthographic && map.orthographicHeight == 20 && map.aspect == 2 &&
              map.nearPlane == 0.1f && map.farPlane == 100,
          "an orthographic camera's values");
    check(doc->lights.size() == 3 && doc->lights[0].light.kind == scene::LightKind::Directional &&
              doc->lights[0].light.colour == Vec3{1, 0.95f, 0.9f} && doc->lights[0].light.intensity == 3,
          "a directional light");
    check(doc->lights[1].light.kind == scene::LightKind::Point && doc->lights[1].light.range == 12 &&
              doc->lights[1].light.intensity == 40,
          "a point light with a range");
    check(doc->lights[2].light.kind == scene::LightKind::Spot && doc->lights[2].light.innerConeAngle == 0.2f &&
              doc->lights[2].light.outerConeAngle == 0.5f && std::isinf(doc->lights[2].light.range),
          "a spot light without a range");
    scene::Scene world;
    ImportedScene imported = importScene(*doc, world);
    world.updateTransforms();
    check(imported.roots.size() == 1 && world.name(imported.roots[0]) == "World" && world.size() == 7,
          "the default scene's nodes become entities");
    check(world.findPath("World/Lamp post/Lamp/Bulb") == imported.nodes[7], "the hierarchy is kept");
    check(near(world.worldPosition(imported.nodes[3]), Vec3{14, 1.5f, 0}, 1e-4f), "the eye sits where the tree puts it");
    check(near(world.worldPosition(imported.nodes[7]), Vec3{13, 8, -2}, 1e-4f), "the bulb under a scaled post");
    check(world.registry.has<scene::Camera>(imported.nodes[3]) && world.registry.get<scene::Light>(imported.nodes[7])->range == 12,
          "cameras and lights become components");
    check(near(scene::lightDirection(world.world(imported.nodes[2])), normalize(Vec3{0, -1, -1}), 1e-4f),
          "the sun shines down its rotated -z axis");
    check(imported.nodes[4] == scene::kNoEntity, "a node of another scene is left out");
    scene::Scene mapView;
    ImportedScene second = importScene(*doc, mapView, 1);
    check(second.roots.size() == 1 && mapView.name(second.roots[0]) == "Ortho" && mapView.size() == 1, "the second scene");
}

void animatedCube() {
    std::string error;
    auto doc = loadGltf(data / "animated_cube.gltf", &error);
    check(doc.has_value(), "the animated cube loads: " + error);
    if (!doc) return;
    const Primitive &p = doc->meshes[0].primitives[0];
    check(p.positions.size() == 24 && p.indices.size() == 36 && p.normals.size() == 24 && p.uv0.size() == 24,
          "24 vertices and 36 indices");
    check(p.positions[0] == Vec3{1, -1, 1} && p.normals[0] == Vec3{1, 0, 0} && p.uv0[0] == Vec2{0, 1},
          "the first vertex, read through an interleaved view");
    check(p.positions[23] == Vec3{1, 1, -1} && p.normals[23] == Vec3{0, 0, -1} && p.uv0[23] == Vec2{0, 0}, "the last vertex");
    check(std::vector<std::uint32_t>(p.indices.begin(), p.indices.begin() + 6) == std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3},
          "the first face's indices");
    check(p.generatedTangents && !p.generatedNormals && p.tangents.size() == 24, "missing tangents are generated");
    const Vec3 faceU[6] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}, {1, 0, 0}, {-1, 0, 0}};
    bool tangents = true;
    for (std::size_t v = 0; v < 24; ++v) {
        Vec4 t = p.tangents[v];
        tangents = tangents && near4(t, Vec4{faceU[v / 4].x, faceU[v / 4].y, faceU[v / 4].z, 1});
    }
    check(tangents, "each face's tangent points along its u direction with a right-handed bitangent");
    check(p.bounds.lower == Vec3{-1, -1, -1} && p.bounds.upper == Vec3{1, 1, 1}, "bounds");
    check(near(p.sphere.radius, std::sqrt(3.0f), 1e-4f) && near(p.sphere.centre, Vec3{}), "the bounding sphere");
    const Material &m = doc->materials[0];
    check(m.name == "Painted metal" && m.baseColorFactor == Vec4{0.8f, 0.6f, 0.4f, 1} && m.metallicFactor == 0.25f &&
              m.roughnessFactor == 0.75f,
          "metal and roughness factors");
    check(m.baseColorTexture.texture == 0 && m.metallicRoughnessTexture.texture == 1 && m.normalTexture.texture == 2 &&
              m.normalTexture.scale == 0.8f && m.occlusionTexture.scale == 0.5f && m.emissiveTexture.texture == 0,
          "texture references with scale and strength");
    check(m.emissiveFactor == Vec3{0.1f, 0.2f, 0.3f} && m.alphaMode == AlphaMode::Mask && m.alphaCutoff == 0.25f &&
              m.doubleSided,
          "emission, alpha and sides");
    check(doc->textures.size() == 3 && doc->textures[2].sampler == -1 && doc->images[1].uri == "cube%20orm.png" &&
              doc->images[0].bytes.empty(),
          "textures and images are referenced, not loaded");
    check(doc->samplers[0].magFilter == 9729 && doc->samplers[0].minFilter == 9987 && doc->samplers[0].wrapS == 33071 &&
              doc->samplers[0].wrapT == 33648,
          "sampler settings");
    const Animation &anim = doc->animations[0];
    check(anim.name == "Spin" && anim.channels.size() == 3 && near(anim.duration(), 2), "the animation");
    SkeletonBinding nodes = buildNodeSkeleton(*doc);
    animation::Clip clip = buildClip(*doc, 0, nodes);
    check(clip.tracks.size() == 1 && near(clip.duration, 2), "the cube's channels become one track");
    animation::Pose pose = nodes.skeleton.restPose();
    struct Expect {
        float time;
        float angle;
        float y;
        float scale;
    };
    bool sampled = true;
    for (Expect e : {Expect{0, 0, 0, 1}, Expect{0.5f, kPi / 4, 0, 1.0625f}, Expect{1, kPi / 2, 1, 1.25f},
                     Expect{1.5f, 3 * kPi / 4, 1, 1.5625f}, Expect{2, kPi, 2, 2}}) {
        animation::sampleClip(clip, e.time, false, pose);
        sampled = sampled && nearQuat(pose[0].rotation, Quat::axisAngle({0, 1, 0}, e.angle)) &&
                  near(pose[0].position, Vec3{0, e.y, 0}) && near(pose[0].scale, Vec3{e.scale, e.scale, e.scale}, 1e-5f);
    }
    check(sampled, "linear rotation, step translation and cubic scale match 1 + t^2 / 4 at every check");
    scene::Scene world;
    ImportedScene imported = importScene(*doc, world);
    animation::sampleClip(clip, 1.5f, false, pose);
    applyPose(world, imported, nodes, pose);
    world.updateTransforms();
    float s = 1.5625f * std::cos(3 * kPi / 4);
    check(near(world.world(imported.nodes[0]).transformPoint({1, 0, 0}), Vec3{s, 1, s}, 1e-4f),
          "the posed cube's entity moves in the scene");
}

void compareArms(const Document &a, const Document &b) {
    const Primitive &p = a.meshes[0].primitives[0], &q = b.meshes[0].primitives[0];
    check(p.positions == q.positions && p.uv0 == q.uv0 && p.colours == q.colours && p.joints == q.joints &&
              p.weights == q.weights && p.indices == q.indices && p.targets[0].positions == q.targets[0].positions,
          "the .gltf and .glb arms hold the same mesh");
    bool same = a.skins[0].joints == b.skins[0].joints;
    for (std::size_t i = 0; i < 2; ++i) same = same && a.skins[0].inverseBind[i].m == b.skins[0].inverseBind[i].m;
    check(same && a.animations[0].samplers[0].output == b.animations[0].samplers[0].output, "and the same skin and animation");
}

void skinnedArm() {
    std::string error;
    auto doc = loadGltf(data / "skinned_arm.gltf", &error);
    check(doc.has_value(), "the skinned arm loads from .gltf with an embedded buffer: " + error);
    auto glb = loadGltf(data / "skinned_arm.glb", &error);
    check(glb.has_value(), "and from .glb: " + error);
    if (!doc || !glb) return;
    compareArms(*doc, *glb);
    check(glb->buffers.size() == 1 && glb->buffers[0].size() == doc->buffers[0].size(), "the binary chunk is the buffer");
    const Primitive &p = doc->meshes[0].primitives[0];
    check(p.positions.size() == 6 && p.positions[5] == Vec3{2, 0.1f, 0}, "arm positions");
    check(p.uv0[2] == Vec2{32768.0f / 65535.0f, 0} && p.uv0[5] == Vec2{1, 1}, "normalised unsigned short texture coordinates");
    check(p.colours[0] == Vec4{1, 0, 0, 1} && p.colours[4] == Vec4{0, 0, 1, 128.0f / 255.0f}, "normalised byte colours");
    check(p.joints[0] == std::array<std::uint16_t, 4>{1, 0, 0, 0} && p.weights[2] == Vec4{0.5f, 0.5f, 0, 0},
          "joints and weights");
    check(p.indices == std::vector<std::uint32_t>{0, 2, 3, 0, 3, 1, 2, 4, 5, 2, 5, 3}, "byte indices");
    check(p.targets.size() == 1 && p.targets[0].positions[0] == Vec3{} && p.targets[0].positions[4] == Vec3{0, 0.5f, 0} &&
              p.targets[0].positions[5] == Vec3{0, 0.5f, 0},
          "a sparse morph target without a buffer view starts from zeros");
    check(doc->meshes[0].weights == std::vector<float>{0} && doc->meshes[0].targetNames == std::vector<std::string>{"bulge"},
          "mesh weights and target names");
    const Skin &skin = doc->skins[0];
    check(skin.joints == std::vector<int>{2, 1} && skin.skeleton == 1 && skin.inverseBind[0].at(0, 3) == -1,
          "the skin's joints and inverse bind matrices");
    SkeletonBinding binding = buildSkeleton(*doc, 0);
    check(binding.skeleton.size() == 2 && binding.skeleton.joints[0].name == "Shoulder" &&
              binding.skeleton.joints[1].parent == 0 && binding.skeleton.ordered(),
          "the skeleton is put parents first");
    check(binding.jointOfSkinJoint == std::vector<int>{1, 0}, "and the skin's joint order is mapped to it");
    Primitive mesh = p;
    remapJoints(mesh, binding);
    check(mesh.joints[0][0] == 0 && mesh.joints[4][0] == 1, "vertex joints are remapped to the skeleton");
    animation::Clip clip = buildClip(*doc, 0, binding);
    check(clip.tracks.size() == 1 && clip.tracks[0].joint == 1 && clip.weights.targets == 1, "the bend and the bulge");
    animation::Pose pose = binding.skeleton.restPose();
    std::vector<Mat4> palette;
    std::vector<Vec3> skinned;
    animation::sampleClip(clip, 1, false, pose);
    animation::skinningPalette(binding.skeleton, pose, palette);
    animation::skinPositions(palette, mesh.positions, mesh.joints, mesh.weights, skinned);
    check(near(skinned[0], Vec3{0, -0.1f, 0}) && near(skinned[4], Vec3{1.1f, 1, 0}) && near(skinned[5], Vec3{0.9f, 1, 0}),
          "at the end of the bend the forearm points up");
    check(near(skinned[2], Vec3{1.05f, -0.05f, 0}), "the elbow vertices follow both bones half and half");
    animation::sampleClip(clip, 0.5f, false, pose);
    animation::skinningPalette(binding.skeleton, pose, palette);
    animation::skinPositions(palette, mesh.positions, mesh.joints, mesh.weights, skinned);
    float c = std::cos(kPi / 4), s = std::sin(kPi / 4);
    check(near(skinned[4], Vec3{1 + c + 0.1f * s, s - 0.1f * c, 0}), "half way through, the forearm is at 45 degrees");
    std::vector<float> weights;
    animation::sampleWeights(clip, 0.5f, false, weights);
    std::vector<animation::MorphTarget> targets{{mesh.targets[0].positions, {}}};
    std::vector<Vec3> morphed;
    animation::applyMorphTargets(mesh.positions, targets, weights, false, morphed);
    check(weights.size() == 1 && near(weights[0], 0.5f) && near(morphed[4], Vec3{2, 0.15f, 0}),
          "the morph weight animates and moves the tip");
    scene::Scene world;
    registerAssetComponents(world);
    ImportedScene imported = importScene(*doc, world);
    const MeshInstance *instance = world.registry.get<MeshInstance>(imported.nodes[0]);
    check(instance && instance->mesh == 0 && instance->skin == 0 && instance->weights == std::vector<float>{0},
          "a skinned mesh node becomes a mesh instance");
    std::string saved = world.save();
    scene::Scene again;
    registerAssetComponents(again);
    check(again.load(saved, &error) && again.save() == saved, "mesh instances round-trip through the scene text");
}

void strip() {
    std::string error;
    auto doc = loadGltf(data / "strip.gltf", &error);
    check(doc.has_value(), "the strip loads: " + error);
    if (!doc) return;
    const Primitive &p = doc->meshes[0].primitives[0];
    check(p.mode == PrimitiveMode::Triangles && p.indices.size() == 6, "a strip becomes two triangles");
    check(p.generatedNormals && p.positions.size() == 6, "missing normals are flat, so the vertices are split");
    check(p.positions[3] == Vec3{1, 0, 0} && p.positions[4] == Vec3{1, 1, 0} && p.positions[5] == Vec3{0, 1, 0},
          "the second triangle keeps the strip's winding");
    bool flat = true;
    for (Vec3 n : p.normals) flat = flat && n == Vec3{0, 0, 1};
    check(flat && p.tangents.empty(), "flat normals face +z, and with no texture coordinates there are no tangents");
    const Transform &t = doc->nodes[0].transform;
    check(near(t.position, Vec3{5, 6, 7}) && near(t.scale, Vec3{2, 2, 2}) && nearQuat(t.rotation, Quat::axisAngle({1, 0, 0}, kPi / 2)),
          "a rotating, scaling matrix decomposes");
    LoadOptions plain;
    plain.generateNormals = false;
    auto raw = loadGltf(data / "strip.gltf", &error, plain);
    check(raw && raw->meshes[0].primitives[0].normals.empty() && raw->meshes[0].primitives[0].positions.size() == 4,
          "normal generation can be turned off");
}

void errors() {
    struct Case {
        const char *json;
        const char *message;
    };
    const char *buffer = R"("buffers":[{"byteLength":8,"uri":"data:application/octet-stream;base64,AAAAAAAAAAA="}])";
    std::vector<Case> cases{
        {R"({})", "no asset"},
        {R"({"asset":{"version":"1.0"}})", "not 2.x"},
        {R"({"asset":{"version":"2.0"},"extensionsRequired":["KHR_draco_mesh_compression"]})", "unsupported extension"},
        {R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":8,"uri":"data:application/octet-stream;base64,AA$A"}]})",
         "bad data URI"},
        {R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":80,"uri":"data:application/octet-stream;base64,AAAA"}]})",
         "holds 3 bytes"},
        {R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":4}]})", "has no data"},
        {R"({"asset":{"version":"2.0"},"nodes":[{"children":[1]},{"children":[0]}]})", "has a cycle"},
        {R"({"asset":{"version":"2.0"},"nodes":[{"children":[1]},{}, {"children":[1]}]})", "more than one parent"},
        {R"({"asset":{"version":"2.0"},"nodes":[{"mesh":3}]})", "node 0 mesh is out of range"},
        {R"({"asset":{"version":"2.0"},"nodes":[{"matrix":[1,2,3]}]})", "16 numbers"},
        {R"({"asset":{"version":"2.0"},"cameras":[{"type":"fisheye"}]})", "unknown type fisheye"},
        {R"({"asset":{"version":"2.0"},"scene":2})", "scene is out of range"},
    };
    std::string viewPast = std::string(R"({"asset":{"version":"2.0"},)") + buffer +
                           R"(,"bufferViews":[{"buffer":0,"byteOffset":4,"byteLength":8}]})";
    std::string accessorPast = std::string(R"({"asset":{"version":"2.0"},)") + buffer +
                               R"(,"bufferViews":[{"buffer":0,"byteLength":8}],"accessors":[{"bufferView":0,"componentType":5126,"count":1,"type":"VEC3"}],
                                 "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}]})";
    std::string badIndex = std::string(R"({"asset":{"version":"2.0"},)") + buffer +
                           R"(,"bufferViews":[{"buffer":0,"byteLength":8}],"accessors":[{"bufferView":0,"componentType":5126,"count":2,"type":"SCALAR"},
                             {"bufferView":0,"componentType":5121,"count":3,"type":"SCALAR"}],
                             "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}]})";
    std::string badType = std::string(R"({"asset":{"version":"2.0"},)") + buffer +
                          R"(,"bufferViews":[{"buffer":0,"byteLength":8}],"accessors":[{"bufferView":0,"componentType":5126,"count":2,"type":"VEC5"}]})";
    std::vector<std::pair<std::string, const char *>> built{{viewPast, "runs past its buffer"},
                                                            {accessorPast, "runs past its bufferView"},
                                                            {badIndex, "POSITION has 1 components"},
                                                            {badType, "unknown type VEC5"}};
    for (const Case &c : cases) built.push_back({c.json, c.message});
    for (const auto &[text, message] : built) {
        std::string error;
        check(!parseGltf(text, ".", &error) && contains(error, message), std::string("refused with '") + message + "': " + error);
    }
    std::string error;
    check(!parseGltf("{\"asset\":", ".", &error) && contains(error, "JSON line 1"), "broken JSON says so: " + error);
    std::ifstream in(data / "skinned_arm.glb", std::ios::binary);
    std::vector<std::uint8_t> glb((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::uint8_t> cut(glb.begin(), glb.begin() + 100);
    check(!parseGlb(cut, ".", &error) && contains(error, "shorter than its header"), "a cut binary file is refused");
    std::vector<std::uint8_t> wrongVersion = glb;
    wrongVersion[4] = 1;
    check(!parseGlb(wrongVersion, ".", &error) && contains(error, "version"), "a version 1 binary file is refused");
    check(!loadGltf(data / "no_such_file.gltf", &error) && contains(error, "cannot read"), "a missing file");
}

Primitive grid(int n, bool seam = false) {
    Primitive p;
    for (int y = 0; y <= n; ++y)
        for (int x = 0; x <= n; ++x) {
            p.positions.push_back({static_cast<float>(x) / n, static_cast<float>(y) / n, 0});
            p.uv0.push_back({static_cast<float>(x) / n, 1 - static_cast<float>(y) / n});
            p.normals.push_back({0, 0, 1});
        }
    auto at = [&](int x, int y) { return static_cast<std::uint32_t>(y * (n + 1) + x); };
    std::vector<std::uint32_t> copy(static_cast<std::size_t>((n + 1) * (n + 1)));
    for (std::size_t i = 0; i < copy.size(); ++i) copy[i] = static_cast<std::uint32_t>(i);
    if (seam) {
        for (int y = 0; y <= n; ++y) {
            copy[at(n / 2, y)] = static_cast<std::uint32_t>(p.positions.size());
            p.positions.push_back(p.positions[at(n / 2, y)]);
            p.uv0.push_back({0.75f, p.uv0[at(n / 2, y)].y});
            p.normals.push_back({0, 0, 1});
        }
    }
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            auto pick = [&](int px, int py) { return seam && px == n / 2 && x >= n / 2 ? copy[at(px, py)] : at(px, py); };
            std::uint32_t a = pick(x, y), b = pick(x + 1, y), c = pick(x + 1, y + 1), d = pick(x, y + 1);
            p.indices.insert(p.indices.end(), {a, b, c, a, c, d});
        }
    return p;
}

Primitive sphere(int rings, int segments) {
    Primitive p;
    for (int r = 0; r <= rings; ++r)
        for (int s = 0; s <= segments; ++s) {
            float theta = kPi * static_cast<float>(r) / static_cast<float>(rings);
            float phi = 2 * kPi * static_cast<float>(s % segments) / static_cast<float>(segments);
            Vec3 v{std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi)};
            if (r == 0) v = {0, 1, 0};
            if (r == rings) v = {0, -1, 0};
            p.positions.push_back(v);
        }
    auto at = [&](int r, int s) { return static_cast<std::uint32_t>(r * (segments + 1) + (s % segments)); };
    for (int r = 0; r < rings; ++r)
        for (int s = 0; s < segments; ++s) {
            std::uint32_t a = at(r, s), b = at(r, s + 1), c = at(r + 1, s + 1), d = at(r + 1, s);
            if (r != 0) p.indices.insert(p.indices.end(), {a, b, d});
            if (r != rings - 1) p.indices.insert(p.indices.end(), {b, c, d});
        }
    weldVertices(p);
    return p;
}

float area(const std::vector<Vec3> &positions, const std::vector<std::uint32_t> &indices) {
    float total = 0;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3)
        total += 0.5f * length(cross(positions[indices[t + 1]] - positions[indices[t]], positions[indices[t + 2]] - positions[indices[t]]));
    return total;
}

std::multiset<std::array<std::uint32_t, 3>> triangleSet(const std::vector<std::uint32_t> &indices) {
    std::multiset<std::array<std::uint32_t, 3>> set;
    for (std::size_t t = 0; t + 2 < indices.size(); t += 3) {
        std::array<std::uint32_t, 3> tri{indices[t], indices[t + 1], indices[t + 2]};
        while (tri[0] != std::min({tri[0], tri[1], tri[2]})) std::rotate(tri.begin(), tri.begin() + 1, tri.end());
        set.insert(tri);
    }
    return set;
}

void meshProcessing() {
    Primitive g = grid(16);
    std::vector<Vec4> t = computeTangents(g.positions, g.normals, g.uv0, g.indices);
    bool alongX = true;
    for (Vec4 v : t) alongX = alongX && near4(v, Vec4{1, 0, 0, 1});
    check(alongX, "a grid's tangents follow u with a right-handed bitangent");
    Primitive ball = sphere(24, 48);
    std::vector<Vec3> n = computeSmoothNormals(ball.positions, ball.indices);
    bool outward = true;
    for (std::size_t i = 0; i < n.size(); ++i) outward = outward && dot(n[i], ball.positions[i]) > 0.99f;
    check(outward, "smooth normals of a sphere point outwards");
    scene::Sphere bounds = computeBoundingSphere(ball.positions);
    bool inside = true;
    for (Vec3 p : ball.positions) inside = inside && bounds.contains(p);
    check(inside && bounds.radius < 1.01f, "the bounding sphere holds every point and is tight");
    check(triangulate(PrimitiveMode::TriangleFan, {0, 1, 2, 3, 4}) == std::vector<std::uint32_t>{1, 2, 0, 2, 3, 0, 3, 4, 0},
          "a fan becomes triangles");
    Primitive split = grid(8);
    std::size_t original = split.positions.size();
    unweld(split);
    check(split.positions.size() == split.indices.size(), "unwelding gives each corner its own vertex");
    check(weldVertices(split) == original && split.positions.size() == original, "welding finds the shared vertices again");
    Primitive shuffled = grid(32);
    std::uint32_t seed = 12345;
    std::size_t tris = shuffled.indices.size() / 3;
    for (std::size_t i = tris - 1; i > 0; --i) {
        seed = seed * 1664525u + 1013904223u;
        std::size_t j = seed % (i + 1);
        for (std::size_t k = 0; k < 3; ++k) std::swap(shuffled.indices[i * 3 + k], shuffled.indices[j * 3 + k]);
    }
    float before = averageCacheMissRatio(shuffled.indices, shuffled.positions.size());
    std::vector<std::uint32_t> ordered = optimizeVertexCache(shuffled.indices, shuffled.positions.size());
    float after = averageCacheMissRatio(ordered, shuffled.positions.size());
    std::printf("  vertex cache: %.3f misses per triangle before, %.3f after\n", before, after);
    check(before > 1.5f && after < 1.0f, "cache optimisation cuts the misses per triangle");
    check(triangleSet(ordered) == triangleSet(shuffled.indices), "and keeps every triangle with its winding");
    Primitive fetched = shuffled;
    fetched.indices = ordered;
    std::vector<Vec3> cornersBefore;
    for (std::uint32_t i : fetched.indices) cornersBefore.push_back(fetched.positions[i]);
    optimizeVertexFetch(fetched);
    std::vector<Vec3> cornersAfter;
    std::uint32_t highest = 0;
    bool firstUse = true;
    for (std::uint32_t i : fetched.indices) {
        cornersAfter.push_back(fetched.positions[i]);
        if (i > highest + 1) firstUse = false;
        highest = std::max(highest, i);
    }
    check(cornersAfter == cornersBefore && firstUse, "fetch order follows first use and keeps every corner");
    Primitive flat = grid(32);
    std::size_t target = flat.indices.size() / 10;
    SimplifyResult simple = simplify(flat.positions, flat.indices, target);
    std::printf("  flat grid: %zu triangles to %zu, error %g\n", flat.indices.size() / 3, simple.indices.size() / 3,
                static_cast<double>(simple.error));
    check(simple.indices.size() <= target && simple.error < 1e-4f, "a flat grid simplifies to the target with no error");
    check(near(area(flat.positions, simple.indices), 1, 1e-4f), "the simplified grid still covers the square");
    bool facing = true;
    for (std::size_t i = 0; i + 2 < simple.indices.size(); i += 3) {
        Vec3 a = flat.positions[simple.indices[i]], b = flat.positions[simple.indices[i + 1]], c = flat.positions[simple.indices[i + 2]];
        facing = facing && cross(b - a, c - a).z > 0;
    }
    check(facing, "no triangle flips over");
    SimplifyResult minimal = simplify(flat.positions, flat.indices, 6);
    check(minimal.indices.size() == 6 && near(area(flat.positions, minimal.indices), 1, 1e-4f), "down to two triangles");
    Primitive seamed = grid(16, true);
    SimplifyResult seamResult = simplify(seamed.positions, seamed.indices, seamed.indices.size() / 8);
    std::set<std::uint32_t> used(seamResult.indices.begin(), seamResult.indices.end());
    bool seamKept = true;
    for (int y = 0; y <= 16; ++y) {
        std::uint32_t left = static_cast<std::uint32_t>(y * 17 + 8);
        std::uint32_t right = static_cast<std::uint32_t>(17 * 17 + y);
        seamKept = seamKept && used.count(left) && used.count(right);
    }
    check(seamKept && near(area(seamed.positions, seamResult.indices), 1, 1e-4f), "a texture seam is kept on both sides");
    std::size_t ballTarget = ball.indices.size() / 4;
    SimplifyResult coarse = simplify(ball.positions, ball.indices, ballTarget);
    std::printf("  sphere: %zu triangles to %zu, error %g\n", ball.indices.size() / 3, coarse.indices.size() / 3,
                static_cast<double>(coarse.error));
    check(coarse.indices.size() <= ballTarget && coarse.error > 0 && coarse.error < 0.3f,
          "a sphere simplifies to a quarter with a small error");
    float fullArea = area(ball.positions, ball.indices), coarseArea = area(ball.positions, coarse.indices);
    check(coarseArea > 0.93f * fullArea && coarseArea <= fullArea * 1.001f, "and keeps its surface area");
    SimplifyResult strict = simplify(ball.positions, ball.indices, ballTarget, 1e-6f);
    check(strict.indices.size() > ballTarget, "an error limit stops the simplification early");
    std::vector<Lod> lods = generateLods(ball, {0.5f, 0.25f, 0.125f});
    check(lods.size() == 3 && lods[0].indices.size() > lods[1].indices.size() && lods[1].indices.size() > lods[2].indices.size(),
          "level of detail counts fall");
    check(lods[0].error <= lods[1].error && lods[1].error <= lods[2].error, "and their errors rise");
    std::printf("  sphere LODs: %zu, %zu, %zu triangles, errors %g, %g, %g\n", lods[0].indices.size() / 3,
                lods[1].indices.size() / 3, lods[2].indices.size() / 3, static_cast<double>(lods[0].error),
                static_cast<double>(lods[1].error), static_cast<double>(lods[2].error));
    Primitive packed = grid(4);
    std::size_t vertices = packed.positions.size();
    optimize(packed);
    check(packed.positions.size() == vertices && packed.indices.size() == 4 * 4 * 6, "optimising keeps the mesh");
}

}

int main(int argc, char **argv) {
    data = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path("tests/asset/data");
    json();
    base64();
    nodeTree();
    animatedCube();
    skinnedArm();
    strip();
    errors();
    meshProcessing();
    return numen::testing::finish("asset");
}
