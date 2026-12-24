#pragma once

#include "math.hpp"

#include <cstdint>

namespace numen::effects {

inline constexpr int kEmitterFloats = 64;

enum class Blend { Additive, Alpha };
enum class Shape { Point, Sphere, Disc, Box, Line };

struct Emitter {
    std::uint32_t seed = 1;
    int count = 1000;
    float lifetime = 2;
    float lifetimeSpread = 0.3f;
    float start = 0;
    float startSpread = 0;
    float stop = 1e9f;
    bool once = false;
    Shape shape = Shape::Point;
    Vec3 origin;
    Vec3 extent{1, 1, 1};
    Vec3 direction{0, 1, 0};
    float spread = 0.3f;
    bool rim = false;
    Vec3 originVelocity;
    Vec3 originGravity;
    float speed = 10;
    float speedSpread = 0.3f;
    Vec3 gravity{0, -9.81f, 0};
    float drag = 0;
    Vec3 wind;
    float turbulence = 0;
    float turbulenceRate = 1;
    float sizeStart = 1;
    float sizeEnd = 1;
    float sizeSpread = 0.3f;
    Vec4 colourStart{1, 1, 1, 1};
    Vec4 colourEnd{1, 1, 1, 0};
    float brightness = 1;
    float fadeIn = 0.1f;
    float stretch = 0;
    float flicker = 0;
    float floor = -1e9f;
    bool lit = false;
    Vec3 wrap;
    Vec3 centre;
    Blend blend = Blend::Additive;
};

struct Particle {
    bool alive = false;
    Vec3 position;
    Vec3 velocity;
    float age = 0;
    float size = 0;
    Vec4 colour;
};

std::uint32_t mix(std::uint32_t value);
float random(std::uint32_t seed, std::uint32_t slot, std::uint32_t cycle, std::uint32_t channel);

Vec3 travel(Vec3 velocity, Vec3 acceleration, Vec3 wind, float drag, float seconds);
Vec3 speedAfter(Vec3 velocity, Vec3 acceleration, Vec3 wind, float drag, float seconds);

Vec3 wrapped(const Emitter &emitter, Vec3 position);
Particle particle(const Emitter &emitter, int slot, float time);
int alive(const Emitter &emitter, float time);
Bounds3 reach(const Emitter &emitter);
float rate(const Emitter &emitter);
void pack(const Emitter &emitter, float *out);

}

#include <vector>

namespace numen::effects {

inline constexpr int kSystemRows = 96;
inline constexpr int kParticleFloats = 16;
inline constexpr int kKeyFloats = 4;
inline constexpr int kMaxFields = 6;
inline constexpr int kMaxColliders = 8;
inline constexpr int kMaxLights = 4;
inline constexpr int kColourKeys = 4;
inline constexpr int kPassRow = 86;

enum class FieldKind { Attractor, Vortex, Noise, Wind, Drag };

struct ForceField {
    FieldKind kind = FieldKind::Attractor;
    Vec3 position;
    Vec3 axis{0, 1, 0};
    Vec3 extent{1e9f, 1e9f, 1e9f};
    float strength = 1;
    float radius = 1e9f;
    float falloff = 2;
    float scale = 1;
    float rate = 0;
};

enum class ColliderKind { Plane, Sphere, Box, InsideSphere, InsideBox };

struct Collider {
    ColliderKind kind = ColliderKind::Plane;
    Vec3 position;
    Vec3 normal{0, 1, 0};
    Vec3 extent{1, 1, 1};
    float radius = 1;
};

struct Response {
    float bounce = 0.3f;
    float friction = 0.1f;
    float stick = 0;
    bool kill = false;
};

enum class Trigger { None, Death, Collision };

struct SubEmitter {
    Trigger trigger = Trigger::None;
    int parent = -1;
    int perParent = 4;
    float inherit = 0.3f;
    bool align = true;
};

enum class Interaction { None, Fluid, Gravity, Flock };

struct FluidSettings {
    float radius = 0.1f;
    float density = 1000;
    int iterations = 3;
    float relaxation = 100;
    float mass = 0;
    float viscosity = 0.02f;
    float tension = 0.1f;
    float maxSpeed = 12;
    bool surface = false;
    Vec3 absorption{1.6f, 0.45f, 0.22f};
    Vec3 tint{0.02f, 0.06f, 0.07f};
    float refraction = 0.04f;
    float smoothing = 1;
};

struct GravitySettings {
    float constant = 1;
    float softening = 0.05f;
    float mass = 1;
};

struct FlockSettings {
    float radius = 2;
    float spacing = 0.7f;
    float separation = 2;
    float alignment = 1;
    float cohesion = 0.6f;
    float minSpeed = 2;
    float maxSpeed = 6;
    Vec3 home;
    float homeRadius = 20;
    float homing = 2;
};

enum class Sprite { Round, Smoke, Spark, Droplet, Dust };

struct PointLight {
    Vec3 position;
    Vec3 colour{1, 1, 1};
    float intensity = 10;
    float range = 10;
};

enum class SolidKind { Sphere, Box, Capsule, Torus, Cylinder };

struct Solid {
    SolidKind kind = SolidKind::Sphere;
    Vec3 centre;
    Vec3 size{1, 1, 1};
    float radius = 0;
    bool carve = false;
};

float distance(const Solid &solid, Vec3 p);

struct DistanceGrid {
    Vec3 lower;
    float voxel = 0.1f;
    int resolution = 0;
    std::vector<float> values;

