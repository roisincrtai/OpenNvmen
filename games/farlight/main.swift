import Foundation
import NumenEffects
import NumenEffectsCore
import NumenHost
import NumenProcedural
import NumenRender
import FarlightCore

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v4(_ x: Float, _ y: Float, _ z: Float, _ w: Float) -> numen.Vec4 { numen.Vec4(x: x, y: y, z: z, w: w) }

func placed(_ position: numen.Vec3, _ rotation: numen.Quat = numen.Quat(), _ scale: numen.Vec3 = v3(1, 1, 1)) -> Transform {
    var t = Transform()
    t.position = position
    t.rotation = rotation
    t.scale = scale
    return t
}

func looked(_ kind: numen.render.LookKind, _ setup: (inout Look) -> Void) -> Material {
    var material = Material()
    material.look.kind = kind
    setup(&material.look)
    return material
}

var game = farlight.Game()

let scene = Scene()
scene.space.enabled = true
scene.space.ambient = v3(0.012, 0.016, 0.024)
scene.space.light.point = false
scene.space.light.colour = v3(1.0, 0.96, 0.9)
scene.space.light.intensity = 5.5
scene.space.light.discRadius = 0.0047
scene.space.light.discBrightness = 60
scene.space.stars.density = 0.9
scene.space.stars.brightness = 0.6
scene.space.stars.seed = 77
scene.space.stars.band = v3(0.3, 0.8, 0.5)
scene.space.stars.bandStrength = 0.45
scene.space.nebula.density = 0
scene.space.nebula.brightness = 0
scene.space.bloom.enabled = true
scene.space.bloom.threshold = 1.2
scene.space.bloom.strength = 0.12
scene.space.flare.strength = 0.25
scene.space.flare.threshold = 4
scene.environment.sun.azimuth = 2.2
scene.environment.sun.elevation = 0.3
scene.environment.shadows.enabled = true
scene.environment.shadows.radius = 260
scene.environment.shadows.depth = 1500
scene.environment.shadows.size = 2048
scene.environment.shadows.normalOffset = 0.5
scene.environment.tone.exposure = 1.0

let planetCentre = v3(0, -52000, -16000)
let planetRadius: Float = 48000
let planet = scene.add(numen.render.icosphere(1, 6, v3(1, 1, 1), 0.8), material: looked(.Planet) {
    $0.primary = v3(0.32, 0.27, 0.18)
    $0.secondary = v3(0.015, 0.05, 0.12)
    $0.accent = v3(0.85, 0.86, 0.88)
    $0.glow = v3(1.0, 0.72, 0.42)
    $0.haze = v3(0.42, 0.62, 1.0)
    $0.scale = 3.2
    $0.seed = 53
    $0.density = 0.62
    $0.detail = 1
    $0.emission = 1
    $0.speed = 0.2
})
planet.transform = placed(planetCentre, numen.Quat.axisAngle(numen.normalize(v3(0.2, 1, 0.1)), 1.9), v3(planetRadius, planetRadius, planetRadius))
planet.castsShadow = false
let air = scene.add(numen.render.icosphere(1, 5, v3(1, 1, 1), 1), material: looked(.Atmosphere) {
    $0.primary = v3(0.38, 0.58, 1.0)
    $0.accent = v3(1.0, 0.48, 0.25)
    $0.reach = 1 / 1.025
    $0.hazeDensity = 9
    $0.emission = 1
})
air.transform = placed(planetCentre, numen.Quat(), v3(planetRadius * 1.025, planetRadius * 1.025, planetRadius * 1.025))
air.castsShadow = false

var surfaces: [UInt32: SurfaceTextures] = [:]
func dress(_ mesh: Mesh, _ kind: SurfaceKind, seed: UInt32, scale: Float = 1) {
    if surfaces[seed] == nil {
        var recipe = numen.render.surfaceRecipe(kind, seed)
        recipe.base = v3(0.5, 0.5, 0.5)
        recipe.second = v3(0.42, 0.42, 0.42)
        surfaces[seed] = SurfaceTextures.computed(recipe)
    }
    mesh.dress(surfaces[seed]!, scale: scale)
    mesh.material.surface.tint = v3(2, 2, 2)
}

let hullMaps = game.hull()
var hullTextures = SurfaceTextures(albedo: Texture(hullMaps.albedo), normal: Texture(hullMaps.normal), orm: Texture(hullMaps.orm))
hullTextures.tilesPerMetre = 1 / hullMaps.metresPerTile

final class Body {
    let parts: [Mesh]
    init(_ parts: [Mesh]) { self.parts = parts }
    var visible: Bool {
        get { parts[0].visible }
        set { for p in parts { p.visible = newValue } }
    }
    var transform: Transform {
        get { parts[0].transform }
        set { for p in parts { p.transform = newValue } }
    }
}

