import Foundation
import NvmenEffectsCore
import NvmenHost

private func rowsBlock(_ context: FeatureContext, _ rows: [SIMD4<Float>]) -> FeatureBytes {
    let count = EffectsShading.encounterRows
    return context.bytes(count * 16) { pointer in
        pointer.initializeMemory(as: SIMD4<Float>.self, repeating: .zero, count: count)
        rows.withUnsafeBufferPointer { pointer.copyMemory(from: $0.baseAddress!, byteCount: min(rows.count, count) * 16) }
    }
}

public struct NebulaStar {
    public var position: SIMD3<Float>
    public var radius: Float
    public var colour: SIMD3<Float>

    public init(position: SIMD3<Float>, radius: Float, colour: SIMD3<Float>) {
        self.position = position
        self.radius = radius
        self.colour = colour
    }
}

public final class DeepSpace: Feature {
    public static let maximumStars = 6

    public var light = SIMD3<Float>(0.4, 0.6, -0.7)
    public var lightColour = SIMD3<Float>(1, 0.92, 0.84)
    public var disc: Float = 1
    public var stars: Float = 1
    public var band = SIMD3<Float>(0.25, 0.9, -0.35)
    public var bandStrength: Float = 1
    public var density: Float = 1.0 / 2200
    public var scale: Float = 1.0 / 5200
    public var coverage: Float = 0.3
    public var floor: Float = -2600
    public var thickness: Float = 2600
    public var brightness: Float = 1
    public var reach: Float = 90000
    public var inner = SIMD3<Float>(0.95, 0.24, 0.3)
    public var outer = SIMD3<Float>(0.12, 0.5, 0.62)
    public var dust = SIMD3<Float>(0.34, 0.2, 0.13)
    public var glowing: [NebulaStar] = []
    public var drift = SIMD3<Float>(0, 0, 0)
    public var seed: Float = 0
    public var clearing: Float = 0
    public var steps = 54
    public var resolution: Float = 0.36
    public var flash = SIMD4<Float>(0, 0, 0, 0)
    public var motes: Int = 0
    public var moteBox: Float = 260
    public var moteSize: Float = 0.05
    public var moteBrightness: Float = 1
    public var travel = SIMD3<Float>(0, 0, 0)
    private let rows = Locked<[SIMD4<Float>]>([])
    private let name: String

    public init(name: String = "deepspace") {
        self.name = name
    }

