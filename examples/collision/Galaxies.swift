import Foundation
import NumenEffectsCore
import NumenHost

struct GalaxyLook {
    var starFlux: Float = 130
    var glowFlux: Float = 200
    var glowStride = 24
    var starSigma: Float = 0.75
    var glowSigma: Float = 0.28
    var dustSigma: Float = 0.16
    var dustStrength: Float = 0.035
    var knotSigma: Float = 0.06
    var knotFlux: Float = 6000
    var bulge: Float = 0.9
    var nucleus: Float = 30
    var sky: Float = 1
}

final class GalaxyMerger: Feature {
    var merger: numen.effects.Merger
    var look = GalaxyLook()
    private(set) var aspect: Float = 16.0 / 9.0
    private var rows = [Float](repeating: 0, count: Int(numen.effects.kMergerDrawRows) * 4)
    private var block = [Float](repeating: 0, count: Int(numen.effects.kMergerRows) * 4)

    init(_ setup: numen.effects.MergerSetup, sampled: Int) {
        merger = numen.effects.Merger(setup, Int32(sampled))
    }

    var stars: Int { Int(merger.stars()) }

    var slots: Set<FeatureSlot> { [.compute, .sky, .blended] }
    var metalSource: String { GalaxyShading.metalSource }
    var glslSource: String { GalaxyShading.glslSource }

    func prepare(_ time: Double) {
        rows.withUnsafeMutableBufferPointer { merger.drawRows($0.baseAddress!) }
    }

    private func populations(_ galaxy: Int) -> numen.effects.Populations {
        numen.effects.populations(merger.setup(), Int32(galaxy))
    }

    private func bytes(_ context: FeatureContext, first: Int, count: Int, stride: Int, kind: Int) -> FeatureBytes {
        let l = look
        let base = rows
        let floats = Int(numen.effects.kMergerDrawRows) * 4
        return context.bytes(floats * 4) { pointer in
            let out = pointer.bindMemory(to: Float.self, capacity: floats)
            for i in 0..<floats { out[i] = base[i] }
            out[128] = Float(first); out[129] = Float(count); out[130] = Float(max(stride, 1)); out[131] = Float(kind)
            out[132] = l.starFlux; out[133] = l.glowFlux; out[134] = l.starSigma; out[135] = l.glowSigma
            out[136] = l.dustSigma; out[137] = l.dustStrength; out[138] = l.knotSigma; out[139] = l.knotFlux
            out[140] = l.bulge; out[141] = l.nucleus; out[142] = l.sky
        }
    }

    private func sprites(_ context: FeatureContext, _ pipeline: FeaturePipeline, _ state: FeatureState, first: Int, end: Int, stride: Int, kind: Int) {
        let count = end - first
        guard count > 0 else { return }
        let drawn = (count + stride - 1) / stride
        context.draw(pipeline, vertexCount: 6 * drawn, instanceCount: 1, bytes: [bytes(context, first: first, count: count, stride: stride, kind: kind)],
                     states: [state])
    }

    func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        aspect = Float(context.width) / Float(max(context.height, 1))
        let state = context.state("galaxies", floatsPerItem: Int(numen.effects.kMergerFloatsPerStar), items: stars, initial: nil)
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
            context.draw(sky, vertexCount: 3, instanceCount: 1, bytes: [bytes(context, first: 0, count: 0, stride: 1, kind: 0)], states: [])
        case .blended:
            let light = context.pipeline(vertex: "gx_sprite_vertex", fragment: "gx_light_fragment", blend: .additive, depthTest: false, depthWrite: false)
            let dust = context.pipeline(vertex: "gx_sprite_vertex", fragment: "gx_dust_fragment", blend: .premultiplied, depthTest: false, depthWrite: false)
            let bulge = context.pipeline(vertex: "gx_bulge_vertex", fragment: "gx_bulge_fragment", blend: .additive, depthTest: false, depthWrite: false)
            let groups = [populations(0), populations(1)]
            for p in groups {
                sprites(context, light, state, first: Int(p.first), end: Int(p.gas), stride: look.glowStride, kind: 1)
            }
            context.draw(bulge, vertexCount: 12, instanceCount: 1, bytes: [bytes(context, first: 0, count: 0, stride: 1, kind: 4)], states: [])
            for p in groups {
                sprites(context, light, state, first: Int(p.first), end: Int(p.gas), stride: 1, kind: 0)
            }
            for p in groups {
                sprites(context, dust, state, first: Int(p.gas), end: Int(p.dust), stride: 1, kind: 2)
            }
            for p in groups {
                sprites(context, light, state, first: Int(p.disk), end: Int(p.gas), stride: 1, kind: 3)
            }
        default:
            break
        }
    }
}
