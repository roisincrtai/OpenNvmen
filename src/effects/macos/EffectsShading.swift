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
    float fxAuroraBell(float x) {
        return tanh(clamp(1.2 * x, -20.0, 20.0));
    }

    float fxAuroraAmount(float s0, float s1, float span, float width) {
        float change = s1 - s0;
        if (abs(change) < width * 0.02) {
            float m = (s0 + s1) * 0.5 / width;
            return span * exp(-m * m) / (width * 1.7725);
        }
        return 0.5 * (fxAuroraBell(s1 / width) - fxAuroraBell(s0 / width)) * span / change;
    }

    float fxAuroraAcross(AURORA_ARGS int i, float along, float time) {
        float k = float(i);
        float base = (k - (A.v[0].w - 1.0) * 0.5) * A.v[1].w;
        float waviness = A.v[2].z;
        float drift = A.v[3].y;
        return base + A.v[2].y * sin(along * waviness + time * drift * 1.4 + k * 1.7) + A.v[2].w * 0.4 * sin(along * waviness * 2.7 - time * drift * 2.3 + k * 2.3);
    }

    float2 fxAuroraFolded(AURORA_ARGS float2 place, float h, float time) {
        float fold = A.v[2].w;
        float t = time * A.v[3].y;
        float up = max(h, 0.0);
        float lift = A.v[8].y * fold * up;
        float2 u = place * A.v[3].x;
        float bx = fxNoise3(float3(u.x * 0.8 + 5.2, u.y * 0.8, t * 1.3 + up * 1.9));
        float by = fxNoise3(float3(u.x * 0.8 - 8.6, u.y * 0.8 + 3.3, t * 1.3 + up * 1.9 + 7.0));
        float2 q = place + float2(0.8 + 1.7 * bx, 1.2 * by - 0.5) * lift;
        u = q * A.v[3].x;
        float x = fxNoise3(float3(u.x + t * 0.5, u.y, t));
        float y = fxNoise3(float3(u.x + 19.3 + t * 0.5, u.y - 7.7, t + 4.1));
        float z = fxNoise3(float3(u.x * 2.7 + x * 1.4 - t * 0.9, u.y * 2.7 + y * 1.4, t * 1.9 + 11.0));
        return q + float2(x * 1.6 + z * 0.5, y * 1.6 - z * 0.55) * fold;
    }

    float3 fxAuroraColour(AURORA_ARGS float h, float tall, float power) {
        float up = max(h, 0.0);
        float green = smoothstep(-0.004, 0.05, h) * exp(-up * A.v[4].x / tall);
        float red = smoothstep(0.12, 0.5, h) * (1.0 - smoothstep(0.6, 1.0, h)) * 0.045 * tall;
        float violet = smoothstep(-0.012, 0.006, h) * exp(-up / 0.022) * 0.55 * power;
        return A.v[5].xyz * green + A.v[6].xyz * red + A.v[7].xyz * (violet + green * h * 0.9);
    }

    float2 fxAuroraGlow(AURORA_ARGS int i, float along, float time) {
        float k = float(i);
        float run = time * 5200.0 * (i == 0 || i == 2 ? 1.0 : -0.7);
        float fine = 0.5 + 0.5 * fxNoise3(float3((along + run) * A.v[3].z, time * A.v[3].w, k * 3.7));
        float broad = 0.5 + 0.5 * fxNoise3(float3((along + run * 1.6) * A.v[3].z * 0.21, time * A.v[3].w * 0.5, k * 3.7 + 9.1));
        float region = 0.5 + 0.5 * fxNoise3(float3((along - run * 2.4) / 170000.0 + k * 2.9, time * 0.09, k * 7.3));
        float activity = 0.12 + 1.2 * smoothstep(0.32, 0.72, region);
        float rays = 0.42 + 0.95 * fine * fine * (0.35 + broad) + 0.35 * broad;
        float surge = 1.0 + A.v[4].z * sin(time * 1.3 - along / 42000.0 + k * 0.9);
        float reach = A.v[1].z;
        float ends = 1.0 - smoothstep(reach * 0.45, reach, abs(along));
        return float2(rays * activity * surge * ends * A.v[4].y, 0.45 + 1.5 * broad * (0.4 + 0.6 * fine));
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
        float width = A.v[2].x;
        float haze = A.v[8].x;
        float3 total = float3(0.0, 0.0, 0.0);
        float4 before = float4(0.0, 0.0, 0.0, 0.0);
        float beforeT = t0;
        float beforeX = 0.0;
        for (int s = 0; s <= steps; s++) {
            float u = float(s) / float(steps);
            float t = t0 + (t1 - t0) * u * (0.35 + 0.65 * u);
            float2 q = origin.xz + direction.xz * t - A.v[0].xy;
            float2 w = fxAuroraFolded(A_PASS float2(dot(q, alongAxis), dot(q, acrossAxis)), (origin.y + direction.y * t - bottom) / max(top - bottom, 1.0), time);
            for (int i = 0; i < curtains; i++) {
                float side = w.y - fxAuroraAcross(A_PASS i, w.x, time);
                if (s > 0) {
                    float core = fxAuroraAmount(before[i], side, t - beforeT, width);
                    float soft = fxAuroraAmount(before[i], side, t - beforeT, haze);
                    if (core + soft > 0.004) {
                        float span = t - beforeT;
                        float change = side - before[i];
                        float chord = change / span;
                        float cut = abs(change) > width * 0.02 ? clamp(-before[i] / change, -1.0, 2.0) : 0.5;
                        float along = beforeX + (w.x - beforeX) * cut;
                        if (core > 0.004 && abs(change) > width * 0.02) {
                            float slope = chord;
                            float last = 0.0;
                            float lastCut = cut;
                            for (int k = 0; k < 3; k++) {
                                float2 r = origin.xz + direction.xz * (beforeT + span * cut) - A.v[0].xy;
                                float2 bent = fxAuroraFolded(A_PASS float2(dot(r, alongAxis), dot(r, acrossAxis)), (origin.y + direction.y * (beforeT + span * cut) - bottom) / max(top - bottom, 1.0), time);
                                float here = bent.y - fxAuroraAcross(A_PASS i, bent.x, time);
                                if (k > 0 && abs(cut - lastCut) > 0.0001) {
                                    slope = chord * clamp((here - last) / ((cut - lastCut) * change), 0.4, 2.5);
                                }
                                along = bent.x;
                                last = here;
                                lastCut = cut;
                                if (k < 2) {
                                    cut = clamp(cut - here / (slope * span), -1.0, 2.0);
                                }
                            }
                            core = 0.5 * abs(fxAuroraBell(side / width) - fxAuroraBell(before[i] / width)) / abs(slope);
                        }
                        float2 g = fxAuroraGlow(A_PASS i, along, time);
                        float h = (origin.y + direction.y * (beforeT + span * cut) - bottom) / max(top - bottom, 1.0);
                        total += fxAuroraColour(A_PASS h, g.y, g.x) * (g.x * (min(core, 5.0) + soft * 0.28));
                    }
                }
                before[i] = side;
            }
            beforeT = t;
            beforeX = w.x;
        }
        return total * smoothstep(0.0, 0.16, direction.y);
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
        ([metalPrelude, "#define FRAME_PASS F,\n#define ENC_ARGS constant float4 *P,\n#define ENC_PASS P,\n#define ENC(i) P[i]", EffectsShading.common] + parts).joined(separator: "\n")
    }

    static func glslEncounter(_ parts: String...) -> String {
        let head = """
        #define uint3 uvec3
        #define int3 ivec3
        #define ENC_ARGS
        #define ENC_PASS
        layout(std140) uniform FeatureBlock0 { vec4 v[\(encounterRows)]; } FXE;
        #define FRAME_PASS
        #define atan2 atan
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

    fragment float4 fx_aurora_fragment(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant FxBlock &A [[buffer(3)]]) {
        return float4(fxAurora(A, F.eye.xyz, viewRay(F, in.ndc), F.eye.w), 1.0);
    }

    fragment float4 fx_aurora_over(FxScreen in [[stage_in]], texture2d<float> small [[texture(7)]]) {
        constexpr sampler even(filter::linear, address::clamp_to_edge);
        float2 at = float2(in.ndc.x * 0.5 + 0.5, 0.5 - in.ndc.y * 0.5);
        float2 texel = 0.5 / float2(float(small.get_width()), float(small.get_height()));
        float3 c = small.sample(even, at + texel).rgb + small.sample(even, at - texel).rgb;
        c += small.sample(even, at + float2(texel.x, -texel.y)).rgb + small.sample(even, at + float2(-texel.x, texel.y)).rgb;
        return float4(c * 0.25, 0.0);
    }
    """

    static let skyGLSL = """
    #ifdef FRAGMENT_STAGE
    uniform sampler2D featureTexture0;

    void fx_aurora_fragment() {
        result = vec4(fxAurora(F.eye.xyz, viewRay(fxNdc), F.eye.w), 1.0);
    }

    void fx_aurora_over() {
        vec2 at = fxNdc * 0.5 + 0.5;
        vec2 texel = 0.5 / vec2(textureSize(featureTexture0, 0));
        vec3 c = texture(featureTexture0, at + texel).rgb + texture(featureTexture0, at - texel).rgb;
        c += texture(featureTexture0, at + vec2(texel.x, -texel.y)).rgb + texture(featureTexture0, at + vec2(-texel.x, texel.y)).rgb;
        result = vec4(c * 0.25, 0.0);
    }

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
        constexpr sampler smooth(filter::linear, mip_filter::linear, address::clamp_to_edge);
        float2 at = in.clip.xy * F.viewport.zw;
        float3 base = sceneColour.read(uint2(in.clip.xy)).xyz;
        float3 sum = float3(0.0, 0.0, 0.0);
        float weight = 0.0;
        for (int ring = 0; ring <= 4; ring++) {
            float radius = G.v[0].z * 0.62 * exp2(float(ring));
            float lod = max(log2(max(radius, 1.0)) + 0.35, 0.0);
            float w = ring == 0 ? 1.0 : 1.35 / float(ring + 1);
            for (int k = 0; k < 8; k++) {
                float a = (float(k) + 0.5 * float(ring)) * (FX_PI / 4.0);
                float2 q = at + float2(cos(a), sin(a)) * radius * F.viewport.zw;
                sum += fxBright(sceneColour.sample(smooth, q, level(lod)).xyz, G.v[0].x) * w;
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
        vec2 at = gl_FragCoord.xy * F.viewport.zw;
        vec3 base = texelFetch(featureColour, ivec2(gl_FragCoord.xy), 0).xyz;
        vec3 sum = vec3(0.0, 0.0, 0.0);
        float weight = 0.0;
        for (int ring = 0; ring <= 4; ring++) {
            float radius = FX0.v[0].z * 0.62 * exp2(float(ring));
            float lod = max(log2(max(radius, 1.0)) + 0.35, 0.0);
            float w = ring == 0 ? 1.0 : 1.35 / float(ring + 1);
            for (int k = 0; k < 8; k++) {
                float a = (float(k) + 0.5 * float(ring)) * (FX_PI / 4.0);
                vec2 q = at + vec2(cos(a), sin(a)) * radius * F.viewport.zw;
                sum += fxBright(textureLod(featureColour, q, lod).xyz, FX0.v[0].x) * w;
                weight += w;
            }
        }
        result = vec4(base + sum * (FX0.v[0].y / weight), 1.0);
    }
    #endif
    """
}

