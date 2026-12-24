import Foundation
import NumenEffects
import NumenEffectsCore
import NumenHost
import NumenProcedural
import NumenRender
import DustlineCore

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v2(_ x: Float, _ y: Float) -> numen.Vec2 { numen.Vec2(x: x, y: y) }
func v4(_ x: Float, _ y: Float, _ z: Float, _ w: Float) -> numen.Vec4 { numen.Vec4(x: x, y: y, z: z, w: w) }

var game = dustline.Game()

let scene = Scene()
scene.environment.sun = game.sun()
scene.environment.atmosphere.turbidity = 3.0
scene.environment.fog.density = 0.00022
scene.environment.fog.falloff = 0.004
scene.environment.fog.sunScatter = 0.7
scene.environment.clouds.coverage = 0.32
scene.environment.clouds.altitude = 2000
scene.environment.clouds.scale = 1.0 / 2200
scene.environment.clouds.shadow = 0.5
scene.environment.clouds.wind = v2(6, 2)
scene.environment.shadows.radius = 120
scene.environment.shadows.normalOffset = 0.3
scene.environment.tone.exposure = 1.0
scene.rendering.cascades.distance = 260

var ground = Material()
ground.shading = .Terrain
ground.detail = 1
ground.detailScale = 0.14
ground.palette.grass = v3(0.085, 0.09, 0.035)
ground.palette.meadow = v3(0.2, 0.17, 0.08)
ground.palette.rock = v3(0.42, 0.4, 0.36)
ground.palette.snow = v3(0.42, 0.4, 0.36)
ground.palette.sand = v3(0.3, 0.27, 0.22)
ground.palette.snowLine = 9000
ground.palette.snowBlend = 10
ground.palette.snowSlope = 0.2
ground.palette.rockSlope = 0.72
ground.palette.rockBlend = 0.06
ground.palette.sandHeight = -9.5
ground.palette.waterLevel = -1e6
ground.palette.detail = 1
ground.palette.detailScale = 0.14
for tile in game.terrain() {
    scene.add(tile, material: ground)
}

var surfaces: [UInt32: SurfaceTextures] = [:]
func dress(_ mesh: Mesh, _ kind: SurfaceKind, seed: UInt32, scale: Float = 1) {
    if surfaces[seed] == nil {
        var recipe = numen.render.surfaceRecipe(kind, seed)
        recipe.base = v3(0.5, 0.5, 0.5)
        recipe.second = v3(0.4, 0.4, 0.4)
        surfaces[seed] = SurfaceTextures.computed(recipe)
    }
    mesh.dress(surfaces[seed]!, scale: scale)
    mesh.material.surface.tint = v3(2, 2, 2)
}

let road = scene.add(game.road())
road.castsShadow = false
dress(road, .Sand, seed: 11, scale: 1.5)
dress(scene.add(game.rocks()), .Rock, seed: 12)
for k in 0..<Int(game.gateCount()) {
    scene.add(game.gate(Int32(k)))
}
for part in 0..<4 {
    scene.add(game.trees(Int32(part), 4))
}

var shapes: [MeshData] = []
for kind in 0..<5 {
    shapes.append(game.prop(Int32(kind)))
}
var props: [Mesh] = []
for k in 0..<Int(game.propCount()) {
    let kind = Int(game.propKind(Int32(k)))
    let mesh = scene.add(shapes[kind])
    if kind >= 2 { dress(mesh, .Planks, seed: UInt32(30 + kind), scale: 3) }
    mesh.transform = game.propTransform(Int32(k))
    props.append(mesh)
}

var lacquer = Material()
lacquer.surface.clearCoat = 1
lacquer.surface.clearCoatRoughness = 0.035
let body = scene.add(game.body(0), material: lacquer)
let bodyTrim = scene.add(game.body(1))
var bodyRevision = game.bodyRevision()
let tyreMaps = game.tyreMaps()
var tyreTextures = SurfaceTextures(albedo: Texture(tyreMaps.albedo), normal: Texture(tyreMaps.normal), orm: Texture(tyreMaps.orm))
tyreTextures.tilesPerMetre = 1
let tyreShape = game.wheel(0)
let rimShape = game.wheel(1)
var wheels: [Mesh] = []
for _ in 0..<4 {
    let tyre = scene.add(tyreShape)
    tyre.textures = tyreTextures
    tyre.material.surface.uvScale = v2(1, 1)
    wheels.append(tyre)
    wheels.append(scene.add(rimShape))
}

