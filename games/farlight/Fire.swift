import Foundation
import NumenHost
import NumenRender

final class Fireballs: Feature {
    struct Ball {
        var origin: numen.Vec3
        var velocity: numen.Vec3
        var start: Double
        var radius: Float
        var expansion: Float
        var cooling: Float
        var seed: Float
    }

    static let rows = 8
    static let limit = 8
    let life: Double = 6
    var sunColour = SIMD3<Float>(5.3, 5.1, 4.8)
    var ambient = SIMD3<Float>(0.012, 0.016, 0.024)
    var brightness: Float = 8
    private var balls: [Ball] = []
    private var blocks: [[Float]] = []
    private let lock = NSLock()
    private(set) var spawned = 0

    var slots: Set<FeatureSlot> { [.blended] }
    var metalSource: String { Fireballs.metal }
    var glslSource: String { Fireballs.glsl }

    func spawn(at origin: numen.Vec3, velocity: numen.Vec3, radius: Float, time: Double, seed: UInt32) {
        lock.lock()
        if balls.count >= Fireballs.limit { balls.removeFirst() }
        balls.append(Ball(origin: origin, velocity: velocity, start: time, radius: radius, expansion: radius * 0.9,
                          cooling: 0.6 + radius * 0.04, seed: Float(seed % 997) * 0.731))
        spawned += 1
        lock.unlock()
    }

    func active(at time: Double) -> Int {
        lock.lock()
        defer { lock.unlock() }
        return balls.filter { time - $0.start < life }.count
    }

    func prepare(_ time: Double) {
        lock.lock()
        balls.removeAll { time - $0.start > life }
        var made: [[Float]] = []
        for b in balls {
            let age = Float(max(time - b.start, 0))
            let burst = 1 - exp(-age / 0.22)
            let radius = b.radius * (0.3 + 0.7 * burst) + b.expansion * age
            let dilution = pow(b.radius / max(radius, 0.001), 3)
            let fade = 1 - smoothstep(Float(life) * 0.6, Float(life), age)
            let centre = numen.Vec3(x: b.origin.x + b.velocity.x * age, y: b.origin.y + b.velocity.y * age, z: b.origin.z + b.velocity.z * age)
            var row = [Float](repeating: 0, count: Fireballs.rows * 4)
            row[0] = centre.x; row[1] = centre.y; row[2] = centre.z; row[3] = radius
            row[4] = age; row[5] = b.cooling; row[6] = b.seed; row[7] = min(dilution, 1) * fade
            row[8] = sunColour.x; row[9] = sunColour.y; row[10] = sunColour.z; row[11] = brightness
            row[12] = ambient.x; row[13] = ambient.y; row[14] = ambient.z; row[15] = 26
            made.append(row)
        }
        blocks = made
        lock.unlock()
    }