extension EffectsShading {
    static let systemRows = 96

    static func metalSystems() -> String {
        let head = """
        #define SYS_ARGS constant float4 *P,
        #define SYS_PASS P,
        #define SYS(i) P[i]
        #define FX_BUFS const device float4 *S0, const device float4 *R1, const device float4 *R2, const device float4 *R3,
        #define FX_BUFS_PASS S0, R1, R2, R3,
        #define FX_S0(i) S0[i]
        #define FX_R1(i) R1[i]
        #define FX_R2(i) R2[i]
        #define FX_R3(i) R3[i]
        #define FX_DEPTH_ARGS depth2d<float> sceneDepth,
        #define FX_DEPTH_PASS sceneDepth,
        #define FX_DEPTH_AT(px) sceneDepth.read(uint2(px))
        #define FX_OUTP thread FxP &
        #define FX_DEPTH_NDC(d) (d)
        #define thread_float4 thread float4 &
        """
        return [head, common, depthBody, systems, surface, systemsMetal, surfaceMetal].joined(separator: "\n")
    }

    static func glslSystems() -> String {
        let head = """
        #define uint3 uvec3
        #define int3 ivec3
        layout(std140) uniform FeatureBlock0 { vec4 v[\(systemRows)]; } FXS;
        #define SYS_ARGS
        #define SYS_PASS
        #define SYS(i) FXS.v[i]
        uniform samplerBuffer state0;
        uniform samplerBuffer state1;
        uniform samplerBuffer state2;
        uniform samplerBuffer state3;
        uniform sampler2D featureDepth;
        #define FX_BUFS
        #define FX_BUFS_PASS
        #define FX_S0(i) texelFetch(state0, int(i))
        #define FX_R1(i) texelFetch(state1, int(i))
        #define FX_R2(i) texelFetch(state2, int(i))
        #define FX_R3(i) texelFetch(state3, int(i))
        #define FX_DEPTH_ARGS
        #define FX_DEPTH_PASS
        #define FX_DEPTH_AT(px) texelFetch(featureDepth, ivec2(px), 0).x
        #define FX_OUTP inout FxP
        #define FX_DEPTH_NDC(d) ((d) * 2.0 - 1.0)
        #define thread_float4 inout vec4
        """
        return [head, common, depthBody, systems, surface, systemsGLSL, surfaceGLSL].joined(separator: "\n")
    }

