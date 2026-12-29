enum Shading {
    static func join(_ parts: String...) -> String {
        parts.joined(separator: "\n")
    }

    static let types = """
    #define PI 3.14159265
    #define WAVES 32
    #define BODIES 16

    struct Frame {
        float4x4 viewProjection;
        float4 eye;
        float4 forward;
        float4 right;
        float4 up;
        float4 sun;
        float4 sunRadiance;
        float4 zenith;
        float4 horizon;
        float4 ground;
        float4 fog;
        float4 tone;
        float4 viewport;
        float4 water;
        float4 waterScatter;
        float4 waterSubsurface;
        float4 waterAbsorption;
        float4 waterSurface;
        float4 clouds;
        float4 cloudMotion;
        float4x4 lightViewProjection;
        float4 shadow;
        float4 shadowBias;
        float4 rain;
        float4 wind;
        float4 bodies[BODIES];
        float4 waves[WAVES];
        float4 motion[WAVES];
        float4 ibl;
        float4 lighting;
        float4 clusterDepth;
        float4 cascadeSplits;
        float4 cascadeInfo;
        float4 cascadeSoft;
        float4 cascadeTexel;
        float4 localShadow;
        float4x4 cascades[4];
        float4 jitter;
        float4x4 previousViewProjection;
        float4x4 currentViewProjection;
        float4 post;
        float4 filmic;
        float4 filmicExtra;
        float4 volume;
        float4 volumeShape;
        float4 volumeAlbedo;
        float4 volumeWind;
        float4 occlusion;
        float4 traced;
    };

    struct Draw {
        float4x4 model;
        float4 place;
        float4 detail;
        float4 grass;
        float4 meadow;
        float4 rock;
        float4 snow;
        float4 sand;
        float4 maps;
        float4 surfaceUV;
        float4 surfaceFactors;
        float4 tint;
        float4 emission;
        float4 surfaceExtra;
        float4x4 previousModel;
        float4 coat;
    };
    """

    static let functions = """
    float hash2(float2 cell) {
        uint2 q = uint2(int2(cell) + int2(1048576, 1048576));
        uint h = (q.x * 1597334677u) ^ (q.y * 3812015801u);
        h = h * 747796405u + 2891336453u;
        h = ((h >> ((h >> 28u) + 4u)) ^ h) * 277803737u;
        h = (h >> 22u) ^ h;
        return float(h >> 8u) * (1.0 / 16777216.0);
    }

    float3 unitOr(float3 x, float3 fallback) {
        float k = dot(x, x);
        return k > 1e-12 ? x / sqrt(k) : fallback;
    }

    float3 noised(float2 x) {
        float2 i = floor(x);
        float2 f = x - i;
        float2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
        float2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
        float a = hash2(i);
        float b = hash2(i + float2(1.0, 0.0));
        float c = hash2(i + float2(0.0, 1.0));
        float d = hash2(i + float2(1.0, 1.0));
        float k1 = b - a;
        float k2 = c - a;
        float k4 = a - b - c + d;
        float v = a + k1 * u.x + k2 * u.y + k4 * u.x * u.y;
        float2 g = du * float2(k1 + k4 * u.y, k2 + k4 * u.x);
        return float3(v * 2.0 - 1.0, g * 2.0);
    }

    float3 fractalNoise(float2 x, int octaves) {
        float3 sum = float3(0.0, 0.0, 0.0);
        float amplitude = 0.5;
        float scale = 1.0;
        float2 p = x;
        for (int i = 0; i < octaves; i++) {
            float3 n = noised(p);
            sum += float3(n.x * amplitude, n.y * amplitude * scale, n.z * amplitude * scale);
            p = float2(0.8 * p.x - 0.6 * p.y, 0.6 * p.x + 0.8 * p.y) * 2.03 + float2(17.1, -9.3);
            amplitude *= 0.5;
            scale *= 2.03;
        }
        return sum;
    }

    float3 skyRadiance(FRAME_ARGS float3 v, float disc) {
        float up = max(v.y, 0.0);
        float t = pow(max(1.0 - up, 0.0), F.zenith.w);
        float3 base = mix(F.zenith.xyz, F.horizon.xyz, float3(t, t, t));
        float mu = dot(v, F.sun.xyz);
        base = base * (0.86 + 0.14 * (1.0 + mu * mu));
        float g = F.ground.w;
        float hg = (1.0 - g * g) / (4.0 * PI * pow(max(1.0 + g * g - 2.0 * g * mu, 0.0001), 1.5));
        float3 sky = base + F.sunRadiance.xyz * (hg * F.horizon.w * (0.35 + 0.65 * t));
        float below = smoothstep(0.0, 0.12, -v.y);
        sky = mix(sky, F.ground.xyz, float3(below, below, below));
        float edge = F.sun.w;
        float inside = smoothstep(edge - (1.0 - edge) * 0.4, edge + (1.0 - edge) * 0.4, mu);
        sky += F.sunRadiance.xyz * (F.sunRadiance.w * inside * smoothstep(-0.01, 0.01, v.y) * disc);
        return sky;
    }

    float cloudDensity(FRAME_ARGS float2 xz) {
        float2 q = (xz - F.cloudMotion.xy * F.eye.w) * F.clouds.z;
        float3 n = fractalNoise(q, 5);
        float base = n.x * 0.62 + 0.5;
        float cover = F.clouds.x;
        return clamp((base - (1.0 - cover)) / max(cover, 0.05) * 2.2, 0.0, 1.0) * F.cloudMotion.z;
    }

    float cloudShadow(FRAME_ARGS float3 p) {
        if (F.clouds.x <= 0.0 || F.sun.y <= 0.02) {
            return 1.0;
        }
        float3 at = p + F.sun.xyz * ((F.clouds.y - p.y) / F.sun.y);
        return 1.0 - cloudDensity(F_PASS at.xz) * F.clouds.w;
    }

    float3 skyWithClouds(FRAME_ARGS float3 v, float disc) {
        float3 sky = skyRadiance(F_PASS v, disc);
        if (F.clouds.x <= 0.0 || v.y <= 0.01) {
            return sky;
        }
        float t = (F.clouds.y - F.eye.y) / v.y;
        if (t <= 0.0) {
            return sky;
        }
        float3 p = F.eye.xyz + v * t;
        float density = cloudDensity(F_PASS p.xz);
        if (density <= 0.0) {
            return sky;
        }
        float2 toward = F.sun.xz / max(length(F.sun.xz), 0.001);
        float lit = cloudDensity(F_PASS p.xz + toward * 220.0);
        float shade = exp(-lit * 2.2);
        float mu = max(dot(v, F.sun.xyz), 0.0);
        float forward = 1.0 + 3.0 * pow(mu, 12.0) * (1.0 - density);
        float3 sunLit = F.sunRadiance.xyz * (0.05 + 0.22 * shade) * forward;
        float3 ambient = F.zenith.xyz * 0.9 + F.horizon.xyz * 0.5;
        float3 cloud = (sunLit + ambient * (1.0 - 0.35 * density)) * F.cloudMotion.w;
        float haze = 1.0 - exp(-t * 0.000045);
        cloud = mix(cloud, skyRadiance(F_PASS v, 0.0), float3(haze, haze, haze));
        float alpha = density * smoothstep(0.01, 0.1, v.y);
        return mix(sky, cloud, float3(alpha, alpha, alpha));
    }

    float singleShadow(FRAME_ARGS float3 p, float3 n SHADOW_PARAM) {
        if (F.shadow.x < 0.5) {
            return 1.0;
        }
        float3 q = p + n * F.shadowBias.y;
        float4 c = F.lightViewProjection * float4(q, 1.0);
        float3 ndc = c.xyz / c.w;
        float edge = max(abs(ndc.x), abs(ndc.y));
        if (edge >= 0.99 || ndc.z * F.shadow.y + F.shadow.z > 1.0) {
            return 1.0;
        }
        float depth = ndc.z * F.shadow.y + F.shadow.z - F.shadowBias.x;
        float size = F.shadow.w;
        float2 uv = float2(0.5 + 0.5 * ndc.x, 0.5 - 0.5 * ndc.y * F.tone.z);
        float2 texel = uv * size - 0.5;
        float2 corner = floor(texel);
        float2 fr = texel - corner;
        float sum = 0.0;
        for (int j = 0; j < 4; j++) {
            float wy = j == 0 ? 1.0 - fr.y : (j == 3 ? fr.y : 1.0);
            for (int i = 0; i < 4; i++) {
                float wx = i == 0 ? 1.0 - fr.x : (i == 3 ? fr.x : 1.0);
                float2 at = clamp(corner + float2(float(i) - 1.0, float(j) - 1.0), float2(0.0, 0.0), float2(size - 1.0, size - 1.0));
                float stored = FETCH_SHADOW(at);
                sum += (stored >= depth ? 1.0 : 0.0) * wx * wy;
            }
        }
        float lit = sum / 9.0;
        return mix(lit, 1.0, smoothstep(0.85, 0.99, edge));
    }

    float cascadeTap(float2 at, float2 low, float2 high, float depth SHADOW_PARAM) {
        float stored = FETCH_SHADOW(clamp(at, low, high));
        return stored >= depth ? 1.0 : 0.0;
    }

    float interleaved(float2 p) {
        return fract(52.9829189 * fract(dot(p, float2(0.06711056, 0.00583715))));
    }

    float cascadeShadow(FRAME_ARGS float3 p, float3 n, int index SHADOW_PARAM) {
        float texelWorld = F.cascadeTexel[index];
        float3 q = p + n * (texelWorld * F.shadowBias.z);
        float4 c = F.cascades[index] * float4(q, 1.0);
        float3 ndc = c.xyz / c.w;
        float depth = ndc.z * F.shadow.y + F.shadow.z;
        if (abs(ndc.x) >= 1.0 || abs(ndc.y) >= 1.0 || depth >= 1.0) {
            return 1.0;
        }
        depth -= (texelWorld * 1.5 + 0.02) / F.cascadeSoft.w;
        float tile = F.cascadeInfo.y;
        float2 origin = float2(float(index % 2), float(index / 2)) * tile;
        float2 uv = float2(0.5 + 0.5 * ndc.x, 0.5 - 0.5 * ndc.y * F.tone.z);
        float2 texel = origin + uv * tile - 0.5;
        float2 low = origin;
        float2 high = origin + tile - 1.0;
        if (F.cascadeSoft.x > 0.5) {
            float spin = interleaved(floor(texel)) * 6.2831853 + F.post.z * 2.39996323;
            float search = F.cascadeSoft.z;
            float blockers = 0.0;
            float found = 0.0;
            for (int i = 0; i < 12; i++) {
                float r = sqrt((float(i) + 0.5) / 12.0) * search;
                float a = float(i) * 2.39996323 + spin;
                float2 at = clamp(floor(texel + 0.5 + float2(cos(a), sin(a)) * r), low, high);
                float stored = FETCH_SHADOW(at);
                if (stored < depth) {
                    blockers += stored;
                    found += 1.0;
                }
            }
            if (found < 0.5) {
                return 1.0;
            }
            float blocker = blockers / found;
            float penumbra = (depth - blocker) * F.cascadeSoft.w * F.cascadeSoft.y / texelWorld;
            float radius = clamp(penumbra, 1.0, F.cascadeSoft.z);
            if (radius > 1.5) {
                float lit = 0.0;
                for (int i = 0; i < 16; i++) {
                    float r = sqrt((float(i) + 0.5) / 16.0) * radius;
                    float a = float(i) * 2.39996323 + spin;
                    lit += cascadeTap(floor(texel + 0.5 + float2(cos(a), sin(a)) * r), low, high, depth SHADOW_PASS);
                }
                return lit / 16.0;
            }
        }
        float2 corner = floor(texel);
        float2 fr = texel - corner;
        float sum = 0.0;
        for (int j = 0; j < 4; j++) {
            float wy = j == 0 ? 1.0 - fr.y : (j == 3 ? fr.y : 1.0);
            for (int i = 0; i < 4; i++) {
                float wx = i == 0 ? 1.0 - fr.x : (i == 3 ? fr.x : 1.0);
                sum += cascadeTap(corner + float2(float(i) - 1.0, float(j) - 1.0), low, high, depth SHADOW_PASS) * wx * wy;
            }
        }
        return sum / 9.0;
    }

    float shadowFactor(FRAME_ARGS float3 p, float3 n SHADOW_PARAM) {
        if (F.shadow.x < 0.5) {
            return 1.0;
        }
        if (F.cascadeInfo.x < 0.5) {
            return singleShadow(F_PASS p, n SHADOW_PASS);
        }
        float along = dot(p - F.eye.xyz, F.forward.xyz);
        int count = int(F.cascadeInfo.x + 0.5);
        int index = count;
        for (int i = 0; i < count; i++) {
            if (along < F.cascadeSplits[i]) {
                index = i;
                break;
            }
        }
        if (index >= count) {
            return 1.0;
        }
        float lit = cascadeShadow(F_PASS p, n, index SHADOW_PASS);
        float start = index == 0 ? 0.0 : F.cascadeSplits[index - 1];
        float end = F.cascadeSplits[index];
        float fade = (end - along) / max((end - start) * F.cascadeInfo.w, 0.0001);
        if (fade < 1.0) {
            float next = index + 1 < count ? cascadeShadow(F_PASS p, n, index + 1 SHADOW_PASS) : 1.0;
            lit = mix(next, lit, clamp(fade, 0.0, 1.0));
        }
        return lit;
    }

    float3 skyAmbient(FRAME_ARGS float3 n) {
        float3 above = F.zenith.xyz * 0.55 + F.horizon.xyz * 0.45 + F.sunRadiance.xyz * 0.025;
        float3 below = F.ground.xyz * 0.6 + F.sunRadiance.xyz * max(F.sun.y, 0.0) * 0.02;
        float t = n.y * 0.5 + 0.5;
        return mix(below, above, float3(t, t, t)) * F.tone.y;
    }

    float3 fogInscatter(FRAME_ARGS float3 v) {
        float mu = dot(v, F.sun.xyz);
        float g = F.ground.w;
        float x = max(1.0 + g * g - 2.0 * g * mu, 0.0001);
        float hg = (1.0 - g * g) / (4.0 * PI * x * sqrt(x));
        float toward = max(mu, 0.0);
        float t2 = toward * toward;
        float t8 = t2 * t2 * t2 * t2;
        float3 c = F.horizon.xyz * (0.86 + 0.14 * (1.0 + mu * mu)) + F.sunRadiance.xyz * (hg * F.horizon.w);
        return c + F.sunRadiance.xyz * (t8 * 0.04 * F.fog.w);
    }

    float3 applyFog(FRAME_ARGS float3 colour, float3 p) {
        float3 d = p - F.eye.xyz;
        float dist = length(d);
        float fy = d.y * F.fog.y;
        float shape = abs(fy) > 0.0001 ? (1.0 - exp(-fy)) / fy : 1.0 - fy * 0.5;
        float depth = F.fog.x * exp(-F.fog.y * (F.eye.y - F.fog.z)) * dist * shape;
        float keep = exp(-depth);
        float3 v = d / max(dist, 0.0001);
        return colour * keep + fogInscatter(F_PASS v) * (1.0 - keep);
    }

    float3 viewRay(FRAME_ARGS float2 ndc) {
        float t = F.forward.w;
        return normalize(F.forward.xyz + F.right.xyz * (ndc.x * t * F.right.w) + F.up.xyz * (ndc.y * t));
    }

    float3 toneMap(float3 c) {
        float3 v = float3(0.59719 * c.x + 0.35458 * c.y + 0.04823 * c.z,
                          0.07600 * c.x + 0.90834 * c.y + 0.01566 * c.z,
                          0.02840 * c.x + 0.13383 * c.y + 0.83777 * c.z);
        float3 a = v * (v + 0.0245786) - 0.000090537;
        float3 b = v * (0.983729 * v + 0.4329510) + 0.238081;
        v = a / b;
        float3 o = float3(1.60475 * v.x - 0.53108 * v.y - 0.07367 * v.z,
                          -0.10208 * v.x + 1.10813 * v.y - 0.00605 * v.z,
                          -0.00327 * v.x - 0.07276 * v.y + 1.07602 * v.z);
        return clamp(o, float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0));
    }

    float3 encodeSrgb(float3 c) {
        float3 x = clamp(c, float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0));
        float3 low = x * 12.92;
        float3 high = 1.055 * pow(x, float3(1.0 / 2.4, 1.0 / 2.4, 1.0 / 2.4)) - 0.055;
        return mix(high, low, step(x, float3(0.0031308, 0.0031308, 0.0031308)));
    }

    float3 finish(FRAME_ARGS float3 hdr) {
        return encodeSrgb(toneMap(max(hdr, float3(0.0, 0.0, 0.0)) * F.tone.x));
    }

    float luma(float3 c) {
        return dot(c, float3(0.299, 0.587, 0.114));
    }

    float3 smoothEdges(float3 c, float3 n, float3 s, float3 e, float3 w) {
        float lc = luma(c);
        float ln = luma(n);
        float ls = luma(s);
        float le = luma(e);
        float lw = luma(w);
        float top = max(max(max(ln, ls), max(le, lw)), lc);
        float bottom = min(min(min(ln, ls), min(le, lw)), lc);
        float range = top - bottom;
        if (range < max(0.05, top * 0.12)) {
            return c;
        }
        float across = abs(ln + ls - 2.0 * lc);
        float along = abs(le + lw - 2.0 * lc);
        float lift = clamp(abs((ln + ls + le + lw) * 0.25 - lc) / range, 0.0, 1.0);
        float amount = lift * lift * (3.0 - 2.0 * lift);
        amount = amount * amount * 0.75;
        float3 pair = across >= along ? (n + s) * 0.5 : (e + w) * 0.5;
        return c + (pair - c) * amount;
    }

    float ggx(float nh, float a) {
        float a2 = a * a;
        float d = nh * nh * (a2 - 1.0) + 1.0;
        return a2 / (PI * d * d);
    }

    float smith(float nv, float nl, float roughness) {
        float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
        return (nv / (nv * (1.0 - k) + k)) * (nl / (nl * (1.0 - k) + k));
    }

    float3 schlick(float3 f0, float cosine) {
        float m = 1.0 - clamp(cosine, 0.0, 1.0);
        float m5 = m * m * m * m * m;
        return f0 + (float3(1.0, 1.0, 1.0) - f0) * m5;
    }

    float3 sunSpecular(FRAME_ARGS float3 n, float3 v, float roughness, float3 f0) {
        float3 l = F.sun.xyz;
        float3 h = unitOr(v + l, v);
        float nl = max(dot(n, l), 0.0);
        float nv = max(dot(n, v), 0.0001);
        float nh = max(dot(n, h), 0.0);
        float a = max(roughness * roughness, 0.0004);
        float3 fresnel = schlick(f0, dot(v, h));
        return fresnel * (ggx(nh, a) * smith(nv, nl, roughness) / max(4.0 * nv * nl, 0.0001)) * nl;
    }

    float3 lightSurface(FRAME_ARGS float3 p, float3 n, float3 albedo, float roughness, float metalness, float sunlight, float occlusion) {
        float3 v = normalize(F.eye.xyz - p);
        float3 l = F.sun.xyz;
        float nl = max(dot(n, l), 0.0);
        float nv = max(dot(n, v), 0.0001);
        float3 f0 = mix(float3(0.04, 0.04, 0.04), albedo, float3(metalness, metalness, metalness));
        float3 h = unitOr(v + l, v);
        float3 fresnel = schlick(f0, dot(v, h));
        float3 diffuse = (float3(1.0, 1.0, 1.0) - fresnel) * (1.0 - metalness) * albedo / PI;
        float3 direct = (diffuse * nl + sunSpecular(F_PASS n, v, roughness, f0)) * F.sunRadiance.xyz * sunlight;
        float3 ambient = albedo * (1.0 - metalness) * skyAmbient(F_PASS n) * occlusion;
        float3 r = reflect(-v, n);
        r.y = abs(r.y);
        float gloss = occlusion * (1.0 - roughness) * (1.0 - roughness);
        float3 shine = gloss > 0.004 ? schlick(f0, nv) * skyRadiance(F_PASS r, 0.0) * gloss : float3(0.0, 0.0, 0.0);
        return direct + ambient + shine;
    }

    struct TerrainLook {
        float4 look;
        float4 blend;
    };

    TerrainLook terrainLook(DRAW_ARGS float3 p, float3 n, float dist) {
        float2 q = p.xz * D.detail.y;
        float3 broad = noised(p.xz * 0.0021);
        float3 mid = float3(0.0, 0.0, 0.0);
        float3 fine = float3(0.0, 0.0, 0.0);
        if (dist < 6000.0) {
            float closeness = 1.0 - smoothstep(3000.0, 6000.0, dist);
            mid = fractalNoise(q * 0.25, 3) * closeness;
            if (dist < 1500.0) {
                fine = noised(q * 3.1) * (1.0 - smoothstep(700.0, 1500.0, dist));
            }
        }
        float upness = n.y;
        float h = p.y + broad.x * 70.0 + mid.x * 14.0;
        float t = clamp(broad.x * 0.9 + 0.5 + mid.x * 0.3, 0.0, 1.0);
        float3 grass = mix(D.grass.xyz, D.meadow.xyz, float3(t, t, t));
        float rockW = 1.0 - smoothstep(D.rock.w - D.snow.w, D.rock.w + D.snow.w, upness + mid.x * 0.05);
        float snowW = smoothstep(D.grass.w - D.meadow.w, D.grass.w + D.meadow.w, h);
        snowW *= smoothstep(D.sand.w - 0.1, D.sand.w + 0.05, upness + mid.x * 0.06 + fine.x * 0.02);
        float above = p.y - D.detail.z;
        float sandW = 1.0 - smoothstep(D.detail.w * 0.4, D.detail.w, above + mid.x * 0.9);
        float3 rock = D.rock.xyz * (0.75 + 0.35 * (mid.x * 0.5 + 0.5) + 0.12 * fine.x);
        float3 albedo = mix(grass * (0.85 + 0.3 * (fine.x * 0.5 + 0.5)), rock, float3(rockW, rockW, rockW));
        float sandMix = sandW * (1.0 - rockW * 0.6);
        albedo = mix(albedo, D.sand.xyz * (0.9 + 0.15 * fine.x), float3(sandMix, sandMix, sandMix));
        float3 snow = D.snow.xyz * (0.94 + 0.06 * fine.x);
        albedo = mix(albedo, snow, float3(snowW, snowW, snowW));
        float wet = 1.0 - smoothstep(-0.3, 0.5, above);
        albedo = albedo * (1.0 - 0.5 * wet);
        float roughness = mix(mix(0.92, 0.72, rockW), 0.42, snowW) * (1.0 - 0.55 * wet);
        TerrainLook made;
        made.look = float4(albedo, roughness);
        made.blend = float4(rockW, sandMix, snowW, wet);
        return made;
    }

    float4 terrainAlbedo(DRAW_ARGS float3 p, float3 n, float dist) {
        return terrainLook(D_PASS p, n, dist).look;
    }

    float3 detailNormal(DRAW_ARGS float3 p, float3 n, float dist) {
        float fade = D.detail.x * clamp(1.0 - dist / 900.0, 0.0, 1.0);
        if (fade <= 0.0) {
            return n;
        }
        float3 g = fractalNoise(p.xz * D.detail.y, 3);
        return normalize(n - float3(g.y, 0.0, g.z) * (0.35 * fade));
    }

    float3 shadeMesh(FRAME_ARGS DRAW_ARGS float3 p, float3 n, float3 albedo, float4 material) {
        float dist = length(F.eye.xyz - p);
        float3 normal = unitOr(n, float3(0.0, 1.0, 0.0));
        float3 colour;
        if (D.place.w > 0.5) {
            float4 look = terrainAlbedo(D_PASS p, normal, dist);
            float3 bumped = detailNormal(D_PASS p, normal, dist);
            colour = lightSurface(F_PASS p, bumped, look.xyz * albedo, look.w, 0.0, material.z, material.w);
        } else {
            colour = lightSurface(F_PASS p, normal, albedo, material.x, material.y, material.z, material.w);
        }
        return applyFog(F_PASS colour, p);
    }

    struct Placed {
        float3 world;
        float3 normal;
        float2 base;
        float lift;
    };

    struct Instanced {
        float3 position;
        float3 normal;
        float shade;
    };

    Instanced plainVertex(float3 position, float3 normal) {
        Instanced made;
        made.position = position;
        made.normal = normal;
        made.shade = 1.0;
        return made;
    }

    Instanced instanceVertex(FRAME_ARGS DRAW_ARGS float3 position, float3 normal, float4 a, float4 b, float4 c, float4 d) {
        Instanced made;
        made.position = a.xyz * position.x + b.xyz * position.y + c.xyz * position.z + d.xyz;
        float3 turned = a.xyz * normal.x + b.xyz * normal.y + c.xyz * normal.z;
        made.normal = length(turned) > 0.000001 ? normalize(turned) : normal;
        made.shade = c.w;
        float sway = D.surfaceExtra.w * b.w;
        if (sway > 0.0) {
            float2 wind = F.wind.xy;
            float speed = length(wind);
            float2 toward = speed > 0.01 ? wind / speed : float2(0.8, 0.6);
            float h = max(position.y, 0.0);
            float t = F.eye.w;
            float gust = 0.65 + 0.35 * sin(t * 0.8 + dot(d.xz, float2(0.045, 0.061)));
            float flutter = 0.3 * sin(t * 2.7 + a.w) + 0.12 * sin(t * 5.3 + a.w * 1.7);
            float bend = sway * h * h * (gust + flutter);
            float2 side = float2(-toward.y, toward.x) * (0.25 * sway * h * h * sin(t * 1.9 + a.w * 0.6));
            made.position.xz += toward * bend + side;
            made.position.y -= 0.5 * bend * bend / max(h, 0.05) * step(0.0, h);
        }
        return made;
    }

    Placed placeVertex(FRAME_ARGS DRAW_ARGS float3 position, float3 normal) {
        Placed o;
        float3 world = (D.model * float4(position, 1.0)).xyz + float3(D.place.x, 0.0, D.place.y);
        o.normal = unitOr((D.model * float4(normal, 0.0)).xyz, float3(0.0, 1.0, 0.0));
        o.base = world.xz;
        o.lift = 0.0;
        if (D.place.z > 0.5) {
            int count = int(F.water.z);
            float3 offset = float3(0.0, 0.0, 0.0);
            for (int i = 0; i < count; i++) {
                float4 w = F.waves[i];
                float4 m = F.motion[i];
                float theta = w.z * dot(w.xy, world.xz) - m.x * F.eye.w + m.z;
                float c = cos(theta);
                float s = sin(theta);
                offset += float3(m.y * w.w * w.x * c, w.w * s, m.y * w.w * w.y * c);
            }
            world += offset;
            o.lift = offset.y;
        }
        o.world = world;
        return o;
    }

    bool clipped(FRAME_ARGS float3 world) {
        return F.up.w > 0.5 && world.y < F.water.x - 0.05;
    }

    float crestAt(FRAME_ARGS float2 base, float t, float footprint) {
        int displaced = min(int(F.water.z), 8);
        float jxx = 1.0;
        float jzz = 1.0;
        float jxz = 0.0;
        for (int i = 0; i < displaced; i++) {
            float4 w = F.waves[i];
            float4 m = F.motion[i];
            float keep = clamp((2.0 * PI / w.z / max(footprint, 0.0001) - 3.0) / 6.0, 0.0, 1.0);
            if (keep <= 0.0) {
                continue;
            }
            float s = sin(w.z * dot(w.xy, base) - m.x * t + m.z);
            float k = m.y * w.z * w.w * keep * s;
            jxx -= k * w.x * w.x;
            jzz -= k * w.y * w.y;
            jxz -= k * w.x * w.y;
        }
        float j = jxx * jzz - jxz * jxz;
        return clamp((0.8 - j) * 3.2, 0.0, 1.0);
    }

    float2 rainRings(FRAME_ARGS float2 at) {
        float2 p = at * F.motion[0].w;
        float cell = 1.5;
        float2 g = floor(p / cell);
        float period = 1.0 / max(F.rain.x, 0.01);
        float2 slope = float2(0.0, 0.0);
        for (int j = -1; j <= 1; j++) {
            for (int i = -1; i <= 1; i++) {
                float2 c = g + float2(float(i), float(j));
                float h1 = hash2(c);
                float h2 = hash2(c + float2(71.0, 13.0));
                float h3 = hash2(c + float2(137.0, 291.0));
                float age = fract(F.eye.w / period + h3) * period;
                float2 d = p - (c + float2(h1, h2)) * cell;
                float r = length(d);
                float x = r - age * 0.6;
                float life = max(1.0 - age / min(period, 1.6), 0.0);
                float envelope = exp(-x * x * 60.0) * life * life;
                slope += (d / max(r, 0.001)) * (sin(x * 34.0) * envelope);
            }
        }
        float heavy = F.motion[4].w;
        if (heavy > 0.0) {
            float2 wide = at * 1.05;
            float2 home = floor(wide / 1.6);
            for (int j = -1; j <= 1; j++) {
                for (int i = -1; i <= 1; i++) {
                    float2 c = home + float2(float(i) + 311.0, float(j) - 173.0);
                    float h1 = hash2(c);
                    float h2 = hash2(c + float2(17.0, 59.0));
                    float h3 = hash2(c + float2(83.0, 211.0));
                    float beat = 1.5 + 0.9 * h2;
                    float turn = F.eye.w / beat + h3;
                    float age = fract(turn) * beat;
                    float2 jump = float2(hash2(c + floor(turn) * 7.0), hash2(c - floor(turn) * 5.0));
                    float2 d = wide - (c - float2(311.0, -173.0) + jump) * 1.6;
                    float r = length(d);
                    float x = r - age * 0.75;
                    float life = max(1.0 - age / 1.5, 0.0);
                    float train = exp(-x * x * (70.0 - 34.0 * age)) + 0.45 * exp(-r * r * 22.0) * exp(-age * 3.0);
                    slope += (d / max(r, 0.001)) * (sin(x * (30.0 - 6.0 * age)) * train * life * (0.6 + 0.8 * h1) * 1.9 * heavy);
                }
            }
        }
        float inside = F.motion[1].w > 0.0 ? 1.0 - smoothstep(F.motion[1].w - 0.5, F.motion[1].w + 0.5, length(at - float2(F.motion[2].w, F.motion[3].w))) : 1.0;
        return slope * (F.rain.y * inside);
    }

    float2 bodyRipples(FRAME_ARGS float2 p) {
        float2 slope = float2(0.0, 0.0);
        int count = int(F.wind.z);
        for (int i = 0; i < count; i++) {
            float4 b = F.bodies[i];
            float2 d = p - b.xy;
            float r = length(d);
            if (b.z < 0.0) {
                float age = -b.z;
                float front = age * 1.15;
                float x = r - front;
                float spread = 0.1 + 0.16 * age;
                float train = exp(-(x * x) / (2.0 * spread * spread)) + 0.5 * exp(-r * r * 5.0) * exp(-age * 2.2);
                slope += (d / max(r, 0.001)) * (sin(x * 15.0 / (1.0 + 0.35 * age)) * train * b.w * exp(-age * 0.75) / (1.0 + 0.35 * r));
                continue;
            }
            float outside = max(r - b.z, 0.0);
            float k = 6.0 / max(b.z, 0.1);
            float envelope = exp(-outside / (b.z * 7.0)) * clamp(outside / (b.z * 0.4), 0.0, 1.0);
            slope += (d / max(r, 0.001)) * (sin(k * outside - 5.0 * F.eye.w) * envelope * b.w);
        }
        return slope;
    }

    struct WaterPrep {
        float3 normal;
        float3 view;
        float3 sky;
        float2 reflectUV;
        float2 refractUV;
        float fresnel;
        float jacobian;
        float foam;
        float variance;
        float distance;
    };

    WaterPrep prepareWater(FRAME_ARGS float3 p, float2 base, float depth, float2 pixel) {
        WaterPrep o;
        float3 toEye = F.eye.xyz - p;
        float dist = length(toEye);
        float3 v = toEye / max(dist, 0.0001);
        float footprint = dist * 2.0 * F.forward.w * F.viewport.w / max(abs(dot(v, float3(0.0, 1.0, 0.0))), 0.08);
        int count = int(F.water.w);
        int displaced = int(F.water.z);
        float nx = 0.0;
        float ny = 1.0;
        float nz = 0.0;
        float jxx = 1.0;
        float jzz = 1.0;
        float jxz = 0.0;
        float variance = 0.0;
        for (int i = 0; i < count; i++) {
            float4 w = F.waves[i];
            float4 m = F.motion[i];
            float wavelength = 2.0 * PI / w.z;
            float keep = clamp((wavelength / max(footprint, 0.0001) - 3.0) / 6.0, 0.0, 1.0);
            if (keep <= 0.0) {
                float gone = w.z * w.w;
                variance += gone * gone * 0.5;
                continue;
            }
            float theta = w.z * dot(w.xy, base) - m.x * F.eye.w + m.z;
            float c = cos(theta);
            float s = sin(theta);
            float ka = w.z * w.w * keep;
            nx -= w.x * ka * c;
            nz -= w.y * ka * c;
            ny -= m.y * ka * s;
            if (i < displaced) {
                jxx -= m.y * ka * s * w.x * w.x;
                jzz -= m.y * ka * s * w.y * w.y;
                jxz -= m.y * ka * s * w.x * w.y;
            }
            float lost = w.z * w.w * (1.0 - keep);
            variance += lost * lost * 0.5;
        }
        float3 n = normalize(float3(nx, ny, nz));
        float2 slope = float2(0.0, 0.0);
        if (F.waterSurface.y > 0.0) {
            float gust = 1.0;
            if (F.rain.z > 0.0) {
                float2 g = (base - F.wind.xy * F.eye.w) * F.rain.w;
                float gn = fractalNoise(g, 3).x;
                gust = mix(1.0, smoothstep(-0.3, 0.4, gn) * 1.9 + 0.08, F.rain.z);
            }
            float fade = clamp(1.0 - dist / 400.0, 0.0, 1.0) * F.waterSurface.y * gust;
            if (fade > 0.0) {
                float scale = F.waterSurface.z;
                float2 drift = F.wind.xy * (F.eye.w * F.waterSurface.w);
                float3 r1 = fractalNoise((base - drift) * scale, 3);
                float3 r2 = fractalNoise((base - drift * 1.7) * scale * 2.7 + float2(31.0, -17.0), 2);
                slope += (float2(r1.y, r1.z) + float2(r2.y, r2.z) * 0.5) * scale * 0.06 * fade;
            }
            float distant = (1.0 - clamp(1.0 - dist / 400.0, 0.0, 1.0)) * F.waterSurface.y * gust * 0.02;
            variance += distant * distant;
        }
        float closeBy = clamp(1.0 - dist * F.motion[0].w / 90.0, 0.0, 1.0);
        if (F.rain.x > 0.0 && closeBy > 0.0) {
            slope += rainRings(F_PASS base) * closeBy;
        }
        if (F.wind.z > 0.0) {
            slope += bodyRipples(F_PASS base) * clamp(1.0 - dist / 300.0, 0.0, 1.0);
        }
        n = normalize(n - float3(slope.x, 0.0, slope.y));
        if (dot(n, v) < 0.02) {
            n = normalize(n + v * (0.02 - dot(n, v)));
        }
        float nv = max(dot(n, v), 0.0001);
        o.normal = n;
        o.view = v;
        o.fresnel = schlick(float3(0.02, 0.02, 0.02), nv).x;
        float3 r = reflect(-v, n);
        r.y = abs(r.y);
        o.sky = skyWithClouds(F_PASS r, 0.0);
        float2 uv = pixel * F.viewport.zw;
        float bend = clamp(1.0 - dist / 600.0, 0.2, 1.0);
        o.reflectUV = uv + float2(n.x, n.z * F.tone.z) * 0.06 * bend;
        float shore = clamp(depth * 0.5, 0.0, 1.0);
        o.refractUV = uv - float2(n.x, n.z * F.tone.z) * F.waterScatter.w * shore * bend;
        o.jacobian = jxx * jzz - jxz * jxz;
        float t = F.eye.w;
        float foam = clamp((0.8 - o.jacobian) * 3.2, 0.0, 1.0);
        if (dist < 1500.0) {
            foam = max(foam, crestAt(F_PASS base, t - 0.9, footprint) * 0.65);
            foam = max(foam, crestAt(F_PASS base, t - 2.2, footprint) * 0.3);
        }
        o.foam = foam;
        o.variance = variance;
        o.distance = dist;
        return o;
    }

    float3 shadeWater(FRAME_ARGS WaterPrep w, float3 p, float2 base, float lift, float depth, float sunlight, float3 reflected, float3 behind) {
        float3 n = w.normal;
        float3 v = w.view;
        float3 l = F.sun.xyz;
        float nv = max(dot(n, v), 0.0001);
        float roughness = sqrt(F.waterSurface.x * F.waterSurface.x + w.variance);
        roughness = clamp(roughness, 0.02, 0.6);
        float3 path = F.waterAbsorption.xyz * (depth / max(v.y, 0.12) + depth);
        float3 through = exp(-path);
        float3 light = F.sunRadiance.xyz * max(l.y, 0.0) * sunlight;
        float3 ambient = skyAmbient(F_PASS float3(0.0, 1.0, 0.0));
        float3 body = F.waterScatter.xyz * (light * 0.6 + ambient);
        float toward = clamp(dot(v, -l) * 0.5 + 0.5, 0.0, 1.0);
        float crest = clamp(lift * 0.35 + 0.45, 0.0, 1.5);
        float glow = pow(toward, 4.0) * 2.0 + 0.1;
        float thin = pow(clamp(1.0 - nv, 0.0, 1.0), 2.0);
        float3 subsurface = F.waterSubsurface.xyz * F.sunRadiance.xyz * sunlight * crest * glow * (0.35 + 0.65 * thin);
        float3 inside = body + subsurface;
        float3 water = behind * through + inside * (float3(1.0, 1.0, 1.0) - through);
        float fresnel = w.fresnel;
        float3 spec = sunSpecular(F_PASS n, v, roughness, float3(0.02, 0.02, 0.02)) * F.sunRadiance.xyz * sunlight;
        float3 colour = reflected * fresnel + water * (1.0 - fresnel) + spec;
        float crestFoam = w.foam * F.waterSubsurface.w;
        float shoreFoam = (1.0 - smoothstep(0.0, 0.9, depth)) * F.waterAbsorption.w * (1.0 - smoothstep(150.0, 600.0, w.distance));
        float foamFade = clamp(1.0 - w.distance / 3500.0, 0.0, 1.0);
        float foam = 0.0;
        if ((crestFoam > 0.0 || shoreFoam > 0.0) && foamFade > 0.0) {
            float t = F.eye.w * 0.07;
            float3 grain = fractalNoise(base * 0.32 + float2(t, -t * 0.7), 4);
            float3 lace = noised(base * 2.4 - float2(t * 2.0, t));
            float pattern = clamp(grain.x * 0.9 + 0.55 + lace.x * 0.25, 0.0, 1.0);
            foam = clamp(crestFoam * (0.3 + 1.6 * pattern) - (1.0 - pattern) * 0.55, 0.0, 1.0);
            foam = max(foam, clamp(shoreFoam * (pattern * 1.6 - 0.3), 0.0, 1.0));
            foam *= foamFade;
        }
        float3 foamLight = float3(0.85, 0.88, 0.9) * (F.sunRadiance.xyz * max(dot(n, l), 0.0) * sunlight / PI + skyAmbient(F_PASS n));
        colour = mix(colour, foamLight, float3(foam, foam, foam));
        return applyFog(F_PASS colour, p);
    }
    """

    static let surface = """
    float3 shadeSurface(FRAME_ARGS DRAW_ARGS float3 p, float3 n, float3 albedo, float4 material, float2 uv, float4 tangent, float3 local, float3 localNormal,
                        float4 tracedShade, float4 tracedIndirect, float4 tracedReflection MAPS_PARAM ENV_PARAM LIGHTS_PARAM) {
        float textured = D.maps.x + D.maps.y + D.maps.z + D.maps.w + dot(D.emission.xyz, float3(1.0, 1.0, 1.0));
        if (F.ibl.x < 0.5 && F.lighting.x < 0.5 && textured <= 0.0) {
            return shadeMesh(F_PASS D_PASS p, n, albedo, material);
        }
        float dist = length(F.eye.xyz - p);
        float3 normal = unitOr(n, float3(0.0, 1.0, 0.0));
        float3 base = albedo;
        float3 shading = normal;
        float rough = material.x;
        float metal = material.y;
        float openness = material.w;
        float occlusion = 1.0;
        float3 emission = float3(0.0, 0.0, 0.0);
        float coat = D.coat.x;
        if (D.place.w > 0.5) {
            TerrainLook terrain = terrainLook(D_PASS p, normal, dist);
            float4 look = terrain.look;
            shading = detailNormal(D_PASS p, normal, dist);
            base = look.xyz * albedo;
            rough = look.w;
            metal = 0.0;
            float3 dpx = DERIV_X(p);
            float3 dpy = DERIV_Y(p);
            if (D.maps.x > 0.5 && dist < D.surfaceExtra.y) {
                TerrainLayers layers = terrainLayers(D_PASS p, normal, dpx, dpy, terrain.blend, dist MAPS_PASS);
                float near = 1.0 - smoothstep(D.surfaceExtra.y * 0.6, D.surfaceExtra.y, dist);
                float wet = terrain.blend.w;
                base = mix(base, layers.albedo * albedo * (1.0 - 0.5 * wet), float3(near, near, near));
                rough = mix(rough, layers.roughness * (1.0 - 0.55 * wet), near);
                float3 bent = mix(shading, layers.normal, near);
                shading = length(bent) > 0.0001 ? normalize(bent) : shading;
                occlusion *= mix(1.0, layers.occlusion, near);
            }
            if (D.surfaceExtra.x > 0.0) {
                float2 mq = p.xz / max(D.surfaceExtra.w, 1.0);
                float broadShade = noised(mq).x * 0.6 + noised(mq * 2.7 + float2(3.1, 7.7)).x * 0.4;
                float hue = noised(mq * 0.63 + float2(17.0, 5.0)).x;
                float k = D.surfaceExtra.x;
                float3 warmth = float3(1.0 + 0.12 * k * hue, 1.0, 1.0 - 0.12 * k * hue);
                base = base * warmth * (1.0 + 0.35 * k * broadShade);
            }
        } else {
            SurfaceSample s = sampleSurface(D_PASS albedo, normal, float4(material.xyz, 1.0), uv, tangent, local, localNormal MAPS_PASS);
            base = s.albedo;
            shading = s.normal;
            rough = s.roughness;
            metal = s.metalness;
            occlusion = s.occlusion;
            emission = s.emission;
            coat *= D.coat.z > 0.5 ? s.coatMask : 1.0;
        }
        float skyOcclusion = occlusion * min(openness, tracedShade.z);
        occlusion *= tracedShade.z;
        float3 colour;
        if (F.ibl.x > 0.5) {
            colour = sunDirect(F_PASS p, shading, base, rough, metal, material.z) + imageAmbient(F_PASS p, shading, normal, base, rough, metal, occlusion, skyOcclusion, tracedIndirect, tracedReflection ENV_PASS);
        } else {
            colour = lightSurface(F_PASS p, shading, base, rough, metal, material.z, skyOcclusion);
        }
        colour += localLights(F_PASS p, shading, base, rough, metal LIGHTS_PASS) * tracedShade.y;
        if (coat > 0.0) {
            float3 v = normalize(F.eye.xyz - p);
            float nv = max(dot(normal, v), 0.0001);
            float coatRough = D.coat.y;
            float fc = 0.04 + 0.96 * pow(1.0 - nv, 5.0);
            float3 coatF0 = float3(0.04, 0.04, 0.04);
            float3 coatLight = sunSpecular(F_PASS normal, v, coatRough, coatF0) * F.sunRadiance.xyz * material.z;
            float3 r = reflect(-v, normal);
            float3 seen;
            if (F.ibl.x > 0.5) {
                seen = mix(SAMPLE_CUBE(environmentMap, r, coatRough * (F.ibl.w - 1.0)).xyz, tracedReflection.xyz, tracedReflection.w) * (F.ibl.z * F.tone.y);
            } else {
                seen = skyRadiance(F_PASS r, 0.0) * F.tone.y;
            }
            float horizon = clamp(1.0 + dot(r, normal), 0.0, 1.0);
            float coatOcclusion = F.ibl.x > 0.5 ? mix(skyOcclusion, occlusion, tracedReflection.w) : skyOcclusion;
            coatLight += seen * environmentBRDF(coatF0, coatRough, nv) * (coatOcclusion * horizon * horizon);
            colour = colour * (1.0 - fc * coat) + coatLight * coat;
        }
        colour += emission;
        return applyFog(F_PASS colour, p);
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
    #define SHADOW_PARAM , depth2d<float> shadowMap
    #define SHADOW_PASS , shadowMap
    #define FETCH_SHADOW(c) shadowMap.read(uint2(c))
    #define TONE_IMAGE texture2d<float> image, sampler smooth, float toneScale
    #define TONE_AT(q) (image.sample(smooth, (q) * F.viewport.zw).xyz * toneScale)
    """

    static let metalFeaturePrelude = join(metalHeader, types, functions)

    static func glslFeature(_ stage: String, _ source: String, main: String) -> String {
        join(glslPrelude, "#define \(stage)", types, glslBlocks, functions, source, main)
    }

    static let metal = join(metalHeader, types, functions, LightShading.metalHeader, LightShading.functions, LightShading.grading, surface, """

    struct VertexIn {
        packed_float3 position;
        packed_float3 normal;
        packed_float3 albedo;
        float roughness;
        float metalness;
        float sunlight;
        float occlusion;
        float depth;
    };

    struct SurfaceIn {
        packed_float2 uv;
        packed_float4 tangent;
    };

    struct Shaded {
        float4 clip [[position]];
        float3 world;
        float3 normal;
        float3 albedo;
        float4 material;
        float depth;
        float2 base;
        float lift;
        float2 uv;
        float4 tangent;
        float3 local;
        float3 localNormal;
    };

    struct Screen {
        float4 clip [[position]];
        float2 ndc;
    };

    vertex Screen screen_vertex(uint id [[vertex_id]]) {
        float2 corners[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
        Screen out;
        out.clip = float4(corners[id], 0.0, 1.0);
        out.ndc = corners[id];
        return out;
    }

    vertex Screen far_vertex(uint id [[vertex_id]]) {
        float2 corners[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
        Screen out;
        out.clip = float4(corners[id], 1.0, 1.0);
        out.ndc = corners[id];
        return out;
    }

    fragment float4 sky_fragment(Screen in [[stage_in]], constant Frame &frame [[buffer(1)]]) {
        return float4(skyWithClouds(frame, viewRay(frame, in.ndc), 1.0), 1.0);
    }

    vertex Shaded mesh_vertex(uint id [[vertex_id]], uint instance [[instance_id]], const device VertexIn *vertices [[buffer(0)]],
                              constant Frame &frame [[buffer(1)]], constant Draw &draw [[buffer(2)]], const device SurfaceIn *surface [[buffer(8)]],
                              const device float4 *instances [[buffer(9)]]) {
        VertexIn v = vertices[id];
        Instanced placed = plainVertex(float3(v.position), float3(v.normal));
        if (draw.surfaceExtra.z > 0.5) {
            uint k = instance * 4u;
            placed = instanceVertex(frame, draw, float3(v.position), float3(v.normal), instances[k], instances[k + 1u], instances[k + 2u], instances[k + 3u]);
        }
        Placed p = placeVertex(frame, draw, placed.position, placed.normal);
        Shaded out;
        out.clip = frame.viewProjection * float4(p.world, 1.0);
        out.world = p.world;
        out.normal = p.normal;
        out.albedo = float3(v.albedo) * placed.shade;
        out.material = float4(v.roughness, v.metalness, v.sunlight * cloudShadow(frame, p.world), v.occlusion);
        out.depth = v.depth;
        out.base = p.base;
        out.lift = p.lift;
        out.local = float3(v.position);
        out.localNormal = float3(v.normal);
        out.uv = float2(0.0, 0.0);
        out.tangent = float4(0.0, 0.0, 0.0, 0.0);
        if (draw.tint.w > 0.5) {
            SurfaceIn e = surface[id];
            float4 t = float4(e.tangent);
            out.uv = float2(e.uv);
            out.tangent = float4((draw.model * float4(t.xyz, 0.0)).xyz, t.w);
        }
        return out;
    }

    vertex float4 caster_vertex(uint id [[vertex_id]], uint instance [[instance_id]], const device VertexIn *vertices [[buffer(0)]],
                                constant Frame &frame [[buffer(1)]], constant Draw &draw [[buffer(2)]], constant float4x4 &caster [[buffer(3)]],
                                const device float4 *instances [[buffer(9)]]) {
        VertexIn v = vertices[id];
        Instanced placed = plainVertex(float3(v.position), float3(v.normal));
        if (draw.surfaceExtra.z > 0.5) {
            uint k = instance * 4u;
            placed = instanceVertex(frame, draw, float3(v.position), float3(v.normal), instances[k], instances[k + 1u], instances[k + 2u], instances[k + 3u]);
        }
        Placed p = placeVertex(frame, draw, placed.position, placed.normal);
        return caster * float4(p.world, 1.0);
    }

    struct Carry {
        float4 now;
        float4 before;
        float4 rows[3];
    };

    struct Moved {
        float4 clip [[position]];
        float3 now;
        float3 before;
    };

    vertex Moved motion_vertex(uint id [[vertex_id]], uint instance [[instance_id]], const device VertexIn *vertices [[buffer(0)]],
                               constant Frame &frame [[buffer(1)]], constant Draw &draw [[buffer(2)]], constant Carry &carry [[buffer(3)]],
                               const device float4 *instances [[buffer(9)]]) {
        VertexIn v = vertices[id];
        Instanced placed = plainVertex(float3(v.position), float3(v.normal));
        if (draw.surfaceExtra.z > 0.5) {
            uint k = instance * 4u;
            placed = instanceVertex(frame, draw, float3(v.position), float3(v.normal), instances[k], instances[k + 1u], instances[k + 2u], instances[k + 3u]);
        }
        float3 world = placeVertex(frame, draw, placed.position, placed.normal).world;
        float3 arm = world - carry.now.xyz;
        float3 earlier = carry.before.xyz + float3(dot(carry.rows[0].xyz, arm), dot(carry.rows[1].xyz, arm), dot(carry.rows[2].xyz, arm));
        Moved out;
        out.clip = frame.viewProjection * float4(world, 1.0);
        out.now = (frame.currentViewProjection * float4(world, 1.0)).xyw;
        out.before = (frame.previousViewProjection * float4(earlier, 1.0)).xyw;
        return out;
    }

    fragment float4 motion_fragment(Moved in [[stage_in]], constant Frame &frame [[buffer(1)]]) {
        float2 step = in.before.xy / max(in.before.z, 0.0001) - in.now.xy / max(in.now.z, 0.0001);
        return float4(0.5 * step.x, -0.5 * step.y * frame.tone.z, 0.0, 1.0);
    }

    vertex float4 shadow_vertex(uint id [[vertex_id]], uint instance [[instance_id]], const device VertexIn *vertices [[buffer(0)]],
                                constant Frame &frame [[buffer(1)]], constant Draw &draw [[buffer(2)]], const device float4 *instances [[buffer(9)]]) {
        VertexIn v = vertices[id];
        Instanced placed = plainVertex(float3(v.position), float3(v.normal));
        if (draw.surfaceExtra.z > 0.5) {
            uint k = instance * 4u;
            placed = instanceVertex(frame, draw, float3(v.position), float3(v.normal), instances[k], instances[k + 1u], instances[k + 2u], instances[k + 3u]);
        }
        Placed p = placeVertex(frame, draw, placed.position, placed.normal);
        return frame.lightViewProjection * float4(p.world, 1.0);
    }

    fragment float4 mesh_fragment(Shaded in [[stage_in]], constant Frame &frame [[buffer(1)]], constant Draw &draw [[buffer(2)]],
                                  depth2d<float> shadowMap [[texture(2)]],
                                  texture2d<float> albedoMap [[texture(9)]], texture2d<float> normalMap [[texture(10)]],
                                  texture2d<float> ormMap [[texture(11)]], texture2d<float> emissiveMap [[texture(12)]],
                                  texturecube<float> environmentMap [[texture(13)]], texturecube<float> irradianceMap [[texture(14)]],
                                  depth2d<float> localShadows [[texture(15)]],
                                  texture2d<float> tracedShadeMap [[texture(16)]], texture2d<float> tracedIndirectMap [[texture(17)]],
                                  texture2d<float> tracedReflectionMap [[texture(18)]], texture2d<float> occlusionMap [[texture(19)]],
                                  const device float4 *lightData [[buffer(10)]], const device uint2 *clusterData [[buffer(11)]],
                                  const device uint *lightIndex [[buffer(12)]], const device float4 *shadowData [[buffer(13)]]) {
        if (clipped(frame, in.world)) {
            discard_fragment();
        }
        float4 material = in.material;
        float3 facing = normalize(in.normal);
        float4 shade = float4(1.0, 1.0, 1.0, 1.0);
        float4 indirect = float4(0.0, 0.0, 0.0, 0.0);
        float4 reflected = float4(0.0, 0.0, 0.0, 0.0);
        if (dot(frame.traced, float4(1.0, 1.0, 1.0, 1.0)) > 0.5) {
            uint2 at = uint2(in.clip.xy);
            TracedSample t = tracedInputs(frame, tracedShadeMap.read(at), tracedIndirectMap.read(at), tracedReflectionMap.read(at));
            shade = t.shade;
            indirect = t.indirect;
            reflected = t.reflection;
        }
        if (frame.traced.x > 0.5) {
            material.z *= dot(facing, frame.sun.xyz) < -0.1 ? 0.0 : shade.x;
        } else {
            material.z *= dot(facing, frame.sun.xyz) < -0.1 ? 0.0 : shadowFactor(frame, in.world, facing SHADOW_PASS);
        }
        if (frame.occlusion.x > 0.5) {
            float2 q = in.clip.xy * 0.5 - float2(0.5, 0.5);
            int2 i = int2(floor(q));
            float2 f = q - floor(q);
            int2 top = int2(int(occlusionMap.get_width()), int(occlusionMap.get_height())) - 1;
            float4 a = occlusionMap.read(uint2(clamp(i, int2(0, 0), top)));
            float4 b = occlusionMap.read(uint2(clamp(i + int2(1, 0), int2(0, 0), top)));
            float4 c = occlusionMap.read(uint2(clamp(i + int2(0, 1), int2(0, 0), top)));
            float4 d = occlusionMap.read(uint2(clamp(i + int2(1, 1), int2(0, 0), top)));
            shade.z *= screenOcclusion(a, b, c, d, f, length(in.world - frame.eye.xyz));
        }
        float3 colour = shadeSurface(frame, draw, in.world, in.normal, in.albedo, material, in.uv, in.tangent, in.local, in.localNormal,
                                     shade, indirect, reflected MAPS_PASS ENV_PASS LIGHTS_PASS);
        return float4(colour, 1.0);
    }

    fragment float4 water_fragment(Shaded in [[stage_in]], constant Frame &frame [[buffer(1)]], constant Draw &draw [[buffer(2)]],
                                   texture2d<float> reflection [[texture(0)]], texture2d<float> scene [[texture(1)]],
                                   depth2d<float> shadowMap [[texture(2)]]) {
        constexpr sampler linear(filter::linear, address::clamp_to_edge);
        WaterPrep w = prepareWater(frame, in.world, in.base, in.depth, in.clip.xy);
        float3 reflected = frame.water.y > 0.5 ? reflection.sample(linear, w.reflectUV).xyz : w.sky;
        float3 behind = scene.sample(linear, w.refractUV).xyz;
        float sunlight = in.material.z * shadowFactor(frame, in.world, float3(0.0, 1.0, 0.0) SHADOW_PASS);
        float3 colour = shadeWater(frame, w, in.world, in.base, in.lift, in.depth, sunlight, reflected, behind);
        return float4(colour, 1.0);
    }

    fragment float4 upscale_fragment(Screen in [[stage_in]], constant float4 &inverse [[buffer(0)]], texture2d<float> picture [[texture(0)]]) {
        constexpr sampler smooth(filter::linear, address::clamp_to_edge);
        return picture.sample(smooth, in.clip.xy * inverse.xy);
    }

    fragment float4 tone_fragment(Screen in [[stage_in]], constant Frame &frame [[buffer(1)]], texture2d<float> hdr [[texture(0)]],
                                  texture2d<float> exposureMap [[texture(1)]], constant float4 &toneExposure [[buffer(6)]]) {
        int2 p = int2(in.clip.xy);
        int2 top = int2(frame.viewport.xy) - 1;
        float k = toneExposure.x > 0.5 ? exp2(exposureMap.read(uint2(0, 0)).x) / max(frame.tone.x, 0.000001) : 1.0;
        float3 c = grade(frame, hdr.read(uint2(p)).xyz * k);
        if (frame.post.w > 0.5) {
            return float4(c, 1.0);
        }
        float3 n = grade(frame, hdr.read(uint2(clamp(p + int2(0, -1), int2(0, 0), top))).xyz * k);
        float3 s = grade(frame, hdr.read(uint2(clamp(p + int2(0, 1), int2(0, 0), top))).xyz * k);
        float3 e = grade(frame, hdr.read(uint2(clamp(p + int2(1, 0), int2(0, 0), top))).xyz * k);
        if (frame.filmicExtra.w > 0.5) {
            constexpr sampler smooth(filter::linear, address::clamp_to_edge);
            return float4(fxaa(hdr, smooth, k, frame, in.clip.xy, c), 1.0);
        }
        float3 w = grade(frame, hdr.read(uint2(clamp(p + int2(-1, 0), int2(0, 0), top))).xyz * k);
        return float4(smoothEdges(c, n, s, e, w), 1.0);
    }
    """, LightShading.metalBake, LightShading.metalTemporal, LightShading.metalOcclusion, LightShading.metalExposure)

    static let glslPrelude = """
    #version 410 core
    #define float2 vec2
    #define float3 vec3
    #define float4 vec4
    #define float4x4 mat4
    #define int2 ivec2
    #define uint2 uvec2
    #define FRAME_ARGS
    #define FRAME_LAST
    #define DRAW_ARGS
    #define DRAW_LAST
    #define F_PASS
    #define F_ONLY
    #define D_PASS
    #define F frame
    #define D draw
    #define SHADOW_PARAM
    #define SHADOW_PASS
    #define FETCH_SHADOW(c) texelFetch(shadowMap, ivec2(c), 0).x
    #define TONE_IMAGE sampler2D image, float toneScale
    #define TONE_AT(q) (texture(image, (q) * F.viewport.zw).xyz * toneScale)
    uniform sampler2D shadowMap;
    """

    static let glslBlocks = """
    layout(std140) uniform FrameBlock { Frame frame; };
    layout(std140) uniform DrawBlock { Draw draw; };
    """

    static let glslScreenVertex = join(glslPrelude, types, glslBlocks, functions, """
    out vec2 ndc;
    void main() {
        vec2 corners[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
        ndc = corners[gl_VertexID];
        gl_Position = vec4(ndc, 0.0, 1.0);
    }
    """)

    static let glslFarVertex = join(glslPrelude, types, glslBlocks, functions, """
    out vec2 ndc;
    void main() {
        vec2 corners[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
        ndc = corners[gl_VertexID];
        gl_Position = vec4(ndc, 1.0, 1.0);
    }
    """)

    static let glslSkyFragment = join(glslPrelude, types, glslBlocks, functions, """
    in vec2 ndc;
    out vec4 result;
    void main() {
        result = vec4(skyWithClouds(viewRay(ndc), 1.0), 1.0);
    }
    """)

    static let glslMeshAttributes = """
    layout(location = 0) in vec3 position;
    layout(location = 1) in vec3 normal;
    layout(location = 2) in vec3 albedo;
    layout(location = 3) in vec4 material;
    layout(location = 4) in float depth;
    layout(location = 5) in vec2 uv;
    layout(location = 6) in vec4 tangent;
    uniform samplerBuffer instanceData;

    Instanced placedVertex() {
        if (draw.surfaceExtra.z > 0.5) {
            int k = gl_InstanceID * 4;
            return instanceVertex(position, normal, texelFetch(instanceData, k), texelFetch(instanceData, k + 1), texelFetch(instanceData, k + 2),
                                  texelFetch(instanceData, k + 3));
        }
        return plainVertex(position, normal);
    }
    """

    static let glslMeshVertex = join(glslPrelude, types, glslBlocks, functions, glslMeshAttributes, """
    out vec3 vWorld;
    out vec3 vNormal;
    out vec3 vAlbedo;
    out vec4 vMaterial;
    out float vDepth;
    out vec2 vBase;
    out float vLift;
    out vec2 vUV;
    out vec4 vTangent;
    out vec3 vLocal;
    out vec3 vLocalNormal;
    void main() {
        Instanced placed = placedVertex();
        Placed p = placeVertex(placed.position, placed.normal);
        gl_Position = frame.viewProjection * vec4(p.world, 1.0);
        vWorld = p.world;
        vNormal = p.normal;
        vAlbedo = albedo * placed.shade;
        vMaterial = vec4(material.xy, material.z * cloudShadow(p.world), material.w);
        vDepth = depth;
        vBase = p.base;
        vLift = p.lift;
        vLocal = position;
        vLocalNormal = normal;
        vUV = vec2(0.0);
        vTangent = vec4(0.0);
        if (draw.tint.w > 0.5) {
            vUV = uv;
            vTangent = vec4((draw.model * vec4(tangent.xyz, 0.0)).xyz, tangent.w);
        }
    }
    """)

    static let glslCasterVertex = join(glslPrelude, types, glslBlocks, functions, glslMeshAttributes, """
    uniform mat4 caster;
    void main() {
        Instanced placed = placedVertex();
        Placed p = placeVertex(placed.position, placed.normal);
        gl_Position = caster * vec4(p.world, 1.0);
    }
    """)

    static let glslMotionVertex = join(glslPrelude, types, glslBlocks, functions, glslMeshAttributes, """
    uniform vec4 carry[5];
    out vec3 vNow;
    out vec3 vBefore;
    void main() {
        Instanced placed = placedVertex();
        vec3 world = placeVertex(placed.position, placed.normal).world;
        vec3 arm = world - carry[0].xyz;
        vec3 earlier = carry[1].xyz + vec3(dot(carry[2].xyz, arm), dot(carry[3].xyz, arm), dot(carry[4].xyz, arm));
        gl_Position = frame.viewProjection * vec4(world, 1.0);
        vNow = (frame.currentViewProjection * vec4(world, 1.0)).xyw;
        vBefore = (frame.previousViewProjection * vec4(earlier, 1.0)).xyw;
    }
    """)

    static let glslMotionFragment = join(glslPrelude, types, glslBlocks, """
    in vec3 vNow;
    in vec3 vBefore;
    out vec4 result;
    void main() {
        vec2 step = vBefore.xy / max(vBefore.z, 0.0001) - vNow.xy / max(vNow.z, 0.0001);
        result = vec4(0.5 * step.x, -0.5 * step.y * frame.tone.z, 0.0, 1.0);
    }
    """)

    static let glslShadowVertex = join(glslPrelude, types, glslBlocks, functions, glslMeshAttributes, """
    void main() {
        Instanced placed = placedVertex();
        Placed p = placeVertex(placed.position, placed.normal);
        gl_Position = frame.lightViewProjection * vec4(p.world, 1.0);
    }
    """)

    static let glslShadowFragment = """
    #version 410 core
    out vec4 result;
    void main() {
        result = vec4(1.0);
    }
    """

    static let glslMeshInputs = """
    in vec3 vWorld;
    in vec3 vNormal;
    in vec3 vAlbedo;
    in vec4 vMaterial;
    in float vDepth;
    in vec2 vBase;
    in float vLift;
    in vec2 vUV;
    in vec4 vTangent;
    in vec3 vLocal;
    in vec3 vLocalNormal;
    out vec4 result;
    """

    static let glslMeshFragment = join(glslPrelude, types, glslBlocks, functions, LightShading.glslHeader, LightShading.functions, surface, glslMeshInputs, """
    void main() {
        if (clipped(vWorld)) {
            discard;
        }
        vec4 material = vMaterial;
        vec3 facing = normalize(vNormal);
        vec4 shade = vec4(1.0);
        vec4 indirect = vec4(0.0);
        vec4 reflected = vec4(0.0);
        if (dot(frame.traced, vec4(1.0)) > 0.5) {
            ivec2 at = ivec2(gl_FragCoord.xy);
            TracedSample t = tracedInputs(texelFetch(tracedShadeMap, at, 0), texelFetch(tracedIndirectMap, at, 0), texelFetch(tracedReflectionMap, at, 0));
            shade = t.shade;
            indirect = t.indirect;
            reflected = t.reflection;
        }
        if (frame.traced.x > 0.5) {
            material.z *= dot(facing, frame.sun.xyz) < -0.1 ? 0.0 : shade.x;
        } else {
            material.z *= dot(facing, frame.sun.xyz) < -0.1 ? 0.0 : shadowFactor(vWorld, facing);
        }
        if (frame.occlusion.x > 0.5) {
            vec2 q = gl_FragCoord.xy * 0.5 - vec2(0.5);
            ivec2 i = ivec2(floor(q));
            vec2 f = q - floor(q);
            ivec2 top = textureSize(occlusionMap, 0) - 1;
            vec4 a = texelFetch(occlusionMap, clamp(i, ivec2(0), top), 0);
            vec4 b = texelFetch(occlusionMap, clamp(i + ivec2(1, 0), ivec2(0), top), 0);
            vec4 c = texelFetch(occlusionMap, clamp(i + ivec2(0, 1), ivec2(0), top), 0);
            vec4 d = texelFetch(occlusionMap, clamp(i + ivec2(1, 1), ivec2(0), top), 0);
            shade.z *= screenOcclusion(a, b, c, d, f, length(vWorld - frame.eye.xyz));
        }
        result = vec4(shadeSurface(vWorld, vNormal, vAlbedo, material, vUV, vTangent, vLocal, vLocalNormal, shade, indirect, reflected), 1.0);
    }
    """)

    static func glslLighting(_ main: String) -> String {
        join(glslPrelude, types, glslBlocks, functions, LightShading.glslHeader, LightShading.functions, main)
    }

    static let glslBakeFragment = glslLighting(LightShading.glslBakeFragment)
    static let glslFilterFragment = glslLighting(LightShading.glslFilterFragment)
    static let glslIrradianceFragment = glslLighting(LightShading.glslIrradianceFragment)
    static let glslTemporalFragment = glslLighting(LightShading.glslTemporalFragment)
    static let glslOcclusionFragment = glslLighting(LightShading.glslOcclusionFragment)
    static let glslOcclusionBlurFragment = glslLighting(LightShading.glslOcclusionBlurFragment)
    static let glslLumaFragment = glslLighting(LightShading.glslLumaFragment)
    static let glslExposureFragment = glslLighting(LightShading.glslExposureFragment)

    static let glslWaterFragment = join(glslPrelude, types, glslBlocks, functions, glslMeshInputs, """
    uniform sampler2D reflection;
    uniform sampler2D scene;
    void main() {
        WaterPrep w = prepareWater(vWorld, vBase, vDepth, gl_FragCoord.xy);
        vec3 reflected = frame.water.y > 0.5 ? texture(reflection, w.reflectUV).xyz : w.sky;
        vec3 behind = texture(scene, w.refractUV).xyz;
        float sunlight = vMaterial.z * shadowFactor(vWorld, vec3(0.0, 1.0, 0.0));
        result = vec4(shadeWater(w, vWorld, vBase, vLift, vDepth, sunlight, reflected, behind), 1.0);
    }
    """)

    static let glslUpscaleFragment = """
    #version 410 core
    uniform sampler2D picture;
    uniform vec2 inverse;
    out vec4 result;
    void main() {
        result = texture(picture, gl_FragCoord.xy * inverse);
    }
    """

    static let glslToneFragment = join(glslPrelude, types, glslBlocks, functions, LightShading.grading, """
    uniform sampler2D hdr;
    uniform sampler2D exposureMap;
    uniform vec4 toneExposure;
    out vec4 result;
    void main() {
        ivec2 p = ivec2(gl_FragCoord.xy);
        ivec2 top = ivec2(frame.viewport.xy) - 1;
        float k = toneExposure.x > 0.5 ? exp2(texelFetch(exposureMap, ivec2(0), 0).x) / max(frame.tone.x, 0.000001) : 1.0;
        vec3 c = grade(texelFetch(hdr, p, 0).xyz * k);
        if (frame.post.w > 0.5) {
            result = vec4(c, 1.0);
            return;
        }
        vec3 n = grade(texelFetch(hdr, clamp(p + ivec2(0, -1), ivec2(0), top), 0).xyz * k);
        vec3 s = grade(texelFetch(hdr, clamp(p + ivec2(0, 1), ivec2(0), top), 0).xyz * k);
        vec3 e = grade(texelFetch(hdr, clamp(p + ivec2(1, 0), ivec2(0), top), 0).xyz * k);
        if (frame.filmicExtra.w > 0.5) {
            result = vec4(fxaa(hdr, k, gl_FragCoord.xy, c), 1.0);
            return;
        }
        vec3 w = grade(texelFetch(hdr, clamp(p + ivec2(-1, 0), ivec2(0), top), 0).xyz * k);
        result = vec4(smoothEdges(c, n, s, e, w), 1.0);
    }
    """)
}