func body(_ make: (Int32) -> MeshData, hullScale: Float, metalSeed: UInt32, metalScale: Float, lights: Float) -> Body {
    let paint = scene.add(make(0))
    paint.dress(hullTextures, scale: hullScale)
    let metal = scene.add(make(1))
    dress(metal, .Metal, seed: metalSeed, scale: metalScale)
    let glass = scene.add(make(2))
    let lamps = scene.add(make(3), material: looked(.Emissive) { $0.emission = lights })
    lamps.castsShadow = false
    return Body([paint, metal, glass, lamps])
}

_ = body({ game.frame($0) }, hullScale: 0.25, metalSeed: 81, metalScale: 0.25, lights: 2.2)
scene.add(game.arrays())
let ring = body({ game.ring($0) }, hullScale: 0.25, metalSeed: 82, metalScale: 0.25, lights: 2.2)
let windows = scene.add(game.windows(), material: looked(.Emissive) { $0.emission = 2.2 })
windows.castsShadow = false
dress(scene.add(game.ice()), .Rock, seed: 83, scale: 0.05)

let player = body({ game.fighter($0) }, hullScale: 1, metalSeed: 84, metalScale: 1.5, lights: 2.5)
var raiderMeshes: [[Body]] = [[], []]
for kind in 0..<2 {
    let shapes = (0..<4).map { game.raider(Int32(kind), Int32($0)) }
    for _ in 0..<(kind == 0 ? 12 : 3) {
        let made = body({ shapes[Int($0)] }, hullScale: 1, metalSeed: UInt32(85 + kind), metalScale: 1, lights: 2.5)
        made.visible = false
        raiderMeshes[kind].append(made)
    }
}
let rocketShape = game.rocket()
var rocketMeshes: [Mesh] = []
for _ in 0..<Int(game.rocketCount()) {
    let mesh = scene.add(rocketShape)
    mesh.visible = false
    mesh.castsShadow = false
    rocketMeshes.append(mesh)
}
var shardShapes: [MeshData] = []
for k in 0..<4 { shardShapes.append(game.shard(Int32(k))) }
var shardMeshes: [Mesh] = []
for k in 0..<Int(game.shardCount()) {
    let mesh = scene.add(shardShapes[Int(game.shardKind(Int32(k)))])
    mesh.visible = false
    mesh.castsShadow = false
    shardMeshes.append(mesh)
}

func streaks() -> Material { looked(.Streak) { $0.emission = 1 } }
let boltMeshes = [scene.add(MeshData(), material: streaks()), scene.add(MeshData(), material: streaks())]
let trailMesh = scene.add(MeshData(), material: looked(.Streak) { $0.emission = 0.35 })
let glowMesh = scene.add(MeshData(), material: looked(.Glow) { $0.emission = 1 })
for mesh in boltMeshes + [trailMesh, glowMesh] { mesh.castsShadow = false }

var hudLook = Material()
hudLook.look.kind = .Emissive
hudLook.look.emission = 2.0
let hud = scene.add(MeshData(), material: hudLook)
hud.castsShadow = false

var fire = ParticleSystem(Emitter())
fire.capacity = 6000
fire.rate = 0
fire.source.seed = 61
fire.source.shape = numen.effects.Shape.Sphere
fire.source.extent = v3(2, 2, 2)
fire.source.spread = 3.14
fire.source.speed = 14
fire.source.speedSpread = 0.7
fire.source.lifetime = 1.3
fire.source.lifetimeSpread = 0.5
fire.source.gravity = v3(0, 0, 0)
fire.source.drag = 1.4
fire.source.turbulence = 3
fire.source.turbulenceRate = 0.8
fire.source.sizeStart = 3.5
fire.source.sizeEnd = 9
fire.source.blend = numen.effects.Blend.Additive
fire.sprite = .Smoke
fire.spin = 1
fire.spinSpread = 1
fire.rotation = 6.28
fire.addColour(0, v4(14, 9, 5, 1))
fire.addColour(0.15, v4(9, 3.6, 1.0, 1))
fire.addColour(0.5, v4(1.6, 0.35, 0.08, 0.6))
fire.addColour(1, v4(0.05, 0.02, 0.01, 0))

