import Foundation
import NumenAudio
import NumenEffectsCore
import NumenHost

typealias V3 = numen.Vec3

func v3(_ x: Float, _ y: Float, _ z: Float) -> V3 { V3(x: x, y: y, z: z) }
func add(_ a: V3, _ b: V3) -> V3 { v3(a.x + b.x, a.y + b.y, a.z + b.z) }
func sub(_ a: V3, _ b: V3) -> V3 { v3(a.x - b.x, a.y - b.y, a.z - b.z) }
func scale(_ a: V3, _ s: Float) -> V3 { v3(a.x * s, a.y * s, a.z * s) }
func dot3(_ a: V3, _ b: V3) -> Float { a.x * b.x + a.y * b.y + a.z * b.z }
func mixed(_ a: V3, _ b: V3, _ t: Float) -> V3 { add(a, scale(sub(b, a), t)) }
func list(_ v: V3) -> String { String(format: "[%.3f,%.3f,%.3f]", v.x, v.y, v.z) }

var setup = numen.effects.meeting()
setup.stars = 1_500_000
let galaxies = GalaxyMerger(setup, sampled: 48000)
let massFirst = numen.effects.galaxyMass(setup.first), massSecond = numen.effects.galaxyMass(setup.second)

final class Rig {
    let baseYaw: Float = 0.3
    let basePitch: Float = 0.45
    var yaw: Float = 0
    var pitch: Float = 0.45
    var zoom: Float = 1
    var frozen: numen.render.Camera?
    var thawed: Float = -10
    var current = numen.render.Camera()

    func reset() {
        yaw = 0
        pitch = basePitch
        zoom = 1
        frozen = nil
        thawed = -10
    }

    func live(_ merger: numen.effects.Merger, time: Float) -> numen.render.Camera {
        let a = merger.core(0), b = merger.core(1)
        let centre = scale(add(scale(a, massFirst), scale(b, massSecond)), 1 / (massFirst + massSecond))
        let focus = mixed(centre, scale(add(a, b), 0.5), 0.6)
        let distance = zoom * (24 + 0.65 * merger.separation())
        let turn = baseYaw + yaw + 0.012 * time
        var c = numen.render.Camera()
        c.target = focus
        c.position = add(focus, v3(cos(pitch) * sin(turn) * distance, sin(pitch) * distance, cos(pitch) * cos(turn) * distance))
        c.verticalFov = 0.75
        c.nearPlane = 0.05
        c.farPlane = 5000
        return c
    }

    func update(_ merger: numen.effects.Merger, time: Float) {
        let target = live(merger, time: time)
        if let frozen {
            current = frozen
            return
        }
        let blend = min(max((time - thawed) / 1.5, 0), 1)
        if blend >= 1 {
            current = target
            return
        }
        let ease = blend * blend * (3 - 2 * blend)
        var c = target
        c.position = mixed(current.position, target.position, ease)
        c.target = mixed(current.target, target.target, ease)
        current = c
    }

    func freeze() { frozen = current }

    func thaw(at time: Float) {
        frozen = nil
        thawed = time
    }
}

let rig = Rig()
let scene = Scene()
scene.space.enabled = true
scene.space.ambient = v3(0, 0, 0)
scene.space.stars.density = 0
scene.space.stars.brightness = 0
scene.space.stars.bandStrength = 0
scene.space.nebula.density = 0
scene.space.nebula.brightness = 0
scene.space.light.intensity = 0
scene.space.light.discRadius = 0
scene.space.bloom.enabled = true
scene.space.bloom.threshold = 0.9
scene.space.bloom.knee = 0.7
scene.space.bloom.strength = 0.16
scene.space.bloom.levels = 6
scene.environment.shadows.enabled = false
scene.environment.tone.exposure = 1
scene.features.append(galaxies)
scene.cameraRig = { _ in rig.current }
rig.update(galaxies.merger, time: 0)

