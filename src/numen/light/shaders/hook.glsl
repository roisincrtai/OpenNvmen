Hit traceMasked(Scene s, vec3 origin, vec3 direction, float tMax, int mask) { return walkClosest(s, origin, direction, tMax, mask); }
bool traceAnyMasked(Scene s, vec3 origin, vec3 direction, float tMax, int mask) { return walkAny(s, origin, direction, tMax, mask); }
Hit traceClosest(Scene s, vec3 origin, vec3 direction, float tMax) { return traceMasked(s, origin, direction, tMax, MASK_ALL); }
bool traceAny(Scene s, vec3 origin, vec3 direction, float tMax) { return traceAnyMasked(s, origin, direction, tMax, MASK_ALL); }