var smoke = ParticleSystem(Emitter())
smoke.capacity = 5000
smoke.rate = 0
smoke.source.seed = 62
smoke.source.shape = numen.effects.Shape.Sphere
smoke.source.extent = v3(2.5, 2.5, 2.5)
smoke.source.spread = 3.14
smoke.source.speed = 8
smoke.source.speedSpread = 0.7
smoke.source.lifetime = 6
smoke.source.lifetimeSpread = 0.4
smoke.source.gravity = v3(0, 0, 0)
smoke.source.drag = 0.6
smoke.source.turbulence = 1.2
smoke.source.turbulenceRate = 0.3
smoke.source.sizeStart = 3
smoke.source.sizeEnd = 16
smoke.source.colourStart = v4(0.16, 0.15, 0.14, 0.5)
smoke.source.colourEnd = v4(0.2, 0.19, 0.18, 0)
smoke.source.fadeIn = 0.1
smoke.source.lit = true
smoke.source.blend = numen.effects.Blend.Alpha
smoke.sprite = .Smoke
smoke.sorted = true
smoke.shadow = 0.6
smoke.spin = 0.4
smoke.spinSpread = 0.6
smoke.rotation = 6.28

var sparks = ParticleSystem(Emitter())
sparks.capacity = 6000
sparks.rate = 0
sparks.source.seed = 63
sparks.source.shape = numen.effects.Shape.Sphere
sparks.source.extent = v3(0.6, 0.6, 0.6)
sparks.source.spread = 3.14
sparks.source.speed = 40
sparks.source.speedSpread = 0.7
sparks.source.lifetime = 1.4
sparks.source.lifetimeSpread = 0.6
sparks.source.gravity = v3(0, 0, 0)
sparks.source.drag = 0.15
sparks.source.sizeStart = 0.09
sparks.source.sizeEnd = 0.04
sparks.source.brightness = 7
sparks.sprite = .Spark
sparks.shutter = 1.0 / 60
sparks.addColour(0, v4(12, 7, 2.6, 1))
sparks.addColour(0.4, v4(4, 1.4, 0.3, 1))
sparks.addColour(1, v4(0.5, 0.06, 0, 0))

var dust = ParticleSystem(Emitter())
dust.capacity = 2000
dust.rate = 0
dust.source.seed = 64
dust.source.shape = numen.effects.Shape.Sphere
dust.source.extent = v3(1, 1, 1)
dust.source.spread = 3.14
dust.source.speed = 6
dust.source.speedSpread = 0.8
dust.source.lifetime = 3
dust.source.gravity = v3(0, 0, 0)
dust.source.drag = 0.4
dust.source.sizeStart = 0.6
dust.source.sizeEnd = 3
dust.source.colourStart = v4(0.55, 0.58, 0.62, 0.45)
dust.source.colourEnd = v4(0.6, 0.62, 0.66, 0)
dust.source.lit = true
dust.source.blend = numen.effects.Blend.Alpha
dust.sprite = .Smoke
dust.sorted = true

let particles = ParticleSystems([fire, smoke, sparks, dust], name: "farlight-particles")
scene.features.append(particles)
let fireballs = Fireballs()
fireballs.sunColour = SIMD3<Float>(scene.space.light.colour.x, scene.space.light.colour.y, scene.space.light.colour.z) * scene.space.light.intensity
fireballs.ambient = SIMD3<Float>(scene.space.ambient.x, scene.space.ambient.y, scene.space.ambient.z)
scene.features.append(fireballs)
var fireSeed: UInt32 = 1

let host = Host(title: "Farlight - Open Numen", scene: scene)
if host.options.graphics == .opengl {
    scene.rendering.cascades.count = 3
}

var orbitPending: Float = 0
var tiltPending: Float = 0
var zoomPending: Float = 0
host.mouse.onDrag = { drag in
    orbitPending -= Float(drag.delta.x) * 0.006
    tiltPending += Float(drag.delta.y) * 0.004
}
host.mouse.onScroll = { delta in
    zoomPending -= Float(delta.y) * 0.01
}
host.mouse.onZoom = { factor in
    zoomPending += Float(1 / max(factor, 0.01) - 1)
}

struct Waiting {
    var system: Int
    var count: Int
}

var pauseHeld = false
var hudRevision: Int32 = -1
var aspect: Float = Float(host.options.width) / Float(host.options.height)
var waiting: [Waiting] = []
var used: Set<Int> = []

func key(_ name: String) -> Bool { host.input.isDown(name) }

