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

public typealias ParticleSystem = numen.effects.System

public final class ParticleSystems: Feature {
    public var systems: [ParticleSystem]
    public let name: String
    private var schedules: [numen.effects.Schedule]
    private let plan = Locked<(id: Int, rows: [[Float]], warm: [[[Float]]], reset: Bool)>((0, [], [], false))
    private let pending = Locked<[Int: Int]>([:])
    private var lastTime: Double?
    private var ran = 0
    private let wanted = Locked<[(system: Int, done: ([Float], UInt32) -> Void)]>([])

    public init(_ systems: [ParticleSystem], name: String = "particle-systems") {
        self.systems = systems
        self.name = name
        schedules = systems.map { _ in numen.effects.Schedule() }
    }

    public func burst(_ system: Int, _ count: Int) {
        var queued = pending.load()
        queued[system, default: 0] += count
        pending.store(queued)
    }

    public func inspect(_ system: Int, _ done: @escaping (_ floats: [Float], _ step: UInt32) -> Void) {
        wanted.store(wanted.load() + [(system, done)])
    }

    private func surface(_ s: ParticleSystem) -> Bool { s.interaction == .Fluid && s.fluid.surface }

    public var slots: Set<FeatureSlot> { systems.contains { surface($0) } ? [.compute, .offscreen, .blended, .post] : [.compute, .blended] }
    public var metalSource: String { EffectsShading.metalSystems() }
    public var glslSource: String { EffectsShading.glslSystems() }

    public var warmLimit: Double = 12

    private var warmSpan: Double {
        let longest = systems.map { Double($0.source.lifetime) * (1 + Double(max($0.source.lifetimeSpread, 0))) }.max() ?? 0
        return min(longest, warmLimit)
    }

    private func frame(_ dt: Float, _ queued: inout [Int: Int]) -> [[Float]] {
        let rows = Int(numen.effects.kSystemRows) * 4
        var made: [[Float]] = []
        for (i, system) in systems.enumerated() {
            if let extra = queued.removeValue(forKey: i) { schedules[i].burst += Int32(extra) }
            var out = [Float](repeating: 0, count: rows)
            if dt > 0 {
                let spawn = numen.effects.advance(&schedules[i], system, dt)
                out.withUnsafeMutableBufferPointer { numen.effects.packSystem(system, schedules[i], spawn, dt, $0.baseAddress!) }
                schedules[i].previous = system.source.origin
                schedules[i].started = true
            } else {
                let spawn = numen.effects.Spawn()
                out.withUnsafeMutableBufferPointer { numen.effects.packSystem(system, schedules[i], spawn, 0, $0.baseAddress!) }
            }
            let parent = Int(system.sub.parent)
            if parent >= 0 && parent < i { out[85 * 4 + 3] = Float(systems[parent].capacity) }
            made.append(out)
        }
        return made
    }

    public func prepare(_ time: Double) {
        let step = 1.0 / 20.0
        while schedules.count < systems.count { schedules.append(numen.effects.Schedule()) }
        let current = plan.load()
        let previous = lastTime
        lastTime = time
        let d = previous.map { time - $0 } ?? 0
        if previous != nil && d == 0 && current.rows.count == systems.count { return }
        let restart = previous.map { time < $0 || time - $0 > warmSpan } ?? true
        var queued = pending.load()
        pending.store([:])
        var at = previous ?? time
        if restart {
            at = max(0, time - warmSpan)
            schedules = systems.map { _ in
                var schedule = numen.effects.Schedule()
                schedule.time = at
                return schedule
            }
        } else if d <= 0.25 {
            plan.store((current.id + 1, frame(Float(min(max(d, 1e-4), step)), &queued), [], false))
            return
        }
        var none: [Int: Int] = [:]
        var warm: [[[Float]]] = []
        while time - at > step + 1e-6 {
            at += step
            warm.append(frame(Float(step), &none))
        }
        let last = Float(max(time - at, restart && warm.isEmpty ? 1.0 / 60.0 : 1e-4))
        plan.store((current.id + 1, frame(last, &queued), warm, restart))
    }

    private func block(_ context: FeatureContext, _ rows: [Float], pass: (Float, Float)? = nil) -> FeatureBytes {
        context.bytes(rows.count * 4) { pointer in
            let out = pointer.bindMemory(to: Float.self, capacity: rows.count)
            rows.withUnsafeBufferPointer { out.update(from: $0.baseAddress!, count: rows.count) }
            if let pass {
                out[Int(numen.effects.kPassRow) * 4] = pass.0
                out[Int(numen.effects.kPassRow) * 4 + 1] = pass.1
            }
        }
    }

