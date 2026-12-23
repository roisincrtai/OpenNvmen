#pragma once

#include "animation/clip.hpp"
#include "animation/skeleton.hpp"
#include "asset/gltf.hpp"
#include "scene/scene.hpp"

#include <vector>

namespace numen::asset {

struct MeshInstance {
    int mesh = -1;
    int skin = -1;
    std::vector<float> weights;
    bool operator==(const MeshInstance &) const = default;
};

void registerAssetComponents(scene::Scene &scene);

struct ImportedScene {
    std::vector<scene::Entity> nodes;
    std::vector<scene::Entity> roots;
};

ImportedScene importScene(const Document &document, scene::Scene &scene, int sceneIndex = -1,
                          scene::Entity parent = scene::kNoEntity);

struct SkeletonBinding {
    animation::Skeleton skeleton;
    std::vector<int> nodeOfJoint;
    std::vector<int> jointOfNode;
    std::vector<int> jointOfSkinJoint;
    std::vector<Transform> offsetOfJoint;
};

SkeletonBinding buildSkeleton(const Document &document, int skin);
SkeletonBinding buildNodeSkeleton(const Document &document);
void remapJoints(Primitive &primitive, const SkeletonBinding &binding);

animation::Clip buildClip(const Document &document, int animation, const SkeletonBinding &binding, int weightsNode = -1);

void applyPose(scene::Scene &scene, const ImportedScene &imported, const SkeletonBinding &binding, const animation::Pose &pose);

}
