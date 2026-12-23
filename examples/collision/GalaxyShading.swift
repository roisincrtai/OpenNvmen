enum GalaxyShading {
    static let metalHead = """
    #define GX_ARGS constant float4 *P,
    #define GX_PASS P,
    #define GX(i) P[i]
    #define GX_ATAN2(y, x) atan2(y, x)
    """

    static let glslHead = """
    #define uint3 uvec3
    #define int3 ivec3
    #ifdef STEP_STAGE
    layout(std140) uniform FeatureBlock0 { vec4 v[1024]; } GXB;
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
    #define GX_SAMPLES 32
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
        return 8 + 12 * g;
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
            float s = sqrt(gxRandom(seed, id, 0u, 1u) * 0.98 + 0.001);
            float a = r1.z;
            float radius = clamp(a * s / (1.0 - s), a * 0.05, a * 8.0);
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

    float3 gxPull(GX_ARGS float3 p, int k, int g) {
        float gravity = GX(0).x;
        float3 a = GX(GX_SAMPLES + 3 * k).xyz;
        float3 b = GX(GX_SAMPLES + 3 * k + 1).xyz;
        float4 push = GX(GX_SAMPLES + 3 * k + 2);
        float3 pull = gxField(GX_PASS 0, p - a, gravity) + gxField(GX_PASS 1, p - b, gravity);
        return abs(push.w - float(g)) < 0.5 ? pull + push.xyz * GX_FOLLOW : pull;
    }

    struct GxLook {
        float4 colour;
        float disturbance;
    };

    GxLook gxAppearance(GX_ARGS uint id, int g, int pop, float3 p, float3 v) {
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
        float lum = min(0.4 * pow(max(1.0 - gxRandom(seed, id, 0u, 20u), 0.0001), -0.6), 30.0);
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
            colour = mix(float3(1.0, 0.6, 0.3), float3(1.0, 0.76, 0.5), tone) * lum;
        } else if (pop == 1) {
            float3 old = mix(float3(1.0, 0.64, 0.34), float3(1.0, 0.84, 0.66), tone);
            old = mix(old, float3(0.88, 0.92, 1.0), 0.3 * smoothstep(0.0, 3.0 * rd, radius) * tone);
            colour = old * (lum * (1.0 + 0.35 * arm * cos(psi)));
        } else if (pop == 2) {
            float young = smoothstep(-0.25, 0.05, psi) * exp(-max(psi - 0.05, 0.0) / 0.8);
            float lit = arm * young;
            float cycle = floor(t / 6.0 + tone * 7.0);
            float burst = disturbance * (0.35 + 1.6 * near) * step(0.55, gxRandom(seed, id, uint(max(cycle, 0.0)), 22u));
            float shine = 0.12 + 3.5 * lit + 2.0 * burst;
            colour = mix(float3(0.82, 0.88, 1.0), float3(0.42, 0.58, 1.0), clamp(lit + burst, 0.0, 1.0)) * (lum * shine);
            float hii = (psi - 0.18) / 0.2;
            aux = arm * exp(-hii * hii) * step(0.6, tone) + burst * step(0.75, tone);
        } else {
            float lane = (psi + 0.32) / 0.26;
            float ring = (radius - 1.3 * rd) / (1.1 * rd);
            aux = (0.05 + 0.85 * exp(-lane * lane) * zone * r5.z + 0.25 * exp(-ring * ring)) * calm + 0.12 * disturbance;
            aux *= 1.0 - 0.7 * smoothstep(0.8, 1.3, radius / extent);
        }
        GxLook o;
        o.colour = float4(colour * bright, aux);
        o.disturbance = disturbance;
        return o;
    }

    struct GxStar {
        float4 a;
        float4 b;
        float4 c;
    };

    GxStar gxAdvance(GX_ARGS uint id, float4 s0, float4 s1, float4 s2) {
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
        GxLook look = gxAppearance(GX_PASS id, g, pop, p, v);
        GxStar o;
        o.a = float4(p, epoch);
        o.b = float4(v, look.disturbance);
        o.c = look.colour;
        return o;
    }

    struct GxSprite {
        float4 clip;
        float2 corner;
        float4 colour;
    };

    GxSprite gxSprite(FRAME_ARGS GX_ARGS uint id, int k, float4 s0, float4 s2) {
        GxSprite o;
        o.corner = gxCorner(k);
        o.clip = float4(2.0, 2.0, 2.0, 1.0);
        o.colour = float4(0.0, 0.0, 0.0, 0.0);
        if (abs(s0.w - GX(0).w) > 0.5) {
            return o;
        }
        float4 pass = GX(32);
        float4 q = GX(33);
        float4 q2 = GX(34);
        int kind = int(pass.w + 0.5);
        float3 p = s0.xyz;
        float4 clip = F.viewProjection * float4(p, 1.0);
        if (clip.w < 0.05) {
            return o;
        }
        float away = max(length(p - F.eye.xyz), 0.05);
        float worldPixel = away * 2.0 * F.forward.w * F.viewport.w;
        float sigma = 1.0;
        float3 rgb = float3(0.0, 0.0, 0.0);
        float alpha = 0.0;
        if (kind == 0) {
            float3 f = s2.xyz * (q.x / (away * away));
            float peak = max(f.x, max(f.y, f.z));
            if (peak < 0.00002) {
                return o;
            }
            sigma = q.z * clamp(1.0 + 0.3 * log(max(peak * 8.0, 1.0)), 1.0, 3.0);
            rgb = f / (GX_TAU * sigma * sigma);
        } else if (kind == 1) {
            int g = gxGalaxy(GX_PASS float(id));
            float shrink = gxPopulation(GX_PASS g, float(id)) == 0 ? 0.4 : 1.0;
            sigma = clamp(q.w * shrink / worldPixel, 1.5, 28.0);
            rgb = s2.xyz * (q.y * pass.z / (away * away)) / (GX_TAU * sigma * sigma);
        } else if (kind == 2) {
            if (s2.w < 0.01) {
                return o;
            }
            sigma = clamp(q2.x / worldPixel, 1.2, 32.0);
            alpha = clamp(s2.w * q2.y, 0.0, 0.9);
            rgb = float3(0.010, 0.006, 0.0035) * alpha;
        } else {
            if (s2.w < 0.03) {
                return o;
            }
            sigma = clamp(q2.z / worldPixel, 0.9, 8.0);
            rgb = float3(1.0, 0.36, 0.56) * (q2.w * s2.w / (away * away)) / (GX_TAU * sigma * sigma);
        }
        float span = 2.5 * sigma;
        o.clip = clip + float4(o.corner.x * span * 2.0 * F.viewport.z * clip.w, o.corner.y * span * 2.0 * F.viewport.w * clip.w, 0.0, 0.0);
        o.colour = float4(rgb, alpha);
        return o;
    }

    float gxShape(float2 corner) {
        float r2 = dot(corner, corner);
        float edge = max(1.0 - r2, 0.0);
        return exp(-3.125 * r2) * edge * edge;
    }

    struct GxBulge {
        float4 clip;
        float2 offset;
        float4 shape;
    };

    GxBulge gxBulgeQuad(FRAME_ARGS GX_ARGS int vid) {
        int g = vid / 6;
        int b = gxBase(g);
        float a = GX(b + 1).z;
        float bright = GX(b + 8).z;
        float3 centre = g == 0 ? GX(2).xyz : GX(4).xyz;
        float2 c = gxCorner(vid - g * 6);
        float reach = 7.0 * a;
        float away = max(length(centre - F.eye.xyz), 0.05);
        float worldPixel = away * 2.0 * F.forward.w * F.viewport.w;
        float3 world = centre + F.right.xyz * (c.x * reach) + F.up.xyz * (c.y * reach);
        GxBulge o;
        o.clip = F.viewProjection * float4(world, 1.0);
        o.offset = c * reach;
        o.shape = float4(1.8 * a, GX(35).x * bright, max(0.03 * a, 1.1 * worldPixel), reach);
        if (dot(centre - F.eye.xyz, F.forward.xyz) < 0.05) {
            o.clip = float4(2.0, 2.0, 2.0, 1.0);
        }
        return o;
    }

    float3 gxBulgeLight(float2 offset, float4 shape, float nucleus) {
        float s = length(offset);
        float soft = sqrt(s * s + 0.0009 * shape.x * shape.x);
        float edge = max(1.0 - (s * s) / (shape.w * shape.w), 0.0);
        float profile = shape.y * exp(-7.67 * (pow(soft / shape.x, 0.25) - 1.0)) * edge * edge;
        float spot = nucleus * exp(-0.5 * s * s / (shape.z * shape.z));
        return float3(1.0, 0.74, 0.46) * profile + float3(1.0, 0.9, 0.78) * spot;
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
        return c * GX(35).z;
    }
    """

    static let metal = """
    kernel void gx_step(constant float4 *P [[buffer(3)]], device float4 *state [[buffer(4)]], constant uint &items [[buffer(30)]],
                        uint id [[thread_position_in_grid]]) {
        if (id >= items) {
            return;
        }
        GxStar s = gxAdvance(P, id, state[id * 3u], state[id * 3u + 1u], state[id * 3u + 2u]);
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
        float4 pass = P[32];
        uint slot = vid / 6u;
        float at = pass.x + float(slot) * pass.z;
        GxSpriteOut o;
        o.clip = float4(2.0, 2.0, 2.0, 1.0);
        o.corner = float2(0.0, 0.0);
        o.colour = float4(0.0, 0.0, 0.0, 0.0);
        if (at >= pass.x + pass.y) {
            return o;
        }
        uint id = uint(at + 0.5);
        GxSprite s = gxSprite(F, P, id, int(vid - slot * 6u), S[id * 3u], S[id * 3u + 2u]);
        o.clip = s.clip;
        o.corner = s.corner;
        o.colour = s.colour;
        return o;
    }

    fragment float4 gx_light_fragment(GxSpriteOut in [[stage_in]]) {
        return float4(in.colour.xyz * gxShape(in.corner), 0.0);
    }

    fragment float4 gx_dust_fragment(GxSpriteOut in [[stage_in]]) {
        float k = gxShape(in.corner);
        return float4(in.colour.xyz * k, in.colour.w * k);
    }

    struct GxBulgeOut {
        float4 clip [[position]];
        float2 offset;
        float4 shape;
    };

    vertex GxBulgeOut gx_bulge_vertex(uint vid [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        GxBulge b = gxBulgeQuad(F, P, int(vid));
        GxBulgeOut o;
        o.clip = b.clip;
        o.offset = b.offset;
        o.shape = b.shape;
        return o;
    }

    fragment float4 gx_bulge_fragment(GxBulgeOut in [[stage_in]], constant float4 *P [[buffer(3)]]) {
        return float4(gxBulgeLight(in.offset, in.shape, P[35].y), 0.0);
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
    """

    static let glsl = """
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
    out vec2 gxOffsetOut;
    out vec4 gxShapeOut;
    out vec2 gxNdcOut;
    void gx_sprite_vertex() {
        vec4 pass = GX(32);
        int slot = gl_VertexID / 6;
        float at = pass.x + float(slot) * pass.z;
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        gxCornerOut = vec2(0.0);
        gxColourOut = vec4(0.0);
        if (at >= pass.x + pass.y) {
            return;
        }
        int id = int(at + 0.5);
        GxSprite s = gxSprite(uint(id), gl_VertexID - slot * 6, texelFetch(state0, id * 3), texelFetch(state0, id * 3 + 2));
        gl_Position = s.clip;
        gxCornerOut = s.corner;
        gxColourOut = s.colour;
    }
    void gx_bulge_vertex() {
        GxBulge b = gxBulgeQuad(gl_VertexID);
        gl_Position = b.clip;
        gxOffsetOut = b.offset;
        gxShapeOut = b.shape;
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
    in vec2 gxOffsetOut;
    in vec4 gxShapeOut;
    in vec2 gxNdcOut;
    out vec4 result;
    void gx_light_fragment() {
        result = vec4(gxColourOut.xyz * gxShape(gxCornerOut), 0.0);
    }
    void gx_dust_fragment() {
        float k = gxShape(gxCornerOut);
        result = vec4(gxColourOut.xyz * k, gxColourOut.w * k);
    }
    void gx_bulge_fragment() {
        result = vec4(gxBulgeLight(gxOffsetOut, gxShapeOut, GX(35).y), 0.0);
    }
    void gx_sky_fragment() {
        result = vec4(gxSky(gxNdcOut), 0.0);
    }
    #endif
    """

    static var metalSource: String { [metalHead, common, metal].joined(separator: "\n") }
    static var glslSource: String { [glslHead, common, glsl].joined(separator: "\n") }
}