var audio = numen.audio.Engine()
if !audio.start(std.string(""), 0, 512) {
    FileHandle.standardError.write("collision: no audio device: \(String(audio.error()))\n".data(using: .utf8)!)
}
let rate = audio.sampleRate() > 0 ? audio.sampleRate() : 48000
_ = audio.store(std.string("deep"), numen.audio.mixed(numen.audio.drone(rate, 24, 36.71, 3), numen.audio.rumble(rate, 24, 5), 0.8, 0.35), 1)
_ = audio.store(std.string("swell"), numen.audio.mixed(numen.audio.drone(rate, 20, 73.42, 9), numen.audio.drone(rate, 20, 110.0, 13), 0.7, 0.45), 1)
audio.setBusVolume(std.string("master"), 0.6)
audio.setBusVolume(std.string("ambience"), 0.7)
audio.setBusVolume(std.string("effects"), 0.8)
let deepVoice = audio.loop(std.string("deep"), std.string("ambience"), 0.55, 3)
let swellVoice = audio.loop(std.string("swell"), std.string("effects"), 0.0, 3)
var swell: Float = 0
var heard: Double = 0

var cycle = 0
var cycleStart: Double = 0
var resetHeld = false
var dragging = -1
var orbiting = false
var dragPlane = (point: v3(0, 0, 0), normal: v3(0, 0, 1))

func simTime() -> Float { galaxies.merger.time() }

func restart(at time: Double) {
    cycleStart = time
    galaxies.merger.reset()
    dragging = -1
    orbiting = false
}

let host = Host(title: "Galaxy Collision - Open Numen", stage: .scene(scene))

scene.update = { scene in
    let r = host.input.isDown("r")
    if r && !resetHeld {
        restart(at: scene.time)
        rig.reset()
        cycle += 1
    }
    resetHeld = r
    let period = Double(galaxies.merger.setup().period)
    var target = scene.time - cycleStart
    if target < Double(galaxies.merger.time()) - 1e-3 {
        cycle = Int((scene.time / period).rounded(.down))
        restart(at: Double(cycle) * period)
        target = scene.time - cycleStart
    }
    if target >= period {
        let skipped = Int((target / period).rounded(.down))
        cycle += skipped
        restart(at: cycleStart + Double(skipped) * period)
        target = scene.time - cycleStart
    }
    galaxies.merger.advanceTo(Float(target))
    rig.update(galaxies.merger, time: simTime())
    let stress = galaxies.merger.stress()
    let now = Date().timeIntervalSince1970
    let dt = heard == 0 ? 0 : min(now - heard, 0.25)
    heard = now
    let goal = min(max(stress / 0.6, 0), 1)
    swell += (goal - swell) * Float(1 - exp(-dt * 1.5))
    audio.setVolume(deepVoice, 0.55 + 0.15 * swell)
    audio.setVolume(swellVoice, 0.05 + 0.9 * swell)
    audio.setPitch(swellVoice, 1 + 0.06 * swell)
    audio.update()
}

func ndc(_ at: MousePoint) -> numen.Vec2 {
    numen.Vec2(x: Float(at.x / max(host.mouse.width, 1) * 2 - 1), y: Float(1 - at.y / max(host.mouse.height, 1) * 2))
}

func pointer(_ at: MousePoint) -> numen.Ray { rig.current.ray(ndc(at), galaxies.aspect) }

func pick(_ at: MousePoint) -> Int {
    let vp = rig.current.viewProjection(galaxies.aspect, .ZeroToOne)
    let up = numen.normalize(rig.current.trueUp())
    let spot = ndc(at)
    var best = -1
    var score: Float = 1
    for which in 0...1 {
        let c = galaxies.merger.core(Int32(which))
        let extent = which == 0 ? setup.first.extent : setup.second.extent
        let centre = numen.effects.projected(vp, c), edge = numen.effects.projected(vp, add(c, scale(up, 0.55 * extent)))
        guard centre.z > 1e-4, edge.z > 1e-4 else { continue }
        let reach = max(abs(edge.y - centre.y), 0.06)
        let dx = (spot.x - centre.x) * galaxies.aspect, dy = spot.y - centre.y
        let s = sqrt(dx * dx + dy * dy) / reach
        if s < score {
            score = s
            best = which
        }
    }
    return best
}

func onPlane(_ ray: numen.Ray) -> V3? {
    let facing = dot3(ray.direction, dragPlane.normal)
    guard abs(facing) > 1e-4 else { return nil }
    let t = dot3(sub(dragPlane.point, ray.origin), dragPlane.normal) / facing
    guard t > 0 else { return nil }
    return add(ray.origin, scale(ray.direction, t))
}

