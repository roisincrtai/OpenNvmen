#include "asset/gltf.hpp"

#include "asset/base64.hpp"
#include "asset/json.hpp"
#include "asset/mesh_processing.hpp"
#include "scene/spatial.hpp"

#include <algorithm>
#include <bit>
#include <fstream>
#include <iterator>

namespace numen::asset {

float Animation::duration() const {
    float end = 0;
    for (const AnimationSampler &s : samplers)
        if (!s.input.empty()) end = std::max(end, s.input.back());
    return end;
}

int Document::findNode(std::string_view name) const {
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].name == name) return static_cast<int>(i);
    return -1;
}

std::vector<int> Document::rootNodes(int scene) const {
    if (scene < 0) scene = defaultScene;
    if (scene >= 0 && static_cast<std::size_t>(scene) < scenes.size()) return scenes[static_cast<std::size_t>(scene)].nodes;
    std::vector<int> roots;
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].parent < 0) roots.push_back(static_cast<int>(i));
    return roots;
}

namespace {

std::optional<std::vector<std::uint8_t>> readFile(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

struct View {
    std::size_t buffer = 0;
    std::size_t offset = 0;
    std::size_t length = 0;
    std::size_t stride = 0;
};

struct SparsePart {
    int view = -1;
    std::size_t offset = 0;
    int componentType = 0;
};

struct Accessor {
    int view = -1;
    std::size_t offset = 0;
    int componentType = 0;
    bool normalized = false;
    std::size_t count = 0;
    int components = 0;
    int columns = 1;
    std::size_t sparseCount = 0;
    SparsePart sparseIndices;
    SparsePart sparseValues;
};

std::size_t componentSize(int type) {
    switch (type) {
    case 5120:
    case 5121: return 1;
    case 5122:
    case 5123: return 2;
    case 5125:
    case 5126: return 4;
    default: return 0;
    }
}

int componentCount(const std::string &type, int &columns) {
    columns = 1;
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    columns = type == "MAT2" ? 2 : type == "MAT3" ? 3 : type == "MAT4" ? 4 : 0;
    return columns * columns;
}

std::uint32_t readRaw(const std::uint8_t *p, int type) {
    switch (componentSize(type)) {
    case 1: return p[0];
    case 2: return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8);
    default:
        return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
               (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
    }
}

float decode(const std::uint8_t *p, int type, bool normalized) {
    std::uint32_t raw = readRaw(p, type);
    switch (type) {
    case 5126: return std::bit_cast<float>(raw);
    case 5120: {
        float v = static_cast<float>(static_cast<std::int8_t>(raw));
        return normalized ? std::max(v / 127.0f, -1.0f) : v;
    }
    case 5121: return normalized ? static_cast<float>(raw) / 255.0f : static_cast<float>(raw);
    case 5122: {
        float v = static_cast<float>(static_cast<std::int16_t>(raw));
        return normalized ? std::max(v / 32767.0f, -1.0f) : v;
    }
    case 5123: return normalized ? static_cast<float>(raw) / 65535.0f : static_cast<float>(raw);
    default: return static_cast<float>(raw);
    }
}

Vec3 vec3(const Json &j, Vec3 fallback) {
    if (!j.isArray() || j.size() != 3) return fallback;
    return {j[0].asFloat(), j[1].asFloat(), j[2].asFloat()};
}

Vec4 vec4(const Json &j, Vec4 fallback) {
    if (!j.isArray() || j.size() != 4) return fallback;
    return {j[0].asFloat(), j[1].asFloat(), j[2].asFloat(), j[3].asFloat()};
}

class Loader {
public:
    Loader(const Json &root, std::filesystem::path base, const LoadOptions &options, const std::vector<std::uint8_t> *glb)
        : root(root), base(std::move(base)), options(options), glb(glb) {}

    std::optional<Document> run(std::string *error) {
        if (!loadAll()) {
            if (error) *error = message;
            return std::nullopt;
        }
        return std::move(doc);
    }

private:
    bool fail(std::string why) {
        if (message.empty()) message = std::move(why);
        return false;
    }

    void warn(std::string why) { doc.warnings.push_back(std::move(why)); }

    bool index(const Json &j, std::size_t limit, int &out, const std::string &what, bool required = false) {
        if (j.isNull()) {
            out = -1;
            return required ? fail(what + " is missing") : true;
        }
        int v = j.asInt(-1);
        if (v < 0 || static_cast<std::size_t>(v) >= limit) return fail(what + " is out of range");
        out = v;
        return true;
    }

    bool loadAll() {
        const Json &asset = root["asset"];
        if (!asset.isObject()) return fail("the file has no asset object");
        doc.version = asset["version"].asString();
        doc.generator = asset["generator"].asString();
        if (doc.version.empty() || doc.version[0] != '2') return fail("glTF version " + doc.version + " is not 2.x");
        for (const Json &e : root["extensionsUsed"].elements()) doc.extensionsUsed.push_back(e.asString());
        static const std::vector<std::string> supported{"KHR_lights_punctual", "KHR_materials_unlit",
                                                        "KHR_materials_emissive_strength", "KHR_mesh_quantization",
                                                        "KHR_texture_transform"};
        for (const Json &e : root["extensionsRequired"].elements())
            if (std::find(supported.begin(), supported.end(), e.asString()) == supported.end())
                return fail("the file requires the unsupported extension " + e.asString());
        return loadBuffers() && loadViews() && loadAccessors() && loadImages() && loadSamplers() && loadTextures() &&
               loadMaterials() && loadMeshes() && loadSkins() && loadCameras() && loadLights() && loadNodes() &&
               loadAnimations() && loadScenes();
    }

    bool loadBuffers() {
        const Json &buffers = root["buffers"];
        for (std::size_t i = 0; i < buffers.size(); ++i) {
            const Json &b = buffers[i];
            double declared = b["byteLength"].asNumber(-1);
            if (declared < 0) return fail("buffer " + std::to_string(i) + " has no byteLength");
            std::size_t length = static_cast<std::size_t>(declared);
            std::vector<std::uint8_t> bytes;
            if (b.has("uri")) {
                const std::string &uri = b["uri"].asString();
                if (isDataUri(uri)) {
                    auto data = decodeDataUri(uri);
                    if (!data) return fail("buffer " + std::to_string(i) + " has a bad data URI");
                    bytes = std::move(data->bytes);
                } else {
                    auto data = readFile(base / decodePercent(uri));
                    if (!data) return fail("buffer " + std::to_string(i) + " cannot read " + uri);
                    bytes = std::move(*data);
                }
            } else if (i == 0 && glb) {
                bytes = *glb;
            } else {
                return fail("buffer " + std::to_string(i) + " has no data");
            }
            if (bytes.size() < length)
                return fail("buffer " + std::to_string(i) + " holds " + std::to_string(bytes.size()) + " bytes, not " +
                            std::to_string(length));
            bytes.resize(length);
            doc.buffers.push_back(std::move(bytes));
        }
        return true;
    }

    bool loadViews() {
        const Json &list = root["bufferViews"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &v = list[i];
            int buffer;
            std::string what = "bufferView " + std::to_string(i);
            if (!index(v["buffer"], doc.buffers.size(), buffer, what + " buffer", true)) return false;
            View view;
            view.buffer = static_cast<std::size_t>(buffer);
            view.offset = static_cast<std::size_t>(v["byteOffset"].asNumber(0));
            view.length = static_cast<std::size_t>(v["byteLength"].asNumber(0));
            view.stride = static_cast<std::size_t>(v["byteStride"].asNumber(0));
            if (view.offset + view.length > doc.buffers[view.buffer].size()) return fail(what + " runs past its buffer");
            if (view.stride != 0 && (view.stride < 4 || view.stride > 252 || view.stride % 4 != 0))
                return fail(what + " has a bad byteStride");
            views.push_back(view);
        }
        return true;
    }

    bool sparsePart(const Json &j, SparsePart &part, const std::string &what) {
        if (!index(j["bufferView"], views.size(), part.view, what + " bufferView", true)) return false;
        part.offset = static_cast<std::size_t>(j["byteOffset"].asNumber(0));
        part.componentType = j["componentType"].asInt(0);
        return true;
    }

    bool loadAccessors() {
        const Json &list = root["accessors"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &a = list[i];
            std::string what = "accessor " + std::to_string(i);
            Accessor acc;
            if (!index(a["bufferView"], views.size(), acc.view, what + " bufferView")) return false;
            acc.offset = static_cast<std::size_t>(a["byteOffset"].asNumber(0));
            acc.componentType = a["componentType"].asInt(0);
            acc.normalized = a["normalized"].asBoolean(false);
            acc.count = static_cast<std::size_t>(a["count"].asNumber(0));
            acc.components = componentCount(a["type"].asString(), acc.columns);
            if (componentSize(acc.componentType) == 0) return fail(what + " has an unknown componentType");
            if (acc.components == 0) return fail(what + " has an unknown type " + a["type"].asString());
            if (a.has("sparse")) {
                const Json &s = a["sparse"];
                acc.sparseCount = static_cast<std::size_t>(s["count"].asNumber(0));
                if (!sparsePart(s["indices"], acc.sparseIndices, what + " sparse indices")) return false;
                if (!sparsePart(s["values"], acc.sparseValues, what + " sparse values")) return false;
                acc.sparseValues.componentType = acc.componentType;
            }
            accessors.push_back(acc);
        }
        return true;
    }

    std::size_t columnBytes(const Accessor &a) const {
        std::size_t rows = static_cast<std::size_t>(a.components / a.columns);
        std::size_t bytes = rows * componentSize(a.componentType);
        if (a.columns > 1) bytes = (bytes + 3) / 4 * 4;
        return bytes;
    }

    std::size_t elementSize(const Accessor &a) const { return columnBytes(a) * static_cast<std::size_t>(a.columns); }

    bool readElements(const Accessor &a, int view, std::size_t offset, std::size_t count, int componentType,
                      std::vector<float> *floats, std::vector<std::uint32_t> *uints, bool packed,
                      const std::vector<std::uint32_t> *slots, const std::string &what) {
        const View &v = views[static_cast<std::size_t>(view)];
        Accessor shape = a;
        shape.componentType = componentType;
        std::size_t element = elementSize(shape);
        std::size_t stride = (!packed && v.stride) ? v.stride : element;
        if (count > 0 && offset + stride * (count - 1) + element > v.length) return fail(what + " runs past its bufferView");
        const std::uint8_t *data = doc.buffers[v.buffer].data() + v.offset + offset;
        std::size_t rows = static_cast<std::size_t>(a.components / a.columns);
        std::size_t csize = componentSize(componentType);
        std::size_t cbytes = columnBytes(shape);
        std::size_t n = static_cast<std::size_t>(a.components);
        for (std::size_t i = 0; i < count; ++i) {
            std::size_t slot = slots ? (*slots)[i] : i;
            if (slot >= a.count) return fail(what + " has a sparse index past its count");
            const std::uint8_t *e = data + i * stride;
            for (std::size_t c = 0; c < n; ++c) {
                const std::uint8_t *p = e + (c / rows) * cbytes + (c % rows) * csize;
                if (floats) (*floats)[slot * n + c] = decode(p, componentType, a.normalized);
                if (uints) (*uints)[slot * n + c] = readRaw(p, componentType);
            }
        }
        return true;
    }

    bool read(int accessorIndex, std::vector<float> *floats, std::vector<std::uint32_t> *uints, int &components,
              const std::string &what) {
        if (accessorIndex < 0 || static_cast<std::size_t>(accessorIndex) >= accessors.size())
            return fail(what + " names no accessor");
        const Accessor &a = accessors[static_cast<std::size_t>(accessorIndex)];
        components = a.components;
        std::size_t total = a.count * static_cast<std::size_t>(a.components);
        if (floats) floats->assign(total, 0);
        if (uints) uints->assign(total, 0);
        std::string label = what + " (accessor " + std::to_string(accessorIndex) + ")";
        if (a.view >= 0 && !readElements(a, a.view, a.offset, a.count, a.componentType, floats, uints, false, nullptr, label))
            return false;
        if (a.sparseCount > 0) {
            std::vector<std::uint32_t> slots(a.sparseCount);
            const View &iv = views[static_cast<std::size_t>(a.sparseIndices.view)];
            std::size_t isize = componentSize(a.sparseIndices.componentType);
            if (isize == 0 || a.sparseIndices.componentType == 5126) return fail(label + " has bad sparse index types");
            if (a.sparseIndices.offset + isize * a.sparseCount > iv.length) return fail(label + " sparse indices run past their view");
            const std::uint8_t *ip = doc.buffers[iv.buffer].data() + iv.offset + a.sparseIndices.offset;
            for (std::size_t k = 0; k < a.sparseCount; ++k) slots[k] = readRaw(ip + k * isize, a.sparseIndices.componentType);
            if (!readElements(a, a.sparseValues.view, a.sparseValues.offset, a.sparseCount, a.componentType, floats, uints,
                              true, &slots, label + " sparse values"))
                return false;
        }
        return true;
    }

    bool readFloats(int accessor, std::vector<float> &out, int expected, const std::string &what) {
        int components = 0;
        if (!read(accessor, &out, nullptr, components, what)) return false;
        if (expected > 0 && components != expected)
            return fail(what + " has " + std::to_string(components) + " components, not " + std::to_string(expected));
        return true;
    }

    std::size_t count(int accessor) const {
        return accessor >= 0 && static_cast<std::size_t>(accessor) < accessors.size()
                   ? accessors[static_cast<std::size_t>(accessor)].count
                   : 0;
    }

    bool loadImages() {
        const Json &list = root["images"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            Image image;
            image.name = j["name"].asString();
            image.mimeType = j["mimeType"].asString();
            image.uri = j["uri"].asString();
            if (!index(j["bufferView"], views.size(), image.bufferView, "image " + std::to_string(i) + " bufferView"))
                return false;
            if (image.bufferView >= 0) {
                const View &v = views[static_cast<std::size_t>(image.bufferView)];
                const auto &buffer = doc.buffers[v.buffer];
                image.bytes.assign(buffer.begin() + static_cast<std::ptrdiff_t>(v.offset),
                                   buffer.begin() + static_cast<std::ptrdiff_t>(v.offset + v.length));
            } else if (isDataUri(image.uri)) {
                auto data = decodeDataUri(image.uri);
                if (!data) return fail("image " + std::to_string(i) + " has a bad data URI");
                image.bytes = std::move(data->bytes);
                if (image.mimeType.empty()) image.mimeType = data->mimeType;
                image.uri.clear();
            } else if (options.loadExternalImages && !image.uri.empty()) {
                auto data = readFile(base / decodePercent(image.uri));
                if (!data) warn("image " + std::to_string(i) + " cannot read " + image.uri);
                else image.bytes = std::move(*data);
            }
            doc.images.push_back(std::move(image));
        }
        return true;
    }

    bool loadSamplers() {
        for (const Json &j : root["samplers"].elements()) {
            Sampler s;
            s.magFilter = j["magFilter"].asInt(-1);
            s.minFilter = j["minFilter"].asInt(-1);
            s.wrapS = j["wrapS"].asInt(10497);
            s.wrapT = j["wrapT"].asInt(10497);
            doc.samplers.push_back(s);
        }
        return true;
    }

    bool loadTextures() {
        const Json &list = root["textures"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            Texture t;
            t.name = j["name"].asString();
            std::string what = "texture " + std::to_string(i);
            if (!index(j["source"], doc.images.size(), t.source, what + " source")) return false;
            if (!index(j["sampler"], doc.samplers.size(), t.sampler, what + " sampler")) return false;
            doc.textures.push_back(t);
        }
        return true;
    }

    bool textureRef(const Json &j, TextureRef &ref, const char *scaleKey, const std::string &what) {
        if (j.isNull()) return true;
        if (!index(j["index"], doc.textures.size(), ref.texture, what + " index", true)) return false;
        ref.texCoord = j["texCoord"].asInt(0);
        if (scaleKey) ref.scale = j[scaleKey].asFloat(1);
        if (j["extensions"].has("KHR_texture_transform")) warn(what + " uses KHR_texture_transform, which is ignored");
        return true;
    }

    bool loadMaterials() {
        const Json &list = root["materials"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            std::string what = "material " + std::to_string(i);
            Material m;
            m.name = j["name"].asString();
            const Json &pbr = j["pbrMetallicRoughness"];
            m.baseColorFactor = vec4(pbr["baseColorFactor"], m.baseColorFactor);
            m.metallicFactor = pbr["metallicFactor"].asFloat(1);
            m.roughnessFactor = pbr["roughnessFactor"].asFloat(1);
            if (!textureRef(pbr["baseColorTexture"], m.baseColorTexture, nullptr, what + " base colour texture") ||
                !textureRef(pbr["metallicRoughnessTexture"], m.metallicRoughnessTexture, nullptr,
                            what + " metallic-roughness texture") ||
                !textureRef(j["normalTexture"], m.normalTexture, "scale", what + " normal texture") ||
                !textureRef(j["occlusionTexture"], m.occlusionTexture, "strength", what + " occlusion texture") ||
                !textureRef(j["emissiveTexture"], m.emissiveTexture, nullptr, what + " emissive texture"))
                return false;
            m.emissiveFactor = vec3(j["emissiveFactor"], m.emissiveFactor);
            const std::string &alpha = j["alphaMode"].asString();
            if (alpha == "MASK") m.alphaMode = AlphaMode::Mask;
            else if (alpha == "BLEND") m.alphaMode = AlphaMode::Blend;
            else if (!alpha.empty() && alpha != "OPAQUE") return fail(what + " has an unknown alphaMode " + alpha);
            m.alphaCutoff = j["alphaCutoff"].asFloat(0.5f);
            m.doubleSided = j["doubleSided"].asBoolean(false);
            const Json &ext = j["extensions"];
            m.unlit = ext.has("KHR_materials_unlit");
            m.emissiveStrength = ext["KHR_materials_emissive_strength"]["emissiveStrength"].asFloat(1);
            doc.materials.push_back(std::move(m));
        }
        return true;
    }

    template <class T, std::size_t N>
    bool attribute(const Json &attributes, const char *name, std::vector<T> &out, std::size_t vertices,
                   const std::string &what, bool allowThree = false) {
        if (!attributes.has(name)) return true;
        int accessor = attributes[name].asInt(-1);
        std::vector<float> raw;
        int components = 0;
        if (!read(accessor, &raw, nullptr, components, what + " " + name)) return false;
        bool three = allowThree && components == 3;
        if (components != static_cast<int>(N) && !three)
            return fail(what + " " + name + " has " + std::to_string(components) + " components");
        std::size_t n = raw.size() / static_cast<std::size_t>(components);
        if (vertices != 0 && n != vertices) return fail(what + " " + name + " has a different count from POSITION");
        out.resize(n);
        for (std::size_t i = 0; i < n; ++i) {
            float v[4] = {0, 0, 0, 1};
            for (int c = 0; c < components; ++c) v[c] = raw[i * static_cast<std::size_t>(components) + static_cast<std::size_t>(c)];
            if constexpr (N == 2) out[i] = {v[0], v[1]};
            else if constexpr (N == 3) out[i] = {v[0], v[1], v[2]};
            else out[i] = {v[0], v[1], v[2], v[3]};
        }
        return true;
    }

    bool loadPrimitive(const Json &j, Primitive &p, const std::string &what) {
        int mode = j["mode"].asInt(4);
        if (mode < 0 || mode > 6) return fail(what + " has an unknown mode");
        p.mode = static_cast<PrimitiveMode>(mode);
        const Json &attributes = j["attributes"];
        if (!attributes.has("POSITION")) return fail(what + " has no POSITION");
        if (!attribute<Vec3, 3>(attributes, "POSITION", p.positions, 0, what)) return false;
        std::size_t n = p.positions.size();
        if (!attribute<Vec3, 3>(attributes, "NORMAL", p.normals, n, what) ||
            !attribute<Vec4, 4>(attributes, "TANGENT", p.tangents, n, what) ||
            !attribute<Vec2, 2>(attributes, "TEXCOORD_0", p.uv0, n, what) ||
            !attribute<Vec2, 2>(attributes, "TEXCOORD_1", p.uv1, n, what) ||
            !attribute<Vec4, 4>(attributes, "COLOR_0", p.colours, n, what, true) ||
            !attribute<Vec4, 4>(attributes, "WEIGHTS_0", p.weights, n, what))
            return false;
        if (attributes.has("JOINTS_0")) {
            std::vector<std::uint32_t> raw;
            int components = 0;
            if (!read(attributes["JOINTS_0"].asInt(-1), nullptr, &raw, components, what + " JOINTS_0")) return false;
            if (components != 4 || raw.size() != n * 4) return fail(what + " JOINTS_0 is not four per vertex");
            p.joints.resize(n);
            for (std::size_t i = 0; i < n; ++i)
                for (std::size_t k = 0; k < 4; ++k) p.joints[i][k] = static_cast<std::uint16_t>(raw[i * 4 + k]);
        }
        if (j.has("indices")) {
            int components = 0;
            if (!read(j["indices"].asInt(-1), nullptr, &p.indices, components, what + " indices")) return false;
            if (components != 1) return fail(what + " indices are not scalars");
            for (std::uint32_t i : p.indices)
                if (i >= n) return fail(what + " has an index past its vertices");
        } else {
            p.indices.resize(n);
            for (std::size_t i = 0; i < n; ++i) p.indices[i] = static_cast<std::uint32_t>(i);
        }
        if (p.mode == PrimitiveMode::TriangleStrip || p.mode == PrimitiveMode::TriangleFan) {
            p.indices = triangulate(p.mode, p.indices);
            p.mode = PrimitiveMode::Triangles;
        }
        if (!index(j["material"], doc.materials.size(), p.material, what + " material")) return false;
        const Json &targets = j["targets"];
        for (std::size_t t = 0; t < targets.size(); ++t) {
            MorphTargetData target;
            std::string label = what + " target " + std::to_string(t);
            if (!attribute<Vec3, 3>(targets[t], "POSITION", target.positions, n, label) ||
                !attribute<Vec3, 3>(targets[t], "NORMAL", target.normals, n, label) ||
                !attribute<Vec3, 3>(targets[t], "TANGENT", target.tangents, n, label))
                return false;
            p.targets.push_back(std::move(target));
        }
        if (p.mode == PrimitiveMode::Triangles) {
            if (p.normals.empty() && options.generateNormals) {
                p.tangents.clear();
                computeFlatNormals(p);
            }
            if (p.tangents.empty() && !p.normals.empty() && !p.uv0.empty() && options.generateTangents) {
                p.tangents = computeTangents(p.positions, p.normals, p.uv0, p.indices);
                p.generatedTangents = true;
            }
        }
        computeBounds(p);
        return true;
    }

    bool loadMeshes() {
        const Json &list = root["meshes"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            Mesh mesh;
            mesh.name = j["name"].asString();
            const Json &primitives = j["primitives"];
            if (primitives.size() == 0) return fail("mesh " + std::to_string(i) + " has no primitives");
            for (std::size_t k = 0; k < primitives.size(); ++k) {
                Primitive p;
                if (!loadPrimitive(primitives[k], p, "mesh " + std::to_string(i) + " primitive " + std::to_string(k)))
                    return false;
                mesh.primitives.push_back(std::move(p));
            }
            for (const Json &w : j["weights"].elements()) mesh.weights.push_back(w.asFloat());
            for (const Json &name : j["extras"]["targetNames"].elements()) mesh.targetNames.push_back(name.asString());
            std::size_t targets = mesh.primitives[0].targets.size();
            for (const Primitive &p : mesh.primitives)
                if (p.targets.size() != targets)
                    return fail("mesh " + std::to_string(i) + " primitives have different numbers of morph targets");
            if (mesh.weights.empty()) mesh.weights.assign(targets, 0);
            if (mesh.weights.size() != targets) return fail("mesh " + std::to_string(i) + " weights do not match its targets");
            doc.meshes.push_back(std::move(mesh));
        }
        return true;
    }

    bool loadSkins() {
        const Json &list = root["skins"];
        std::size_t nodeCount = root["nodes"].size();
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            std::string what = "skin " + std::to_string(i);
            Skin skin;
            skin.name = j["name"].asString();
            for (const Json &joint : j["joints"].elements()) {
                int node;
                if (!index(joint, nodeCount, node, what + " joint", true)) return false;
                skin.joints.push_back(node);
            }
            if (skin.joints.empty()) return fail(what + " has no joints");
            if (!index(j["skeleton"], nodeCount, skin.skeleton, what + " skeleton")) return false;
            skin.inverseBind.assign(skin.joints.size(), Mat4::identity());
            if (j.has("inverseBindMatrices")) {
                std::vector<float> raw;
                int accessor = j["inverseBindMatrices"].asInt(-1);
                if (!readFloats(accessor, raw, 16, what + " inverseBindMatrices")) return false;
                if (raw.size() < skin.joints.size() * 16) return fail(what + " has too few inverse bind matrices");
                for (std::size_t k = 0; k < skin.joints.size(); ++k)
                    for (std::size_t e = 0; e < 16; ++e) skin.inverseBind[k].m[e] = raw[k * 16 + e];
            }
            doc.skins.push_back(std::move(skin));
        }
        return true;
    }

    bool loadCameras() {
        const Json &list = root["cameras"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            CameraData data;
            data.name = j["name"].asString();
            const std::string &type = j["type"].asString();
            scene::Camera &c = data.camera;
            if (type == "perspective") {
                const Json &p = j["perspective"];
                c.projection = scene::Projection::Perspective;
                c.verticalFov = p["yfov"].asFloat(1);
                c.nearPlane = p["znear"].asFloat(0.1f);
                c.farPlane = p.has("zfar") ? p["zfar"].asFloat() : INFINITY;
                data.aspectGiven = p.has("aspectRatio");
                if (data.aspectGiven) c.aspect = p["aspectRatio"].asFloat();
            } else if (type == "orthographic") {
                const Json &o = j["orthographic"];
                c.projection = scene::Projection::Orthographic;
                float xmag = o["xmag"].asFloat(1), ymag = o["ymag"].asFloat(1);
                c.orthographicHeight = 2 * ymag;
                c.aspect = ymag != 0 ? xmag / ymag : 1;
                data.aspectGiven = true;
                c.nearPlane = o["znear"].asFloat(0);
                c.farPlane = o["zfar"].asFloat(1);
            } else {
                return fail("camera " + std::to_string(i) + " has an unknown type " + type);
            }
            doc.cameras.push_back(std::move(data));
        }
        return true;
    }

    bool loadLights() {
        const Json &list = root["extensions"]["KHR_lights_punctual"]["lights"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            LightData data;
            data.name = j["name"].asString();
            scene::Light &l = data.light;
            const std::string &type = j["type"].asString();
            if (type == "directional") l.kind = scene::LightKind::Directional;
            else if (type == "point") l.kind = scene::LightKind::Point;
            else if (type == "spot") l.kind = scene::LightKind::Spot;
            else return fail("light " + std::to_string(i) + " has an unknown type " + type);
            l.colour = vec3(j["color"], {1, 1, 1});
            l.intensity = j["intensity"].asFloat(1);
            l.range = j.has("range") ? j["range"].asFloat() : INFINITY;
            l.innerConeAngle = j["spot"]["innerConeAngle"].asFloat(0);
            l.outerConeAngle = j["spot"]["outerConeAngle"].asFloat(kPi / 4);
            doc.lights.push_back(std::move(data));
        }
        return true;
    }

    bool loadNodes() {
        const Json &list = root["nodes"];
        doc.nodes.resize(list.size());
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            Node &n = doc.nodes[i];
            std::string what = "node " + std::to_string(i);
            n.name = j["name"].asString();
            if (j.has("matrix")) {
                const Json &m = j["matrix"];
                if (m.size() != 16) return fail(what + " matrix does not have 16 numbers");
                Mat4 matrix;
                for (std::size_t e = 0; e < 16; ++e) matrix.m[e] = m[e].asFloat();
                n.transform = scene::decompose(matrix);
                n.fromMatrix = true;
            } else {
                n.transform.position = vec3(j["translation"], {0, 0, 0});
                Vec4 r = vec4(j["rotation"], {0, 0, 0, 1});
                n.transform.rotation = Quat{r.x, r.y, r.z, r.w}.normalized();
                n.transform.scale = vec3(j["scale"], {1, 1, 1});
            }
            if (!index(j["mesh"], doc.meshes.size(), n.mesh, what + " mesh") ||
                !index(j["skin"], doc.skins.size(), n.skin, what + " skin") ||
                !index(j["camera"], doc.cameras.size(), n.camera, what + " camera") ||
                !index(j["extensions"]["KHR_lights_punctual"]["light"], doc.lights.size(), n.light, what + " light"))
                return false;
            for (const Json &w : j["weights"].elements()) n.weights.push_back(w.asFloat());
            for (const Json &c : j["children"].elements()) {
                int child;
                if (!index(c, list.size(), child, what + " child", true)) return false;
                n.children.push_back(child);
            }
        }
        for (std::size_t i = 0; i < doc.nodes.size(); ++i) {
            for (int c : doc.nodes[i].children) {
                Node &child = doc.nodes[static_cast<std::size_t>(c)];
                if (child.parent >= 0 || c == static_cast<int>(i))
                    return fail("node " + std::to_string(c) + " has more than one parent");
                child.parent = static_cast<int>(i);
            }
        }
        for (std::size_t i = 0; i < doc.nodes.size(); ++i) {
            std::size_t steps = 0;
            for (int p = doc.nodes[i].parent; p >= 0; p = doc.nodes[static_cast<std::size_t>(p)].parent)
                if (++steps > doc.nodes.size()) return fail("the node hierarchy has a cycle");
        }
        return true;
    }

