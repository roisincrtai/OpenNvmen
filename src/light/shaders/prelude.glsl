#define float2 vec2
#define float3 vec3
#define float4 vec4
#define int2 ivec2
#define FN
#define INOUT(T) inout T
#define OUT(T) out T
#define IMAGE sampler2D
#define LOAD(image, p) texelFetch(image, ivec2((p).x, int(frame[3].w) - 1 - (p).y), 0)
#define FETCH(image, p) texelFetch(image, ivec2(p), 0)
#define LOADAT(image, p, h) texelFetch(image, ivec2((p).x, (h) - 1 - (p).y), 0)
#define UPWARD(y, h) (y)
#define atan2 atan
#define TEXTURE_WIDTH 4096

uniform vec4 frame[48];
uniform sampler2D nodeTexture;
uniform sampler2D triangleTexture;
uniform sampler2D normalTexture;
uniform sampler2D instanceTexture;
uniform sampler2D materialTexture;
uniform sampler2D lightTexture;
uniform sampler2D localTexture;
uniform sampler2D opennessTexture;

uint reverseBits(uint x) { return bitfieldReverse(x); }

struct Scene {
    int unused;
};

vec4 fetchTexel(sampler2D t, int i) { return texelFetch(t, ivec2(i & (TEXTURE_WIDTH - 1), i >> 12), 0); }
vec4 nodeAt(Scene s, int i) { return fetchTexel(nodeTexture, i); }
vec4 triangleAt(Scene s, int i) { return fetchTexel(triangleTexture, i); }
vec4 normalAt(Scene s, int i) { return fetchTexel(normalTexture, i); }
vec4 instanceAt(Scene s, int i) { return fetchTexel(instanceTexture, i); }
vec4 materialAt(Scene s, int i) { return fetchTexel(materialTexture, i); }
vec4 lightAt(Scene s, int i) { return fetchTexel(lightTexture, i); }
vec4 frameAt(Scene s, int i) { return frame[i]; }
vec4 localAt(Scene s, int i) { return fetchTexel(localTexture, i); }
vec4 opennessAt(Scene s, int i) { return fetchTexel(opennessTexture, i); }