    static let systems = """
    struct FxP {
        float4 a;
        float4 b;
        float4 c;
        float4 d;
    };

    FxP fxDeadItem() {
        FxP q;
        q.a = float4(0.0, 0.0, 0.0, -1.0);
        q.b = float4(0.0, 0.0, 0.0, 0.0);
        q.c = float4(0.0, 0.0, 0.0, 1.0);
        q.d = float4(-1.0, -1.0, 0.0, 0.0);
        return q;
    }

    FxP fxLoadS0(FX_BUFS int i) {
        FxP q;
        q.a = FX_S0(i * 4);
        q.b = FX_S0(i * 4 + 1);
        q.c = FX_S0(i * 4 + 2);
        q.d = FX_S0(i * 4 + 3);
        return q;
    }

    FxP fxLoadR1(FX_BUFS int i) {
        FxP q;
        q.a = FX_R1(i * 4);
        q.b = FX_R1(i * 4 + 1);
        q.c = FX_R1(i * 4 + 2);
        q.d = FX_R1(i * 4 + 3);
        return q;
    }

    float fxSysEdge(float a, float b, float x) {
        float t = clamp((x - a) / max(b - a, 0.000001), 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
    }

    float fxLargest(float3 v) {
        return max(v.x, max(v.y, v.z));
    }

    float fxSmallest(float3 v) {
        return min(v.x, min(v.y, v.z));
    }

    float fxBoxDistance(float3 p, float3 centre, float3 ext) {
        float3 q = abs(p - centre) - ext;
        return length(max(q, float3(0.0, 0.0, 0.0))) + min(fxLargest(q), 0.0);
    }

    float3 fxBoxNormal(float3 p, float3 centre, float3 ext) {
        float3 rel = p - centre;
        float3 q = abs(rel) - ext;
        float3 sgn = float3(rel.x < 0.0 ? -1.0 : 1.0, rel.y < 0.0 ? -1.0 : 1.0, rel.z < 0.0 ? -1.0 : 1.0);
        if (fxLargest(q) > 0.0) {
            float3 o = max(q, float3(0.0, 0.0, 0.0)) * sgn;
            float l = length(o);
            return l > 1.0e-9 ? o / l : float3(0.0, 1.0, 0.0);
        }
        if (q.x >= q.y && q.x >= q.z) {
            return float3(sgn.x, 0.0, 0.0);
        }
        if (q.y >= q.z) {
            return float3(0.0, sgn.y, 0.0);
        }
        return float3(0.0, 0.0, sgn.z);
    }

    float3 fxSysShape(SYS_ARGS float r3, float r4, float r5) {
        int shape = int(SYS(0).w + 0.5);
        float3 extent = SYS(1).xyz;
        if (shape == 1) {
            float c = 1.0 - r3 * 2.0;
            float s = sqrt(max(1.0 - c * c, 0.0));
            float phi = 2.0 * FX_PI * r4;
            return extent * float3(s * cos(phi), s * sin(phi), c) * pow(max(r5, 1.0e-9), 1.0 / 3.0);
        }
        if (shape == 2) {
            float radius = extent.x * sqrt(r3);
            float angle = 2.0 * FX_PI * r4;
            return float3(radius * cos(angle), extent.y * (2.0 * r5 - 1.0), radius * sin(angle));
        }
        if (shape == 3) {
            return extent * float3(2.0 * r3 - 1.0, 2.0 * r4 - 1.0, 2.0 * r5 - 1.0);
        }
        if (shape == 4) {
            return extent * r3;
        }
        return float3(0.0, 0.0, 0.0);
    }

    FxP fxSysBorn(SYS_ARGS uint slot, uint cycle, float frac, float dt, float3 base, float3 axis, float3 inherited) {
        uint seed = uint(SYS(11).x);
        float3 at = base + fxSysShape(SYS_PASS fxRandom(seed, slot, cycle, 3u), fxRandom(seed, slot, cycle, 4u), fxRandom(seed, slot, cycle, 5u));
        float3 heading = fxCone(axis, SYS(2).w, fxRandom(seed, slot, cycle, 6u), fxRandom(seed, slot, cycle, 7u), SYS(15).w);
        float speed = SYS(8).x * (1.0 + SYS(8).y * (2.0 * fxRandom(seed, slot, cycle, 8u) - 1.0));
        float3 v = heading * speed + inherited;
        float life = SYS(7).x * (1.0 - SYS(7).y * fxRandom(seed, slot, cycle, 2u));
        float age = (1.0 - frac) * dt;
        float3 g = SYS(3).xyz;
        float turn = fxRandom(seed, slot, cycle, 11u) < 0.5 ? -1.0 : 1.0;
        float spin = SYS(26).y * (1.0 + SYS(26).z * (2.0 * fxRandom(seed, slot, cycle, 10u) - 1.0)) * turn;
        FxP q;
        q.a = float4(at + v * age + g * (0.5 * age * age), age);
        q.b = float4(v + g * age, life);
        q.c = float4(SYS(26).x * (2.0 * fxRandom(seed, slot, cycle, 9u) - 1.0), spin, float((slot ^ (cycle * 2654435761u)) & 0xFFFFFFu),
                     1.0 + SYS(9).z * (2.0 * fxRandom(seed, slot, cycle, 15u) - 1.0));
        q.d = float4(-1.0, -1.0, 0.0, 0.0);
        return q;
    }

    float3 fxCurl(float3 p) {
        float e = 0.05;
        float3 b = float3(31.4, 17.3, 47.9);
        float3 c = float3(-21.7, 53.1, -11.3);
        float3 dx = float3(e, 0.0, 0.0);
        float3 dy = float3(0.0, e, 0.0);
        float3 dz = float3(0.0, 0.0, e);
        float dzdy = fxNoise3(p + dy + c) - fxNoise3(p - dy + c);
        float dydz = fxNoise3(p + dz + b) - fxNoise3(p - dz + b);
        float dxdz = fxNoise3(p + dz) - fxNoise3(p - dz);
        float dzdx = fxNoise3(p + dx + c) - fxNoise3(p - dx + c);
        float dydx = fxNoise3(p + dx + b) - fxNoise3(p - dx + b);
        float dxdy = fxNoise3(p + dy) - fxNoise3(p - dy);
        return float3(dzdy - dydz, dxdz - dzdx, dydx - dxdy) * (1.0 / (2.0 * e));
    }

    float3 fxSysField(SYS_ARGS int i, float3 p, float3 v, float time) {
        float4 r0 = SYS(32 + i * 4);
        float4 r1 = SYS(33 + i * 4);
        float4 r2 = SYS(34 + i * 4);
        float3 extent = SYS(35 + i * 4).xyz;
        int kind = int(r0.w + 0.5);
        float radius = r2.x;
        bool bounded = radius < 1.0e8;
        float strength = r1.w;
        float3 axis = r1.xyz;
        float3 none = float3(0.0, 0.0, 0.0);
        if (kind == 0) {
            float3 d = r0.xyz - p;
            float rr = dot(d, d);
            float r = sqrt(rr);
            if (bounded && r > radius) {
                return none;
            }
            float fade = bounded ? 1.0 - fxSysEdge(0.8 * radius, radius, r) : 1.0;
            float3 dir = r > 0.000001 ? d / r : none;
            return dir * (strength * fade / pow(max(rr + r2.z * r2.z, 1.0e-12), r2.y * 0.5));
        }
        if (kind == 1) {
            float3 rel = p - r0.xyz;
            float3 radial = rel - axis * dot(rel, axis);
            float r = length(radial);
            if (bounded && r > radius) {
                return none;
            }
            float fade = bounded ? 1.0 - fxSysEdge(0.8 * radius, radius, r) : 1.0;
            float3 o = axis * r2.w;
            if (r > 0.000001) {
                float3 outward = radial / r;
                o += cross(axis, outward) * strength - outward * (strength * r2.z);
            }
            return o * fade;
        }
        if (kind == 2 || kind == 3) {
            float m = fxSmallest(extent - abs(p - r0.xyz));
            if (m < 0.0) {
                return none;
            }
            float fade = bounded ? clamp(m / max(radius, 0.001), 0.0, 1.0) : 1.0;
            if (kind == 2) {
                return fxCurl(p * r2.z + float3(0.0, time * r2.w, 0.0)) * (strength * fade);
            }
            return (axis * strength - v) * (r2.z * fade);
        }
        if (kind == 4) {
            float r = length(p - r0.xyz);
            if (bounded && r > radius) {
                return none;
            }
            float fade = bounded ? 1.0 - fxSysEdge(0.8 * radius, radius, r) : 1.0;
            return v * (-strength * fade);
        }
        return none;
    }

    float3 fxSysAccel(SYS_ARGS float3 p, float3 v, float time) {
        float3 a = SYS(3).xyz;
        int fields = int(SYS(28).z + 0.5);
        for (int i = 0; i < 6; i++) {
            if (i < fields) {
                a += fxSysField(SYS_PASS i, p, v, time);
            }
        }
        if (SYS(4).w > 0.0) {
            a += fxCurl(p * SYS(8).z + float3(0.0, time * 0.3, 0.0)) * SYS(4).w;
        }
        return a;
    }

    void fxSysIntegrate(SYS_ARGS FX_OUTP q, float3 acc, float dt) {
        float3 v = q.b.xyz + acc * dt;
        float3 wind = SYS(4).xyz;
        float drag = SYS(3).w;
        if (drag > 0.0) {
            v = wind + (v - wind) * exp(-drag * dt);
        }
        q.b = float4(v, q.b.w);
        q.a = float4(q.a.xyz + v * dt, q.a.w);
    }

    bool fxSysRespond(SYS_ARGS FX_OUTP q, float depth, float3 n, float tick) {
        if (depth >= 0.0) {
            return false;
        }
        float3 p = q.a.xyz - n * depth;
        float3 v = q.b.xyz;
        float vn = dot(v, n);
        if (vn < 0.0) {
            float3 tangent = v - n * vn;
            float slip = max(1.0 - SYS(27).y, 0.0);
            v = tangent * slip - n * (vn * SYS(27).x);
        }
        uint seed = uint(SYS(11).x);
        if (SYS(27).z > 0.0 && fxRandom(seed, uint(q.c.z), uint(tick), 21u) < SYS(27).z) {
            v = float3(0.0, 0.0, 0.0);
            q.d.z = 1.0;
        }
        q.a = float4(p, q.a.w);
        q.b = float4(v, q.b.w);
        q.d.y = tick;
        if (SYS(27).w > 0.5) {
            q.a.w = -1.0;
            q.d.x = tick;
        }
        return true;
    }

    float fxGridAt(SYS_ARGS FX_BUFS int x, int y, int z) {
        int n = int(SYS(30).y + 0.5);
        int cx = clamp(x, 0, n - 1);
        int cy = clamp(y, 0, n - 1);
        int cz = clamp(z, 0, n - 1);
        return FX_R3((cz * n + cy) * n + cx).x;
    }

    float fxGridDistance(SYS_ARGS FX_BUFS float3 p) {
        int n = int(SYS(30).y + 0.5);
        float voxel = SYS(30).z;
        float3 g = (p - SYS(31).xyz) / voxel;
        float top = float(n - 1);
        float3 c = clamp(g, float3(0.0, 0.0, 0.0), float3(top, top, top));
        float3 outside = g - c;
        int x = min(int(c.x), n - 2);
        int y = min(int(c.y), n - 2);
        int z = min(int(c.z), n - 2);
        float u = c.x - float(x);
        float v = c.y - float(y);
        float w = c.z - float(z);
        float a0 = mix(fxGridAt(SYS_PASS FX_BUFS_PASS x, y, z), fxGridAt(SYS_PASS FX_BUFS_PASS x + 1, y, z), u);
        float a1 = mix(fxGridAt(SYS_PASS FX_BUFS_PASS x, y + 1, z), fxGridAt(SYS_PASS FX_BUFS_PASS x + 1, y + 1, z), u);
        float b0 = mix(fxGridAt(SYS_PASS FX_BUFS_PASS x, y, z + 1), fxGridAt(SYS_PASS FX_BUFS_PASS x + 1, y, z + 1), u);
        float b1 = mix(fxGridAt(SYS_PASS FX_BUFS_PASS x, y + 1, z + 1), fxGridAt(SYS_PASS FX_BUFS_PASS x + 1, y + 1, z + 1), u);
        return mix(mix(a0, a1, v), mix(b0, b1, v), w) + length(outside) * voxel;
    }

    float3 fxGridGradient(SYS_ARGS FX_BUFS float3 p) {
        float e = SYS(30).z * 0.5;
        float3 dx = float3(e, 0.0, 0.0);
        float3 dy = float3(0.0, e, 0.0);
        float3 dz = float3(0.0, 0.0, e);
        return float3(fxGridDistance(SYS_PASS FX_BUFS_PASS p + dx) - fxGridDistance(SYS_PASS FX_BUFS_PASS p - dx),
                      fxGridDistance(SYS_PASS FX_BUFS_PASS p + dy) - fxGridDistance(SYS_PASS FX_BUFS_PASS p - dy),
                      fxGridDistance(SYS_PASS FX_BUFS_PASS p + dz) - fxGridDistance(SYS_PASS FX_BUFS_PASS p - dz)) * (1.0 / (2.0 * e));
    }

    float3 fxDepthDirection(FRAME_ARGS float2 pixel) {
        float2 ndc = float2(pixel.x * F.viewport.z * 2.0 - 1.0, 1.0 - pixel.y * F.viewport.w * 2.0);
        return viewRay(F_PASS ndc);
    }

    float3 fxDepthPoint(FRAME_ARGS FX_DEPTH_ARGS float2 pixel, thread_float4 valid) {
        float depth = FX_DEPTH_AT(pixel);
        float3 dir = fxDepthDirection(F_PASS pixel + float2(0.5, 0.5));
        valid = float4(depth < 1.0 ? 1.0 : 0.0, 0.0, 0.0, 0.0);
        return F.eye.xyz + dir * fxSceneDistance(F_PASS dir, depth);
    }

    void fxSysDepthCollide(FRAME_ARGS SYS_ARGS FX_DEPTH_ARGS FX_OUTP q, float tick) {
        float3 p = q.a.xyz;
        float4 clip = F.viewProjection * float4(p, 1.0);
        if (clip.w <= 0.0001) {
            return;
        }
        float3 ndc = clip.xyz / clip.w;
        if (abs(ndc.x) >= 1.0 || abs(ndc.y) >= 1.0) {
            return;
        }
        float2 pixel = floor(float2((ndc.x + 1.0) * 0.5 * F.viewport.x, (1.0 - ndc.y * F.tone.z) * 0.5 * F.viewport.y));
        pixel = clamp(pixel, float2(1.0, 1.0), F.viewport.xy - float2(2.0, 2.0));
        float depth = FX_DEPTH_AT(pixel);
        if (depth >= 1.0) {
            return;
        }
        float3 to = p - F.eye.xyz;
        float dist = length(to);
        if (dist < 0.000001) {
            return;
        }
        float3 dir = to / dist;
        float hit = fxSceneDistance(F_PASS dir, depth);
        float thickness = SYS(28).y;
        if (!(dist > hit && dist < hit + thickness)) {
            return;
        }
        float3 surface = F.eye.xyz + dir * hit;
        float4 okCentre = float4(0.0, 0.0, 0.0, 0.0);
        float4 okX = float4(0.0, 0.0, 0.0, 0.0);
        float4 okY = float4(0.0, 0.0, 0.0, 0.0);
        float3 s0 = fxDepthPoint(F_PASS FX_DEPTH_PASS pixel, okCentre);
        float3 sx = fxDepthPoint(F_PASS FX_DEPTH_PASS pixel + float2(1.0, 0.0), okX);
        float3 sy = fxDepthPoint(F_PASS FX_DEPTH_PASS pixel + float2(0.0, 1.0), okY);
        float3 n = -dir;
        float3 ex = sx - s0;
        float3 ey = sy - s0;
        if (okX.x > 0.5 && okY.x > 0.5 && length(ex) < thickness && length(ey) < thickness) {
            float3 c = cross(ex, ey);
            if (length(c) > 1.0e-12) {
                n = normalize(c);
            }
        }
        if (dot(n, F.eye.xyz - surface) < 0.0) {
            n = -n;
        }
        fxSysRespond(SYS_PASS q, dot(p - surface, n) - SYS(30).w, n, tick);
    }

    void fxSysCollide(SYS_ARGS FX_BUFS FX_OUTP q, float tick) {
        float radius = SYS(30).w;
        int colliders = int(SYS(28).w + 0.5);
        for (int i = 0; i < 8; i++) {
            if (i >= colliders || q.a.w < 0.0) {
                continue;
            }
            float4 r0 = SYS(56 + i * 2);
            float4 r1 = SYS(57 + i * 2);
            int kind = int(r0.w + 0.5);
            float3 p = q.a.xyz;
            float depth = 1.0;
            float3 n = float3(0.0, 1.0, 0.0);
            if (kind == 0) {
                n = r1.xyz;
                depth = dot(p - r0.xyz, n) - radius;
            } else if (kind == 1 || kind == 3) {
                float3 d = p - r0.xyz;
                float l = length(d);
                float3 away = l > 1.0e-9 ? d / l : float3(0.0, 1.0, 0.0);
                if (kind == 1) {
                    depth = l - r1.w - radius;
                    n = away;
                } else {
                    depth = r1.w - l - radius;
                    n = -away;
                }
            } else if (kind == 2) {
                depth = fxBoxDistance(p, r0.xyz, r1.xyz) - radius;
                n = fxBoxNormal(p, r0.xyz, r1.xyz);
            } else if (kind == 4) {
                depth = -fxBoxDistance(p, r0.xyz, r1.xyz) - radius;
                n = -fxBoxNormal(p, r0.xyz, r1.xyz);
            }
            fxSysRespond(SYS_PASS q, depth, n, tick);
        }
        if (q.a.w >= 0.0 && q.a.y < SYS(10).w + radius) {
            fxSysRespond(SYS_PASS q, q.a.y - SYS(10).w - radius, float3(0.0, 1.0, 0.0), tick);
        }
        if (q.a.w >= 0.0 && SYS(30).x > 0.5) {
            float d = fxGridDistance(SYS_PASS FX_BUFS_PASS q.a.xyz) - radius;
            if (d < 0.0) {
                float3 g = fxGridGradient(SYS_PASS FX_BUFS_PASS q.a.xyz);
                float l = length(g);
                fxSysRespond(SYS_PASS q, d, l > 1.0e-9 ? g / l : float3(0.0, 1.0, 0.0), tick);
            }
        }
    }

    void fxSysCollideAll(FRAME_ARGS SYS_ARGS FX_BUFS FX_DEPTH_ARGS FX_OUTP q, float tick) {
        fxSysCollide(SYS_PASS FX_BUFS_PASS q, tick);
        if (q.a.w >= 0.0 && SYS(28).x > 0.5) {
            fxSysDepthCollide(F_PASS SYS_PASS FX_DEPTH_PASS q, tick);
        }
    }

    FxP fxSysUpdate(FRAME_ARGS SYS_ARGS FX_BUFS FX_DEPTH_ARGS int i, FxP q) {
        int capacity = int(SYS(16).x + 0.5);
        int first = int(SYS(16).y + 0.5);
        int count = int(SYS(16).z + 0.5);
        float dt = SYS(16).w;
        float time = SYS(17).x;
        float tick = SYS(17).y;
        int mode = int(SYS(17).z + 0.5);
        bool predict = mode == 1;
        bool move = mode == 0 || mode == 1;
        int trigger = int(SYS(29).x + 0.5);
        bool child = trigger != 0 && SYS(85).z > 0.5;
        uint seed = uint(SYS(11).x);
        bool spawned = false;
        if (child) {
            int per = max(int(SYS(29).y + 0.5), 1);
            int parent = i / per;
            if (parent < int(SYS(85).w + 0.5)) {
                FxP from = fxLoadR1(FX_BUFS_PASS parent);
                float event = trigger == 1 ? from.d.x : from.d.y;
                if (event == tick) {
                    float frac = fxRandom(seed, uint(i), uint(tick), 17u);
                    float3 pv = from.b.xyz;
                    float3 axis = SYS(29).w > 0.5 && length(pv) > 0.0001 ? normalize(pv) : SYS(2).xyz;
                    q = fxSysBorn(SYS_PASS uint(i), uint(tick), frac, dt, from.a.xyz, axis, pv * SYS(29).z);
                    spawned = true;
                }
            }
        } else if (count > 0) {
            int offset = i - first + (i < first ? capacity : 0);
            if (offset < count) {
                float frac = (float(offset) + 0.5) / float(count);
                float3 base = SYS(18).xyz + (SYS(0).xyz - SYS(18).xyz) * frac;
                q = fxSysBorn(SYS_PASS uint(SYS(18).w) + uint(offset), 0u, frac, dt, base, SYS(2).xyz, float3(0.0, 0.0, 0.0));
                spawned = true;
            }
        }
        if (spawned) {
            if (predict) {
                q.c = float4(q.a.xyz, q.c.w);
            }
            if (move) {
                fxSysCollideAll(F_PASS SYS_PASS FX_BUFS_PASS FX_DEPTH_PASS q, tick);
            }
            return q;
        }
        if (q.a.w < 0.0) {
            return q;
        }
        float age = q.a.w + dt;
        if (age >= q.b.w) {
            q.a.w = -1.0;
            q.d.x = tick;
            return q;
        }
        q.a.w = age;
        if (!move) {
            return q;
        }
        if (!predict && q.d.z > 0.5) {
            return q;
        }
        float3 acc = fxSysAccel(SYS_PASS q.a.xyz, q.b.xyz, time);
        if (predict) {
            q.c = float4(q.a.xyz, q.c.w);
        }
        fxSysIntegrate(SYS_PASS q, acc, dt);
        if (!predict) {
            q.c.x += q.c.y * dt;
        }
        fxSysCollideAll(F_PASS SYS_PASS FX_BUFS_PASS FX_DEPTH_PASS q, tick);
        return q;
    }

    int3 fxSysCell(SYS_ARGS float3 p) {
        float size = SYS(85).x;
        return int3(int(floor(p.x / size)), int(floor(p.y / size)), int(floor(p.z / size)));
    }

    uint fxSysHashCell(int x, int y, int z, int table) {
        uint h = (uint(x) * 73856093u) ^ (uint(y) * 19349663u) ^ (uint(z) * 83492791u);
        return fxMix(h) & uint(table - 1);
    }

    uint fxSysHash(SYS_ARGS float3 p) {
        int3 c = fxSysCell(SYS_PASS p);
        return fxSysHashCell(c.x, c.y, c.z, int(SYS(85).y + 0.5));
    }

    float4 fxSysCellKey(SYS_ARGS FX_BUFS int i) {
        int capacity = int(SYS(16).x + 0.5);
        float table = SYS(85).y;
        if (i >= capacity) {
            return float4(table, float(i), 0.0, 0.0);
        }
        float4 a = FX_R1(i * 4);
        if (a.w < 0.0) {
            return float4(table, float(i), 0.0, 0.0);
        }
        return float4(float(fxSysHash(SYS_PASS a.xyz)), float(i), 0.0, 0.0);
    }

    float4 fxSysDepthKey(FRAME_ARGS SYS_ARGS FX_BUFS int i) {
        int capacity = int(SYS(16).x + 0.5);
        if (i >= capacity) {
            return float4(3.0e38, float(i), 0.0, 0.0);
        }
        float4 a = FX_R1(i * 4);
        if (a.w < 0.0) {
            return float4(3.0e38, float(i), 0.0, 0.0);
        }
        float3 d = a.xyz - F.eye.xyz;
        return float4(-dot(d, d), float(i), 0.0, 0.0);
    }

    bool fxKeyLess(float4 a, float4 b) {
        return a.x < b.x || (a.x == b.x && a.y < b.y);
    }

    float4 fxSysSort(SYS_ARGS FX_BUFS int i) {
        int j = int(SYS(86).x + 0.5);
        int k = int(SYS(86).y + 0.5);
        int l = i ^ j;
        float4 mine = FX_R1(i);
        float4 other = FX_R1(l);
        bool up = (i & k) == 0;
        bool smaller = up == (i < l);
        bool otherSmaller = fxKeyLess(other, mine);
        return smaller == otherSmaller ? other : mine;
    }

    float4 fxSysCells(SYS_ARGS FX_BUFS int c) {
        int n = int(SYS(17).w + 0.5);
        float cell = float(c);
        int lo = 0;
        int hi = n;
        for (int s = 0; s < 32 && lo < hi; s++) {
            int mid = (lo + hi) / 2;
            if (FX_R1(mid).x < cell) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        int start = lo;
        hi = n;
        for (int s = 0; s < 32 && lo < hi; s++) {
            int mid = (lo + hi) / 2;
            if (FX_R1(mid).x <= cell) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        return float4(float(start), float(lo), 0.0, 0.0);
    }

    FxP fxSysGather(SYS_ARGS FX_BUFS int i) {
        int capacity = int(SYS(16).x + 0.5);
        int from = int(FX_R2(i).y + 0.5);
        if (from >= capacity) {
            return fxDeadItem();
        }
        return fxLoadR1(FX_BUFS_PASS from);
    }

    FxP fxSysCopy(SYS_ARGS FX_BUFS int i) {
        int capacity = int(SYS(16).x + 0.5);
        if (i >= capacity) {
            return fxDeadItem();
        }
        return fxLoadR1(FX_BUFS_PASS i);
    }

    float fxKernelDensity(float r, float h) {
        if (r >= h) {
            return 0.0;
        }
        float x = h * h - r * r;
        return 315.0 / (64.0 * FX_PI * pow(h, 9.0)) * x * x * x;
    }

    float fxKernelSlope(float r, float h) {
        if (r >= h) {
            return 0.0;
        }
        float x = h - r;
        return -45.0 / (FX_PI * pow(h, 6.0)) * x * x;
    }

    FxP fxSysLambda(SYS_ARGS FX_BUFS int i, FxP me) {
        if (me.a.w < 0.0) {
            return me;
        }
        float h = SYS(72).x;
        float rho0 = SYS(72).y;
        float m = SYS(73).x;
        float3 p = me.a.xyz;
        float rho = 0.0;
        float sum = 0.0;
        float3 gradI = float3(0.0, 0.0, 0.0);
        int3 base = fxSysCell(SYS_PASS p);
        int table = int(SYS(85).y + 0.5);
        uint seen[27];
        int seenCount = 0;
        for (int dz = -1; dz <= 1; dz++) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    uint cell = fxSysHashCell(base.x + dx, base.y + dy, base.z + dz, table);
                    bool repeat = false;
                    for (int k = 0; k < seenCount; k++) {
                        if (seen[k] == cell) {
                            repeat = true;
                        }
                    }
                    if (repeat) {
                        continue;
                    }
                    seen[seenCount] = cell;
                    seenCount++;
                    float4 range = FX_R2(int(cell));
                    for (int j = int(range.x); j < int(range.y); j++) {
                        float4 o = FX_S0(j * 4);
                        if (o.w < 0.0) {
                            continue;
                        }
                        float3 d = p - o.xyz;
                        float r = length(d);
                        if (r >= h) {
                            continue;
                        }
                        rho += m * fxKernelDensity(r, h);
                        if (r > 0.000001) {
                            float3 g = d * (fxKernelSlope(r, h) / r * (m / rho0));
                            gradI += g;
                            sum += dot(g, g);
                        }
                    }
                }
            }
        }
        float constraint = max(rho / rho0 - 1.0, 0.0);
        me.d.z = rho;
        me.d.w = -constraint / (sum + dot(gradI, gradI) + SYS(72).w);
        return me;
    }

    FxP fxSysDelta(SYS_ARGS FX_BUFS int i) {
        FxP me = fxLoadR1(FX_BUFS_PASS i);
        if (me.a.w < 0.0) {
            return me;
        }
        float h = SYS(72).x;
        float rho0 = SYS(72).y;
        float m = SYS(73).x;
        float tension = SYS(73).z;
        float wq = fxKernelDensity(0.2 * h, h);
        float push = 0.01 * h / ((m / rho0) * abs(fxKernelSlope(0.2 * h, h)));
        float3 p = me.a.xyz;
        float3 delta = float3(0.0, 0.0, 0.0);
        int3 base = fxSysCell(SYS_PASS p);
        int table = int(SYS(85).y + 0.5);
        uint seen[27];
        int seenCount = 0;
        for (int dz = -1; dz <= 1; dz++) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    uint cell = fxSysHashCell(base.x + dx, base.y + dy, base.z + dz, table);
                    bool repeat = false;
                    for (int k = 0; k < seenCount; k++) {
                        if (seen[k] == cell) {
                            repeat = true;
                        }
                    }
                    if (repeat) {
                        continue;
                    }
                    seen[seenCount] = cell;
                    seenCount++;
                    float4 range = FX_R2(int(cell));
                    for (int j = int(range.x); j < int(range.y); j++) {
                        float4 o = FX_R1(j * 4);
                        if (o.w < 0.0) {
                            continue;
                        }
                        float3 d = p - o.xyz;
                        float r = length(d);
                        if (r >= h || r < 0.000001) {
                            continue;
                        }
                        float ratio = fxKernelDensity(r, h) / wq;
                        float corr = -tension * push * ratio * ratio * ratio * ratio;
                        float lambdaJ = FX_R1(j * 4 + 3).w;
                        delta += d * ((me.d.w + lambdaJ + corr) * fxKernelSlope(r, h) / r);
                    }
                }
            }
        }
        me.a = float4(p + delta * (m / rho0), me.a.w);
        fxSysCollide(SYS_PASS FX_BUFS_PASS me, SYS(17).y);
        return me;
    }

    FxP fxSysFinal(SYS_ARGS FX_BUFS int i, FxP q) {
        if (q.a.w < 0.0) {
            return q;
        }
        float h = SYS(72).x;
        float m = SYS(73).x;
        float dt = SYS(16).w;
        float4 home = FX_R2(int(fxSysHash(SYS_PASS q.a.xyz)));
        int found = -1;
        for (int j = int(home.x); j < int(home.y); j++) {
            if (int(FX_R3(j).y + 0.5) == i) {
                found = j;
            }
        }
        if (found < 0) {
            return q;
        }
        float3 p = FX_R1(found * 4).xyz;
        float4 solvedD = FX_R1(found * 4 + 3);
        float3 v = (p - q.c.xyz) * (1.0 / dt);
        float3 blend = float3(0.0, 0.0, 0.0);
        int3 base = fxSysCell(SYS_PASS p);
        int table = int(SYS(85).y + 0.5);
        uint seen[27];
        int seenCount = 0;
        for (int dz = -1; dz <= 1; dz++) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    uint cell = fxSysHashCell(base.x + dx, base.y + dy, base.z + dz, table);
                    bool repeat = false;
                    for (int k = 0; k < seenCount; k++) {
                        if (seen[k] == cell) {
                            repeat = true;
                        }
                    }
                    if (repeat) {
                        continue;
                    }
                    seen[seenCount] = cell;
                    seenCount++;
                    float4 range = FX_R2(int(cell));
                    for (int j = int(range.x); j < int(range.y); j++) {
                        float4 o = FX_R1(j * 4);
                        if (o.w < 0.0 || j == found) {
                            continue;
                        }
                        float r = length(p - o.xyz);
                        if (r >= h) {
                            continue;
                        }
                        float4 oc = FX_R1(j * 4 + 2);
                        float4 od = FX_R1(j * 4 + 3);
                        float w = fxKernelDensity(r, h) * m / max(od.z, 0.001);
                        blend += ((o.xyz - oc.xyz) * (1.0 / dt) - v) * w;
                    }
                }
            }
        }
        v += blend * SYS(73).y;
        float speed = length(v);
        if (speed > SYS(73).w) {
            v = v * (SYS(73).w / speed);
        }
        q.a = float4(p, q.a.w);
        q.b = float4(v, q.b.w);
        q.d.z = solvedD.z;
        q.d.w = solvedD.w;
        return q;
    }

    FxP fxSysGravity(SYS_ARGS FX_BUFS int i, FxP q) {
        if (q.a.w < 0.0) {
            return q;
        }
        int capacity = int(SYS(16).x + 0.5);
        float dt = SYS(16).w;
        float eps2 = SYS(72).y * SYS(72).y;
        float gm = SYS(72).x * SYS(72).z;
        float3 p = FX_R1(i * 4).xyz;
        float3 acc = fxSysAccel(SYS_PASS p, q.b.xyz, SYS(17).x);
        for (int j = 0; j < capacity; j++) {
            if (j == i) {
                continue;
            }
            float4 o = FX_R1(j * 4);
            if (o.w < 0.0) {
                continue;
            }
            float3 d = o.xyz - p;
            float r2 = dot(d, d) + eps2;
            acc += d * (gm / (r2 * sqrt(r2)));
        }
        float3 v = q.b.xyz + acc * dt;
        q.b = float4(v, q.b.w);
        q.a = float4(p + v * dt, q.a.w);
        fxSysCollide(SYS_PASS FX_BUFS_PASS q, SYS(17).y);
        return q;
    }

    FxP fxSysFlock(SYS_ARGS FX_BUFS int i, FxP q) {
        if (q.a.w < 0.0) {
            return q;
        }
        float dt = SYS(16).w;
        float radius = SYS(72).x;
        float spacing = SYS(74).w;
        float3 p = q.a.xyz;
        float3 v = q.b.xyz;
        float3 apart = float3(0.0, 0.0, 0.0);
        float3 heading = float3(0.0, 0.0, 0.0);
        float3 centre = float3(0.0, 0.0, 0.0);
        int count = 0;
        int3 base = fxSysCell(SYS_PASS p);
        int table = int(SYS(85).y + 0.5);
        uint seen[27];
        int seenCount = 0;
        for (int dz = -1; dz <= 1; dz++) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    uint cell = fxSysHashCell(base.x + dx, base.y + dy, base.z + dz, table);
                    bool repeat = false;
                    for (int k = 0; k < seenCount; k++) {
                        if (seen[k] == cell) {
                            repeat = true;
                        }
                    }
                    if (repeat) {
                        continue;
                    }
                    seen[seenCount] = cell;
                    seenCount++;
                    float4 range = FX_R2(int(cell));
                    for (int j = int(range.x); j < int(range.y); j++) {
                        float4 o = FX_R1(j * 4);
                        if (o.w < 0.0) {
                            continue;
                        }
                        float3 d = o.xyz - p;
                        float r2 = dot(d, d);
                        if (r2 < 1.0e-12 || r2 > radius * radius) {
                            continue;
                        }
                        if (r2 < spacing * spacing) {
                            apart = apart - d * (1.0 / r2);
                        }
                        heading += FX_R1(j * 4 + 1).xyz;
                        centre += o.xyz;
                        count++;
                    }
                }
            }
        }
        float3 acc = apart * SYS(72).y;
        if (count > 0) {
            float k = 1.0 / float(count);
            acc += (heading * k - v) * SYS(72).z + (centre * k - p) * SYS(72).w;
        }
        float3 home = SYS(74).xyz - p;
        float away = length(home);
        if (away > SYS(73).w) {
            acc += home * (SYS(73).z / away);
        }
        acc += fxSysAccel(SYS_PASS p, v, SYS(17).x) - SYS(3).xyz;
        v += acc * dt;
        float speed = length(v);
        if (speed > SYS(73).y) {
            v = v * (SYS(73).y / speed);
        }
        if (speed < SYS(73).x && speed > 0.000001) {
            v = v * (SYS(73).x / speed);
        }
        q.b = float4(v, q.b.w);
        q.a = float4(p + v * dt, q.a.w);
        fxSysCollide(SYS_PASS FX_BUFS_PASS q, SYS(17).y);
        return q;
    }

    float4 fxSysShadow(FRAME_ARGS SYS_ARGS FX_BUFS float4 a, float4 d) {
        if (a.w < 0.0) {
            return d;
        }
        float size = SYS(85).x;
        float3 toward = normalize(F.sun.xyz);
        float depth = 0.0;
        for (int k = 1; k <= 8; k++) {
            float4 range = FX_R2(int(fxSysHash(SYS_PASS a.xyz + toward * (size * float(k)))));
            depth += range.y - range.x;
        }
        return float4(d.x, d.y, d.z, depth * SYS(75).w);
    }

    float fxKeys(float4 times, float4 values, float u) {
        if (u <= times.x) {
            return values.x;
        }
        if (u <= times.y) {
            return mix(values.x, values.y, (u - times.x) / max(times.y - times.x, 0.00001));
        }
        if (u <= times.z) {
            return mix(values.y, values.z, (u - times.y) / max(times.z - times.y, 0.00001));
        }
        if (u <= times.w) {
            return mix(values.z, values.w, (u - times.z) / max(times.w - times.z, 0.00001));
        }
        return values.w;
    }

    float4 fxColourKeys(SYS_ARGS float u) {
        float4 t = SYS(19);
        if (u <= t.x) {
            return SYS(20);
        }
        if (u <= t.y) {
            return mix(SYS(20), SYS(21), (u - t.x) / max(t.y - t.x, 0.00001));
        }
        if (u <= t.z) {
            return mix(SYS(21), SYS(22), (u - t.y) / max(t.z - t.y, 0.00001));
        }
        if (u <= t.w) {
            return mix(SYS(22), SYS(23), (u - t.z) / max(t.w - t.z, 0.00001));
        }
        return SYS(23);
    }

    struct FxSysSprite {
        float4 clip;
        float2 corner;
        float4 colour;
        float3 world;
        float4 info;
    };

    FxSysSprite fxSysSprite(FRAME_ARGS SYS_ARGS FX_BUFS int vertexIndex) {
        FxSysSprite o;
        int slot = vertexIndex / 6;
        float2 corner = fxCorner(vertexIndex - slot * 6);
        int capacity = int(SYS(16).x + 0.5);
        int index = SYS(76).y > 0.5 ? int(FX_R1(slot).y + 0.5) : slot;
        o.corner = corner;
        o.colour = float4(0.0, 0.0, 0.0, 0.0);
        o.world = float3(0.0, 0.0, 0.0);
        o.info = float4(0.0, 0.0, 0.0, 0.0);
        o.clip = float4(2.0, 2.0, 2.0, 1.0);
        if (index >= capacity) {
            return o;
        }
        FxP q = fxLoadS0(FX_BUFS_PASS index);
        if (q.a.w < 0.0) {
            return o;
        }
        float u = clamp(q.a.w / max(q.b.w, 0.0001), 0.0, 1.0);
        float4 c;
        if (SYS(19).x >= 0.0) {
            c = fxColourKeys(SYS_PASS u);
        } else {
            c = SYS(5) * (1.0 - u) + SYS(6) * u;
            if (SYS(10).x > 0.0) {
                float k = clamp(u / SYS(10).x, 0.0, 1.0);
                c.w *= k * k * (3.0 - 2.0 * k);
            }
        }
        if (SYS(10).z > 0.0) {
            c.w *= 1.0 - SYS(10).z * (0.5 + 0.5 * sin(F.eye.w * 17.0 + q.c.z * 0.001));
        }
        float size = (SYS(25).x >= 0.0 ? fxKeys(SYS(25), SYS(24), u) : mix(SYS(9).x, SYS(9).y, u)) * q.c.w;
        if (size <= 0.0 || c.w <= 0.0) {
            return o;
        }
        float3 p = q.a.xyz;
        float3 toEye = F.eye.xyz - p;
        float distance = max(length(toEye), 0.001);
        float3 view = toEye / distance;
        float3 right = F.right.xyz;
        float3 up = F.up.xyz;
        int mode = int(SYS(17).z + 0.5);
        if (mode != 1) {
            float ca = cos(q.c.x);
            float sa = sin(q.c.x);
            float3 r = right * ca + up * sa;
            up = up * ca - right * sa;
            right = r;
        }
        float shutter = SYS(26).w;
        float stretch = SYS(76).z;
        float along = 0.0;
        float3 shift = float3(0.0, 0.0, 0.0);
        float speed = length(q.b.xyz);
        if ((shutter > 0.0 || stretch > 0.0) && speed > 0.001) {
            float3 axis = q.b.xyz / speed;
            float3 side = cross(axis, view);
            if (length(side) > 0.001) {
                up = axis;
                right = normalize(side);
                if (shutter > 0.0) {
                    along = speed * shutter * 0.5;
                    shift = -axis * along;
                    c.w *= size / (size + along);
                } else {
                    along = speed * stretch;
                }
            }
        }
        float pixel = 2.0 * distance * F.forward.w * F.viewport.w;
        float drawn = max(size, pixel * 1.5);
        float cover = size / drawn;
        float3 world = p + shift + right * (corner.x * drawn) + up * (corner.y * (drawn + along));
        o.colour = float4(c.xyz * SYS(9).w, c.w * cover * cover);
        o.world = world;
        o.info = float4(q.c.z, u, q.d.w, q.d.z);
        o.clip = F.viewProjection * float4(world, 1.0);
        return o;
    }

    float4 fxSysShade(FRAME_ARGS SYS_ARGS float2 corner, float4 colour, float3 world, float4 info, float depth) {
        float r2 = dot(corner, corner);
        if (r2 >= 1.0) {
            return float4(0.0, 0.0, 0.0, 0.0);
        }
        int sprite = int(SYS(76).x + 0.5);
        float3 eyeTo = world - F.eye.xyz;
        float fragDistance = max(length(eyeTo), 0.0001);
        float3 dir = eyeTo / fragDistance;
        float3 view = -dir;
        float nz = sqrt(max(1.0 - r2, 0.0));
        float3 n = normalize(F.right.xyz * corner.x + F.up.xyz * corner.y + view * nz);
        float shape = (1.0 - r2) * (1.0 - r2);
        float3 albedo = colour.xyz;
        float3 glow = float3(0.0, 0.0, 0.0);
        float seed = fract(info.x * 0.0001234) * 97.0;
        float opacity = colour.w;
        if (sprite == 1) {
            float k = fxFbm3(float3(corner.x * 1.4 + seed, corner.y * 1.4 - seed * 0.7, info.y * 1.2 + seed * 0.3), 4);
            float edge = 1.0 - r2;
            float dens = clamp(edge * 1.5 * (0.5 + 0.9 * k) - 0.1, 0.0, 1.0);
            shape = dens * dens * (3.0 - 2.0 * dens);
            float3 bump = float3(fxNoise3(float3(corner * 3.0, seed)), fxNoise3(float3(corner * 3.0, seed + 11.0)), 0.0);
            n = normalize(n + (F.right.xyz * bump.x + F.up.xyz * bump.y) * 0.6);
        } else if (sprite == 2) {
            float core = exp(-r2 * 9.0);
            shape = core + (1.0 - r2) * (1.0 - r2) * 0.3;
            float hottest = max(albedo.x, max(albedo.y, albedo.z));
            albedo = mix(albedo, float3(hottest, hottest, hottest), core * 0.55);
        } else if (sprite == 3) {
            float fresnel = 0.02 + 0.98 * pow(1.0 - nz, 5.0);
            float3 sunDir = F.sun.xyz;
            float3 hv = normalize(sunDir + view);
            float spec = pow(max(dot(n, hv), 0.0), 180.0) * 6.0;
            float3 mirrored = n * (2.0 * dot(n, view)) - view;
            glow = skyAmbient(F_PASS mirrored) * (fresnel * 2.5) + F.sunRadiance.xyz * spec * 0.05;
            albedo = albedo * skyAmbient(F_PASS n) * (1.0 - fresnel);
            shape = clamp((1.0 - r2) * 12.0, 0.0, 1.0);
            opacity = colour.w * (0.35 + 0.65 * fresnel);
        } else if (sprite == 4) {
            shape = exp(-r2 * 2.5) * (1.0 - r2);
        }
        float3 rgb = albedo;
        if (SYS(75).z > 0.5 && sprite != 2 && sprite != 3) {
            float3 sunDir = F.sun.xyz;
            float mu = dot(dir, sunDir);
            float g = sprite == 1 ? 0.35 : 0.55;
            float x = max(1.0 + g * g - 2.0 * g * mu, 0.0001);
            float phase = (1.0 - g * g) / (x * sqrt(x));
            float through = exp(-info.z);
            float wrap = clamp((dot(n, sunDir) + 0.6) / 1.6, 0.0, 1.0);
            float3 sunLight = F.sunRadiance.xyz * (wrap * 0.55 + 0.45 * phase) * through * (1.0 / (4.0 * FX_PI)) * 4.0;
            float3 local = float3(0.0, 0.0, 0.0);
            int lights = int(SYS(76).w + 0.5);
            for (int l = 0; l < 4; l++) {
                if (l >= lights) {
                    continue;
                }
                float4 lp = SYS(77 + l * 2);
                float3 lc = SYS(78 + l * 2).xyz;
                float3 d = lp.xyz - world;
                float dd = dot(d, d);
                float dl = sqrt(dd);
                float fade = 1.0 - fxSysEdge(0.75 * lp.w, lp.w, dl);
                float lw = clamp((dot(n, d / max(dl, 0.0001)) + 0.6) / 1.6, 0.0, 1.0);
                local += lc * (lw * fade / (1.0 + dd));
            }
            rgb = albedo * (sunLight + skyAmbient(F_PASS n) * (0.4 + 0.6 * through) + local);
        }
        rgb += glow;
        float a = opacity * shape;
        if (SYS(75).y > 0.0 && depth < 1.0) {
            float scene = fxSceneDistance(F_PASS dir, depth);
            a *= clamp((scene - fragDistance) / SYS(75).y, 0.0, 1.0);
        }
        float keep = fxFogKeep(F_PASS world);
        if (SYS(75).x > 0.5) {
            float3 fogged = rgb * keep + fogInscatter(F_PASS dir) * (1.0 - keep);
            return float4(fogged * a, a);
        }
        return float4(rgb * (a * keep), 0.0);
    }
    """

