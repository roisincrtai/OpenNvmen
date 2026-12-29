import AppKit
import Foundation
import NvmenHost

public final class Caption: Feature {
    private struct Line {
        var text: String
        var font: NSFont
        var colour: SIMD3<Float>
        var centre: SIMD2<Float>
        var tracking: Double
        var shade: Float
        var shown = -1.0
        var hidden = Double.infinity
    }

    private struct Print {
        var width: Int
        var height: Int
        var texels: [Float]
    }

    public static let referenceHeight = 1406.0

    public var arriving = 1.1
    public var leaving = 0.9

    private var lines: [String: Line] = [:]
    private var order: [String] = []
    private var prints: [String: Print] = [:]
    private var exposed: Float = 1
    private let lock = NSLock()
    private let name: String

    public init(name: String = "caption") { self.name = name }

    public var exposure: Float {
        get { lock.withLock { exposed } }
        set { lock.withLock { exposed = newValue } }
    }

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String { EffectsShading.metalEncounter(Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glslEncounter(Self.body, Self.glsl) }

    private static var now: Double { ProcessInfo.processInfo.systemUptime }

    public func add(_ id: String, text: String, font: NSFont, colour: NSColor, centre: SIMD2<Float>, tracking: Double = 0, shade: Float = 0.95) {
        let c = colour.usingColorSpace(.sRGB) ?? colour
        func linear(_ v: CGFloat) -> Float { pow(Float(v), 2.2) }
        lock.withLock {
            if lines[id] == nil { order.append(id) }
            lines[id] = Line(text: text, font: font, colour: SIMD3(linear(c.redComponent), linear(c.greenComponent), linear(c.blueComponent)), centre: centre, tracking: tracking, shade: shade)
            prints = prints.filter { !$0.key.hasPrefix(id + "|") }
        }
    }

    public func show(_ id: String, for seconds: Double = .infinity) {
        lock.withLock {
            lines[id]?.shown = Self.now
            lines[id]?.hidden = Self.now + seconds
        }
    }

    public func hide(_ id: String) {
        lock.withLock {
            guard let line = lines[id], line.shown >= 0 else { return }
            lines[id]?.hidden = min(line.hidden, Self.now)
        }
    }

    public func hideAll() { for id in lock.withLock({ order }) { hide(id) } }

    public func prepare(_ time: Double) {}

    private static func blurred(_ from: [Float], _ width: Int, _ height: Int, _ reach: Int) -> [Float] {
        var out = from
        for _ in 0..<3 {
            var next = [Float](repeating: 0, count: out.count)
            for y in 0..<height {
                var sum: Float = 0
                for x in -reach..<width + reach {
                    if x + reach < width { sum += out[y * width + x + reach] }
                    if x - reach - 1 >= 0 { sum -= out[y * width + x - reach - 1] }
                    if x >= 0, x < width { next[y * width + x] = sum / Float(2 * reach + 1) }
                }
            }
            for x in 0..<width {
                var sum: Float = 0
                for y in -reach..<height + reach {
                    if y + reach < height { sum += next[(y + reach) * width + x] }
                    if y - reach - 1 >= 0 { sum -= next[(y - reach - 1) * width + x] }
                    if y >= 0, y < height { out[y * width + x] = sum / Float(2 * reach + 1) }
                }
            }
        }
        return out
    }

    private static func printed(_ line: Line, _ screen: Int) -> Print {
        let scale = Double(screen) / referenceHeight, font = NSFont(descriptor: line.font.fontDescriptor, size: line.font.pointSize * scale) ?? line.font
        let string = NSAttributedString(string: line.text, attributes: [.font: font, .foregroundColor: NSColor.white, .kern: line.tracking * scale])
        let box = string.size(), reach = max(Int(font.pointSize * 0.16), 2), margin = reach * 3 + 2
        let width = (Int(box.width.rounded(.up)) + 2 * margin + 1) / 2 * 2, height = Int(box.height.rounded(.up)) + 2 * margin
        var pixels = [UInt8](repeating: 0, count: width * height)
        pixels.withUnsafeMutableBytes { raw in
            guard let context = CGContext(data: raw.baseAddress, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return }
            NSGraphicsContext.saveGraphicsState()
            NSGraphicsContext.current = NSGraphicsContext(cgContext: context, flipped: false)
            string.draw(at: NSPoint(x: Double(margin) + line.tracking * scale / 2, y: Double(margin)))
            NSGraphicsContext.restoreGraphicsState()
        }
        let cover = pixels.map { Float($0) / 255 }, halo = blurred(cover, width, height, reach)
        var texels = [Float](repeating: 0, count: width * height * 2)
        for k in cover.indices {
            texels[k * 2] = cover[k]
            texels[k * 2 + 1] = min(halo[k] * 2.6, 1)
        }
        return Print(width: width, height: height, texels: texels)
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let now = Self.now, screen = max(context.height, 2), wide = max(context.width, 2)
        let (active, gain) = lock.withLock { (order.compactMap { id in lines[id].map { (id, $0) } }.filter { $0.1.shown >= 0 && now - $0.1.hidden < leaving }, 1 / max(exposed, 0.0005)) }
        guard !active.isEmpty else { return }
        let pipeline = context.pipeline(vertex: "fx_caption_vertex", fragment: "fx_caption_fragment", blend: .premultiplied, depthTest: false, depthWrite: false)
        func eased(_ x: Double) -> Double { let u = min(max(x, 0), 1); return u * u * (3 - 2 * u) }
        for (id, line) in active {
            let key = "\(id)|\(line.text)|\(screen)"
            let made = lock.withLock { prints[key] } ?? Self.printed(line, screen)
            lock.withLock { prints[key] = made }
            let state = context.state("\(name).\(key)", floatsPerItem: 4, items: made.width * made.height / 2) { pointer in
                made.texels.withUnsafeBufferPointer { pointer.update(from: $0.baseAddress!, count: made.texels.count) }
            }
            let strength = Float(eased((now - line.shown) / arriving) * (1 - eased((now - line.hidden) / leaving)))
            let left = (Double(wide) / 2 + Double(line.centre.x) * Double(screen) - Double(made.width) / 2).rounded()
            let low = (Double(screen) / 2 + Double(line.centre.y) * Double(screen) - Double(made.height) / 2).rounded()
            var rows = [Float](repeating: 0, count: EffectsShading.encounterRows * 4)
            rows[0] = Float(left / Double(wide) * 2 - 1); rows[1] = Float(low / Double(screen) * 2 - 1)
            rows[2] = Float(Double(made.width) / Double(wide) * 2); rows[3] = Float(Double(made.height) / Double(screen) * 2)
            rows[4] = Float(made.width); rows[5] = Float(made.height); rows[6] = strength; rows[7] = line.shade
            rows[8] = line.colour.x * gain; rows[9] = line.colour.y * gain; rows[10] = line.colour.z * gain
            let block = context.bytes(rows.count * 4) { pointer in rows.withUnsafeBufferPointer { pointer.copyMemory(from: $0.baseAddress!, byteCount: rows.count * 4) } }
            context.draw(pipeline, vertexCount: 6, instanceCount: 1, bytes: [block], states: [state])
        }
    }

    private static let body = """
    float2 fxCaptionCorner(int q) {
        return float2(q == 1 || q == 2 || q == 4 ? 1.0 : 0.0, q == 2 || q == 4 || q == 5 ? 1.0 : 0.0);
    }

    float4 fxCaptionColour(ENC_ARGS float2 mask) {
        float ink = mask.x * ENC(1).z;
        float veil = mask.y * ENC(1).w * ENC(1).z;
        return float4(ENC(2).xyz * ink, 1.0 - (1.0 - ink) * (1.0 - veil));
    }
    """

    private static let metal = """
    struct FxCaptionOut {
        float4 clip [[position]];
        float2 at;
    };

    vertex FxCaptionOut fx_caption_vertex(uint id [[vertex_id]], constant float4 *P [[buffer(3)]]) {
        float2 corner = fxCaptionCorner(int(id));
        FxCaptionOut o;
        o.at = float2(corner.x, 1.0 - corner.y) * P[1].xy;
        o.clip = float4(P[0].xy + P[0].zw * corner, 0.5, 1.0);
        return o;
    }

    fragment float4 fx_caption_fragment(FxCaptionOut in [[stage_in]], constant float4 *P [[buffer(3)]], const device float4 *state0 [[buffer(4)]]) {
        int x = clamp(int(in.at.x), 0, int(P[1].x) - 1);
        int y = clamp(int(in.at.y), 0, int(P[1].y) - 1);
        int k = y * int(P[1].x) + x;
        float4 pair = state0[k / 2];
        return fxCaptionColour(P, k % 2 == 0 ? pair.xy : pair.zw);
    }
    """

    private static let glsl = """
    uniform samplerBuffer state0;
    #ifdef VERTEX_STAGE
    out vec2 fxAt;
    void fx_caption_vertex() {
        vec2 corner = fxCaptionCorner(gl_VertexID);
        fxAt = vec2(corner.x, 1.0 - corner.y) * ENC(1).xy;
        gl_Position = vec4(ENC(0).xy + ENC(0).zw * corner, 0.0, 1.0);
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxAt;
    out vec4 result;
    void fx_caption_fragment() {
        int x = clamp(int(fxAt.x), 0, int(ENC(1).x) - 1);
        int y = clamp(int(fxAt.y), 0, int(ENC(1).y) - 1);
        int k = y * int(ENC(1).x) + x;
        vec4 pair = texelFetch(state0, k / 2);
        result = fxCaptionColour(k % 2 == 0 ? pair.xy : pair.zw);
    }
    #endif
    """
}
