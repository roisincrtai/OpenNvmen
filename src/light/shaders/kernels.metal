#if TRACE_HARDWARE
#define SCENE_ARGUMENTS                                                                                                    \
    const device float4 *nodes [[buffer(0)]], const device float4 *triangles [[buffer(1)]],                               \
        const device float4 *normals [[buffer(2)]], const device float4 *instances [[buffer(3)]],                         \
        const device float4 *materials [[buffer(4)]], const device float4 *lights [[buffer(5)]],                          \
        constant float4 *frame [[buffer(6)]], instance_acceleration_structure accel [[buffer(7)]],                         \
        const device float4 *locals [[buffer(12)]], const device float4 *openness [[buffer(13)]]
#define MAKE_SCENE Scene s = {nodes, triangles, normals, instances, materials, lights, frame, locals, openness, accel}
#else
#define SCENE_ARGUMENTS                                                                                                    \
    const device float4 *nodes [[buffer(0)]], const device float4 *triangles [[buffer(1)]],                               \
        const device float4 *normals [[buffer(2)]], const device float4 *instances [[buffer(3)]],                         \
        const device float4 *materials [[buffer(4)]], const device float4 *lights [[buffer(5)]],                          \
        constant float4 *frame [[buffer(6)]], const device float4 *locals [[buffer(12)]], const device float4 *openness [[buffer(13)]]
#define MAKE_SCENE Scene s = {nodes, triangles, normals, instances, materials, lights, frame, locals, openness}
#endif

FN int2 sizeOf(constant float4 *frame) { return int2(int(frame[F_CAMERA_RIGHT].w), int(frame[F_CAMERA_UP].w)); }

kernel void pathKernel(SCENE_ARGUMENTS, texture2d<float, access::read> accumulated [[texture(0)]],
                       texture2d<float, access::write> accumulating [[texture(1)]], texture2d<float, access::write> beauty [[texture(2)]],
                       texture2d<float, access::write> g0 [[texture(3)]], texture2d<float, access::write> g1 [[texture(4)]],
                       texture2d<float, access::write> g2 [[texture(5)]], texture2d<float, access::write> g3 [[texture(6)]],
                       uint2 gid [[thread_position_in_grid]]) {
    MAKE_SCENE;
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    int2 pixel = int2(gid);
    uint index = uint(frame[F_SAMPLING].x);
    Guide g = primaryGuide(s, pixel, true);
    g0.write(g.position, gid);
    g1.write(g.normal, gid);
    g2.write(g.motion, gid);
    g3.write(g.modulation, gid);
    float3 l = pathPixel(s, pixel, index);
    float3 sum = index == 0u ? l : xyz(accumulated.read(gid)) + l;
    accumulating.write(float4(sum, 1.0f), gid);
    beauty.write(float4(sum / float(index + 1u), 1.0f), gid);
}

kernel void hybridKernel(SCENE_ARGUMENTS, texture2d<float, access::read> g0 [[texture(0)]], texture2d<float, access::read> g1 [[texture(1)]],
                         texture2d<float, access::read> g2 [[texture(2)]], texture2d<float, access::read> g3 [[texture(3)]],
                         texture2d<float, access::write> beauty [[texture(4)]], uint2 gid [[thread_position_in_grid]]) {
    MAKE_SCENE;
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    Guide g;
    g.position = g0.read(gid);
    g.normal = g1.read(gid);
    g.motion = g2.read(gid);
    g.modulation = g3.read(gid);
    uint index = uint(frame[F_SAMPLING].x) + uint(frame[F_PROGRESS].z);
    beauty.write(float4(hybridPixel(s, g, int2(gid), index), 1.0f), gid);
}

kernel void rasterKernel(SCENE_ARGUMENTS, texture2d<float, access::read> g0 [[texture(0)]], texture2d<float, access::read> g1 [[texture(1)]],
                         texture2d<float, access::read> g2 [[texture(2)]], texture2d<float, access::read> g3 [[texture(3)]],
                         texture2d<float, access::write> beauty [[texture(4)]], texture2d<float, access::read> sunMap [[texture(5)]],
                         uint2 gid [[thread_position_in_grid]]) {
    MAKE_SCENE;
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    Guide g;
    g.position = g0.read(gid);
    g.normal = g1.read(gid);
    g.motion = g2.read(gid);
    g.modulation = g3.read(gid);
    float lit = g.position.w < 0.0f ? 1.0f : sunMapVisibility(sunMap, s, xyz(g.position), xyz(g.normal));
    beauty.write(float4(rasterPixel(s, g, int2(gid), lit), 1.0f), gid);
}

kernel void guideKernel(SCENE_ARGUMENTS, texture2d<float, access::write> g0 [[texture(0)]], texture2d<float, access::write> g1 [[texture(1)]],
                        texture2d<float, access::write> g2 [[texture(2)]], texture2d<float, access::write> g3 [[texture(3)]],
                        uint2 gid [[thread_position_in_grid]]) {
    MAKE_SCENE;
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    Guide g = primaryGuide(s, int2(gid), false);
    g0.write(g.position, gid);
    g1.write(g.normal, gid);
    g2.write(g.motion, gid);
    g3.write(g.modulation, gid);
}

