import AppKit
import Foundation
import NumenEffectsCore
import NumenHost

public final class Lettering: Feature {
    public struct Style {
        public var forming = 2.0
        public var leaving = 1.6
        public var wind = SIMD2<Float>(0.75, 0.22)
        public var swirl: Float = 1
        public var brightness: Float = 1.25
        public var flame: Float = 0

        public init() {}
    }

    private struct Word {
        var first = 0
        var count = 0
        var style = Style()
        var shown = -1.0
        var hidden = Double.infinity
    }

    public static let referenceHeight = 1406.0

    private var points: [Float] = []
    private var words: [String: Word] = [:]
    private var order: [String] = []
    private var exposed: Float = 1
    private let lock = NSLock()
    private let name: String

    public init(name: String = "lettering") { self.name = name }

    public var exposure: Float {
        get { lock.withLock { exposed } }
        set { lock.withLock { exposed = newValue } }
    }

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String { EffectsShading.metalEncounter(Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glslEncounter(Self.body, Self.glsl) }

    public static var now: Double { ProcessInfo.processInfo.systemUptime }

    public func add(_ id: String, size: SIMD2<Double>, centre: SIMD2<Float>, spacing: Double = 1.7, style: Style = Style(), draw: (NSSize) -> Void) {
        let width = max(Int(size.x * Self.referenceHeight), 2), height = max(Int(size.y * Self.referenceHeight), 2)
        var pixels = [UInt8](repeating: 0, count: width * height * 4)
        pixels.withUnsafeMutableBytes { raw in
            guard let context = CGContext(data: raw.baseAddress, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4,
                                          space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return }
            NSGraphicsContext.saveGraphicsState()
            NSGraphicsContext.current = NSGraphicsContext(cgContext: context, flipped: false)
            draw(NSSize(width: width, height: height))
            NSGraphicsContext.restoreGraphicsState()
        }
        func linear(_ byte: UInt8) -> Float { pow(Float(byte) / 255, 2.2) }
        var made: [Float] = [], random = SystemRandomNumberGenerator(), y = 0.0
        let unit = Float(1 / Self.referenceHeight)
        while y < Double(height) {
            var x = 0.0
            while x < Double(width) {
                let px = min(max(x + Double.random(in: -0.4...0.4, using: &random) * spacing, 0), Double(width - 1))
                let py = min(max(y + Double.random(in: -0.4...0.4, using: &random) * spacing, 0), Double(height - 1))
                let at = (Int(py) * width + Int(px)) * 4
                if pixels[at + 3] > 40 {
                    made += [centre.x + (Float(px) - Float(width) / 2) * unit, centre.y + (Float(height) / 2 - Float(py)) * unit, Float(spacing) * 1.15 * unit,
                             Float.random(in: 0..<1, using: &random),
                             linear(pixels[at]), linear(pixels[at + 1]), linear(pixels[at + 2]), Float(px) / Float(width)]
                }
                x += spacing
            }
            y += spacing
        }
        lock.withLock {
            var word = Word()
            word.first = points.count / 8
            word.count = made.count / 8
            word.style = style
            points += made
            if words[id] == nil { order.append(id) }
            words[id] = word
        }
    }

    public func add(_ id: String, text: String, font: NSFont, colour: NSColor, centre: SIMD2<Float>, tracking: Double = 0, spacing: Double = 1.7, style: Style = Style()) {
        let string = NSAttributedString(string: text, attributes: [.font: font, .foregroundColor: colour, .kern: tracking])
        let box = string.size()
        add(id, size: SIMD2(box.width + 8, box.height + 8) / Self.referenceHeight, centre: centre, spacing: spacing, style: style) { _ in string.draw(at: NSPoint(x: 4, y: 4)) }
    }

    public func add(_ id: String, inscription text: String, height: Double, colour: NSColor, centre: SIMD2<Float>, tracking: Double = 0.2, depth: Double = 0.55, spacing: Double = 1.5, style: Style = Style()) {
        var recipe = numen.effects.InscriptionRecipe()
        recipe.height = Float(height)
        recipe.tracking = Float(tracking)
        recipe.depth = Float(depth)
        let letters = std.string(text), below = height * 0.25, margin = height * 0.1 + 4
        let wide = Double(numen.effects.inscribedWidth(letters, recipe))
        let colour = colour.usingColorSpace(.sRGB) ?? colour
        add(id, size: SIMD2(wide + 2 * margin, height + 2 * below) / Self.referenceHeight, centre: centre, spacing: spacing, style: style) { _ in
            for facet in numen.effects.inscribe(letters, recipe) {
                let path = NSBezierPath(), light = CGFloat(facet.light)
                for (k, p) in facet.outline.enumerated() {
                    let at = NSPoint(x: margin + Double(p.x), y: below + Double(p.y))
                    if k == 0 { path.move(to: at) } else { path.line(to: at) }
                }
                path.close()
                NSColor(srgbRed: colour.redComponent * light, green: colour.greenComponent * light, blue: colour.blueComponent * light, alpha: 1).setFill()
                path.fill()
            }
        }
    }

    public func show(_ id: String, for seconds: Double = .infinity) {
        lock.withLock {
            guard var word = words[id] else { return }
            word.shown = Self.now
            word.hidden = word.shown + seconds
            words[id] = word
        }
    }

    public func hide(_ id: String) {
        lock.withLock {
            guard let word = words[id], word.shown >= 0 else { return }
            words[id]?.hidden = min(word.hidden, Self.now)
        }
    }

    public func hideAll() { for id in lock.withLock({ order }) { hide(id) } }

    public var count: Int { lock.withLock { points.count / 8 } }

    public func prepare(_ time: Double) {}

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let now = Self.now
        let (all, active, gain) = lock.withLock { () -> (Int, [Word], Float) in
            (points.count / 8, order.compactMap { words[$0] }.filter { $0.count > 0 && $0.shown >= 0 && now - $0.hidden < $0.style.leaving }, 1 / max(exposed, 0.0005))
        }
        guard !active.isEmpty else { return }
        let state = context.state("\(name).\(all)", floatsPerItem: 8, items: all) { pointer in
            self.lock.withLock { self.points.withUnsafeBufferPointer { pointer.update(from: $0.baseAddress!, count: all * 8) } }
        }
        let pipeline = context.pipeline(vertex: "fx_letter_vertex", fragment: "fx_letter_fragment", blend: .additive, depthTest: false, depthWrite: false)
        for word in active {
            var rows = [Float](repeating: 0, count: EffectsShading.encounterRows * 4)
            rows[0] = Float(word.first); rows[1] = gain * word.style.brightness; rows[2] = Float(now.truncatingRemainder(dividingBy: 1000))
            rows[4] = Float(now - word.shown); rows[5] = Float(max(now - word.hidden, -1)); rows[6] = Float(word.style.forming); rows[7] = Float(word.style.leaving)
            rows[8] = word.style.wind.x; rows[9] = word.style.wind.y; rows[10] = word.style.swirl; rows[11] = word.style.flame
            let block = context.bytes(rows.count * 4) { pointer in rows.withUnsafeBufferPointer { pointer.copyMemory(from: $0.baseAddress!, byteCount: rows.count * 4) } }
            context.draw(pipeline, vertexCount: word.count * 6, instanceCount: 1, bytes: [block], states: [state])
        }
    }