    int items() const { return resolution * resolution * resolution; }
    float at(int x, int y, int z) const;
    float sample(Vec3 p) const;
    Vec3 gradient(Vec3 p) const;
    void pack(float *out) const;
};

DistanceGrid bake(const std::vector<Solid> &solids, Vec3 lower, Vec3 upper, int resolution, float smoothing);

struct System {
    Emitter source;
    int capacity = 4096;
    float rate = -1;
    float radius = 0;
    std::vector<ForceField> fields;
    std::vector<Collider> colliders;
    Response response;
    bool depthCollision = false;
    float depthThickness = 0.5f;
    SubEmitter sub;
    DistanceGrid grid;
    Interaction interaction = Interaction::None;
    FluidSettings fluid;
    GravitySettings gravity;
    FlockSettings flock;
    Sprite sprite = Sprite::Round;
    bool sorted = false;
    float soft = 0;
    float shadow = 0;
    float shutter = 0;
    float rotation = 0;
    float spin = 0;
    float spinSpread = 0;
    float cellSize = 0;
    int table = 0;
    std::vector<Vec4> colours;
    std::vector<float> colourTimes;
    std::vector<float> sizes;
    std::vector<float> sizeTimes;
    std::vector<PointLight> lights;

    System() = default;
    explicit System(const Emitter &emitter) : source(emitter) {}

    void addField(const ForceField &field) { fields.push_back(field); }
    void addCollider(const Collider &collider) { colliders.push_back(collider); }
    void addLight(const PointLight &light) { lights.push_back(light); }
    void addColour(float time, Vec4 colour) {
        colourTimes.push_back(time);
        colours.push_back(colour);
    }
    void addSize(float time, float size) {
        sizeTimes.push_back(time);
        sizes.push_back(size);
    }
};

struct Spawn {
    int first = 0;
    int count = 0;
    std::uint32_t seedBase = 0;
};

struct Schedule {
    double carry = 0;
    std::uint64_t spawned = 0;
    std::uint32_t step = 0;
    int burst = 0;
    double time = 0;
    Vec3 previous;
    bool started = false;
};

int powerOfTwo(int value);
int keysFor(const System &system);
int tableFor(const System &system);
float cellFor(const System &system);
float massFor(const System &system);
float spawnRate(const System &system);
bool needsGrid(const System &system);
int sortPasses(int keys);

Spawn advance(Schedule &schedule, const System &system, float dt);
void packSystem(const System &system, const Schedule &schedule, const Spawn &spawn, float dt, float *out);
void setPass(float *out, float j, float k, float parity);

Vec4 colourAt(const System &system, float u);
float sizeAt(const System &system, float u);
std::uint32_t cellHash(const System &system, Vec3 p);
Vec3 curlNoise(Vec3 p);
Vec3 fieldAcceleration(const ForceField &field, Vec3 p, Vec3 v, float time);
float kernelDensity(float r, float h);
float kernelSlope(float r, float h);

struct Item {
    Vec4 a, b, c, d;
};

class Simulation {
public:
    Simulation() = default;
    explicit Simulation(const std::vector<System> &systems);

    void step(float dt);
    void burst(int system, int count) { schedules[static_cast<std::size_t>(system)].burst += count; }
    int systemCount() const { return static_cast<int>(systems.size()); }
    System &system(int i) { return systems[static_cast<std::size_t>(i)]; }
    const std::vector<Item> &items(int system) const { return states[static_cast<std::size_t>(system)]; }
    std::vector<Item> &items(int system) { return states[static_cast<std::size_t>(system)]; }
    int alive(int system) const;
    std::vector<int> drawOrder(int system) const;
    float time() const { return clock; }

    Vec3 eye{0, 0, 10};
    Vec3 sun{0, 1, 0};
    std::vector<Collider> scene;

private:
    std::vector<System> systems;
    std::vector<Schedule> schedules;
    std::vector<std::vector<Item>> states;
    std::vector<std::vector<Vec4>> sortedKeys;
    std::vector<std::vector<Vec4>> cells;
    std::vector<std::vector<Item>> gathered;
    std::vector<std::vector<Vec4>> depthKeys;
    float clock = 0;

    void update(int index, const Spawn &spawn, float dt, bool predict, bool move);
    void buildGrid(int index);
    void fluid(int index, float dt);
    void gravityStep(int index, float dt);
    void flockStep(int index, float dt);
    void shadowStep(int index);
    void sortDepth(int index);
};

std::vector<Vec4> bitonic(std::vector<Vec4> keys);
bool keyLess(Vec4 a, Vec4 b);
Vec4 bitonicPick(Vec4 mine, Vec4 other, int i, int j, int k);

}