    public var slots: Set<FeatureSlot> { [.sky, .offscreen, .blended] }
    public var metalSource: String { EffectsShading.metalEncounter(EffectsShading.screenMetal, EffectsShading.depthBody, Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glslEncounter(EffectsShading.screenGLSL, EffectsShading.depthBody, Self.body, Self.glsl) }

    public func prepare(_ time: Double) {
        let l = light / max((light * light).sum().squareRoot(), 1e-6), b = band / max((band * band).sum().squareRoot(), 1e-6)
        var r: [SIMD4<Float>] = [
            SIMD4(l, disc), SIMD4(lightColour, stars), SIMD4(b, bandStrength), SIMD4(density, scale, coverage, floor),
            SIMD4(thickness, brightness, reach, Float(steps)), SIMD4(inner, seed), SIMD4(outer, Float(min(glowing.count, Self.maximumStars))), SIMD4(dust, clearing),
            SIMD4(drift, 0), flash, SIMD4(travel, moteBox), SIMD4(moteSize, moteBrightness, 0, 0),
        ]
        for k in 0..<Self.maximumStars { r.append(k < glowing.count ? SIMD4(glowing[k].position, glowing[k].radius) : .zero) }
        for k in 0..<Self.maximumStars { r.append(k < glowing.count ? SIMD4(glowing[k].colour, 0) : .zero) }
        rows.store(r)
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let block = rowsBlock(context, rows.load())
        switch slot {
        case .sky:
            let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_deep_sky", blend: .opaque, depthTest: true, depthWrite: false)
            context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block], states: [])
        case .offscreen:
            let small = context.target(name, format: .rgba16Float, scale: resolution)
            let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_deep_march", blend: .opaque, depthTest: false, depthWrite: false)
            context.draw(pipeline, into: small, clear: SIMD4<Float>(0, 0, 0, 1), vertexCount: 3, instanceCount: 1, bytes: [block], states: [], textures: [])
        case .blended:
            let small = context.target(name, format: .rgba16Float, scale: resolution)
            let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_deep_over", blend: .premultiplied, depthTest: false, depthWrite: false)
            context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block], states: [], textures: [small])
            if motes > 0 {
                let specks = context.pipeline(vertex: "fx_mote_vertex", fragment: "fx_mote_fragment", blend: .additive, depthTest: true, depthWrite: false)
                context.draw(specks, vertexCount: motes * 6, instanceCount: 1, bytes: [block], states: [])
            }
        default:
            break
        }
    }

    private static let body = """
    float fxStarLayer(float3 d, float cells, float share, float sharp, uint salt) {
        float3 p = d * cells;
        float3 cell = floor(p);
        uint h = fxMix(uint(int(cell.x)) * 73856093u ^ fxMix(uint(int(cell.y)) * 19349663u ^ fxMix(uint(int(cell.z)) * 83492791u + salt)));
        if (fxUnit(h) > share) {
            return 0.0;
        }
        float3 at = cell + float3(0.25, 0.25, 0.25) + 0.5 * float3(fxUnit(fxMix(h + 1u)), fxUnit(fxMix(h + 2u)), fxUnit(fxMix(h + 3u)));
        float3 way = normalize(at);
        float away = length(cross(d, way)) * sharp;
        float power = fxUnit(fxMix(h + 4u));
        return exp(-away * away) * (0.12 + 2.6 * power * power * power * power * power);
    }

    float3 fxStarTint(float3 d, float cells, uint salt) {
        float3 cell = floor(d * cells);
        uint h = fxMix(uint(int(cell.x)) * 73856093u ^ fxMix(uint(int(cell.y)) * 19349663u ^ fxMix(uint(int(cell.z)) * 83492791u + salt)));
        float t = fxUnit(fxMix(h + 5u));
        return t < 0.55 ? mix(float3(1.0, 0.72, 0.48), float3(1.0, 0.95, 0.88), t / 0.55) : mix(float3(1.0, 0.97, 0.95), float3(0.58, 0.74, 1.0), (t - 0.55) / 0.45);
    }

    float3 fxDeepSky(FRAME_ARGS ENC_ARGS float3 d) {
        float sharp = F.viewport.y / max(F.forward.w, 0.05) * 0.62;
        float across = dot(d, ENC(2).xyz);
        float cloud = fxFbm3(d * 3.1 + float3(ENC(5).w, 2.0, 7.0), 5);
        float lanes = fxFbm3(d * 7.3 + float3(1.0, ENC(5).w, 3.0) + cloud * 0.8, 5);
        float bandGlow = exp(-(across + cloud * 0.09) * (across + cloud * 0.09) * 26.0) * ENC(2).w;
        float dark = smoothstep(0.02, 0.38, lanes + 0.25 * exp(-across * across * 160.0));
        float3 c = mix(float3(0.10, 0.13, 0.22), float3(0.42, 0.33, 0.26), exp(-across * across * 90.0)) * (bandGlow * 0.11 * (0.55 + 0.9 * max(cloud + 0.35, 0.0)) * (1.0 - 0.86 * dark));
        float crowd = 1.0 + 2.2 * bandGlow * (1.0 - 0.8 * dark);
        c += fxStarTint(d, 46.0, 11u) * (fxStarLayer(d, 46.0, 0.10, sharp, 11u) * 2.6);
        c += fxStarTint(d, 105.0, 23u) * (fxStarLayer(d, 105.0, 0.07 * crowd, sharp, 23u) * 0.9);
        c += fxStarTint(d, 210.0, 37u) * (fxStarLayer(d, 210.0, 0.055 * crowd, sharp, 37u) * 0.34);
        c *= ENC(1).w;
        float mu = clamp(dot(d, ENC(0).xyz), -1.0, 1.0);
        float away = sqrt(max(2.0 - 2.0 * mu, 0.0));
        float disc = smoothstep(0.0098, 0.0082, away);
        float glow = 0.0011 / (away * away + 0.00022) + 0.012 / (away + 0.05);
        c += ENC(1).xyz * (ENC(0).w * (disc * 120.0 + glow));
        return c;
    }

    float fxGasCoarse(ENC_ARGS float3 p) {
        float3 q = (p + ENC(8).xyz) * ENC(3).y + float3(ENC(5).w, 0.0, -ENC(5).w * 0.7);
        q += 0.34 * sin(q.zxy * 1.9 + float3(1.3, 4.1, 2.2)) + 0.13 * sin(q.yzx * 4.7 + float3(0.4, 2.0, 5.1));
        float h = (p.y - ENC(3).w) / ENC(4).x;
        float tall = fxNoise3(float3(q.x * 0.9, 0.35 * q.y, q.z * 0.9) + float3(9.0, 3.0, 5.0));
        float deep = 1.0 - smoothstep(-1.0, 0.75 + 1.1 * tall, h);
        float cover = ENC(3).z * (0.35 + 0.65 * smoothstep(-0.25, 0.4, tall)) + 0.5 * deep;
        if (cover < 0.13) {
            return 0.0;
        }
        float n = 0.5 + 0.5 * fxFbm3(q, 3);
        return clamp((n - (1.0 - cover)) / 0.32, 0.0, 1.0);
    }

    float fxGas(ENC_ARGS float3 p, float away) {
        float d = fxGasCoarse(ENC_PASS p);
        if (d <= 0.0 || d >= 0.995) {
            return d;
        }
        float3 q = (p + ENC(8).xyz) * (ENC(3).y * 6.3);
        q += 0.4 * sin(q.yzx * 1.3 + float3(2.0, 0.7, 4.4));
        float wisp = 1.0 - abs(fxFbm3(q, away < 26000.0 ? 4 : 2)) * 2.0;
        float ragged = 0.62 * (1.0 - 0.8 * smoothstep(16000.0, 60000.0, away));
        return clamp(d - (1.0 - d) * (0.08 + ragged * clamp(wisp, 0.0, 1.0)), 0.0, 1.0);
    }

    float fxWoven(float2 pixel, float time) {
        float2 at = pixel + 5.588238 * float(int(time * 60.0) % 64);
        return fract(52.9829189 * fract(dot(at, float2(0.06711056, 0.00583715))));
    }

    float4 fxDeepMarch(FRAME_ARGS ENC_ARGS float3 direction, float limit, float jitter) {
        int steps = int(ENC(4).w);
        float reach = ENC(4).z;
        float first = 120.0;
        float ratio = pow(reach / first, 1.0 / float(steps));
        float3 toLight = ENC(0).xyz;
        float mu = dot(direction, toLight);
        float phase = 0.55 + 1.9 * pow(clamp(0.5 + 0.5 * mu, 0.0, 1.0), 9.0);
        float tap = 0.17 / ENC(3).y;
        float3 light = float3(0.0, 0.0, 0.0);
        float keepAll = 1.0;
        float near = 0.0;
        float edge = first;
        int lamps = int(ENC(6).w);
        for (int i = 0; i < steps; i++) {
            float far = min(edge, limit);
            float span = far - near;
            if (span <= 0.0) {
                break;
            }
            float t = near + span * jitter;
            float3 p = F.eye.xyz + direction * t;
            float d = fxGas(ENC_PASS p, t);
            if (ENC(7).w > 0.0) {
                d *= smoothstep(0.25 * ENC(7).w, ENC(7).w, t);
            }
            if (d > 0.002) {
                float veil = fxGasCoarse(ENC_PASS p + toLight * tap) * (keepAll > 0.35 ? 1.0 : 1.7);
                if (keepAll > 0.35) {
                    veil += 0.7 * fxGasCoarse(ENC_PASS p + toLight * (tap * 2.6));
                }
                float open = exp(-2.3 * veil);
                float thin = 1.0 - smoothstep(0.0, 0.42, d);
                float3 gas = mix(ENC(5).xyz, ENC(6).xyz, thin);
                float3 glow = gas * ((0.10 + 1.15 * open) * (0.35 + 0.65 * (1.0 - d * 0.75)));
                glow += ENC(7).xyz * ENC(1).xyz * (phase * open * 0.75);
                for (int k = 0; k < lamps; k++) {
                    float3 to = ENC(12 + k).xyz - p;
                    float r2 = dot(to, to) / (ENC(12 + k).w * ENC(12 + k).w);
                    glow += ENC(18 + k).xyz * mix(gas, float3(0.8, 0.8, 0.8), 0.45) * (exp(-r2 * 0.12) / (0.06 + r2));
                }
                if (ENC(9).w > 0.0) {
                    float3 to = ENC(9).xyz - p;
                    glow += float3(0.62, 0.72, 1.0) * (ENC(9).w * open * 0.5 / (0.5 + dot(to, to) * 1.6e-6));
                }
                float keep = exp(-d * ENC(3).x * span);
                float fade = 1.0 - smoothstep(0.55, 1.0, t / reach);
                light += glow * (keepAll * (1.0 - keep) * ENC(4).y * fade);
                keepAll *= mix(1.0, keep, fade);
                if (keepAll < 0.02) {
                    break;
                }
            }
            if (far >= limit) {
                break;
            }
            near = far;
            edge = far * ratio;
        }
        return float4(light, keepAll);
    }

    struct FxMote {
        float4 clip;
        float2 at;
        float light;
    };

    FxMote fxMote(FRAME_ARGS ENC_ARGS int id) {
        int k = id / 6;
        int q = id - k * 6;
        float2 corner = float2(q == 1 || q == 2 || q == 4 ? 1.0 : -1.0, q == 2 || q == 4 || q == 5 ? 1.0 : -1.0);
        float box = ENC(10).w;
        float3 seat = float3(fxRandom(7u, uint(k), 0u, 1u), fxRandom(7u, uint(k), 0u, 2u), fxRandom(7u, uint(k), 0u, 3u)) * box;
        float3 local = seat - F.eye.xyz;
        local = local - box * floor(local / box) - 0.5 * box;
        float dist = length(local);
        float3 trail = ENC(10).xyz;
        float3 across = cross(local, trail);
        float wide = length(across);
        float pixel = dist * 2.0 * F.forward.w * F.viewport.w;
        float size = ENC(11).x * (0.4 + 1.6 * fxRandom(7u, uint(k), 0u, 4u));
        float shown = max(size, pixel * 0.75);
        across = wide > 0.0001 ? across / wide : F.right.xyz;
        float run = length(trail);
        float3 along = run > 0.0001 ? trail / run : F.up.xyz;
        float3 world = F.eye.xyz + local + across * (corner.x * shown) + along * (corner.y * (shown + run * 0.5));
        FxMote o;
        o.clip = F.viewProjection * float4(world, 1.0);
        o.at = corner;
        float dim = (size * size) / (shown * shown) * shown / (shown + run * 0.5);
        o.light = ENC(11).y * dim * smoothstep(0.5 * box, 0.3 * box, dist) * smoothstep(2.0, 8.0, dist);
        return o;
    }
    """

    private static let metal = """
    struct FxMoteOut {
        float4 clip [[position]];
        float2 at;
        float light;
    };

    fragment float4 fx_deep_sky(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        return float4(fxDeepSky(F, P, viewRay(F, in.ndc)), 1.0);
    }

    fragment float4 fx_deep_march(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]], depth2d<float> sceneDepth [[texture(5)]]) {
        float3 direction = viewRay(F, in.ndc);
        float2 size = float2(float(sceneDepth.get_width()), float(sceneDepth.get_height()));
        uint2 at = uint2(float2(in.ndc.x * 0.5 + 0.5, 0.5 - in.ndc.y * 0.5) * size);
        float limit = fxSceneDistance(F, direction, sceneDepth.read(at));
        return fxDeepMarch(F, P, direction, limit, fxWoven(in.clip.xy, F.eye.w));
    }

    fragment float4 fx_deep_over(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]], depth2d<float> sceneDepth [[texture(5)]],
                                 texture2d<float> small [[texture(7)]]) {
        float3 direction = viewRay(F, in.ndc);
        float2 full = float2(float(sceneDepth.get_width()), float(sceneDepth.get_height()));
        float2 half_ = float2(float(small.get_width()), float(small.get_height()));
        float2 at = float2(in.ndc.x * 0.5 + 0.5, 0.5 - in.ndc.y * 0.5);
        float mine = fxSceneDistance(F, direction, sceneDepth.read(uint2(in.clip.xy)));
        float2 g = at * half_ - 0.5;
        float2 base = floor(g);
        float2 f = g - base;
        float4 sum = float4(0.0);
        float total = 0.0;
        for (int j = -1; j <= 2; j++) {
            for (int i = -1; i <= 2; i++) {
                float2 c = clamp(base + float2(float(i), float(j)), float2(0.0), half_ - 1.0);
                float2 middle = (c + 0.5) / half_;
                float other = fxSceneDistance(F, direction, sceneDepth.read(uint2(min(middle * full, full - 1.0))));
                float2 away = float2(float(i), float(j)) - f;
                float w = exp(-dot(away, away) * 0.5) * (abs(min(other, 60000.0) - min(mine, 60000.0)) < 0.18 * min(mine, 60000.0) + 1.0 ? 1.0 : 0.0005);
                sum += small.read(uint2(c)) * w;
                total += w;
            }
        }
        sum /= total;
        return float4(sum.xyz, 1.0 - sum.w);
    }

    vertex FxMoteOut fx_mote_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        FxMote m = fxMote(F, P, int(id));
        FxMoteOut o;
        o.clip = m.clip;
        o.at = m.at;
        o.light = m.light;
        return o;
    }

    fragment float4 fx_mote_fragment(FxMoteOut in [[stage_in]], constant float4 *P [[buffer(3)]]) {
        float r = dot(in.at, in.at);
        return float4(P[1].xyz * (in.light * max(1.0 - r, 0.0)), 0.0);
    }
    """

    private static let glsl = """
    #ifdef VERTEX_STAGE
    out vec2 fxAt;
    out float fxLight;
    void fx_mote_vertex() {
        FxMote m = fxMote(gl_VertexID);
        gl_Position = m.clip;
        fxAt = m.at;
        fxLight = m.light;
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxAt;
    in float fxLight;
    uniform sampler2D featureDepth;
    uniform sampler2D featureTexture0;

    void fx_deep_sky() {
        result = vec4(fxDeepSky(viewRay(fxNdc)), 1.0);
    }

    void fx_deep_march() {
        vec3 direction = viewRay(fxNdc);
        ivec2 at = ivec2((fxNdc * 0.5 + 0.5) * vec2(textureSize(featureDepth, 0)));
        float limit = fxSceneDistance(direction, texelFetch(featureDepth, at, 0).x);
        result = fxDeepMarch(direction, limit, fxWoven(gl_FragCoord.xy, F.eye.w));
    }

    void fx_deep_over() {
        vec3 direction = viewRay(fxNdc);
        vec2 full = vec2(textureSize(featureDepth, 0));
        vec2 small = vec2(textureSize(featureTexture0, 0));
        vec2 at = fxNdc * 0.5 + 0.5;
        float mine = fxSceneDistance(direction, texelFetch(featureDepth, ivec2(gl_FragCoord.xy), 0).x);
        vec2 g = at * small - 0.5;
        vec2 base = floor(g);
        vec2 f = g - base;
        vec4 sum = vec4(0.0);
        float total = 0.0;
        for (int j = -1; j <= 2; j++) {
            for (int i = -1; i <= 2; i++) {
                vec2 c = clamp(base + vec2(float(i), float(j)), vec2(0.0), small - 1.0);
                vec2 middle = (c + 0.5) / small;
                float other = fxSceneDistance(direction, texelFetch(featureDepth, ivec2(min(middle * full, full - 1.0)), 0).x);
                vec2 away = vec2(float(i), float(j)) - f;
                float w = exp(-dot(away, away) * 0.5) * (abs(min(other, 60000.0) - min(mine, 60000.0)) < 0.18 * min(mine, 60000.0) + 1.0 ? 1.0 : 0.0005);
                sum += texelFetch(featureTexture0, ivec2(c), 0) * w;
                total += w;
            }
        }
        sum /= total;
        result = vec4(sum.xyz, 1.0 - sum.w);
    }

    void fx_mote_fragment() {
        float r = dot(fxAt, fxAt);
        result = vec4(ENC(1).xyz * (fxLight * max(1.0 - r, 0.0)), 0.0);
    }
    #endif
    """
}