    private static let body = """
    struct FxLetter {
        float3 world;
        float2 corner;
        float3 colour;
    };

    float fxLetterRandom(float seed, float k) {
        return fract(sin(seed * 917.31 + k * 78.233) * 43758.5453);
    }

    FxLetter fxLetter(FRAME_ARGS ENC_ARGS float4 a, float4 b, int q) {
        FxLetter o;
        o.corner = float2(q == 1 || q == 2 || q == 4 ? 1.0 : -1.0, q == 2 || q == 4 || q == 5 ? 1.0 : -1.0);
        float r1 = a.w;
        float r2 = fxLetterRandom(a.w, 1.0);
        float r3 = fxLetterRandom(a.w, 2.0);
        float r4 = fxLetterRandom(a.w, 3.0);
        float time = ENC(0).z;
        float forming = ENC(1).z;
        float u = clamp((ENC(1).x - 0.45 * forming * (0.55 * b.w + 0.45 * r1)) / (0.55 * forming), 0.0, 1.0);
        float left = 1.0 - u;
        float away = left * left * left;
        float v = clamp((ENC(1).y - 0.5 * ENC(1).w * (0.75 * b.w + 0.25 * r2)) / (0.5 * ENC(1).w), 0.0, 1.0);
        float turn = 2.0 * FX_PI * r2 + away * (2.4 + 1.6 * r4);
        float reach = (0.18 + 1.15 * r3 * r3) * away * ENC(2).z;
        float2 p = a.xy + float2(cos(turn) * 1.35, sin(turn)) * reach;
        p += float2(sin(a.y * 17.0 + time * 2.6), cos(a.x * 13.0 + time * 2.1)) * 0.03 * away;
        float2 gust = ENC(2).xy * (0.25 + 1.0 * r3) + float2(sin(a.y * 21.0 + 5.0 * v + 6.0 * r4), cos(a.x * 15.0 + 4.0 * v + 6.0 * r2)) * 0.16;
        p += gust * (v * v);
        float hot = clamp(max(1.0 - (1.0 - away) * (1.0 - away), v * 2.2), 0.0, 1.0);
        float strength = smoothstep(0.0, 0.12, u) * mix(0.55, 1.0, u * u) * pow(1.0 - v, 1.6);
        strength *= 1.0 + 2.2 * exp(-pow((u - 0.86) * 9.0, 2.0)) + 1.5 * exp(-pow((v - 0.1) * 9.0, 2.0)) * step(0.0001, v);
        strength *= 0.92 + 0.08 * sin(time * 5.0 + r1 * 60.0);
        float light = max(b.x, max(b.y, b.z));
        float3 ember = float3(1.0, 0.36 + 0.2 * r4, 0.09) * (0.35 + light) * 1.5;
        o.colour = mix(b.xyz, ember, hot) * (strength * ENC(0).y);
        float pixel = 1.0 / F.viewport.y;
        float grown = 1.0 + 0.9 * hot * r3;
        float flame = ENC(2).w;
        if (flame > 0.0) {
            float breath = fxNoise3(float3(a.x * 11.0, time * 1.9, 3.0));
            float bright = strength * ENC(0).y;
            if (r4 < 0.62) {
                float phase = fract(time * (0.9 + 1.1 * r3) + r1 * 13.0);
                float tall = flame * max(0.62 + 0.75 * breath, 0.12) * (0.35 + 1.1 * r2 * r2);
                float rise = phase * tall;
                float height = a.y + rise;
                float sway = 0.55 * sin(a.x * 46.0 + height * 60.0 - time * 8.0) + 1.1 * fxNoise3(float3(a.x * 20.0, height * 24.0 - time * 3.4, 7.0));
                p += float2(sway * rise * 0.42, rise);
                float3 burning = mix(float3(1.9, 1.25, 0.46), float3(1.5, 0.42, 0.06), smoothstep(0.0, 0.4, phase));
                burning = mix(burning, float3(0.55, 0.05, 0.008), smoothstep(0.4, 1.0, phase));
                o.colour = burning * (bright * smoothstep(0.0, 0.06, phase) * (1.0 - phase) * 0.85);
                grown = 1.25 + 2.4 * sqrt(phase) * (1.0 - 0.6 * phase) * (1.0 + 0.5 * r1);
            } else {
                float lick = 0.5 + 0.5 * fxNoise3(float3(a.x * 26.0, a.y * 26.0 - time * 4.2, 1.0 + time * 0.6));
                float3 core = mix(float3(1.35, 0.5, 0.08), float3(1.6, 1.2, 0.62), smoothstep(0.15, 0.75, lick));
                o.colour = mix(core, core * (0.35 + light), 0.35) * (bright * (0.75 + 0.6 * lick));
            }
            o.colour *= 1.0 / (1.0 + 0.25 * hot);
        }
        float size = max(a.z * grown, 0.7 * pixel);
        o.colour *= (a.z * a.z) / (size * size) * (1.0 + hot);
        float2 at = (p + o.corner * size) * (2.0 * F.forward.w);
        o.world = F.eye.xyz + (F.forward.xyz + F.right.xyz * at.x + F.up.xyz * at.y) * 4.0;
        return o;
    }

    float4 fxLetterColour(float2 corner, float3 colour) {
        float r = dot(corner, corner);
        return float4(colour * (exp(-r * 2.4) * max(1.0 - r, 0.0) * 1.15), 0.0);
    }
    """