var hudLook = Material()
hudLook.look.kind = .Emissive
hudLook.look.emission = 2.4
let hud = scene.add(MeshData(), material: hudLook)
hud.castsShadow = false

var dust = ParticleSystem(Emitter())
dust.capacity = 4000
dust.rate = 0
dust.source.seed = 41
dust.source.shape = numen.effects.Shape.Disc
dust.source.extent = v3(0.9, 0.05, 0.4)
dust.source.direction = v3(0, 1, 0)
dust.source.spread = 0.7
dust.source.speed = 1.4
dust.source.speedSpread = 0.5
dust.source.lifetime = 4
dust.source.lifetimeSpread = 0.4
dust.source.gravity = v3(0, 0.12, 0)
dust.source.drag = 0.9
dust.source.wind = v3(1.8, 0.1, 0.9)
dust.source.turbulence = 0.7
dust.source.turbulenceRate = 0.35
dust.source.sizeStart = 0.7
dust.source.sizeEnd = 3.8
dust.source.colourStart = v4(0.58, 0.52, 0.42, 0.15)
dust.source.colourEnd = v4(0.62, 0.57, 0.48, 0)
dust.source.fadeIn = 0.15
dust.source.lit = true
dust.source.blend = numen.effects.Blend.Alpha
dust.sprite = .Smoke
dust.sorted = true
dust.soft = 0.6
dust.shadow = 0
dust.spin = 0.3
dust.spinSpread = 0.5
dust.rotation = 6.28

var gravel = ParticleSystem(Emitter())
gravel.capacity = 4000
gravel.rate = 0
gravel.source.seed = 42
gravel.source.shape = numen.effects.Shape.Disc
gravel.source.extent = v3(0.7, 0.02, 0.15)
gravel.source.spread = 0.45
gravel.source.speed = 6
gravel.source.speedSpread = 0.5
gravel.source.lifetime = 1.4
gravel.source.lifetimeSpread = 0.3
gravel.source.gravity = v3(0, -9.81, 0)
gravel.source.drag = 0.1
gravel.source.sizeStart = 0.014
gravel.source.sizeEnd = 0.014
gravel.source.sizeSpread = 0.7
gravel.source.stretch = 0.02
gravel.source.colourStart = v4(0.36, 0.31, 0.24, 1)
gravel.source.colourEnd = v4(0.36, 0.31, 0.24, 1)
gravel.source.fadeIn = 0.01
gravel.source.lit = true
gravel.source.blend = numen.effects.Blend.Alpha
gravel.sprite = .Round
gravel.depthCollision = true
gravel.depthThickness = 0.6
gravel.response.bounce = 0.25
gravel.response.friction = 0.6
gravel.response.stick = 0.4

var sparks = ParticleSystem(Emitter())
sparks.capacity = 3000
sparks.rate = 0
sparks.source.seed = 43
sparks.source.shape = numen.effects.Shape.Sphere
sparks.source.extent = v3(0.25, 0.25, 0.25)
sparks.source.spread = 1.2
sparks.source.speed = 7
sparks.source.speedSpread = 0.6
sparks.source.lifetime = 0.7
sparks.source.lifetimeSpread = 0.5
sparks.source.gravity = v3(0, -9.81, 0)
sparks.source.drag = 0.4
sparks.source.sizeStart = 0.025
sparks.source.sizeEnd = 0.01
sparks.source.brightness = 6
sparks.sprite = .Spark
sparks.shutter = 1.0 / 60
sparks.depthCollision = true
sparks.response.bounce = 0.4
sparks.addColour(0, v4(9, 5.5, 1.8, 1))
sparks.addColour(0.5, v4(3, 1.1, 0.2, 1))
sparks.addColour(1, v4(0.6, 0.08, 0, 0))

var debris = ParticleSystem(Emitter())
debris.capacity = 4000
debris.rate = 0
debris.source.seed = 44
debris.source.shape = numen.effects.Shape.Sphere
debris.source.extent = v3(0.4, 0.3, 0.4)
debris.source.spread = 1.3
debris.source.speed = 3.5
debris.source.speedSpread = 0.7
debris.source.lifetime = 3
debris.source.lifetimeSpread = 0.5
debris.source.gravity = v3(0, -6, 0)
debris.source.drag = 1.6
debris.source.wind = v3(1.5, 0, 0.6)
debris.source.turbulence = 1.2
debris.source.sizeStart = 0.05
debris.source.sizeEnd = 0.04
debris.source.colourStart = v4(0.55, 0.45, 0.22, 1)
debris.source.colourEnd = v4(0.5, 0.42, 0.22, 0)
debris.source.lit = true
debris.source.blend = numen.effects.Blend.Alpha
debris.sprite = .Round
debris.depthCollision = true
debris.response.bounce = 0.1
debris.response.friction = 0.8
debris.response.stick = 0.7
debris.spin = 4
debris.spinSpread = 1

