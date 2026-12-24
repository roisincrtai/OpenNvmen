#pragma once

#include "math.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace numen::effects {

inline constexpr int kMergerDrawRows = 64;
inline constexpr int kMergerHeaderRows = 8;
inline constexpr int kMergerGalaxyRows = 14;
inline constexpr int kMergerSampleRow = kMergerHeaderRows + 2 * kMergerGalaxyRows;
inline constexpr int kMergerPassRow = kMergerSampleRow;
inline constexpr int kMergerDiscRow = kMergerPassRow + 4;
inline constexpr int kMergerSegment = 10;
inline constexpr int kMergerBlockSteps = kMergerSegment;
inline constexpr int kMergerRings = 10;
inline constexpr int kMergerSectors = 16;
inline constexpr int kMergerCells = kMergerRings * kMergerSectors;
inline constexpr float kMergerInner = 0.4f;
inline constexpr float kMergerOuter = 5;
inline constexpr int kMergerPlaneRow = kMergerSampleRow + 3 * (kMergerSegment + 1);
inline constexpr int kMergerStepDiscRow = kMergerPlaneRow + 8;
inline constexpr int kMergerFieldRow = kMergerPlaneRow + 11;
inline constexpr int kMergerRows = kMergerFieldRow + 4 * kMergerCells;
inline constexpr int kMergerDispersions = 12;
inline constexpr int kMergerFloatsPerStar = 12;
inline constexpr float kMergerFollow = 0.95f;

struct GalaxyModel {
    Vec3 position;
    Vec3 velocity;
    Vec3 spin{0, 1, 0};
    float haloMass = 12;
    float haloRadius = 14;
    float diskMass = 1.4f;
    float diskRadius = 3.2f;
    float diskHeight = 0.35f;
    float bulgeMass = 0.45f;
    float bulgeRadius = 0.5f;
    float starScale = 3;
    float extent = 15;
    float arms = 2;
    float pitch = 0.24f;
    float armPhase = 0;
    float corotation = 3.6f;
    float armStrength = 1;
    float gasScale = 1.25f;
    float hole = 1.2f;
    float thickness = 0.3f;
    float youngThickness = 0.1f;
    float dispersion = 0.12f;
    float youngDispersion = 0.04f;
    float bulgeShare = 0.16f;
    float gasShare = 0.24f;
    float dustShare = 0;
    float dustDepth = 3;
    float dustScale = 1.4f;
    float dustHeight = 0.06f;
    float brightness = 1;
    float share = 0.6f;
};

struct MergerSetup {
    GalaxyModel first;
    GalaxyModel second;
    float gravity = 9;
    float friction = 0.1f;
    float selfGravity = 0.5f;
    float step = 1.0f / 60;
    int substeps = 4;
    float duration = 172;
    float period = 200;
    int stars = 1500000;
    std::uint32_t seed = 7;
};

struct Populations {
    int first = 0;
    int bulge = 0;
    int disk = 0;
    int gas = 0;
    int dust = 0;
};

struct MergerStar {
    Vec3 position;
    Vec3 velocity;
    int galaxy = 0;
    int population = 0;
};

struct DiscState {
    Vec3 normal{0, 1, 0};
    float coherence = 1;
};

struct CoreState {
    Vec3 position;
    Vec3 velocity;
};

MergerSetup meeting();
void aim(MergerSetup &setup, float separation, float pericentre, float binding);
float galaxyMass(const GalaxyModel &galaxy);
Vec3 galaxyField(const GalaxyModel &galaxy, Vec3 offset, float gravity);
float galaxyPotential(const GalaxyModel &galaxy, float radius, float gravity);
float circularSpeed(const GalaxyModel &galaxy, float radius, float gravity);
float bulgeDispersion(const GalaxyModel &galaxy, float radius, float gravity);
Populations populations(const MergerSetup &setup, int galaxy);
int galaxyOf(const MergerSetup &setup, int id);
int populationOf(const MergerSetup &setup, int id);
MergerStar seedStar(const MergerSetup &setup, int id, const CoreState &first, const CoreState &second);
void packGalaxy(const MergerSetup &setup, int galaxy, float *rows);
Vec3 projected(const Mat4 &viewProjection, Vec3 point);
float dustDepth(const MergerSetup &setup, int galaxy, Vec3 core, const DiscState &disc, float time, Vec3 star, Vec3 eye);

class Merger {
public:
    Merger();
    Merger(const MergerSetup &setup, int sampled);

    MergerSetup setup() const;
    void reset();
    void advanceTo(float time);
    float time() const;
    int steps() const;
    int epoch() const;
    int stars() const;
    std::size_t sampled() const;
    MergerStar sample(std::size_t i) const;
    int sampleId(std::size_t i) const;
    Vec3 core(int which) const;
    Vec3 coreVelocity(int which) const;
    float separation() const;
    float closest() const;
    float stress() const;
    std::size_t loose(float reach) const;
    float bound(int which, float reach) const;
    DiscState disc(int which) const;
    float arms(int which) const;
    float opticalDepth(Vec3 star, Vec3 eye) const;

    void grab(int which, Vec3 target);
    void release();
    int grabbed() const;
    Vec3 grabTarget() const;

    int pending() const;
    int nextBlock(float *rows);
    void drawRows(float *rows) const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

}