    static let systemsMetal = """
    #define FX_KERNEL_PARAMS constant float4 *P [[buffer(3)]], device float4 *state [[buffer(4)]], const device float4 *R1 [[buffer(5)]], \\
        const device float4 *R2 [[buffer(6)]], const device float4 *R3 [[buffer(7)]], constant Frame &F [[buffer(1)]], \\
        depth2d<float> sceneDepth [[texture(5)]], constant uint &items [[buffer(30)]], uint id [[thread_position_in_grid]]

    FxP fxLoadState(device float4 *state, uint id) {
        FxP q;
        q.a = state[id * 4u];
        q.b = state[id * 4u + 1u];
        q.c = state[id * 4u + 2u];
        q.d = state[id * 4u + 3u];
        return q;
    }

    void fxStoreState(device float4 *state, uint id, FxP q) {
        state[id * 4u] = q.a;
        state[id * 4u + 1u] = q.b;
        state[id * 4u + 2u] = q.c;
        state[id * 4u + 3u] = q.d;
    }

    kernel void fx_sys_update(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        FxP q = fxSysUpdate(F, P, state, R1, R2, R3, sceneDepth, int(id), fxLoadState(state, id));
        fxStoreState(state, id, q);
    }

    kernel void fx_sys_cellkeys(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        state[id] = fxSysCellKey(P, state, R1, R2, R3, int(id));
    }

    kernel void fx_sys_depthkeys(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        state[id] = fxSysDepthKey(F, P, state, R1, R2, R3, int(id));
    }

    kernel void fx_sys_sort(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        state[id] = fxSysSort(P, state, R1, R2, R3, int(id));
    }

    kernel void fx_sys_cells(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        state[id] = fxSysCells(P, state, R1, R2, R3, int(id));
    }

    kernel void fx_sys_gather(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        fxStoreState(state, id, fxSysGather(P, state, R1, R2, R3, int(id)));
    }

    kernel void fx_sys_reset(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        FxP q;
        q.a = float4(0.0, 0.0, 0.0, -1.0);
        q.b = float4(0.0, 0.0, 0.0, 0.0);
        q.c = float4(0.0, 0.0, 0.0, 1.0);
        q.d = float4(-1.0, 0.0, 0.0, 0.0);
        fxStoreState(state, id, q);
    }

    kernel void fx_sys_copy(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        fxStoreState(state, id, fxSysCopy(P, state, R1, R2, R3, int(id)));
    }

    kernel void fx_sys_lambda(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        FxP q = fxSysLambda(P, state, R1, R2, R3, int(id), fxLoadState(state, id));
        state[id * 4u + 3u] = q.d;
    }

    kernel void fx_sys_delta(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        fxStoreState(state, id, fxSysDelta(P, state, R1, R2, R3, int(id)));
    }

    kernel void fx_sys_final(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        fxStoreState(state, id, fxSysFinal(P, state, R1, R2, R3, int(id), fxLoadState(state, id)));
    }

    kernel void fx_sys_gravity(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        fxStoreState(state, id, fxSysGravity(P, state, R1, R2, R3, int(id), fxLoadState(state, id)));
    }

    kernel void fx_sys_flock(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        fxStoreState(state, id, fxSysFlock(P, state, R1, R2, R3, int(id), fxLoadState(state, id)));
    }

    kernel void fx_sys_shadow(FX_KERNEL_PARAMS) {
        if (id >= items) {
            return;
        }
        state[id * 4u + 3u] = fxSysShadow(F, P, state, R1, R2, R3, state[id * 4u], state[id * 4u + 3u]);
    }

    struct FxSysOut {
        float4 clip [[position]];
        float2 corner;
        float4 colour;
        float3 world;
        float4 info;
    };

    vertex FxSysOut fx_sys_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                  const device float4 *S0 [[buffer(4)]], const device float4 *R1 [[buffer(5)]],
                                  const device float4 *R2 [[buffer(6)]], const device float4 *R3 [[buffer(7)]]) {
        FxSysSprite s = fxSysSprite(F, P, S0, R1, R2, R3, int(id));
        FxSysOut o;
        o.clip = s.clip;
        o.corner = s.corner;
        o.colour = s.colour;
        o.world = s.world;
        o.info = s.info;
        return o;
    }

    fragment float4 fx_sys_fragment(FxSysOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                    depth2d<float> sceneDepth [[texture(5)]]) {
        if (clipped(F, in.world)) {
            discard_fragment();
        }
        float depth = P[75].y > 0.0 ? sceneDepth.read(uint2(in.clip.xy)) : 1.0;
        return fxSysShade(F, P, in.corner, in.colour, in.world, in.info, depth);
    }
    """