    private static let metal = """
    struct FxLetterOut {
        float4 clip [[position]];
        float2 corner;
        float3 colour [[flat]];
    };

    vertex FxLetterOut fx_letter_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]], const device float4 *state0 [[buffer(4)]]) {
        uint k = uint(P[0].x + 0.5) + id / 6u;
        FxLetter d = fxLetter(F, P, state0[k * 2u], state0[k * 2u + 1u], int(id % 6u));
        FxLetterOut o;
        o.corner = d.corner;
        o.colour = d.colour;
        o.clip = dot(d.colour, float3(1.0)) > 0.0 ? F.viewProjection * float4(d.world, 1.0) : float4(2.0, 2.0, 2.0, 1.0);
        return o;
    }

    fragment float4 fx_letter_fragment(FxLetterOut in [[stage_in]]) {
        return fxLetterColour(in.corner, in.colour);
    }
    """

    private static let glsl = """
    uniform samplerBuffer state0;
    #ifdef VERTEX_STAGE
    out vec2 fxAt;
    flat out vec3 fxTint;
    void fx_letter_vertex() {
        int k = int(ENC(0).x + 0.5) + gl_VertexID / 6;
        FxLetter d = fxLetter(texelFetch(state0, k * 2), texelFetch(state0, k * 2 + 1), gl_VertexID % 6);
        fxAt = d.corner;
        fxTint = d.colour;
        gl_Position = dot(d.colour, vec3(1.0)) > 0.0 ? F.viewProjection * vec4(d.world, 1.0) : vec4(2.0, 2.0, 2.0, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxAt;
    flat in vec3 fxTint;
    out vec4 result;
    void fx_letter_fragment() {
        result = fxLetterColour(fxAt, fxTint);
    }
    #endif
    """
}
