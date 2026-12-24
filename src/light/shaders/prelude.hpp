#pragma once

#include <cmath>
#include <cstdint>

namespace numen::light::kernel {

using uint = std::uint32_t;

struct float2 {
    float x, y;
    float2() = default;
    explicit constexpr float2(float s) : x(s), y(s) {}
    constexpr float2(float a, float b) : x(a), y(b) {}
};

struct float3 {
    float x, y, z;
    float3() = default;
    explicit constexpr float3(float s) : x(s), y(s), z(s) {}
    constexpr float3(float a, float b, float c) : x(a), y(b), z(c) {}
};

struct float4 {
    float x, y, z, w;
    float4() = default;
    explicit constexpr float4(float s) : x(s), y(s), z(s), w(s) {}
    constexpr float4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
    constexpr float4(float3 v, float d) : x(v.x), y(v.y), z(v.z), w(d) {}
};

struct int2 {
    int x, y;
    int2() = default;
    constexpr int2(int a, int b) : x(a), y(b) {}
};

constexpr float2 operator+(float2 a, float2 b) { return {a.x + b.x, a.y + b.y}; }
constexpr float2 operator-(float2 a, float2 b) { return {a.x - b.x, a.y - b.y}; }
constexpr float2 operator*(float2 a, float s) { return {a.x * s, a.y * s}; }
constexpr float2 operator*(float2 a, float2 b) { return {a.x * b.x, a.y * b.y}; }

constexpr float3 operator+(float3 a, float3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr float3 operator-(float3 a, float3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr float3 operator*(float3 a, float3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
constexpr float3 operator/(float3 a, float3 b) { return {a.x / b.x, a.y / b.y, a.z / b.z}; }
constexpr float3 operator*(float3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
constexpr float3 operator*(float s, float3 a) { return {a.x * s, a.y * s, a.z * s}; }
constexpr float3 operator/(float3 a, float s) { return {a.x / s, a.y / s, a.z / s}; }
constexpr float3 operator-(float3 a) { return {-a.x, -a.y, -a.z}; }
constexpr float3 &operator+=(float3 &a, float3 b) { return a = a + b; }
constexpr float3 &operator-=(float3 &a, float3 b) { return a = a - b; }
constexpr float3 &operator*=(float3 &a, float3 b) { return a = a * b; }
constexpr float3 &operator*=(float3 &a, float s) { return a = a * s; }
constexpr float3 &operator/=(float3 &a, float s) { return a = a / s; }

constexpr float4 operator+(float4 a, float4 b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
constexpr float4 operator-(float4 a, float4 b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
constexpr float4 operator*(float4 a, float s) { return {a.x * s, a.y * s, a.z * s, a.w * s}; }
constexpr float4 operator/(float4 a, float s) { return {a.x / s, a.y / s, a.z / s, a.w / s}; }
constexpr float4 &operator+=(float4 &a, float4 b) { return a = a + b; }

inline float abs(float x) { return std::fabs(x); }
inline int abs(int x) { return x < 0 ? -x : x; }
inline float min(float a, float b) { return a < b ? a : b; }
inline float max(float a, float b) { return a > b ? a : b; }
inline int min(int a, int b) { return a < b ? a : b; }
inline int max(int a, int b) { return a > b ? a : b; }
inline float clamp(float x, float a, float b) { return min(max(x, a), b); }
inline int clamp(int x, int a, int b) { return min(max(x, a), b); }
inline float sqrt(float x) { return std::sqrt(x); }
inline float pow(float x, float y) { return std::pow(x, y); }
inline float exp(float x) { return std::exp(x); }
inline float log(float x) { return std::log(x); }
inline float sin(float x) { return std::sin(x); }
inline float cos(float x) { return std::cos(x); }
inline float tan(float x) { return std::tan(x); }
inline float acos(float x) { return std::acos(x); }
inline float atan2(float y, float x) { return std::atan2(y, x); }
inline float floor(float x) { return std::floor(x); }
inline float fract(float x) { return x - std::floor(x); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline float3 abs(float3 v) { return {abs(v.x), abs(v.y), abs(v.z)}; }
inline float3 min(float3 a, float3 b) { return {min(a.x, b.x), min(a.y, b.y), min(a.z, b.z)}; }
inline float3 max(float3 a, float3 b) { return {max(a.x, b.x), max(a.y, b.y), max(a.z, b.z)}; }
inline float3 sqrt(float3 v) { return {sqrt(v.x), sqrt(v.y), sqrt(v.z)}; }
constexpr float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr float dot(float2 a, float2 b) { return a.x * b.x + a.y * b.y; }
constexpr float3 cross(float3 a, float3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(float3 v) { return sqrt(dot(v, v)); }
inline float length(float2 v) { return sqrt(dot(v, v)); }
inline float3 normalize(float3 v) { return v / length(v); }

inline uint reverseBits(uint x) {
    x = ((x >> 1u) & 0x55555555u) | ((x & 0x55555555u) << 1u);
    x = ((x >> 2u) & 0x33333333u) | ((x & 0x33333333u) << 2u);
    x = ((x >> 4u) & 0x0f0f0f0fu) | ((x & 0x0f0f0f0fu) << 4u);
    x = ((x >> 8u) & 0x00ff00ffu) | ((x & 0x00ff00ffu) << 8u);
    return (x >> 16u) | (x << 16u);
}

struct Scene {
    const float4 *nodes;
    const float4 *triangles;
    const float4 *normals;
    const float4 *instances;
    const float4 *materials;
    const float4 *lights;
    const float4 *frame;
    const float4 *locals;
    const float4 *openness;
};

inline float4 nodeAt(Scene s, int i) { return s.nodes[i]; }
inline float4 triangleAt(Scene s, int i) { return s.triangles[i]; }
inline float4 normalAt(Scene s, int i) { return s.normals[i]; }
inline float4 instanceAt(Scene s, int i) { return s.instances[i]; }
inline float4 materialAt(Scene s, int i) { return s.materials[i]; }
inline float4 lightAt(Scene s, int i) { return s.lights[i]; }
inline float4 frameAt(Scene s, int i) { return s.frame[i]; }
inline float4 localAt(Scene s, int i) { return s.locals[i]; }
inline float4 opennessAt(Scene s, int i) { return s.openness[i]; }

struct Image {
    const float4 *data;
    int width;
    int height;
};

inline float4 load(const Image &image, int2 p) { return image.data[p.y * image.width + p.x]; }

extern thread_local std::uint64_t rayCount;

}

#define FN inline
#define INOUT(T) T &
#define OUT(T) T &
#define IMAGE const Image &
#define LOAD(image, p) load(image, p)
#define FETCH(image, p) load(image, p)
#define LOADAT(image, p, h) load(image, p)
#define UPWARD(y, h) ((h) - 1 - (y))
#define ARRAY_INIT
