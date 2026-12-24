#if TRACE_HARDWARE
FN Hit hardwareTrace(Scene s, float3 origin, float3 direction, float tMax, bool anyHit, int mask) {
    raytracing::ray r(origin, direction, 0.0f, tMax);
    intersector<triangle_data, instancing> finder;
    finder.assume_geometry_type(geometry_type::triangle);
    finder.force_opacity(forced_opacity::opaque);
    finder.accept_any_intersection(anyHit);
    intersector<triangle_data, instancing>::result_type found = finder.intersect(r, s.accel, uint(mask));
    Hit h;
    h.t = tMax;
    h.triangle = -1;
    h.instance = -1;
    h.u = 0.0f;
    h.v = 0.0f;
    if (found.type == intersection_type::triangle) {
        int instance = int(found.instance_id);
        h.t = found.distance;
        h.instance = instance;
        h.triangle = int(instanceAt(s, instance * INSTANCE_TEXELS + 9).y) + int(found.primitive_id);
        float2 b = found.triangle_barycentric_coord;
        h.u = b.x;
        h.v = b.y;
    }
    return h;
}

FN Hit traceMasked(Scene s, float3 origin, float3 direction, float tMax, int mask) { return hardwareTrace(s, origin, direction, tMax, false, mask); }
FN bool traceAnyMasked(Scene s, float3 origin, float3 direction, float tMax, int mask) {
    return hardwareTrace(s, origin, direction, tMax, true, mask).triangle >= 0;
}
#else
FN Hit traceMasked(Scene s, float3 origin, float3 direction, float tMax, int mask) { return walkClosest(s, origin, direction, tMax, mask); }
FN bool traceAnyMasked(Scene s, float3 origin, float3 direction, float tMax, int mask) { return walkAny(s, origin, direction, tMax, mask); }
#endif
FN Hit traceClosest(Scene s, float3 origin, float3 direction, float tMax) { return traceMasked(s, origin, direction, tMax, MASK_ALL); }
FN bool traceAny(Scene s, float3 origin, float3 direction, float tMax) { return traceAnyMasked(s, origin, direction, tMax, MASK_ALL); }