    static let systemsGLSL = """
    void fxSysUnpack(vec4 a, vec4 b, vec4 c, vec4 d, inout FxP q) {
        q.a = a;
        q.b = b;
        q.c = c;
        q.d = d;
    }

    void fx_sys_update(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        FxP q;
        fxSysUnpack(a, b, c, d, q);
        q = fxSysUpdate(id, q);
        oa = q.a;
        ob = q.b;
        oc = q.c;
        od = q.d;
    }

    void fx_sys_cellkeys(int id, vec4 a, out vec4 o) {
        o = fxSysCellKey(id);
    }

    void fx_sys_depthkeys(int id, vec4 a, out vec4 o) {
        o = fxSysDepthKey(id);
    }

    void fx_sys_sort(int id, vec4 a, out vec4 o) {
        o = fxSysSort(id);
    }

    void fx_sys_cells(int id, vec4 a, out vec4 o) {
        o = fxSysCells(id);
    }

    void fx_sys_gather(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        FxP q = fxSysGather(id);
        oa = q.a;
        ob = q.b;
        oc = q.c;
        od = q.d;
    }

    void fx_sys_reset(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        oa = vec4(0.0, 0.0, 0.0, -1.0);
        ob = vec4(0.0, 0.0, 0.0, 0.0);
        oc = vec4(0.0, 0.0, 0.0, 1.0);
        od = vec4(-1.0, 0.0, 0.0, 0.0);
    }

    void fx_sys_copy(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        FxP q = fxSysCopy(id);
        oa = q.a;
        ob = q.b;
        oc = q.c;
        od = q.d;
    }

    void fx_sys_lambda(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        FxP q;
        fxSysUnpack(a, b, c, d, q);
        q = fxSysLambda(id, q);
        oa = a;
        ob = b;
        oc = c;
        od = q.d;
    }

    void fx_sys_delta(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        FxP q = fxSysDelta(id);
        oa = q.a;
        ob = q.b;
        oc = q.c;
        od = q.d;
    }

    void fx_sys_final(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        FxP q;
        fxSysUnpack(a, b, c, d, q);
        q = fxSysFinal(id, q);
        oa = q.a;
        ob = q.b;
        oc = q.c;
        od = q.d;
    }

    void fx_sys_gravity(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        FxP q;
        fxSysUnpack(a, b, c, d, q);
        q = fxSysGravity(id, q);
        oa = q.a;
        ob = q.b;
        oc = q.c;
        od = q.d;
    }

    void fx_sys_flock(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        FxP q;
        fxSysUnpack(a, b, c, d, q);
        q = fxSysFlock(id, q);
        oa = q.a;
        ob = q.b;
        oc = q.c;
        od = q.d;
    }

    void fx_sys_shadow(int id, vec4 a, vec4 b, vec4 c, vec4 d, out vec4 oa, out vec4 ob, out vec4 oc, out vec4 od) {
        oa = a;
        ob = b;
        oc = c;
        od = fxSysShadow(a, d);
    }

    #ifdef VERTEX_STAGE
    out vec2 fxCornerOut;
    out vec4 fxColourOut;
    out vec3 fxWorldOut;
    out vec4 fxInfoOut;
    void fx_sys_vertex() {
        FxSysSprite s = fxSysSprite(gl_VertexID);
        gl_Position = s.clip;
        fxCornerOut = s.corner;
        fxColourOut = s.colour;
        fxWorldOut = s.world;
        fxInfoOut = s.info;
    }
    #endif
    #ifdef FRAGMENT_STAGE
    out vec4 result;
    in vec2 fxCornerOut;
    in vec4 fxColourOut;
    in vec3 fxWorldOut;
    in vec4 fxInfoOut;
    void fx_sys_fragment() {
        if (clipped(fxWorldOut)) {
            discard;
        }
        float depth = SYS(75).y > 0.0 ? texelFetch(featureDepth, ivec2(gl_FragCoord.xy), 0).x : 1.0;
        result = fxSysShade(fxCornerOut, fxColourOut, fxWorldOut, fxInfoOut, depth);
    }
    #endif
    """
}

