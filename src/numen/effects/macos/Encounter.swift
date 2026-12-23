import Foundation
import NumenEffectsCore
import NumenHost

public typealias Encounter = numen.effects.Encounter

public struct EncounterLook {
    public var starSize: Float = 45
    public var brightness: Float = 1
    public var dustSize: Float = 900
    public var dust = SIMD4<Float>(0.05, 0.03, 0.02, 0.05)

    public init() {}
}

public final class GalaxyEncounter: Feature {
    public let encounter: Encounter
    public let orbit: numen.effects.Orbit
    public var look: EncounterLook
    public var spacing: Float = 0.5
    private let target = Locked<(step: Int, time: Float)>((0, 0))
    private var simulated = -1
    private let name: String

    public init(_ encounter: Encounter, look: EncounterLook = EncounterLook(), name: String = "encounter") {
        self.encounter = encounter
        orbit = numen.effects.trace(encounter)
        self.look = look
        self.name = name
    }

    public var stars: Int { Int(encounter.stars) }

    public func simulatedTime(_ time: Double) -> Float {
        let period = Double(max(encounter.period, encounter.duration))
        let t = time - (time / period).rounded(.down) * period
        return Float(min(t, Double(encounter.duration)))
    }

    public func cores(at time: Double) -> numen.effects.Cores {
        orbit.at(simulatedTime(time))
    }

    public var slots: Set<FeatureSlot> { [.compute, .blended] }
    public var metalSource: String { EffectsShading.metalEncounter(EffectsShading.encounter, EffectsShading.encounterMetal) }
    public var glslSource: String { EffectsShading.glslEncounter(EffectsShading.encounter, EffectsShading.encounterGLSL) }

    public func prepare(_ time: Double) {
        let t = simulatedTime(time)
        target.store((Int(numen.effects.stepsBetween(encounter, 0, t)), t))
    }

    private func block(_ context: FeatureContext, first: Int, last: Int, time: Float) -> (FeatureBytes, Int) {
        let b = numen.effects.stepBlock(encounter, orbit, Int32(first), Int32(last), spacing, time)
        let l = look
        let floats = Int(numen.effects.kEncounterRows) * 4
        let bytes = context.bytes(floats * 4) { pointer in
            let out = pointer.bindMemory(to: Float.self, capacity: floats)
            for i in 0..<floats { out[i] = b.rows[i] }
            out[52] = l.starSize; out[53] = l.brightness; out[54] = l.dustSize
            out[56] = l.dust.x; out[57] = l.dust.y; out[58] = l.dust.z; out[59] = l.dust.w
        }
        let reached = Int(b.last)
        return (bytes, reached)
    }

    private func state(_ context: FeatureContext) -> FeatureState {
        context.state(name, floatsPerItem: 8, items: stars, initial: nil)
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let goal = target.load()
        let star = state(context)
        if slot == .compute {
            if simulated < 0 || goal.step < simulated {
                context.step(star, function: "fx_encounter_seed", bytes: [block(context, first: 0, last: 0, time: 0).0])
                simulated = 0
            }
            while simulated < goal.step {
                let (bytes, reached) = block(context, first: simulated, last: goal.step, time: goal.time)
                context.step(star, function: "fx_encounter_step", bytes: [bytes])
                simulated = reached
            }
            return
        }
        let bytes = block(context, first: simulated, last: simulated, time: goal.time).0
        let shine = context.pipeline(vertex: "fx_star_vertex", fragment: "fx_star_fragment", blend: .additive, depthTest: true, depthWrite: false)
        context.draw(shine, vertexCount: 6 * stars, instanceCount: 1, bytes: [bytes], states: [star])
        let dust = context.pipeline(vertex: "fx_dust_vertex", fragment: "fx_dust_fragment", blend: .premultiplied, depthTest: true, depthWrite: false)
        context.draw(dust, vertexCount: 6 * stars, instanceCount: 1, bytes: [bytes], states: [star])
    }
}
