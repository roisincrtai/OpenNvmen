#include "physics/ragdoll.hpp"

#include <algorithm>
#include <stdexcept>

namespace numen::physics {

namespace {

Quat fromBasis(Vec3 x, Vec3 y, Vec3 z) {
    float trace = x.x + y.y + z.z;
    Quat q;
    if (trace > 0) {
        float s = std::sqrt(trace + 1.0f) * 2.0f;
        q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, 0.25f * s};
    } else if (x.x > y.y && x.x > z.z) {
        float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
        q = {0.25f * s, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
        q = {(y.x + x.y) / s, 0.25f * s, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
        q = {(z.x + x.z) / s, (z.y + y.z) / s, 0.25f * s, (x.y - y.x) / s};
    }
    return q.normalized();
}

Quat fromTo(Vec3 a, Vec3 b) {
    float d = dot(a, b);
    if (d < -0.99999f) return Quat::axisAngle(perpendicular(a), kPi);
    Vec3 c = cross(a, b);
    return Quat{c.x, c.y, c.z, 1.0f + d}.normalized();
}

Pose poseOf(const Transform &t) { return {t.position, t.rotation.normalized()}; }

int findJoint(const animation::Skeleton &skeleton, const std::string &name) {
    for (std::size_t i = 0; i < skeleton.joints.size(); ++i)
        if (skeleton.joints[i].name == name) return int(i);
    throw std::invalid_argument("the skeleton has no joint named " + name);
}

}

std::vector<Pose> Ragdoll::model(const animation::Pose &local) const {
    std::vector<Pose> out(parents_.size());
    for (int j : order_) {
        Pose p = poseOf(local[std::size_t(j)]);
        out[std::size_t(j)] = parents_[std::size_t(j)] < 0 ? p : out[std::size_t(parents_[std::size_t(j)])] * p;
    }
    return out;
}

Ragdoll::Ragdoll(World &world, const animation::Skeleton &skeleton, const animation::Pose &pose, const RagdollSettings &settings)
    : world_(&world), root_(settings.root) {
    std::size_t n = skeleton.joints.size();
    if (n == 0) throw std::invalid_argument("a ragdoll needs a skeleton with joints");
    for (const animation::Joint &j : skeleton.joints) parents_.push_back(j.parent);
    for (std::size_t i = 0; i < n; ++i) {
        int p = parents_[i];
        if (p >= int(n) || p == int(i)) throw std::invalid_argument("a skeleton joint has a parent that does not exist");
    }
    if (pose.size() == n) {
        local_ = pose;
    } else {
        for (const animation::Joint &j : skeleton.joints) local_.push_back(j.rest);
    }
    std::vector<int> depth(n, -1);
    for (std::size_t i = 0; i < n; ++i) {
        int d = 0;
        for (int p = parents_[i]; p >= 0; p = parents_[std::size_t(p)])
            if (++d > int(n)) throw std::invalid_argument("the skeleton has a cycle");
        depth[i] = d;
    }
    for (std::size_t i = 0; i < n; ++i) order_.push_back(int(i));
    std::stable_sort(order_.begin(), order_.end(), [&](int a, int b) { return depth[std::size_t(a)] < depth[std::size_t(b)]; });

    std::vector<Pose> modelPoses = model(local_);
    Pose rootPose = poseOf(root_);
    std::vector<Pose> placed(n);
    for (std::size_t i = 0; i < n; ++i) placed[i] = rootPose * modelPoses[i];
    std::vector<std::vector<int>> children(n);
    for (std::size_t i = 0; i < n; ++i)
        if (parents_[i] >= 0) children[std::size_t(parents_[i])].push_back(int(i));

    std::vector<RagdollBone> wanted = settings.bones;
    if (wanted.empty())
        for (std::size_t i = 0; i < n; ++i)
            if (!children[i].empty()) {
                RagdollBone b;
                b.joint = skeleton.joints[i].name;
                wanted.push_back(b);
            }
    boneOfJoint_.assign(n, -1);
    std::vector<std::pair<int, const RagdollBone *>> chosen;
    for (const RagdollBone &b : wanted) {
        int j = findJoint(skeleton, b.joint);
        if (boneOfJoint_[std::size_t(j)] >= 0) throw std::invalid_argument("a ragdoll names the joint " + b.joint + " twice");
        boneOfJoint_[std::size_t(j)] = 0;
        chosen.push_back({j, &b});
    }
    std::stable_sort(chosen.begin(), chosen.end(), [&](const auto &x, const auto &y) { return depth[std::size_t(x.first)] < depth[std::size_t(y.first)]; });

    Vec3 up = rootPose.rotate({0, 1, 0});
    for (const auto &[j, spec] : chosen) {
        const RagdollBone &b = *spec;
        Vec3 start = placed[std::size_t(j)].position;
        int parentJoint = parents_[std::size_t(j)];
        Vec3 incoming = parentJoint >= 0 ? start - placed[std::size_t(parentJoint)].position : up;
        Vec3 heading = direction(incoming, up);
        float radius = b.radius > 0 ? b.radius : 0.05f;
        Vec3 end = start;
        bool found = false;
        if (!b.end.empty()) {
            end = placed[std::size_t(findJoint(skeleton, b.end))].position;
            found = true;
        } else {
            float best = -INFINITY;
            for (int c : children[std::size_t(j)]) {
                Vec3 to = placed[std::size_t(c)].position - start;
                if (squared(to) < 1e-10f) continue;
                float score = dot(normalize(to), heading);
                if (score > best) {
                    best = score;
                    end = placed[std::size_t(c)].position;
                    found = true;
                }
            }
        }
        Vec3 axis = found ? direction(end - start, heading) : heading;
        float len = found ? length(end - start) : std::max(0.5f * length(incoming), 2.0f * radius);
        if (b.length > 0) len = b.length;
        if (len < 1e-4f) len = 2.0f * radius;

        BodySettings body;
        body.shape = Shape::capsule(std::max(0.5f * len - radius, 0.005f), radius);
        body.position = start + axis * (0.5f * len);
        body.rotation = fromTo({0, 1, 0}, axis);
        body.density = settings.density;
        body.mass = b.mass;
        body.friction = settings.friction;
        body.restitution = settings.restitution;
        body.linearDamping = settings.linearDamping;
        body.angularDamping = settings.angularDamping;
        body.layer = settings.layer;
        body.mask = settings.mask;
        body.continuous = settings.continuous;

        Bone bone;
        bone.skeletonJoint = j;
        bone.body = world.createBody(body);
        Pose bodyPose = world.pose(bone.body);
        bone.offset = bodyPose.inverse() * placed[std::size_t(j)];
        int up2 = parentJoint;
        while (up2 >= 0 && boneOfJoint_[std::size_t(up2)] < 0) up2 = parents_[std::size_t(up2)];
        boneOfJoint_[std::size_t(j)] = int(bones_.size());
        if (up2 >= 0) {
            bone.parent = boneOfJoint_[std::size_t(up2)];
            BodyId parentBody = bones_[std::size_t(bone.parent)].body;
            Vec3 reference = placed[std::size_t(j)].rotate({0, 0, 1});
            if (std::fabs(dot(reference, axis)) > 0.95f) reference = placed[std::size_t(j)].rotate({0, 1, 0});
            if (std::fabs(dot(reference, axis)) > 0.95f) reference = perpendicular(axis);
            Vec3 z = normalize(reference - axis * dot(reference, axis));
            Vec3 y = cross(z, axis);
            Quat frame = fromBasis(axis, y, z);
            ConeTwistJointSettings js;
            js.a = parentBody;
            js.b = bone.body;
            js.anchor = start;
            js.frame = frame;
            js.swingSpan1 = b.swingSpan1;
            js.swingSpan2 = b.swingSpan2;
            js.twistLower = b.twistLower;
            js.twistUpper = b.twistUpper;
            js.frictionTorque = settings.jointFriction;
            bone.joint = world.createJoint(js);
            bone.frameA = (world.rotation(parentBody).conjugate() * frame).normalized();
            bone.frameB = (world.rotation(bone.body).conjugate() * frame).normalized();
        }
        bones_.push_back(bone);
    }
    for (std::size_t i = 0; i < n; ++i)
        if (boneOfJoint_[i] >= 0 && bones_[std::size_t(boneOfJoint_[i])].skeletonJoint != int(i)) boneOfJoint_[i] = -1;
}

int Ragdoll::boneOf(int skeletonJoint) const {
    if (skeletonJoint < 0 || std::size_t(skeletonJoint) >= boneOfJoint_.size()) return -1;
    return boneOfJoint_[std::size_t(skeletonJoint)];
}

std::vector<BodyId> Ragdoll::bodies() const {
    std::vector<BodyId> out;
    for (const Bone &b : bones_) out.push_back(b.body);
    return out;
}

std::vector<JointId> Ragdoll::joints() const {
    std::vector<JointId> out;
    for (const Bone &b : bones_)
        if (b.joint.valid()) out.push_back(b.joint);
    return out;
}

void Ragdoll::modelTransforms(std::vector<Transform> &out) const {
    std::size_t n = parents_.size();
    std::vector<Pose> placed(n);
    Pose rootPose = poseOf(root_);
    for (int j : order_) {
        int bone = boneOfJoint_[std::size_t(j)];
        if (bone >= 0 && world_->valid(bones_[std::size_t(bone)].body)) {
            placed[std::size_t(j)] = world_->pose(bones_[std::size_t(bone)].body) * bones_[std::size_t(bone)].offset;
        } else {
            Pose p = poseOf(local_[std::size_t(j)]);
            int parent = parents_[std::size_t(j)];
            placed[std::size_t(j)] = parent < 0 ? rootPose * p : placed[std::size_t(parent)] * p;
        }
    }
    out.resize(n);
    for (std::size_t i = 0; i < n; ++i) out[i] = Transform{placed[i].position, placed[i].rotation, local_[i].scale};
}

void Ragdoll::read(animation::Pose &local) const {
    std::vector<Transform> placed;
    modelTransforms(placed);
    std::size_t n = parents_.size();
    Pose rootInverse = poseOf(root_).inverse();
    local.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        int parent = parents_[i];
        Pose here = poseOf(placed[i]);
        Pose relative = parent < 0 ? rootInverse * here : poseOf(placed[std::size_t(parent)]).inverse() * here;
        local[i] = Transform{relative.position, relative.rotation, local_[i].scale};
    }
}

void Ragdoll::drive(const animation::Pose &target, float frequency, float dampingRatio, float maxTorque) {
    if (target.size() != parents_.size()) throw std::invalid_argument("a drive pose needs one transform per skeleton joint");
    std::vector<Pose> poses = model(target);
    Quat rootRotation = poseOf(root_).rotation;
    auto bodyRotation = [&](const Bone &b) { return (rootRotation * poses[std::size_t(b.skeletonJoint)].rotation * b.offset.rotation.conjugate()).normalized(); };
    for (const Bone &b : bones_) {
        if (b.parent < 0 || !world_->valid(b.joint)) continue;
        Quat qa = bodyRotation(bones_[std::size_t(b.parent)]), qb = bodyRotation(b);
        Quat relative = ((qa * b.frameA).conjugate() * (qb * b.frameB)).normalized();
        world_->setConeTwistDrive(b.joint, true, relative, frequency, dampingRatio, maxTorque);
    }
}

void Ragdoll::relax() {
    for (const Bone &b : bones_)
        if (b.joint.valid() && world_->valid(b.joint)) world_->setConeTwistDrive(b.joint, false, {}, 0, 1, 0);
}

void Ragdoll::setVelocity(Vec3 linear, Vec3 angular) {
    for (const Bone &b : bones_) {
        if (!world_->valid(b.body)) continue;
        Vec3 r = world_->centreOfMass(b.body) - centreOfMass();
        world_->setLinearVelocity(b.body, linear + cross(angular, r));
        world_->setAngularVelocity(b.body, angular);
    }
}

void Ragdoll::applyImpulse(std::size_t bone, Vec3 impulse, Vec3 point) { world_->applyImpulseAt(bones_[bone].body, impulse, point); }

void Ragdoll::setBreakLimits(float maxForce, float maxTorque) {
    for (const Bone &b : bones_)
        if (b.joint.valid() && world_->valid(b.joint)) world_->setBreakLimits(b.joint, maxForce, maxTorque);
}

float Ragdoll::mass() const {
    float m = 0;
    for (const Bone &b : bones_)
        if (world_->valid(b.body)) m += world_->mass(b.body);
    return m;
}

Vec3 Ragdoll::centreOfMass() const {
    Vec3 sum;
    float m = 0;
    for (const Bone &b : bones_) {
        if (!world_->valid(b.body)) continue;
        float mb = world_->mass(b.body);
        sum += world_->centreOfMass(b.body) * mb;
        m += mb;
    }
    return m > 0 ? sum / m : Vec3{};
}

Vec3 Ragdoll::linearMomentum() const {
    Vec3 p;
    for (const Bone &b : bones_)
        if (world_->valid(b.body)) p += world_->linearVelocity(b.body) * world_->mass(b.body);
    return p;
}

float Ragdoll::kineticEnergy() const {
    float e = 0;
    for (const Bone &b : bones_) {
        if (!world_->valid(b.body)) continue;
        Vec3 v = world_->linearVelocity(b.body), w = world_->angularVelocity(b.body);
        Mat3 inertia = rotateTensor(world_->inertia(b.body), world_->rotation(b.body));
        e += 0.5f * world_->mass(b.body) * squared(v) + 0.5f * dot(w, inertia * w);
    }
    return e;
}

void Ragdoll::destroy() {
    for (const Bone &b : bones_)
        if (world_->valid(b.body)) world_->destroyBody(b.body);
    bones_.clear();
    std::fill(boneOfJoint_.begin(), boneOfJoint_.end(), -1);
}

}