    bool loadAnimations() {
        const Json &list = root["animations"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            const Json &j = list[i];
            std::string what = "animation " + std::to_string(i);
            Animation anim;
            anim.name = j["name"].asString();
            const Json &samplers = j["samplers"];
            for (std::size_t s = 0; s < samplers.size(); ++s) {
                const Json &sj = samplers[s];
                AnimationSampler sampler;
                std::string label = what + " sampler " + std::to_string(s);
                if (!readFloats(sj["input"].asInt(-1), sampler.input, 1, label + " input")) return false;
                int components = 0;
                if (!read(sj["output"].asInt(-1), &sampler.output, nullptr, components, label + " output")) return false;
                const std::string &interpolation = sj["interpolation"].asString();
                if (interpolation == "STEP") sampler.interpolation = animation::Interpolation::Step;
                else if (interpolation == "CUBICSPLINE") sampler.interpolation = animation::Interpolation::CubicSpline;
                else if (interpolation.empty() || interpolation == "LINEAR") sampler.interpolation = animation::Interpolation::Linear;
                else return fail(label + " has an unknown interpolation " + interpolation);
                sampler.components = components;
                for (std::size_t k = 1; k < sampler.input.size(); ++k)
                    if (sampler.input[k] < sampler.input[k - 1]) return fail(label + " input times go backwards");
                anim.samplers.push_back(std::move(sampler));
            }
            for (const Json &cj : j["channels"].elements()) {
                AnimationChannel channel;
                if (!index(cj["sampler"], anim.samplers.size(), channel.sampler, what + " channel sampler", true))
                    return false;
                const Json &target = cj["target"];
                const std::string &path = target["path"].asString();
                if (!target.has("node")) {
                    warn(what + " has a channel with no node, which is ignored");
                    continue;
                }
                if (!index(target["node"], doc.nodes.size(), channel.node, what + " channel node", true)) return false;
                int expected = 0;
                if (path == "translation") {
                    channel.path = AnimationPath::Translation;
                    expected = 3;
                } else if (path == "rotation") {
                    channel.path = AnimationPath::Rotation;
                    expected = 4;
                } else if (path == "scale") {
                    channel.path = AnimationPath::Scale;
                    expected = 3;
                } else if (path == "weights") {
                    channel.path = AnimationPath::Weights;
                    expected = 1;
                } else {
                    warn(what + " has a channel for " + path + ", which is ignored");
                    continue;
                }
                AnimationSampler &s = anim.samplers[static_cast<std::size_t>(channel.sampler)];
                if (s.components != expected) return fail(what + " channel " + path + " has the wrong output type");
                std::size_t perKey = s.interpolation == animation::Interpolation::CubicSpline ? 3 : 1;
                std::size_t values = s.output.size() / static_cast<std::size_t>(expected);
                if (channel.path == AnimationPath::Weights) {
                    if (s.input.empty() || values % (s.input.size() * perKey) != 0)
                        return fail(what + " weights output does not divide into its keys");
                    s.components = static_cast<int>(values / (s.input.size() * perKey));
                } else if (values != s.input.size() * perKey) {
                    return fail(what + " channel " + path + " has " + std::to_string(values) + " values for " +
                                std::to_string(s.input.size()) + " keys");
                }
                anim.channels.push_back(channel);
            }
            doc.animations.push_back(std::move(anim));
        }
        return true;
    }

