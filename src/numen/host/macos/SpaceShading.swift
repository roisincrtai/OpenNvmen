enum SpaceShading {
    static let types = """
    struct Space {
        float4 stars;
        float4 band;
        float4 nebulaInner;
        float4 nebulaOuter;
        float4 nebulaDust;
        float4 ambient;
        float4 light;
        float4 lightPosition;
        float4 bloom;
        float4 flare;
        float4 flareSource;
        float4 sunDisc;
        float4 spare0;
        float4 spare1;
        float4 spare2;
        float4 spare3;
    };

    struct Look {
        float4 primary;
        float4 secondary;
        float4 accent;
        float4 glow;
        float4 haze;
        float4 point;
        float4 motion;
        float4 shape;
    };

    struct LookPlaced {
        float3 world;
        float3 local;
        float3 normal;
        float3 localNormal;
        float3 albedo;
        float4 material;
        float4 extra;
    };
    """

    static let functions = """
    #define LOOK_NONE 0.0
    #define LOOK_EMISSIVE 1.0
    #define LOOK_STAR 2.0
    #define LOOK_GAS_GIANT 3.0
    #define LOOK_ROCKY 4.0
    #define LOOK_PLANET 5.0
    #define LOOK_MACHINE 6.0
    #define LOOK_CORONA 7.0
    #define LOOK_GLOW 8.0
    #define LOOK_PLASMA 9.0
    #define LOOK_ATMOSPHERE 10.0
    #define LOOK_RING 11.0
    #define LOOK_PARTICLES 12.0
    #define LOOK_STREAK 13.0
    #define LOOK_SHIELD 14.0

    bool isKind(float kind, float wanted) {
        return abs(kind - wanted) < 0.5;
    }

    float3 blend3(float3 a, float3 b, float t) {
        return a + (b - a) * t;
    }

    float wrapValue(float x, float y) {
        return x - y * floor(x / y);
    }

    uint mixBits(uint x) {
        x = x * 747796405u + 2891336453u;
        x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
        return (x >> 22u) ^ x;
    }

    float cellHash(float3 cell) {
        int3 c = int3(cell) + int3(1048576, 1048576, 1048576);
        uint3 q = uint3(c);
        uint h = mixBits(q.x * 1597334677u ^ q.y * 3812015801u ^ q.z * 2654435761u);
        return float(h >> 8u) * (1.0 / 16777216.0);
    }

    float valueNoise(float3 x) {
        float3 i = floor(x);
        float3 f = x - i;
        float3 u = f * f * (float3(3.0) - 2.0 * f);
        float a = cellHash(i);
        float b = cellHash(i + float3(1.0, 0.0, 0.0));
        float c = cellHash(i + float3(0.0, 1.0, 0.0));
        float d = cellHash(i + float3(1.0, 1.0, 0.0));
        float e = cellHash(i + float3(0.0, 0.0, 1.0));
        float g = cellHash(i + float3(1.0, 0.0, 1.0));
        float h = cellHash(i + float3(0.0, 1.0, 1.0));
        float k = cellHash(i + float3(1.0, 1.0, 1.0));
        float front = mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
        float back = mix(mix(e, g, u.x), mix(h, k, u.x), u.y);
        return mix(front, back, u.z) * 2.0 - 1.0;
    }

    float3 turnSolid(float3 p) {
        return float3(0.80 * p.y + 0.60 * p.z, -0.80 * p.x + 0.36 * p.y - 0.48 * p.z, -0.60 * p.x - 0.48 * p.y + 0.64 * p.z);
    }

    float solidFbm(float3 p, int octaves) {
        float sum = 0.0;
        float amplitude = 0.5;
        float3 q = p;
        for (int i = 0; i < octaves; i++) {
            sum += valueNoise(q) * amplitude;
            q = turnSolid(q) * 2.03 + float3(11.7, -4.3, 7.9);
            amplitude *= 0.5;
        }
        return sum;
    }

    float3 lookLightDirection(FRAME_ARGS SPACE_ARGS float3 p) {
        if (S.stars.x > 0.5 && S.light.w > 0.5) {
            return normalize(S.lightPosition.xyz - p);
        }
        return F.sun.xyz;
    }

    float3 lookRadiance(FRAME_ARGS SPACE_LAST) {
        return S.stars.x > 0.5 ? S.light.xyz : F.sunRadiance.xyz;
    }

    float3 lookAmbient(FRAME_ARGS SPACE_ARGS float3 n) {
        return S.stars.x > 0.5 ? S.ambient.xyz : skyAmbient(F_PASS n);
    }

    float modelScale(DRAW_LAST) {
        return length(D.model[0].xyz);
    }

    float3 toWorldDirection(DRAW_ARGS float3 v) {
        return normalize((D.model * float4(v, 0.0)).xyz);
    }

    float3 toLocalDirection(DRAW_ARGS float3 v) {
        return normalize(float3(dot(D.model[0].xyz, v), dot(D.model[1].xyz, v), dot(D.model[2].xyz, v)));
    }

    float3 litSurface(FRAME_ARGS SPACE_ARGS float3 p, float3 n, float3 albedo, float roughness, float metalness, float shade) {
        float3 v = normalize(F.eye.xyz - p);
        float3 l = lookLightDirection(F_PASS S_PASS p);
        float nl = max(dot(n, l), 0.0);
        float nv = max(dot(n, v), 0.0001);
        float3 f0 = blend3(float3(0.04), albedo, metalness);
        float3 h = normalize(v + l);
        float3 fresnel = schlick(f0, dot(v, h));
        float a = max(roughness * roughness, 0.002);
        float3 specular = fresnel * (ggx(max(dot(n, h), 0.0), a) * smith(nv, nl, roughness) / max(4.0 * nv * nl, 0.0001)) * nl;
        float3 diffuse = (float3(1.0) - fresnel) * (1.0 - metalness) * albedo / PI * nl;
        float3 ambient = albedo * (1.0 - metalness * 0.6) * lookAmbient(F_PASS S_PASS n);
        return (diffuse + specular) * lookRadiance(F_PASS S_ONLY) * shade + ambient;
    }

    float3 starDots(float3 v, float cells, float chance, float seed, float pixel, float strength) {
        float3 a = abs(v);
        float2 uv;
        float face;
        float major;
        if (a.x >= a.y && a.x >= a.z) {
            uv = v.yz / a.x;
            face = v.x > 0.0 ? 0.0 : 1.0;
            major = a.x;
        } else if (a.y >= a.z) {
            uv = v.xz / a.y;
            face = v.y > 0.0 ? 2.0 : 3.0;
            major = a.y;
        } else {
            uv = v.xy / a.z;
            face = v.z > 0.0 ? 4.0 : 5.0;
            major = a.z;
        }
        float2 g = (uv * 0.5 + float2(0.5)) * cells;
        float2 cell = floor(g);
        float2 f = g - cell;
        float3 key = float3(cell, face * 4096.0 + seed);
        float present = cellHash(key);
        if (present > chance) {
            return float3(0.0);
        }
        float2 at = float2(0.2, 0.2) + float2(cellHash(key + float3(17.0, 0.0, 0.0)), cellHash(key + float3(0.0, 23.0, 0.0))) * 0.6;
        float footprint = max(pixel * cells * 0.5 / (major * major), 0.002);
        float d = length(f - at) / footprint;
        float bright = cellHash(key + float3(5.0, 9.0, 0.0));
        bright = 0.15 + 2.6 * bright * bright * bright * bright;
        float tint = cellHash(key + float3(31.0, 7.0, 3.0));
        float3 colour = tint < 0.33 ? float3(0.7, 0.8, 1.0) : (tint < 0.8 ? float3(1.0, 0.97, 0.92) : float3(1.0, 0.78, 0.55));
        return colour * (exp(-d * d * 1.4) * bright * strength);
    }

    float4 skyGlow(SPACE_ARGS float3 v) {
        float3 q = v * S.nebulaOuter.w + float3(S.nebulaDust.w, S.nebulaDust.w * 0.37, -S.nebulaDust.w * 0.71);
        float3 bend = float3(solidFbm(q * 1.3 + float3(3.1, 0.0, 0.0), 3), solidFbm(q * 1.3 + float3(0.0, 7.7, 0.0), 3),
                             solidFbm(q * 1.3 + float3(0.0, 0.0, 5.3), 3));
        float3 w = q + bend * 0.75;
        float cloud = solidFbm(w, 5) * 0.5 + 0.5;
        float body = smoothstep(1.0 - S.nebulaInner.w, 1.0, cloud + 0.25 * S.nebulaInner.w);
        float hue = solidFbm(w * 0.6 + float3(9.0, 2.0, -4.0), 3) * 0.5 + 0.5;
        float3 nebula = blend3(S.nebulaOuter.xyz, S.nebulaInner.xyz, smoothstep(0.25, 0.75, hue)) * (body * body * 1.6 + body * 0.25);
        float lanes = smoothstep(0.52, 0.78, solidFbm(w * 2.4 + float3(-2.0, 5.0, 1.0), 4) * 0.5 + 0.5);
        float across = dot(v, S.band.xyz);
        float band = exp(-across * across * 14.0) * S.band.w;
        float milky = band * (0.55 + 0.45 * (solidFbm(v * 7.0 + float3(S.stars.w), 4) * 0.5 + 0.5));
        float3 glow = (nebula + float3(0.55, 0.6, 0.75) * milky * 0.35) * S.ambient.w;
        float dim = 1.0 - lanes * 0.85 * max(body, band);
        return float4(glow * dim + S.nebulaDust.xyz * lanes * body, dim);
    }

    float3 bakeDirection(float face, float2 st) {
        float2 c = st * 2.0 - float2(1.0);
        if (face < 0.5) {
            return normalize(float3(1.0, -c.y, -c.x));
        }
        if (face < 1.5) {
            return normalize(float3(-1.0, -c.y, c.x));
        }
        if (face < 2.5) {
            return normalize(float3(c.x, 1.0, c.y));
        }
        if (face < 3.5) {
            return normalize(float3(c.x, -1.0, -c.y));
        }
        if (face < 4.5) {
            return normalize(float3(c.x, -c.y, 1.0));
        }
        return normalize(float3(-c.x, -c.y, -1.0));
    }

    float3 skyFinish(FRAME_ARGS SPACE_ARGS float3 v, float4 glow) {
        float pixel = 2.0 * F.forward.w * F.viewport.w;
        float across = dot(v, S.band.xyz);
        float band = exp(-across * across * 14.0) * S.band.w;
        float3 stars = starDots(v, 70.0, 0.16 * S.stars.y, S.stars.w, pixel, 1.0);
        stars += starDots(v, 220.0, (0.05 + 0.3 * band) * S.stars.y, S.stars.w + 97.0, pixel, 0.3);
        stars += starDots(v, 560.0, band * 0.3 * S.stars.y, S.stars.w + 211.0, pixel, 0.1 + band * 0.08);
        float3 sky = glow.xyz + stars * (S.stars.z * glow.w);
        if (S.sunDisc.w > 0.0) {
            float mu = dot(v, S.sunDisc.xyz);
            float edge = S.lightPosition.w;
            float inside = smoothstep(edge - (1.0 - edge) * 0.3, edge + (1.0 - edge) * 0.3, mu);
            float halo = pow(max(mu, 0.0), 900.0) * 0.6 + pow(max(mu, 0.0), 60.0) * 0.03;
            sky += S.light.xyz * (inside * S.sunDisc.w + halo);
        }
        return sky;
    }

    float3 starSurface(FRAME_ARGS SPACE_ARGS LOOK_ARGS float3 local, float3 n, float3 p) {
        float3 d = normalize(local);
        float t = F.eye.w * K.motion.x;
        float3 q = d * K.secondary.w + float3(K.accent.w, K.accent.w * 0.61, -K.accent.w * 0.37);
        float large = solidFbm(q + float3(0.0, t * 0.02, t * 0.013), 4);
        float cellsA = valueNoise(q * 7.0 + float3(t * 0.19, -t * 0.15, t * 0.11));
        float cellsB = valueNoise(q * 17.0 - float3(t * 0.27, t * 0.21, -t * 0.23));
        float lanes = smoothstep(0.0, 0.3, abs(cellsA)) * 0.7 + smoothstep(0.0, 0.3, abs(cellsB)) * 0.3;
        float spots = smoothstep(0.66, 0.8, solidFbm(q * 0.55 + float3(13.0, t * 0.004, 2.0), 3) * 0.5 + 0.5);
        float heat = clamp(0.5 + 0.55 * large + 0.35 * (lanes - 0.6), 0.0, 1.0);
        heat *= 1.0 - spots * 0.8;
        float3 colour = blend3(K.secondary.xyz, K.primary.xyz, heat) + K.accent.xyz * (heat * heat * heat * heat * 0.8);
        float3 v = normalize(F.eye.xyz - p);
        float mu = clamp(dot(n, v), 0.0, 1.0);
        float limb = 0.3 + 0.7 * pow(mu, 0.5);
        float faculae = smoothstep(0.25, 0.6, large) * (1.0 - smoothstep(0.0, 0.45, mu)) * 0.6;
        float pulse = 1.0 + K.motion.y * (0.6 * sin(t * 0.9) + 0.4 * sin(t * 2.3 + 1.7));
        return (colour * limb + K.accent.xyz * faculae) * (K.primary.w * pulse);
    }

    float coronaLight(FRAME_ARGS LOOK_ARGS float2 corner, float size) {
        float r = length(corner);
        float x = r * size / max(K.point.w, 0.0001);
        if (x < 0.9 || r > 1.0) {
            return 0.0;
        }
        float t = F.eye.w * K.motion.x;
        float ang = ATAN2(corner.y, corner.x);
        float2 ring = float2(cos(ang), sin(ang));
        float rise = max(x - 1.0, 0.0);
        float streamers = valueNoise(float3(ring * 2.6, rise * 0.7 - t * 0.05) + float3(K.accent.w)) * 0.5 + 0.5;
        streamers = streamers * streamers * streamers;
        float wisps = valueNoise(float3(ring * 9.0, rise * 2.0 - t * 0.14) + float3(K.accent.w + 5.0)) * 0.5 + 0.5;
        float inner = exp(-rise * 4.5);
        float outer = exp(-rise * K.shape.x);
        float light = inner * 0.9 + outer * (0.25 + streamers * 1.4 + wisps * wisps * 0.4);
        float pulse = 1.0 + K.motion.y * (0.6 * sin(t * 0.9) + 0.4 * sin(t * 2.3 + 1.7));
        return light * smoothstep(0.94, 1.01, x) * (1.0 - smoothstep(0.7, 1.0, r)) * pulse;
    }

    float ringDensity(float inner, float outer, float scale, float seed, float r) {
        float u = (r - inner) / max(outer - inner, 0.0001);
        if (u < 0.0 || u > 1.0) {
            return 0.0;
        }
        float coarse = valueNoise(float3(u * scale, seed, 0.5)) * 0.5 + 0.5;
        float fine = valueNoise(float3(u * scale * 3.7, seed + 3.0, 1.5)) * 0.5 + 0.5;
        float gap = 0.05 + 0.95 * smoothstep(0.012, 0.03, abs(u - 0.58));
        float thin = 0.3 + 0.7 * smoothstep(0.004, 0.01, abs(u - 0.83));
        float edges = smoothstep(0.0, 0.05, u) * (1.0 - smoothstep(0.93, 1.0, u));
        return clamp(0.15 + coarse * 0.7 + fine * 0.35, 0.0, 1.0) * gap * thin * edges * (0.55 + 0.45 * smoothstep(0.1, 0.5, u));
    }

    float3 spin(float3 p, float3 axis, float angle) {
        float c = cos(angle);
        float s = sin(angle);
        return p * c + cross(axis, p) * s + axis * (dot(axis, p) * (1.0 - c));
    }

    float3 gasGiant(FRAME_ARGS DRAW_ARGS SPACE_ARGS LOOK_ARGS float3 local, float3 n, float3 p) {
        float3 d = normalize(local);
        float t = F.eye.w * K.motion.x;
        float turn = t * (0.02 + 0.012 * sin(d.y * 9.0));
        float c = cos(turn);
        float s = sin(turn);
        float3 q = float3(c * d.x - s * d.z, d.y, s * d.x + c * d.z);
        float seed = K.accent.w;
        float3 eye = normalize(float3(cos(seed * 1.7), -0.32, sin(seed * 1.7)));
        float storm = length(q - eye);
        if (storm < 0.22) {
            float w = 1.0 - storm / 0.22;
            q = spin(q, eye, w * w * (3.5 + 0.5 * sin(t * 0.3)));
        }
        float3 eye2 = normalize(float3(cos(seed * 3.1 + 2.0), 0.41, sin(seed * 3.1 + 2.0)));
        float storm2 = length(q - eye2);
        if (storm2 < 0.12) {
            float w = 1.0 - storm2 / 0.12;
            q = spin(q, eye2, -w * w * 4.0);
        }
        float warp = solidFbm(q * 3.0 + float3(seed), 4) * 0.08 + valueNoise(q * 11.0 + float3(seed)) * 0.015;
        float lat = q.y + warp;
        float b1 = sin(lat * K.secondary.w * PI) * 0.5 + 0.5;
        float b2 = sin(lat * K.secondary.w * 2.63 * PI + 1.3) * 0.5 + 0.5;
        float3 albedo = blend3(K.primary.xyz, K.secondary.xyz, smoothstep(0.2, 0.8, b1));
        albedo = blend3(albedo, K.accent.xyz, smoothstep(0.55, 0.95, b2) * 0.55);
        float oval = exp(-(storm / 0.11) * (storm / 0.11) * 2.0);
        albedo = blend3(albedo, K.glow.xyz, oval * 0.75);
        albedo *= 0.72 + 0.28 * (1.0 - pow(abs(d.y), 6.0));
        float3 l = lookLightDirection(F_PASS S_PASS p);
        float nl = dot(n, l);
        float lit = max(nl, 0.0) * smoothstep(-0.06, 0.12, nl);
        float3 ll = toLocalDirection(D_PASS l);
        float shade = 1.0;
        if (abs(ll.y) > 0.0001) {
            float along = -local.y / ll.y;
            if (along > 0.0) {
                float3 hit = local + ll * along;
                shade = 1.0 - ringDensity(K.point.w, K.shape.x, K.haze.w, seed, length(hit.xz)) * K.glow.w;
            }
        }
        float3 v = normalize(F.eye.xyz - p);
        float rim = pow(1.0 - max(dot(n, v), 0.0), 4.0) * smoothstep(-0.2, 0.3, nl);
        float3 radiance = lookRadiance(F_PASS S_ONLY);
        return albedo * radiance * (lit * shade / PI * 2.2) + K.haze.xyz * radiance * rim * 0.5 + albedo * lookAmbient(F_PASS S_PASS n);
    }

    float4 crater(float3 x, float chance) {
        float3 cell = floor(x);
        float3 f = x - cell;
        float present = cellHash(cell + float3(41.0, 3.0, 17.0));
        if (present > chance) {
            return float4(0.0);
        }
        float3 centre = float3(0.3) + float3(cellHash(cell), cellHash(cell + float3(7.0, 0.0, 0.0)), cellHash(cell + float3(0.0, 0.0, 13.0))) * 0.4;
        float radius = 0.1 + 0.17 * cellHash(cell + float3(3.0, 5.0, 7.0));
        float3 offset = f - centre;
        float dist = length(offset) / radius;
        if (dist > 1.5) {
            return float4(0.0);
        }
        float height;
        float slope;
        if (dist < 1.0) {
            height = (dist * dist - 1.0) * 0.6;
            slope = 1.2 * dist;
        } else {
            float k = 1.0 - (dist - 1.0) / 0.5;
            height = 0.22 * k * k;
            slope = -0.88 * k;
        }
        float3 g = offset / max(length(offset), 0.0001) * (slope / radius);
        return float4(g, height);
    }

    float3 rocky(FRAME_ARGS DRAW_ARGS SPACE_ARGS LOOK_ARGS float3 local, float3 n, float3 p, float shade) {
        float3 q = local * K.secondary.w + float3(K.accent.w);
        float3 albedo = blend3(K.primary.xyz, K.secondary.xyz, solidFbm(q * 0.8, 4) * 0.5 + 0.5);
        float mare = smoothstep(0.05, 0.3, solidFbm(q * 0.22 + float3(4.0, -2.0, 9.0), 3));
        albedo = blend3(albedo, K.accent.xyz, mare * 0.75);
        float4 big = crater(q * 1.3, 0.55);
        float4 mid = crater(q * 4.1 + float3(19.0), 0.6);
        float4 small = crater(q * 12.0 + float3(-7.0), 0.5);
        float3 g = big.xyz * 0.25 + mid.xyz * 0.12 + small.xyz * 0.05;
        float3 d = normalize(local);
        g = g - d * dot(g, d);
        float3 bumped = normalize(n - toWorldDirection(D_PASS g) * min(length(g), 2.0) * K.shape.y);
        albedo *= 1.0 + big.w * 0.25 + mid.w * 0.2 + small.w * 0.15;
        float3 l = lookLightDirection(F_PASS S_PASS p);
        float3 v = normalize(F.eye.xyz - p);
        float nl = max(dot(bumped, l), 0.0);
        float nv = max(dot(bumped, v), 0.0);
        float lunar = nl * (0.6 + 0.4 * 2.0 * nv / max(nl + nv, 0.001));
        return albedo * lookRadiance(F_PASS S_ONLY) * (lunar / PI * 1.6 * shade) + albedo * lookAmbient(F_PASS S_PASS bumped);
    }

    float3 planet(FRAME_ARGS SPACE_ARGS LOOK_ARGS float3 local, float3 n, float3 p) {
        float3 d = normalize(local);
        float t = F.eye.w * K.motion.x;
        float3 q = d * K.secondary.w + float3(K.accent.w);
        float height = solidFbm(q, 6);
        float sea = (K.glow.w - 0.5) * 0.5;
        float land = smoothstep(sea, sea + 0.035, height);
        float dry = solidFbm(q * 1.7 + float3(5.0), 3) * 0.5 + 0.5;
        float3 ground = blend3(K.primary.xyz, K.accent.xyz, smoothstep(0.35, 0.75, dry)) * (0.8 + 0.4 * clamp(height * 2.0, 0.0, 1.0));
        float3 ocean = K.secondary.xyz * (0.6 + 0.4 * smoothstep(sea - 0.4, sea, height));
        float ice = smoothstep(0.78, 0.86, abs(d.y) + height * 0.12);
        float3 albedo = blend3(blend3(ocean, ground, land), float3(0.85, 0.88, 0.92), ice);
        float3 cq = d * K.secondary.w * 1.4 + float3(t * 0.012, 0.0, -t * 0.007) + float3(31.0);
        float cloud = smoothstep(0.02, 0.4, solidFbm(cq + float3(solidFbm(cq * 2.0, 2) * 0.4), 5)) * K.shape.y;
        float3 l = lookLightDirection(F_PASS S_PASS p);
        float3 v = normalize(F.eye.xyz - p);
        float nl = dot(n, l);
        float day = max(nl, 0.0);
        float3 radiance = lookRadiance(F_PASS S_ONLY);
        float3 colour = blend3(albedo, float3(0.9, 0.92, 0.95), cloud) * radiance * (day / PI * 1.8);
        float3 h = normalize(v + l);
        float glint = pow(max(dot(n, h), 0.0), 80.0) * (1.0 - land) * (1.0 - cloud) * day;
        colour += radiance * glint * 0.25;
        float night = 1.0 - smoothstep(-0.12, 0.06, nl);
        float towns = smoothstep(0.55, 0.9, valueNoise(q * 23.0) * 0.5 + 0.5) * smoothstep(0.3, 0.7, valueNoise(q * 5.0) * 0.5 + 0.5);
        colour += K.glow.xyz * (towns * land * (1.0 - ice) * night * (1.0 - cloud * 0.8) * K.primary.w);
        float rim = pow(1.0 - max(dot(n, v), 0.0), 3.0) * smoothstep(-0.3, 0.4, nl);
        colour += K.haze.xyz * radiance * rim * 0.35;
        return colour + albedo * lookAmbient(F_PASS S_PASS n);
    }

    float3 panelCell(float2 uv, float seed) {
        float2 cell = floor(uv);
        float2 f = uv - cell;
        float scale = 1.0;
        float h = cellHash(float3(cell, seed));
        if (h < 0.62) {
            float2 sub = floor(f * 2.0);
            f = f * 2.0 - sub;
            cell = cell * 2.0 + sub;
            scale = 0.5;
            h = cellHash(float3(cell, seed + 1.0));
            if (h < 0.35) {
                sub = floor(f * 2.0);
                f = f * 2.0 - sub;
                cell = cell * 2.0 + sub;
                scale = 0.25;
                h = cellHash(float3(cell, seed + 2.0));
            }
        }
        float edge = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y)) * scale;
        return float3(h, edge, scale);
    }

    struct MachineLayer {
        float tone;
        float seam;
        float kind;
        float2 f;
        float scale;
    };

    MachineLayer machineLayer(float2 uv, float seed, float pixel) {
        MachineLayer o;
        float3 c = panelCell(uv, seed);
        float width = 0.035 * c.z + 0.008;
        o.tone = c.x;
        o.seam = 1.0 - smoothstep(width - pixel, width + pixel, c.y);
        float2 cell = floor(uv * (1.0 / c.z));
        o.f = uv * (1.0 / c.z) - cell;
        o.kind = cellHash(float3(cell, seed + 9.0));
        o.scale = c.z;
        return o;
    }

    float3 machine(FRAME_ARGS DRAW_ARGS SPACE_ARGS LOOK_ARGS float3 local, float3 localNormal, float3 n, float3 p, float lightsMask, float shade) {
        float t = F.eye.w * K.motion.x;
        float3 an = abs(localNormal);
        float2 base = an.x > an.y && an.x > an.z ? local.yz : (an.y > an.z ? local.xz : local.xy);
        float2 uv = base * K.secondary.w + float2(K.accent.w * 13.0);
        float pixel = max(length(DFDX(uv)), length(DFDY(uv)));
        MachineLayer a = machineLayer(uv, K.accent.w, pixel);
        float midFade = 1.0 - smoothstep(0.06, 0.2, pixel * 6.0);
        float fineFade = 1.0 - smoothstep(0.06, 0.2, pixel * 36.0);
        MachineLayer b = machineLayer(uv * 6.0 + float2(3.7, 1.3), K.accent.w + 31.0, pixel * 6.0);
        MachineLayer c = machineLayer(uv * 36.0 + float2(-8.1, 4.4), K.accent.w + 57.0, pixel * 36.0);
        float3 albedo = blend3(K.primary.xyz, K.secondary.xyz, step(0.78, a.tone)) * (0.7 + 0.45 * a.tone);
        albedo *= 1.0 + (b.tone - 0.5) * 0.25 * midFade + (c.tone - 0.5) * 0.18 * fineFade;
        float roughness = 0.35 + 0.4 * b.tone;
        float metal = 0.75;
        float3 emission = float3(0.0);
        float coarseFade = 1.0 - smoothstep(0.06, 0.2, pixel);
        a.seam *= coarseFade;
        float seam = max(a.seam, b.seam * 0.8 * midFade);
        float fineSeam = c.seam * 0.5 * fineFade;
        float speed = K.motion.x;
        if (a.kind < 0.1) {
            float slats = smoothstep(0.35, 0.65, abs(fract(a.f.x * 9.0) - 0.5) * 2.0);
            albedo *= 0.45 + 0.4 * blend3(float3(1.0), float3(slats), midFade).x;
            roughness = 0.6;
        } else if (a.kind < 0.17) {
            float2 cellp = float2(a.f.x * 7.0, a.f.y * 4.0);
            float2 window = fract(cellp);
            float lit = cellHash(float3(floor(cellp), floor(a.tone * 977.0)));
            float inside = smoothstep(0.2, 0.25, window.x) * smoothstep(0.8, 0.75, window.x) * smoothstep(0.25, 0.3, window.y) * smoothstep(0.75, 0.7, window.y);
            emission += K.glow.xyz * (inside * step(lit, 0.25 + 0.6 * K.glow.w) * midFade * 0.8);
            albedo *= 0.5;
        } else if (a.kind < 0.23) {
            float2 g = a.f - float2(0.5);
            float r = length(g);
            float direction = a.tone > 0.5 ? 1.0 : -1.0;
            float ang = ATAN2(g.y, g.x) + t * direction * (0.6 + a.tone) * speed;
            float teeth = smoothstep(-0.2, 0.2, sin(ang * 14.0));
            float rim = smoothstep(0.43, 0.41, r) * smoothstep(0.30 - 0.04 * teeth, 0.33 - 0.04 * teeth, r);
            float spokes = smoothstep(0.3, 0.28, r) * smoothstep(0.08, 0.1, r) * smoothstep(0.75, 0.95, abs(sin(ang * 3.0)));
            float hub = smoothstep(0.1, 0.08, r);
            float body = max(max(rim, spokes), hub);
            albedo = blend3(albedo * 0.35, K.secondary.xyz * 1.1, body * midFade);
            roughness = blend3(float3(0.8), float3(0.3), body).x;
        } else if (a.kind < 0.28) {
            float slide = fract(a.f.x * 2.0 + t * 0.15 * speed * (a.tone > 0.5 ? 1.0 : -1.0));
            float carriage = smoothstep(0.0, 0.05, slide) * smoothstep(0.35, 0.3, slide);
            float rail = smoothstep(0.12, 0.1, abs(a.f.y - 0.5));
            albedo *= 0.55 + 0.35 * rail;
            albedo = blend3(albedo, K.secondary.xyz, carriage * rail * midFade);
            emission += K.accent.xyz * (carriage * rail * midFade * 0.6 * K.glow.w);
        }
        float conduit = cellHash(float3(floor(uv.x * 2.0), floor(uv.y * 2.0), K.accent.w + 71.0));
        float flow = 0.55 + 0.45 * sin((uv.x + uv.y) * 3.0 - t * 2.4 * speed);
        float energy = a.seam * smoothstep(0.8, 0.86, conduit) * flow;
        float3 colour;
        albedo *= 1.0 - seam * 0.75 - fineSeam * 0.35;
        colour = litSurface(F_PASS S_PASS p, n, albedo, roughness, metal, shade);
        float3 l = lookLightDirection(F_PASS S_PASS p);
        float night = 1.0 - smoothstep(-0.15, 0.2, dot(n, l));
        float speck = cellHash(float3(floor(uv * 24.0), K.accent.w + 5.0));
        float2 townCell = fract(uv * 24.0) - float2(0.5);
        float townDot = smoothstep(0.24, 0.1, length(townCell));
        float towns = step(speck, (0.02 + lightsMask * 0.3) * K.glow.w) * (0.4 + 0.6 * night) * fineFade * townDot;
        float wide = smoothstep(0.4, 0.9, solidFbm(local * K.secondary.w * 0.05 + float3(K.accent.w), 3) * 0.5 + 0.5) * (1.0 - fineFade);
        emission += K.glow.xyz * (towns * 1.6 + wide * (0.05 + lightsMask * 0.6) * night);
        emission += K.accent.xyz * (energy * (0.6 + 0.4 * night) * 1.1);
        colour += emission * K.primary.w;
        if (K.haze.w > 0.0) {
            float dist = length(F.eye.xyz - p);
            float fog = 1.0 - exp(-dist * K.haze.w);
            float day = smoothstep(-0.2, 0.4, dot(normalize(p - (D.model * float4(0.0, 0.0, 0.0, 1.0)).xyz), l));
            colour = blend3(colour, K.haze.xyz * lookRadiance(F_PASS S_ONLY).x * (0.03 + 0.25 * day), fog);
        }
        return colour;
    }

    float hexLines(float2 p) {
        float2 r = float2(1.0, 1.7320508);
        float2 h = r * 0.5;
        float2 a = float2(wrapValue(p.x, r.x), wrapValue(p.y, r.y)) - h;
        float2 b = float2(wrapValue(p.x - h.x, r.x), wrapValue(p.y - h.y, r.y)) - h;
        float2 g = dot(a, a) < dot(b, b) ? a : b;
        float edge = max(abs(g.x) * 0.5 + abs(g.y) * 0.8660254, abs(g.x));
        return smoothstep(0.4, 0.48, edge);
    }

    float4 blendedLook(FRAME_ARGS DRAW_ARGS SPACE_ARGS LOOK_ARGS LookPlaced o) {
        float kind = K.shape.z;
        float t = F.eye.w;
        float3 n = normalize(o.normal);
        float3 v = normalize(F.eye.xyz - o.world);
        if (isKind(kind, LOOK_CORONA)) {
            float light = coronaLight(F_PASS K_PASS o.extra.xy, o.extra.w);
            float r = length(o.extra.xy) * o.extra.w / max(K.point.w, 0.0001);
            float3 colour = blend3(K.primary.xyz, K.secondary.xyz, clamp((r - 1.0) * 0.6, 0.0, 1.0));
            return float4(colour * (light * K.primary.w), 0.0);
        }
        if (isKind(kind, LOOK_GLOW)) {
            float r = length(o.extra.xy);
            float core = exp(-r * r * 9.0) + 0.3 * exp(-r * 3.5);
            float fade = 1.0 - smoothstep(0.75, 1.0, r);
            float blink = 1.0;
            if (K.motion.y > 0.0) {
                float wave = 0.5 + 0.5 * sin(t * K.motion.x + o.material.x * 6.2831853);
                blink = blend3(float3(1.0), float3(wave * wave * wave), K.motion.y).x;
            }
            return float4(o.albedo * (core * fade * blink * K.primary.w), 0.0);
        }
        if (isKind(kind, LOOK_PARTICLES)) {
            float r = length(o.extra.xy);
            float u = o.extra.z;
            if (u < 0.0 || u > 1.0) {
                return float4(0.0);
            }
            float spark = o.material.y > 0.78 ? 1.0 : 0.0;
            float soft = spark > 0.5 ? exp(-r * r * 6.0) : exp(-r * r * 3.0) * (1.0 - smoothstep(0.6, 1.0, r));
            float3 hot = blend3(K.accent.xyz, K.primary.xyz, smoothstep(0.0, 0.25, u));
            float3 colour = blend3(hot, K.secondary.xyz, smoothstep(0.25, 1.0, u));
            float fade = (1.0 - u) * (1.0 - u);
            float boost = spark > 0.5 ? 2.5 : 1.0;
            return float4(colour * o.albedo * (soft * fade * K.primary.w * boost), 0.0);
        }
        if (isKind(kind, LOOK_STREAK)) {
            float across = o.extra.x;
            float along = o.extra.y;
            float body = exp(-across * across * 3.5);
            float core = exp(-across * across * 16.0);
            float strength = o.material.z * K.primary.w * (0.35 + 0.65 * along);
            return float4((o.albedo * body + float3(1.0) * core * 0.6) * strength, 0.0);
        }
        if (isKind(kind, LOOK_PLASMA)) {
            float facing = abs(dot(n, v));
            float flow = valueNoise(o.local * K.secondary.w + float3(0.0, -t * K.motion.x, t * 0.3 * K.motion.x) + float3(K.accent.w)) * 0.5 + 0.5;
            float threads = valueNoise(o.local * K.secondary.w * 3.0 + float3(t * 0.5 * K.motion.x, 0.0, 0.0)) * 0.5 + 0.5;
            float along = o.extra.z;
            float ends = sin(PI * clamp(along, 0.0, 1.0));
            float light = pow(facing, 1.6) * (flow * flow * 1.3 + threads * 0.4) * (0.3 + 0.7 * ends);
            light *= 0.75 + 0.25 * sin(t * 0.7 + K.accent.w);
            float3 colour = blend3(K.primary.xyz, K.accent.xyz, flow);
            return float4(colour * (light * K.primary.w), 0.0);
        }
        if (isKind(kind, LOOK_ATMOSPHERE)) {
            float3 centre = (D.model * float4(0.0, 0.0, 0.0, 1.0)).xyz;
            float shell = modelScale(D_ONLY);
            float ground = shell * K.shape.x;
            float3 dir = normalize(o.world - F.eye.xyz);
            float3 rel = F.eye.xyz - centre;
            bool inside = dot(rel, rel) < shell * shell;
            bool front = dot(n, dir) < 0.0;
            if (inside == front) {
                return float4(0.0);
            }
            float b = dot(rel, dir);
            float cs = dot(rel, rel) - shell * shell;
            float disc = b * b - cs;
            if (disc <= 0.0) {
                return float4(0.0);
            }
            float root = sqrt(disc);
            float t0 = max(-b - root, 0.0);
            float t1 = -b + root;
            float cg = dot(rel, rel) - ground * ground;
            float discG = b * b - cg;
            if (discG > 0.0) {
                float hitG = -b - sqrt(discG);
                if (hitG > 0.0) {
                    t1 = min(t1, hitG);
                }
            }
            float path = max(t1 - t0, 0.0);
            float3 mid = F.eye.xyz + dir * (t0 + path * 0.5);
            float3 up = normalize(mid - centre);
            float3 l = lookLightDirection(F_PASS S_PASS mid);
            float sunUp = dot(up, l);
            float lit = smoothstep(-0.3, 0.3, sunUp);
            float3 tint = blend3(K.accent.xyz, K.primary.xyz, smoothstep(-0.05, 0.35, sunUp));
            float depth = path / shell * K.haze.w;
            float glow = 1.0 - exp(-depth);
            float forward = pow(max(dot(dir, l), 0.0), 6.0) * 0.8;
            float3 radiance = lookRadiance(F_PASS S_ONLY);
            return float4(tint * radiance * (glow * (lit + forward * lit) * K.primary.w) + K.glow.xyz * (glow * 0.02), 0.0);
        }
        if (isKind(kind, LOOK_RING)) {
            float r = length(o.local.xz);
            float density = ringDensity(K.point.w, K.shape.x, K.secondary.w, K.accent.w, r) * K.glow.w;
            if (density <= 0.001) {
                return float4(0.0);
            }
            float tone = valueNoise(float3(r * K.secondary.w * 0.37, 5.0, K.accent.w)) * 0.5 + 0.5;
            float3 albedo = blend3(K.primary.xyz, K.secondary.xyz, tone);
            float3 l = lookLightDirection(F_PASS S_PASS o.world);
            float3 ll = toLocalDirection(D_PASS l);
            float bl = dot(o.local, ll);
            float cl = dot(o.local, o.local) - 1.0;
            float shadow = 1.0;
            if (bl * bl - cl > 0.0 && -bl - sqrt(bl * bl - cl) > 0.0) {
                shadow = 0.04;
            }
            float facing = abs(dot(n, l));
            float through = (dot(n, l) * dot(n, v) < 0.0) ? (1.0 - density) * 0.8 + 0.2 : 1.0;
            float forward = pow(max(dot(-v, l), 0.0), 8.0) * 1.5;
            float3 radiance = lookRadiance(F_PASS S_ONLY);
            float3 colour = albedo * radiance * ((0.2 + 0.8 * facing) * through + forward) * shadow / PI * 2.0 + albedo * lookAmbient(F_PASS S_PASS n);
            float alpha = clamp(density, 0.0, 0.96);
            return float4(colour * alpha, alpha);
        }
        if (isKind(kind, LOOK_SHIELD)) {
            float3 d = normalize(o.local);
            float rim = pow(1.0 - abs(dot(n, v)), 3.0);
            float age = t - K.motion.z;
            float3 hitAt = normalize(K.point.xyz + float3(0.0001, 0.0, 0.0));
            float ang = acos(clamp(dot(d, hitAt), -1.0, 1.0));
            float wave = 0.0;
            float flash = 0.0;
            if (age >= 0.0 && age < K.motion.w) {
                float front = ang - age * K.motion.x;
                wave = exp(-front * front * 40.0) * exp(-age * 2.2);
                flash = exp(-ang * 5.0) * exp(-age * 5.0);
            }
            float3 an = abs(d);
            float2 face = an.x > an.y && an.x > an.z ? d.yz : (an.y > an.z ? d.xz : d.xy);
            float cells = hexLines(face * K.secondary.w);
            float flicker = 0.82 + 0.18 * valueNoise(float3(t * 14.0, K.accent.w, 0.0));
            float light = (rim * 0.12 * K.glow.w + (wave * (0.35 + 0.65 * cells) + flash * 1.5) + rim * cells * 0.05) * flicker;
            return float4(K.primary.xyz * (light * K.primary.w), 0.0);
        }
        return float4(o.albedo * K.primary.w, 0.0);
    }

    float3 opaqueLook(FRAME_ARGS DRAW_ARGS SPACE_ARGS LOOK_ARGS LookPlaced o, float shade) {
        float kind = K.shape.z;
        float3 n = normalize(o.normal);
        if (isKind(kind, LOOK_STAR)) {
            return starSurface(F_PASS S_PASS K_PASS o.local, n, o.world);
        }
        if (isKind(kind, LOOK_GAS_GIANT)) {
            return gasGiant(F_PASS D_PASS S_PASS K_PASS o.local, n, o.world);
        }
        if (isKind(kind, LOOK_ROCKY)) {
            return rocky(F_PASS D_PASS S_PASS K_PASS o.local, n, o.world, shade) * o.albedo;
        }
        if (isKind(kind, LOOK_PLANET)) {
            return planet(F_PASS S_PASS K_PASS o.local, n, o.world);
        }
        if (isKind(kind, LOOK_MACHINE)) {
            return machine(F_PASS D_PASS S_PASS K_PASS o.local, o.localNormal, n, o.world, o.extra.z, shade * o.material.z) * o.albedo;
        }
        float blink = 1.0;
        if (K.motion.y > 0.0) {
            float wave = 0.5 + 0.5 * sin(F.eye.w * K.motion.x + cellHash(floor(o.local * 0.5)) * 6.2831853);
            blink = 1.0 - K.motion.y + K.motion.y * wave * wave;
        }
        float3 lit = litSurface(F_PASS S_PASS o.world, n, o.albedo, o.material.x, o.material.y, shade * o.material.z);
        return lit + o.albedo * (K.primary.w * blink);
    }

    LookPlaced placeLook(FRAME_ARGS DRAW_ARGS LOOK_ARGS float3 position, float3 normal, float3 albedo, float4 material, float depth) {
        LookPlaced o;
        float kind = K.shape.z;
        float scale = modelScale(D_ONLY);
        o.albedo = albedo;
        o.material = material;
        o.local = position;
        o.localNormal = normal;
        o.extra = float4(0.0, 0.0, depth, 0.0);
        if (isKind(kind, LOOK_GLOW) || isKind(kind, LOOK_CORONA)) {
            float3 centre = (D.model * float4(position, 1.0)).xyz;
            float size = normal.z * scale;
            o.world = centre + (F.right.xyz * normal.x + F.up.xyz * normal.y) * size;
            o.normal = normalize(F.eye.xyz - centre);
            o.extra = float4(normal.x, normal.y, depth, size);
            return o;
        }
        if (isKind(kind, LOOK_PARTICLES)) {
            float speedShare = length(position);
            float3 dir = position / max(speedShare, 0.0001);
            float life = K.motion.w * (0.6 + 0.8 * material.z);
            float age = F.eye.w - K.motion.z - material.x * 0.12 * K.motion.w;
            float u = age / max(life, 0.0001);
            float spark = material.y > 0.78 ? 1.0 : 0.0;
            float reach = K.shape.x * speedShare * (spark > 0.5 ? 1.9 : 1.0);
            float travelled = reach * (1.0 - pow(1.0 - clamp(u, 0.0, 1.0), 3.0));
            float size = normal.z * (spark > 0.5 ? 0.22 : (0.45 + 1.4 * sqrt(clamp(u, 0.0, 1.0)))) * scale;
            if (u < 0.0 || u > 1.0) {
                size = 0.0;
            }
            float3 centre = (D.model * float4(dir * travelled, 1.0)).xyz;
            float3 drift = (D.model * float4(0.0, 1.0, 0.0, 0.0)).xyz * (u * u * 0.15 * K.shape.x);
            centre += drift * (1.0 - spark);
            o.world = centre + (F.right.xyz * normal.x + F.up.xyz * normal.y) * size;
            o.normal = normalize(F.eye.xyz - centre);
            o.extra = float4(normal.x, normal.y, u, size);
            return o;
        }
        if (isKind(kind, LOOK_STREAK)) {
            float3 at = (D.model * float4(position, 1.0)).xyz;
            float3 along = normalize((D.model * float4(normal, 0.0)).xyz);
            float3 toEye = normalize(F.eye.xyz - at);
            float3 side = cross(along, toEye);
            float sl = length(side);
            side = sl > 0.0001 ? side / sl : normalize(cross(along, float3(0.0, 1.0, 0.0)));
            o.world = at + side * (material.x * material.y * scale);
            o.normal = toEye;
            o.extra = float4(material.x, material.w, depth, material.y);
            return o;
        }
        o.world = (D.model * float4(position, 1.0)).xyz;
        o.normal = normalize((D.model * float4(normal, 0.0)).xyz);
        return o;
    }

    float3 bloomPrefilter(SPACE_ARGS float3 c) {
        float bright = max(c.x, max(c.y, c.z));
        float knee = S.bloom.z;
        float soft = clamp(bright - S.bloom.y + knee, 0.0, 2.0 * knee);
        soft = soft * soft / (4.0 * knee);
        float keep = max(soft, bright - S.bloom.y) / max(bright, 0.0001);
        return c * keep;
    }

    float3 lensFlare(SPACE_ARGS float2 ndc, float visible) {
        if (visible <= 0.0 || S.flare.x <= 0.0) {
            return float3(0.0);
        }
        float2 s = S.flareSource.xy;
        float aspect = S.flareSource.w;
        float2 d = ndc - s;
        float2 da = float2(d.x * aspect, d.y);
        float dist = length(da);
        float3 tint = normalize(S.light.xyz + float3(0.001));
        float3 sum = float3(0.0);
        for (int k = 0; k < 6; k++) {
            float fk = float(k);
            float place = -0.3 - 0.33 * fk;
            float radius = 0.025 + 0.06 * fract(fk * 0.618 + 0.37);
            float2 g = ndc - s * place;
            float gd = length(float2(g.x * aspect, g.y));
            float disc = smoothstep(radius, radius * 0.75, gd) * (0.45 + 0.55 * smoothstep(0.0, radius, gd));
            float3 hue = float3(0.5) + 0.5 * cos(6.2831853 * (float3(0.0, 0.33, 0.67) + fk * 0.19));
            sum += hue * (disc * 0.12);
        }
        float2 h = ndc + s * 0.55;
        float halo = length(float2(h.x * aspect, h.y));
        sum += float3(0.4, 0.6, 1.0) * (smoothstep(0.06, 0.0, abs(halo - 0.6)) * 0.03);
        float streak = exp(-abs(d.y) * 110.0) * exp(-abs(da.x) * 1.6) * S.flare.y;
        float glow = exp(-dist * 9.0) * 0.5 + exp(-dist * 2.2) * 0.05;
        float ang = ATAN2(da.y, da.x);
        float rays = pow(abs(cos(ang * 3.0 + 0.4)), 40.0) * exp(-dist * 4.0) * 0.4 + pow(abs(cos(ang * 5.0 + 1.1)), 60.0) * exp(-dist * 6.0) * 0.3;
        return (sum * S.flare.z + tint * (streak + glow + rays)) * (visible * S.flare.x);
    }
    """

    static let metalHeader = """
    #include <metal_stdlib>
    using namespace metal;
    #define FRAME_ARGS constant Frame &F,
    #define FRAME_LAST constant Frame &F
    #define DRAW_ARGS constant Draw &D,
    #define DRAW_LAST constant Draw &D
    #define F_PASS F,
    #define F_ONLY F
    #define D_PASS D,
    #define D_ONLY D
    #define SPACE_ARGS constant Space &S,
    #define SPACE_LAST constant Space &S
    #define S_PASS S,
    #define S_ONLY S
    #define LOOK_ARGS constant Look &K,
    #define K_PASS K,
    #define SHADOW_PARAM , depth2d<float> shadowMap
    #define SHADOW_PASS , shadowMap
    #define FETCH_SHADOW(c) shadowMap.read(uint2(c))
    #define ATAN2(y, x) atan2(y, x)
    #define DFDX(v) dfdx(v)
    #define DFDY(v) dfdy(v)
    """

    static let metal = Shading.join(metalHeader, Shading.types, types, Shading.functions, functions, """

    struct LookVertex {
        packed_float3 position;
        packed_float3 normal;
        packed_float3 albedo;
        float roughness;
        float metalness;
        float sunlight;
        float occlusion;
        float depth;
    };

    struct LookShaded {
        float4 clip [[position]];
        float3 world;
        float3 local;
        float3 normal;
        float3 localNormal;
        float3 albedo;
        float4 material;
        float4 extra;
    };

    struct SpaceScreen {
        float4 clip [[position]];
        float2 ndc;
    };

    vertex SpaceScreen space_screen_vertex(uint id [[vertex_id]]) {
        float2 corners[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
        SpaceScreen out;
        out.clip = float4(corners[id], 0.0, 1.0);
        out.ndc = corners[id];
        return out;
    }

    fragment float4 space_sky_fragment(SpaceScreen in [[stage_in]], constant Frame &frame [[buffer(1)]], constant Space &space [[buffer(3)]],
                                       texturecube<float> glow [[texture(3)]]) {
        constexpr sampler smooth(filter::linear);
        float3 v = viewRay(frame, in.ndc);
        return float4(skyFinish(frame, space, v, glow.sample(smooth, v)), 1.0);
    }

    fragment float4 space_bake_fragment(SpaceScreen in [[stage_in]], constant Space &space [[buffer(3)]], constant float4 &face [[buffer(6)]]) {
        return skyGlow(space, bakeDirection(face.x, in.clip.xy / face.y));
    }

    LookShaded shadedFrom(LookPlaced p, constant Frame &frame) {
        LookShaded out;
        out.clip = frame.viewProjection * float4(p.world, 1.0);
        out.world = p.world;
        out.local = p.local;
        out.normal = p.normal;
        out.localNormal = p.localNormal;
        out.albedo = p.albedo;
        out.material = p.material;
        out.extra = p.extra;
        return out;
    }

    LookPlaced placedFrom(LookShaded in) {
        LookPlaced p;
        p.world = in.world;
        p.local = in.local;
        p.normal = in.normal;
        p.localNormal = in.localNormal;
        p.albedo = in.albedo;
        p.material = in.material;
        p.extra = in.extra;
        return p;
    }

    vertex LookShaded look_vertex(uint id [[vertex_id]], const device LookVertex *vertices [[buffer(0)]], constant Frame &frame [[buffer(1)]],
                                  constant Draw &draw [[buffer(2)]], constant Look &look [[buffer(4)]]) {
        LookVertex v = vertices[id];
        float4 material = float4(v.roughness, v.metalness, v.sunlight, v.occlusion);
        return shadedFrom(placeLook(frame, draw, look, float3(v.position), float3(v.normal), float3(v.albedo), material, v.depth), frame);
    }

    fragment float4 look_fragment(LookShaded in [[stage_in]], constant Frame &frame [[buffer(1)]], constant Draw &draw [[buffer(2)]],
                                  constant Space &space [[buffer(3)]], constant Look &look [[buffer(4)]], depth2d<float> shadowMap [[texture(2)]]) {
        float3 facing = normalize(in.normal);
        float shade = shadowFactor(frame, in.world, facing SHADOW_PASS);
        return float4(opaqueLook(frame, draw, space, look, placedFrom(in), shade), 1.0);
    }

    fragment float4 glow_fragment(LookShaded in [[stage_in]], constant Frame &frame [[buffer(1)]], constant Draw &draw [[buffer(2)]],
                                  constant Space &space [[buffer(3)]], constant Look &look [[buffer(4)]]) {
        return blendedLook(frame, draw, space, look, placedFrom(in));
    }

    fragment float4 bloom_down_fragment(SpaceScreen in [[stage_in]], constant Space &space [[buffer(3)]], constant float4 &step [[buffer(5)]],
                                        texture2d<float> source [[texture(0)]]) {
        constexpr sampler linear(filter::linear, address::clamp_to_edge);
        float2 uv = in.clip.xy * step.zw;
        float2 o = step.xy;
        float3 c = source.sample(linear, uv).xyz * 0.25;
        c += source.sample(linear, uv + float2(-o.x, -o.y)).xyz * 0.1875;
        c += source.sample(linear, uv + float2(o.x, -o.y)).xyz * 0.1875;
        c += source.sample(linear, uv + float2(-o.x, o.y)).xyz * 0.1875;
        c += source.sample(linear, uv + float2(o.x, o.y)).xyz * 0.1875;
        return float4(c, 1.0);
    }

    fragment float4 bloom_first_fragment(SpaceScreen in [[stage_in]], constant Space &space [[buffer(3)]], constant float4 &step [[buffer(5)]],
                                         texture2d<float> source [[texture(0)]]) {
        constexpr sampler linear(filter::linear, address::clamp_to_edge);
        float2 uv = in.clip.xy * step.zw;
        float2 o = step.xy;
        float3 c = bloomPrefilter(space, min(source.sample(linear, uv).xyz, float3(60000.0))) * 0.25;
        c += bloomPrefilter(space, min(source.sample(linear, uv + float2(-o.x, -o.y)).xyz, float3(60000.0))) * 0.1875;
        c += bloomPrefilter(space, min(source.sample(linear, uv + float2(o.x, -o.y)).xyz, float3(60000.0))) * 0.1875;
        c += bloomPrefilter(space, min(source.sample(linear, uv + float2(-o.x, o.y)).xyz, float3(60000.0))) * 0.1875;
        c += bloomPrefilter(space, min(source.sample(linear, uv + float2(o.x, o.y)).xyz, float3(60000.0))) * 0.1875;
        return float4(c, 1.0);
    }

    fragment float4 bloom_up_fragment(SpaceScreen in [[stage_in]], constant float4 &step [[buffer(5)]], texture2d<float> source [[texture(0)]]) {
        constexpr sampler linear(filter::linear, address::clamp_to_edge);
        float2 uv = in.clip.xy * step.zw;
        float2 o = step.xy;
        float3 c = source.sample(linear, uv).xyz * 4.0;
        c += (source.sample(linear, uv + float2(-o.x, 0.0)).xyz + source.sample(linear, uv + float2(o.x, 0.0)).xyz +
              source.sample(linear, uv + float2(0.0, -o.y)).xyz + source.sample(linear, uv + float2(0.0, o.y)).xyz) * 2.0;
        c += source.sample(linear, uv + float2(-o.x, -o.y)).xyz + source.sample(linear, uv + float2(o.x, -o.y)).xyz +
             source.sample(linear, uv + float2(-o.x, o.y)).xyz + source.sample(linear, uv + float2(o.x, o.y)).xyz;
        return float4(c * (1.0 / 16.0), 1.0);
    }

    fragment float4 space_tone_fragment(SpaceScreen in [[stage_in]], constant Frame &frame [[buffer(1)]], constant Space &space [[buffer(3)]],
                                        texture2d<float> hdr [[texture(0)]], texture2d<float> bloom [[texture(1)]]) {
        constexpr sampler linear(filter::linear, address::clamp_to_edge);
        int2 p = int2(in.clip.xy);
        int2 top = int2(frame.viewport.xy) - 1;
        float2 uv = in.clip.xy * frame.viewport.zw;
        float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
        float3 add = space.bloom.x > 0.5 ? bloom.sample(linear, uv).xyz * space.bloom.w : float3(0.0);
        if (space.flare.x > 0.0 && space.flareSource.z > 0.0) {
            float2 at = float2(space.flareSource.x * 0.5 + 0.5, 0.5 - space.flareSource.y * 0.5) * frame.viewport.xy;
            float seen = 0.0;
            for (int j = -1; j <= 1; j++) {
                for (int i = -1; i <= 1; i++) {
                    int2 q = clamp(int2(at) + int2(i * 5, j * 5), int2(0, 0), top);
                    float3 s = hdr.read(uint2(q)).xyz;
                    seen += smoothstep(space.flare.w * 0.5, space.flare.w * 2.0, max(s.x, max(s.y, s.z)));
                }
            }
            add += lensFlare(space, ndc, seen / 9.0 * space.flareSource.z);
        }
        float3 c = finish(frame, hdr.read(uint2(p)).xyz + add);
        float3 n = finish(frame, hdr.read(uint2(clamp(p + int2(0, -1), int2(0, 0), top))).xyz + add);
        float3 s = finish(frame, hdr.read(uint2(clamp(p + int2(0, 1), int2(0, 0), top))).xyz + add);
        float3 e = finish(frame, hdr.read(uint2(clamp(p + int2(1, 0), int2(0, 0), top))).xyz + add);
        float3 w = finish(frame, hdr.read(uint2(clamp(p + int2(-1, 0), int2(0, 0), top))).xyz + add);
        return float4(smoothEdges(c, n, s, e, w), 1.0);
    }
    """)

    static let glslPrelude = """
    #version 410 core
    #define float2 vec2
    #define float3 vec3
    #define float4 vec4
    #define float4x4 mat4
    #define int2 ivec2
    #define int3 ivec3
    #define uint2 uvec2
    #define uint3 uvec3
    #define FRAME_ARGS
    #define FRAME_LAST
    #define DRAW_ARGS
    #define DRAW_LAST
    #define F_PASS
    #define F_ONLY
    #define D_PASS
    #define D_ONLY
    #define SPACE_ARGS
    #define SPACE_LAST
    #define S_PASS
    #define S_ONLY
    #define LOOK_ARGS
    #define K_PASS
    #define F frame
    #define D draw
    #define S space
    #define K look
    #define SHADOW_PARAM
    #define SHADOW_PASS
    #define FETCH_SHADOW(c) texelFetch(shadowMap, ivec2(c), 0).x
    #define ATAN2(y, x) atan(y, x)
    #define DFDX(v) dFdx(v)
    #define DFDY(v) dFdy(v)
    uniform sampler2D shadowMap;
    """

    static let glslBlocks = """
    layout(std140) uniform FrameBlock { Frame frame; };
    layout(std140) uniform DrawBlock { Draw draw; };
    layout(std140) uniform SpaceBlock { Space space; };
    layout(std140) uniform LookBlock { Look look; };
    """

    static func glsl(_ body: String, vertex: Bool = false) -> String {
        let prelude = vertex ? glslPrelude.replacingOccurrences(of: "dFdx(v)", with: "((v) * 0.0)").replacingOccurrences(of: "dFdy(v)", with: "((v) * 0.0)") : glslPrelude
        return Shading.join(prelude, Shading.types, types, glslBlocks, Shading.functions, functions, body)
    }

    static let glslScreenVertex = glsl("""
    out vec2 ndc;
    void main() {
        vec2 corners[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
        ndc = corners[gl_VertexID];
        gl_Position = vec4(ndc, 0.0, 1.0);
    }
    """, vertex: true)

    static let glslBakeFragment = glsl("""
    uniform vec4 bakeFace;
    out vec4 result;
    void main() {
        result = skyGlow(bakeDirection(bakeFace.x, gl_FragCoord.xy / bakeFace.y));
    }
    """)

    static let glslSkyFragment = glsl("""
    uniform samplerCube glowCube;
    in vec2 ndc;
    out vec4 result;
    void main() {
        vec3 v = viewRay(ndc);
        result = vec4(skyFinish(v, texture(glowCube, v)), 1.0);
    }
    """)

    static let glslLookVertex = glsl("""
    layout(location = 0) in vec3 position;
    layout(location = 1) in vec3 normal;
    layout(location = 2) in vec3 albedo;
    layout(location = 3) in vec4 material;
    layout(location = 4) in float depth;
    out vec3 vWorld;
    out vec3 vLocal;
    out vec3 vNormal;
    out vec3 vLocalNormal;
    out vec3 vAlbedo;
    out vec4 vMaterial;
    out vec4 vExtra;
    void main() {
        LookPlaced p = placeLook(position, normal, albedo, material, depth);
        gl_Position = frame.viewProjection * vec4(p.world, 1.0);
        vWorld = p.world;
        vLocal = p.local;
        vNormal = p.normal;
        vLocalNormal = p.localNormal;
        vAlbedo = p.albedo;
        vMaterial = p.material;
        vExtra = p.extra;
    }
    """, vertex: true)

    static let glslLookInputs = """
    in vec3 vWorld;
    in vec3 vLocal;
    in vec3 vNormal;
    in vec3 vLocalNormal;
    in vec3 vAlbedo;
    in vec4 vMaterial;
    in vec4 vExtra;
    out vec4 result;
    LookPlaced placed() {
        LookPlaced p;
        p.world = vWorld;
        p.local = vLocal;
        p.normal = vNormal;
        p.localNormal = vLocalNormal;
        p.albedo = vAlbedo;
        p.material = vMaterial;
        p.extra = vExtra;
        return p;
    }
    """

    static let glslLookFragment = glsl(glslLookInputs + """
    void main() {
        float shade = shadowFactor(vWorld, normalize(vNormal));
        result = vec4(opaqueLook(placed(), shade), 1.0);
    }
    """)

    static let glslGlowFragment = glsl(glslLookInputs + """
    void main() {
        result = blendedLook(placed());
    }
    """)

    static let glslBloomDownFragment = glsl("""
    uniform sampler2D source;
    uniform vec4 step;
    out vec4 result;
    void main() {
        vec2 uv = gl_FragCoord.xy * step.zw;
        vec2 o = step.xy;
        vec3 c = texture(source, uv).xyz * 0.25;
        c += texture(source, uv + vec2(-o.x, -o.y)).xyz * 0.1875;
        c += texture(source, uv + vec2(o.x, -o.y)).xyz * 0.1875;
        c += texture(source, uv + vec2(-o.x, o.y)).xyz * 0.1875;
        c += texture(source, uv + vec2(o.x, o.y)).xyz * 0.1875;
        result = vec4(c, 1.0);
    }
    """)

    static let glslBloomFirstFragment = glsl("""
    uniform sampler2D source;
    uniform vec4 step;
    out vec4 result;
    void main() {
        vec2 uv = gl_FragCoord.xy * step.zw;
        vec2 o = step.xy;
        vec3 c = bloomPrefilter(min(texture(source, uv).xyz, vec3(60000.0))) * 0.25;
        c += bloomPrefilter(min(texture(source, uv + vec2(-o.x, -o.y)).xyz, vec3(60000.0))) * 0.1875;
        c += bloomPrefilter(min(texture(source, uv + vec2(o.x, -o.y)).xyz, vec3(60000.0))) * 0.1875;
        c += bloomPrefilter(min(texture(source, uv + vec2(-o.x, o.y)).xyz, vec3(60000.0))) * 0.1875;
        c += bloomPrefilter(min(texture(source, uv + vec2(o.x, o.y)).xyz, vec3(60000.0))) * 0.1875;
        result = vec4(c, 1.0);
    }
    """)

    static let glslBloomUpFragment = glsl("""
    uniform sampler2D source;
    uniform vec4 step;
    out vec4 result;
    void main() {
        vec2 uv = gl_FragCoord.xy * step.zw;
        vec2 o = step.xy;
        vec3 c = texture(source, uv).xyz * 4.0;
        c += (texture(source, uv + vec2(-o.x, 0.0)).xyz + texture(source, uv + vec2(o.x, 0.0)).xyz +
              texture(source, uv + vec2(0.0, -o.y)).xyz + texture(source, uv + vec2(0.0, o.y)).xyz) * 2.0;
        c += texture(source, uv + vec2(-o.x, -o.y)).xyz + texture(source, uv + vec2(o.x, -o.y)).xyz +
             texture(source, uv + vec2(-o.x, o.y)).xyz + texture(source, uv + vec2(o.x, o.y)).xyz;
        result = vec4(c * (1.0 / 16.0), 1.0);
    }
    """)

    static let glslToneFragment = glsl("""
    uniform sampler2D hdr;
    uniform sampler2D bloom;
    out vec4 result;
    void main() {
        ivec2 p = ivec2(gl_FragCoord.xy);
        ivec2 top = ivec2(frame.viewport.xy) - 1;
        vec2 uv = gl_FragCoord.xy * frame.viewport.zw;
        vec2 ndc = uv * 2.0 - 1.0;
        vec3 add = space.bloom.x > 0.5 ? texture(bloom, uv).xyz * space.bloom.w : vec3(0.0);
        if (space.flare.x > 0.0 && space.flareSource.z > 0.0) {
            vec2 at = (space.flareSource.xy * 0.5 + 0.5) * frame.viewport.xy;
            float seen = 0.0;
            for (int j = -1; j <= 1; j++) {
                for (int i = -1; i <= 1; i++) {
                    ivec2 q = clamp(ivec2(at) + ivec2(i * 5, j * 5), ivec2(0), top);
                    vec3 s = texelFetch(hdr, q, 0).xyz;
                    seen += smoothstep(space.flare.w * 0.5, space.flare.w * 2.0, max(s.x, max(s.y, s.z)));
                }
            }
            add += lensFlare(ndc, seen / 9.0 * space.flareSource.z);
        }
        vec3 c = finish(texelFetch(hdr, p, 0).xyz + add);
        vec3 n = finish(texelFetch(hdr, clamp(p + ivec2(0, -1), ivec2(0), top), 0).xyz + add);
        vec3 s = finish(texelFetch(hdr, clamp(p + ivec2(0, 1), ivec2(0), top), 0).xyz + add);
        vec3 e = finish(texelFetch(hdr, clamp(p + ivec2(1, 0), ivec2(0), top), 0).xyz + add);
        vec3 w = finish(texelFetch(hdr, clamp(p + ivec2(-1, 0), ivec2(0), top), 0).xyz + add);
        result = vec4(smoothEdges(c, n, s, e, w), 1.0);
    }
    """)
}
