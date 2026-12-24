import Foundation
import NumenEffectsCore
import NumenHost

struct GalaxyLook {
    var discLevel: Float = 0.5
    var lumCap: Float = 2
    var spotCut: Float = 10
    var giantCut: Float = 28
    var spotSigma: Float = 0.8
    var knotFlux: Float = 400
    var knotSigma: Float = 0.06
    var baseScale: Float = 0.5
    var least: Float = 12
    var sky: Float = 1
    var fov: Float = 0.75
}

final class GalaxyMerger: Feature {
    var merger: numen.effects.Merger
    var look = GalaxyLook()
    private(set) var aspect: Float = 16.0 / 9.0
    private let drawFloats = Int(numen.effects.kMergerDrawRows) * 4
    private let passFloat = Int(numen.effects.kMergerPassRow) * 4
    private var rows = [Float](repeating: 0, count: Int(numen.effects.kMergerDrawRows) * 4)
    private var block = [Float](repeating: 0, count: Int(numen.effects.kMergerRows) * 4)
    private let fluxScale: Float

    init(_ setup: numen.effects.MergerSetup, sampled: Int) {
        merger = numen.effects.Merger(setup, Int32(sampled))
        let p = numen.effects.populations(setup, 0)
        let old = Float(max(p.disk - p.bulge, 1))
        let rd = setup.first.starScale
        let meanCapped: Float = 0.79
        let start = GalaxyLook()
        let pixel = 2 * tan(start.fov / 2) / 1440
        fluxScale = start.discLevel * 2 * .pi * rd * rd / (old * pixel * pixel * meanCapped)
    }

    var stars: Int { Int(merger.stars()) }

    var slots: Set<FeatureSlot> { [.compute, .sky, .offscreen, .blended] }
    var metalSource: String { GalaxyShading.metalSource }
    var glslSource: String { GalaxyShading.glslSource }

    func prepare(_ time: Double) {
        rows.withUnsafeMutableBufferPointer { merger.drawRows($0.baseAddress!) }
    }

    private func populations(_ galaxy: Int) -> numen.effects.Populations {
        numen.effects.populations(merger.setup(), Int32(galaxy))
    }

    private func bytes(_ context: FeatureContext, first: Int, count: Int, kind: Int) -> FeatureBytes {
        let l = look
        let base = rows
        let floats = drawFloats
        let at = passFloat
        let resolution = Float(context.height) / 1440
        let flux = fluxScale * resolution * resolution
        return context.bytes(floats * 4) { pointer in
            let out = pointer.bindMemory(to: Float.self, capacity: floats)
            for i in 0..<floats { out[i] = base[i] }
            out[at] = Float(first); out[at + 1] = Float(count); out[at + 2] = Float(kind); out[at + 3] = l.spotCut
            out[at + 4] = flux; out[at + 5] = l.knotFlux; out[at + 6] = l.spotSigma; out[at + 7] = l.knotSigma
            out[at + 8] = l.baseScale; out[at + 9] = l.giantCut; out[at + 10] = l.lumCap; out[at + 11] = l.least
            out[at + 12] = l.sky; out[at + 13] = 0; out[at + 14] = 0; out[at + 15] = 0
        }
    }

    private func levels(_ context: FeatureContext) -> [FeatureTexture] {
        (0..<4).map { context.target("galaxy level \($0)", format: .rgba16Float, scale: look.baseScale / Float(1 << $0)) }
    }

    func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        aspect = Float(context.width) / Float(max(context.height, 1))
        let state = context.state("galaxies", floatsPerItem: Int(numen.effects.kMergerFloatsPerStar), items: stars, initial: nil)
        let zero = SIMD4<Float>(0, 0, 0, 0)
        switch slot {
        case .compute:
            let floats = Int(numen.effects.kMergerRows) * 4
            repeat {
                block.withUnsafeMutableBufferPointer { _ = merger.nextBlock($0.baseAddress!) }
                let packed = block
                let made = context.bytes(floats * 4) { pointer in
                    packed.withUnsafeBytes { pointer.copyMemory(from: $0.baseAddress!, byteCount: floats * 4) }
                }
                context.step(state, function: "gx_step", bytes: [made])
            } while merger.pending() > 0
        case .sky:
            let sky = context.pipeline(vertex: "gx_screen_vertex", fragment: "gx_sky_fragment", blend: .additive, depthTest: true, depthWrite: false)
            context.draw(sky, vertexCount: 3, instanceCount: 1, bytes: [bytes(context, first: 0, count: 0, kind: 0)], states: [])
        case .offscreen:
            let light = context.target("galaxy light", format: .rgba16Float, scale: look.baseScale)
            let count = context.target("galaxy count", format: .r32Float, scale: look.baseScale)
            let level = levels(context)
            let tent = context.pipeline(vertex: "gx_sprite_vertex", fragment: "gx_tent_fragment", blend: .additive, depthTest: false, depthWrite: false)
            let tally = context.pipeline(vertex: "gx_sprite_vertex", fragment: "gx_count_fragment", blend: .additive, depthTest: false, depthWrite: false)
            let pack = context.pipeline(vertex: "gx_screen_vertex", fragment: "gx_pack_fragment", blend: .opaque, depthTest: false, depthWrite: false)
            let down = context.pipeline(vertex: "gx_screen_vertex", fragment: "gx_down_fragment", blend: .opaque, depthTest: false, depthWrite: false)
            context.draw(tent, into: light, clear: zero, vertexCount: 6 * stars, instanceCount: 1,
                         bytes: [bytes(context, first: 0, count: stars, kind: 0)], states: [state], textures: [])
            context.draw(tally, into: count, clear: zero, vertexCount: 6 * stars, instanceCount: 1,
                         bytes: [bytes(context, first: 0, count: stars, kind: 1)], states: [state], textures: [])
            let plain = bytes(context, first: 0, count: 0, kind: 0)
            context.draw(pack, into: level[0], clear: zero, vertexCount: 3, instanceCount: 1, bytes: [plain], states: [], textures: [light, count])
            for k in 1..<4 {
                context.draw(down, into: level[k], clear: zero, vertexCount: 3, instanceCount: 1, bytes: [plain], states: [], textures: [level[k - 1]])
            }
        case .blended:
            let smooth = context.pipeline(vertex: "gx_screen_vertex", fragment: "gx_smooth_fragment", blend: .additive, depthTest: false, depthWrite: false)
            let light = context.pipeline(vertex: "gx_sprite_vertex", fragment: "gx_light_fragment", blend: .additive, depthTest: false, depthWrite: false)
            context.draw(smooth, vertexCount: 3, instanceCount: 1, bytes: [bytes(context, first: 0, count: 0, kind: 0)], states: [], textures: levels(context))
            context.draw(light, vertexCount: 6 * stars, instanceCount: 1, bytes: [bytes(context, first: 0, count: stars, kind: 2)], states: [state])
            for p in [populations(0), populations(1)] {
                let first = Int(p.disk), end = Int(p.gas)
                guard end > first else { continue }
                context.draw(light, vertexCount: 6 * (end - first), instanceCount: 1, bytes: [bytes(context, first: first, count: end - first, kind: 3)],
                             states: [state])
            }
        default:
            break
        }
    }
}
