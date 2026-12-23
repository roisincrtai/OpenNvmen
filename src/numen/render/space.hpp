#pragma once

#include "camera.hpp"
#include "light.hpp"
#include "look.hpp"
#include "mesh.hpp"

#include <cstdint>
#include <vector>

namespace numen::render {

inline constexpr int kSpaceFloats = 64;
inline constexpr int kMaxBloomLevels = 6;
inline constexpr int kSkyBakeSize = 512;

using Path = std::vector<Vec3>;

struct Starfield {
    float density = 1;
    float brightness = 1;
    float seed = 0;
    Vec3 band{0.2f, 0.95f, 0.1f};
    float bandStrength = 0.6f;
};

struct Nebula {
    Vec3 inner{0.30f, 0.08f, 0.22f};
    Vec3 outer{0.05f, 0.12f, 0.30f};
    Vec3 dust{0.02f, 0.015f, 0.01f};
    float density = 0.5f;
    float scale = 1.6f;
    float seed = 0;
    float brightness = 0.08f;
};

struct Starlight {
    bool point = false;
    Vec3 position;
    Vec3 colour{1, 0.95f, 0.88f};
    float intensity = 4;
    float discRadius = 0;
    float discBrightness = 40;
};

struct Bloom {
    bool enabled = false;
    float threshold = 1.2f;
    float knee = 0.6f;
    float strength = 0.12f;
    int levels = 5;
};

struct Flare {
    float strength = 0;
    float streak = 0.6f;
    float ghosts = 1;
    float threshold = 1.5f;
};

struct Space {
    bool enabled = false;
    Vec3 ambient{0.006f, 0.007f, 0.01f};
    Starfield stars;
    Nebula nebula;
    Starlight light;
    Bloom bloom;
    Flare flare;
};

struct FlareSource {
    Vec2 ndc;
    float facing = 0;
};

struct Extent {
    int width = 1;
    int height = 1;
};

Vec3 lightDirection(const Space &space, const Sun &sun, Vec3 at);
Vec3 lightRadiance(const Space &space);
FlareSource flareSource(const Space &space, const Sun &sun, const Camera &camera, float aspect);
int bloomLevels(const Bloom &bloom, int width, int height);
Extent bloomExtent(int width, int height, int level);
float bloomResponse(const Bloom &bloom, float brightness);
void packSpace(const Space &space, const Sun &sun, const Camera &camera, int width, int height, float *out);

MeshData icosphere(float radius, int subdivisions, Vec3 albedo, float roughness);
MeshData rock(float radius, int subdivisions, std::uint32_t seed, float bumpiness, Vec3 albedo, float roughness);
MeshData annulus(float inner, float outer, int segments, Vec3 albedo);
MeshData torus(float major, float minor, int segments, int sides, Vec3 albedo, float roughness);
MeshData gear(float outer, float inner, float thickness, int teeth, Vec3 albedo, float roughness);
MeshData tube(const std::vector<Vec3> &points, float radius, int sides, Vec3 albedo, float roughness);
MeshData arc(Vec3 from, Vec3 to, Vec3 lift, int steps, float radius, int sides, Vec3 albedo);
MeshData cap(float radius, Vec3 pole, float angle, int rings, int segments, Vec3 albedo, float roughness);
MeshData billboard(float size, Vec3 colour);
MeshData sprites(int count, std::uint32_t seed, float size, Vec3 colour);
void addBillboard(MeshData &mesh, Vec3 centre, float size, Vec3 colour, float phase);
void addStreak(MeshData &mesh, Vec3 from, Vec3 to, float width, Vec3 colour, float strength);
void addRibbon(MeshData &mesh, const std::vector<Vec3> &points, float width, Vec3 colour, float strength);
void clearMesh(MeshData &mesh);

}
