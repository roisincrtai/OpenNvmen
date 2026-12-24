import Foundation
import NumenAudio
import NumenEffects
import NumenEffectsCore
import NumenHost
import NumenRender
import NumenSound

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v4(_ x: Float, _ y: Float, _ z: Float, _ w: Float) -> numen.Vec4 { numen.Vec4(x: x, y: y, z: z, w: w) }

let scene = Scene()

func placed(_ mesh: MeshData, at position: numen.Vec3, material: Material = Material()) {
    let m = scene.add(mesh, material: material)
    var t = Transform()
    t.position = position
    m.transform = t
}

func collider(_ kind: numen.effects.ColliderKind, _ position: numen.Vec3, normal: numen.Vec3 = v3(0, 1, 0), extent: numen.Vec3 = v3(1, 1, 1), radius: Float = 1) -> numen.effects.Collider {
    var c = numen.effects.Collider()
    c.kind = kind
    c.position = position
    c.normal = normal
    c.extent = extent
    c.radius = radius
    return c
}

func field(_ kind: numen.effects.FieldKind, _ position: numen.Vec3, axis: numen.Vec3 = v3(0, 1, 0), extent: numen.Vec3 = v3(1e9, 1e9, 1e9),
           strength: Float, radius: Float = 1e9, scale: Float = 1, rate: Float = 0) -> numen.effects.ForceField {
    var f = numen.effects.ForceField()
    f.kind = kind
    f.position = position
    f.axis = axis
    f.extent = extent
    f.strength = strength
    f.radius = radius
    f.scale = scale
    f.rate = rate
    return f
}

scene.environment.atmosphere.turbidity = 3.5
scene.environment.fog.density = 0.004
scene.environment.fog.falloff = 0.08
scene.environment.fog.sunScatter = 0.35
scene.environment.shadows.radius = 40
scene.environment.shadows.depth = 120
scene.environment.tone.exposure = 1.1
scene.sunPath = { time in Sun(azimuth: 2.3 + 0.02 * Float(sin(time / 90)), elevation: 0.42) }

placed(numen.render.plane(numen.Vec2(x: 0, y: 0), numen.Vec2(x: 160, y: 160), 64, 64, v3(0.42, 0.38, 0.33), 0.92), at: v3(0, 0, 0))
placed(numen.render.box(v3(5, 3.2, 0.3), v3(0.32, 0.33, 0.35), 0.45), at: v3(-6, 1.6, -3.15))
placed(numen.render.box(v3(1.2, 0.9, 0.7), v3(0.25, 0.24, 0.23), 0.6), at: v3(-6.2, 0.45, 0.6))
placed(numen.render.cylinder(0.3, 0.9, 32, v3(0.18, 0.1, 0.07), 0.7), at: v3(0, 0, 0))
placed(numen.render.box(v3(1.3, 0.05, 1.3), v3(0.8, 0.82, 0.85), 0.2), at: v3(6, 0.025, 0))
for (x, z, w, d) in [(5.375, 0.0, 0.05, 1.3), (6.625, 0.0, 0.05, 1.3), (6.0, -0.625, 1.3, 0.05), (6.0, 0.625, 1.3, 0.05)] as [(Float, Float, Float, Float)] {
    placed(numen.render.box(v3(w, 0.9, d), v3(0.55, 0.6, 0.62), 0.15), at: v3(x, 0.45, z))
}

var grinder = Emitter()
grinder.seed = 3
grinder.shape = numen.effects.Shape.Point
grinder.origin = v3(-6, 1.05, 0.2)
grinder.direction = numen.normalize(v3(0.15, 0.25, -1))
grinder.spread = 0.22
grinder.speed = 11
grinder.speedSpread = 0.35
grinder.lifetime = 1.6
grinder.lifetimeSpread = 0.5
grinder.drag = 0.25
grinder.sizeStart = 0.012
grinder.sizeEnd = 0.006
grinder.brightness = 6
grinder.fadeIn = 0
grinder.floor = 0
var sparks = ParticleSystem(grinder)
sparks.capacity = 6000
sparks.rate = 2600
sparks.sprite = .Spark
sparks.shutter = 1.0 / 30
sparks.addColour(0, v4(1.0, 0.85, 0.55, 1))
sparks.addColour(0.35, v4(1.0, 0.45, 0.1, 1))
sparks.addColour(1, v4(0.5, 0.06, 0.0, 0))
sparks.addCollider(collider(.Plane, v3(-6, 0, -3.0), normal: v3(0, 0, 1)))
sparks.addCollider(collider(.Box, v3(-6.2, 0.45, 0.6), extent: v3(0.6, 0.45, 0.35)))
sparks.response.bounce = 0.35
sparks.response.friction = 0.3