    bool loadScenes() {
        const Json &list = root["scenes"];
        for (std::size_t i = 0; i < list.size(); ++i) {
            SceneData s;
            s.name = list[i]["name"].asString();
            for (const Json &n : list[i]["nodes"].elements()) {
                int node;
                if (!index(n, doc.nodes.size(), node, "scene " + std::to_string(i) + " node", true)) return false;
                if (doc.nodes[static_cast<std::size_t>(node)].parent >= 0)
                    return fail("scene " + std::to_string(i) + " lists a node that has a parent");
                s.nodes.push_back(node);
            }
            doc.scenes.push_back(std::move(s));
        }
        if (!index(root["scene"], doc.scenes.size(), doc.defaultScene, "scene")) return false;
        if (doc.defaultScene < 0 && !doc.scenes.empty()) doc.defaultScene = 0;
        return true;
    }

    const Json &root;
    std::filesystem::path base;
    LoadOptions options;
    const std::vector<std::uint8_t> *glb;
    Document doc;
    std::vector<View> views;
    std::vector<Accessor> accessors;
    std::string message;
};

std::uint32_t le32(const std::vector<std::uint8_t> &b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at]) | (static_cast<std::uint32_t>(b[at + 1]) << 8) |
           (static_cast<std::uint32_t>(b[at + 2]) << 16) | (static_cast<std::uint32_t>(b[at + 3]) << 24);
}

}