    func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        lock.lock()
        let rows = blocks
        lock.unlock()
        guard !rows.isEmpty else { return }
        let pipeline = context.pipeline(vertex: "fb_vertex", fragment: "fb_fragment", blend: .premultiplied, depthTest: false, depthWrite: false)
        for r in rows {
            let bytes = context.bytes(r.count * 4) { pointer in
                r.withUnsafeBufferPointer { source in pointer.copyMemory(from: source.baseAddress!, byteCount: r.count * 4) }
            }
            context.draw(pipeline, vertexCount: 6, instanceCount: 1, bytes: [bytes], states: [])
        }
    }

    private func smoothstep(_ a: Float, _ b: Float, _ x: Float) -> Float {
        let t = min(max((x - a) / (b - a), 0), 1)
        return t * t * (3 - 2 * t)
    }

    static let body = """
    float fbHash(float3 p) {
        p = fract(p * 0.3183099 + float3(0.11, 0.17, 0.13));
        p *= 17.0;
        return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
    }

    float fbNoise(float3 x) {
        float3 i = floor(x);
        float3 f = fract(x);
        f = f * f * (3.0 - 2.0 * f);
        float a = mix(fbHash(i), fbHash(i + float3(1.0, 0.0, 0.0)), f.x);
        float b = mix(fbHash(i + float3(0.0, 1.0, 0.0)), fbHash(i + float3(1.0, 1.0, 0.0)), f.x);
        float c = mix(fbHash(i + float3(0.0, 0.0, 1.0)), fbHash(i + float3(1.0, 0.0, 1.0)), f.x);
        float d = mix(fbHash(i + float3(0.0, 1.0, 1.0)), fbHash(i + float3(1.0, 1.0, 1.0)), f.x);
        return mix(mix(a, b, f.y), mix(c, d, f.y), f.z);
    }

    float fbBillow(float3 p, int octaves) {
        float sum = 0.0;
        float amplitude = 0.5;
        float total = 0.0;
        for (int i = 0; i < octaves; i++) {
            sum += amplitude * abs(fbNoise(p) * 2.0 - 1.0);
            total += amplitude;
            amplitude *= 0.5;
            p = float3(p.y * 1.6 + p.z * 1.2, p.z * 1.6 - p.x * 1.2, p.x * 1.7 + 0.37) * 1.07;
        }
        return sum / total;
    }

    float fbPlanckAt(float lambda, float t) {
        float x = 14388.0 / (lambda * max(t, 200.0));
        if (x > 80.0) {
            return 0.0;
        }
        return 1.0 / (pow(lambda, 5.0) * (exp(x) - 1.0));
    }

    float3 fbBlackbody(float t) {
        float reference = fbPlanckAt(0.55, 2600.0);
        return float3(fbPlanckAt(0.61, t), fbPlanckAt(0.55, t), fbPlanckAt(0.465, t)) / reference;
    }

    float2 fbField(float3 q, float age, float seed, int octaves) {
        float r = length(q);
        if (r > 1.3) {
            return float2(0.0, 0.0);
        }
        float3 s = q * 2.1 + float3(seed * 7.1, seed * 3.7, seed * 5.3) + float3(0.0, 0.0, age * 0.45);
        float n = fbBillow(s, octaves);
        float shell = 1.0 - r + (0.55 - n) * 0.95;
        return float2(clamp(shell * 2.4, 0.0, 1.0) * (0.35 + 0.65 * (1.0 - n)), n);
    }

    float fbSceneDistance(FRAME_ARGS float3 direction, float depth) {
        if (depth >= 1.0) {
            return 1.0e9;
        }
        float ndcDepth = FB_DEPTH_NDC(depth);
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

    float4 fbMarch(FRAME_ARGS FB_ARGS float3 origin, float3 direction, float limit, float jitter) {
        float3 centre = B.v[0].xyz;
        float radius = max(B.v[0].w, 0.01);
        float age = B.v[1].x;
        float cooling = max(B.v[1].y, 0.05);
        float seed = B.v[1].z;
        float dense = B.v[1].w;
        float3 sun = B.v[2].xyz;
        float brightness = B.v[2].w;
        float3 ambient = B.v[3].xyz;
        int steps = int(B.v[3].w);
        float bound = radius * 1.3;
        float3 oc = origin - centre;
        float half_b = dot(oc, direction);
        float c = dot(oc, oc) - bound * bound;
        float disc = half_b * half_b - c;
        if (disc <= 0.0 || dense <= 0.0001) {
            return float4(0.0, 0.0, 0.0, 1.0);
        }
        float root = sqrt(disc);
        float enter = max(-half_b - root, 0.0);
        float leave = min(-half_b + root, limit);
        if (leave <= enter) {
            return float4(0.0, 0.0, 0.0, 1.0);
        }
        float stride = (leave - enter) / float(steps);
        float3 toward = normalize(F.sun.xyz);
        float heat = exp(-age / cooling);
        float core = 400.0 + 2400.0 * heat;
        float3 inner = fbBlackbody(core) * (brightness * 0.04 * heat);
        float sigma = 7.0 * dense / radius;
        float3 light = float3(0.0, 0.0, 0.0);
        float transmit = 1.0;
        for (int i = 0; i < steps; i++) {
            float t = enter + (float(i) + jitter) * stride;
            float3 p = origin + direction * t;
            float3 q = (p - centre) / radius;
            float2 field = fbField(q, age, seed, 3);
            float d = field.x;
            if (d < 0.002) {
                continue;
            }
            float r = length(q);
            float temperature = 400.0 + 2400.0 * heat * clamp(1.25 - r * r * 0.5, 0.2, 1.0) * (0.75 + 0.5 * (1.0 - field.y));
            float soot = 1.0 - smoothstep(900.0, 1500.0, temperature);
            float absorb = sigma * d * (0.2 + 0.8 * soot);
            float3 glow = fbBlackbody(temperature) * (brightness * d * dense * (1.0 - 0.7 * soot) * 2.0 / radius);
            float2 lit = fbField(q + toward * 0.3, age, seed, 1);
            float keep = exp(-lit.x * sigma * radius * 0.3 * 1.5);
            float3 smoke = float3(0.06, 0.055, 0.05) * (sun * keep * 0.25 + ambient + inner * exp(-r * 2.0));
            float hold = exp(-absorb * stride);
            light += transmit * (glow * stride + smoke * (1.0 - hold));
            transmit *= hold;
            if (transmit < 0.01) {
                break;
            }
        }
        return float4(light, transmit);
    }

    float4 fbPlace(FRAME_ARGS FB_ARGS int id) {
        float2 quad = float2(id == 1 || id == 2 || id == 4 ? 1.0 : -1.0, id == 2 || id == 4 || id == 5 ? 1.0 : -1.0);
        float2 screen = id == 0 ? float2(-1.0, -1.0) : (id == 1 ? float2(3.0, -1.0) : float2(-1.0, 3.0));
        float3 centre = B.v[0].xyz;
        float bound = max(B.v[0].w, 0.01) * 1.3;
        float3 toEye = F.eye.xyz - centre;
        float d = length(toEye);
        if (d < bound * 1.25) {
            return float4(screen, 1.0, 1.0);
        }
        float3 back = toEye / d;
        float3 side = normalize(cross(F.up.xyz, back));
        float3 lift = cross(back, side);
        float3 world = centre + back * bound + (side * quad.x + lift * quad.y) * (bound * 1.1);
        return F.viewProjection * float4(world, 1.0);
    }

    float fbPixelNoise(float2 pixel, float time) {
        return fract(sin(dot(pixel + float2(time * 61.0, time * 37.0), float2(12.9898, 78.233))) * 43758.5453);
    }
    """

    static let metal = """
    struct FbBlock {
        float4 v[\(rows)];
    };
    #define FB_ARGS constant FbBlock &B,
    #define FB_PASS B,
    #define FB_DEPTH_NDC(d) (d)

    struct FbScreen {
        float4 clip [[position]];
        float2 ndc [[center_no_perspective]];
    };
    \(body)
    vertex FbScreen fb_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant FbBlock &B [[buffer(3)]]) {
        float4 c = fbPlace(F, B, int(id));
        FbScreen o;
        o.clip = c;
        o.ndc = c.xy / c.w;
        return o;
    }
    fragment float4 fb_fragment(FbScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant FbBlock &B [[buffer(3)]],
                                depth2d<float> sceneDepth [[texture(5)]]) {
        float3 direction = viewRay(F, in.ndc);
        float limit = F.up.w > 0.5 ? 1.0e9 : fbSceneDistance(F, direction, sceneDepth.read(uint2(in.clip.xy)));
        float4 m = fbMarch(F, B, F.eye.xyz, direction, limit, fbPixelNoise(in.clip.xy, F.eye.w));
        return float4(m.xyz, 1.0 - m.w);
    }
    """

    static let glsl = """
    #define FB_ARGS
    #define FB_PASS
    #define FB_DEPTH_NDC(d) ((d) * 2.0 - 1.0)
    layout(std140) uniform FeatureBlock0 { vec4 v[\(rows)]; } B;
    \(body)
    #ifdef VERTEX_STAGE
    noperspective out vec2 fbNdc;
    void fb_vertex() {
        vec4 c = fbPlace(gl_VertexID);
        fbNdc = c.xy / c.w;
        gl_Position = c;
    }
    #endif
    #ifdef FRAGMENT_STAGE
    noperspective in vec2 fbNdc;
    out vec4 result;
    uniform sampler2D featureDepth;
    void fb_fragment() {
        float3 direction = viewRay(fbNdc);
        float limit = F.up.w > 0.5 ? 1.0e9 : fbSceneDistance(direction, texelFetch(featureDepth, ivec2(gl_FragCoord.xy), 0).x);
        float4 m = fbMarch(F.eye.xyz, direction, limit, fbPixelNoise(gl_FragCoord.xy, F.eye.w));
        result = float4(m.xyz, 1.0 - m.w);
    }
    #endif
    """
}
