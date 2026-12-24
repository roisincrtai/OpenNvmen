import Foundation
import NumenEffectsCore
import NumenHost

public struct Flame {
    public var position: SIMD3<Float>
    public var height: Float
    public var width: Float
    public var strength: Float
    public var heat: Float
    public var seed: Float
    public var lean: SIMD3<Float>

    public init(position: SIMD3<Float>, height: Float = 1, width: Float = 0.5, strength: Float = 1, heat: Float = 1, seed: Float = 0, lean: SIMD3<Float> = .zero) {
        self.position = position
        self.height = height
        self.width = width
        self.strength = strength
        self.heat = heat
        self.seed = seed
        self.lean = lean
    }
}

public final class Flames: Feature {
    public var flames: [Flame]
    private let packed = Locked<[Float]>([])
    private static let perDraw = (EffectsShading.rows - 1) / 3
    private static let floats = 12

    public init(_ flames: [Flame] = []) {
        self.flames = flames
    }

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String { EffectsShading.metal(Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glsl(Self.body, Self.glsl) }

    public func prepare(_ time: Double) {
        var out: [Float] = []
        out.reserveCapacity(flames.count * Self.floats)
        for f in flames where f.strength > 0.001 && f.height > 0.001 {
            out.append(contentsOf: [f.position.x, f.position.y, f.position.z, f.height, f.width, f.strength, f.seed, f.heat, f.lean.x, f.lean.y, f.lean.z, 0])
        }
        packed.store(out)
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let rows = packed.load()
        let count = rows.count / Self.floats
        guard count > 0 else { return }
        let pipeline = context.pipeline(vertex: "fx_flame_vertex", fragment: "fx_flame_fragment", blend: .additive, depthTest: true, depthWrite: false)
        for first in stride(from: 0, to: count, by: Self.perDraw) {
            let many = min(Self.perDraw, count - first)
            let block = EffectsSources.bytes(context, rows, from: first * Self.floats, count: many * Self.floats)
            context.draw(pipeline, vertexCount: many * 6, instanceCount: 1, bytes: [block], states: [])
        }
    }

    private static let body = """
    float3 fxFlameCorner(FRAME_ARGS float4 a, float4 b, float4 c, float2 corner) {
        float3 axis = normalize(float3(0.0, 1.0, 0.0) + c.xyz);
        float3 toEye = F.eye.xyz - a.xyz;
        float3 side = cross(axis, toEye);
        side = side / max(length(side), 0.0001);
        return a.xyz + side * (corner.x * b.x) + axis * (corner.y * a.w);
    }

    float4 fxFlameColour(FRAME_ARGS float3 world, float2 at, float3 look) {
        float t = F.eye.w;
        float x = at.x;
        float y = at.y;
        float seed = look.x * 13.7;
        float a = fxNoise3(float3(x * 1.2 + seed, y * 1.7 - t * 2.5, seed * 1.7 + t * 0.45));
        float b = fxNoise3(float3(x * 2.9 - seed, y * 3.4 - t * 4.2, seed * 2.3 + t * 0.9));
        float c = fxNoise3(float3(x * 6.3 + seed, y * 6.4 - t * 6.6, seed + t * 1.5));
        float loose = smoothstep(0.0, 0.8, y);
        float bent = x + (a * 0.45 + b * 0.2) * loose;
        float wide = 0.66 * sqrt(clamp(y * 4.0 + 0.16, 0.0, 1.0)) * pow(max(1.0 - y, 0.0), 0.75);
        float shape = 1.0 - abs(bent) / max(wide, 0.001) + (b * 0.55 + c * 0.4) * (0.25 + 1.1 * y);
        float flame = smoothstep(0.0, 0.8, shape) * (1.0 - smoothstep(0.5, 0.98, y + a * 0.3)) * smoothstep(0.0, 0.06, y);
        float heat = clamp(flame * (1.04 - 0.5 * y) * look.z, 0.0, 1.0);
        return float4(fxBlackbody(heat) * (look.y * fxFogKeep(F_PASS world)), 0.0);
    }
    """

    private static let metal = """
    struct FxFlameOut {
        float4 clip [[position]];
        float3 world;
        float2 at;
        float3 look [[flat]];
    };

    vertex FxFlameOut fx_flame_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant FxBlock &E [[buffer(3)]]) {
        uint k = id / 6u;
        uint q = id % 6u;
        float2 corner = float2(q == 1u || q == 2u || q == 4u ? 1.0 : -1.0, q == 2u || q == 4u || q == 5u ? 1.0 : 0.0);
        float4 b = E.v[k * 3u + 1u];
        FxFlameOut o;
        o.world = fxFlameCorner(F, E.v[k * 3u], b, E.v[k * 3u + 2u], corner);
        o.at = corner;
        o.look = float3(b.z, b.y, b.w);
        o.clip = F.viewProjection * float4(o.world, 1.0);
        return o;
    }

    fragment float4 fx_flame_fragment(FxFlameOut in [[stage_in]], constant Frame &F [[buffer(1)]]) {
        return fxFlameColour(F, in.world, in.at, in.look);
    }
    """

    private static let glsl = """
    #ifdef VERTEX_STAGE
    out vec3 fxWorld;
    out vec2 fxAt;
    flat out vec3 fxLook;
    void fx_flame_vertex() {
        int k = gl_VertexID / 6;
        int q = gl_VertexID % 6;
        vec2 corner = vec2(q == 1 || q == 2 || q == 4 ? 1.0 : -1.0, q == 2 || q == 4 || q == 5 ? 1.0 : 0.0);
        vec4 b = E.v[k * 3 + 1];
        fxWorld = fxFlameCorner(E.v[k * 3], b, E.v[k * 3 + 2], corner);
        fxAt = corner;
        fxLook = vec3(b.z, b.y, b.w);
        gl_Position = F.viewProjection * vec4(fxWorld, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec3 fxWorld;
    in vec2 fxAt;
    flat in vec3 fxLook;
    out vec4 result;
    void fx_flame_fragment() {
        result = fxFlameColour(fxWorld, fxAt, fxLook);
    }
    #endif
    """
}