struct RayIn {
    packed_float3 origin;
    float tMax;
    packed_float3 direction;
    float any;
};

kernel void rayKernel(SCENE_ARGUMENTS, const device RayIn *rays [[buffer(8)]], device float4 *hits [[buffer(9)]], constant uint &count [[buffer(10)]],
                      uint gid [[thread_position_in_grid]]) {
    MAKE_SCENE;
    if (gid >= count) return;
    RayIn r = rays[gid];
    if (r.any > 0.5f) {
        bool blocked = traceAny(s, float3(r.origin), float3(r.direction), r.tMax);
        hits[gid * 2u] = float4(blocked ? 1.0f : 0.0f, blocked ? 0.0f : -1.0f, -1.0f, 0.0f);
        hits[gid * 2u + 1u] = float4(0.0f);
        return;
    }
    Hit h = traceClosest(s, float3(r.origin), float3(r.direction), r.tMax);
    hits[gid * 2u] = float4(h.t, float(h.triangle), float(h.instance), 0.0f);
    hits[gid * 2u + 1u] = float4(h.u, h.v, 0.0f, 0.0f);
}

kernel void temporalKernel(constant float4 *frame [[buffer(6)]], texture2d<float, access::read> beauty [[texture(0)]],
                           texture2d<float, access::read> g0 [[texture(1)]], texture2d<float, access::read> g1 [[texture(2)]],
                           texture2d<float, access::read> g2 [[texture(3)]], texture2d<float, access::read> g3 [[texture(4)]],
                           texture2d<float, access::read> pg0 [[texture(5)]], texture2d<float, access::read> pg1 [[texture(6)]],
                           texture2d<float, access::read> history [[texture(7)]], texture2d<float, access::read> historyMoments [[texture(8)]],
                           texture2d<float, access::write> colour [[texture(9)]], texture2d<float, access::write> moments [[texture(10)]],
                           constant float4 &control [[buffer(11)]], uint2 gid [[thread_position_in_grid]]) {
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    Temporal t = temporalPass(beauty, g0, g1, g2, g3, pg0, pg1, history, historyMoments, int2(gid), size, control.x > 0.5f, control.y);
    colour.write(t.colour, gid);
    moments.write(t.moments, gid);
}

kernel void varianceKernel(constant float4 *frame [[buffer(6)]], texture2d<float, access::read> colour [[texture(0)]],
                           texture2d<float, access::read> moments [[texture(1)]], texture2d<float, access::read> g0 [[texture(2)]],
                           texture2d<float, access::read> g1 [[texture(3)]], texture2d<float, access::write> result [[texture(4)]],
                           uint2 gid [[thread_position_in_grid]]) {
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    result.write(variancePass(colour, moments, g0, g1, int2(gid), size), gid);
}

kernel void atrousKernel(constant float4 *frame [[buffer(6)]], texture2d<float, access::read> colour [[texture(0)]],
                         texture2d<float, access::read> g0 [[texture(1)]], texture2d<float, access::read> g1 [[texture(2)]],
                         texture2d<float, access::write> result [[texture(3)]], texture2d<float, access::read> temporal [[texture(4)]],
                         texture2d<float, access::write> history [[texture(5)]], constant int &spacing [[buffer(11)]],
                         uint2 gid [[thread_position_in_grid]]) {
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    float4 r = atrousPass(colour, g0, g1, int2(gid), size, spacing);
    result.write(r, gid);
    if (spacing == 1) history.write(float4(r.x, r.y, r.z, temporal.read(gid).w), gid);
}

kernel void compositeKernel(constant float4 *frame [[buffer(6)]], texture2d<float, access::read> filtered [[texture(0)]],
                            texture2d<float, access::read> beauty [[texture(1)]], texture2d<float, access::read> g3 [[texture(2)]],
                            texture2d<float, access::write> linear [[texture(3)]], texture2d<float, access::write> display [[texture(4)]],
                            constant int &denoised [[buffer(11)]], uint2 gid [[thread_position_in_grid]]) {
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    int2 p = int2(gid);
    float3 hdr = denoised != 0 ? xyz(filtered.read(gid)) * max(xyz(g3.read(gid)), float3(1.0e-3f)) : xyz(beauty.read(gid));
    linear.write(float4(hdr, 1.0f), gid);
    display.write(displayColour(hdr, frame[F_CONTROL].x), uint2(p));
}

struct GVertex {
    float4 position [[position]];
    float3 world;
    float3 previous;
    float3 normal;
    float3 tint;
    float open;
    float material [[flat]];
};

