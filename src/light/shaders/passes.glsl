#if VERTEX
#if PASS == 17
uniform int instanceIndex;
void main() {
    int base = instanceIndex * INSTANCE_TEXELS;
    vec3 w = transformPoint(fetchTexel(instanceTexture, base), fetchTexel(instanceTexture, base + 1), fetchTexel(instanceTexture, base + 2),
                            fetchTexel(triangleTexture, gl_VertexID).xyz);
    vec4 r0 = frame[F_SUN_SHADOW];
    vec4 r1 = frame[F_SUN_SHADOW + 1];
    vec4 r2 = frame[F_SUN_SHADOW + 2];
    gl_Position = vec4(dot(r0.xyz, w) + r0.w, dot(r1.xyz, w) + r1.w, 2.0 * (dot(r2.xyz, w) + r2.w) - 1.0, 1.0);
}
#elif PASS == 10 || PASS == 11
uniform int instanceIndex;
out vec3 worldPosition;
out vec3 previousPosition;
out vec3 worldNormal;
out vec3 vertexTint;
out float vertexOpen;
flat out float materialIndex;
void main() {
    int base = instanceIndex * INSTANCE_TEXELS;
    int vid = gl_VertexID;
    vec4 p = fetchTexel(triangleTexture, vid);
    vec4 n4 = fetchTexel(normalTexture, vid);
    vec3 n = n4.xyz;
    vertexTint = unpackTint(n4.w);
    vertexOpen = fetchTexel(opennessTexture, vid / 3)[vid % 3];
    vec3 w = transformPoint(fetchTexel(instanceTexture, base), fetchTexel(instanceTexture, base + 1), fetchTexel(instanceTexture, base + 2), p.xyz);
    worldPosition = w;
    previousPosition = transformPoint(fetchTexel(instanceTexture, base + 6), fetchTexel(instanceTexture, base + 7), fetchTexel(instanceTexture, base + 8), p.xyz);
    worldNormal = transformNormal(fetchTexel(instanceTexture, base + 3), fetchTexel(instanceTexture, base + 4), fetchTexel(instanceTexture, base + 5), n);
    materialIndex = fetchTexel(triangleTexture, (vid / 3) * 3).w;
    vec4 r0 = frame[F_VIEW_PROJECTION];
    vec4 r1 = frame[F_VIEW_PROJECTION + 1];
    vec4 r2 = frame[F_VIEW_PROJECTION + 2];
    vec4 r3 = frame[F_VIEW_PROJECTION + 3];
    gl_Position = vec4(dot(r0.xyz, w) + r0.w, dot(r1.xyz, w) + r1.w, dot(r2.xyz, w) + r2.w, dot(r3.xyz, w) + r3.w);
}
#else
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
#endif
#endif

#if FRAGMENT
int2 pixelHere() { return int2(int(gl_FragCoord.x), int(frame[F_CAMERA_UP].w) - 1 - int(gl_FragCoord.y)); }

#if PASS == 0
uniform sampler2D accumulated;
layout(location = 0) out vec4 accumulating;
layout(location = 1) out vec4 beautyOut;
layout(location = 2) out vec4 g0Out;
layout(location = 3) out vec4 g1Out;
layout(location = 4) out vec4 g2Out;
layout(location = 5) out vec4 g3Out;
void main() {
    Scene s;
    s.unused = 0;
    int2 pixel = pixelHere();
    uint index = uint(frame[F_SAMPLING].x);
    Guide g = primaryGuide(s, pixel, true);
    g0Out = g.position;
    g1Out = g.normal;
    g2Out = g.motion;
    g3Out = g.modulation;
    vec3 l = pathPixel(s, pixel, index);
    vec3 sum = index == 0u ? l : LOAD(accumulated, pixel).xyz + l;
    accumulating = vec4(sum, 1.0);
    beautyOut = vec4(sum / float(index + 1u), 1.0);
}
#endif

#if PASS == 17
layout(location = 0) out vec4 depthOut;
void main() { depthOut = vec4(gl_FragCoord.z, 0.0, 0.0, 1.0); }
#endif

#if PASS == 1 || PASS == 2
uniform sampler2D g0;
uniform sampler2D g1;
uniform sampler2D g2;
uniform sampler2D g3;
#if PASS == 2
uniform sampler2D sunMap;
#endif
layout(location = 0) out vec4 beautyOut;
void main() {
    Scene s;
    s.unused = 0;
    int2 pixel = pixelHere();
    Guide g;
    g.position = LOAD(g0, pixel);
    g.normal = LOAD(g1, pixel);
    g.motion = LOAD(g2, pixel);
    g.modulation = LOAD(g3, pixel);
#if PASS == 1
    uint index = uint(frame[F_SAMPLING].x) + uint(frame[F_PROGRESS].z);
    beautyOut = vec4(hybridPixel(s, g, pixel, index), 1.0);
#else
    float lit = g.position.w < 0.0 ? 1.0 : sunMapVisibility(sunMap, s, g.position.xyz, g.normal.xyz);
    beautyOut = vec4(rasterPixel(s, g, pixel, lit), 1.0);
#endif
}
#endif

#if PASS == 3
layout(location = 0) out vec4 g0Out;
layout(location = 1) out vec4 g1Out;
layout(location = 2) out vec4 g2Out;
layout(location = 3) out vec4 g3Out;
void main() {
    Scene s;
    s.unused = 0;
    Guide g = primaryGuide(s, pixelHere(), false);
    g0Out = g.position;
    g1Out = g.normal;
    g2Out = g.motion;
    g3Out = g.modulation;
}
#endif