extension EffectsShading {
    static let surface = """
    struct FxSysSplat {
        float4 clip;
        float2 corner;
        float3 centre;
        float radius;
    };

    FxSysSplat fxSysSplat(FRAME_ARGS SYS_ARGS FX_BUFS int vertexIndex) {
        FxSysSplat o;
        int slot = vertexIndex / 6;
        float2 corner = fxCorner(vertexIndex - slot * 6);
        o.corner = corner;
        o.centre = float3(0.0, 0.0, 0.0);
        o.radius = 0.0;
        o.clip = float4(2.0, 2.0, 2.0, 1.0);
        if (slot >= int(SYS(16).x + 0.5)) {
            return o;
        }
        float4 a = FX_S0(slot * 4);
        float4 b = FX_S0(slot * 4 + 1);
        float4 c = FX_S0(slot * 4 + 2);
        if (a.w < 0.0) {
            return o;
        }
        float u = clamp(a.w / max(b.w, 0.0001), 0.0, 1.0);
        float radius = (SYS(25).x >= 0.0 ? fxKeys(SYS(25), SYS(24), u) : mix(SYS(9).x, SYS(9).y, u)) * c.w;
        if (radius <= 0.0) {
            return o;
        }
        float3 world = a.xyz + (F.right.xyz * corner.x + F.up.xyz * corner.y) * radius;
        o.centre = a.xyz;
        o.radius = radius;
        o.clip = F.viewProjection * float4(world, 1.0);
        return o;
    }

    float fxSysSplatDistance(FRAME_ARGS float2 corner, float3 centre, float radius, thread_float4 cover) {
        float r2 = dot(corner, corner);
        float nz = sqrt(max(1.0 - r2, 0.0));
        float3 view = normalize(F.eye.xyz - centre);
        float3 surface = centre + (F.right.xyz * corner.x + F.up.xyz * corner.y + view * nz) * radius;
        cover = float4(r2 < 1.0 ? 1.0 : 0.0, 2.0 * nz * radius, 0.0, 0.0);
        return length(surface - F.eye.xyz);
    }

    float fxSysBlurStep(FRAME_ARGS SYS_ARGS float distance) {
        float radius = mix(SYS(9).x, SYS(9).y, 0.5);
        float perMetre = F.viewport.y / (2.0 * F.forward.w * max(distance, 0.01));
        return max(radius * perMetre * 0.35 * SYS(90).x, 1.0);
    }

    float3 fxSysSurfacePoint(FRAME_ARGS float2 pixel, float distance) {
        return F.eye.xyz + fxDepthDirection(F_PASS pixel + float2(0.5, 0.5)) * distance;
    }

    float3 fxSysSurfaceShade(FRAME_ARGS SYS_ARGS float2 pixel, float3 p, float3 n, float thick, float3 behind, float3 refracted) {
        float3 view = normalize(F.eye.xyz - p);
        float cosine = clamp(dot(n, view), 0.0, 1.0);
        float fresnel = 0.02 + 0.98 * pow(1.0 - cosine, 5.0);
        float3 mirrored = n * (2.0 * dot(n, view)) - view;
        float3 sky = skyAmbient(F_PASS mirrored) * 1.6;
        float3 sunDir = F.sun.xyz;
        float3 hv = normalize(sunDir + view);
        float spec = pow(max(dot(n, hv), 0.0), 400.0) * 40.0 + pow(max(dot(n, hv), 0.0), 60.0) * 0.6;
        float3 transmit = exp(-SYS(88).xyz * thick);
        float3 scatter = SYS(89).xyz * (skyAmbient(F_PASS n) + F.sunRadiance.xyz * 0.05) * (1.0 - transmit.y);
        float3 body = refracted * transmit + scatter;
        return mix(body, sky, fresnel) + F.sunRadiance.xyz * (spec * 0.02);
    }
    """