std::optional<Document> parseGltf(std::string_view json, const std::filesystem::path &baseDirectory, std::string *error,
                                  const LoadOptions &options, const std::vector<std::uint8_t> *glbBinary) {
    std::string jsonError;
    std::optional<Json> root = Json::parse(json, &jsonError);
    if (!root) {
        if (error) *error = "JSON " + jsonError;
        return std::nullopt;
    }
    if (!root->isObject()) {
        if (error) *error = "the JSON is not an object";
        return std::nullopt;
    }
    return Loader(*root, baseDirectory, options, glbBinary).run(error);
}

bool isGlb(const std::vector<std::uint8_t> &bytes) { return bytes.size() >= 12 && le32(bytes, 0) == 0x46546C67u; }

std::optional<Document> parseGlb(const std::vector<std::uint8_t> &bytes, const std::filesystem::path &baseDirectory,
                                 std::string *error, const LoadOptions &options) {
    auto failWith = [&](const char *message) -> std::optional<Document> {
        if (error) *error = message;
        return std::nullopt;
    };
    if (!isGlb(bytes)) return failWith("not a binary glTF file");
    if (le32(bytes, 4) != 2) return failWith("binary glTF version is not 2");
    std::size_t total = le32(bytes, 8);
    if (total > bytes.size()) return failWith("binary glTF is shorter than its header says");
    std::size_t at = 12;
    std::string json;
    std::vector<std::uint8_t> binary;
    bool haveJson = false, haveBinary = false;
    while (at + 8 <= total) {
        std::size_t length = le32(bytes, at);
        std::uint32_t type = le32(bytes, at + 4);
        at += 8;
        if (at + length > total) return failWith("a binary glTF chunk runs past the end");
        if (type == 0x4E4F534Au && !haveJson) {
            json.assign(bytes.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin() + static_cast<std::ptrdiff_t>(at + length));
            haveJson = true;
        } else if (type == 0x004E4942u && haveJson && !haveBinary) {
            binary.assign(bytes.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin() + static_cast<std::ptrdiff_t>(at + length));
            haveBinary = true;
        } else if (!haveJson) {
            return failWith("binary glTF does not start with its JSON chunk");
        }
        at += (length + 3) / 4 * 4;
    }
    if (!haveJson) return failWith("binary glTF has no JSON chunk");
    return parseGltf(json, baseDirectory, error, options, haveBinary ? &binary : nullptr);
}

std::optional<Document> loadGltf(const std::filesystem::path &path, std::string *error, const LoadOptions &options) {
    auto bytes = readFile(path);
    if (!bytes) {
        if (error) *error = "cannot read " + path.string();
        return std::nullopt;
    }
    std::filesystem::path base = path.parent_path();
    if (isGlb(*bytes)) return parseGlb(*bytes, base, error, options);
    return parseGltf(std::string_view(reinterpret_cast<const char *>(bytes->data()), bytes->size()), base, error, options);
}

}
