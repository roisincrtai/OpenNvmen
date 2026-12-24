#include <metal_stdlib>
#include <metal_raytracing>
using namespace metal;
using namespace raytracing;

#define FN inline
#define INOUT(T) thread T &
#define OUT(T) thread T &
#define IMAGE texture2d<float, access::read>
#define LOAD(image, p) image.read(uint2(p))
#define FETCH(image, p) image.read(uint2(p))
#define LOADAT(image, p, h) image.read(uint2(p))
#define UPWARD(y, h) ((h) - 1 - (y))

FN uint reverseBits(uint x) { return reverse_bits(x); }

struct Scene {
    const device float4 *nodes;
    const device float4 *triangles;
    const device float4 *normals;
    const device float4 *instances;
    const device float4 *materials;
    const device float4 *lights;
    constant float4 *frame;
    const device float4 *locals;
    const device float4 *openness;
#if TRACE_HARDWARE
    instance_acceleration_structure accel;
#endif
};

FN float4 nodeAt(Scene s, int i) { return s.nodes[i]; }
FN float4 triangleAt(Scene s, int i) { return s.triangles[i]; }
FN float4 normalAt(Scene s, int i) { return s.normals[i]; }
FN float4 instanceAt(Scene s, int i) { return s.instances[i]; }
FN float4 materialAt(Scene s, int i) { return s.materials[i]; }
FN float4 lightAt(Scene s, int i) { return s.lights[i]; }
FN float4 frameAt(Scene s, int i) { return s.frame[i]; }
FN float4 localAt(Scene s, int i) { return s.locals[i]; }
FN float4 opennessAt(Scene s, int i) { return s.openness[i]; }
