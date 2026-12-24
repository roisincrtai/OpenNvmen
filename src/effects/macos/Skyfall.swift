import Foundation
import NumenEffectsCore
import NumenHost

public final class Skyfall: Feature {
    public var direction = SIMD3<Float>(0, 0.6, -0.8)
    public var normal = SIMD3<Float>(0.25, 0.75, 0.6)
    public var distance: Float = 3000
    public var radius: Float = 2600
    public var spin: Float = 0
    public var brightness: Float = 1
    public var fall: Float = 0
    public var fallRate: Float = 0
    public var burst: Float = -1
    public var cloud: Float = 0.4
    public var meteors: Float = 0

    private let points: [Float]
    private let stars: Int
    private let gas: Int
    private static let streaks = 72
    private let name: String

    public init(stars: Int = 140000, gas: Int = 1500, seed: UInt64 = 5, name: String = "skyfall") {
        self.stars = stars
        self.gas = gas
        self.name = name
        var state = seed &* 0x9E3779B97F4A7C15 | 1
        func unit() -> Float {
            state ^= state << 13
            state ^= state >> 7
            state ^= state << 17
            return Float(state >> 40) / Float(1 << 24)
        }
        func bell() -> Float { sqrt(-2 * log(max(unit(), 1e-6))) * cos(2 * .pi * unit()) }
        var made: [Float] = []
        made.reserveCapacity((stars + gas) * 8)
        for i in 0..<(stars + gas) {
            let cloudy = i >= stars, bulge = unit() < (cloudy ? 0.14 : 0.2)
            var r: Float, angle: Float, h: Float, colour: SIMD3<Float>
            if bulge {
                r = 0.085 * abs(bell())
                angle = 2 * .pi * unit()
                h = 0.05 * bell()
                colour = SIMD3(1, 0.8, 0.54)
            } else {
                repeat { r = 0.06 - 0.27 * log(max(1 - unit(), 1e-5)) } while r > 1
                let arm = Float(Int(unit() * 2)) * .pi + (unit() < 0.3 ? .pi / 2 : 0)
                let loose = unit() < (cloudy ? 0.12 : 0.3)
                angle = loose ? 2 * .pi * unit() : arm + log(r / 0.05) / 0.31 + bell() * (cloudy ? 0.2 : 0.26)
                h = 0.012 * bell()
                let young = loose ? 0.3 * unit() : 0.45 + 0.55 * unit()
                colour = SIMD3(1, 0.78, 0.55) * (1 - young) + SIMD3(0.5, 0.68, 1) * young
                if !loose, unit() < (cloudy ? 0.22 : 0.05) { colour = SIMD3(1, 0.32, 0.5) }
            }
            let bright: Float = cloudy ? 0.5 + unit() : 0.25 + 0.55 * pow(unit(), 2) + (unit() < 0.012 ? 5 * unit() : 0)
            colour *= bright
            let size: Float = cloudy ? (bulge ? 0.1 : 0.05 + 0.09 * unit()) : 0.8 + 0.9 * min(bright, 2)
            made += [r, angle, h, unit(), colour.x, colour.y, colour.z, size]
        }
        points = made
    }

