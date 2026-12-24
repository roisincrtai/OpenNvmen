enum GalaxyShading {
    static let metalHead = """
    #define GX_STEPPING
    #define GX_ARGS constant float4 *P,
    #define GX_PASS P,
    #define GX(i) P[i]
    #define GX_ATAN2(y, x) atan2(y, x)
    """

    static let glslHead = """
    #define uint3 uvec3
    #define int3 ivec3
    #ifdef STEP_STAGE
    #define GX_STEPPING
    layout(std140) uniform FeatureBlock0 { vec4 v[720]; } GXB;
    #else
    layout(std140) uniform FeatureBlock0 { vec4 v[64]; } GXB;
    #endif
    #define GX_ARGS
    #define GX_PASS
    #define GX(i) GXB.v[i]
    #define GX_ATAN2(y, x) atan(y, x)
    uniform samplerBuffer state0;
    """

    static let common = """
    #define GX_TAU 6.2831853
    #define GX_SAMPLES 36
    #define GX_PASS_ROW 36
    #define GX_PLANES 69
    #define GX_STEP_DISCS 77
    #define GX_FIELD 80
    #define GX_CELLS 160
    #define GX_RINGS 10
    #define GX_SECTORS 16
    #define GX_SEGMENT 10
    #define GX_INNER 0.4
    #define GX_OUTER 5.0
    #define GX_FOLLOW 0.95

    uint gxMix(uint value) {
        uint state = value * 747796405u + 2891336453u;
        uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
        return (word >> 22u) ^ word;
    }

    float gxUnit(uint bits) {
        return float(bits >> 8u) * (1.0 / 16777216.0);
    }

    float gxRandom(uint seed, uint slot, uint cycle, uint channel) {
        return gxUnit(gxMix(gxMix(gxMix(seed * 2654435769u + channel) ^ slot) ^ (cycle * 2246822519u)));
    }

    float gxGauss(uint seed, uint id, uint a, uint b) {
        float u = max(gxRandom(seed, id, 0u, a), 0.0000001);
        float v = gxRandom(seed, id, 0u, b);
        return sqrt(-2.0 * log(u)) * cos(GX_TAU * v);
    }

    float2 gxCorner(int k) {
        if (k == 0 || k == 3) {
            return float2(-1.0, -1.0);
        }
        if (k == 1) {
            return float2(1.0, -1.0);
        }
        if (k == 2 || k == 4) {
            return float2(1.0, 1.0);
        }
        return float2(-1.0, 1.0);
    }

    int gxBase(int g) {
        return 8 + 14 * g;
    }

    float3 gxField(GX_ARGS int g, float3 d, float gravity) {
        int b = gxBase(g);
        float4 r0 = GX(b);
        float4 r1 = GX(b + 1);
        float3 n = GX(b + 2).xyz;
        float r = sqrt(dot(d, d) + 0.000001);
        float halo = r0.x / (r * (r + r0.y) * (r + r0.y));
        float bulge = r1.y / (r * (r + r1.z) * (r + r1.z));
        float3 a = d * (-gravity * (halo + bulge));
        float z = dot(d, n);
        float3 plane = d - n * z;
        float zeta = sqrt(z * z + r1.x * r1.x);
        float s = r0.w + zeta;
        float q = dot(plane, plane) + s * s;
        float k = gravity * r0.z / (q * sqrt(q));
        return a - (plane + n * (z * s / zeta)) * k;
    }

    float gxCircular(GX_ARGS int g, float radius, float gravity) {
        float3 u = GX(gxBase(g) + 3).xyz;
        float3 a = gxField(GX_PASS g, u * radius, gravity);
        return sqrt(max(-dot(a, u) * radius, 0.0));
    }

    float gxTable(GX_ARGS int b, int i) {
        float4 row = GX(b + 9 + i / 4);
        int k = i - (i / 4) * 4;
        return k == 0 ? row.x : (k == 1 ? row.y : (k == 2 ? row.z : row.w));
    }

    float gxBulgeSigma(GX_ARGS int g, float radius) {
        int b = gxBase(g);
        float a = GX(b + 1).z;
        float x = clamp(2.0 * log2(max(radius / a, 0.0001)) + 4.0, 0.0, 11.0);
        int i = min(int(floor(x)), 10);
        float f = x - float(i);
        return mix(gxTable(GX_PASS b, i), gxTable(GX_PASS b, i + 1), f);
    }

    int gxGalaxy(GX_ARGS float id) {
        return id < GX(16).x ? 0 : 1;
    }

    int gxPopulation(GX_ARGS int g, float id) {
        float4 ends = GX(gxBase(g) + 7);
        if (id < ends.y) {
            return 0;
        }
        if (id < ends.z) {
            return 1;
        }
        if (id < ends.w) {
            return 2;
        }
        return 3;
    }

    struct GxBody {
        float3 p;
        float3 v;
    };

    GxBody gxSeed(GX_ARGS uint id, int g, int pop, float3 core, float3 coreVelocity) {
        int b = gxBase(g);
        uint seed = uint(GX(0).z + 0.5);
        float gravity = GX(0).x;
        float4 r1 = GX(b + 1);
        float3 n = GX(b + 2).xyz;
        float extent = GX(b + 2).w;
        float3 u = GX(b + 3).xyz;
        float3 w = GX(b + 4).xyz;
        float4 r5 = GX(b + 5);
        float4 r6 = GX(b + 6);
        float hole = GX(b + 8).y;
        GxBody o;
        if (pop == 0) {
            float s = sqrt(gxRandom(seed, id, 0u, 1u) * 0.985 + 0.00001);
            float a = r1.z;
            float radius = clamp(a * s / (1.0 - s), a * 0.01, a * 8.0);
            float c = 2.0 * gxRandom(seed, id, 0u, 2u) - 1.0;
            float sine = sqrt(max(1.0 - c * c, 0.0));
            float phi = GX_TAU * gxRandom(seed, id, 0u, 3u);
            float3 offset = (u * (sine * cos(phi)) + w * (sine * sin(phi)) + n * (c * 0.75)) * radius;
            float sigma = gxBulgeSigma(GX_PASS g, radius) * 0.92;
            float3 around = cross(n, offset);
            float al = length(around);
            float3 turn = al > 0.000001 ? around / al : float3(0.0, 0.0, 0.0);
            float spinning = al > 0.000001 ? 0.3 * gxCircular(GX_PASS g, radius, gravity) : 0.0;
            o.p = core + offset;
            o.v = coreVelocity + turn * spinning +
                  (u * gxGauss(seed, id, 4u, 5u) + w * gxGauss(seed, id, 6u, 7u) + n * gxGauss(seed, id, 8u, 9u)) * sigma;
            return o;
        }
        bool young = pop >= 2;
        float scale = young ? r1.w * r5.w : r1.w;
        float radius = -scale * log(max(gxRandom(seed, id, 0u, 1u) * gxRandom(seed, id, 0u, 2u), 0.0000001));
        if (young) {
            radius = sqrt(radius * radius + hole * hole);
        }
        radius = clamp(radius, 0.15, extent);
        float phi = GX_TAU * gxRandom(seed, id, 0u, 3u);
        float thick = young ? r6.y * (pop == 3 ? 0.7 : 1.0) : r6.x;
        float z = thick * atanh(clamp(2.0 * gxRandom(seed, id, 0u, 4u) - 1.0, -0.995, 0.995));
        float3 radial = u * cos(phi) + w * sin(phi);
        float3 along = cross(n, radial);
        float speed = gxCircular(GX_PASS g, radius, gravity);
        float sigma = (young ? r6.w : r6.z) * speed;
        o.p = core + radial * radius + n * z;
        o.v = coreVelocity + along * speed + radial * (sigma * gxGauss(seed, id, 5u, 6u)) + along * (sigma * 0.7 * gxGauss(seed, id, 7u, 8u)) +
              n * (sigma * 0.6 * gxGauss(seed, id, 9u, 10u));
        return o;
    }

    struct GxPerturb {
        float3 force;
        float delta;
    };

    GxPerturb gxPerturb(GX_ARGS int set, int g, float3 core, float3 x) {
        GxPerturb o;
        o.force = float3(0.0, 0.0, 0.0);
        o.delta = 0.0;
        int plane = GX_PLANES + (set * 2 + g) * 2;
        float3 u = GX(plane).xyz;
        float3 n = GX(plane + 1).xyz;
        if (dot(n, n) < 0.5) {
            return o;
        }
        float3 v = cross(n, u);
        float3 r = x - core;
        float z = dot(r, n);
        float3 q = r - n * z;
        float radius = length(q);
        float rd = GX(gxBase(g) + 1).w;
        float inner = GX_INNER * rd;
        float stride = log(GX_OUTER / GX_INNER) / float(GX_RINGS);
        float a = log(max(radius, 0.0001) / inner) / stride - 0.5;
        float fade = 1.0;
        float inside = 1.0;
        float last = float(GX_RINGS - 1);
        if (a < 0.0) {
            fade = radius / (inner * exp(0.5 * stride));
            a = 0.0;
        }
        if (a > last) {
            float edge = inner * exp((last + 0.5) * stride) / max(radius, 0.0001);
            fade = edge * edge;
            inside = 0.0;
            a = last;
        }
        int i0 = min(int(floor(a)), GX_RINGS - 2);
        float fr = a - float(i0);
        float phi = GX_ATAN2(dot(q, v), dot(q, u));
        float b = phi / (GX_TAU / float(GX_SECTORS)) - 0.5;
        float jb = floor(b);
        float fb = b - jb;
        int j0 = int(jb - float(GX_SECTORS) * floor(jb / float(GX_SECTORS)));
        int j1 = j0 + 1 == GX_SECTORS ? 0 : j0 + 1;
        float lift = z / (0.25 * radius + 0.3);
        float vertical = 1.0 / (1.0 + lift * lift);
        int base = GX_FIELD + (set * 2 + g) * GX_CELLS;
        float4 c00 = GX(base + i0 * GX_SECTORS + j0);
        float4 c01 = GX(base + i0 * GX_SECTORS + j1);
        float4 c10 = GX(base + (i0 + 1) * GX_SECTORS + j0);
        float4 c11 = GX(base + (i0 + 1) * GX_SECTORS + j1);
        float4 low = c00 * (1.0 - fb) + c01 * fb;
        float4 high = c10 * (1.0 - fb) + c11 * fb;
        float4 blend = low * (1.0 - fr) + high * fr;
        o.force = blend.xyz * (fade * vertical);
        o.delta = blend.w * (fade * vertical * inside);
        return o;
    }

    int gxSet(GX_ARGS int k) {
        return int(GX(7).w + 0.5) + k >= GX_SEGMENT ? 1 : 0;
    }

    float3 gxPull(GX_ARGS float3 p, int k, int g) {
        float gravity = GX(0).x;
        float3 a = GX(GX_SAMPLES + 3 * k).xyz;
        float3 b = GX(GX_SAMPLES + 3 * k + 1).xyz;
        float4 push = GX(GX_SAMPLES + 3 * k + 2);
        int set = gxSet(GX_PASS k);
        float3 pull = gxField(GX_PASS 0, p - a, gravity) + gxField(GX_PASS 1, p - b, gravity) + gxPerturb(GX_PASS set, 0, a, p).force +
                      gxPerturb(GX_PASS set, 1, b, p).force;
        return abs(push.w - float(g)) < 0.5 ? pull + push.xyz * GX_FOLLOW : pull;
    }

    float3 gxTableColour(int i) {
        if (i <= 0) {
            return float3(0.374, 0.538, 1.0);
        }
        if (i == 1) {
            return float3(0.487, 0.637, 1.0);
        }
        if (i == 2) {
            return float3(0.636, 0.754, 1.0);
        }
        if (i == 3) {
            return float3(0.833, 0.892, 1.0);
        }
        if (i == 4) {
            return float3(1.0, 0.968, 0.918);
        }
        if (i == 5) {
            return float3(1.0, 0.875, 0.701);
        }
        if (i == 6) {
            return float3(1.0, 0.792, 0.536);
        }
        return float3(1.0, 0.717, 0.409);
    }

    float3 gxColour(float bv) {
        float x = clamp((bv + 0.3) / 0.25, 0.0, 6.999);
        int i = int(floor(x));
        float3 c = mix(gxTableColour(i), gxTableColour(i + 1), x - float(i));
        return c / dot(c, float3(0.2126, 0.7152, 0.0722));
    }

    float gxLum(uint seed, uint id) {
        return min(0.4 * pow(max(1.0 - gxRandom(seed, id, 0u, 20u), 0.0001), -0.6), 30.0);
    }

    struct GxLook {
        float4 colour;
    };

    GxLook gxAppearance(GX_ARGS uint id, int g, int pop, float3 p, float3 v, float delta) {
        int b = gxBase(g);
        int other = gxBase(1 - g);
        uint seed = uint(GX(0).z + 0.5);
        float gravity = GX(0).x;
        float t = GX(6).x;
        float3 c = g == 0 ? GX(2).xyz : GX(4).xyz;
        float3 cv = g == 0 ? GX(3).xyz : GX(5).xyz;
        float3 oc = g == 0 ? GX(4).xyz : GX(2).xyz;
        float4 r1 = GX(b + 1);
        float3 n = GX(b + 2).xyz;
        float extent = GX(b + 2).w;
        float3 u = GX(b + 3).xyz;
        float armTan = GX(b + 3).w;
        float3 w = GX(b + 4).xyz;
        float phase0 = GX(b + 4).w;
        float4 r5 = GX(b + 5);
        float4 r6 = GX(b + 6);
        float bright = GX(b + 8).z;
        float rd = r1.w;
        float3 d = p - c;
        float z = dot(d, n);
        float3 plane = d - n * z;
        float radius = max(length(plane), 0.0001);
        float vc = gxCircular(GX_PASS g, radius, gravity);
        float3 expected = cross(n, plane / radius) * vc;
        float deviation = length((v - cv) - expected) / max(vc, 0.001);
        float thick = pop >= 2 ? r6.y : r6.x;
        float disturbance = clamp(smoothstep(0.35, 1.1, deviation) + smoothstep(4.0, 9.0, abs(z) / max(thick, 0.001)) +
                                  smoothstep(1.0, 1.5, radius / extent), 0.0, 1.0);
        if (pop == 0) {
            disturbance = clamp(smoothstep(1.2, 2.5, length(d) / (r1.z * 8.0)), 0.0, 1.0);
        }
        float calm = 1.0 - disturbance;
        float tone = gxRandom(seed, id, 0u, 21u);
        float phi = GX_ATAN2(dot(plane, w), dot(plane, u));
        float spiral = r5.y * (phi - phase0 + armTan * log(radius / rd) - r5.x * t);
        float psi = spiral - GX_TAU * floor((spiral + 3.14159265) / GX_TAU);
        float zone = smoothstep(0.45 * rd, 1.1 * rd, radius) * (1.0 - smoothstep(3.6 * rd, 5.2 * rd, radius));
        float arm = zone * calm * r5.z;
        float apart = length(p - oc) / (0.9 * GX(other + 2).w);
        float near = exp(-apart * apart);
        float3 colour = float3(0.0, 0.0, 0.0);
        float aux = 0.0;
        if (pop == 0) {
            colour = gxColour(0.95 + 0.12 * (tone - 0.5));
        } else if (pop == 1) {
            float bv = 0.86 - 0.24 * smoothstep(0.0, 4.0 * rd, radius) + 0.14 * (tone - 0.5);
            colour = gxColour(bv) * (1.0 + 0.35 * arm * cos(psi));
        } else if (pop == 2) {
            float young = smoothstep(-0.25, 0.05, psi) * exp(-max(psi - 0.05, 0.0) / 0.8);
            float lit = arm * young;
            float cycle = floor(t / 6.0 + tone * 7.0);
            float burst = disturbance * (0.35 + 1.6 * near) * step(0.55, gxRandom(seed, id, uint(max(cycle, 0.0)), 22u));
            float crowd = calm * pow(max(delta, 0.0), 1.4);
            float formed = clamp(lit + burst + crowd, 0.0, 1.0);
            colour = gxColour(mix(0.45, -0.12, formed)) * (0.12 + 3.5 * lit + 2.0 * burst + 2.5 * crowd);
            float hii = (psi - 0.18) / 0.2;
            aux = (arm * exp(-hii * hii) + burst + 0.8 * crowd) * step(0.92, tone);
        }
        GxLook o;
        o.colour = float4(colour * bright, aux);
        return o;
    }

    float gxDust(GX_ARGS int g, float4 disc, float3 star, float3 eye) {
        int b = gxBase(g);
        float4 d12 = GX(b + 12);
        if (d12.x <= 0.0 || disc.w <= 0.0) {
            return 0.0;
        }
        float3 n = disc.xyz;
        float h = max(d12.z, 0.001);
        float3 core = g == 0 ? GX(2).xyz : GX(4).xyz;
        float zs = dot(star - core, n);
        float ze = dot(eye - core, n);
        float column = abs(tanh(clamp(ze / h, -9.0, 9.0)) - tanh(clamp(zs / h, -9.0, 9.0))) * 0.5;
        if (column < 0.00001) {
            return 0.0;
        }
        float3 path = eye - star;
        float span = length(path);
        if (span < 0.00001) {
            return 0.0;
        }
        float slant = max(abs(dot(path, n)) / span, 0.08);
        float3 at = star;
        if (zs * ze < 0.0) {
            at = star + path * (zs / (zs - ze));
        }
        float3 q = at - core;
        q = q - n * dot(q, n);
        float radius = max(length(q), 0.0001);
        float rd = GX(b + 1).w;
        float4 r5 = GX(b + 5);
        float phi = GX_ATAN2(dot(q, GX(b + 4).xyz), dot(q, GX(b + 3).xyz));
        float spiral = r5.y * (phi - GX(b + 4).w + GX(b + 3).w * log(radius / rd) - r5.x * GX(6).x);
        float psi = spiral - GX_TAU * floor((spiral + 3.14159265) / GX_TAU);
        float zone = smoothstep(0.45 * rd, 1.1 * rd, radius) * (1.0 - smoothstep(3.6 * rd, 5.2 * rd, radius));
        float lane = (psi + 0.32) / 0.26;
        float inner = radius / (0.7 * rd);
        float surface = d12.x * disc.w * exp(-radius / d12.y) * (1.0 - 0.75 * exp(-inner * inner)) * (0.3 + 1.6 * r5.z * zone * exp(-lane * lane));
        return surface * column / slant;
    }

    float3 gxTransmit(float depth) {
        return exp(-depth * float3(0.83, 1.0, 1.25));
    }

    #ifdef GX_STEPPING
    struct GxStar {
        float4 a;
        float4 b;
        float4 c;
    };

    GxStar gxAdvance(FRAME_ARGS GX_ARGS uint id, float4 s0, float4 s1, float4 s2) {
        float epoch = GX(0).w;
        float h = GX(0).y;
        int n = int(GX(1).x + 0.5);
        int g = gxGalaxy(GX_PASS float(id));
        int pop = gxPopulation(GX_PASS g, float(id));
        float3 p = s0.xyz;
        float3 v = s1.xyz;
        if (abs(s0.w - epoch) > 0.5) {
            float3 core = GX(GX_SAMPLES + g).xyz;
            float3 coreVelocity = g == 0 ? GX(6).yzw : GX(7).xyz;
            GxBody seeded = gxSeed(GX_PASS id, g, pop, core, coreVelocity);
            p = seeded.p;
            v = seeded.v;
        }
        if (n > 0) {
            float3 acc = gxPull(GX_PASS p, 0, g);
            for (int k = 0; k < n; k++) {
                v += acc * (h * 0.5);
                p += v * h;
                acc = gxPull(GX_PASS p, k + 1, g);
                v += acc * (h * 0.5);
            }
        }
        float3 own = g == 0 ? GX(GX_SAMPLES + 3 * n).xyz : GX(GX_SAMPLES + 3 * n + 1).xyz;
        GxLook look = gxAppearance(GX_PASS id, g, pop, p, v, gxPerturb(GX_PASS gxSet(GX_PASS n), g, own, p).delta);
        float depth = gxDust(GX_PASS 0, GX(GX_STEP_DISCS), p, F.eye.xyz) + gxDust(GX_PASS 1, GX(GX_STEP_DISCS + 1), p, F.eye.xyz);
        GxStar o;
        o.a = float4(p, epoch);
        o.b = float4(v, depth);
        o.c = look.colour;
        return o;
    }
    #endif

    struct GxSprite {
        float4 clip;
        float2 corner;
        float4 colour;
    };

    GxSprite gxSprite(FRAME_ARGS GX_ARGS uint id, int k, float4 s0, float4 s1, float4 s2) {
        GxSprite o;
        o.corner = gxCorner(k);
        o.clip = float4(2.0, 2.0, 2.0, 1.0);
        o.colour = float4(0.0, 0.0, 0.0, 0.0);
        if (abs(s0.w - GX(0).w) > 0.5) {
            return o;
        }
        float4 pass = GX(GX_PASS_ROW);
        float4 q = GX(GX_PASS_ROW + 1);
        float4 q2 = GX(GX_PASS_ROW + 2);
        int kind = int(pass.z + 0.5);
        float3 p = s0.xyz;
        float4 clip = F.viewProjection * float4(p, 1.0);
        if (clip.w < 0.05) {
            return o;
        }
        uint seed = uint(GX(0).z + 0.5);
        int g = gxGalaxy(GX_PASS float(id));
        int pop = gxPopulation(GX_PASS g, float(id));
        float lum = gxLum(seed, id);
        float index = lum * dot(s2.xyz, float3(0.2126, 0.7152, 0.0722));
        bool spot = (pop == 2 && index > pass.w) || (pop < 2 && lum > q2.y);
        float away = max(length(p - F.eye.xyz), 0.05);
        float flux = q.x * smoothstep(1.5, 4.0, away) / (away * away);
        float worldPixel = away * 2.0 * F.forward.w * F.viewport.w;
        float sigma = 1.0;
        float3 rgb = float3(0.0, 0.0, 0.0);
        if (kind <= 1) {
            if (spot) {
                return o;
            }
            float2 texel = 2.0 / max(floor(F.viewport.xy * q2.x + 0.5), float2(1.0, 1.0));
            if (kind == 0) {
                rgb = s2.xyz * (min(lum, q2.z) * flux);
                if (max(rgb.x, max(rgb.y, rgb.z)) <= 0.0) {
                    return o;
                }
                rgb *= gxTransmit(s1.w);
                o.colour = float4(rgb, 0.0);
            } else {
                o.colour = float4(1.0, 0.0, 0.0, 0.0);
            }
            o.clip = clip + float4(o.corner.x * texel.x * clip.w, o.corner.y * texel.y * clip.w, 0.0, 0.0);
            return o;
        }
        if (kind == 2) {
            if (!spot) {
                return o;
            }
            float3 f = s2.xyz * (lum * flux);
            float peak = max(f.x, max(f.y, f.z));
            if (peak < 0.00002) {
                return o;
            }
            sigma = q.z * clamp(1.0 + 0.3 * log(max(peak * 8.0, 1.0)), 1.0, 3.0);
            rgb = f * gxTransmit(s1.w) / (GX_TAU * sigma * sigma);
        } else {
            if (pop != 2 || s2.w < 0.03) {
                return o;
            }
            sigma = clamp(q.w / worldPixel, 0.9, 8.0);
            rgb = float3(1.0, 0.33, 0.52) * (q.y * s2.w * flux) * gxTransmit(s1.w) / (GX_TAU * sigma * sigma);
        }
        float span = 2.5 * sigma;
        o.clip = clip + float4(o.corner.x * span * 2.0 * F.viewport.z * clip.w, o.corner.y * span * 2.0 * F.viewport.w * clip.w, 0.0, 0.0);
        o.colour = float4(rgb, 0.0);
        return o;
    }

    float gxShape(float2 corner) {
        float r2 = dot(corner, corner);
        float edge = max(1.0 - r2, 0.0);
        return exp(-3.125 * r2) * edge * edge;
    }

    float gxTent(float2 corner) {
        return max(1.0 - abs(corner.x), 0.0) * max(1.0 - abs(corner.y), 0.0);
    }

    float3 gxBlend(GX_ARGS float4 a0, float4 a1, float4 a2, float4 a3) {
        float4 q2 = GX(GX_PASS_ROW + 2);
        float least = q2.w;
        float3 c = a3.xyz;
        c = mix(c, a2.xyz, smoothstep(0.5 * least, least, a2.w * 4096.0));
        c = mix(c, a1.xyz, smoothstep(0.5 * least, least, a1.w * 1024.0));
        c = mix(c, a0.xyz, smoothstep(0.5 * least, least, a0.w * 256.0));
        return c * (q2.x * q2.x);
    }

    float3 gxFaceDirection(int face, float2 uv) {
        if (face == 0) {
            return float3(1.0, uv.x, uv.y);
        }
        if (face == 1) {
            return float3(-1.0, uv.x, uv.y);
        }
        if (face == 2) {
            return float3(uv.x, 1.0, uv.y);
        }
        if (face == 3) {
            return float3(uv.x, -1.0, uv.y);
        }
        if (face == 4) {
            return float3(uv.x, uv.y, 1.0);
        }
        return float3(uv.x, uv.y, -1.0);
    }

    int gxFace(float3 d) {
        float3 a = abs(d);
        if (a.x >= a.y && a.x >= a.z) {
            return d.x > 0.0 ? 0 : 1;
        }
        if (a.y >= a.z) {
            return d.y > 0.0 ? 2 : 3;
        }
        return d.z > 0.0 ? 4 : 5;
    }

    float2 gxFaceUV(int face, float3 d) {
        float3 a = abs(d);
        if (face < 2) {
            return d.yz / a.x;
        }
        if (face < 4) {
            return d.xz / a.y;
        }
        return d.xy / a.z;
    }

    float3 gxStarLayer(float3 dir, float cells, float chance, float bright, uint salt, float pixel) {
        int face = gxFace(dir);
        float2 g = (gxFaceUV(face, dir) * 0.5 + 0.5) * cells;
        float2 cell = floor(g);
        uint id = uint(face) * 1000003u + uint(cell.y) * 4099u + uint(cell.x);
        if (gxRandom(salt, id, 0u, 1u) > chance) {
            return float3(0.0, 0.0, 0.0);
        }
        float cellPixels = 2.0 / (cells * pixel);
        float2 at = cell + float2(0.18, 0.18) + float2(gxRandom(salt, id, 0u, 2u), gxRandom(salt, id, 0u, 3u)) * 0.64;
        float3 star = normalize(gxFaceDirection(face, at / cells * 2.0 - 1.0));
        float r = length(dir - star) / pixel;
        float m = gxRandom(salt, id, 0u, 4u);
        float flux = bright * m * m * m * m * m * m;
        float sigma = 0.7 * (1.0 + 0.5 * log(1.0 + flux * 3.0));
        float k = exp(-0.5 * r * r / (sigma * sigma)) * flux / (GX_TAU * sigma * sigma) * smoothstep(5.0, 9.0, cellPixels);
        float hue = gxRandom(salt, id, 0u, 5u);
        float3 tint = hue < 0.15 ? float3(0.66, 0.76, 1.0) : (hue < 0.6 ? float3(1.0, 0.95, 0.88) : float3(1.0, 0.76, 0.52));
        return tint * k;
    }

    float3 gxFarGalaxies(float3 dir, float cells, float chance, uint salt, float pixel) {
        int face = gxFace(dir);
        float2 g = (gxFaceUV(face, dir) * 0.5 + 0.5) * cells;
        float2 cell = floor(g);
        uint id = uint(face) * 1000003u + uint(cell.y) * 4099u + uint(cell.x);
        if (gxRandom(salt, id, 0u, 1u) > chance) {
            return float3(0.0, 0.0, 0.0);
        }
        float2 at = cell + float2(0.25, 0.25) + float2(gxRandom(salt, id, 0u, 2u), gxRandom(salt, id, 0u, 3u)) * 0.5;
        float3 centre = normalize(gxFaceDirection(face, at / cells * 2.0 - 1.0));
        float size = 0.0008 + 0.0032 * pow(gxRandom(salt, id, 0u, 4u), 2.5);
        float3 offset = dir - centre;
        if (length(offset) > size * 7.0) {
            return float3(0.0, 0.0, 0.0);
        }
        float3 helper = abs(centre.y) < 0.9 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
        float3 e1 = normalize(cross(helper, centre));
        float3 e2 = cross(centre, e1);
        float angle = GX_TAU * gxRandom(salt, id, 0u, 5u);
        float x = dot(offset, e1);
        float y = dot(offset, e2);
        float xr = x * cos(angle) + y * sin(angle);
        float yr = -x * sin(angle) + y * cos(angle);
        float kind = gxRandom(salt, id, 0u, 6u);
        float axis = kind < 0.6 ? 0.18 + 0.7 * gxRandom(salt, id, 0u, 7u) : 0.55 + 0.4 * gxRandom(salt, id, 0u, 7u);
        float rho = sqrt(xr * xr + (yr / axis) * (yr / axis)) / size;
        float level = 0.02 + 0.1 * pow(gxRandom(salt, id, 0u, 8u), 3.0);
        float blur = max(pixel / size, 0.0001);
        float rs = sqrt(rho * rho + blur * blur);
        if (kind < 0.6) {
            return (float3(0.72, 0.8, 1.0) * exp(-rs) + float3(1.0, 0.82, 0.6) * (0.8 * exp(-rs * 4.0))) * level;
        }
        return float3(1.0, 0.8, 0.58) * (level * 1.6 * exp(-3.0 * (sqrt(rs) - 0.3)) * 0.12);
    }

    float3 gxSky(FRAME_ARGS GX_ARGS float2 ndc) {
        float3 dir = viewRay(F_PASS ndc);
        float pixel = 2.0 * F.forward.w * F.viewport.w;
        float3 c = float3(0.0006, 0.0007, 0.0011);
        c += gxStarLayer(dir, 70.0, 0.55, 6.0, 11u, pixel);
        c += gxStarLayer(dir, 180.0, 0.5, 0.8, 23u, pixel);
        c += gxStarLayer(dir, 420.0, 0.4, 0.15, 37u, pixel);
        c += gxFarGalaxies(dir, 24.0, 0.6, 51u, pixel);
        c += gxFarGalaxies(dir, 60.0, 0.45, 67u, pixel) * 0.5;
        return c * GX(GX_PASS_ROW + 3).x;
    }
    """

    static let metal = """
    constexpr sampler gxLinear(filter::linear, address::clamp_to_edge);

    kernel void gx_step(constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]], device float4 *state [[buffer(4)]],
                        constant uint &items [[buffer(30)]], uint id [[thread_position_in_grid]]) {
        if (id >= items) {
            return;
        }
        GxStar s = gxAdvance(F, P, id, state[id * 3u], state[id * 3u + 1u], state[id * 3u + 2u]);
        state[id * 3u] = s.a;
        state[id * 3u + 1u] = s.b;
        state[id * 3u + 2u] = s.c;
    }

    struct GxSpriteOut {
        float4 clip [[position]];
        float2 corner;
        float4 colour;
    };

    vertex GxSpriteOut gx_sprite_vertex(uint vid [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                        const device float4 *S [[buffer(4)]]) {
        float4 pass = P[GX_PASS_ROW];
        uint slot = vid / 6u;
        float at = pass.x + float(slot);
        GxSpriteOut o;
        o.clip = float4(2.0, 2.0, 2.0, 1.0);
        o.corner = float2(0.0, 0.0);
        o.colour = float4(0.0, 0.0, 0.0, 0.0);
        if (at >= pass.x + pass.y) {
            return o;
        }
        uint id = uint(at + 0.5);
        GxSprite s = gxSprite(F, P, id, int(vid - slot * 6u), S[id * 3u], S[id * 3u + 1u], S[id * 3u + 2u]);
        o.clip = s.clip;
        o.corner = s.corner;
        o.colour = s.colour;
        return o;
    }

    fragment float4 gx_light_fragment(GxSpriteOut in [[stage_in]]) {
        return float4(in.colour.xyz * gxShape(in.corner), 0.0);
    }

    fragment float4 gx_tent_fragment(GxSpriteOut in [[stage_in]]) {
        return float4(in.colour.xyz * gxTent(in.corner), 0.0);
    }

    fragment float4 gx_count_fragment(GxSpriteOut in [[stage_in]]) {
        return float4(gxTent(in.corner), 0.0, 0.0, 0.0);
    }

    struct GxScreenOut {
        float4 clip [[position]];
        float2 ndc;
    };

    vertex GxScreenOut gx_screen_vertex(uint vid [[vertex_id]]) {
        float2 corners[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
        GxScreenOut o;
        o.clip = float4(corners[vid], 1.0, 1.0);
        o.ndc = corners[vid];
        return o;
    }

    fragment float4 gx_sky_fragment(GxScreenOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        return float4(gxSky(F, P, in.ndc), 0.0);
    }

    fragment float4 gx_pack_fragment(GxScreenOut in [[stage_in]], texture2d<float> light [[texture(7)]], texture2d<float> count [[texture(8)]]) {
        uint2 at = uint2(in.clip.xy);
        return min(float4(light.read(at).xyz, count.read(at).x * (1.0 / 256.0)), float4(30000.0, 30000.0, 30000.0, 30000.0));
    }

    fragment float4 gx_down_fragment(GxScreenOut in [[stage_in]], texture2d<float> source [[texture(7)]]) {
        uint2 at = uint2(in.clip.xy) * 2u;
        uint2 top = uint2(source.get_width() - 1u, source.get_height() - 1u);
        return 0.25 * (source.read(min(at, top)) + source.read(min(at + uint2(1u, 0u), top)) + source.read(min(at + uint2(0u, 1u), top)) +
                       source.read(min(at + uint2(1u, 1u), top)));
    }

    float4 gxCubic(texture2d<float> t, float2 uv) {
        float2 size = float2(float(t.get_width()), float(t.get_height()));
        float2 p = uv * size - 0.5;
        float2 i = floor(p);
        float2 f = p - i;
        float2 w0 = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0;
        float2 w1 = (4.0 - 6.0 * f * f + 3.0 * f * f * f) / 6.0;
        float2 w3 = f * f * f / 6.0;
        float2 w2 = 1.0 - w0 - w1 - w3;
        float2 g0 = w0 + w1;
        float2 g1 = w2 + w3;
        float2 h0 = (i - 0.5 + w1 / max(g0, float2(0.0001, 0.0001))) / size;
        float2 h1 = (i + 1.5 + w3 / max(g1, float2(0.0001, 0.0001))) / size;
        return g0.y * (g0.x * t.sample(gxLinear, float2(h0.x, h0.y)) + g1.x * t.sample(gxLinear, float2(h1.x, h0.y))) +
               g1.y * (g0.x * t.sample(gxLinear, float2(h0.x, h1.y)) + g1.x * t.sample(gxLinear, float2(h1.x, h1.y)));
    }

    fragment float4 gx_smooth_fragment(GxScreenOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                       texture2d<float> l0 [[texture(7)]], texture2d<float> l1 [[texture(8)]], texture2d<float> l2 [[texture(9)]],
                                       texture2d<float> l3 [[texture(10)]]) {
        float2 uv = in.clip.xy * F.viewport.zw;
        float4 a0 = l0.sample(gxLinear, uv);
        return float4(gxBlend(P, a0, gxCubic(l1, uv), gxCubic(l2, uv), gxCubic(l3, uv)), 0.0);
    }
    """

    static let glsl = """
    uniform sampler2D featureTexture0;
    uniform sampler2D featureTexture1;
    uniform sampler2D featureTexture2;
    uniform sampler2D featureTexture3;
    #ifdef STEP_STAGE
    void gx_step(int id, vec4 inA, vec4 inB, vec4 inC, out vec4 outA, out vec4 outB, out vec4 outC) {
        GxStar s = gxAdvance(uint(id), inA, inB, inC);
        outA = s.a;
        outB = s.b;
        outC = s.c;
    }
    #endif
    #ifdef VERTEX_STAGE
    out vec2 gxCornerOut;
    out vec4 gxColourOut;
    out vec2 gxNdcOut;
    void gx_sprite_vertex() {
        vec4 pass = GX(GX_PASS_ROW);
        int slot = gl_VertexID / 6;
        float at = pass.x + float(slot);
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        gxCornerOut = vec2(0.0);
        gxColourOut = vec4(0.0);
        if (at >= pass.x + pass.y) {
            return;
        }
        int id = int(at + 0.5);
        GxSprite s = gxSprite(uint(id), gl_VertexID - slot * 6, texelFetch(state0, id * 3), texelFetch(state0, id * 3 + 1), texelFetch(state0, id * 3 + 2));
        gl_Position = s.clip;
        gxCornerOut = s.corner;
        gxColourOut = s.colour;
    }
    void gx_screen_vertex() {
        vec2 corners[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
        gxNdcOut = corners[gl_VertexID];
        gl_Position = vec4(gxNdcOut, 1.0, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 gxCornerOut;
    in vec4 gxColourOut;
    in vec2 gxNdcOut;
    out vec4 result;
    vec4 gxCubic(sampler2D t, vec2 uv) {
        vec2 size = vec2(textureSize(t, 0));
        vec2 p = uv * size - 0.5;
        vec2 i = floor(p);
        vec2 f = p - i;
        vec2 w0 = (1.0 - f) * (1.0 - f) * (1.0 - f) / 6.0;
        vec2 w1 = (4.0 - 6.0 * f * f + 3.0 * f * f * f) / 6.0;
        vec2 w3 = f * f * f / 6.0;
        vec2 w2 = 1.0 - w0 - w1 - w3;
        vec2 g0 = w0 + w1;
        vec2 g1 = w2 + w3;
        vec2 h0 = (i - 0.5 + w1 / max(g0, vec2(0.0001))) / size;
        vec2 h1 = (i + 1.5 + w3 / max(g1, vec2(0.0001))) / size;
        return g0.y * (g0.x * texture(t, vec2(h0.x, h0.y)) + g1.x * texture(t, vec2(h1.x, h0.y))) +
               g1.y * (g0.x * texture(t, vec2(h0.x, h1.y)) + g1.x * texture(t, vec2(h1.x, h1.y)));
    }
    void gx_light_fragment() {
        result = vec4(gxColourOut.xyz * gxShape(gxCornerOut), 0.0);
    }
    void gx_tent_fragment() {
        result = vec4(gxColourOut.xyz * gxTent(gxCornerOut), 0.0);
    }
    void gx_count_fragment() {
        result = vec4(gxTent(gxCornerOut), 0.0, 0.0, 0.0);
    }
    void gx_sky_fragment() {
        result = vec4(gxSky(gxNdcOut), 0.0);
    }
    void gx_pack_fragment() {
        ivec2 at = ivec2(gl_FragCoord.xy);
        result = min(vec4(texelFetch(featureTexture0, at, 0).xyz, texelFetch(featureTexture1, at, 0).x * (1.0 / 256.0)), vec4(30000.0));
    }
    void gx_down_fragment() {
        ivec2 at = ivec2(gl_FragCoord.xy) * 2;
        ivec2 top = textureSize(featureTexture0, 0) - ivec2(1, 1);
        result = 0.25 * (texelFetch(featureTexture0, min(at, top), 0) + texelFetch(featureTexture0, min(at + ivec2(1, 0), top), 0) +
                         texelFetch(featureTexture0, min(at + ivec2(0, 1), top), 0) + texelFetch(featureTexture0, min(at + ivec2(1, 1), top), 0));
    }
    void gx_smooth_fragment() {
        vec2 uv = gl_FragCoord.xy * F.viewport.zw;
        vec4 a0 = texture(featureTexture0, uv);
        result = vec4(gxBlend(a0, gxCubic(featureTexture1, uv), gxCubic(featureTexture2, uv), gxCubic(featureTexture3, uv)), 0.0);
    }
    #endif
    """

    static var metalSource: String { [metalHead, common, metal].joined(separator: "\n") }
    static var glslSource: String { [glslHead, common, glsl].joined(separator: "\n") }
}