public struct Thruster {
    public var position: SIMD3<Float>
    public var direction: SIMD3<Float>
    public var radius: Float
    public var length: Float
    public var colour: SIMD3<Float>
    public var power: Float

    public init(position: SIMD3<Float>, direction: SIMD3<Float>, radius: Float, length: Float, colour: SIMD3<Float>, power: Float = 1) {
        self.position = position
        self.direction = direction
        self.radius = radius
        self.length = length
        self.colour = colour
        self.power = power
    }
}

public struct Beacon {
    public var position: SIMD3<Float>
    public var size: Float
    public var colour: SIMD3<Float>

    public init(position: SIMD3<Float>, size: Float, colour: SIMD3<Float>) {
        self.position = position
        self.size = size
        self.colour = colour
    }
}

public final class Thrusters: Feature {
    public var plumes: [Thruster] = []
    public var beacons: [Beacon] = []
    private let rows = Locked<(rows: [SIMD4<Float>], plumes: Int, beacons: Int)>(([], 0, 0))
    private static let most = 300

    public init() {}

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String { EffectsShading.metalEncounter(Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glslEncounter(Self.body, Self.glsl) }

    public func prepare(_ time: Double) {
        let a = plumes.prefix(Self.most / 2), b = beacons.prefix(Self.most / 2)
        var r: [SIMD4<Float>] = [SIMD4(Float(a.count), 0, 0, 0)]
        for p in a { r += [SIMD4(p.position, p.radius), SIMD4(p.direction, p.length), SIMD4(p.colour, p.power)] }
        for b in b { r += [SIMD4(b.position, b.size), .zero, SIMD4(b.colour, 1)] }
        rows.store((r, a.count, b.count))
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let now = rows.load(), total = now.plumes * 2 + now.beacons
        guard total > 0 else { return }
        let pipeline = context.pipeline(vertex: "fx_plume_vertex", fragment: "fx_plume_fragment", blend: .additive, depthTest: true, depthWrite: false)
        context.draw(pipeline, vertexCount: total * 6, instanceCount: 1, bytes: [rowsBlock(context, now.rows)], states: [])
    }

    private static let body = """
    struct FxPlume {
        float4 clip;
        float2 at;
        float3 colour;
        float2 kind;
    };

    FxPlume fxPlume(FRAME_ARGS ENC_ARGS int id) {
        int k = id / 6;
        int q = id - k * 6;
        float2 corner = float2(q == 1 || q == 2 || q == 4 ? 1.0 : -1.0, q == 2 || q == 4 || q == 5 ? 1.0 : -1.0);
        int count = int(ENC(0).x + 0.5);
        FxPlume o;
        bool ribbon = k < count;
        int item = ribbon ? k : k - count;
        float4 a = ENC(1 + item * 3);
        float4 b = ENC(2 + item * 3);
        float4 c = ENC(3 + item * 3);
        bool engine = item < count;
        float3 world;
        float3 toEye = F.eye.xyz - a.xyz;
        float dist = max(length(toEye), 0.001);
        toEye = toEye / dist;
        if (ribbon) {
            float3 side = cross(b.xyz, toEye);
            float s = length(side);
            side = s > 0.0001 ? side / s : F.right.xyz;
            float along = 0.5 + 0.5 * corner.y;
            float wide = a.w * (1.35 + 1.5 * along);
            world = a.xyz + b.xyz * (along * b.w * (0.35 + 0.65 * c.w)) + side * (corner.x * wide);
            o.at = float2(corner.x, along);
            o.colour = c.xyz * (c.w * smoothstep(0.02, 0.3, s));
            o.kind = float2(0.0, float(item) * 7.31);
        } else {
            float size = engine ? a.w * 3.6 : a.w;
            float facing = engine ? smoothstep(-0.25, 0.55, dot(b.xyz, toEye)) : 1.0;
            float pixel = dist * 2.0 * F.forward.w * F.viewport.w;
            float shown = max(size, pixel * 2.5);
            float lift = engine ? 0.0 : min(a.w * 0.12, 3.0);
            world = a.xyz + toEye * lift + F.right.xyz * (corner.x * shown) + F.up.xyz * (corner.y * shown);
            o.at = corner;
            o.colour = c.xyz * (c.w * facing * (size * size) / (shown * shown));
            o.kind = float2(engine ? 1.0 : 2.0, float(item) * 3.17);
        }
        o.clip = F.viewProjection * float4(world, 1.0);
        return o;
    }

    float4 fxPlumeColour(FRAME_ARGS float2 at, float3 colour, float2 kind) {
        float t = F.eye.w;
        if (kind.x < 0.5) {
            float u = at.y;
            float flow = fxNoise3(float3(at.x * 3.0 + kind.y, u * 9.0 - t * 14.0, t * 3.0 + kind.y));
            float x = at.x * (1.35 + 1.5 * u) * (1.0 + 0.10 * flow);
            float body = 0.62 + 0.75 * u;
            float shell = exp(-x * x / (body * body) * 2.6);
            float waist = 0.30 + 0.16 * abs(sin(u * 26.0 - 0.4));
            float core = exp(-x * x / (waist * waist) * 2.0);
            float shock = pow(0.5 + 0.5 * cos(u * 52.0 - 0.8), 3.0) * exp(-u * 5.5);
            float fade = (1.0 - smoothstep(0.35, 1.0, u)) * exp(-u * 2.3) * smoothstep(0.0, 0.015, u);
            float beat = 0.93 + 0.07 * sin(t * 71.0 + kind.y);
            float3 c = colour * (shell * 0.55) + mix(colour, float3(1.0, 1.0, 1.0), 0.6) * (core * (1.5 + 3.4 * shock));
            float edge = 1.0 - smoothstep(0.82, 1.0, abs(at.x));
            return float4(c * (fade * beat * edge * (0.9 + 0.25 * flow)), 0.0);
        }
        float r = length(at);
        if (r >= 1.0) {
            return float4(0.0, 0.0, 0.0, 0.0);
        }
        float rim = (1.0 - r) * (1.0 - r);
        float halo = 0.012 / (r * r + 0.012);
        float cross_ = kind.x > 1.5 ? 0.0 : 0.25 * exp(-abs(at.y) * 60.0) * rim;
        return float4(colour * (rim * (halo * 2.2 + 0.05) + cross_), 0.0);
    }
    """

    private static let metal = """
    struct FxPlumeOut {
        float4 clip [[position]];
        float2 at;
        float3 colour;
        float2 kind [[flat]];
    };

    vertex FxPlumeOut fx_plume_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        FxPlume d = fxPlume(F, P, int(id));
        FxPlumeOut o;
        o.clip = d.clip;
        o.at = d.at;
        o.colour = d.colour;
        o.kind = d.kind;
        return o;
    }

    fragment float4 fx_plume_fragment(FxPlumeOut in [[stage_in]], constant Frame &F [[buffer(1)]]) {
        return fxPlumeColour(F, in.at, in.colour, in.kind);
    }
    """

    private static let glsl = """
    #ifdef VERTEX_STAGE
    out vec2 fxAt;
    out vec3 fxTint;
    flat out vec2 fxKind;
    void fx_plume_vertex() {
        FxPlume d = fxPlume(gl_VertexID);
        gl_Position = d.clip;
        fxAt = d.at;
        fxTint = d.colour;
        fxKind = d.kind;
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxAt;
    in vec3 fxTint;
    flat in vec2 fxKind;
    out vec4 result;
    void fx_plume_fragment() {
        result = fxPlumeColour(fxAt, fxTint, fxKind);
    }
    #endif
    """
}
