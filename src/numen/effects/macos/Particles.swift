import Foundation
import NumenEffectsCore
import NumenHost

public typealias Emitter = numen.effects.Emitter

public final class Particles: Feature {
    public var emitters: [Emitter]
    private var packed: [Float] = []
    private let lock = Locked<[Float]>([])

    public init(_ emitters: [Emitter] = []) {
        self.emitters = emitters
    }

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String { EffectsShading.metal(EffectsShading.particles, EffectsShading.particlesMetal) }
    public var glslSource: String { EffectsShading.glsl(EffectsShading.particles, EffectsShading.particlesGLSL) }

    public func prepare(_ time: Double) {
        let floats = Int(numen.effects.kEmitterFloats)
        var out = [Float](repeating: 0, count: floats * emitters.count)
        out.withUnsafeMutableBufferPointer { buffer in
            for (i, e) in emitters.enumerated() {
                numen.effects.pack(e, buffer.baseAddress! + i * floats)
            }
        }
        lock.store(out)
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let floats = Int(numen.effects.kEmitterFloats)
        let rows = lock.load()
        for (i, e) in emitters.enumerated() where e.count > 0 && rows.count >= (i + 1) * floats {
            let alpha = e.blend == numen.effects.Blend.Alpha
            let pipeline = context.pipeline(vertex: "fx_sprite_vertex", fragment: alpha ? "fx_sprite_alpha" : "fx_sprite_additive",
                                            blend: alpha ? .premultiplied : .additive, depthTest: true, depthWrite: false)
            let bytes = EffectsSources.bytes(context, rows, from: i * floats, count: floats)
            context.draw(pipeline, vertexCount: 6 * Int(e.count), instanceCount: 1, bytes: [bytes], states: [])
        }
    }
}