    static let surfaceMetal = """
    struct FxSplatOut {
        float4 clip [[position]];
        float2 corner;
        float3 centre;
        float radius;
    };

    vertex FxSplatOut fx_sys_splat_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                          const device float4 *S0 [[buffer(4)]], const device float4 *R1 [[buffer(5)]],
                                          const device float4 *R2 [[buffer(6)]], const device float4 *R3 [[buffer(7)]]) {
        FxSysSplat s = fxSysSplat(F, P, S0, R1, R2, R3, int(id));
        FxSplatOut o;
        o.clip = s.clip;
        o.corner = s.corner;
        o.centre = s.centre;
        o.radius = s.radius;
        return o;
    }

    fragment float4 fx_sys_splat_depth(FxSplatOut in [[stage_in]], constant Frame &F [[buffer(1)]]) {
        float4 cover = float4(0.0, 0.0, 0.0, 0.0);
        float d = fxSysSplatDistance(F, in.corner, in.centre, in.radius, cover);
        if (cover.x < 0.5) {
            discard_fragment();
        }
        return float4(d, 0.0, 0.0, 1.0);
    }

    fragment float4 fx_sys_splat_thickness(FxSplatOut in [[stage_in]], constant Frame &F [[buffer(1)]]) {
        float4 cover = float4(0.0, 0.0, 0.0, 0.0);
        fxSysSplatDistance(F, in.corner, in.centre, in.radius, cover);
        if (cover.x < 0.5) {
            discard_fragment();
        }
        return float4(cover.y, 0.0, 0.0, 0.0);
    }

    struct FxSysScreenOut {
        float4 clip [[position]];
    };

    vertex FxSysScreenOut fx_sys_screen(uint id [[vertex_id]]) {
        float2 corners[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
        FxSysScreenOut o;
        o.clip = float4(corners[id], 0.0, 1.0);
        return o;
    }

    float fxSysBlur(constant Frame &F, constant float4 *P, texture2d<float> source, uint2 at, int2 axis) {
        float centre = source.read(at).x;
        if (centre >= 1.0e8) {
            return centre;
        }
        float stride = fxSysBlurStep(F, P, centre);
        float spread = mix(P[9].x, P[9].y, 0.5);
        int2 top = int2(int(source.get_width()) - 1, int(source.get_height()) - 1);
        float sum = 0.0;
        float weight = 0.0;
        for (int k = -7; k <= 7; k++) {
            int2 q = clamp(int2(at) + axis * int(float(k) * stride / 3.0), int2(0, 0), top);
            float d = source.read(uint2(q)).x;
            if (d >= 1.0e8) {
                continue;
            }
            float t = float(k) / 7.0;
            float dz = (d - centre) / max(spread * 2.0, 0.0001);
            float w = exp(-t * t * 2.0 - dz * dz);
            sum += d * w;
            weight += w;
        }
        return weight > 0.0 ? sum / weight : centre;
    }

    fragment float4 fx_sys_blur_across(FxSysScreenOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                       texture2d<float> source [[texture(7)]]) {
        return float4(fxSysBlur(F, P, source, uint2(in.clip.xy), int2(1, 0)), 0.0, 0.0, 1.0);
    }

    fragment float4 fx_sys_blur_down(FxSysScreenOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                     texture2d<float> source [[texture(7)]]) {
        return float4(fxSysBlur(F, P, source, uint2(in.clip.xy), int2(0, 1)), 0.0, 0.0, 1.0);
    }

    fragment float4 fx_sys_surface(FxSysScreenOut in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]],
                                   depth2d<float> sceneDepth [[texture(5)]], texture2d<float> sceneColour [[texture(6)]],
                                   texture2d<float> fluid [[texture(7)]], texture2d<float> thickness [[texture(8)]]) {
        uint2 at = uint2(in.clip.xy);
        float3 scene = sceneColour.read(at).xyz;
        float d = fluid.read(at).x;
        float2 pixel = float2(at);
        float3 dir = fxDepthDirection(F, pixel + float2(0.5, 0.5));
        float behind = fxSceneDistance(F, dir, sceneDepth.read(at));
        if (d >= 1.0e8 || d > behind) {
            return float4(scene, 1.0);
        }
        int2 top = int2(int(fluid.get_width()) - 1, int(fluid.get_height()) - 1);
        float3 p = fxSysSurfacePoint(F, pixel, d);
        float dl = fluid.read(uint2(clamp(int2(at) - int2(1, 0), int2(0, 0), top))).x;
        float dr = fluid.read(uint2(clamp(int2(at) + int2(1, 0), int2(0, 0), top))).x;
        float du = fluid.read(uint2(clamp(int2(at) - int2(0, 1), int2(0, 0), top))).x;
        float dd = fluid.read(uint2(clamp(int2(at) + int2(0, 1), int2(0, 0), top))).x;
        float3 ex = abs(dr - d) < abs(d - dl) ? fxSysSurfacePoint(F, pixel + float2(1.0, 0.0), dr) - p : p - fxSysSurfacePoint(F, pixel - float2(1.0, 0.0), dl);
        float3 ey = abs(dd - d) < abs(d - du) ? fxSysSurfacePoint(F, pixel + float2(0.0, 1.0), dd) - p : p - fxSysSurfacePoint(F, pixel - float2(0.0, 1.0), du);
        float3 n = cross(ey, ex);
        n = length(n) > 1.0e-12 ? normalize(n) : -dir;
        if (dot(n, -dir) < 0.0) {
            n = -n;
        }
        float thick = thickness.read(at).x;
        float2 bend = float2(dot(n, F.right.xyz), -dot(n, F.up.xyz)) * (P[88].w * F.viewport.y * min(thick, 1.0));
        int2 colourTop = int2(int(sceneColour.get_width()) - 1, int(sceneColour.get_height()) - 1);
        int2 q = clamp(int2(pixel + bend), int2(0, 0), colourTop);
        float3 refracted = sceneColour.read(uint2(q)).xyz;
        float3 shaded = fxSysSurfaceShade(F, P, pixel, p, n, thick, scene, refracted);
        float keep = fxFogKeep(F, p);
        return float4(shaded * keep + fogInscatter(F, dir) * (1.0 - keep), 1.0);
    }
    """