    private func particles(_ context: FeatureContext, _ i: Int) -> FeatureState {
        let capacity = max(Int(systems[i].capacity), 1)
        return context.state("\(name).\(i).p", floatsPerItem: Int(numen.effects.kParticleFloats), items: capacity) { pointer in
            for item in 0..<capacity {
                pointer[item * 16 + 3] = -1
                pointer[item * 16 + 11] = 1
                pointer[item * 16 + 12] = -1
                pointer[item * 16 + 13] = -1
            }
        }
    }

    private func keys(_ context: FeatureContext, _ i: Int, _ tag: String) -> FeatureState {
        context.state("\(name).\(i).\(tag)", floatsPerItem: 4, items: Int(numen.effects.keysFor(systems[i])), initial: nil)
    }

    private func items(_ context: FeatureContext, _ i: Int, _ tag: String, _ count: Int) -> FeatureState {
        context.state("\(name).\(i).\(tag)", floatsPerItem: 16, items: count, initial: nil)
    }

    private func sort(_ context: FeatureContext, _ rows: [Float], _ first: FeatureState, _ second: FeatureState, count: Int, dummy: FeatureState) -> FeatureState {
        var source = first, target = second
        var k = 2
        while k <= count {
            var j = k / 2
            while j > 0 {
                context.step(target, function: "fx_sys_sort", bytes: [block(context, rows, pass: (Float(j), Float(k)))], reads: [source, dummy, dummy])
                swap(&source, &target)
                j /= 2
            }
            k *= 2
        }
        return source
    }

    private func grid(_ context: FeatureContext, _ i: Int, _ rows: [Float], _ bytes: FeatureBytes, _ p: FeatureState, dummy: FeatureState) -> (keys: FeatureState, cells: FeatureState, sorted: FeatureState) {
        let s = systems[i]
        let count = Int(numen.effects.keysFor(s))
        let first = keys(context, i, "k0"), second = keys(context, i, "k1")
        context.step(first, function: "fx_sys_cellkeys", bytes: [bytes], reads: [p, dummy, dummy])
        let sorted = sort(context, rows, first, second, count: count, dummy: dummy)
        let cells = context.state("\(name).\(i).c", floatsPerItem: 4, items: Int(numen.effects.tableFor(s)), initial: nil)
        context.step(cells, function: "fx_sys_cells", bytes: [bytes], reads: [sorted, dummy, dummy])
        let gathered = items(context, i, "s0", count)
        context.step(gathered, function: "fx_sys_gather", bytes: [bytes], reads: [p, sorted, dummy])
        return (sorted, cells, gathered)
    }

    private func drawKeys(_ context: FeatureContext, _ i: Int) -> FeatureState {
        let count = Int(numen.effects.keysFor(systems[i]))
        return keys(context, i, Int(numen.effects.sortPasses(Int32(count))) % 2 == 0 ? "d0" : "d1")
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let current = plan.load()
        guard current.rows.count == systems.count, !systems.isEmpty else { return }
        let dummy = context.state("\(name).none", floatsPerItem: 4, items: 1, initial: nil)
        if slot == .compute {
            let asked = wanted.load()
            if !asked.isEmpty {
                wanted.store([])
                for request in asked where request.system >= 0 && request.system < systems.count {
                    let step = schedules[request.system].step
                    context.read(particles(context, request.system)) { floats in request.done(floats, step) }
                }
            }
            guard current.id != ran else { return }
            ran = current.id
            if current.reset {
                for i in systems.indices { context.step(particles(context, i), function: "fx_sys_reset", bytes: [block(context, current.rows[i])]) }
            }
            for rows in current.warm { simulate(context, rows, dummy: dummy, final: false) }
            simulate(context, current.rows, dummy: dummy, final: true)
            return
        }
        drawSlots(slot, context, current, dummy: dummy)
    }