vertex GVertex gbufferVertex(uint vid [[vertex_id]], uint iid [[instance_id]], const device float4 *triangles [[buffer(1)]],
                             const device float4 *normals [[buffer(2)]], const device float4 *instances [[buffer(3)]],
                             constant float4 *frame [[buffer(6)]], const device float4 *openness [[buffer(13)]]) {
    int base = int(iid) * INSTANCE_TEXELS;
    int tri = int(vid) / 3;
    float4 p = triangles[vid];
    float4 n4 = normals[vid];
    float3 n = xyz(n4);
    float3 local = xyz(p);
    float3 w = transformPoint(instances[base], instances[base + 1], instances[base + 2], local);
    GVertex out_;
    out_.world = w;
    out_.previous = transformPoint(instances[base + 6], instances[base + 7], instances[base + 8], local);
    out_.normal = transformNormal(instances[base + 3], instances[base + 4], instances[base + 5], n);
    out_.material = triangles[tri * 3].w;
    out_.tint = unpackTint(n4.w);
    out_.open = openness[tri][int(vid) % 3];
    float4 r0 = frame[F_VIEW_PROJECTION];
    float4 r1 = frame[F_VIEW_PROJECTION + 1];
    float4 r2 = frame[F_VIEW_PROJECTION + 2];
    float4 r3 = frame[F_VIEW_PROJECTION + 3];
    out_.position = float4(dot(xyz(r0), w) + r0.w, dot(xyz(r1), w) + r1.w, dot(xyz(r2), w) + r2.w, dot(xyz(r3), w) + r3.w);
    return out_;
}

struct GOut {
    float4 g0 [[color(0)]];
    float4 g1 [[color(1)]];
    float4 g2 [[color(2)]];
    float4 g3 [[color(3)]];
};

fragment GOut gbufferFragment(GVertex in [[stage_in]], const device float4 *materials [[buffer(4)]], constant float4 *frame [[buffer(6)]]) {
    float3 camera = xyz(frame[F_CAMERA_POSITION]);
    float3 n = normalizeOr(in.normal, float3(0.0f, 1.0f, 0.0f));
    float3 view = in.world - camera;
    if (dot(n, view) > 0.0f) n = -n;
    int m = int(in.material + 0.5f);
    Surface surface;
    surface.colour = xyz(materials[m * MATERIAL_TEXELS]);
    GOut out_;
    out_.g0 = float4(in.world, length(view));
    out_.g1 = float4(n, float(m));
    float4 r0 = frame[F_PREVIOUS_VIEW_PROJECTION];
    float4 r1 = frame[F_PREVIOUS_VIEW_PROJECTION + 1];
    float4 r3 = frame[F_PREVIOUS_VIEW_PROJECTION + 3];
    float cw = dot(xyz(r3), in.previous) + r3.w;
    float2 prev = float2(-1.0e4f, -1.0e4f);
    if (cw > 1.0e-6f) {
        float cx = (dot(xyz(r0), in.previous) + r0.w) / cw;
        float cy = (dot(xyz(r1), in.previous) + r1.w) / cw;
        prev = float2((cx * 0.5f + 0.5f) * frame[F_CAMERA_RIGHT].w, (0.5f - cy * 0.5f) * frame[F_CAMERA_UP].w);
    }
    out_.g2 = float4(prev.x, prev.y, in.open, 0.0f);
    out_.g3 = float4(albedoOf(surface) * in.tint, 1.0f);
    return out_;
}

struct SunVertex {
    float4 position [[position]];
};

vertex SunVertex sunVertex(uint vid [[vertex_id]], uint iid [[instance_id]], const device float4 *triangles [[buffer(1)]],
                           const device float4 *instances [[buffer(3)]], constant float4 *frame [[buffer(6)]]) {
    int base = int(iid) * INSTANCE_TEXELS;
    float3 w = transformPoint(instances[base], instances[base + 1], instances[base + 2], xyz(triangles[vid]));
    float4 r0 = frame[F_SUN_SHADOW];
    float4 r1 = frame[F_SUN_SHADOW + 1];
    float4 r2 = frame[F_SUN_SHADOW + 2];
    SunVertex out_;
    out_.position = float4(dot(xyz(r0), w) + r0.w, dot(xyz(r1), w) + r1.w, dot(xyz(r2), w) + r2.w, 1.0f);
    return out_;
}

fragment float4 sunFragment(SunVertex in [[stage_in]]) { return float4(in.position.z, 0.0f, 0.0f, 1.0f); }

struct Blit {
    float4 position [[position]];
    float2 uv;
};

vertex Blit blitVertex(uint vid [[vertex_id]]) {
    float2 p = float2(float((vid << 1u) & 2u), float(vid & 2u));
    Blit out_;
    out_.position = float4(p * 2.0f - 1.0f, 0.0f, 1.0f);
    out_.uv = float2(p.x, 1.0f - p.y);
    return out_;
}

fragment float4 blitFragment(Blit in [[stage_in]], texture2d<float> image [[texture(0)]]) {
    constexpr sampler linearSampler(filter::linear, address::clamp_to_edge);
    return image.sample(linearSampler, in.uv);
}