host.mouse.onDragStart = { drag in
    let which = pick(drag.start)
    if which >= 0 {
        dragging = which
        let c = galaxies.merger.core(Int32(which))
        dragPlane = (c, numen.normalize(sub(rig.current.target, rig.current.position)))
        rig.freeze()
        galaxies.merger.grab(Int32(which), c)
    } else {
        orbiting = true
    }
}

host.mouse.onDrag = { drag in
    if dragging >= 0 {
        if let target = onPlane(pointer(drag.current)) { galaxies.merger.grab(Int32(dragging), target) }
    } else if orbiting {
        rig.yaw -= Float(drag.delta.x) * 0.006
        rig.pitch = min(max(rig.pitch + Float(drag.delta.y) * 0.006, -1.35), 1.35)
        if rig.frozen == nil { rig.update(galaxies.merger, time: simTime()) }
    }
}

host.mouse.onDragEnd = { _ in
    if dragging >= 0 {
        galaxies.merger.release()
        rig.thaw(at: simTime())
    }
    dragging = -1
    orbiting = false
}

host.mouse.onZoom = { factor in
    rig.zoom = min(max(rig.zoom / Float(factor), 0.12), 4)
    if rig.frozen == nil { rig.update(galaxies.merger, time: simTime()) }
}

func screen(_ p: V3) -> String {
    let c = numen.effects.projected(rig.current.viewProjection(galaxies.aspect, .ZeroToOne), p)
    guard c.z > 1e-4 else { return "null" }
    return String(format: "[%.4f,%.4f]", c.x, c.y)
}

func disc(_ which: Int) -> String {
    let c = galaxies.merger.core(Int32(which))
    let g = which == 0 ? setup.first : setup.second
    let up = numen.normalize(numen.cross(numen.cross(sub(rig.current.target, rig.current.position), v3(0, 1, 0)), sub(rig.current.target, rig.current.position)))
    let edge = add(c, scale(up, 2 * g.starScale))
    let vp = rig.current.viewProjection(galaxies.aspect, .ZeroToOne)
    let a = numen.effects.projected(vp, c), b = numen.effects.projected(vp, edge)
    guard a.z > 1e-4, b.z > 1e-4 else { return "0" }
    return String(format: "%.4f", abs(b.y - a.y))
}

host.handle("merger") { _ in
    let m = galaxies.merger
    return success([
        ("time", String(format: "%.3f", m.time())),
        ("stars", String(m.stars())),
        ("sampled", String(m.sampled())),
        ("separation", String(format: "%.3f", m.separation())),
        ("closest", String(format: "%.3f", m.closest())),
        ("loose", String(m.loose(1.6))),
        ("bound_first", String(format: "%.4f", m.bound(0, 1.2))),
        ("bound_second", String(format: "%.4f", m.bound(1, 1.2))),
        ("stress", String(format: "%.4f", m.stress())),
        ("arms_first", String(format: "%.4f", m.arms(0))),
        ("arms_second", String(format: "%.4f", m.arms(1))),
        ("coherence_first", String(format: "%.4f", m.disc(0).coherence)),
        ("swell", String(format: "%.4f", swell)),
        ("cycle", String(cycle)),
        ("epoch", String(m.epoch())),
        ("grabbed", String(m.grabbed())),
        ("first", list(m.core(0))),
        ("second", list(m.core(1))),
        ("first_ndc", screen(m.core(0))),
        ("second_ndc", screen(m.core(1))),
        ("first_disc", disc(0)),
        ("second_disc", disc(1)),
        ("yaw", String(format: "%.4f", rig.yaw)),
        ("pitch", String(format: "%.4f", rig.pitch)),
        ("zoom", String(format: "%.4f", rig.zoom)),
        ("distance", String(format: "%.3f", numen.length(sub(rig.current.position, rig.current.target)))),
    ])
}

host.handle("audio") { arguments in
    var words = numen.audio.Words()
    for a in arguments { words.push_back(std.string(a)) }
    return String(audio.answer(words))
}

host.run()