var shards = grinder
shards.seed = 4
shards.spread = 0.9
shards.speed = 3.5
shards.lifetime = 0.5
shards.sizeStart = 0.007
shards.sizeEnd = 0.003
shards.brightness = 4
var fragments = ParticleSystem(shards)
fragments.capacity = 18000
fragments.sprite = .Spark
fragments.shutter = 1.0 / 30
fragments.sub.trigger = .Collision
fragments.sub.parent = 0
fragments.sub.perParent = 3
fragments.sub.inherit = 0.4
fragments.addColour(0, v4(1.0, 0.6, 0.2, 1))
fragments.addColour(1, v4(0.6, 0.08, 0.0, 0))
fragments.response.bounce = 0.3

var flame = Emitter()
flame.seed = 5
flame.shape = numen.effects.Shape.Disc
flame.origin = v3(0, 0.88, 0)
flame.extent = v3(0.26, 0.02, 0.26)
flame.spread = 0.2
flame.speed = 0.6
flame.gravity = v3(0, 3.5, 0)
flame.lifetime = 0.7
flame.turbulence = 3
flame.turbulenceRate = 3
flame.sizeStart = 0.16
flame.sizeEnd = 0.04
flame.brightness = 0.5
flame.fadeIn = 0.15
var fire = ParticleSystem(flame)
fire.capacity = 4096
fire.rate = 500
fire.sprite = .Smoke
fire.spin = 1.5
fire.spinSpread = 1
fire.addColour(0, v4(1.0, 0.75, 0.35, 0.9))
fire.addColour(0.5, v4(1.0, 0.35, 0.08, 0.6))
fire.addColour(1, v4(0.3, 0.05, 0.02, 0))

var puff = Emitter()
puff.seed = 6
puff.shape = numen.effects.Shape.Disc
puff.origin = v3(0, 1.1, 0)
puff.extent = v3(0.22, 0.05, 0.22)
puff.spread = 0.25
puff.speed = 0.9
puff.gravity = v3(0, 0.55, 0)
puff.drag = 0.35
puff.lifetime = 11
puff.lifetimeSpread = 0.25
puff.fadeIn = 0.06
puff.lit = true
puff.blend = numen.effects.Blend.Alpha
var smoke = ParticleSystem(puff)
smoke.capacity = 8192
smoke.rate = 520
smoke.sprite = .Smoke
smoke.sorted = true
smoke.soft = 0.4
smoke.shadow = 1
smoke.rotation = 6.2832
smoke.spin = 0.25
smoke.spinSpread = 1
smoke.addColour(0, v4(0.22, 0.2, 0.19, 0.55))
smoke.addColour(0.3, v4(0.42, 0.41, 0.4, 0.4))
smoke.addColour(1, v4(0.6, 0.6, 0.62, 0))
smoke.addSize(0, 0.18)
smoke.addSize(0.4, 1.0)
smoke.addSize(1, 2.4)
smoke.addField(field(.Wind, v3(0, 6, 0), axis: v3(1, 0, 0.3), extent: v3(30, 4, 30), strength: 1.6, radius: 2, scale: 0.4))
smoke.addField(field(.Noise, v3(0, 0, 0), strength: 0.6, scale: 0.35, rate: 0.15))
var glow = numen.effects.PointLight()
glow.position = v3(0, 1.0, 0)
glow.colour = v3(1.0, 0.45, 0.15)
glow.intensity = 6
glow.range = 4
smoke.addLight(glow)

var ember = Emitter()
ember.seed = 7
ember.shape = numen.effects.Shape.Disc
ember.origin = v3(0, 0.95, 0)
ember.extent = v3(0.25, 0.02, 0.25)
ember.spread = 0.4
ember.speed = 1.6
ember.gravity = v3(0, 1.2, 0)
ember.drag = 0.6
ember.lifetime = 3.5
ember.sizeStart = 0.008
ember.sizeEnd = 0.004
ember.brightness = 5
ember.flicker = 0.7
var embers = ParticleSystem(ember)
embers.capacity = 2048
embers.rate = 70
embers.sprite = .Spark
embers.addColour(0, v4(1.0, 0.6, 0.2, 1))
embers.addColour(1, v4(0.7, 0.1, 0.0, 0))
embers.addField(field(.Noise, v3(0, 0, 0), strength: 2.5, scale: 1.2, rate: 0.5))
embers.addField(field(.Wind, v3(0, 6, 0), axis: v3(1, 0, 0.3), extent: v3(30, 4, 30), strength: 1.6, radius: 2, scale: 0.6))

