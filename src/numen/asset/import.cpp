#include "asset/import.hpp"

#include <algorithm>

namespace numen::asset {

void registerAssetComponents(scene::Scene &scene) {
    scene.registerComponent<MeshInstance>(
        "mesh",
        [](const MeshInstance &m, scene::TextWriter &w) {
            w.integer(m.mesh).integer(m.skin).integer(static_cast<std::int64_t>(m.weights.size()));
            for (float f : m.weights) w.number(f);
        },
        [](MeshInstance &m, scene::TextReader &r) {
            std::int64_t mesh, skin, count;
            if (!r.integer(mesh) || !r.integer(skin) || !r.integer(count) || count < 0) return false;
            m.mesh = static_cast<int>(mesh);
            m.skin = static_cast<int>(skin);
            m.weights.resize(static_cast<std::size_t>(count));
            for (float &f : m.weights)
                if (!r.number(f)) return false;
            return true;
        });
}

namespace {

void importNode(const Document &doc, scene::Scene &scene, int index, scene::Entity parent, ImportedScene &out) {
    const Node &n = doc.nodes[static_cast<std::size_t>(index)];
    scene::Entity e = scene.create(n.name, parent, n.transform);
    out.nodes[static_cast<std::size_t>(index)] = e;
    if (n.mesh >= 0) {
        MeshInstance instance{n.mesh, n.skin, n.weights};
        if (instance.weights.empty()) instance.weights = doc.meshes[static_cast<std::size_t>(n.mesh)].weights;
        scene.registry.add<MeshInstance>(e, std::move(instance));
    }
    if (n.camera >= 0) scene.registry.add<scene::Camera>(e, doc.cameras[static_cast<std::size_t>(n.camera)].camera);
    if (n.light >= 0) scene.registry.add<scene::Light>(e, doc.lights[static_cast<std::size_t>(n.light)].light);
    for (int c : n.children) importNode(doc, scene, c, e, out);
}

std::size_t depthOf(const Document &doc, int node) {
    std::size_t d = 0;
    for (int p = doc.nodes[static_cast<std::size_t>(node)].parent; p >= 0; p = doc.nodes[static_cast<std::size_t>(p)].parent) ++d;
    return d;
}

SkeletonBinding bind(const Document &doc, std::vector<int> nodes) {
    SkeletonBinding b;
    std::stable_sort(nodes.begin(), nodes.end(), [&](int x, int y) { return depthOf(doc, x) < depthOf(doc, y); });
    b.jointOfNode.assign(doc.nodes.size(), -1);
    for (std::size_t j = 0; j < nodes.size(); ++j) b.jointOfNode[static_cast<std::size_t>(nodes[j])] = static_cast<int>(j);
    b.nodeOfJoint = nodes;
    for (int node : nodes) {
        animation::Joint joint;
        const Node &n = doc.nodes[static_cast<std::size_t>(node)];
        joint.name = n.name;
        Transform offset;
        int p = n.parent;
        while (p >= 0 && b.jointOfNode[static_cast<std::size_t>(p)] < 0) {
            offset = doc.nodes[static_cast<std::size_t>(p)].transform * offset;
            p = doc.nodes[static_cast<std::size_t>(p)].parent;
        }
        joint.rest = offset * n.transform;
        b.offsetOfJoint.push_back(offset);
        joint.parent = p >= 0 ? b.jointOfNode[static_cast<std::size_t>(p)] : -1;
        b.skeleton.joints.push_back(std::move(joint));
    }
    return b;
}

}

ImportedScene importScene(const Document &document, scene::Scene &scene, int sceneIndex, scene::Entity parent) {
    ImportedScene out;
    out.nodes.assign(document.nodes.size(), scene::kNoEntity);
    for (int root : document.rootNodes(sceneIndex)) {
        importNode(document, scene, root, parent, out);
        out.roots.push_back(out.nodes[static_cast<std::size_t>(root)]);
    }
    return out;
}

SkeletonBinding buildSkeleton(const Document &document, int skin) {
    if (skin < 0 || static_cast<std::size_t>(skin) >= document.skins.size()) return {};
    const Skin &s = document.skins[static_cast<std::size_t>(skin)];
    SkeletonBinding b = bind(document, s.joints);
    b.jointOfSkinJoint.resize(s.joints.size());
    for (std::size_t k = 0; k < s.joints.size(); ++k) {
        int j = b.jointOfNode[static_cast<std::size_t>(s.joints[k])];
        b.jointOfSkinJoint[k] = j;
        b.skeleton.joints[static_cast<std::size_t>(j)].inverseBind = s.inverseBind[k];
    }
    return b;
}

SkeletonBinding buildNodeSkeleton(const Document &document) {
    std::vector<int> all(document.nodes.size());
    for (std::size_t i = 0; i < all.size(); ++i) all[i] = static_cast<int>(i);
    SkeletonBinding b = bind(document, all);
    b.skeleton.bindToRestPose();
    return b;
}

void remapJoints(Primitive &primitive, const SkeletonBinding &binding) {
    for (auto &joints : primitive.joints)
        for (std::uint16_t &j : joints)
            if (j < binding.jointOfSkinJoint.size()) j = static_cast<std::uint16_t>(binding.jointOfSkinJoint[j]);
}

animation::Clip buildClip(const Document &document, int animationIndex, const SkeletonBinding &binding, int weightsNode) {
    animation::Clip clip;
    if (animationIndex < 0 || static_cast<std::size_t>(animationIndex) >= document.animations.size()) return clip;
    const Animation &anim = document.animations[static_cast<std::size_t>(animationIndex)];
    clip.name = anim.name;
    for (const AnimationChannel &channel : anim.channels) {
        const AnimationSampler &s = anim.samplers[static_cast<std::size_t>(channel.sampler)];
        if (channel.path == AnimationPath::Weights) {
            if (weightsNode < 0) weightsNode = channel.node;
            if (channel.node != weightsNode) continue;
            clip.weights.interpolation = s.interpolation;
            clip.weights.targets = static_cast<std::size_t>(s.components);
            clip.weights.times = s.input;
            clip.weights.values = s.output;
            continue;
        }
        int joint = channel.node >= 0 && static_cast<std::size_t>(channel.node) < binding.jointOfNode.size()
                        ? binding.jointOfNode[static_cast<std::size_t>(channel.node)]
                        : -1;
        if (joint < 0) continue;
        auto it = std::find_if(clip.tracks.begin(), clip.tracks.end(),
                               [&](const animation::JointTrack &t) { return t.joint == joint; });
        if (it == clip.tracks.end()) {
            clip.tracks.push_back({});
            it = clip.tracks.end() - 1;
            it->joint = joint;
        }
        if (channel.path == AnimationPath::Rotation) {
            it->rotation.interpolation = s.interpolation;
            it->rotation.times = s.input;
            it->rotation.values.clear();
            for (std::size_t k = 0; k + 3 < s.output.size(); k += 4)
                it->rotation.values.push_back({s.output[k], s.output[k + 1], s.output[k + 2], s.output[k + 3]});
        } else {
            animation::Keys<Vec3> &keys = channel.path == AnimationPath::Translation ? it->translation : it->scale;
            keys.interpolation = s.interpolation;
            keys.times = s.input;
            keys.values.clear();
            for (std::size_t k = 0; k + 2 < s.output.size(); k += 3) keys.values.push_back({s.output[k], s.output[k + 1], s.output[k + 2]});
        }
    }
    clip.duration = anim.duration();
    return clip;
}

void applyPose(scene::Scene &scene, const ImportedScene &imported, const SkeletonBinding &binding, const animation::Pose &pose) {
    for (std::size_t j = 0; j < binding.nodeOfJoint.size() && j < pose.size(); ++j) {
        int node = binding.nodeOfJoint[j];
        if (node < 0 || static_cast<std::size_t>(node) >= imported.nodes.size()) continue;
        scene::Entity e = imported.nodes[static_cast<std::size_t>(node)];
        if (!scene.alive(e)) continue;
        const Transform &offset = j < binding.offsetOfJoint.size() ? binding.offsetOfJoint[j] : Transform{};
        scene.setLocal(e, animation::inverseTransform(offset) * pose[j]);
    }
}

}
