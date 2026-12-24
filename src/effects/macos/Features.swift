import Foundation
import NumenEffectsCore
import NumenHost

public typealias Volume = numen.effects.Volume
public typealias Aurora = numen.effects.Aurora
public typealias BoltRecipe = numen.effects.BoltRecipe

private func block(_ context: FeatureContext, _ rows: [Float]) -> FeatureBytes {
    EffectsSources.bytes(context, rows, from: 0, count: rows.count)
}

public final class NightSky: Feature {
    public var aurora: Aurora?
    public var auroraScale: Float = 1
    public var starDensity: Float
    public var starBrightness: Float
    public var allAround = false
    public var nebula: Float = 0
    public var nebulaScale: Float = 2.2
    public var nebulaTint = SIMD3<Float>(0.8, 0.2, 0.45)
    private let rows = Locked<[Float]>([])

    public init(aurora: Aurora? = nil, starDensity: Float = 1, starBrightness: Float = 1) {
        self.aurora = aurora
        self.starDensity = starDensity
        self.starBrightness = starBrightness
    }

    private var apart: Bool { aurora != nil && auroraScale < 1 }
    public var slots: Set<FeatureSlot> { apart ? [.sky, .offscreen, .blended] : [.sky] }
    public var metalSource: String {
        EffectsShading.metal(EffectsShading.aurora, EffectsShading.screenMetal, EffectsShading.skyBody, EffectsShading.skyMetal)
    }
    public var glslSource: String {
        EffectsShading.glsl(EffectsShading.aurora, EffectsShading.screenGLSL, EffectsShading.skyBody, EffectsShading.skyGLSL)
    }

    public func prepare(_ time: Double) {
        var out = [Float](repeating: 0, count: EffectsShading.rows * 4)
        out.withUnsafeMutableBufferPointer { buffer in
            if let aurora { numen.effects.pack(aurora, buffer.baseAddress!) }
        }
        out[60] = starDensity
        out[61] = starBrightness
        out[62] = aurora == nil || apart ? 0 : 1
        out[63] = allAround ? 1 : 0
        out[56] = nebula
        out[57] = nebulaScale
        out[52] = nebulaTint.x
        out[53] = nebulaTint.y
        out[54] = nebulaTint.z
        rows.store(out)
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        if slot == .offscreen {
            let small = context.target("aurora", format: .rgba16Float, scale: auroraScale)
            let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_aurora_fragment", blend: .opaque, depthTest: false, depthWrite: false)
            context.draw(pipeline, into: small, clear: SIMD4<Float>(0, 0, 0, 0), vertexCount: 3, instanceCount: 1, bytes: [block(context, rows.load())], states: [], textures: [])
            return
        }
        if slot == .blended {
            let small = context.target("aurora", format: .rgba16Float, scale: auroraScale)
            let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_aurora_over", blend: .additive, depthTest: true, depthWrite: false)
            context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block(context, rows.load())], states: [], textures: [small])
            return
        }
        let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_sky_fragment", blend: .additive, depthTest: true, depthWrite: false)
        context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block(context, rows.load())], states: [])
    }
}

public final class Volumes: Feature {
    public var volumes: [Volume]
    public var update: ((Double, inout [Volume]) -> Void)?
    private let rows = Locked<[[Float]]>([])

    public init(_ volumes: [Volume] = [], update: ((Double, inout [Volume]) -> Void)? = nil) {
        self.volumes = volumes
        self.update = update
    }

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String {
        EffectsShading.metal(EffectsShading.volumes, EffectsShading.screenMetal, EffectsShading.depthBody, EffectsShading.volumeMetal)
    }
    public var glslSource: String {
        EffectsShading.glsl(EffectsShading.volumes, EffectsShading.screenGLSL, EffectsShading.depthBody, EffectsShading.volumeGLSL)
    }

    public func prepare(_ time: Double) {
        var current = volumes
        update?(time, &current)
        rows.store(current.map { v in
            var out = [Float](repeating: 0, count: Int(numen.effects.kVolumeFloats))
            out.withUnsafeMutableBufferPointer { numen.effects.pack(v, $0.baseAddress!) }
            return out
        })
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_volume_fragment", blend: .premultiplied, depthTest: false, depthWrite: false)
        for r in rows.load() {
            context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block(context, r)], states: [])
        }
    }
}