var column = Emitter()
column.seed = 8
column.shape = numen.effects.Shape.Box
column.origin = v3(5.75, 0.6, -0.3)
column.extent = v3(0.33, 0.5, 0.3)
column.speed = 0
column.speedSpread = 0
column.lifetime = 1e6
column.lifetimeSpread = 0
column.sizeStart = 0.045
column.sizeEnd = 0.045
column.sizeSpread = 0
column.fadeIn = 0
var water = ParticleSystem(column)
water.capacity = 9000
water.rate = 0
water.radius = 0.01
water.interaction = .Fluid
water.fluid.radius = 0.08
water.fluid.iterations = 4
water.fluid.viscosity = 0.03
water.fluid.surface = true
water.response.bounce = 0
water.response.friction = 0.05
water.addCollider(collider(.InsideBox, v3(6, 0.95, 0), extent: v3(0.6, 0.9, 0.6)))

var grit = Emitter()
grit.seed = 9
grit.shape = numen.effects.Shape.Box
grit.origin = v3(-10, 2.5, -18)
grit.extent = v3(40, 2.5, 6)
grit.direction = v3(1, 0.1, 0.05)
grit.spread = 0.5
grit.speed = 6
grit.gravity = v3(0, -0.4, 0)
grit.drag = 0.5
grit.lifetime = 9
grit.lifetimeSpread = 0.4
grit.sizeStart = 0.25
grit.sizeEnd = 0.6
grit.fadeIn = 0.2
grit.lit = true
grit.blend = numen.effects.Blend.Alpha
grit.floor = 0
var dust = ParticleSystem(grit)
dust.capacity = 200_000
dust.rate = 200_000 / 9
dust.sprite = .Dust
dust.soft = 1
dust.addColour(0, v4(0.62, 0.5, 0.36, 0.0))
dust.addColour(0.2, v4(0.62, 0.5, 0.36, 0.04))
dust.addColour(1, v4(0.66, 0.55, 0.42, 0))
dust.addField(field(.Wind, v3(0, 0, -10), axis: v3(1, 0.04, 0.08), extent: v3(80, 12, 30), strength: 7, radius: 4, scale: 0.8))
dust.addField(field(.Noise, v3(0, 0, 0), strength: 4, scale: 0.08, rate: 0.3))
dust.addField(field(.Vortex, v3(4, 0, -16), strength: 5, radius: 9, scale: 0.3, rate: 1.5))
dust.response.bounce = 0.1
dust.response.friction = 0.6

let effects = ParticleSystems([sparks, fragments, fire, smoke, embers, water, dust])
scene.features.append(effects)

var poured = -1.0
var pourAgain = false
var seen = 0.0
scene.update = { scene in
    let jumped = scene.time < seen || scene.time - seen > 12
    seen = scene.time
    if scene.time - poured > 24 || poured < 0 || pourAgain || jumped {
        pourAgain = false
        poured = scene.time
        effects.burst(5, 9000)
    }
    let sweep = Float(sin(scene.time * 0.7))
    effects.systems[0].source.direction = numen.normalize(v3(0.15 + 0.35 * sweep, 0.25, -1))
}

scene.camera.nearPlane = 0.05
scene.camera.farPlane = 2000
scene.camera.verticalFov = 0.75
scene.camera.position = v3(0, 2.6, 9)
scene.camera.target = v3(0, 1.1, 0)
scene.path.duration = 96
scene.path.add(v3(-3.5, 1.6, 3.2), v3(-6, 0.8, -2), 0.7)
scene.path.add(v3(-4.0, 1.3, 2.4), v3(-6, 0.9, -2.2), 0.6)
scene.path.add(v3(-1.5, 2.2, 4.5), v3(0, 2.2, 0), 0.75)
scene.path.add(v3(2.0, 3.0, 5.0), v3(0.5, 3.0, 0), 0.8)
scene.path.add(v3(6.0, 2.1, 2.6), v3(6, 0.4, 0), 0.7)
scene.path.add(v3(7.8, 1.6, 2.2), v3(6, 0.4, 0), 0.7)
scene.path.add(v3(10, 4.0, 10), v3(2, 2.5, -14), 0.85)
scene.path.add(v3(2, 3.0, 9), v3(-1, 1.3, -1), 0.8)

