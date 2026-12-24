import Foundation
import NumenEffectsCore
import NumenHost

public struct RainLight {
    public var position: SIMD3<Float>
    public var colour: SIMD3<Float>

    public init(position: SIMD3<Float>, colour: SIMD3<Float>) {
        self.position = position
        self.colour = colour
    }
}

public final class Rain: Feature {
    public static let maximumLights = 24
    public static let maximumSteps = 8

    public var count = 12000
    public var strength: Float = 1
    public var centre = SIMD2<Float>(0, 0)
    public var radius: Float = 10
    public var hollow: Float = 0
    public var top: Float = 30
    public var floor: Float = 0
    public var steps: [(radius: Float, height: Float)] = []
    public var wind = SIMD2<Float>(0, 0)
    public var rim: Float = 0
    public var near: Float = 0.7
    public var exposure: Float = 1.0 / 32
    public var brightness: Float = 1
    public var splash: Float = 1
    public var ambient = SIMD3<Float>(0, 0, 0)
    public var lights: [RainLight] = []
    public var seed: UInt32 = 1

    private let packed = Locked<(rows: [Float], drops: Int)>(([], 0))
    private static let vertices = 24

    public init() {}

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String { EffectsShading.metalEncounter(Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glslEncounter(Self.body, Self.glsl) }

    public func prepare(_ time: Double) {
        var rows = [Float](repeating: 0, count: EffectsShading.encounterRows * 4)
        func put(_ row: Int, _ x: Float, _ y: Float, _ z: Float, _ w: Float) {
            rows[row * 4] = x
            rows[row * 4 + 1] = y
            rows[row * 4 + 2] = z
            rows[row * 4 + 3] = w
        }
        let stepped = steps.prefix(Self.maximumSteps), lit = lights.prefix(Self.maximumLights)
        put(0, centre.x, top, centre.y, radius)
        put(1, floor, exposure, hollow, Float(seed % 4096))
        put(2, wind.x, wind.y, rim, near)
        put(3, ambient.x, ambient.y, ambient.z, brightness)
        put(4, Float(stepped.count), Float(lit.count), splash, 0)
        for (k, step) in stepped.enumerated() { put(5 + k, step.radius, step.height, 0, 0) }
        for (k, light) in lit.enumerated() {
            put(16 + k * 2, light.position.x, light.position.y, light.position.z, 0)
            put(17 + k * 2, light.colour.x, light.colour.y, light.colour.z, 0)
        }
        packed.store((rows, Int(Float(count) * min(max(strength, 0), 1))))
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let (rows, drops) = packed.load()
        guard drops > 0 else { return }
        let block = context.bytes(rows.count * 4) { pointer in
            rows.withUnsafeBufferPointer { pointer.copyMemory(from: $0.baseAddress!, byteCount: rows.count * 4) }
        }
        let pipeline = context.pipeline(vertex: "fx_rain_vertex", fragment: "fx_rain_fragment", blend: .additive, depthTest: true, depthWrite: false)
        context.draw(pipeline, vertexCount: drops * Self.vertices, instanceCount: 1, bytes: [block], states: [])
    }

    private static let body = """
    struct FxDrop {
        float3 world;
        float2 at;
        float3 colour;
    };

    float fxDropRandom(uint n) {
        uint h = (n ^ 61u) ^ (n >> 16u);
        h *= 9u;
        h = h ^ (h >> 4u);
        h *= 668265261u;
        h = h ^ (h >> 15u);
        return float(h & 16777215u) / 16777216.0;
    }

    float fxDropFloor(ENC_ARGS float r) {
        float height = ENC(1).x;
        int count = int(ENC(4).x + 0.5);
        for (int i = 0; i < count; i++) {
            if (r < ENC(5 + i).x) {
                height = max(height, ENC(5 + i).y);
            }
        }
        return height;
    }

    float3 fxDropLight(ENC_ARGS float3 p, float3 toEye) {
        float3 sum = ENC(3).xyz;
        int count = int(ENC(4).y + 0.5);
        for (int i = 0; i < count; i++) {
            float3 d = p - ENC(16 + i * 2).xyz;
            float d2 = dot(d, d) + 0.6;
            float c = dot(d, toEye) / sqrt(d2);
            float ahead = max(c, 0.0);
            float back = max(-c, 0.0);
            float a2 = ahead * ahead;
            sum += ENC(17 + i * 2).xyz * ((0.1 + 1.3 * a2 * a2 * a2 + 0.22 * back * back) / d2);
        }
        return sum;
    }

    FxDrop fxDrop(FRAME_ARGS ENC_ARGS int id) {
        FxDrop o;
        o.world = float3(0.0, 0.0, 0.0);
        o.at = float2(0.0, 0.0);
        o.colour = float3(0.0, 0.0, 0.0);
        int slot = id / 24;
        int quad = (id % 24) / 6;
        int q = id % 6;
        float2 corner = float2(q == 1 || q == 2 || q == 4 ? 1.0 : -1.0, q == 2 || q == 4 || q == 5 ? 1.0 : 0.0);
        uint base = uint(slot) * 16u + uint(ENC(1).w) * 7919u;
        float size = fxDropRandom(base);
        size = mix(0.9, 3.3, size * size);
        bool drip = fxDropRandom(base + 1u) < ENC(2).z;
        size = drip ? 4.4 : size;
        float speed = 9.65 - 10.3 * exp(-0.6 * size);
        float span = ENC(0).y - ENC(1).x + 2.5;
        float travelled = F.eye.w * speed + fxDropRandom(base + 2u) * span;
        float cycle = floor(travelled / span);
        float fallen = travelled - cycle * span;
        uint seed = base + uint(int(cycle)) * 40503u;
        float turn = 2.0 * FX_PI * fxDropRandom(seed + 3u);
        float spread = fxDropRandom(seed + 4u);
        float r = drip ? ENC(0).w + 0.3 * (spread - 0.5) : sqrt(mix(ENC(1).z * ENC(1).z, ENC(0).w * ENC(0).w, spread));
        float ground = fxDropFloor(ENC_PASS r);
        float y = ENC(0).y - fallen;
        float3 place = float3(ENC(0).x + r * cos(turn), 0.0, ENC(0).z + r * sin(turn));
        float3 velocity = float3(ENC(2).x, -speed, ENC(2).y);
        float3 head;
        float strength = 1.0;
        if (y > ground) {
            if (quad > 0) {
                return o;
            }
            head = float3(place.x, y, place.z) + float3(ENC(2).x, 0.0, ENC(2).y) * (fallen / speed);
        } else {
            float age = (ground - y) / speed;
            float landed = (ENC(0).y - ground) / speed;
            float away = 2.0 * FX_PI * fxDropRandom(seed + 5u + uint(quad));
            float lift = sqrt(ENC(4).z) * (0.7 + 1.5 * fxDropRandom(seed + 9u + uint(quad))) * (0.55 + 0.17 * size);
            float outward = 0.25 + 0.75 * fxDropRandom(seed + 13u + uint(quad));
            velocity = float3(outward * cos(away), lift - 9.81 * age, outward * sin(away));
            float height = lift * age - 4.905 * age * age;
            if (height < 0.0 || age > 0.3 * ENC(4).z) {
                return o;
            }
            head = float3(place.x + ENC(2).x * landed + velocity.x * age, ground + height, place.z + ENC(2).y * landed + velocity.z * age);
            size *= 0.32 * ENC(4).z;
            strength = 1.4 * sqrt(ENC(4).z);
        }
        float3 toEye = F.eye.xyz - head;
        float dist = length(toEye);
        float close = smoothstep(ENC(2).w, ENC(2).w * 2.6, dist);
        if (close <= 0.0) {
            return o;
        }
        float3 streak = velocity * ENC(1).y;
        float3 side = cross(streak, toEye);
        side = side / max(length(side), 0.00001);
        float thin = size * 0.0005;
        float pixel = dist * 2.0 * F.forward.w * F.viewport.w;
        float wide = max(thin, 0.55 * pixel);
        o.world = head - streak * corner.y + side * (corner.x * wide);
        o.at = corner;
        o.colour = fxDropLight(ENC_PASS head, toEye / max(dist, 0.0001)) * (ENC(3).w * strength * close * thin / wide);
        return o;
    }

    float4 fxDropColour(FRAME_ARGS float3 world, float2 at, float3 colour) {
        float across = 1.0 - at.x * at.x;
        float along = smoothstep(0.0, 0.12, at.y) * (1.0 - smoothstep(0.55, 1.0, at.y));
        float shiver = 0.8 + 0.2 * sin(at.y * 21.0 + world.x * 40.0);
        return float4(colour * (across * along * shiver * fxFogKeep(F_PASS world)), 0.0);
    }
    """

    private static let metal = """
    struct FxRainOut {
        float4 clip [[position]];
        float3 world;
        float2 at;
        float3 colour [[flat]];
    };

    vertex FxRainOut fx_rain_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        FxDrop d = fxDrop(F, P, int(id));
        FxRainOut o;
        o.world = d.world;
        o.at = d.at;
        o.colour = d.colour;
        o.clip = dot(d.colour, float3(1.0)) > 0.0 ? F.viewProjection * float4(d.world, 1.0) : float4(2.0, 2.0, 2.0, 1.0);
        return o;
    }

    fragment float4 fx_rain_fragment(FxRainOut in [[stage_in]], constant Frame &F [[buffer(1)]]) {
        return fxDropColour(F, in.world, in.at, in.colour);
    }
    """

    private static let glsl = """
    #ifdef VERTEX_STAGE
    out vec3 fxWorld;
    out vec2 fxAt;
    flat out vec3 fxTint;
    void fx_rain_vertex() {
        FxDrop d = fxDrop(gl_VertexID);
        fxWorld = d.world;
        fxAt = d.at;
        fxTint = d.colour;
        gl_Position = dot(d.colour, vec3(1.0)) > 0.0 ? F.viewProjection * vec4(d.world, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec3 fxWorld;
    in vec2 fxAt;
    flat in vec3 fxTint;
    out vec4 result;
    void fx_rain_fragment() {
        result = fxDropColour(fxWorld, fxAt, fxTint);
    }
    #endif
    """
}