public struct LavaLook {
    public var creep: Float = 6
    public var cooling: Float = 900
    public var pulse: Float = 160
    public var strength: Float = 9
    public var scale: Float = 1.0 / 14
    public var crust = SIMD3<Float>(0.05, 0.04, 0.035)
    public var roughness: Float = 0.85

    public init() {}
}

public final class Lava: Feature {
    private let stream: [Float]
    private let name: String
    public var look: LavaLook

    public init(_ ribbons: [numen.render.MeshData], look: LavaLook = LavaLook(), name: String = "lava") {
        var all: [Float] = []
        for ribbon in ribbons {
            let s = numen.effects.stream(ribbon)
            all.append(contentsOf: s)
        }
        stream = all
        self.look = look
        self.name = name
    }

    public var vertexCount: Int { stream.count / Int(numen.effects.kStreamFloats) }
    public var slots: Set<FeatureSlot> { [.opaque] }
    public var metalSource: String { EffectsShading.metal(EffectsShading.glow, EffectsShading.lavaBody, EffectsShading.ribbonMetal) }
    public var glslSource: String { EffectsShading.glsl(EffectsShading.glow, EffectsShading.lavaBody, EffectsShading.ribbonGLSL) }

    public func prepare(_ time: Double) {}

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        guard vertexCount > 0 else { return }
        let source = stream
        let state = context.state(name, floatsPerItem: Int(numen.effects.kStreamFloats), items: vertexCount) { pointer in
            source.withUnsafeBufferPointer { pointer.update(from: $0.baseAddress!, count: source.count) }
        }
        let l = look
        var rows = [Float](repeating: 0, count: EffectsShading.rows * 4)
        rows[0] = l.creep; rows[1] = l.cooling; rows[2] = l.pulse; rows[3] = l.strength
        rows[4] = l.scale
        rows[8] = l.crust.x; rows[9] = l.crust.y; rows[10] = l.crust.z; rows[11] = l.roughness
        let pipeline = context.pipeline(vertex: "fx_lava_vertex", fragment: "fx_lava_fragment", blend: .opaque, depthTest: true, depthWrite: true)
        context.draw(pipeline, vertexCount: vertexCount, instanceCount: 1, bytes: [block(context, rows)], states: [state])
    }
}

public struct StrikeSchedule {
    public var seed: UInt32 = 1
    public var interval: Float = 6
    public var jitter: Float = 0.6
    public var colour = SIMD3<Float>(0.75, 0.8, 1.0)
    public var brightness: Float = 60
    public var branchDim: Float = 0.45

    public init() {}
}

public final class Lightning: Feature {
    private let streams: [[Float]]
    public let bolts: [numen.effects.Bolt]
    public var schedule: StrikeSchedule
    public var forced: (index: Int, brightness: Float)?
    private let current = Locked<(index: Int, brightness: Float)>((-1, 0))
    private let name: String

    public init(_ recipes: [BoltRecipe], schedule: StrikeSchedule = StrikeSchedule(), name: String = "lightning") {
        bolts = recipes.map { numen.effects.bolt($0) }
        streams = bolts.map { Array(numen.effects.stream(numen.effects.boltMesh($0, numen.Vec3(x: 1, y: 1, z: 1)))) }
        self.schedule = schedule
        self.name = name
    }

    public func strike(at time: Double) -> (index: Int, since: Float, brightness: Float) {
        guard !bolts.isEmpty else { return (-1, 0, 0) }
        let s = numen.effects.strike(schedule.seed, Float(time), schedule.interval, schedule.jitter)
        guard s.index >= 0 else { return (-1, 0, 0) }
        let which = Int(s.seed % UInt32(bolts.count))
        return (which, s.since, s.brightness)
    }

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String { EffectsShading.metal(EffectsShading.glow, EffectsShading.boltBody, EffectsShading.boltMetal) }
    public var glslSource: String { EffectsShading.glsl(EffectsShading.glow, EffectsShading.boltBody, EffectsShading.boltGLSL) }