let sound = Soundtrack()
sound.endless("wind", volume: 0.35) { numen.audio.wind(sound.rate, 12, 0.7, $0) }
sound.endless("fire", volume: 0.8, fade: 2, drift: 0.3, bus: "effects", at: v3(0, 1, 0), near: 1, far: 40) {
    numen.audio.crackle(sound.rate, 10, $0)
}
sound.endless("grinder", volume: 0.6, fade: 1, drift: 0.2, bus: "effects", at: v3(-6, 1, 0.2), near: 1, far: 50) {
    numen.audio.mixed(numen.audio.hum(sound.rate, 8, 190, $0), numen.audio.crackle(sound.rate, 8, $0 &+ 1), 0.5, 0.9)
}
sound.endless("water", volume: 0.5, fade: 2, drift: 0.3, bus: "effects", at: v3(6, 0.4, 0), near: 1, far: 30) {
    numen.audio.lapping(sound.rate, 10, $0)
}
sound.follow(scene)

let host = Host(title: "Particles - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)

let names = ["sparks", "fragments", "fire", "smoke", "embers", "water", "dust"]
let tank = (lower: v3(5.4, 0.05, -0.6), upper: v3(6.6, 1.85, 0.6))
let measuring = NSLock()
var measured = [String](repeating: "{}", count: names.count)

func measure(_ index: Int, _ floats: [Float], _ step: UInt32) -> String {
    var alive = 0, hit = 0, away = 0, inside = 0, counted = 0
    var sumY: Float = 0, top: Float = -1e9, bottom: Float = 1e9, speed: Float = 0, energy: Float = 0, density: Float = 0
    let count = floats.count / 16
    for k in 0..<count {
        let f = k * 16
        guard floats[f + 3] >= 0 else { continue }
        alive += 1
        let y = floats[f + 1], vx = floats[f + 4], vy = floats[f + 5], vz = floats[f + 6]
        let v2 = vx * vx + vy * vy + vz * vz
        sumY += y
        top = max(top, y)
        bottom = min(bottom, y)
        speed += v2.squareRoot()
        energy += 0.5 * v2
        let struck = floats[f + 13]
        if struck > 0 && Float(step) - struck < 30 {
            hit += 1
            if vz > 0.2 { away += 1 }
        }
        let x = floats[f], z = floats[f + 2]
        if x >= tank.lower.x - 0.01 && x <= tank.upper.x + 0.01 && y >= tank.lower.y - 0.01 && y <= tank.upper.y + 0.01
            && z >= tank.lower.z - 0.01 && z <= tank.upper.z + 0.01 {
            inside += 1
            if abs(x - 6) < 0.4 && abs(z) < 0.4 && y > 0.15 { density += floats[f + 14]; counted += 1 }
        }
    }
    let n = Float(max(alive, 1))
    let fields: [(String, String)] = [
        ("name", json(names[index])), ("capacity", String(Int(effects.systems[index].capacity))), ("alive", String(alive)),
        ("hit", String(hit)), ("away", String(away)), ("inside", String(inside)),
        ("mean_y", String(format: "%.4f", sumY / n)), ("top", String(format: "%.4f", alive > 0 ? top : 0)),
        ("bottom", String(format: "%.4f", alive > 0 ? bottom : 0)), ("speed", String(format: "%.4f", speed / n)),
        ("energy", String(format: "%.5f", energy / n)), ("density", String(format: "%.2f", counted > 0 ? density / Float(counted) : 0)),
        ("step", String(step)),
    ]
    return "{" + fields.map { "\(json($0.0)):\($0.1)" }.joined(separator: ",") + "}"
}

host.handle("particles") { arguments in
    if arguments == ["pour"] {
        pourAgain = true
        return success([("poured", "true")])
    }
    guard arguments.isEmpty else { return failure("usage: particles [pour]") }
    for index in names.indices {
        effects.inspect(index) { floats, step in
            let line = measure(index, floats, step)
            measuring.lock()
            measured[index] = line
            measuring.unlock()
        }
    }
    measuring.lock()
    let list = measured.joined(separator: ",")
    measuring.unlock()
    return success([("time", String(format: "%.3f", scene.time)), ("since_pour", String(format: "%.3f", scene.time - poured)),
                    ("rest_density", String(format: "%.1f", effects.systems[5].fluid.density)), ("systems", "[\(list)]")])
}
host.run()
