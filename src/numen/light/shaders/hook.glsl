Hit traceClosest(Scene s, vec3 origin, vec3 direction, float tMax) { return walkClosest(s, origin, direction, tMax); }
bool traceAny(Scene s, vec3 origin, vec3 direction, float tMax) { return walkAny(s, origin, direction, tMax); }
