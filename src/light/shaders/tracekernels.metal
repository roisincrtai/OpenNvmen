FN float3 environmentAt(Scene s, texturecube<float> environment, float3 d, float lod, float scale) {
    if (frameAt(s, F_LOCALS).y > 0.5f) {
        constexpr sampler cubeSampler(filter::linear, mip_filter::linear, address::clamp_to_edge);
        return environment.sample(cubeSampler, d, level(lod)).xyz * scale;
    }
    return skyRadiance(s, d);
}

FN float diffuseLod(Scene s) { return max(frameAt(s, F_LOCALS).z - 1.0f, 0.0f) * 0.6f; }

kernel void traceKernel(SCENE_ARGUMENTS, texture2d<float, access::read> g0 [[texture(0)]], texture2d<float, access::read> g1 [[texture(1)]],
                        texture2d<float, access::read> g3 [[texture(2)]], texture2d<float, access::read> probes [[texture(3)]],
                        texturecube<float> environment [[texture(4)]], texture2d<float, access::write> shadeOut [[texture(5)]],
                        texture2d<float, access::write> indirectOut [[texture(6)]], texture2d<float, access::write> reflectionOut [[texture(7)]],
                        texture2d<float, access::write> weightsOut [[texture(8)]], uint2 gid [[thread_position_in_grid]]) {
    MAKE_SCENE;
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    Guide g;
    g.position = g0.read(gid);
    g.normal = g1.read(gid);
    g.motion = float4(0.0f);
    g.modulation = g3.read(gid);
    uint index = uint(frame[F_SAMPLING].x) + uint(frame[F_PROGRESS].z);
    Traced t = tracePixel(s, g, int2(gid), index, probes);
    float3 indirect = xyz(t.indirect);
    if (t.indirectMiss.w > 0.0f) indirect += environmentAt(s, environment, xyz(t.indirectMiss), diffuseLod(s), frame[F_TRACE_SHAPE].w) * t.indirectMiss.w;
    float3 reflection = xyz(t.reflection);
    if (t.reflectionMiss.w > 0.0f) {
        float lod = t.weights.y * 0.5f * max(frame[F_LOCALS].z - 1.0f, 0.0f);
        reflection += environmentAt(s, environment, xyz(t.reflectionMiss), lod, 1.0f) * t.reflectionMiss.w;
    }
    indirect = min(indirect, float3(64.0f));
    reflection = min(reflection, float3(256.0f));
    shadeOut.write(t.shade, gid);
    indirectOut.write(float4(indirect, t.indirect.w), gid);
    reflectionOut.write(float4(reflection, t.reflection.w), gid);
    weightsOut.write(t.weights, gid);
}

kernel void fillSkippedKernel(constant float4 *frame [[buffer(6)]], texture2d<float, access::read> shade [[texture(0)]],
                              texture2d<float, access::read> indirect [[texture(1)]], texture2d<float, access::read> reflection [[texture(2)]],
                              texture2d<float, access::read> g0 [[texture(3)]], texture2d<float, access::read> g1 [[texture(4)]],
                              texture2d<float, access::write> shadeOut [[texture(5)]], texture2d<float, access::write> indirectOut [[texture(6)]],
                              texture2d<float, access::write> reflectionOut [[texture(7)]], uint2 gid [[thread_position_in_grid]]) {
    int2 size = sizeOf(frame);
    if (int(gid.x) >= size.x || int(gid.y) >= size.y) return;
    Filled f = fillSkipped(shade, indirect, reflection, g0, g1, int2(gid), size);
    shadeOut.write(f.shade, gid);
    indirectOut.write(f.indirect, gid);
    reflectionOut.write(f.reflection, gid);
}

kernel void probeRayKernel(SCENE_ARGUMENTS, texture2d<float, access::read> probes [[texture(0)]], texturecube<float> environment [[texture(1)]],
                           texture2d<float, access::write> raysOut [[texture(2)]], uint2 gid [[thread_position_in_grid]]) {
    MAKE_SCENE;
    if (int(gid.x) >= PROBE_RAYS || int(gid.y) >= PROBE_COUNT) return;
    ProbeRay r = traceProbe(s, probes, int(gid.y), int(gid.x));
    float3 l = xyz(r.radiance);
    if (r.miss.w > 0.0f) l += environmentAt(s, environment, xyz(r.miss), diffuseLod(s), frame[F_TRACE_SHAPE].w) * r.miss.w;
    raysOut.write(float4(min(l, float3(64.0f)), r.radiance.w), gid);
}

kernel void probeUpdateKernel(SCENE_ARGUMENTS, texture2d<float, access::read> rays [[texture(0)]], texture2d<float, access::read> previous [[texture(1)]],
                              texture2d<float, access::write> nextProbe [[texture(2)]], uint2 gid [[thread_position_in_grid]]) {
    MAKE_SCENE;
    if (int(gid.x) >= PROBE_TEXELS || int(gid.y) >= PROBE_COUNT) return;
    nextProbe.write(updateProbe(s, rays, previous, int(gid.y), int(gid.x)), gid);
}

kernel void resolveKernel(constant float4 *frame [[buffer(6)]], texture2d<float, access::read> guideFull [[texture(0)]],
                          texture2d<float, access::read> g0 [[texture(1)]], texture2d<float, access::read> g1 [[texture(2)]],
                          texture2d<float, access::read> shade [[texture(3)]], texture2d<float, access::read> indirect [[texture(4)]],
                          texture2d<float, access::read> reflection [[texture(5)]], texture2d<float, access::read> weights [[texture(6)]],
                          texture2d<float, access::write> shadeOut [[texture(7)]], texture2d<float, access::write> indirectOut [[texture(8)]],
                          texture2d<float, access::write> reflectionOut [[texture(9)]], constant float4 &sizes [[buffer(11)]],
                          uint2 gid [[thread_position_in_grid]]) {
    int2 full = int2(int(sizes.x), int(sizes.y));
    if (int(gid.x) >= full.x || int(gid.y) >= full.y) return;
    Resolved r = resolvePixel(guideFull, int2(gid), full, sizeOf(frame), g0, g1, shade, indirect, reflection, weights, frame[F_TRACE]);
    shadeOut.write(r.shade, gid);
    indirectOut.write(r.indirect, gid);
    reflectionOut.write(r.reflection, gid);
}

kernel void fillKernel(texture2d<float, access::write> target [[texture(0)]], constant float4 &value [[buffer(11)]], uint2 gid [[thread_position_in_grid]]) {
    if (gid.x >= target.get_width() || gid.y >= target.get_height()) return;
    target.write(value, gid);
}

fragment float4 guideFragment(GVertex in [[stage_in]], constant float4 *frame [[buffer(6)]]) {
    float3 camera = xyz(frame[F_CAMERA_POSITION]);
    float3 n = normalizeOr(in.normal, float3(0.0f, 1.0f, 0.0f));
    float3 view = in.world - camera;
    if (dot(n, view) > 0.0f) n = -n;
    return float4(n, length(view));
}

fragment float4 linearFragment(Blit in [[stage_in]], texture2d<float> image [[texture(0)]]) {
    return image.read(uint2(in.position.xy));
}
