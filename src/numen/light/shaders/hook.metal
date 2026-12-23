#if TRACE_HARDWARE
FN Hit hardwareTrace(Scene s, float3 origin, float3 direction, float tMax, bool anyHit) {
    raytracing::ray r(origin, direction, 0.0f, tMax);
    intersector<triangle_data, instancing> finder;
    finder.assume_geometry_type(geometry_type::triangle);
    finder.force_opacity(forced_opacity::opaque);
    finder.accept_any_intersection(anyHit);
    intersector<triangle_data, instancing>::result_type found = finder.intersect(r, s.accel, 0xffu);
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

FN Hit traceClosest(Scene s, float3 origin, float3 direction, float tMax) { return hardwareTrace(s, origin, direction, tMax, false); }
FN bool traceAny(Scene s, float3 origin, float3 direction, float tMax) { return hardwareTrace(s, origin, direction, tMax, true).triangle >= 0; }
#else
FN Hit traceClosest(Scene s, float3 origin, float3 direction, float tMax) { return walkClosest(s, origin, direction, tMax); }
FN bool traceAny(Scene s, float3 origin, float3 direction, float tMax) { return walkAny(s, origin, direction, tMax); }
#endif
