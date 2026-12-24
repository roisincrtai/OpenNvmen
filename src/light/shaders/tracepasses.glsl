#if FRAGMENT
uniform samplerCube environmentCube;

vec3 environmentAt(Scene s, vec3 d, float lod, float scale) {
    if (frameAt(s, F_LOCALS).y > 0.5) return textureLod(environmentCube, d, lod).xyz * scale;
    return skyRadiance(s, d);
}

float diffuseLod(Scene s) { return max(frameAt(s, F_LOCALS).z - 1.0, 0.0) * 0.6; }

#if PASS == 11
in vec3 worldPosition;
in vec3 previousPosition;
in vec3 worldNormal;
in vec3 vertexTint;
flat in float materialIndex;
layout(location = 0) out vec4 guideOut;
void main() {
    vec3 camera = frame[F_CAMERA_POSITION].xyz;
    vec3 n = normalizeOr(worldNormal, vec3(0.0, 1.0, 0.0));
    vec3 view = worldPosition - camera;
    if (dot(n, view) > 0.0) n = -n;
    guideOut = vec4(n, length(view));
}
#endif

#if PASS == 12
uniform sampler2D g0;
uniform sampler2D g1;
uniform sampler2D g3;
uniform sampler2D probes;
layout(location = 0) out vec4 shadeOut;
layout(location = 1) out vec4 indirectOut;
layout(location = 2) out vec4 reflectionOut;
layout(location = 3) out vec4 weightsOut;
void main() {
    Scene s;
    s.unused = 0;
    int2 pixel = pixelHere();
    Guide g;
    g.position = LOAD(g0, pixel);
    g.normal = LOAD(g1, pixel);
    g.motion = vec4(0.0);
    g.modulation = LOAD(g3, pixel);
    uint index = uint(frame[F_SAMPLING].x) + uint(frame[F_PROGRESS].z);
    Traced t = tracePixel(s, g, pixel, index, probes);
    vec3 indirect = t.indirect.xyz;
    if (t.indirectMiss.w > 0.0) indirect += environmentAt(s, t.indirectMiss.xyz, diffuseLod(s), frame[F_TRACE_SHAPE].w) * t.indirectMiss.w;
    vec3 reflection = t.reflection.xyz;
    if (t.reflectionMiss.w > 0.0) {
        float lod = t.weights.y * 0.5 * max(frame[F_LOCALS].z - 1.0, 0.0);
        reflection += environmentAt(s, t.reflectionMiss.xyz, lod, 1.0) * t.reflectionMiss.w;
    }
    shadeOut = t.shade;
    indirectOut = vec4(min(indirect, vec3(64.0)), t.indirect.w);
    reflectionOut = vec4(min(reflection, vec3(256.0)), t.reflection.w);
    weightsOut = t.weights;
}
#endif

#if PASS == 13
uniform sampler2D probes;
layout(location = 0) out vec4 raysOut;
void main() {
    Scene s;
    s.unused = 0;
    ivec2 p = ivec2(gl_FragCoord.xy);
    ProbeRay r = traceProbe(s, probes, p.y, p.x);
    vec3 l = r.radiance.xyz;
    if (r.miss.w > 0.0) l += environmentAt(s, r.miss.xyz, diffuseLod(s), frame[F_TRACE_SHAPE].w) * r.miss.w;
    raysOut = vec4(min(l, vec3(64.0)), r.radiance.w);
}
#endif

#if PASS == 14
uniform sampler2D rays;
uniform sampler2D previous;
layout(location = 0) out vec4 probeOut;
void main() {
    Scene s;
    s.unused = 0;
    ivec2 p = ivec2(gl_FragCoord.xy);
    probeOut = updateProbe(s, rays, previous, p.y, p.x);
}
#endif

#if PASS == 16
uniform sampler2D shade;
uniform sampler2D indirect;
uniform sampler2D reflection;
uniform sampler2D g0;
uniform sampler2D g1;
layout(location = 0) out vec4 shadeOut;
layout(location = 1) out vec4 indirectOut;
layout(location = 2) out vec4 reflectionOut;
void main() {
    int2 pixel = pixelHere();
    int2 size = int2(int(frame[F_CAMERA_RIGHT].w), int(frame[F_CAMERA_UP].w));
    Filled f = fillSkipped(shade, indirect, reflection, g0, g1, pixel, size);
    shadeOut = f.shade;
    indirectOut = f.indirect;
    reflectionOut = f.reflection;
}
#endif

#if PASS == 15
uniform sampler2D guideFull;
uniform sampler2D g0;
uniform sampler2D g1;
uniform sampler2D shade;
uniform sampler2D indirect;
uniform sampler2D reflection;
uniform sampler2D weights;
uniform ivec2 fullSize;
layout(location = 0) out vec4 shadeOut;
layout(location = 1) out vec4 indirectOut;
layout(location = 2) out vec4 reflectionOut;
void main() {
    int2 low = int2(int(frame[F_CAMERA_RIGHT].w), int(frame[F_CAMERA_UP].w));
    int2 p = int2(int(gl_FragCoord.x), fullSize.y - 1 - int(gl_FragCoord.y));
    Resolved r = resolvePixel(guideFull, p, fullSize, low, g0, g1, shade, indirect, reflection, weights, frame[F_TRACE]);
    shadeOut = r.shade;
    indirectOut = r.indirect;
    reflectionOut = r.reflection;
}
#endif
#endif