    public func prepare(_ time: Double) {
        if let forced {
            current.store((forced.index < streams.count ? forced.index : -1, forced.brightness))
            return
        }
        let s = strike(at: time)
        current.store((s.index, s.brightness))
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let now = current.load()
        guard now.index >= 0, now.brightness > 0.001 else { return }
        let source = streams[now.index]
        guard !source.isEmpty else { return }
        let state = context.state("\(name)-\(now.index)", floatsPerItem: Int(numen.effects.kStreamFloats), items: source.count / Int(numen.effects.kStreamFloats)) { pointer in
            source.withUnsafeBufferPointer { pointer.update(from: $0.baseAddress!, count: source.count) }
        }
        var rows = [Float](repeating: 0, count: EffectsShading.rows * 4)
        rows[0] = now.brightness * schedule.brightness
        rows[1] = schedule.branchDim
        rows[4] = schedule.colour.x; rows[5] = schedule.colour.y; rows[6] = schedule.colour.z
        let pipeline = context.pipeline(vertex: "fx_bolt_vertex", fragment: "fx_bolt_fragment", blend: .additive, depthTest: true, depthWrite: false)
        context.draw(pipeline, vertexCount: source.count / Int(numen.effects.kStreamFloats), instanceCount: 1, bytes: [block(context, rows)], states: [state])
    }
}

public struct HazeRegion {
    public var centre: SIMD3<Float>
    public var radius: Float
    public var strength: Float = 3
    public var scale: Float = 1.0 / 6
    public var rise: Float = 2.5
    public var amount: Float = 1

    public init(centre: SIMD3<Float>, radius: Float) {
        self.centre = centre
        self.radius = radius
    }
}

public final class HeatHaze: Feature {
    public var regions: [HazeRegion]

    public init(_ regions: [HazeRegion]) {
        self.regions = regions
    }

    public var slots: Set<FeatureSlot> { [.post] }
    public var metalSource: String {
        EffectsShading.metal(EffectsShading.screenMetal, EffectsShading.depthBody, EffectsShading.shimmerBody, EffectsShading.shimmerMetal)
    }
    public var glslSource: String {
        EffectsShading.glsl(EffectsShading.screenGLSL, EffectsShading.depthBody, EffectsShading.shimmerBody, EffectsShading.shimmerGLSL)
    }

    public func prepare(_ time: Double) {}

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        var rows = [Float](repeating: 0, count: EffectsShading.rows * 4)
        let used = Array(regions.prefix(6))
        rows[0] = Float(used.count)
        for (i, r) in used.enumerated() {
            let base = 4 + i * 8
            rows[base] = r.centre.x; rows[base + 1] = r.centre.y; rows[base + 2] = r.centre.z; rows[base + 3] = r.radius
            rows[base + 4] = r.strength; rows[base + 5] = r.scale; rows[base + 6] = r.rise; rows[base + 7] = r.amount
        }
        let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_shimmer_fragment", blend: .opaque, depthTest: false, depthWrite: false)
        context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block(context, rows)], states: [])
    }
}

public final class Bloom: Feature {
    public var threshold: Float
    public var strength: Float
    public var radius: Float

    public init(threshold: Float = 1.5, strength: Float = 0.6, radius: Float = 3) {
        self.threshold = threshold
        self.strength = strength
        self.radius = radius
    }

    public var slots: Set<FeatureSlot> { [.post] }
    public var metalSource: String { EffectsShading.metal(EffectsShading.screenMetal, EffectsShading.bloomBody, EffectsShading.bloomMetal) }
    public var glslSource: String { EffectsShading.glsl(EffectsShading.screenGLSL, EffectsShading.bloomBody, EffectsShading.bloomGLSL) }

    public func prepare(_ time: Double) {}

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        var rows = [Float](repeating: 0, count: EffectsShading.rows * 4)
        rows[0] = threshold
        rows[1] = strength
        rows[2] = radius * Float(max(context.width, 1)) / 1280
        let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_bloom_fragment", blend: .opaque, depthTest: false, depthWrite: false)
        context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block(context, rows)], states: [])
    }
}
