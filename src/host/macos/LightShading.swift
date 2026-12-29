enum LightShading {
    static let metalHeader = """
    #define MAPS_PARAM , texture2d<float> albedoMap, texture2d<float> normalMap, texture2d<float> ormMap, texture2d<float> emissiveMap
    #define MAPS_PASS , albedoMap, normalMap, ormMap, emissiveMap
    #define ENV_PARAM , texturecube<float> environmentMap, texturecube<float> irradianceMap
    #define ENV_PASS , environmentMap, irradianceMap
    #define LIGHTS_PARAM , const device float4 *lightData, const device uint2 *clusterData, const device uint *lightIndex, depth2d<float> localShadows, const device float4 *shadowData
    #define LIGHTS_PASS , lightData, clusterData, lightIndex, localShadows, shadowData
    #define SAMPLE_MAP(t, uv) t.sample(materialSampler, uv)
    #define SAMPLE_GRAD(t, uv, dx, dy) t.sample(layerSampler, uv, gradient2d(dx, dy))
    #define DERIV_X(v) dfdx(v)
    #define DERIV_Y(v) dfdy(v)
    #define SAMPLE_CUBE(t, d, lod) t.sample(cubeSampler, d, level(lod))
    #define LIGHT_AT(i) lightData[i]
    #define CLUSTER_AT(i) clusterData[i]
    #define INDEX_AT(i) lightIndex[i]
    #define SHADOW_TILE(i) shadowData[i]
    #define FETCH_LOCAL(c) localShadows.read(uint2(c))
    #define REVERSE_BITS(x) reverse_bits(x)
    constexpr sampler materialSampler(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(16));
    constexpr sampler layerSampler(filter::linear, mip_filter::linear, address::repeat, max_anisotropy(4));
    constexpr sampler cubeSampler(filter::linear, mip_filter::linear);
    """

    static let glslHeader = """
    #define MAPS_PARAM
    #define MAPS_PASS
    #define ENV_PARAM
    #define ENV_PASS
    #define LIGHTS_PARAM
    #define LIGHTS_PASS
    #define SAMPLE_MAP(t, uv) texture(t, uv)
    #define SAMPLE_GRAD(t, uv, dx, dy) textureGrad(t, uv, dx, dy)
    #define DERIV_X(v) dFdx(v)
    #define DERIV_Y(v) dFdy(v)
    #define SAMPLE_CUBE(t, d, lod) textureLod(t, d, lod)
    #define LIGHT_AT(i) texelFetch(lightData, int(i))
    #define CLUSTER_AT(i) texelFetch(clusterData, int(i)).xy
    #define INDEX_AT(i) texelFetch(lightIndex, int(i)).x
    #define SHADOW_TILE(i) texelFetch(shadowData, int(i))
    #define FETCH_LOCAL(c) texelFetch(localShadows, ivec2(c), 0).x
    #define REVERSE_BITS(x) bitfieldReverse(x)
    uniform sampler2D albedoMap;
    uniform sampler2D normalMap;
    uniform sampler2D ormMap;
    uniform sampler2D emissiveMap;
    uniform samplerCube environmentMap;
    uniform samplerCube irradianceMap;
    uniform samplerBuffer lightData;
    uniform usamplerBuffer clusterData;
    uniform usamplerBuffer lightIndex;
    uniform sampler2D localShadows;
    uniform samplerBuffer shadowData;
    uniform sampler2D tracedShadeMap;
    uniform sampler2D tracedIndirectMap;
    uniform sampler2D tracedReflectionMap;
    uniform sampler2D occlusionMap;
    """

    static let functions = """
    float3 toYCoCg(float3 c) {
        return float3(0.25 * c.x + 0.5 * c.y + 0.25 * c.z, 0.5 * c.x - 0.5 * c.z, -0.25 * c.x + 0.5 * c.y - 0.25 * c.z);
    }

    float3 fromYCoCg(float3 c) {
        return float3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z);
    }

    float temporalWeight(float3 c) {
        return 1.0 / (1.0 + 0.1 * max(c.x, max(c.y, c.z)));
    }

    float3 temporalBlend(float3 history, float3 mean, float3 square, float3 current, float blend) {
        float3 extent = sqrt(max(square - mean * mean, float3(0.0, 0.0, 0.0))) * 1.25 + float3(0.00001, 0.00001, 0.00001);
        float3 offset = toYCoCg(history) - mean;
        float3 ratio = abs(offset) / extent;
        float scale = max(ratio.x, max(ratio.y, ratio.z));
        float3 clipped = fromYCoCg(scale > 1.0 ? mean + offset / scale : mean + offset);
        float wh = (1.0 - blend) * temporalWeight(clipped);
        float wc = blend * temporalWeight(current);
        return (clipped * wh + current * wc) / (wh + wc);
    }

    float2 previousPixel(FRAME_ARGS float4x4 inverse, float2 uv, float depth) {
        float ySign = F.tone.z;
        float2 ndc = float2(uv.x * 2.0 - 1.0, (1.0 - uv.y * 2.0) * ySign) - F.jitter.xy;
        float z = (depth - F.shadow.z) / F.shadow.y;
        float4 world = inverse * float4(ndc, z, 1.0);
        world /= world.w;
        float4 previous = F.previousViewProjection * float4(world.xyz, 1.0);
        float2 p = previous.xy / previous.w;
        return float2(0.5 + 0.5 * p.x, 0.5 - 0.5 * p.y * ySign);
    }

    float3 depthWorld(FRAME_ARGS float4x4 inverse, float2 uv, float depth) {
        float2 ndc = float2(uv.x * 2.0 - 1.0, (1.0 - uv.y * 2.0) * F.tone.z) - F.jitter.xy;
        float z = (depth - F.shadow.z) / F.shadow.y;
        float4 world = inverse * float4(ndc, z, 1.0);
        return world.xyz / world.w;
    }

    float screenOcclusion(float4 a, float4 b, float4 c, float4 d, float2 f, float away) {
        float4 w = float4((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
        float4 z = float4(a.y, b.y, c.y, d.y);
        float4 near = clamp(float4(1.0, 1.0, 1.0, 1.0) - abs(z - float4(away, away, away, away)) / (0.05 * away + 0.05), 0.0, 1.0);
        w = w * (near + float4(0.001, 0.001, 0.001, 0.001));
        return dot(w, float4(a.x, b.x, c.x, d.x)) / max(dot(w, float4(1.0, 1.0, 1.0, 1.0)), 0.000001);
    }

    struct SurfaceSample {
        float3 albedo;
        float3 normal;
        float roughness;
        float metalness;
        float occlusion;
        float3 emission;
        float coatMask;
    };

    float3 unpackNormal(float3 c, float scale) {
        float3 m = c * 2.0 - 1.0;
        m.xy *= scale;
        return normalize(float3(m.x, -m.y, max(m.z, 0.001)));
    }

    struct TerrainLayers {
        float3 albedo;
        float3 normal;
        float roughness;
        float occlusion;
    };

    float2 atlasPoint(float2 uv, int tile) {
        float margin = 1.0 / 6.0;
        return (float2(float(tile % 2), float(tile / 2)) + float2(margin, margin) + fract(uv) * (2.0 / 3.0)) * 0.5;
    }

    struct LayerSum {
        float3 albedo;
        float3 orm;
        float3 normal;
        float total;
    };

    LayerSum layerTap(DRAW_ARGS LayerSum sum, float2 uv, float2 gx, float2 gy, int tile, int axis, float3 n, float ca, float sa, float weight MAPS_PARAM) {
        float g = max(length(gx), length(gy));
        float2 dx = gx;
        float2 dy = gy;
        if (g > 0.03125) {
            dx = gx * (0.03125 / g);
            dy = gy * (0.03125 / g);
        }
        float2 at = atlasPoint(uv, tile);
        sum.albedo += SAMPLE_GRAD(albedoMap, at, dx, dy).xyz * weight;
        sum.orm += SAMPLE_GRAD(ormMap, at, dx, dy).xyz * weight;
        float3 m = unpackNormal(SAMPLE_GRAD(normalMap, at, dx, dy).xyz, D.surfaceFactors.x);
        float2 turned = float2(ca * m.x + sa * m.y, ca * m.y - sa * m.x);
        float3 bent;
        if (axis == 0) {
            float3 t = float3(turned + n.zy, abs(m.z) * n.x);
            bent = float3(t.z, t.y, t.x);
        } else if (axis == 1) {
            float3 t = float3(turned + n.xz, abs(m.z) * n.y);
            bent = float3(t.x, t.z, t.y);
        } else {
            bent = float3(turned + n.xy, abs(m.z) * n.z);
        }
        sum.normal += bent * weight;
        sum.total += weight;
        return sum;
    }

    float2 layerTurn(float2 v, float ca, float sa) {
        return float2(ca * v.x - sa * v.y, sa * v.x + ca * v.y);
    }

    LayerSum layerLevel(DRAW_ARGS LayerSum sum, float3 p, float3 n, float3 dpx, float3 dpy, float3 w, float tiles, int tile, float level, float weight MAPS_PARAM) {
        float scale = tiles * exp2(-1.786 * level);
        float angle = level * 0.6458;
        float ca = cos(angle);
        float sa = sin(angle);
        float2 shift = float2(0.37, 0.61) * level;
        float halfScale = scale / 3.0;
        p += float3(noised(p.xz * scale * 0.13 + shift).yz, 0.0).xzy * (0.2 / scale);
        if (w.x >= 0.02) {
            sum = layerTap(D_PASS sum, layerTurn(p.zy, ca, sa) * scale + shift, layerTurn(dpx.zy, ca, sa) * halfScale, layerTurn(dpy.zy, ca, sa) * halfScale, tile, 0, n, ca, sa, weight * w.x MAPS_PASS);
        }
        if (w.y >= 0.02) {
            sum = layerTap(D_PASS sum, layerTurn(p.xz, ca, sa) * scale + shift, layerTurn(dpx.xz, ca, sa) * halfScale, layerTurn(dpy.xz, ca, sa) * halfScale, tile, 1, n, ca, sa, weight * w.y MAPS_PASS);
        }
        if (w.z >= 0.02) {
            sum = layerTap(D_PASS sum, layerTurn(p.xy, ca, sa) * scale + shift, layerTurn(dpx.xy, ca, sa) * halfScale, layerTurn(dpy.xy, ca, sa) * halfScale, tile, 2, n, ca, sa, weight * w.z MAPS_PASS);
        }
        return sum;
    }

    LayerSum layerSet(DRAW_ARGS LayerSum sum, float3 p, float3 n, float3 dpx, float3 dpy, float3 w, float tiles, int tile, float weight, float dist, float mottle MAPS_PARAM) {
        if (weight < 0.01) {
            return sum;
        }
        float level = max(log2(max(dist * tiles, 0.0001) / 24.0) * 0.5599, 0.0);
        float band = floor(level);
        float upper = smoothstep(0.0, 1.0, level - band);
        if (band < 0.5) {
            upper = mix(mottle, 1.0, upper);
        }
        if (upper < 0.98) {
            sum = layerLevel(D_PASS sum, p, n, dpx, dpy, w, tiles, tile, band, weight * (1.0 - upper) MAPS_PASS);
        }
        if (upper > 0.02) {
            sum = layerLevel(D_PASS sum, p, n, dpx, dpy, w, tiles, tile, band + 1.0, weight * upper MAPS_PASS);
        }
        return sum;
    }

    TerrainLayers terrainLayers(DRAW_ARGS float3 p, float3 n, float3 dpx, float3 dpy, float4 blend, float dist MAPS_PARAM) {
        float rockLayer = blend.x * (1.0 - blend.y) * (1.0 - blend.z);
        float groundLayer = (1.0 - blend.x) * (1.0 - blend.y) * (1.0 - blend.z);
        float shoreLayer = blend.y * (1.0 - blend.z);
        float snowLayer = blend.z;
        float3 w = pow(abs(n), float3(4.0, 4.0, 4.0));
        w = w / max(w.x + w.y + w.z, 0.0001);
        float mottle = smoothstep(0.1, 0.6, noised(p.xz * 0.025).x) * 0.45 + 0.25;
        LayerSum sum;
        sum.albedo = float3(0.0, 0.0, 0.0);
        sum.orm = float3(0.0, 0.0, 0.0);
        sum.normal = float3(0.0, 0.0, 0.0);
        sum.total = 0.0;
        sum = layerSet(D_PASS sum, p, n, dpx, dpy, w, D.surfaceUV.x, 0, rockLayer, dist, mottle MAPS_PASS);
        sum = layerSet(D_PASS sum, p, n, dpx, dpy, w, D.surfaceUV.y, 1, groundLayer, dist, mottle MAPS_PASS);
        sum = layerSet(D_PASS sum, p, n, dpx, dpy, w, D.surfaceUV.z, 2, shoreLayer, dist, mottle MAPS_PASS);
        sum = layerSet(D_PASS sum, p, n, dpx, dpy, w, D.surfaceUV.w, 3, snowLayer, dist, mottle MAPS_PASS);
        TerrainLayers made;
        float scale = 1.0 / max(sum.total, 0.0001);
        made.albedo = sum.albedo * scale;
        made.roughness = clamp(sum.orm.y * scale, 0.02, 1.0);
        made.occlusion = mix(1.0, sum.orm.x * scale, D.surfaceFactors.y);
        made.normal = unitOr(sum.normal, n);
        return made;
    }

    SurfaceSample sampleSurface(DRAW_ARGS float3 albedo, float3 n, float4 material, float2 uv, float4 tangent, float3 local, float3 localNormal MAPS_PARAM) {
        SurfaceSample s;
        s.albedo = albedo * D.tint.xyz;
        s.normal = n;
        s.roughness = clamp(material.x * D.surfaceFactors.z, 0.02, 1.0);
        s.metalness = clamp(material.y * D.surfaceFactors.w, 0.0, 1.0);
        s.occlusion = material.w;
        s.emission = D.emission.xyz;
        s.coatMask = 1.0;
        float mapped = D.maps.x + D.maps.y + D.maps.z + D.maps.w;
        if (mapped < 0.5) {
            return s;
        }
        if (D.tint.w > 0.5 && abs(tangent.w) > 0.5) {
            float2 st = uv * D.surfaceUV.xy + D.surfaceUV.zw;
            if (D.maps.x > 0.5) {
                s.albedo *= SAMPLE_MAP(albedoMap, st).xyz;
            }
            if (D.maps.z > 0.5) {
                float4 ormFull = SAMPLE_MAP(ormMap, st);
                float3 orm = ormFull.xyz;
                s.coatMask = ormFull.w;
                s.occlusion *= mix(1.0, orm.x, D.surfaceFactors.y);
                s.roughness = clamp(orm.y * D.surfaceFactors.z, 0.02, 1.0);
                s.metalness = clamp(orm.z * D.surfaceFactors.w, 0.0, 1.0);
            }
            if (D.maps.w > 0.5) {
                s.emission *= SAMPLE_MAP(emissiveMap, st).xyz;
            }
            if (D.maps.y > 0.5) {
                float3 t = tangent.xyz - n * dot(n, tangent.xyz);
                float tl = length(t);
                if (tl > 0.0001) {
                    t = t / tl;
                    float3 b = cross(n, t) * tangent.w;
                    float3 m = unpackNormal(SAMPLE_MAP(normalMap, st).xyz, D.surfaceFactors.x);
                    s.normal = unitOr(t * m.x + b * m.y + n * m.z, n);
                }
            }
            return s;
        }
        float3 ln = unitOr(localNormal, float3(0.0, 1.0, 0.0));
        float3 w = pow(abs(ln), float3(D.surfaceExtra.x, D.surfaceExtra.x, D.surfaceExtra.x));
        w = w / max(w.x + w.y + w.z, 0.0001);
        float scale = D.emission.w;
        float2 ux = local.zy * scale * D.surfaceUV.xy + D.surfaceUV.zw;
        float2 uy = local.xz * scale * D.surfaceUV.xy + D.surfaceUV.zw;
        float2 uz = local.xy * scale * D.surfaceUV.xy + D.surfaceUV.zw;
        if (D.maps.x > 0.5) {
            float3 c = SAMPLE_MAP(albedoMap, ux).xyz * w.x + SAMPLE_MAP(albedoMap, uy).xyz * w.y + SAMPLE_MAP(albedoMap, uz).xyz * w.z;
            s.albedo *= c;
        }
        if (D.maps.z > 0.5) {
            float4 ormFull = SAMPLE_MAP(ormMap, ux) * w.x + SAMPLE_MAP(ormMap, uy) * w.y + SAMPLE_MAP(ormMap, uz) * w.z;
            float3 orm = ormFull.xyz;
            s.coatMask = ormFull.w;
            s.occlusion *= mix(1.0, orm.x, D.surfaceFactors.y);
            s.roughness = clamp(orm.y * D.surfaceFactors.z, 0.02, 1.0);
            s.metalness = clamp(orm.z * D.surfaceFactors.w, 0.0, 1.0);
        }
        if (D.maps.w > 0.5) {
            float3 e = SAMPLE_MAP(emissiveMap, ux).xyz * w.x + SAMPLE_MAP(emissiveMap, uy).xyz * w.y + SAMPLE_MAP(emissiveMap, uz).xyz * w.z;
            s.emission *= e;
        }
        if (D.maps.y > 0.5) {
            float3 tx = unpackNormal(SAMPLE_MAP(normalMap, ux).xyz, D.surfaceFactors.x);
            float3 ty = unpackNormal(SAMPLE_MAP(normalMap, uy).xyz, D.surfaceFactors.x);
            float3 tz = unpackNormal(SAMPLE_MAP(normalMap, uz).xyz, D.surfaceFactors.x);
            tx = float3(tx.xy + ln.zy, abs(tx.z) * ln.x);
            ty = float3(ty.xy + ln.xz, abs(ty.z) * ln.y);
            tz = float3(tz.xy + ln.xy, abs(tz.z) * ln.z);
            float3 objectNormal = unitOr(float3(tx.z, tx.y, tx.x) * w.x + float3(ty.x, ty.z, ty.y) * w.y + tz * w.z, ln);
            float3 world = (D.model * float4(objectNormal, 0.0)).xyz;
            if (length(world) > 0.0001) {
                s.normal = normalize(world);
            }
        }
        return s;
    }

    float3 environmentBRDF(float3 f0, float roughness, float nv) {
        float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
        float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
        float4 r = roughness * c0 + c1;
        float a004 = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
        float2 ab = float2(-1.04, 1.04) * a004 + r.zw;
        return f0 * ab.x + float3(ab.y, ab.y, ab.y);
    }

    struct TracedSample {
        float4 shade;
        float4 indirect;
        float4 reflection;
    };

    TracedSample tracedInputs(FRAME_ARGS float4 shade, float4 indirect, float4 reflection) {
        TracedSample t;
        t.shade = float4(F.traced.x > 0.5 ? shade.x : 1.0, F.traced.x > 0.5 ? shade.y : 1.0, F.traced.y > 0.5 ? shade.z : 1.0, 1.0);
        t.indirect = float4(indirect.xyz, F.traced.z > 0.5 ? 1.0 : 0.0);
        t.reflection = float4(reflection.xyz, F.traced.w > 0.5 ? clamp(reflection.w, 0.0, 1.0) : 0.0);
        return t;
    }

    float specularOcclusionOf(float nv, float occlusion, float roughness) {
        return clamp(pow(nv + occlusion, exp2(-16.0 * roughness - 1.0)) - 1.0 + occlusion, 0.0, 1.0);
    }

    float3 imageAmbient(FRAME_ARGS float3 p, float3 n, float3 geometric, float3 albedo, float roughness, float metalness, float occlusion, float skyOcclusion,
                        float4 tracedIndirect, float4 tracedReflection ENV_PARAM) {
        float3 v = normalize(F.eye.xyz - p);
        float nv = max(dot(n, v), 0.0001);
        float3 f0 = mix(float3(0.04, 0.04, 0.04), albedo, float3(metalness, metalness, metalness));
        float3 irradiance = tracedIndirect.w > 0.5 ? tracedIndirect.xyz : SAMPLE_CUBE(irradianceMap, n, 0.0).xyz * (F.tone.y * F.ibl.y);
        float3 diffuse = albedo * (1.0 - metalness) * irradiance * (tracedIndirect.w > 0.5 ? occlusion : skyOcclusion);
        float3 r = reflect(-v, n);
        float lod = roughness * (F.ibl.w - 1.0);
        float3 prefiltered = SAMPLE_CUBE(environmentMap, r, lod).xyz * specularOcclusionOf(nv, skyOcclusion, roughness) * (1.0 - tracedReflection.w)
                           + tracedReflection.xyz * specularOcclusionOf(nv, occlusion, roughness) * tracedReflection.w;
        float horizon = clamp(1.0 + dot(r, geometric), 0.0, 1.0);
        float3 specular = prefiltered * environmentBRDF(f0, roughness, nv) * (horizon * horizon * F.ibl.z * F.tone.y);
        return diffuse + specular;
    }

    float3 sunDirect(FRAME_ARGS float3 p, float3 n, float3 albedo, float roughness, float metalness, float sunlight) {
        float3 v = normalize(F.eye.xyz - p);
        float3 l = F.sun.xyz;
        float nl = max(dot(n, l), 0.0);
        float3 f0 = mix(float3(0.04, 0.04, 0.04), albedo, float3(metalness, metalness, metalness));
        float3 h = unitOr(v + l, v);
        float3 fresnel = schlick(f0, dot(v, h));
        float3 diffuse = (float3(1.0, 1.0, 1.0) - fresnel) * (1.0 - metalness) * albedo / PI;
        return (diffuse * nl + sunSpecular(F_PASS n, v, roughness, f0)) * F.sunRadiance.xyz * sunlight;
    }

    float3 brdfLight(float3 n, float3 v, float3 l, float3 albedo, float roughness, float metalness, float energy) {
        float nl = max(dot(n, l), 0.0);
        if (nl <= 0.0) {
            return float3(0.0, 0.0, 0.0);
        }
        float3 f0 = mix(float3(0.04, 0.04, 0.04), albedo, float3(metalness, metalness, metalness));
        float3 h = unitOr(v + l, v);
        float nv = max(dot(n, v), 0.0001);
        float nh = max(dot(n, h), 0.0);
        float a = max(roughness * roughness, 0.002);
        float3 fresnel = schlick(f0, dot(v, h));
        float3 specular = fresnel * (ggx(nh, a) * smith(nv, nl, roughness) / max(4.0 * nv * nl, 0.0001)) * energy;
        float3 diffuse = (float3(1.0, 1.0, 1.0) - fresnel) * (1.0 - metalness) * albedo / PI;
        return (diffuse + specular) * nl;
    }

    float localShadowTap(float2 at, float2 low, float2 high, float depth LIGHTS_PARAM) {
        float stored = FETCH_LOCAL(clamp(at, low, high));
        return stored >= depth ? 1.0 : 0.0;
    }

    float localShadow(FRAME_ARGS float3 p, float3 n, float3 lightPosition, int tile LIGHTS_PARAM) {
        float4 c0 = SHADOW_TILE(tile * 5);
        float4 c1 = SHADOW_TILE(tile * 5 + 1);
        float4 c2 = SHADOW_TILE(tile * 5 + 2);
        float4 c3 = SHADOW_TILE(tile * 5 + 3);
        float4 rect = SHADOW_TILE(tile * 5 + 4);
        float4x4 m = float4x4(c0, c1, c2, c3);
        float pixels = rect.z / max(rect.w, 0.000001);
        float dist = length(p - lightPosition);
        float3 q = p + n * (F.localShadow.z * 2.0 * dist / max(pixels, 1.0));
        float4 clip = m * float4(q, 1.0);
        if (clip.w <= 0.0001) {
            return 1.0;
        }
        float3 ndc = clip.xyz / clip.w;
        if (abs(ndc.x) > 1.0 || abs(ndc.y) > 1.0) {
            return 1.0;
        }
        float depth = ndc.z * F.shadow.y + F.shadow.z - F.localShadow.y * 0.1;
        if (depth >= 1.0) {
            return 1.0;
        }
        float2 uv = float2(0.5 + 0.5 * ndc.x, 0.5 - 0.5 * ndc.y * F.tone.z);
        float2 origin = rect.xy / rect.w;
        float2 texel = origin + uv * pixels - 0.5;
        float2 low = origin + 0.5;
        float2 high = origin + pixels - 1.5;
        float2 corner = floor(texel);
        float2 fr = texel - corner;
        float sum = 0.0;
        for (int j = 0; j < 4; j++) {
            float wy = j == 0 ? 1.0 - fr.y : (j == 3 ? fr.y : 1.0);
            for (int i = 0; i < 4; i++) {
                float wx = i == 0 ? 1.0 - fr.x : (i == 3 ? fr.x : 1.0);
                sum += localShadowTap(corner + float2(float(i) - 1.0, float(j) - 1.0), low, high, depth LIGHTS_PASS) * wx * wy;
            }
        }
        return sum / 9.0;
    }

    float3 evaluateLight(FRAME_ARGS int index, float3 p, float3 n, float3 v, float3 albedo, float roughness, float metalness LIGHTS_PARAM) {
        float4 a = LIGHT_AT(index * 5);
        float4 b = LIGHT_AT(index * 5 + 1);
        float4 c = LIGHT_AT(index * 5 + 2);
        float4 e = LIGHT_AT(index * 5 + 3);
        float4 f = LIGHT_AT(index * 5 + 4);
        float range = abs(a.w);
        int shape = int(b.w + 0.5);
        float3 toLight = a.xyz - p;
        float dist = length(toLight);
        float reach = range + max(f.x, f.y);
        if (dist >= reach) {
            return float3(0.0, 0.0, 0.0);
        }
        float3 axis = c.xyz;
        float3 l = toLight / max(dist, 0.0001);
        float ratio = dist / range;
        float window = clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
        window = window * window;
        float3 result = float3(0.0, 0.0, 0.0);
        if (shape <= 2) {
            float attenuation = window / max(dist * dist, 0.0001);
            if (shape == 2) {
                float cosine = dot(-l, axis);
                float t = clamp((cosine - c.w) / max(e.w - c.w, 0.0001), 0.0, 1.0);
                attenuation *= t * t;
            }
            if (attenuation <= 0.0) {
                return result;
            }
            result = brdfLight(n, v, l, albedo, roughness, metalness, 1.0) * b.xyz * attenuation;
        } else {
            float3 right = e.xyz;
            float3 up = cross(axis, right);
            float2 half_ = f.xy * 0.5;
            float3 d = p - a.xyz;
            float2 local = float2(dot(d, right), dot(d, up));
            float2 nearest = shape == 4 ? local * min(1.0, half_.x / max(length(local), 0.0001)) : clamp(local, -half_, half_);
            float3 closest = a.xyz + right * nearest.x + up * nearest.y;
            float3 toPoint = closest - p;
            float pd = max(length(toPoint), 0.0001);
            float3 ld = toPoint / pd;
            float facing = dot(-ld, axis);
            facing = f.z > 0.5 ? abs(facing) : max(facing, 0.0);
            float area = shape == 4 ? PI * half_.x * half_.y : f.x * f.y;
            float spread = min(area * facing / (pd * pd), PI);
            float3 diffuse = brdfLight(n, v, ld, albedo, 1.0, metalness, 0.0) * spread * window;
            float3 r = reflect(-v, n);
            float denom = dot(r, axis);
            float3 hit = closest;
            if (abs(denom) > 0.0001) {
                float t = dot(a.xyz - p, axis) / denom;
                if (t > 0.0) {
                    float3 onPlane = p + r * t - a.xyz;
                    float2 rl = float2(dot(onPlane, right), dot(onPlane, up));
                    float2 rn = shape == 4 ? rl * min(1.0, half_.x / max(length(rl), 0.0001)) : clamp(rl, -half_, half_);
                    hit = a.xyz + right * rn.x + up * rn.y;
                }
            }
            float3 toHit = hit - p;
            float hd = max(length(toHit), 0.0001);
            float3 ls = toHit / hd;
            float sf = dot(-ls, axis);
            sf = f.z > 0.5 ? abs(sf) : max(sf, 0.0);
            float alpha = max(roughness * roughness, 0.002);
            float widened = clamp(alpha + sqrt(area) / (3.0 * hd), 0.0, 1.0);
            float energy = (alpha / widened) * (alpha / widened);
            float3 f0 = mix(float3(0.04, 0.04, 0.04), albedo, float3(metalness, metalness, metalness));
            float3 h = unitOr(v + ls, v);
            float nl = max(dot(n, ls), 0.0);
            float nv = max(dot(n, v), 0.0001);
            float3 specular = schlick(f0, dot(v, h)) * (ggx(max(dot(n, h), 0.0), widened) * smith(nv, nl, sqrt(widened)) / max(4.0 * nv * max(nl, 0.0001), 0.0001)) * energy * nl;
            float solid = min(area * sf / (hd * hd), PI);
            result = (diffuse + specular * solid * window) * b.xyz;
        }
        if (f.w >= 0.0 && F.localShadow.x > 0.5) {
            int tile = int(f.w + 0.5);
            if (shape == 1) {
                float3 away = p - a.xyz;
                float3 m = abs(away);
                int face = m.x >= m.y && m.x >= m.z ? (away.x >= 0.0 ? 0 : 1) : (m.y >= m.z ? (away.y >= 0.0 ? 2 : 3) : (away.z >= 0.0 ? 4 : 5));
                tile += face;
            }
            result *= localShadow(F_PASS p, n, a.xyz, tile LIGHTS_PASS);
        }
        return result;
    }

    float3 localLights(FRAME_ARGS float3 p, float3 n, float3 albedo, float roughness, float metalness LIGHTS_PARAM) {
        int count = int(F.lighting.x);
        float3 sum = float3(0.0, 0.0, 0.0);
        if (count <= 0) {
            return sum;
        }
        float3 v = normalize(F.eye.xyz - p);
        if (F.up.w > 0.5) {
            int capped = min(count, 64);
            for (int i = 0; i < capped; i++) {
                sum += evaluateLight(F_PASS i, p, n, v, albedo, roughness, metalness LIGHTS_PASS);
            }
            return sum;
        }
        float3 d = p - F.eye.xyz;
        float z = max(dot(d, F.forward.xyz), 0.0001);
        float x = dot(d, F.right.xyz);
        float y = dot(d, F.up.xyz);
        int columns = int(F.lighting.y);
        int rows = int(F.lighting.z);
        int slices = int(F.lighting.w);
        int column = clamp(int(floor((x / (z * F.clusterDepth.w) * 0.5 + 0.5) * F.lighting.y)), 0, columns - 1);
        int row = clamp(int(floor((y / (z * F.forward.w) * 0.5 + 0.5) * F.lighting.z)), 0, rows - 1);
        int slice = z <= F.clusterDepth.x ? 0 : clamp(int(floor(log(z / F.clusterDepth.x) * F.clusterDepth.z * F.lighting.w)), 0, slices - 1);
        uint2 range = CLUSTER_AT((slice * rows + row) * columns + column);
        for (uint k = 0u; k < range.y; k++) {
            int index = int(INDEX_AT(range.x + k));
            sum += evaluateLight(F_PASS index, p, n, v, albedo, roughness, metalness LIGHTS_PASS);
        }
        return sum;
    }

    float3 cubeDirection(float face, float2 uv) {
        float sc = uv.x * 2.0 - 1.0;
        float tc = uv.y * 2.0 - 1.0;
        int f = int(face + 0.5);
        float3 d;
        if (f == 0) {
            d = float3(1.0, -tc, -sc);
        } else if (f == 1) {
            d = float3(-1.0, -tc, sc);
        } else if (f == 2) {
            d = float3(sc, 1.0, tc);
        } else if (f == 3) {
            d = float3(sc, -1.0, -tc);
        } else if (f == 4) {
            d = float3(sc, -tc, 1.0);
        } else {
            d = float3(-sc, -tc, -1.0);
        }
        return normalize(d);
    }

    float2 hammersley(uint i, uint count) {
        uint bits = REVERSE_BITS(i);
        return float2(float(i) / float(count), float(bits) * 2.3283064365386963e-10);
    }

    float3 aroundNormal(float3 local, float3 n) {
        float3 up = abs(n.y) < 0.999 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
        float3 t = normalize(cross(up, n));
        float3 b = cross(n, t);
        return normalize(t * local.x + b * local.y + n * local.z);
    }
    """

    static let metalBake = """
    fragment float4 env_bake_fragment(Screen in [[stage_in]], constant Frame &frame [[buffer(1)]], constant float4 &face [[buffer(6)]]) {
        float3 d = cubeDirection(face.x, in.clip.xy / face.y);
        return float4(skyWithClouds(frame, d, 0.0), 1.0);
    }

    fragment float4 env_filter_fragment(Screen in [[stage_in]], constant float4 &face [[buffer(6)]], texturecube<float> source [[texture(0)]]) {
        constexpr sampler smooth(filter::linear, mip_filter::linear);
        float3 n = cubeDirection(face.x, in.clip.xy / face.y);
        float roughness = face.z;
        if (roughness <= 0.0) {
            return float4(source.sample(smooth, n, level(0.0)).xyz, 1.0);
        }
        float a = max(roughness * roughness, 0.002);
        float texelAngle = 4.0 * PI / (6.0 * face.w * face.w);
        float3 sum = float3(0.0, 0.0, 0.0);
        float weight = 0.0;
        uint count = 48u;
        for (uint i = 0u; i < count; i++) {
            float2 xi = hammersley(i, count);
            float phi = 2.0 * PI * xi.x;
            float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a * a - 1.0) * xi.y));
            float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
            float3 h = aroundNormal(float3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta), n);
            float3 l = normalize(2.0 * dot(n, h) * h - n);
            float nl = dot(n, l);
            if (nl > 0.0) {
                float d = ggx(cosTheta, a);
                float pdf = d * 0.25 + 0.0001;
                float sampleAngle = 1.0 / (float(count) * pdf);
                float lod = roughness <= 0.0 ? 0.0 : max(0.5 * log2(sampleAngle / texelAngle) + 1.0, 0.0);
                sum += source.sample(smooth, l, level(lod)).xyz * nl;
                weight += nl;
            }
        }
        return float4(sum / max(weight, 0.0001), 1.0);
    }

    fragment float4 env_irradiance_fragment(Screen in [[stage_in]], constant float4 &face [[buffer(6)]], texturecube<float> source [[texture(0)]]) {
        constexpr sampler smooth(filter::linear, mip_filter::linear);
        float3 n = cubeDirection(face.x, in.clip.xy / face.y);
        float3 sum = float3(0.0, 0.0, 0.0);
        uint count = 96u;
        for (uint i = 0u; i < count; i++) {
            float2 xi = hammersley(i, count);
            float phi = 2.0 * PI * xi.x;
            float cosTheta = sqrt(1.0 - xi.y);
            float sinTheta = sqrt(xi.y);
            float3 l = aroundNormal(float3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta), n);
            sum += source.sample(smooth, l, level(face.z)).xyz;
        }
        return float4(sum / float(count), 1.0);
    }
    """

    static let grading = """
    float filmicPart(float x, float a, float b, float c, float d, float e, float f) {
        return ((x * (a * x + c * b) + d * e) / (x * (a * x + b) + d * f)) - e / f;
    }

    float3 grade(FRAME_ARGS float3 hdr) {
        if (F.post.y < 0.5) {
            return finish(F_PASS hdr);
        }
        float3 c = max(hdr, float3(0.0, 0.0, 0.0)) * F.tone.x * 2.0;
        float a = 0.275 * F.filmic.y;
        float b = 0.3 * F.filmic.x;
        float d = 0.9 * F.filmic.z;
        float white = filmicPart(max(F.filmic.w, 1.0), a, b, 0.1, d, 0.01, 0.3);
        float3 mapped = clamp(float3(filmicPart(c.x, a, b, 0.1, d, 0.01, 0.3), filmicPart(c.y, a, b, 0.1, d, 0.01, 0.3), filmicPart(c.z, a, b, 0.1, d, 0.01, 0.3)) / white,
                              float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0));
        float l = dot(mapped, float3(0.2126, 0.7152, 0.0722));
        float3 graded = clamp(float3(l, l, l) + (mapped - float3(l, l, l)) * F.filmicExtra.x, float3(0.0, 0.0, 0.0), float3(1.0, 1.0, 1.0));
        return encodeSrgb(graded);
    }

    float gradedLuma(FRAME_ARGS float3 hdr) {
        return dot(grade(F_PASS hdr), float3(0.299, 0.587, 0.114));
    }

    float3 fxaa(TONE_IMAGE, FRAME_ARGS float2 pixel, float3 centre) {
        float lc = dot(centre, float3(0.299, 0.587, 0.114));
        float ld = gradedLuma(F_PASS TONE_AT(pixel + float2(0.0, -1.0)));
        float lu = gradedLuma(F_PASS TONE_AT(pixel + float2(0.0, 1.0)));
        float ll = gradedLuma(F_PASS TONE_AT(pixel + float2(-1.0, 0.0)));
        float lr = gradedLuma(F_PASS TONE_AT(pixel + float2(1.0, 0.0)));
        float hi = max(lc, max(max(ld, lu), max(ll, lr)));
        float lo = min(lc, min(min(ld, lu), min(ll, lr)));
        float range = hi - lo;
        if (range < max(0.0312, hi * 0.125)) {
            return centre;
        }
        float ldl = gradedLuma(F_PASS TONE_AT(pixel + float2(-1.0, -1.0)));
        float lur = gradedLuma(F_PASS TONE_AT(pixel + float2(1.0, 1.0)));
        float lul = gradedLuma(F_PASS TONE_AT(pixel + float2(-1.0, 1.0)));
        float ldr = gradedLuma(F_PASS TONE_AT(pixel + float2(1.0, -1.0)));
        float downUp = ld + lu;
        float leftRight = ll + lr;
        float leftCorners = ldl + lul;
        float downCorners = ldl + ldr;
        float rightCorners = ldr + lur;
        float upCorners = lur + lul;
        float edgeH = abs(-2.0 * ll + leftCorners) + abs(-2.0 * lc + downUp) * 2.0 + abs(-2.0 * lr + rightCorners);
        float edgeV = abs(-2.0 * lu + upCorners) + abs(-2.0 * lc + leftRight) * 2.0 + abs(-2.0 * ld + downCorners);
        bool horizontal = edgeH >= edgeV;
        float l1 = horizontal ? ld : ll;
        float l2 = horizontal ? lu : lr;
        float g1 = l1 - lc;
        float g2 = l2 - lc;
        bool firstSteeper = abs(g1) >= abs(g2);
        float scaled = 0.25 * max(abs(g1), abs(g2));
        float stepSize = firstSteeper ? -1.0 : 1.0;
        float local = 0.5 * ((firstSteeper ? l1 : l2) + lc);
        float2 normalStep = horizontal ? float2(0.0, stepSize) : float2(stepSize, 0.0);
        float2 along = horizontal ? float2(1.0, 0.0) : float2(0.0, 1.0);
        float2 start = pixel + normalStep * 0.5;
        float2 p1 = start - along;
        float2 p2 = start + along;
        float end1 = gradedLuma(F_PASS TONE_AT(p1)) - local;
        float end2 = gradedLuma(F_PASS TONE_AT(p2)) - local;
        bool done1 = abs(end1) >= scaled;
        bool done2 = abs(end2) >= scaled;
        for (int i = 0; i < 10; i++) {
            if (done1 && done2) {
                break;
            }
            float stride = i < 4 ? 1.0 : (i < 5 ? 1.5 : (i < 9 ? 2.0 : 4.0));
            if (!done1) {
                p1 -= along * stride;
                end1 = gradedLuma(F_PASS TONE_AT(p1)) - local;
                done1 = abs(end1) >= scaled;
            }
            if (!done2) {
                p2 += along * stride;
                end2 = gradedLuma(F_PASS TONE_AT(p2)) - local;
                done2 = abs(end2) >= scaled;
            }
        }
        float d1 = horizontal ? pixel.x - p1.x : pixel.y - p1.y;
        float d2 = horizontal ? p2.x - pixel.x : p2.y - pixel.y;
        bool towardFirst = d1 < d2;
        float nearest = min(d1, d2);
        float edgeOffset = 0.5 - nearest / max(d1 + d2, 1e-4);
        bool centreDarker = lc < local;
        bool fits = ((towardFirst ? end1 : end2) < 0.0) != centreDarker;
        float offset = fits ? edgeOffset : 0.0;
        float average = (2.0 * (downUp + leftRight) + leftCorners + rightCorners) / 12.0;
        float sub = clamp(abs(average - lc) / range, 0.0, 1.0);
        float smoothed = (-2.0 * sub + 3.0) * sub * sub;
        offset = max(offset, smoothed * smoothed * 0.75);
        return grade(F_PASS TONE_AT(pixel + normalStep * offset));
    }
    """

    static let metalTemporal = """
    struct TemporalView {
        float4x4 inverse;
        float4 state;
    };

    fragment float4 temporal_fragment(Screen in [[stage_in]], constant Frame &frame [[buffer(1)]], constant TemporalView &view [[buffer(6)]],
                                      texture2d<float> current [[texture(0)]], texture2d<float> history [[texture(1)]], depth2d<float> depth [[texture(2)]],
                                      texture2d<float> motion [[texture(3)]]) {
        constexpr sampler smooth(filter::linear, address::clamp_to_edge);
        int2 p = int2(in.clip.xy);
        int2 top = int2(frame.viewport.xy) - 1;
        float3 mean = float3(0.0, 0.0, 0.0);
        float3 square = float3(0.0, 0.0, 0.0);
        float3 centre = float3(0.0, 0.0, 0.0);
        float nearest = 2.0;
        int2 closest = p;
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                int2 q = clamp(p + int2(dx, dy), int2(0, 0), top);
                float3 c = current.read(uint2(q)).xyz;
                float3 y = toYCoCg(c);
                mean += y;
                square += y * y;
                if (dx == 0 && dy == 0) {
                    centre = c;
                }
                float d = depth.read(uint2(q));
                if (d < nearest) {
                    nearest = d;
                    closest = q;
                }
            }
        }
        if (view.state.x < 0.5) {
            return float4(centre, 1.0);
        }
        mean /= 9.0;
        square /= 9.0;
        float2 here = (float2(p) + 0.5) * frame.viewport.zw;
        float2 nearUV = (float2(closest) + 0.5) * frame.viewport.zw;
        float4 moved = view.state.z > 0.5 ? motion.read(uint2(closest)) : float4(0.0, 0.0, 0.0, 0.0);
        float2 back = moved.w > 0.5 ? here + moved.xy : previousPixel(frame, view.inverse, nearUV, nearest) + (here - nearUV);
        if (any(back < float2(0.0, 0.0)) || any(back > float2(1.0, 1.0))) {
            return float4(centre, 1.0);
        }
        float2 full = frame.viewport.xy;
        float2 at = back * full;
        float2 middle = floor(at - 0.5) + 0.5;
        float2 f = at - middle;
        float2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
        float2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
        float2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
        float2 w3 = f * f * (-0.5 + 0.5 * f);
        float2 w12 = w1 + w2;
        float2 t0 = (middle - 1.0) * frame.viewport.zw;
        float2 t3 = (middle + 2.0) * frame.viewport.zw;
        float2 t12 = (middle + w2 / w12) * frame.viewport.zw;
        float3 old = history.sample(smooth, float2(t12.x, t0.y)).xyz * (w12.x * w0.y) + history.sample(smooth, float2(t0.x, t12.y)).xyz * (w0.x * w12.y) + history.sample(smooth, t12).xyz * (w12.x * w12.y)
            + history.sample(smooth, float2(t3.x, t12.y)).xyz * (w3.x * w12.y) + history.sample(smooth, float2(t12.x, t3.y)).xyz * (w12.x * w3.y);
        old /= w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
        old = max(old, float3(0.0, 0.0, 0.0));
        return float4(temporalBlend(old, mean, square, centre, view.state.y), 1.0);
    }
    """

    static let occlusionBody = """
        int2 top = int2(OCC_SIZE.xy) - 1;
        float d = DEPTH_AT(p);
        if (d >= 1.0) {
            RESULT(1.0, 60000.0)
        }
        float2 uv = (float2(p) + 0.5) * OCC_SIZE.zw;
        float3 P = depthWorld(F_PASS OCC_INVERSE, uv, d);
        float3 toEye = F.eye.xyz - P;
        float dist = length(toEye);
        float3 V = toEye / max(dist, 0.0001);
        dist = min(dist, 60000.0);
        float3 pr = depthWorld(F_PASS OCC_INVERSE, uv + float2(OCC_SIZE.z, 0.0), DEPTH_AT(p + int2(1, 0)));
        float3 pl = depthWorld(F_PASS OCC_INVERSE, uv - float2(OCC_SIZE.z, 0.0), DEPTH_AT(p - int2(1, 0)));
        float3 pd = depthWorld(F_PASS OCC_INVERSE, uv + float2(0.0, OCC_SIZE.w), DEPTH_AT(p + int2(0, 1)));
        float3 pu = depthWorld(F_PASS OCC_INVERSE, uv - float2(0.0, OCC_SIZE.w), DEPTH_AT(p - int2(0, 1)));
        float3 ex = dot(pr - P, pr - P) < dot(P - pl, P - pl) ? pr - P : P - pl;
        float3 ey = dot(pd - P, pd - P) < dot(P - pu, P - pu) ? pd - P : P - pu;
        float3 N = unitOr(cross(ex, ey), V);
        if (dot(N, V) < 0.0) {
            N = -N;
        }
        float radius = F.occlusion.y;
        float ahead = max(dot(P - F.eye.xyz, F.forward.xyz), 0.05);
        float pixels = radius * 0.5 * OCC_SIZE.x / max(F.clusterDepth.w, 0.0001) / ahead;
        if (pixels < 1.0) {
            RESULT(1.0, dist)
        }
        pixels = min(pixels, 128.0);
        int directions = int(F.occlusion.x);
        int steps = int(F.occlusion.w);
        int cx = p.x & 3;
        int cy = p.y & 3;
        int cxy = cx ^ cy;
        int index = ((cxy & 1) << 3) | ((cy & 1) << 2) | (cxy & 2) | ((cy >> 1) & 1);
        float turn = F.post.z;
        float spin = fract((float(index) + 0.5) / 16.0 + turn * 0.618034);
        float shift = fract(float(index) * 0.618034 + 0.25 + turn * 0.754878);
        float inner = radius * 0.6;
        float visible = 0.0;
        for (int i = 0; i < 8; i++) {
            if (i >= directions) {
                break;
            }
            float phi = (float(i) + spin) * PI / float(directions);
            float2 dir = float2(cos(phi), sin(phi));
            float3 along = depthWorld(F_PASS OCC_INVERSE, uv + dir * OCC_SIZE.zw, d) - P;
            float3 side = unitOr(along - V * dot(along, V), F.right.xyz);
            float3 axis = cross(side, V);
            float3 projected = N - axis * dot(N, axis);
            float span = length(projected);
            if (span < 0.0001) {
                continue;
            }
            float cosN = clamp(dot(projected, V) / span, -1.0, 1.0);
            float n = (dot(projected, side) < 0.0 ? -1.0 : 1.0) * acos(cosN);
            float lowP = cos(n + PI * 0.5);
            float lowM = cos(n - PI * 0.5);
            float cosP = lowP;
            float cosM = lowM;
            for (int j = 0; j < 16; j++) {
                if (j >= steps) {
                    break;
                }
                float t = (float(j) + shift) / float(steps);
                float2 offset = dir * max(t * t * pixels, float(j) + 1.0);
                int2 hop = int2(floor(offset + float2(0.5, 0.5)));
                int2 qa = p + hop;
                int2 qb = p - hop;
                float ina = (qa.x >= 0 && qa.y >= 0 && qa.x <= top.x && qa.y <= top.y) ? 1.0 : 0.0;
                float inb = (qb.x >= 0 && qb.y >= 0 && qb.x <= top.x && qb.y <= top.y) ? 1.0 : 0.0;
                float3 sa = depthWorld(F_PASS OCC_INVERSE, (float2(qa) + 0.5) * OCC_SIZE.zw, DEPTH_AT(qa)) - P;
                float3 sb = depthWorld(F_PASS OCC_INVERSE, (float2(qb) + 0.5) * OCC_SIZE.zw, DEPTH_AT(qb)) - P;
                float la = length(sa);
                float lb = length(sb);
                float wa = clamp((radius - la) / (radius - inner), 0.0, 1.0) * ina;
                float wb = clamp((radius - lb) / (radius - inner), 0.0, 1.0) * inb;
                cosP = max(cosP, mix(lowP, dot(sa, V) / max(la, 0.0001), wa));
                cosM = max(cosM, mix(lowM, dot(sb, V) / max(lb, 0.0001), wb));
            }
            float hp = n + min(acos(clamp(cosP, -1.0, 1.0)) - n, PI * 0.5);
            float hm = n + max(-acos(clamp(cosM, -1.0, 1.0)) - n, -PI * 0.5);
            float sn = sin(n);
            visible += span * ((cosN + 2.0 * hp * sn - cos(2.0 * hp - n)) + (cosN + 2.0 * hm * sn - cos(2.0 * hm - n))) * 0.25;
        }
        float ao = clamp(visible / float(directions), 0.0, 1.0);
        RESULT(pow(max(ao, 0.0001), F.occlusion.z), dist)
    """

    static let occlusionBlurBody = """
        int2 top = int2(OCC_SIZE.xy) - 1;
        float2 c = AO_AT(p);
        float sum = 0.0;
        float total = 0.0;
        for (int dy = -1; dy <= 2; dy++) {
            for (int dx = -1; dx <= 2; dx++) {
                float2 s = AO_AT(clamp(p + int2(dx, dy), int2(0, 0), top));
                float w = clamp(1.0 - abs(s.y - c.y) / (0.03 * c.y + 0.02), 0.0, 1.0);
                sum += s.x * w;
                total += w;
            }
        }
        RESULT(sum / max(total, 0.0001), c.y)
    """

    static let metalOcclusion = """
    struct OcclusionView {
        float4x4 inverse;
        float4 size;
    };

    #define OCC_SIZE view.size
    #define OCC_INVERSE view.inverse
    #define RESULT(a, b) return float4(a, b, 0.0, 1.0);

    fragment float4 occlusion_fragment(Screen in [[stage_in]], constant Frame &F [[buffer(1)]], constant OcclusionView &view [[buffer(6)]],
                                       depth2d<float> depthMap [[texture(0)]]) {
        int2 p = int2(in.clip.xy);
        #define DEPTH_AT(q) depthMap.read(uint2(clamp(q, int2(0, 0), int2(OCC_SIZE.xy) - 1)))
    \(occlusionBody)
        #undef DEPTH_AT
    }

    fragment float4 occlusion_blur_fragment(Screen in [[stage_in]], constant Frame &F [[buffer(1)]], constant OcclusionView &view [[buffer(6)]],
                                            texture2d<float> source [[texture(0)]]) {
        int2 p = int2(in.clip.xy);
        #define AO_AT(q) source.read(uint2(q)).xy
    \(occlusionBlurBody)
        #undef AO_AT
    }

    #undef OCC_SIZE
    #undef OCC_INVERSE
    #undef RESULT
    """

    static let glslOcclusionFragment = """
    uniform mat4 inverseView;
    uniform vec4 size;
    uniform sampler2D depthMap;
    out vec4 result;
    #define OCC_SIZE size
    #define OCC_INVERSE inverseView
    #define RESULT(a, b) { result = vec4(a, b, 0.0, 1.0); return; }
    #define DEPTH_AT(q) texelFetch(depthMap, clamp(q, ivec2(0), ivec2(OCC_SIZE.xy) - 1), 0).x
    void main() {
        ivec2 p = ivec2(gl_FragCoord.xy);
    \(occlusionBody)
    }
    """

    static let glslOcclusionBlurFragment = """
    uniform vec4 size;
    uniform sampler2D source;
    out vec4 result;
    #define OCC_SIZE size
    #define RESULT(a, b) { result = vec4(a, b, 0.0, 1.0); return; }
    #define AO_AT(q) texelFetch(source, q, 0).xy
    void main() {
        ivec2 p = ivec2(gl_FragCoord.xy);
    \(occlusionBlurBody)
    }
    """

    static let lumaBody = """
        float sum = 0.0;
        for (int j = 0; j < 4; j++) {
            for (int i = 0; i < 4; i++) {
                float2 uv = (float2(p) + (float2(float(i), float(j)) + 0.5) * 0.25) / 32.0;
                float3 c = HDR_AT(uv);
                float l = clamp(dot(c, float3(0.2126, 0.7152, 0.0722)), 0.00001, 100000.0);
                sum += log2(l);
            }
        }
        RESULT(sum / 16.0)
    """

    static let exposureBody = """
        float bins[64];
        for (int b = 0; b < 64; b++) {
            bins[b] = 0.0;
        }
        float total = 0.0;
        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 32; x++) {
                float l = LUMA_AT(int2(x, y));
                float2 d = (float2(float(x), float(y)) + 0.5) / 32.0 - float2(0.5, 0.5);
                float w = 1.0 - 1.2 * dot(d, d);
                int b = int(clamp((l + 12.0) / 24.0 * 64.0, 0.0, 63.0));
                bins[b] += w;
                total += w;
            }
        }
        float low = total * METER.y.x;
        float high = total * METER.y.y;
        float cum = 0.0;
        float acc = 0.0;
        float taken = 0.0;
        for (int b = 0; b < 64; b++) {
            float from = max(cum, low);
            float to = min(cum + bins[b], high);
            if (to > from) {
                acc += (to - from) * ((float(b) + 0.5) / 64.0 * 24.0 - 12.0);
                taken += to - from;
            }
            cum += bins[b];
        }
        float average = taken > 0.0 ? acc / taken : log2(0.18);
        float ev = clamp(log2(max(METER.x.x, 0.000001)) - average + METER.x.w, METER.x.y, METER.x.z);
        if (METER.z.w < 0.5) {
            float previous = PREVIOUS;
            float rate = ev < previous ? METER.z.y : METER.z.z;
            ev = previous + (ev - previous) * (1.0 - exp(-METER.z.x * rate));
        }
        RESULT(ev)
    """

    static let metalExposure = """
    struct Meter {
        float4 x;
        float4 y;
        float4 z;
    };

    #define RESULT(a) return float4(a, 0.0, 0.0, 1.0);

    fragment float4 luma_fragment(Screen in [[stage_in]], texture2d<float> hdr [[texture(0)]]) {
        constexpr sampler smooth(filter::linear, address::clamp_to_edge);
        int2 p = int2(in.clip.xy);
        #define HDR_AT(uv) hdr.sample(smooth, uv).xyz
    \(lumaBody)
        #undef HDR_AT
    }

    fragment float4 exposure_fragment(Screen in [[stage_in]], constant Meter &meter [[buffer(6)]], texture2d<float> lumaMap [[texture(0)]],
                                      texture2d<float> earlier [[texture(1)]]) {
        #define METER meter
        #define LUMA_AT(q) lumaMap.read(uint2(q)).x
        #define PREVIOUS earlier.read(uint2(0, 0)).x
    \(exposureBody)
        #undef METER
        #undef LUMA_AT
        #undef PREVIOUS
    }

    #undef RESULT
    """

    static let glslLumaFragment = """
    uniform sampler2D hdr;
    out vec4 result;
    #define RESULT(a) { result = vec4(a, 0.0, 0.0, 1.0); return; }
    #define HDR_AT(uv) texture(hdr, uv).xyz
    void main() {
        ivec2 p = ivec2(gl_FragCoord.xy);
    \(lumaBody)
    }
    """

    static let glslExposureFragment = """
    struct Meter {
        vec4 x;
        vec4 y;
        vec4 z;
    };
    uniform sampler2D lumaMap;
    uniform sampler2D earlier;
    uniform Meter meter;
    out vec4 result;
    #define RESULT(a) { result = vec4(a, 0.0, 0.0, 1.0); return; }
    #define METER meter
    #define LUMA_AT(q) texelFetch(lumaMap, q, 0).x
    #define PREVIOUS texelFetch(earlier, ivec2(0), 0).x
    void main() {
    \(exposureBody)
    }
    """

    static let glslTemporalFragment = """
    uniform mat4 inverseView;
    uniform vec4 state;
    uniform sampler2D current;
    uniform sampler2D history;
    uniform sampler2D depthMap;
    uniform sampler2D motion;
    out vec4 result;
    void main() {
        ivec2 p = ivec2(gl_FragCoord.xy);
        ivec2 top = ivec2(frame.viewport.xy) - 1;
        vec3 mean = vec3(0.0);
        vec3 square = vec3(0.0);
        vec3 centre = vec3(0.0);
        float nearest = 2.0;
        ivec2 closest = p;
        for (int dy = -1; dy <= 1; dy++) {
            for (int dx = -1; dx <= 1; dx++) {
                ivec2 q = clamp(p + ivec2(dx, dy), ivec2(0), top);
                vec3 c = texelFetch(current, q, 0).xyz;
                vec3 y = toYCoCg(c);
                mean += y;
                square += y * y;
                if (dx == 0 && dy == 0) {
                    centre = c;
                }
                float d = texelFetch(depthMap, q, 0).x;
                if (d < nearest) {
                    nearest = d;
                    closest = q;
                }
            }
        }
        if (state.x < 0.5) {
            result = vec4(centre, 1.0);
            return;
        }
        mean /= 9.0;
        square /= 9.0;
        vec2 here = (vec2(p) + 0.5) * frame.viewport.zw;
        vec2 nearUV = (vec2(closest) + 0.5) * frame.viewport.zw;
        vec4 moved = state.z > 0.5 ? texelFetch(motion, closest, 0) : vec4(0.0);
        vec2 back = moved.w > 0.5 ? here + moved.xy : previousPixel(inverseView, nearUV, nearest) + (here - nearUV);
        if (any(lessThan(back, vec2(0.0))) || any(greaterThan(back, vec2(1.0)))) {
            result = vec4(centre, 1.0);
            return;
        }
        vec2 full = frame.viewport.xy;
        vec2 at = back * full;
        vec2 middle = floor(at - 0.5) + 0.5;
        vec2 f = at - middle;
        vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
        vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
        vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
        vec2 w3 = f * f * (-0.5 + 0.5 * f);
        vec2 w12 = w1 + w2;
        vec2 t0 = (middle - 1.0) * frame.viewport.zw;
        vec2 t3 = (middle + 2.0) * frame.viewport.zw;
        vec2 t12 = (middle + w2 / w12) * frame.viewport.zw;
        vec3 old = texture(history, vec2(t12.x, t0.y)).xyz * (w12.x * w0.y) + texture(history, vec2(t0.x, t12.y)).xyz * (w0.x * w12.y) + texture(history, t12).xyz * (w12.x * w12.y)
            + texture(history, vec2(t3.x, t12.y)).xyz * (w3.x * w12.y) + texture(history, vec2(t12.x, t3.y)).xyz * (w12.x * w3.y);
        old /= w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
        old = max(old, vec3(0.0, 0.0, 0.0));
        result = vec4(temporalBlend(old, mean, square, centre, state.y), 1.0);
    }
    """

    static let glslBakeFragment = """
    uniform vec4 face;
    out vec4 result;
    void main() {
        vec3 d = cubeDirection(face.x, gl_FragCoord.xy / face.y);
        result = vec4(skyWithClouds(d, 0.0), 1.0);
    }
    """

    static let glslFilterFragment = """
    uniform vec4 face;
    uniform samplerCube source;
    out vec4 result;
    void main() {
        vec3 n = cubeDirection(face.x, gl_FragCoord.xy / face.y);
        float roughness = face.z;
        if (roughness <= 0.0) {
            result = vec4(textureLod(source, n, 0.0).xyz, 1.0);
            return;
        }
        float a = max(roughness * roughness, 0.002);
        float texelAngle = 4.0 * PI / (6.0 * face.w * face.w);
        vec3 sum = vec3(0.0);
        float weight = 0.0;
        uint count = 48u;
        for (uint i = 0u; i < count; i++) {
            vec2 xi = hammersley(i, count);
            float phi = 2.0 * PI * xi.x;
            float cosTheta = sqrt((1.0 - xi.y) / (1.0 + (a * a - 1.0) * xi.y));
            float sinTheta = sqrt(1.0 - cosTheta * cosTheta);
            vec3 h = aroundNormal(vec3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta), n);
            vec3 l = normalize(2.0 * dot(n, h) * h - n);
            float nl = dot(n, l);
            if (nl > 0.0) {
                float d = ggx(cosTheta, a);
                float pdf = d * 0.25 + 0.0001;
                float sampleAngle = 1.0 / (float(count) * pdf);
                float lod = roughness <= 0.0 ? 0.0 : max(0.5 * log2(sampleAngle / texelAngle) + 1.0, 0.0);
                sum += textureLod(source, l, lod).xyz * nl;
                weight += nl;
            }
        }
        result = vec4(sum / max(weight, 0.0001), 1.0);
    }
    """

    static let glslIrradianceFragment = """
    uniform vec4 face;
    uniform samplerCube source;
    out vec4 result;
    void main() {
        vec3 n = cubeDirection(face.x, gl_FragCoord.xy / face.y);
        vec3 sum = vec3(0.0);
        uint count = 96u;
        for (uint i = 0u; i < count; i++) {
            vec2 xi = hammersley(i, count);
            float phi = 2.0 * PI * xi.x;
            float cosTheta = sqrt(1.0 - xi.y);
            float sinTheta = sqrt(xi.y);
            vec3 l = aroundNormal(vec3(sinTheta * cos(phi), sinTheta * sin(phi), cosTheta), n);
            sum += textureLod(source, l, face.z).xyz;
        }
        result = vec4(sum / float(count), 1.0);
    }
    """
}