scene.update = { scene in
    if key("p") && !pauseHeld { scene.paused.toggle() }
    pauseHeld = key("p")
    var controls = farlight.Controls()
    controls.pitch = (key("down") ? 1 : 0) - (key("up") ? 1 : 0)
    controls.yaw = (key("left") ? 1 : 0) - (key("right") ? 1 : 0)
    controls.roll = (key("a") ? 1 : 0) - (key("d") ? 1 : 0)
    controls.throttle = (key("w") ? 1 : 0) - (key("s") ? 1 : 0)
    controls.fire = key("space")
    controls.missile = key("x")
    controls.target = key("z")
    controls.start = key("return")
    controls.camera = key("c")
    if !scene.paused {
        controls.orbit = orbitPending
        controls.tilt = tiltPending
        controls.zoom = zoomPending
    }
    orbitPending = 0
    tiltPending = 0
    zoomPending = 0
    if host.mouse.width > 1 && host.mouse.height > 1 {
        aspect = Float(host.mouse.width / host.mouse.height)
    }
    controls.aspect = aspect
    if !scene.paused { game.advance(scene.time, controls) }

    ring.transform = game.ringTransform()
    windows.transform = game.ringTransform()
    player.visible = game.playerShown()
    player.transform = game.playerTransform()
    var slot = [0, 0]
    for mesh in raiderMeshes[0] + raiderMeshes[1] { mesh.visible = false }
    for k in 0..<Int(game.raiderCount()) {
        let kind = Int(game.raiderKind(Int32(k)))
        guard game.raiderShown(Int32(k)), slot[kind] < raiderMeshes[kind].count else { continue }
        let mesh = raiderMeshes[kind][slot[kind]]
        slot[kind] += 1
        mesh.visible = true
        mesh.transform = game.raiderTransform(Int32(k))
    }
    for k in 0..<rocketMeshes.count {
        rocketMeshes[k].visible = game.rocketShown(Int32(k))
        if rocketMeshes[k].visible { rocketMeshes[k].transform = game.rocketTransform(Int32(k)) }
    }
    for k in 0..<shardMeshes.count {
        shardMeshes[k].visible = game.shardShown(Int32(k))
        if shardMeshes[k].visible { shardMeshes[k].transform = game.shardTransform(Int32(k)) }
    }
    boltMeshes[0].replace(game.bolts(0))
    boltMeshes[1].replace(game.bolts(1))
    trailMesh.replace(game.trails())
    glowMesh.replace(game.glows())

    var lights: [SceneLight] = []
    for k in 0..<Int(game.lightCount()) {
        let strength = game.lightIntensity(Int32(k))
        if strength < 0.05 { continue }
        lights.append(SceneLight.point(game.lightPosition(Int32(k)), colour: game.lightColour(Int32(k)), intensity: strength,
                                       range: game.lightRange(Int32(k)), shadows: false))
    }
    scene.lights = lights

    for w in waiting { particles.burst(w.system, w.count) }
    waiting.removeAll()
    used.removeAll()
    let bursts = Int(game.takeBursts())
    for b in 0..<bursts {
        let kind = Int(game.burstKind(Int32(b)))
        let at = game.burstPosition(Int32(b))
        let size = Int(game.burstSize(Int32(b)))
        var systems: [(Int, Int)] = []
        switch kind {
        case 0: systems = [(0, size * 3), (1, size), (2, size * 2)]
        case 1: systems = [(0, size * 3), (1, size * 2), (2, size * 3)]
        case 2: systems = [(2, size)]
        default: systems = [(3, size)]
        }
        if kind == 0 || kind == 1 {
            fireSeed &+= 1
            fireballs.spawn(at: at, velocity: game.burstVelocity(Int32(b)), radius: kind == 1 ? 16 : 7, time: scene.time, seed: fireSeed)
        }
        for (system, count) in systems {
            if used.contains(system) { continue }
            used.insert(system)
            particles.systems[system].source.origin = at
            particles.systems[system].source.originVelocity = game.burstVelocity(Int32(b))
            if system == 0 || system == 1 {
                let scale: Float = kind == 1 ? 2.2 : 1
                particles.systems[system].source.extent = v3(2 * scale, 2 * scale, 2 * scale)
                particles.systems[system].source.speed = (system == 0 ? 14 : 8) * scale
            }
            waiting.append(Waiting(system: system, count: min(count, 1500)))
        }
    }

    game.noteFireballs(Int32(fireballs.spawned), Int32(fireballs.active(at: scene.time)))
    if game.hudRevision() != hudRevision {
        hudRevision = game.hudRevision()
        hud.replace(game.hud())
    }
    hud.transform = game.hudTransform()
}
scene.cameraRig = { _ in game.camera() }

host.handle("game") { arguments in
    var words = farlight.Words()
    for word in arguments { words.push_back(std.string(word)) }
    let answer = String(game.command(words))
    scene.update?(scene)
    return answer
}

host.handle("audio") { arguments in
    var words = farlight.Words()
    for word in arguments { words.push_back(std.string(word)) }
    return String(game.audio(words))
}

host.run()