var puff = ParticleSystem(Emitter())
puff.capacity = 1500
puff.rate = 0
puff.source.seed = 45
puff.source.shape = numen.effects.Shape.Disc
puff.source.extent = v3(1.4, 0.1, 1.4)
puff.source.spread = 1.2
puff.source.speed = 2.2
puff.source.lifetime = 3.5
puff.source.gravity = v3(0, 0.1, 0)
puff.source.drag = 1.2
puff.source.wind = v3(1.8, 0.1, 0.9)
puff.source.sizeStart = 0.8
puff.source.sizeEnd = 3.5
puff.source.colourStart = v4(0.58, 0.52, 0.42, 0.22)
puff.source.colourEnd = v4(0.62, 0.57, 0.48, 0)
puff.source.lit = true
puff.source.blend = numen.effects.Blend.Alpha
puff.sprite = .Smoke
puff.sorted = true
puff.soft = 0.6

let particles = ParticleSystems([dust, gravel, sparks, debris, puff], name: "dustline-particles")
scene.features.append(particles)

let host = Host(title: "Dustline - Open Numen", scene: scene)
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
var aimed: Set<Int> = []

func key(_ name: String) -> Bool { host.input.isDown(name) }

scene.update = { scene in
    if key("p") && !pauseHeld { scene.paused.toggle() }
    pauseHeld = key("p")
    var controls = dustline.Controls()
    controls.steer = (key("a") || key("left") ? 1 : 0) - (key("d") || key("right") ? 1 : 0)
    controls.throttle = key("w") || key("up") ? 1 : 0
    controls.brake = key("s") || key("down") ? 1 : 0
    controls.handbrake = key("space")
    controls.start = key("return")
    controls.reset = key("r")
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
    game.advance(scene.time, controls)

    if game.bodyRevision() != bodyRevision {
        bodyRevision = game.bodyRevision()
        body.replace(game.body(0))
        bodyTrim.replace(game.body(1))
    }
    body.transform = game.bodyTransform()
    bodyTrim.transform = body.transform
    for k in 0..<4 {
        let placed = game.wheelTransform(Int32(k))
        wheels[2 * k].transform = placed
        wheels[2 * k + 1].transform = placed
    }
    for k in 0..<props.count {
        props[k].transform = game.propTransform(Int32(k))
    }

    for w in waiting {
        particles.burst(w.system, w.count)
    }
    waiting.removeAll()
    aimed.removeAll()
    let bursts = Int(game.takeBursts())
    for b in 0..<bursts {
        let kind = Int(game.burstKind(Int32(b)))
        let system = kind == 0 ? 2 : kind == 3 ? 4 : 3
        if aimed.contains(system) { continue }
        aimed.insert(system)
        particles.systems[system].source.origin = game.burstPosition(Int32(b))
        if system == 3 {
            particles.systems[3].source.colourStart = kind == 1 ? v4(0.55, 0.45, 0.22, 1) : v4(0.42, 0.3, 0.18, 1)
            particles.systems[3].source.colourEnd = kind == 1 ? v4(0.5, 0.42, 0.22, 0) : v4(0.38, 0.28, 0.17, 0)
            particles.systems[3].source.sizeStart = kind == 1 ? 0.05 : 0.035
        }
        waiting.append(Waiting(system: system, count: Int(game.burstSize(Int32(b)))))
    }
    particles.systems[0].source.origin = game.dustOrigin()
    particles.systems[0].source.originVelocity = game.dustVelocity()
    particles.systems[0].rate = game.dustRate()
    particles.systems[1].source.origin = game.dustOrigin()
    particles.systems[1].source.direction = game.sprayDirection()
    particles.systems[1].rate = game.sprayRate()

    if game.hudRevision() != hudRevision {
        hudRevision = game.hudRevision()
        hud.replace(game.hud())
    }
    hud.transform = game.hudTransform()
}
scene.cameraRig = { _ in game.camera() }

host.handle("game") { arguments in
    var words = dustline.Words()
    for word in arguments { words.push_back(std.string(word)) }
    let answer = String(game.command(words))
    scene.update?(scene)
    return answer
}

host.handle("audio") { arguments in
    var words = dustline.Words()
    for word in arguments { words.push_back(std.string(word)) }
    return String(game.audio(words))
}

host.run()