    public var slots: Set<FeatureSlot> { [.sky] }
    public var metalSource: String { EffectsShading.metalEncounter(Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glslEncounter(Self.body, Self.glsl) }
    public func prepare(_ time: Double) {}

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        guard brightness > 0.001 else { return }
        func unit(_ v: SIMD3<Float>) -> SIMD3<Float> { v / max((v * v).sum().squareRoot(), 1e-6) }
        func cross(_ a: SIMD3<Float>, _ b: SIMD3<Float>) -> SIMD3<Float> { SIMD3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x) }
        let c = unit(direction), n = unit(normal), u = unit(cross(n, SIMD3(0.31, 0.17, -0.93))), v = cross(n, u)
        let total = stars + gas
        let state = context.state("\(name).\(total)", floatsPerItem: 8, items: total) { pointer in
            self.points.withUnsafeBufferPointer { pointer.update(from: $0.baseAddress!, count: total * 8) }
        }
        let pipeline = context.pipeline(vertex: "fx_skyfall_vertex", fragment: "fx_skyfall_fragment", blend: .additive, depthTest: true, depthWrite: false)
        for (kind, first, count) in [(1, stars, gas), (0, 0, stars), (2, 0, meteors > 0.001 ? Self.streaks : 0)] where count > 0 {
            var rows = [Float](repeating: 0, count: EffectsShading.encounterRows * 4)
            for (k, value) in [c.x, c.y, c.z, distance, u.x, u.y, u.z, radius, v.x, v.y, v.z, spin, n.x, n.y, n.z, brightness,
                               fall, burst, fallRate, meteors, Float(kind), Float(first), cloud, 0].enumerated() { rows[k] = value }
            let block = context.bytes(rows.count * 4) { pointer in rows.withUnsafeBufferPointer { pointer.copyMemory(from: $0.baseAddress!, byteCount: rows.count * 4) } }
            context.draw(pipeline, vertexCount: count * 6, instanceCount: 1, bytes: [block], states: [state])
        }
    }

    private static let body = """
    struct FxFall {
        float3 world;
        float2 at;
        float3 colour;
    };

    float fxFallRandom(float seed, float k) {
        return fract(sin(seed * 917.31 + k * 78.233) * 43758.5453);
    }

    float fxFallVeil(FRAME_ARGS ENC_ARGS float3 direction) {
        float3 q = direction * 2.4 + float3(F.eye.w * 0.011, 0.0, F.eye.w * 0.007);
        float n = 0.5 + 0.5 * fxNoise3(q) + 0.24 * fxNoise3(q * 2.3 + float3(4.0, 7.0, 1.0)) + 0.12 * fxNoise3(q * 5.1);
        float open = smoothstep(ENC(5).z - 0.2, ENC(5).z + 0.22, n);
        return mix(0.1, 1.0, open) * smoothstep(-0.03, 0.06, direction.y);
    }

    FxFall fxFall(FRAME_ARGS ENC_ARGS float4 a, float4 b, int id) {
        FxFall o;
        int q = id % 6;
        float2 corner = float2(q == 1 || q == 2 || q == 4 ? 1.0 : -1.0, q == 2 || q == 4 || q == 5 ? 1.0 : -1.0);
        o.at = corner;
        float3 here = float3(F.eye.x, 0.0, F.eye.z);
        float kind = ENC(5).x;
        if (kind > 1.5) {
            float slot = float(id / 6) + 1.0;
            float period = 1.3 + 2.2 * fxFallRandom(slot * 0.013, 1.0);
            float run = F.eye.w / period + fxFallRandom(slot * 0.013, 2.0);
            float phase = fract(run);
            float seed = fract(floor(run) * 0.0137 + slot * 0.0713);
            float aside = (fxFallRandom(seed, 3.0) - 0.5) * 2.1;
            float up = 0.42 + 0.6 * fxFallRandom(seed, 4.0);
            float far = 900.0 + 1500.0 * fxFallRandom(seed, 5.0);
            float2 flat = ENC(0).xz / max(length(ENC(0).xz), 0.001);
            float2 way = float2(flat.x * cos(aside) - flat.y * sin(aside), flat.x * sin(aside) + flat.y * cos(aside));
            float3 start = here + float3(way.x * cos(up), sin(up), way.y * cos(up)) * far;
            float3 course = normalize(float3(-flat.y * 0.45 - way.x * 0.15, -1.0, flat.x * 0.45 - way.y * 0.15));
            float3 head = start + course * (start.y * 1.25 * phase * (0.6 + 0.4 * phase));
            float3 side = cross(course, head - F.eye.xyz);
            side = side / max(length(side), 0.0001);
            float pixel = length(head - F.eye.xyz) * 2.0 * F.forward.w * F.viewport.w;
            float size = 0.5 + 1.5 * fxFallRandom(seed, 6.0) * fxFallRandom(seed, 7.0);
            float along = 0.5 - 0.5 * corner.y;
            o.world = head - course * (along * far * 0.16 * size * smoothstep(0.0, 0.2, phase)) + side * (corner.x * pixel * (1.2 + 2.2 * size) * (1.0 - 0.75 * along));
            float live = fxFallRandom(seed, 8.0) < ENC(4).w ? 1.0 : 0.0;
            o.colour = mix(float3(0.85, 0.93, 1.0), float3(1.0, 0.55, 0.24), along) * (live * 9.0 * size * smoothstep(0.0, 0.12, phase) * (1.0 - along * 0.6)) * ENC(3).w;
            return o;
        }
        float3 centre = here + ENC(0).xyz * ENC(0).w;
        float angle = a.y + ENC(2).w;
        float3 p = (ENC(1).xyz * cos(angle) + ENC(2).xyz * sin(angle)) * a.x + ENC(3).xyz * a.z;
        float loose = max(ENC(4).x * 1.25 - a.w, 0.0);
        float3 world = centre + p * ENC(1).w;
        world.y -= loose * loose * ENC(1).w * 1.5;
        world.x += loose * loose * ENC(1).w * 0.12 * sin(a.w * 90.0);
        float rush = 3.0 * loose * 1.25 * ENC(4).z * ENC(1).w * 0.07;
        float light = ENC(3).w * (1.0 + 1.6 * min(loose, 0.6));
        if (ENC(4).y > 0.0) {
            float age = ENC(4).y;
            float r2 = fxFallRandom(a.w, 9.0);
            float2 out2 = p.xz / max(length(p.xz), 0.0001);
            world.xz += out2 * (ENC(1).w * 1.5 * r2 * (1.0 - exp(-age * 0.7)));
            world.y = max(world.y, 0.0) + ENC(1).w * 0.75 * fxFallRandom(a.w, 11.0) * (1.0 - exp(-age * 1.3)) - 9.0 * age * age;
            light *= (1.0 + 2.5 * exp(-age * 2.0)) * exp(-age / 3.4);
        }
        float3 away = world - F.eye.xyz;
        float dist = length(away);
        float pixel = dist * 2.0 * F.forward.w * F.viewport.w;
        light *= fxFallVeil(F_PASS ENC_PASS away / dist);
        float wide = kind > 0.5 ? b.w * ENC(1).w : max(b.w * F.viewport.y / 1400.0, 0.7) * pixel;
        float tall = wide + (kind > 0.5 ? 0.0 : min(rush, 90.0 * pixel));
        light *= kind > 0.5 ? 0.045 : (0.85 + 0.15 * sin(F.eye.w * (2.0 + 5.0 * a.w) + a.w * 80.0)) * wide / tall * 1.6;
        o.world = world + F.right.xyz * (corner.x * wide) + (kind > 0.5 ? F.up.xyz : mix(F.up.xyz, float3(0.0, 1.0, 0.0), min(loose * 4.0, 1.0))) * (corner.y * tall);
        o.colour = b.xyz * light;
        return o;
    }

    float4 fxFallColour(ENC_ARGS float2 at, float3 colour) {
        if (ENC(5).x > 1.5) {
            float across = 1.0 - at.x * at.x;
            float along = 0.5 + 0.5 * at.y;
            return float4(colour * (across * along * along), 0.0);
        }
        float r = dot(at, at);
        return float4(colour * (exp(-r * 3.0) * max(1.0 - r, 0.0)), 0.0);
    }
    """

    private static let metal = """
    struct FxFallOut {
        float4 clip [[position]];
        float2 at;
        float3 colour;
    };

    vertex FxFallOut fx_skyfall_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]], const device float4 *state0 [[buffer(4)]]) {
        uint k = uint(P[5].y + 0.5) + id / 6u;
        FxFall d = fxFall(F, P, state0[k * 2u], state0[k * 2u + 1u], int(id));
        FxFallOut o;
        o.at = d.at;
        o.colour = d.colour;
        o.clip = dot(d.colour, float3(1.0)) > 0.0005 ? F.viewProjection * float4(d.world, 1.0) : float4(2.0, 2.0, 2.0, 1.0);
        return o;
    }

    fragment float4 fx_skyfall_fragment(FxFallOut in [[stage_in]], constant float4 *P [[buffer(3)]]) {
        return fxFallColour(P, in.at, in.colour);
    }
    """

    private static let glsl = """
    uniform samplerBuffer state0;
    #ifdef VERTEX_STAGE
    out vec2 fxAt;
    out vec3 fxTint;
    void fx_skyfall_vertex() {
        int k = int(ENC(5).y + 0.5) + gl_VertexID / 6;
        FxFall d = fxFall(texelFetch(state0, k * 2), texelFetch(state0, k * 2 + 1), gl_VertexID);
        fxAt = d.at;
        fxTint = d.colour;
        gl_Position = dot(d.colour, vec3(1.0)) > 0.0005 ? F.viewProjection * vec4(d.world, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxAt;
    in vec3 fxTint;
    out vec4 result;
    void fx_skyfall_fragment() {
        result = fxFallColour(fxAt, fxTint);
    }
    #endif
    """
}
