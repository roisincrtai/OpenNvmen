#pragma once

#include "physics/world.hpp"

#include <array>
#include <span>
#include <vector>

namespace numen::physics {

struct SoftId {
    std::uint32_t index = 0xffffffffu;
    bool valid() const { return index != 0xffffffffu; }
    bool operator==(const SoftId &) const = default;
};

enum class SoftKind : std::uint8_t { Cloth, Rope, Volume };

struct ClothSettings {
    int columns = 20, rows = 20;
    Vec3 origin;
    Vec3 across{1, 0, 0};
    Vec3 along{0, 0, 1};
    float density = 0.25f;
    float stretchCompliance = 0;
    float shearCompliance = 1e-6f;
    float bendCompliance = 1e-3f;
    float thickness = 0.01f;
    float friction = 0.4f;
    float damping = 0.02f;
    float drag = 0.6f;
    bool selfCollision = true;
    std::vector<int> pinned;
};

struct RopeSettings {
    Vec3 start;
    Vec3 end{0, -1, 0};
    int segments = 20;
    float mass = 0.2f;
    float radius = 0.01f;
    float stretchCompliance = 0;
    float bendCompliance = 1e-2f;
    float friction = 0.5f;
    float damping = 0.02f;
    bool pinStart = true;
};

struct VolumeSettings {
    std::vector<Vec3> vertices;
    std::vector<std::array<std::uint32_t, 4>> tetrahedra;
    float density = 1000;
    float edgeCompliance = 1e-5f;
    float volumeCompliance = 0;
    float radius = 0.01f;
    float friction = 0.5f;
    float damping = 0.02f;

    static VolumeSettings block(Vec3 centre, Vec3 halfExtents, int nx, int ny, int nz);
};

struct SoftWorldSettings {
    int substeps = 16;
    Vec3 gravity{0, -9.81f, 0};
    float collisionMargin = 0.002f;
    float airDensity = 1.2f;
};

class SoftWorld {
public:
    explicit SoftWorld(World *rigid = nullptr, SoftWorldSettings settings = {});

    const SoftWorldSettings &settings() const { return settings_; }
    SoftWorldSettings &settings() { return settings_; }

    SoftId addCloth(const ClothSettings &settings);
    SoftId addRope(const RopeSettings &settings);
    SoftId addVolume(const VolumeSettings &settings);
    void remove(SoftId id);
    bool valid(SoftId id) const;
    SoftKind kind(SoftId id) const;

    std::size_t particleCount(SoftId id) const;
    std::span<const Vec3> positions(SoftId id) const;
    std::span<const Vec3> velocities(SoftId id) const;
    const std::vector<std::array<std::uint32_t, 3>> &triangles(SoftId id) const;
    float particleMass(SoftId id, int particle) const;

    void pin(SoftId id, int particle, Vec3 position);
    void unpin(SoftId id, int particle);
    void attach(SoftId id, int particle, BodyId body, float compliance = 0);
    void detach(SoftId id, int particle);
    void setVelocity(SoftId id, Vec3 velocity);
    void setWind(Vec3 wind) { wind_ = wind; }

    float mass(SoftId id) const;
    Vec3 centreOfMass(SoftId id) const;
    Vec3 linearMomentum(SoftId id) const;
    float kineticEnergy(SoftId id) const;
    float maxStretch(SoftId id) const;
    float volume(SoftId id) const;
    float restVolume(SoftId id) const;
    Bounds3 bounds(SoftId id) const;

    void step(float seconds);

private:
    struct Distance {
        std::uint32_t a, b;
        float rest, compliance;
        bool stretch;
    };
    struct Tetra {
        std::array<std::uint32_t, 4> v;
        float rest;
    };
    struct Attachment {
        std::uint32_t particle;
        BodyId body;
        Vec3 local;
        float compliance;
    };
    struct Soft {
        bool alive = false;
        SoftKind kind = SoftKind::Cloth;
        std::uint32_t first = 0, count = 0;
        std::vector<Distance> distances;
        std::vector<Tetra> tetrahedra;
        std::vector<std::array<std::uint32_t, 3>> triangles;
        float volumeCompliance = 0;
        float radius = 0.01f;
        float friction = 0.5f;
        float damping = 0;
        float drag = 0;
        bool selfCollision = false;
        int columns = 0;
    };
    struct Proxy {
        BodyId id;
        bool dynamic = false;
        bool touched = false;
        Vec3 localCentre;
        Vec3 x, previousX;
        Quat q, previousQ;
        Vec3 v, w;
        Vec3 endV, endW, midV, midW;
        float inverseMass = 0;
        Mat3 inverseInertiaLocal = Mat3::zero();
        Mat3 inverseInertia = Mat3::zero();
        Pose pose() const { return {x - q.rotate(localCentre), q}; }
    };

    SoftId addSoft(Soft soft, std::span<const Vec3> points, std::span<const float> masses);
    Soft &data(SoftId id);
    const Soft &data(SoftId id) const;
    int proxyOf(BodyId body);
    float generalised(const Proxy &p, Vec3 r, Vec3 n) const;
    void movePoint(Proxy &p, Vec3 r, Vec3 impulse);
    void solveDistances(Soft &soft, float h);
    void dampDistances(const Soft &soft);
    void solveVolumes(Soft &soft, float h);
    void solveSelf(Soft &soft);
    void solveAttachments(const std::vector<int> &owners, float h);
    void solveContacts(const Soft &soft, const std::vector<int> &candidates, const std::vector<Bounds3> &reach);
    void applyDrag(const Soft &soft, float h);

    World *rigid_;
    SoftWorldSettings settings_;
    std::vector<Soft> softs_;
    std::vector<Vec3> x_, v_, p_;
    std::vector<float> w_, mass_;
    std::vector<std::uint8_t> pinned_;
    std::vector<Vec3> pinTarget_;
    std::vector<Attachment> attachments_;
    std::vector<Proxy> proxies_;
    Vec3 wind_;
};

}
