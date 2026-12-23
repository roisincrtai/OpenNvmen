enum EffectsShading {
    static let common = """
    #define FX_PI 3.14159265

    uint fxMix(uint value) {
        uint state = value * 747796405u + 2891336453u;
        uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
        return (word >> 22u) ^ word;
    }

    float fxUnit(uint bits) {
        return float(bits >> 8u) * (1.0 / 16777216.0);
    }

    float fxRandom(uint seed, uint slot, uint cycle, uint channel) {
        return fxUnit(fxMix(fxMix(fxMix(seed * 2654435769u + channel) ^ slot) ^ (cycle * 2246822519u)));
    }

    float fxLattice(int x, int y, int z) {
        return fxUnit(fxMix(uint(x) * 73856093u ^ fxMix(uint(y) * 19349663u ^ fxMix(uint(z) * 83492791u))));
    }

    float fxFade(float t) {
        return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
    }

    float fxNoise3(float3 p) {
        float3 i = floor(p);
        float3 f = p - i;
        int x = int(i.x);
        int y = int(i.y);
        int z = int(i.z);
        float u = fxFade(f.x);
        float v = fxFade(f.y);
        float w = fxFade(f.z);
        float a = fxLattice(x, y, z);
        float b = fxLattice(x + 1, y, z);
        float c = fxLattice(x, y + 1, z);
        float d = fxLattice(x + 1, y + 1, z);
        float e = fxLattice(x, y, z + 1);
        float g = fxLattice(x + 1, y, z + 1);
        float h = fxLattice(x, y + 1, z + 1);
        float k = fxLattice(x + 1, y + 1, z + 1);
        float lower = mix(mix(a, b, u), mix(c, d, u), v);
        float upper = mix(mix(e, g, u), mix(h, k, u), v);
        return mix(lower, upper, w) * 2.0 - 1.0;
    }

    float fxFbm3(float3 p, int octaves) {
        float sum = 0.0;
        float amplitude = 0.5;
        float total = 0.0;
        float3 q = p;
        for (int i = 0; i < octaves; i++) {
            sum += fxNoise3(q) * amplitude;
            total += amplitude;
            q = float3(q.x * 2.03 + 17.1, q.y * 2.03 - 9.3, q.z * 2.03 + 5.7);
            amplitude *= 0.5;
        }
        return total > 0.0 ? sum / total : 0.0;
    }

    float3 fxCone(float3 axis, float cosSpread, float a, float b, float rim) {
        float3 w = normalize(axis);
        float3 helper = abs(w.y) < 0.99 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
        float3 u = normalize(cross(helper, w));
        float3 v = cross(w, u);
        float c = rim > 0.5 ? cosSpread : 1.0 - a * (1.0 - cosSpread);
        float s = sqrt(max(1.0 - c * c, 0.0));
        float phi = 2.0 * FX_PI * b;
        return u * (s * cos(phi)) + v * (s * sin(phi)) + w * c;
    }

    float3 fxTravel(float3 velocity, float3 acceleration, float3 wind, float drag, float seconds) {
        if (drag < 0.0001) {
            return velocity * seconds + acceleration * (0.5 * seconds * seconds);
        }
        float3 terminal = wind + acceleration * (1.0 / drag);
        return terminal * seconds + (velocity - terminal) * ((1.0 - exp(-drag * seconds)) / drag);
    }

    float3 fxSpeed(float3 velocity, float3 acceleration, float3 wind, float drag, float seconds) {
        if (drag < 0.0001) {
            return velocity + acceleration * seconds;
        }
        float3 terminal = wind + acceleration * (1.0 / drag);
        return terminal + (velocity - terminal) * exp(-drag * seconds);
    }

    float3 fxBlackbody(float t) {
        float x = clamp(t, 0.0, 1.0);
        float3 dark = float3(0.0, 0.0, 0.0);
        float3 red = float3(0.55, 0.03, 0.0);
        float3 orange = float3(2.6, 0.55, 0.04);
        float3 yellow = float3(7.0, 3.4, 0.7);
        if (x < 0.3) {
            float k = x / 0.3;
            return mix(dark, red, float3(k, k, k));
        }
        if (x < 0.65) {
            float k = (x - 0.3) / 0.35;
            return mix(red, orange, float3(k, k, k));
        }
        float k = (x - 0.65) / 0.35;
        return mix(orange, yellow, float3(k, k, k));
    }

    float2 fxCorner(int k) {
        if (k == 0 || k == 3) {
            return float2(-1.0, -1.0);
        }
        if (k == 1) {
            return float2(1.0, -1.0);
        }
        if (k == 5) {
            return float2(-1.0, 1.0);
        }
        return float2(1.0, 1.0);
    }

    float fxFogKeep(FRAME_ARGS float3 p) {
        float3 d = p - F.eye.xyz;
        float dist = length(d);
        float fy = d.y * F.fog.y;
        float shape = abs(fy) > 0.0001 ? (1.0 - exp(-fy)) / fy : 1.0 - fy * 0.5;
        float depth = F.fog.x * exp(-F.fog.y * (F.eye.y - F.fog.z)) * dist * shape;
        return exp(-depth);
    }
    """

    static let particles = """
    struct FxParticle {
        float alive;
        float3 position;
        float3 velocity;
        float age;
        float size;
        float4 colour;
    };

    float fxFold(float value, float centre, float size) {
        float shifted = value - centre + size * 0.5;
        return shifted - floor(shifted / size) * size + centre - size * 0.5;
    }

    FxParticle fxParticle(EMITTER_ARGS int slot, float time) {
        FxParticle p;
        p.alive = 0.0;
        p.position = float3(0.0, 0.0, 0.0);
        p.velocity = float3(0.0, 0.0, 0.0);
        p.age = 0.0;
        p.size = 0.0;
        p.colour = float4(0.0, 0.0, 0.0, 0.0);
        float4 shapeRow = E.v[0];
        float4 extentRow = E.v[1];
        float4 directionRow = E.v[2];
        float4 gravityRow = E.v[3];
        float4 windRow = E.v[4];
        float4 colourStart = E.v[5];
        float4 colourEnd = E.v[6];
        float4 lifeRow = E.v[7];
        float4 speedRow = E.v[8];
        float4 sizeRow = E.v[9];
        float4 lookRow = E.v[10];
        float4 seedRow = E.v[11];
        if (slot < 0 || float(slot) >= extentRow.w || lifeRow.x <= 0.0) {
            return p;
        }
        uint seed = uint(seedRow.x);
        uint s = uint(slot);
        float period = lifeRow.x;
        float born;
        uint cycle = 0u;
        if (speedRow.w > 0.5) {
            born = lifeRow.z + lifeRow.w * fxRandom(seed, s, 0u, 1u);
        } else {
            float phase = fxRandom(seed, s, 0u, 0u) * period;
            float n = floor((time - lifeRow.z + phase) / period);
            cycle = uint(int(n));
            born = lifeRow.z - phase + n * period;
        }
        if (born >= E.v[14].w || (E.v[14].w < 1.0e9 && born < lifeRow.z)) {
            return p;
        }
        float age = time - born;
        float life = period * (1.0 - lifeRow.y * fxRandom(seed, s, cycle, 2u));
        if (age < 0.0 || age >= life) {
            return p;
        }
        float r3 = fxRandom(seed, s, cycle, 3u);
        float r4 = fxRandom(seed, s, cycle, 4u);
        float r5 = fxRandom(seed, s, cycle, 5u);
        float since = born - lifeRow.z;
        float3 at = shapeRow.xyz + E.v[14].xyz * since + E.v[15].xyz * (0.5 * since * since);
        float3 extent = extentRow.xyz;
        int shape = int(shapeRow.w + 0.5);
        if (shape == 1) {
            float3 d = fxCone(float3(0.0, 1.0, 0.0), -1.0, r3, r4, 0.0);
            at = at + extent * d * pow(max(r5, 0.0), 1.0 / 3.0);
        } else if (shape == 2) {
            float radius = extent.x * sqrt(r3);
            float angle = 2.0 * FX_PI * r4;
            at = at + float3(radius * cos(angle), extent.y * (2.0 * r5 - 1.0), radius * sin(angle));
        } else if (shape == 3) {
            at = at + extent * float3(2.0 * r3 - 1.0, 2.0 * r4 - 1.0, 2.0 * r5 - 1.0);
        } else if (shape == 4) {
            at = at + extent * r3;
        }
        float3 heading = fxCone(directionRow.xyz, directionRow.w, fxRandom(seed, s, cycle, 6u), fxRandom(seed, s, cycle, 7u), E.v[15].w);
        float speed = speedRow.x * (1.0 + speedRow.y * (2.0 * fxRandom(seed, s, cycle, 8u) - 1.0));
        float3 v0 = heading * speed;
        float3 position = at + fxTravel(v0, gravityRow.xyz, windRow.xyz, gravityRow.w, age);
        float3 velocity = fxSpeed(v0, gravityRow.xyz, windRow.xyz, gravityRow.w, age);
        float turbulence = windRow.w;
        if (turbulence > 0.0) {
            float wx = speedRow.z * (0.5 + fxRandom(seed, s, cycle, 9u));
            float wy = speedRow.z * (0.5 + fxRandom(seed, s, cycle, 10u));
            float wz = speedRow.z * (0.5 + fxRandom(seed, s, cycle, 11u));
            float px = 2.0 * FX_PI * fxRandom(seed, s, cycle, 12u);
            float py = 2.0 * FX_PI * fxRandom(seed, s, cycle, 13u);
            float pz = 2.0 * FX_PI * fxRandom(seed, s, cycle, 14u);
            position += float3((sin(wx * age + px) - sin(px)) / wx, (sin(wy * age + py) - sin(py)) / wy,
                               (sin(wz * age + pz) - sin(pz)) / wz) * turbulence;
            velocity += float3(cos(wx * age + px), cos(wy * age + py), cos(wz * age + pz)) * turbulence;
        }
        float3 wrap = E.v[12].xyz;
        float3 centre = E.v[13].xyz;
        if (wrap.x > 0.0) {
            position.x = fxFold(position.x, centre.x, wrap.x);
        }
        if (wrap.y > 0.0) {
            position.y = fxFold(position.y, centre.y, wrap.y);
        }
        if (wrap.z > 0.0) {
            position.z = fxFold(position.z, centre.z, wrap.z);
        }
        if (position.y < lookRow.w) {
            position.y = lookRow.w;
            velocity = float3(velocity.x * 0.2, 0.0, velocity.z * 0.2);
        }
        float u = age / life;
        p.alive = 1.0;
        p.position = position;
        p.velocity = velocity;
        p.age = u;
        p.size = mix(sizeRow.x, sizeRow.y, u) * (1.0 + sizeRow.z * (2.0 * fxRandom(seed, s, cycle, 15u) - 1.0));
        float4 c = colourStart * (1.0 - u) + colourEnd * u;
        float fade = 1.0;
        if (lookRow.x > 0.0) {
            float k = clamp(u / lookRow.x, 0.0, 1.0);
            fade = k * k * (3.0 - 2.0 * k);
        }
        float alpha = c.w * fade;
        if (lookRow.z > 0.0) {
            alpha *= 1.0 - lookRow.z * (0.5 + 0.5 * sin(time * 17.0 + 2.0 * FX_PI * fxRandom(seed, s, cycle, 16u)));
        }
        p.colour = float4(c.xyz * sizeRow.w, alpha);
        return p;
    }

    struct FxSprite {
        float4 clip;
        float2 corner;
        float4 colour;
        float3 world;
    };

    FxSprite fxSprite(FRAME_ARGS EMITTER_ARGS int vertexIndex) {
        FxSprite o;
        int slot = vertexIndex / 6;
        float2 corner = fxCorner(vertexIndex - slot * 6);
        FxParticle p = fxParticle(E_PASS slot, F.eye.w);
        o.corner = corner;
        o.colour = p.colour;
        o.world = p.position;
        if (p.alive < 0.5 || p.size <= 0.0) {
            o.clip = float4(2.0, 2.0, 2.0, 1.0);
            return o;
        }
        float3 toEye = F.eye.xyz - p.position;
        float distance = max(length(toEye), 0.001);
        float3 view = toEye / distance;
        float3 right = F.right.xyz;
        float3 up = F.up.xyz;
        float stretch = E.v[10].y;
        float along = 0.0;
        float speed = length(p.velocity);
        if (stretch > 0.0 && speed > 0.001) {
            float3 axis = p.velocity / speed;
            float3 side = cross(axis, view);
            if (length(side) > 0.001) {
                up = axis;
                right = normalize(side);
                along = speed * stretch;
            }
        }
        float pixel = 2.0 * distance * F.forward.w * F.viewport.w;
        float size = max(p.size, pixel * 1.5);
        float cover = p.size / size;
        o.colour = float4(p.colour.xyz, p.colour.w * cover * cover);
        float3 world = p.position + right * (corner.x * size) + up * (corner.y * (size + along));
        o.clip = F.viewProjection * float4(world, 1.0);
        o.world = world;
        return o;
    }

    float4 fxSpriteColour(FRAME_ARGS float2 corner, float4 colour, float3 world, float blend, float lit) {
        float r2 = dot(corner, corner);
        if (r2 >= 1.0) {
            return float4(0.0, 0.0, 0.0, 0.0);
        }
        float falloff = (1.0 - r2) * (1.0 - r2);
        float keep = fxFogKeep(F_PASS world);
        float3 rgb = colour.xyz;
        if (lit > 0.5) {
            float3 ambient = F.zenith.xyz * 0.9 + F.horizon.xyz * 0.9 + F.sunRadiance.xyz * (0.08 + 0.25 * max(F.sun.y, 0.0));
            rgb = rgb * ambient * F.tone.y;
        }
        float a = colour.w * falloff;
        if (blend > 0.5) {
            float3 fogged = rgb * keep + fogInscatter(F_PASS normalize(world - F.eye.xyz)) * (1.0 - keep);
            return float4(fogged * a, a);
        }
        return float4(rgb * (a * keep), 0.0);
    }
    """

    static let volumes = """
    float fxRadiusAt(VOLUME_ARGS float y) {
        float height = V.v[1].y;
        if (height <= 0.0) {
            return 0.0;
        }
        float t = clamp(y / height, 0.0, 1.0);
        int form = int(V.v[0].w + 0.5);
        float radius = V.v[1].x;
        float top = V.v[1].z;
        if (form == 0) {
            float k = 2.0 * t - 1.0;
            return radius * sqrt(max(1.0 - k * k, 0.0));
        }
        if (form == 1) {
            float r = radius + (top - radius) * pow(t, V.v[1].w);
            return r * sqrt(clamp((1.0 - t) / 0.18, 0.0, 1.0));
        }
        float r = radius * (1.0 + 0.15 * sin(t * FX_PI)) + V.v[2].x * top * smoothstep(0.68, 0.94, t);
        return r * sqrt(clamp((1.0 - t) / 0.06, 0.0, 1.0));
    }

    float fxCoverage(VOLUME_ARGS float3 p) {
        float3 local = p - V.v[0].xyz;
        float height = V.v[1].y;
        if (local.y < 0.0 || local.y > height || p.y < V.v[9].z) {
            return 0.0;
        }
        float r = fxRadiusAt(V_PASS local.y);
        if (r <= 0.001) {
            return 0.0;
        }
        float d = length(local.xz - V.v[12].xz * local.y) / r;
        float bottom = clamp(local.y / max(height * 0.04, 0.001), 0.0, 1.0);
        return smoothstep(1.0, 0.65, d) * bottom;
    }

    float fxDensity(VOLUME_ARGS float3 p, float time, int octaves) {
        float c = fxCoverage(V_PASS p);
        if (c <= 0.0) {
            return 0.0;
        }
        float3 local = p - V.v[0].xyz;
        float scale = V.v[2].z;
        float3 q = (local - V.v[3].xyz * time) * scale;
        q.y -= V.v[3].w * time * scale;
        float swirl = V.v[9].y;
        if (swirl != 0.0) {
            float angle = swirl * local.y / max(V.v[1].y, 1.0);
            float cs = cos(angle);
            float sn = sin(angle);
            q = float3(q.x * cs - q.z * sn, q.y, q.x * sn + q.z * cs);
        }
        float n = 0.5 + 0.5 * fxFbm3(q, octaves);
        float erosion = V.v[2].w;
        float d = clamp((c - erosion * (1.0 - n)) / max(1.0 - 0.5 * erosion, 0.05), 0.0, 1.0);
        return d * (0.4 + 0.6 * n) * V.v[2].y;
    }

    float2 fxBox(VOLUME_ARGS float3 origin, float3 direction) {
        float3 lower = V.v[10].xyz;
        float3 upper = V.v[11].xyz;
        float3 safe = float3(abs(direction.x) > 0.000001 ? direction.x : 0.000001,
                             abs(direction.y) > 0.000001 ? direction.y : 0.000001,
                             abs(direction.z) > 0.000001 ? direction.z : 0.000001);
        float3 t1 = (lower - origin) / safe;
        float3 t2 = (upper - origin) / safe;
        float3 small = min(t1, t2);
        float3 large = max(t1, t2);
        float near = max(max(small.x, small.y), max(small.z, 0.0));
        float far = min(min(large.x, large.y), large.z);
        return float2(near, far);
    }

    float4 fxMarch(FRAME_ARGS VOLUME_ARGS float3 origin, float3 direction, float limit, float jitter) {
        float2 span = fxBox(V_PASS origin, direction);
        float far = min(span.y, limit);
        if (far <= span.x) {
            return float4(0.0, 0.0, 0.0, 1.0);
        }
        float time = F.eye.w;
        int steps = int(V.v[8].z);
        int lightSteps = int(V.v[8].w);
        int octaves = int(V.v[9].x);
        float step = (far - span.x) / float(steps);
        float3 sunDirection = F.sun.xyz;
        float mu = dot(direction, sunDirection);
        float g = V.v[8].y;
        float hg = (1.0 - g * g) / (4.0 * FX_PI * pow(max(1.0 + g * g - 2.0 * g * mu, 0.0001), 1.5));
        float phase = mix(1.0 / (4.0 * FX_PI), hg, 0.7) * 4.0 * FX_PI;
        float3 albedo = V.v[4].xyz;
        float3 ambient = (F.zenith.xyz * 0.8 + F.horizon.xyz * 0.8 + F.ground.xyz * 0.3) * V.v[4].w * F.tone.y;
        float3 sun = F.sunRadiance.xyz * (V.v[8].x * phase * 0.25);
        float baseY = V.v[0].y;
        float lightReach = V.v[1].y * 0.06;
        float3 glow = V.v[5].xyz;
        float glowHeight = max(V.v[5].w, 1.0);
        float3 flashAt = V.v[6].xyz;
        float flash = V.v[6].w;
        float3 flashColour = V.v[7].xyz;
        float flashRadius = max(V.v[7].w, 1.0);
        float3 light = float3(0.0, 0.0, 0.0);
        float transmit = 1.0;
        for (int i = 0; i < steps; i++) {
            float t = span.x + (float(i) + jitter) * step;
            float3 p = origin + direction * t;
            float d = fxDensity(V_PASS p, time, octaves);
            if (d <= 0.0) {
                continue;
            }
            float shadow = 0.0;
            for (int j = 1; j <= lightSteps; j++) {
                float3 q = p + sunDirection * (lightReach * float(j));
                shadow += fxDensity(V_PASS q, time, 2);
            }
            float sunKeep = exp(-shadow * lightReach * 1.2);
            float above = max(p.y - baseY, 0.0);
            float under = exp(-above / glowHeight);
            float3 radiance = albedo * (ambient + sun * sunKeep) + glow * under;
            if (flash > 0.0) {
                float3 toFlash = p - flashAt;
                float r = length(toFlash) / flashRadius;
                radiance += albedo * flashColour * (flash / (1.0 + r * r * 4.0));
            }
            float keep = exp(-d * step);
            light += radiance * (transmit * (1.0 - keep));
            transmit *= keep;
            if (transmit < 0.01) {
                break;
            }
        }
        float3 middle = origin + direction * (span.x + (far - span.x) * 0.35);
        float fogKeep = fxFogKeep(F_PASS middle);
        float3 fogged = light * fogKeep + fogInscatter(F_PASS direction) * ((1.0 - transmit) * (1.0 - fogKeep));
        return float4(fogged, transmit);
    }
    """

    static let glow = """
    float3 fxLava(FRAME_ARGS float3 world, float along, float across, float4 heat, float4 look) {
        float time = F.eye.w;
        float creep = heat.x;
        float cooling = max(heat.y, 1.0);
        float pulse = max(heat.z, 1.0);
        float strength = heat.w;
        float scale = look.x;
        float front = time * creep;
        float surge = fract((front - along) / pulse);
        float fresh = smoothstep(0.0, 0.08, surge) * (1.0 - smoothstep(0.08, 1.0, surge));
        float channel = 1.0 - across * across;
        float base = exp(-along / cooling);
        float temperature = clamp(base * (0.55 + 0.45 * channel) + fresh * 0.35 * channel, 0.0, 1.0);
        float2 drift = float2(along * 0.002, -time * creep * 0.01);
        float3 n1 = fractalNoise(world.xz * scale + drift, 4);
        float3 n2 = fractalNoise(world.xz * scale * 3.1 - drift * 2.0 + float2(13.0, 7.0), 3);
        float crustLevel = mix(-0.35, 0.35, clamp(1.0 - temperature * 1.2, 0.0, 1.0));
        float plates = n1.x + 0.35 * n2.x;
        float crack = 1.0 - smoothstep(0.0, 0.06 + 0.1 * temperature, abs(plates - crustLevel));
        float molten = smoothstep(crustLevel - 0.05, crustLevel - 0.25, plates);
        float glowMask = max(crack * 0.8, molten);
        float flicker = 0.85 + 0.15 * sin(time * 2.3 + world.x * 0.05 + world.z * 0.03);
        return fxBlackbody(temperature * (0.6 + 0.4 * glowMask)) * (glowMask * strength * flicker);
    }

    float4 fxRibbon(float across, float3 colour, float strength) {
        float k = 1.0 - abs(across);
        float core = k * k * k;
        float halo = k * 0.35;
        return float4(colour * ((core * 3.0 + halo) * strength), 0.0);
    }
    """

    static let aurora = """
    float fxAuroraAcross(AURORA_ARGS int i, float along, float time) {
        float k = float(i);
        float base = (k - (A.v[0].w - 1.0) * 0.5) * A.v[1].w;
        float sway = A.v[2].y;
        float waviness = A.v[2].z;
        float fold = A.v[2].w;
        float foldScale = A.v[3].x;
        float drift = A.v[3].y;
        return base + sway * sin(along * waviness + time * drift + k * 1.7) + fold * sin(along * foldScale - time * drift * 3.1 + k * 2.3) +
               fold * 0.5 * fxNoise3(float3(along * foldScale * 0.5, time * drift * 2.0, k * 5.1));
    }

    float fxAuroraSlope(AURORA_ARGS int i, float along, float time) {
        float k = float(i);
        float sway = A.v[2].y;
        float waviness = A.v[2].z;
        float fold = A.v[2].w;
        float foldScale = A.v[3].x;
        float drift = A.v[3].y;
        return sway * waviness * cos(along * waviness + time * drift + k * 1.7) + fold * foldScale * cos(along * foldScale - time * drift * 3.1 + k * 2.3);
    }

    float3 fxAuroraColour(AURORA_ARGS float h) {
        float3 c = A.v[5].xyz * exp(-h * 4.0) + A.v[6].xyz * (smoothstep(0.25, 0.9, h) * 0.6) + A.v[7].xyz * (exp(-h / 0.015) * 0.6);
        return c * (smoothstep(0.0, 0.035, h) * exp(-h * A.v[4].x));
    }

    float fxAuroraStrength(AURORA_ARGS int i, float along, float time) {
        float k = float(i);
        float rays = 0.5 + 0.5 * fxNoise3(float3(along * A.v[3].z, time * A.v[3].w, k * 3.7));
        rays = 0.25 + 0.75 * rays * rays * rays;
        float activity = 0.55 + 0.45 * sin(along * 0.00007 + time * 0.03 + k);
        float pulse = 1.0 + A.v[4].z * sin(time * 0.7 + along * 0.0004 + k * 0.9);
        float reach = A.v[1].z;
        float ends = 1.0 - smoothstep(reach * 0.6, reach, abs(along));
        return rays * activity * pulse * ends * A.v[4].y;
    }

    float3 fxAurora(AURORA_ARGS float3 origin, float3 direction, float time) {
        if (direction.y <= 0.002) {
            return float3(0.0, 0.0, 0.0);
        }
        float bottom = A.v[1].x;
        float top = A.v[1].y;
        float t0 = max((bottom - origin.y) / direction.y, 0.0);
        float t1 = (top - origin.y) / direction.y;
        if (t1 <= t0) {
            return float3(0.0, 0.0, 0.0);
        }
        float level = length(direction.xz);
        if (level > 0.0001) {
            t1 = min(t1, t0 + 2.5 * A.v[1].z / level);
        }
        float2 alongAxis = float2(cos(A.v[0].z), sin(A.v[0].z));
        float2 acrossAxis = float2(-sin(A.v[0].z), cos(A.v[0].z));
        int steps = int(A.v[4].w);
        int curtains = int(A.v[0].w + 0.5);
        float3 total = float3(0.0, 0.0, 0.0);
        for (int i = 0; i < curtains; i++) {
            float previousT = t0;
            float previous = 0.0;
            for (int s = 0; s <= steps; s++) {
                float t = t0 + (t1 - t0) * float(s) / float(steps);
                float3 p = origin + direction * t;
                float2 q = p.xz - A.v[0].xy;
                float along = dot(q, alongAxis);
                float side = dot(q, acrossAxis) - fxAuroraAcross(A_PASS i, along, time);
                if (s > 0 && (side > 0.0) != (previous > 0.0)) {
                    float cut = previousT + (t - previousT) * previous / (previous - side);
                    float3 at = origin + direction * cut;
                    float2 qa = at.xz - A.v[0].xy;
                    float alongAt = dot(qa, alongAxis);
                    float slope = fxAuroraSlope(A_PASS i, alongAt, time);
                    float2 normal2 = acrossAxis - alongAxis * slope;
                    float facing = abs(dot(direction.xz, normal2)) / length(normal2);
                    float h = (at.y - bottom) / max(top - bottom, 1.0);
                    total += fxAuroraColour(A_PASS h) * (fxAuroraStrength(A_PASS i, alongAt, time) / max(facing, 0.08));
                }
                previousT = t;
                previous = side;
            }
        }
        return total;
    }

    float3 fxStars(float3 direction, float time, float density, float brightness) {
        float3 a = abs(direction);
        float3 face = a.x > a.y && a.x > a.z ? float3(direction.y, direction.z, 0.0) / a.x + float3(0.0, 0.0, direction.x > 0.0 ? 1.0 : 2.0)
                    : (a.y > a.z ? float3(direction.x, direction.z, 0.0) / a.y + float3(0.0, 0.0, direction.y > 0.0 ? 3.0 : 4.0)
                                 : float3(direction.x, direction.y, 0.0) / a.z + float3(0.0, 0.0, direction.z > 0.0 ? 5.0 : 6.0));
        float3 total = float3(0.0, 0.0, 0.0);
        for (int layer = 0; layer < 2; layer++) {
            float cells = layer == 0 ? 260.0 : 700.0;
            float2 g = (face.xy * 0.5 + 0.5) * cells;
            float2 cell = floor(g);
            uint id = fxMix(uint(int(cell.x)) * 7919u + uint(int(cell.y)) * 104729u + uint(int(face.z)) * 1299709u + uint(layer) * 15485863u);
            float chance = fxUnit(id);
            float keep = layer == 0 ? 0.08 * density : 0.12 * density;
            if (chance < keep) {
                float2 at = float2(fxUnit(fxMix(id + 1u)), fxUnit(fxMix(id + 2u)));
                float2 d = g - cell - at;
                float r = length(d) * (layer == 0 ? 2.2 : 3.0);
                float size = fxUnit(fxMix(id + 3u));
                float glow = exp(-r * r * 18.0) * (0.2 + 2.5 * size * size * size);
                float twinkle = 0.75 + 0.25 * sin(time * (1.5 + 3.0 * fxUnit(fxMix(id + 4u))) + 6.28 * fxUnit(fxMix(id + 5u)));
                float tint = fxUnit(fxMix(id + 6u));
                float3 colour = mix(float3(0.75, 0.82, 1.0), float3(1.0, 0.85, 0.65), float3(tint, tint, tint));
                total += colour * (glow * twinkle * (layer == 0 ? 1.0 : 0.4));
            }
        }
        return total * brightness;
    }
    """

    static let rows = 16

    static func metal(_ parts: String...) -> String {
        ([metalPrelude, EffectsShading.common] + parts).joined(separator: "\n")
    }

    static func glsl(_ parts: String...) -> String {
        ([glslPrelude, EffectsShading.common] + parts).joined(separator: "\n")
    }

    static let encounterRows = 1040

    static func metalEncounter(_ parts: String...) -> String {
        ([metalPrelude, "#define ENC_ARGS constant float4 *P,\n#define ENC_PASS P,\n#define ENC(i) P[i]", EffectsShading.common] + parts).joined(separator: "\n")
    }

    static func glslEncounter(_ parts: String...) -> String {
        let head = """
        #define uint3 uvec3
        #define int3 ivec3
        #define ENC_ARGS
        #define ENC_PASS
        layout(std140) uniform FeatureBlock0 { vec4 v[\(encounterRows)]; } FXE;
        #define ENC(i) FXE.v[i]
        #define thread_float4 inout vec4
        #define FX_DEPTH_NDC(d) ((d) * 2.0 - 1.0)
        """
        return ([head, EffectsShading.common] + parts).joined(separator: "\n")
    }

    static let metalPrelude = """
    struct FxBlock {
        float4 v[\(rows)];
    };
    #define EMITTER_ARGS constant FxBlock &E,
    #define E_PASS E,
    #define VOLUME_ARGS constant FxBlock &V,
    #define V_PASS V,
    #define AURORA_ARGS constant FxBlock &A,
    #define A_PASS A,
    #define LAVA_ARGS constant FxBlock &L,
    #define BOLT_ARGS constant FxBlock &B,
    #define HAZE_ARGS constant FxBlock &H,
    #define FX_DEPTH_NDC(d) (d)
    #define thread_float4 thread float4 &
    """

    static let glslPrelude = """
    #define EMITTER_ARGS
    #define E_PASS
    #define VOLUME_ARGS
    #define V_PASS
    #define AURORA_ARGS
    #define A_PASS
    #define uint3 uvec3
    #define int3 ivec3
    layout(std140) uniform FeatureBlock0 { vec4 v[\(rows)]; } FX0;
    #define E FX0
    #define V FX0
    #define A FX0
    #define LAVA_ARGS
    #define L FX0
    #define BOLT_ARGS
    #define B FX0
    #define HAZE_ARGS
    #define H FX0
    #define FX_DEPTH_NDC(d) ((d) * 2.0 - 1.0)
    """

    static let particlesMetal = """
    struct FxSpriteOut {
        float4 clip [[position]];
        float2 corner;
        float4 colour;
        float3 world;
    };

    vertex FxSpriteOut fx_sprite_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant FxBlock &E [[buffer(3)]]) {
        FxSprite s = fxSprite(F, E, int(id));
        FxSpriteOut o;
        o.clip = s.clip;
        o.corner = s.corner;
        o.colour = s.colour;
        o.world = s.world;
        return o;
    }

    fragment float4 fx_sprite_additive(FxSpriteOut in [[stage_in]], constant Frame &F [[buffer(1)]]) {
        if (clipped(F, in.world)) {
            discard_fragment();
        }
        return fxSpriteColour(F, in.corner, in.colour, in.world, 0.0, 0.0);
    }

    fragment float4 fx_sprite_alpha(FxSpriteOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant FxBlock &E [[buffer(3)]]) {
        if (clipped(F, in.world)) {
            discard_fragment();
        }
        return fxSpriteColour(F, in.corner, in.colour, in.world, 1.0, E.v[11].z);
    }
    """

    static let particlesGLSL = """
    #ifdef VERTEX_STAGE
    out vec2 fxCornerOut;
    out vec4 fxColourOut;
    out vec3 fxWorldOut;
    void fx_sprite_vertex() {
        FxSprite s = fxSprite(gl_VertexID);
        gl_Position = s.clip;
        fxCornerOut = s.corner;
        fxColourOut = s.colour;
        fxWorldOut = s.world;
    }
    #endif
    #ifdef FRAGMENT_STAGE
    out vec4 result;
    in vec2 fxCornerOut;
    in vec4 fxColourOut;
    in vec3 fxWorldOut;
    void fx_sprite_additive() {
        if (clipped(fxWorldOut)) {
            discard;
        }
        result = fxSpriteColour(fxCornerOut, fxColourOut, fxWorldOut, 0.0, 0.0);
    }
    void fx_sprite_alpha() {
        if (clipped(fxWorldOut)) {
            discard;
        }
        result = fxSpriteColour(fxCornerOut, fxColourOut, fxWorldOut, 1.0, E.v[11].z);
    }
    #endif
    """

    static let screenMetal = """
    struct FxScreen {
        float4 clip [[position]];
        float2 ndc;
    };

    FxScreen fxScreen(uint id) {
        float2 corners[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
        FxScreen o;
        o.clip = float4(corners[id], 1.0, 1.0);
        o.ndc = corners[id];
        return o;
    }

    vertex FxScreen fx_screen_vertex(uint id [[vertex_id]]) {
        return fxScreen(id);
    }
    """

    static let screenGLSL = """
    #ifdef VERTEX_STAGE
    out vec2 fxNdc;
    void fx_screen_vertex() {
        vec2 corners[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
        fxNdc = corners[gl_VertexID];
        gl_Position = vec4(fxNdc, 1.0, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxNdc;
    out vec4 result;
    #endif
    """

    static let skyBody = """
    float3 fxNightSky(FRAME_ARGS AURORA_ARGS float3 direction) {
        float4 stars = A.v[15];
        float3 c = float3(0.0, 0.0, 0.0);
        if (stars.z > 0.5) {
            c += fxAurora(A_PASS F.eye.xyz, direction, F.eye.w);
        }
        float lift = stars.w > 0.5 ? 1.0 : smoothstep(-0.02, 0.12, direction.y);
        if (stars.y > 0.0) {
            c += fxStars(direction, F.eye.w, stars.x, stars.y) * lift;
        }
        float4 nebula = A.v[14];
        if (nebula.x > 0.0) {
            float3 q = direction * nebula.y;
            float broad = 0.5 + 0.5 * fxFbm3(q + float3(3.1, -1.7, 5.3), 5);
            float fine = 0.5 + 0.5 * fxFbm3(q * 3.3 + float3(-7.0, 2.0, 1.0), 4);
            float lane = smoothstep(0.35, 0.75, broad) * (0.55 + 0.45 * fine);
            float hue = 0.5 + 0.5 * fxFbm3(q * 0.6 + float3(11.0, 4.0, -6.0), 3);
            float3 tint = mix(A.v[13].xyz, float3(0.15, 0.45, 0.9), float3(hue, hue, hue));
            float dark = smoothstep(0.55, 0.8, fine) * 0.6;
            c = c * (1.0 - dark * lane) + tint * (lane * lane * nebula.x);
        }
        return c;
    }
    """

    static let skyMetal = """
    fragment float4 fx_sky_fragment(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant FxBlock &A [[buffer(3)]]) {
        return float4(fxNightSky(F, A, viewRay(F, in.ndc)), 0.0);
    }
    """

    static let skyGLSL = """
    #ifdef FRAGMENT_STAGE
    void fx_sky_fragment() {
        result = vec4(fxNightSky(viewRay(fxNdc)), 0.0);
    }
    #endif
    """

    static let depthBody = """
    float fxSceneDistance(FRAME_ARGS float3 direction, float depth) {
        if (depth >= 1.0) {
            return 1.0e9;
        }
        float ndcDepth = FX_DEPTH_NDC(depth);
        float4 rowZ = float4(F.viewProjection[0][2], F.viewProjection[1][2], F.viewProjection[2][2], F.viewProjection[3][2]);
        float4 rowW = float4(F.viewProjection[0][3], F.viewProjection[1][3], F.viewProjection[2][3], F.viewProjection[3][3]);
        float a = dot(rowZ, float4(F.eye.xyz, 1.0));
        float b = dot(rowZ, float4(direction, 0.0));
        float c = dot(rowW, float4(F.eye.xyz, 1.0));
        float d = dot(rowW, float4(direction, 0.0));
        float below = b - ndcDepth * d;
        if (abs(below) < 1.0e-9) {
            return 1.0e9;
        }
        return max((ndcDepth * c - a) / below, 0.0);
    }

    float fxPixelNoise(float2 pixel, float time) {
        return fxUnit(fxMix(uint(int(pixel.x)) * 1973u + uint(int(pixel.y)) * 9277u + uint(int(time * 60.0)) * 26699u));
    }
    """

    static let volumeMetal = """
    fragment float4 fx_volume_fragment(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant FxBlock &V [[buffer(3)]],
                                       depth2d<float> sceneDepth [[texture(5)]]) {
        float3 direction = viewRay(F, in.ndc);
        float limit = F.up.w > 0.5 ? 1.0e9 : fxSceneDistance(F, direction, sceneDepth.read(uint2(in.clip.xy)));
        float4 m = fxMarch(F, V, F.eye.xyz, direction, limit, fxPixelNoise(in.clip.xy, F.eye.w));
        return float4(m.xyz, 1.0 - m.w);
    }
    """

    static let volumeGLSL = """
    #ifdef FRAGMENT_STAGE
    uniform sampler2D featureDepth;
    void fx_volume_fragment() {
        float3 direction = viewRay(fxNdc);
        float limit = F.up.w > 0.5 ? 1.0e9 : fxSceneDistance(direction, texelFetch(featureDepth, ivec2(gl_FragCoord.xy), 0).x);
        float4 m = fxMarch(F.eye.xyz, direction, limit, fxPixelNoise(gl_FragCoord.xy, F.eye.w));
        result = float4(m.xyz, 1.0 - m.w);
    }
    #endif
    """

    static let ribbonMetal = """
    struct FxRibbonOut {
        float4 clip [[position]];
        float3 world;
        float3 normal;
        float along;
        float across;
    };

    vertex FxRibbonOut fx_lava_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant FxBlock &L [[buffer(3)]],
                                      const device float4 *state0 [[buffer(4)]]) {
        float4 a = state0[id * 2u];
        float4 b = state0[id * 2u + 1u];
        FxRibbonOut o;
        o.world = a.xyz;
        o.normal = b.xyz;
        o.along = a.w;
        o.across = b.w;
        o.clip = F.viewProjection * float4(a.xyz, 1.0);
        return o;
    }

    fragment float4 fx_lava_fragment(FxRibbonOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant FxBlock &L [[buffer(3)]]) {
        if (clipped(F, in.world)) {
            discard_fragment();
        }
        return float4(fxLavaShade(F, L, in.world, normalize(in.normal), in.along, in.across), 1.0);
    }
    """

    static let ribbonGLSL = """
    uniform samplerBuffer state0;
    #ifdef VERTEX_STAGE
    out vec3 fxWorld;
    out vec3 fxNormal;
    out float fxAlong;
    out float fxAcross;
    void fx_lava_vertex() {
        vec4 a = texelFetch(state0, gl_VertexID * 2);
        vec4 b = texelFetch(state0, gl_VertexID * 2 + 1);
        fxWorld = a.xyz;
        fxNormal = b.xyz;
        fxAlong = a.w;
        fxAcross = b.w;
        gl_Position = F.viewProjection * vec4(a.xyz, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec3 fxWorld;
    in vec3 fxNormal;
    in float fxAlong;
    in float fxAcross;
    out vec4 result;
    void fx_lava_fragment() {
        if (clipped(fxWorld)) {
            discard;
        }
        result = vec4(fxLavaShade(fxWorld, normalize(fxNormal), fxAlong, fxAcross), 1.0);
    }
    #endif
    """

    static let lavaBody = """
    float3 fxLavaShade(FRAME_ARGS LAVA_ARGS float3 world, float3 normal, float along, float across) {
        float4 heat = L.v[0];
        float4 look = L.v[1];
        float3 crust = L.v[2].xyz;
        float roughness = L.v[2].w;
        float3 n = fractalNoise(world.xz * look.x * 2.0, 3);
        float3 bumped = normalize(normal - float3(n.y, 0.0, n.z) * 0.25);
        float3 lit = lightSurface(F_PASS world, bumped, crust * (0.8 + 0.4 * (n.x * 0.5 + 0.5)), roughness, 0.0, 1.0, 1.0);
        float3 glow = fxLava(F_PASS world, along, across, heat, look);
        return applyFog(F_PASS lit + glow, world);
    }
    """

    static let boltMetal = """
    struct FxBoltOut {
        float4 clip [[position]];
        float3 world;
        float across;
        float level;
    };

    vertex FxBoltOut fx_bolt_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant FxBlock &B [[buffer(3)]],
                                    const device float4 *state0 [[buffer(4)]]) {
        float4 a = state0[id * 2u];
        float4 b = state0[id * 2u + 1u];
        FxBoltOut o;
        o.world = a.xyz;
        o.across = b.w;
        o.level = a.w;
        o.clip = F.viewProjection * float4(a.xyz, 1.0);
        return o;
    }

    fragment float4 fx_bolt_fragment(FxBoltOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant FxBlock &B [[buffer(3)]]) {
        if (clipped(F, in.world)) {
            discard_fragment();
        }
        return fxBoltColour(F, B, in.world, in.across, in.level);
    }
    """

    static let boltGLSL = """
    uniform samplerBuffer state0;
    #ifdef VERTEX_STAGE
    out vec3 fxWorld;
    out float fxAcross;
    out float fxLevel;
    void fx_bolt_vertex() {
        vec4 a = texelFetch(state0, gl_VertexID * 2);
        vec4 b = texelFetch(state0, gl_VertexID * 2 + 1);
        fxWorld = a.xyz;
        fxAcross = b.w;
        fxLevel = a.w;
        gl_Position = F.viewProjection * vec4(a.xyz, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec3 fxWorld;
    in float fxAcross;
    in float fxLevel;
    out vec4 result;
    void fx_bolt_fragment() {
        if (clipped(fxWorld)) {
            discard;
        }
        result = fxBoltColour(fxWorld, fxAcross, fxLevel);
    }
    #endif
    """

    static let boltBody = """
    float4 fxBoltColour(FRAME_ARGS BOLT_ARGS float3 world, float across, float level) {
        float brightness = B.v[0].x;
        if (brightness <= 0.0) {
            return float4(0.0, 0.0, 0.0, 0.0);
        }
        float dim = pow(max(B.v[0].y, 0.01), level);
        float4 c = fxRibbon(across, B.v[1].xyz, brightness * dim);
        float keep = fxFogKeep(F_PASS world);
        return float4(c.xyz * keep, 0.0);
    }
    """

    static let shimmerMetal = """
    fragment float4 fx_shimmer_fragment(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant FxBlock &H [[buffer(3)]],
                                        depth2d<float> sceneDepth [[texture(5)]], texture2d<float> sceneColour [[texture(6)]]) {
        int2 pixel = int2(in.clip.xy);
        float3 direction = viewRay(F, in.ndc);
        float limit = fxSceneDistance(F, direction, sceneDepth.read(uint2(pixel)));
        float2 offset = fxShimmer(F, H, direction, limit, in.clip.xy);
        int2 top = int2(F.viewport.xy) - 1;
        int2 from = clamp(int2(in.clip.xy + offset), int2(0, 0), top);
        return float4(sceneColour.read(uint2(from)).xyz, 1.0);
    }
    """

    static let shimmerGLSL = """
    #ifdef FRAGMENT_STAGE
    uniform sampler2D featureDepth;
    uniform sampler2D featureColour;
    void fx_shimmer_fragment() {
        ivec2 pixel = ivec2(gl_FragCoord.xy);
        float3 direction = viewRay(fxNdc);
        float limit = fxSceneDistance(direction, texelFetch(featureDepth, pixel, 0).x);
        float2 offset = fxShimmer(direction, limit, gl_FragCoord.xy);
        ivec2 top = ivec2(F.viewport.xy) - 1;
        ivec2 from = clamp(ivec2(gl_FragCoord.xy + offset), ivec2(0, 0), top);
        result = vec4(texelFetch(featureColour, from, 0).xyz, 1.0);
    }
    #endif
    """

    static let shimmerBody = """
    float2 fxShimmer(FRAME_ARGS HAZE_ARGS float3 direction, float limit, float2 pixel) {
        float2 total = float2(0.0, 0.0);
        int count = int(H.v[0].x + 0.5);
        float time = F.eye.w;
        for (int i = 0; i < count && i < 6; i++) {
            float4 region = H.v[1 + i * 2];
            float4 look = H.v[2 + i * 2];
            float3 o = F.eye.xyz - region.xyz;
            float b = dot(o, direction);
            float c = dot(o, o) - region.w * region.w;
            float h = b * b - c;
            if (h <= 0.0) {
                continue;
            }
            float root = sqrt(h);
            float t0 = max(-b - root, 0.0);
            float t1 = min(-b + root, limit);
            if (t1 <= t0) {
                continue;
            }
            float3 mid = F.eye.xyz + direction * ((t0 + t1) * 0.5);
            float depth = (t1 - t0) / (2.0 * region.w);
            float rise = 1.0 - clamp((mid.y - region.y + region.w) / (2.0 * region.w), 0.0, 1.0);
            float strength = look.x * depth * rise * look.w;
            float3 q = float3(mid.x * look.y, mid.y * look.y - time * look.z, mid.z * look.y);
            total += float2(fxNoise3(q), fxNoise3(q + float3(17.0, 5.0, 9.0))) * strength;
        }
        return total;
    }
    """

    static let encounter = """
    float3 fxCorePosition(ENC_ARGS int which, float t) {
        float spacing = ENC(3).w;
        float x = t / spacing - ENC(4).x;
        int n = int(ENC(4).y + 0.5);
        int i = clamp(int(floor(x)), 0, max(n - 2, 0));
        float u = clamp(x - float(i), 0.0, 1.0);
        int r0 = 16 + 4 * i + which * 2;
        int r1 = r0 + 4;
        float3 p0 = ENC(r0).xyz;
        float3 v0 = ENC(r0 + 1).xyz;
        float3 p1 = ENC(r1).xyz;
        float3 v1 = ENC(r1 + 1).xyz;
        float u2 = u * u;
        float u3 = u2 * u;
        return p0 * (2.0 * u3 - 3.0 * u2 + 1.0) + v0 * (spacing * (u3 - 2.0 * u2 + u)) + p1 * (3.0 * u2 - 2.0 * u3) + v1 * (spacing * (u3 - u2));
    }

    float3 fxPullToward(float4 body, float3 centre, float3 p, float gravity, float softening) {
        float3 d = p - centre;
        float r2 = dot(d, d);
        float r = sqrt(r2);
        float qa = r2 + body.y * body.y;
        float qh = r2 + body.w * body.w;
        float within = body.x * r2 * r / (qa * sqrt(qa)) + body.z * r2 * r / (qh * sqrt(qh));
        float soft = r2 + softening * softening;
        return d * (-gravity * within / (soft * max(r, 0.000001)));
    }

    float3 fxEncounterPull(ENC_ARGS float3 p, float t) {
        float gravity = ENC(2).x;
        float softening = ENC(2).y;
        return fxPullToward(ENC(0), fxCorePosition(ENC_PASS 0, t), p, gravity, softening) +
               fxPullToward(ENC(1), fxCorePosition(ENC_PASS 1, t), p, gravity, softening);
    }

    void fxEncounterAdvance(ENC_ARGS thread_float4 a, thread_float4 b) {
        float h = ENC(2).z;
        int first = int(ENC(3).y + 0.5);
        int last = int(ENC(3).z + 0.5);
        float3 p = a.xyz;
        float3 v = b.xyz;
        float3 pull = fxEncounterPull(ENC_PASS p, float(first) * h);
        for (int k = first; k < last; k++) {
            v += pull * (h * 0.5);
            p += v * h;
            pull = fxEncounterPull(ENC_PASS p, float(k + 1) * h);
            v += pull * (h * 0.5);
        }
        a = float4(p, a.w);
        b = float4(v, b.w);
    }

    float fxEnclosed(float4 body, float r) {
        float qa = r * r + body.y * body.y;
        float qh = r * r + body.w * body.w;
        return body.x * r * r * r / (qa * sqrt(qa)) + body.z * r * r * r / (qh * sqrt(qh));
    }

    void fxEncounterSeed(ENC_ARGS uint id, thread_float4 a, thread_float4 b) {
        uint seed = uint(ENC(3).x + 0.5);
        int galaxy = fxRandom(seed, id, 0u, 80u) < 0.5 ? 0 : 1;
        float gas = fxRandom(seed, id, 0u, 81u) < ENC(2).w ? 1.0 : 0.0;
        float4 body = ENC(galaxy);
        float4 place = ENC(5 + galaxy * 3);
        float4 motion = ENC(6 + galaxy * 3);
        float4 turn = ENC(7 + galaxy * 3);
        float3 spin = normalize(turn.xyz);
        float3 helper = abs(spin.y) < 0.95 ? float3(0.0, 1.0, 0.0) : float3(1.0, 0.0, 0.0);
        float3 u = normalize(cross(helper, spin));
        float3 w = cross(spin, u);
        float u1 = fxRandom(seed, id, 0u, 82u);
        float u2 = fxRandom(seed, id, 0u, 83u);
        float r = min(-place.w * log(max(u1 * u2, 0.000001)), turn.w);
        r = max(r, body.y * 0.6);
        float phi = 2.0 * FX_PI * fxRandom(seed, id, 0u, 84u);
        float z = (fxRandom(seed, id, 0u, 85u) + fxRandom(seed, id, 0u, 86u) - 1.0) * motion.w * (gas > 0.5 ? 0.4 : 1.0);
        float3 radial = u * cos(phi) + w * sin(phi);
        float3 p = place.xyz + radial * r + spin * z;
        float gravity = ENC(2).x;
        float softening = ENC(2).y;
        float speed = sqrt(gravity * fxEnclosed(body, r) * r / (r * r + softening * softening));
        float3 v = motion.xyz + normalize(cross(spin, radial)) * speed;
        a = float4(p, float(galaxy) + 2.0 * gas);
        b = float4(v, fxRandom(seed, id, 0u, 87u));
    }

    struct FxStar {
        float4 clip;
        float2 corner;
        float4 colour;
    };

    float fxEncounterBurst(ENC_ARGS float3 p, int galaxy) {
        float3 other = galaxy == 0 ? ENC(12).xyz : ENC(11).xyz;
        float reach = galaxy == 0 ? ENC(10).w : ENC(7).w;
        float d = length(p - other) / (reach * 0.7);
        float apart = length(ENC(11).xyz - ENC(12).xyz);
        float x = clamp((apart - 8000.0) / 32000.0, 0.0, 1.0);
        float near = 1.0 - x * x * (3.0 - 2.0 * x);
        return exp(-d * d) * near;
    }

    FxStar fxEncounterSprite(FRAME_ARGS ENC_ARGS float4 a, float4 b, int corner, float dust) {
        FxStar o;
        float2 c = fxCorner(corner);
        o.corner = c;
        int tag = int(a.w + 0.5);
        int galaxy = tag - (tag / 2) * 2;
        bool gas = tag >= 2;
        float3 p = a.xyz;
        float3 own = galaxy == 0 ? ENC(11).xyz : ENC(12).xyz;
        float reach = galaxy == 0 ? ENC(7).w : ENC(10).w;
        float fromCore = length(p - own) / reach;
        float size;
        float4 colour;
        if (dust > 0.5) {
            if (!gas) {
                o.clip = float4(2.0, 2.0, 2.0, 1.0);
                o.colour = float4(0.0, 0.0, 0.0, 0.0);
                return o;
            }
            size = ENC(13).z;
            colour = float4(ENC(14).xyz, ENC(14).w * smoothstep(0.08, 0.3, fromCore));
        } else {
            float burst = gas ? fxEncounterBurst(ENC_PASS p, galaxy) : 0.0;
            float3 warm = galaxy == 0 ? float3(1.0, 0.82, 0.58) : float3(1.0, 0.76, 0.62);
            float3 cool = galaxy == 0 ? float3(0.62, 0.74, 1.0) : float3(0.74, 0.8, 1.0);
            float k = smoothstep(0.05, 0.6, fromCore);
            float3 tint = warm * (1.0 - k) + cool * k;
            float shine = (0.6 + 0.8 * b.w * b.w) * (1.0 + 2.5 * exp(-fromCore * fromCore * 40.0));
            if (gas) {
                tint = float3(0.45, 0.6, 1.0);
                shine = 0.25 + burst * 14.0;
            }
            size = ENC(13).x * (gas ? 1.0 + burst * 2.0 : 1.0);
            colour = float4(tint * (shine * ENC(13).y), 1.0);
        }
        float3 toEye = F.eye.xyz - p;
        float distance = max(length(toEye), 0.001);
        float pixel = 2.0 * distance * F.forward.w * F.viewport.w;
        float drawn = max(size, pixel * 1.5);
        float cover = size / drawn;
        o.colour = float4(colour.xyz * (dust > 0.5 ? 1.0 : cover * cover), colour.w * (dust > 0.5 ? cover * cover : 1.0));
        float3 world = p + F.right.xyz * (c.x * drawn) + F.up.xyz * (c.y * drawn);
        o.clip = F.viewProjection * float4(world, 1.0);
        return o;
    }
    """

    static let encounterMetal = """
    kernel void fx_encounter_seed(constant float4 *P [[buffer(3)]], device float4 *state [[buffer(4)]], constant uint &items [[buffer(30)]],
                                  uint id [[thread_position_in_grid]]) {
        if (id >= items) {
            return;
        }
        float4 a;
        float4 b;
        fxEncounterSeed(P, id, a, b);
        state[id * 2u] = a;
        state[id * 2u + 1u] = b;
    }

    kernel void fx_encounter_step(constant float4 *P [[buffer(3)]], device float4 *state [[buffer(4)]], constant uint &items [[buffer(30)]],
                                  uint id [[thread_position_in_grid]]) {
        if (id >= items) {
            return;
        }
        float4 a = state[id * 2u];
        float4 b = state[id * 2u + 1u];
        fxEncounterAdvance(P, a, b);
        state[id * 2u] = a;
        state[id * 2u + 1u] = b;
    }

    struct FxStarOut {
        float4 clip [[position]];
        float2 corner;
        float4 colour;
    };

    FxStarOut fxStarVertex(constant Frame &F, constant float4 *P, const device float4 *state0, uint id, float dust) {
        uint star = id / 6u;
        FxStar s = fxEncounterSprite(F, P, state0[star * 2u], state0[star * 2u + 1u], int(id - star * 6u), dust);
        FxStarOut o;
        o.clip = s.clip;
        o.corner = s.corner;
        o.colour = s.colour;
        return o;
    }

    vertex FxStarOut fx_star_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                    const device float4 *state0 [[buffer(4)]]) {
        return fxStarVertex(F, P, state0, id, 0.0);
    }

    vertex FxStarOut fx_dust_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                    const device float4 *state0 [[buffer(4)]]) {
        return fxStarVertex(F, P, state0, id, 1.0);
    }

    fragment float4 fx_star_fragment(FxStarOut in [[stage_in]]) {
        float r2 = dot(in.corner, in.corner);
        if (r2 >= 1.0) {
            discard_fragment();
        }
        float core = exp(-r2 * 16.0);
        float halo = (1.0 - r2) * (1.0 - r2) * 0.08;
        return float4(in.colour.xyz * (core + halo), 0.0);
    }

    fragment float4 fx_dust_fragment(FxStarOut in [[stage_in]]) {
        float r2 = dot(in.corner, in.corner);
        if (r2 >= 1.0) {
            discard_fragment();
        }
        float a = in.colour.w * (1.0 - r2) * (1.0 - r2);
        return float4(in.colour.xyz * a, a);
    }
    """

    static let encounterGLSL = """
    void fx_encounter_seed(int id, vec4 inA, vec4 inB, out vec4 outA, out vec4 outB) {
        vec4 a = inA;
        vec4 b = inB;
        fxEncounterSeed(uint(id), a, b);
        outA = a;
        outB = b;
    }

    void fx_encounter_step(int id, vec4 inA, vec4 inB, out vec4 outA, out vec4 outB) {
        vec4 a = inA;
        vec4 b = inB;
        fxEncounterAdvance(a, b);
        outA = a;
        outB = b;
    }

    uniform samplerBuffer state0;
    #ifdef VERTEX_STAGE
    out vec2 fxCornerOut;
    out vec4 fxColourOut;
    void fxStarVertex(float dust) {
        int star = gl_VertexID / 6;
        FxStar s = fxEncounterSprite(texelFetch(state0, star * 2), texelFetch(state0, star * 2 + 1), gl_VertexID - star * 6, dust);
        gl_Position = s.clip;
        fxCornerOut = s.corner;
        fxColourOut = s.colour;
    }
    void fx_star_vertex() {
        fxStarVertex(0.0);
    }
    void fx_dust_vertex() {
        fxStarVertex(1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxCornerOut;
    in vec4 fxColourOut;
    out vec4 result;
    void fx_star_fragment() {
        float r2 = dot(fxCornerOut, fxCornerOut);
        if (r2 >= 1.0) {
            discard;
        }
        float core = exp(-r2 * 16.0);
        float halo = (1.0 - r2) * (1.0 - r2) * 0.08;
        result = vec4(fxColourOut.xyz * (core + halo), 0.0);
    }
    void fx_dust_fragment() {
        float r2 = dot(fxCornerOut, fxCornerOut);
        if (r2 >= 1.0) {
            discard;
        }
        float a = fxColourOut.w * (1.0 - r2) * (1.0 - r2);
        result = vec4(fxColourOut.xyz * a, a);
    }
    #endif
    """

    static let bloomBody = """
    float3 fxBright(float3 c, float threshold) {
        float m = max(max(c.x, c.y), c.z);
        return c * (max(m - threshold, 0.0) / max(m, 0.0001));
    }
    """

    static let bloomMetal = """
    fragment float4 fx_bloom_fragment(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant FxBlock &G [[buffer(3)]],
                                      texture2d<float> sceneColour [[texture(6)]]) {
        int2 p = int2(in.clip.xy);
        int2 top = int2(F.viewport.xy) - 1;
        float3 base = sceneColour.read(uint2(p)).xyz;
        float3 sum = float3(0.0, 0.0, 0.0);
        float weight = 0.0;
        for (int ring = 1; ring <= 3; ring++) {
            float radius = G.v[0].z * float(ring * ring);
            float w = 1.0 / float(ring);
            for (int k = 0; k < 8; k++) {
                float a = (float(k) + 0.5 * float(ring)) * (FX_PI / 4.0);
                int2 q = clamp(p + int2(int(cos(a) * radius), int(sin(a) * radius)), int2(0, 0), top);
                sum += fxBright(sceneColour.read(uint2(q)).xyz, G.v[0].x) * w;
                weight += w;
            }
        }
        return float4(base + sum * (G.v[0].y / weight), 1.0);
    }
    """

    static let bloomGLSL = """
    #ifdef FRAGMENT_STAGE
    uniform sampler2D featureColour;
    void fx_bloom_fragment() {
        ivec2 p = ivec2(gl_FragCoord.xy);
        ivec2 top = ivec2(F.viewport.xy) - 1;
        vec3 base = texelFetch(featureColour, p, 0).xyz;
        vec3 sum = vec3(0.0);
        float weight = 0.0;
        for (int ring = 1; ring <= 3; ring++) {
            float radius = FX0.v[0].z * float(ring * ring);
            float w = 1.0 / float(ring);
            for (int k = 0; k < 8; k++) {
                float a = (float(k) + 0.5 * float(ring)) * (FX_PI / 4.0);
                ivec2 q = clamp(p + ivec2(int(cos(a) * radius), int(sin(a) * radius)), ivec2(0, 0), top);
                sum += fxBright(texelFetch(featureColour, q, 0).xyz, FX0.v[0].x) * w;
                weight += w;
            }
        }
        result = vec4(base + sum * (FX0.v[0].y / weight), 1.0);
    }
    #endif
    """
}