    static let surfaceGLSL = """
    uniform sampler2D featureColour;
    uniform sampler2D featureTexture0;
    uniform sampler2D featureTexture1;
    #ifdef VERTEX_STAGE
    out vec2 fxSplatCorner;
    out vec3 fxSplatCentre;
    out float fxSplatRadius;
    void fx_sys_splat_vertex() {
        FxSysSplat s = fxSysSplat(gl_VertexID);
        gl_Position = s.clip;
        fxSplatCorner = s.corner;
        fxSplatCentre = s.centre;
        fxSplatRadius = s.radius;
    }
    void fx_sys_screen() {
        vec2 corners[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
        gl_Position = vec4(corners[gl_VertexID], 0.0, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxSplatCorner;
    in vec3 fxSplatCentre;
    in float fxSplatRadius;
    void fx_sys_splat_depth() {
        vec4 cover = vec4(0.0);
        float d = fxSysSplatDistance(fxSplatCorner, fxSplatCentre, fxSplatRadius, cover);
        if (cover.x < 0.5) {
            discard;
        }
        result = vec4(d, 0.0, 0.0, 1.0);
    }
    void fx_sys_splat_thickness() {
        vec4 cover = vec4(0.0);
        fxSysSplatDistance(fxSplatCorner, fxSplatCentre, fxSplatRadius, cover);
        if (cover.x < 0.5) {
            discard;
        }
        result = vec4(cover.y, 0.0, 0.0, 0.0);
    }
    float fxSysBlur(ivec2 at, ivec2 axis) {
        float centre = texelFetch(featureTexture0, at, 0).x;
        if (centre >= 1.0e8) {
            return centre;
        }
        float stride = fxSysBlurStep(centre);
        float spread = mix(SYS(9).x, SYS(9).y, 0.5);
        ivec2 top = textureSize(featureTexture0, 0) - ivec2(1, 1);
        float sum = 0.0;
        float weight = 0.0;
        for (int k = -7; k <= 7; k++) {
            ivec2 q = clamp(at + axis * int(float(k) * stride / 3.0), ivec2(0, 0), top);
            float d = texelFetch(featureTexture0, q, 0).x;
            if (d >= 1.0e8) {
                continue;
            }
            float t = float(k) / 7.0;
            float dz = (d - centre) / max(spread * 2.0, 0.0001);
            float w = exp(-t * t * 2.0 - dz * dz);
            sum += d * w;
            weight += w;
        }
        return weight > 0.0 ? sum / weight : centre;
    }
    void fx_sys_blur_across() {
        result = vec4(fxSysBlur(ivec2(gl_FragCoord.xy), ivec2(1, 0)), 0.0, 0.0, 1.0);
    }
    void fx_sys_blur_down() {
        result = vec4(fxSysBlur(ivec2(gl_FragCoord.xy), ivec2(0, 1)), 0.0, 0.0, 1.0);
    }
    void fx_sys_surface() {
        ivec2 at = ivec2(gl_FragCoord.xy);
        vec3 scene = texelFetch(featureColour, at, 0).xyz;
        float d = texelFetch(featureTexture0, at, 0).x;
        vec2 pixel = vec2(at);
        vec3 dir = fxDepthDirection(pixel + vec2(0.5, 0.5));
        float behind = fxSceneDistance(dir, texelFetch(featureDepth, at, 0).x);
        if (d >= 1.0e8 || d > behind) {
            result = vec4(scene, 1.0);
            return;
        }
        ivec2 top = textureSize(featureTexture0, 0) - ivec2(1, 1);
        vec3 p = fxSysSurfacePoint(pixel, d);
        float dl = texelFetch(featureTexture0, clamp(at - ivec2(1, 0), ivec2(0, 0), top), 0).x;
        float dr = texelFetch(featureTexture0, clamp(at + ivec2(1, 0), ivec2(0, 0), top), 0).x;
        float du = texelFetch(featureTexture0, clamp(at - ivec2(0, 1), ivec2(0, 0), top), 0).x;
        float dd = texelFetch(featureTexture0, clamp(at + ivec2(0, 1), ivec2(0, 0), top), 0).x;
        vec3 ex = abs(dr - d) < abs(d - dl) ? fxSysSurfacePoint(pixel + vec2(1.0, 0.0), dr) - p : p - fxSysSurfacePoint(pixel - vec2(1.0, 0.0), dl);
        vec3 ey = abs(dd - d) < abs(d - du) ? fxSysSurfacePoint(pixel + vec2(0.0, 1.0), dd) - p : p - fxSysSurfacePoint(pixel - vec2(0.0, 1.0), du);
        vec3 n = cross(ey, ex);
        n = length(n) > 1.0e-12 ? normalize(n) : -dir;
        if (dot(n, -dir) < 0.0) {
            n = -n;
        }
        float thick = texelFetch(featureTexture1, at, 0).x;
        vec2 bend = vec2(dot(n, F.right.xyz), -dot(n, F.up.xyz)) * (SYS(88).w * F.viewport.y * min(thick, 1.0));
        ivec2 colourTop = textureSize(featureColour, 0) - ivec2(1, 1);
        vec3 refracted = texelFetch(featureColour, clamp(ivec2(pixel + bend), ivec2(0, 0), colourTop), 0).xyz;
        vec3 shaded = fxSysSurfaceShade(pixel, p, n, thick, scene, refracted);
        float keep = fxFogKeep(p);
        result = vec4(shaded * keep + fogInscatter(dir) * (1.0 - keep), 1.0);
    }
    #endif
    """
}