#if PASS == 4
uniform sampler2D beauty;
uniform sampler2D g0;
uniform sampler2D g1;
uniform sampler2D g2;
uniform sampler2D g3;
uniform sampler2D pg0;
uniform sampler2D pg1;
uniform sampler2D history;
uniform sampler2D historyMoments;
uniform vec4 control;
layout(location = 0) out vec4 colourOut;
layout(location = 1) out vec4 momentsOut;
void main() {
    int2 size = int2(int(frame[F_CAMERA_RIGHT].w), int(frame[F_CAMERA_UP].w));
    Temporal t = temporalPass(beauty, g0, g1, g2, g3, pg0, pg1, history, historyMoments, pixelHere(), size, control.x > 0.5, control.y);
    colourOut = t.colour;
    momentsOut = t.moments;
}
#endif

#if PASS == 5
uniform sampler2D colour;
uniform sampler2D moments;
uniform sampler2D g0;
uniform sampler2D g1;
layout(location = 0) out vec4 result;
void main() {
    int2 size = int2(int(frame[F_CAMERA_RIGHT].w), int(frame[F_CAMERA_UP].w));
    result = variancePass(colour, moments, g0, g1, pixelHere(), size);
}
#endif

#if PASS == 6
uniform sampler2D colour;
uniform sampler2D g0;
uniform sampler2D g1;
uniform sampler2D temporal;
uniform int spacing;
layout(location = 0) out vec4 result;
layout(location = 1) out vec4 historyOut;
void main() {
    int2 size = int2(int(frame[F_CAMERA_RIGHT].w), int(frame[F_CAMERA_UP].w));
    int2 p = pixelHere();
    vec4 r = atrousPass(colour, g0, g1, p, size, spacing);
    result = r;
    historyOut = vec4(r.xyz, LOAD(temporal, p).w);
}
#endif

#if PASS == 7
uniform sampler2D filtered;
uniform sampler2D beauty;
uniform sampler2D g3;
uniform int denoised;
layout(location = 0) out vec4 linearOut;
layout(location = 1) out vec4 displayOut;
void main() {
    int2 p = pixelHere();
    vec3 hdr = denoised != 0 ? LOAD(filtered, p).xyz * max(LOAD(g3, p).xyz, vec3(1.0e-3)) : LOAD(beauty, p).xyz;
    linearOut = vec4(hdr, 1.0);
    displayOut = displayColour(hdr, frame[F_CONTROL].x);
}
#endif

#if PASS == 8
uniform sampler2D rayOrigins;
uniform sampler2D rayDirections;
uniform int rayWidth;
layout(location = 0) out vec4 hitOut;
layout(location = 1) out vec4 baryOut;
void main() {
    Scene s;
    s.unused = 0;
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 o = texelFetch(rayOrigins, p, 0);
    vec4 d = texelFetch(rayDirections, p, 0);
    if (d.w > 0.5) {
        bool blocked = traceAny(s, o.xyz, d.xyz, o.w);
        hitOut = vec4(blocked ? 1.0 : 0.0, blocked ? 0.0 : -1.0, -1.0, 0.0);
        baryOut = vec4(0.0);
    } else {
        Hit h = traceClosest(s, o.xyz, d.xyz, o.w);
        hitOut = vec4(h.t, float(h.triangle), float(h.instance), 0.0);
        baryOut = vec4(h.u, h.v, 0.0, 0.0);
    }
}
#endif

#if PASS == 9
uniform sampler2D image;
uniform vec2 viewport;
out vec4 colourOut;
void main() { colourOut = texture(image, gl_FragCoord.xy / viewport); }
#endif

#if PASS == 10
in vec3 worldPosition;
in vec3 previousPosition;
in vec3 worldNormal;
in vec3 vertexTint;
in float vertexOpen;
flat in float materialIndex;
layout(location = 0) out vec4 g0Out;
layout(location = 1) out vec4 g1Out;
layout(location = 2) out vec4 g2Out;
layout(location = 3) out vec4 g3Out;
void main() {
    vec3 camera = frame[F_CAMERA_POSITION].xyz;
    vec3 n = normalizeOr(worldNormal, vec3(0.0, 1.0, 0.0));
    vec3 view = worldPosition - camera;
    if (dot(n, view) > 0.0) n = -n;
    int m = int(materialIndex + 0.5);
    Surface surface;
    surface.colour = fetchTexel(materialTexture, m * MATERIAL_TEXELS).xyz;
    g0Out = vec4(worldPosition, length(view));
    g1Out = vec4(n, float(m));
    vec4 r0 = frame[F_PREVIOUS_VIEW_PROJECTION];
    vec4 r1 = frame[F_PREVIOUS_VIEW_PROJECTION + 1];
    vec4 r3 = frame[F_PREVIOUS_VIEW_PROJECTION + 3];
    float cw = dot(r3.xyz, previousPosition) + r3.w;
    vec2 prev = vec2(-1.0e4, -1.0e4);
    if (cw > 1.0e-6) {
        float cx = (dot(r0.xyz, previousPosition) + r0.w) / cw;
        float cy = (dot(r1.xyz, previousPosition) + r1.w) / cw;
        prev = vec2((cx * 0.5 + 0.5) * frame[F_CAMERA_RIGHT].w, (0.5 - cy * 0.5) * frame[F_CAMERA_UP].w);
    }
    g2Out = vec4(prev, vertexOpen, 0.0);
    g3Out = vec4(albedoOf(surface) * vertexTint, 1.0);
}
#endif
#endif