    private func simulate(_ context: FeatureContext, _ frame: [[Float]], dummy: FeatureState, final: Bool) {
        var states: [FeatureState] = []
        for (i, s) in systems.enumerated() {
            let rows = frame[i]
            let bytes = block(context, rows)
            let p = particles(context, i)
            states.append(p)
            let parent = s.sub.parent >= 0 && Int(s.sub.parent) < i ? states[Int(s.sub.parent)] : dummy
            let solid = s.grid.resolution > 1
                ? context.state("\(name).\(i).grid", floatsPerItem: 4, items: Int(s.grid.items())) { s.grid.pack($0) }
                : dummy
            context.step(p, function: "fx_sys_update", bytes: [bytes], reads: [parent, dummy, solid])
            switch s.interaction {
            case .Fluid:
                let g = grid(context, i, rows, bytes, p, dummy: dummy)
                var now = g.sorted, next = items(context, i, "s1", Int(numen.effects.keysFor(s)))
                for _ in 0..<max(Int(s.fluid.iterations), 1) {
                    context.step(now, function: "fx_sys_lambda", bytes: [bytes], reads: [dummy, g.cells, dummy])
                    context.step(next, function: "fx_sys_delta", bytes: [bytes], reads: [now, g.cells, solid])
                    swap(&now, &next)
                }
                context.step(p, function: "fx_sys_final", bytes: [bytes], reads: [now, g.cells, g.keys])
            case .Gravity:
                let copy = items(context, i, "s0", max(Int(s.capacity), 1))
                context.step(copy, function: "fx_sys_copy", bytes: [bytes], reads: [p, dummy, dummy])
                context.step(p, function: "fx_sys_gravity", bytes: [bytes], reads: [copy, dummy, solid])
            case .Flock:
                let g = grid(context, i, rows, bytes, p, dummy: dummy)
                context.step(p, function: "fx_sys_flock", bytes: [bytes], reads: [g.sorted, g.cells, solid])
            default:
                if s.shadow > 0 && final {
                    let g = grid(context, i, rows, bytes, p, dummy: dummy)
                    context.step(p, function: "fx_sys_shadow", bytes: [bytes], reads: [dummy, g.cells, dummy])
                }
            }
            if s.sorted && final {
                let count = Int(numen.effects.keysFor(s))
                let first = keys(context, i, "d0"), second = keys(context, i, "d1")
                context.step(first, function: "fx_sys_depthkeys", bytes: [bytes], reads: [p, dummy, dummy])
                _ = sort(context, rows, first, second, count: count, dummy: dummy)
            }
        }
    }

    private func drawSlots(_ slot: FeatureSlot, _ context: FeatureContext, _ current: (id: Int, rows: [[Float]], warm: [[[Float]]], reset: Bool), dummy: FeatureState) {
        if slot == .offscreen {
            for (i, s) in systems.enumerated() where surface(s) && s.capacity > 0 {
                let bytes = block(context, current.rows[i])
                let near = context.target("\(name).\(i).near", format: .r32Float, scale: 1)
                let smooth = context.target("\(name).\(i).smooth", format: .r32Float, scale: 1)
                let thick = context.target("\(name).\(i).thick", format: .r32Float, scale: 1)
                let states = [particles(context, i), dummy, dummy, dummy]
                let splat = context.pipeline(vertex: "fx_sys_splat_vertex", fragment: "fx_sys_splat_depth", blend: .minimum, depthTest: false, depthWrite: false)
                context.draw(splat, into: near, clear: SIMD4<Float>(1e9, 1e9, 1e9, 1e9), vertexCount: 6 * Int(s.capacity), instanceCount: 1,
                             bytes: [bytes], states: states, textures: [])
                let depth = context.pipeline(vertex: "fx_sys_splat_vertex", fragment: "fx_sys_splat_thickness", blend: .additive, depthTest: false, depthWrite: false)
                context.draw(depth, into: thick, clear: SIMD4<Float>(0, 0, 0, 0), vertexCount: 6 * Int(s.capacity), instanceCount: 1,
                             bytes: [bytes], states: states, textures: [])
                let across = context.pipeline(vertex: "fx_sys_screen", fragment: "fx_sys_blur_across", blend: .opaque, depthTest: false, depthWrite: false)
                context.draw(across, into: smooth, clear: nil, vertexCount: 3, instanceCount: 1, bytes: [bytes], states: [], textures: [near])
                let down = context.pipeline(vertex: "fx_sys_screen", fragment: "fx_sys_blur_down", blend: .opaque, depthTest: false, depthWrite: false)
                context.draw(down, into: near, clear: nil, vertexCount: 3, instanceCount: 1, bytes: [bytes], states: [], textures: [smooth])
            }
            return
        }
        if slot == .post {
            for (i, s) in systems.enumerated() where surface(s) && s.capacity > 0 {
                let near = context.target("\(name).\(i).near", format: .r32Float, scale: 1)
                let thick = context.target("\(name).\(i).thick", format: .r32Float, scale: 1)
                let composite = context.pipeline(vertex: "fx_sys_screen", fragment: "fx_sys_surface", blend: .opaque, depthTest: false, depthWrite: false)
                context.draw(composite, vertexCount: 3, instanceCount: 1, bytes: [block(context, current.rows[i])], states: [], textures: [near, thick])
            }
            return
        }
        guard slot == .blended else { return }
        for (i, s) in systems.enumerated() where s.capacity > 0 && !surface(s) {
            let alpha = s.source.blend == numen.effects.Blend.Alpha
            let pipeline = context.pipeline(vertex: "fx_sys_vertex", fragment: "fx_sys_fragment", blend: alpha ? .premultiplied : .additive,
                                            depthTest: true, depthWrite: false)
            let order = s.sorted ? drawKeys(context, i) : dummy
            context.draw(pipeline, vertexCount: 6 * Int(s.capacity), instanceCount: 1, bytes: [block(context, current.rows[i])],
                         states: [particles(context, i), order, dummy, dummy])
        }
    }
}
