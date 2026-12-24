import Foundation
import NumenEffects
import NumenEffectsCore
import NumenHost
import NumenProcedural
import NumenRender
import SaltmereCore

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v2(_ x: Float, _ y: Float) -> numen.Vec2 { numen.Vec2(x: x, y: y) }
func v4(_ x: Float, _ y: Float, _ z: Float, _ w: Float) -> numen.Vec4 { numen.Vec4(x: x, y: y, z: z, w: w) }

var game = saltmere.Game()

let scene = Scene()
scene.environment.atmosphere.turbidity = 2.4
scene.environment.atmosphere.brightness = 1
scene.environment.fog.density = 0.00012
scene.environment.fog.falloff = 0.002
scene.environment.fog.sunScatter = 0.8
scene.environment.clouds.coverage = 0.4
scene.environment.clouds.altitude = 1800
scene.environment.clouds.scale = 1.0 / 2400
scene.environment.clouds.shadow = 0.55
scene.environment.clouds.wind = v2(9, 3)
scene.environment.shadows.radius = 140
scene.environment.shadows.depth = 3000
scene.environment.shadows.size = 2048
scene.environment.shadows.normalOffset = 0.4
scene.environment.shadows.bias = 0.0006
scene.environment.tone.exposure = 1.0
scene.space.bloom.enabled = true
scene.space.bloom.threshold = 2.0
scene.space.bloom.strength = 0.07

var ground = Material()
ground.shading = .Terrain
ground.detail = 1
ground.detailScale = 0.12
ground.palette.grass = v3(0.06, 0.095, 0.03)
ground.palette.meadow = v3(0.15, 0.14, 0.07)
ground.palette.rock = v3(0.19, 0.175, 0.16)
ground.palette.snow = v3(0.19, 0.175, 0.16)
ground.palette.sand = v3(0.42, 0.37, 0.28)
ground.palette.snowLine = 5000
ground.palette.snowBlend = 10
ground.palette.snowSlope = 0.2
ground.palette.rockSlope = 0.8
ground.palette.rockBlend = 0.07
ground.palette.sandHeight = 2.6
ground.palette.waterLevel = 0
ground.palette.detail = 1
ground.palette.detailScale = 0.12
func surface(_ kind: SurfaceKind, seed: UInt32, base: numen.Vec3, second: numen.Vec3, wear: Float = 0.4) -> SurfaceTextures {
    var recipe = numen.render.surfaceRecipe(kind, seed)
    recipe.base = base
    recipe.second = second
    recipe.wear = wear
    return SurfaceTextures.computed(recipe)
}

ground.palette.macro = 0.6
ground.palette.macroScale = 140
let rockFace = surface(.Rock, seed: 23, base: v3(0.3, 0.285, 0.26), second: v3(0.2, 0.19, 0.18), wear: 0.6)
let turf = SurfaceTextures.computed(.Grass, seed: 22)
let beach = surface(.Sand, seed: 21, base: v3(0.52, 0.46, 0.35), second: v3(0.42, 0.37, 0.28))
for tile in game.ground(-1) {
    let mesh = scene.add(tile, material: ground)
    mesh.dressTerrain(rock: rockFace, ground: turf, shore: beach, snow: rockFace)
}
for variant in 0..<8 {
    let tufts = scene.instances(game.tuft(Int32(variant), 8), transforms: Array(game.tufts(Int32(variant), 8)), sway: 0.07,
                                fadeDistance: 75, cellSize: 16)
    tufts.castsShadow = false
}
for variant in 0..<12 {
    let stones = scene.instances(game.pebble(Int32(variant)), transforms: Array(game.pebbles(Int32(variant))), sway: 0, fadeDistance: 90,
                                 cellSize: 24)
    stones.castsShadow = false
}
var deep = ground
deep.palette.sandHeight = 40
scene.add(game.seabed(), material: deep).castsShadow = false

var sea = numen.procedural.Sea()
sea.seed = 17
sea.windAngle = 0.9
sea.windSpeed = 7.5
sea.count = 24
sea.shortest = 0.35
sea.spread = 1.0
sea.choppiness = 0.75
scene.water.waves = numen.procedural.windWaves(sea)
scene.water.displacedWaves = 8
scene.water.level = 0
scene.water.ripple = 0.45
scene.water.rippleScale = 0.6
scene.water.roughness = 0.05
scene.water.foam = 0.7
scene.water.shoreFoam = 0.9
scene.water.wind = v2(4, 2.5)
scene.water.scatter = v3(0.002, 0.012, 0.02)
scene.water.subsurface = v3(0.005, 0.03, 0.036)
scene.water.absorption = v3(0.45, 0.1, 0.07)
var water = Material()
water.shading = .Water
water.followsCamera = true
water.snap = 4
scene.add(numen.render.ocean(0.5, 30000, 256, 1.06), material: water)

func dress(_ mesh: Mesh, _ kind: SurfaceKind, seed: UInt32, scale: Float = 1) {
    var recipe = numen.render.surfaceRecipe(kind, seed)
    recipe.base = v3(0.5, 0.5, 0.5)
    recipe.second = v3(0.4, 0.4, 0.4)
    mesh.dress(SurfaceTextures.computed(recipe), scale: scale)
    mesh.material.surface.tint = v3(2, 2, 2)
}

dress(scene.add(game.boulders()), .Rock, seed: 3)
dress(scene.add(game.stacks()), .Rock, seed: 4, scale: 0.25)
for part in 0..<4 {
    scene.add(game.pines(Int32(part), 4))
}

let summit = game.beaconPosition()
func at(_ p: numen.Vec3) -> Transform {
    var t = Transform()
    t.position = p
    return t
}
let ring = scene.add(game.beacon())
ring.transform = at(summit)
dress(ring, .Rock, seed: 5, scale: 2)
let firewood = scene.add(game.firewood())
firewood.transform = at(summit)
dress(firewood, .Planks, seed: 6, scale: 3)

let floatShape = game.floatShape()
var floats: [Mesh] = []
for k in 0..<Int(game.floatCount()) {
    let mesh = scene.add(floatShape)
    mesh.transform = game.floatTransform(Int32(k))
    floats.append(mesh)
}

func fabric(_ kind: SurfaceKind, seed: UInt32) -> SurfaceTextures {
    var recipe = numen.render.surfaceRecipe(kind, seed)
    recipe.base = v3(0.5, 0.5, 0.5)
    recipe.second = v3(0.46, 0.46, 0.46)
    return SurfaceTextures.computed(recipe)
}
let hiker = scene.add(MeshData())
hiker.dress(fabric(.Ripstop, seed: 24))
hiker.material.surface.tint = v3(2, 2, 2)
let beanie = scene.add(MeshData())
beanie.dress(fabric(.Fleece, seed: 26))
beanie.material.surface.tint = v3(2, 2, 2)
let bare = scene.add(MeshData())

var hudLook = Material()
hudLook.look.kind = .Emissive
hudLook.look.emission = 2.6
let hud = scene.add(MeshData(), material: hudLook)
hud.castsShadow = false

var glowLook = Material()
glowLook.look.kind = .Glow
glowLook.look.emission = 1
let glow = scene.add(MeshData(), material: glowLook)
glow.castsShadow = false

let night = NightSky(starDensity: 1.1, starBrightness: 0)
scene.features.append(night)

var flames = Emitter()
flames.seed = 31
flames.count = 1400
flames.lifetime = 0.9
flames.lifetimeSpread = 0.4
flames.start = 1e9
flames.shape = numen.effects.Shape.Disc
flames.origin = v3(summit.x, summit.y + 0.25, summit.z)
flames.extent = v3(0.55, 0.1, 0.55)
flames.direction = v3(0, 1, 0)
flames.spread = 0.25
flames.speed = 1.2
flames.speedSpread = 0.5
flames.gravity = v3(0, 3.2, 0)
flames.drag = 0.6
flames.turbulence = 1.4
flames.turbulenceRate = 2.5
flames.sizeStart = 0.5
flames.sizeEnd = 0.12
flames.colourStart = v4(1.0, 0.62, 0.22, 1)
flames.colourEnd = v4(0.9, 0.18, 0.03, 0)
flames.brightness = 7
flames.fadeIn = 0.08
flames.flicker = 0.4

var embers = Emitter()
embers.seed = 32
embers.count = 260
embers.lifetime = 3.2
embers.start = 1e9
embers.shape = numen.effects.Shape.Disc
embers.origin = v3(summit.x, summit.y + 0.6, summit.z)
embers.extent = v3(0.4, 0.2, 0.4)
embers.spread = 0.5
embers.speed = 3
embers.gravity = v3(0, 0.6, 0)
embers.drag = 0.4
embers.wind = v3(1.6, 0, 0.6)
embers.turbulence = 1.5
embers.sizeStart = 0.035
embers.sizeEnd = 0.02
embers.colourStart = v4(1.0, 0.55, 0.15, 1)
embers.colourEnd = v4(0.8, 0.15, 0.02, 0)
embers.brightness = 10
embers.flicker = 0.8

var smoke = Emitter()
smoke.seed = 33
smoke.count = 420
smoke.lifetime = 10
smoke.start = 1e9
smoke.shape = numen.effects.Shape.Disc
smoke.origin = v3(summit.x, summit.y + 1.4, summit.z)
smoke.extent = v3(0.4, 0.2, 0.4)
smoke.spread = 0.3
smoke.speed = 1.4
smoke.gravity = v3(0, 0.5, 0)
smoke.drag = 0.15
smoke.wind = v3(2.2, 0, 0.8)
smoke.turbulence = 0.8
smoke.turbulenceRate = 0.4
smoke.sizeStart = 0.6
smoke.sizeEnd = 5
smoke.colourStart = v4(0.22, 0.21, 0.2, 0.45)
smoke.colourEnd = v4(0.3, 0.3, 0.31, 0)
smoke.brightness = 1
smoke.fadeIn = 0.1
smoke.lit = true
smoke.blend = numen.effects.Blend.Alpha

var sand = Emitter()
sand.seed = 34
sand.count = 0
sand.lifetime = 1.4
sand.once = true
sand.start = 1e9
sand.shape = numen.effects.Shape.Disc
sand.extent = v3(0.25, 0.02, 0.25)
sand.spread = 0.7
sand.speed = 1.3
sand.gravity = v3(0, -6, 0)
sand.drag = 1.2
sand.sizeStart = 0.05
sand.sizeEnd = 0.12
sand.colourStart = v4(0.55, 0.48, 0.36, 0.7)
sand.colourEnd = v4(0.55, 0.48, 0.36, 0)
sand.brightness = 1
sand.lit = true
sand.blend = numen.effects.Blend.Alpha

let particles = Particles([flames, embers, smoke, sand])
scene.features.append(particles)

let host = Host(title: "Saltmere - Open Numen", scene: scene)
scene.rendering.cascades.distance = 220
if host.options.graphics == .opengl {
    scene.rendering.cascades.count = 3
    scene.water.displacedWaves = 6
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

var lastFrame = Date()
var pauseHeld = false
var hudRevision: Int32 = -1
var fireShown = false
var takenCount = 0
var aspect: Float = Float(host.options.width) / Float(host.options.height)

func key(_ name: String) -> Bool { host.input.isDown(name) }

scene.update = { scene in
    let now = Date()
    let dt = Float(min(now.timeIntervalSince(lastFrame), 0.1))
    lastFrame = now
    if key("p") && !pauseHeld { scene.paused.toggle() }
    pauseHeld = key("p")
    var controls = saltmere.Controls()
    controls.forward = (key("w") ? 1 : 0) - (key("s") ? 1 : 0)
    controls.right = (key("d") ? 1 : 0) - (key("a") ? 1 : 0)
    controls.run = key("shift")
    controls.jump = key("space")
    controls.start = key("return")
    if !scene.paused {
        controls.orbit = orbitPending + ((key("left") ? 1 : 0) - (key("right") ? 1 : 0)) * 1.8 * dt
        controls.tilt = tiltPending + ((key("up") ? 1 : 0) - (key("down") ? 1 : 0)) * 0.9 * dt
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

    scene.environment.sun = game.sun()
    let daylight = game.daylight()
    scene.environment.tone.exposure = 1.0 + (1 - daylight) * 2.2
    night.starBrightness = (1 - daylight) * (1 - daylight) * 1.2
    hiker.replace(game.hiker(0))
    beanie.replace(game.hiker(1))
    bare.replace(game.hiker(2))
    var taken = 0
    for (k, mesh) in floats.enumerated() {
        let gone = game.floatTaken(Int32(k))
        mesh.visible = !gone
        if gone { taken += 1 }
    }
    if taken > takenCount {
        let count = Int(game.burstCount())
        if count > 0 {
            let p = game.burstPosition(Int32(count - 1))
            particles.emitters[3].origin = v3(p.x, p.y - 0.05, p.z)
            particles.emitters[3].count = 160
            particles.emitters[3].start = Float(scene.time)
        }
    }
    takenCount = taken
    let lit = game.fireLit()
    if lit && !fireShown {
        let t = Float(scene.time)
        particles.emitters[0].start = t
        particles.emitters[1].start = t
        particles.emitters[2].start = t + 0.5
    } else if !lit && fireShown {
        for k in 0..<3 { particles.emitters[k].start = 1e9 }
    }
    fireShown = lit
    var glows = MeshData()
    if lit {
        let t = Float(scene.time)
        let flicker = 0.85 + 0.1 * sin(t * 13) + 0.05 * sin(t * 31)
        numen.render.addBillboard(&glows, v3(summit.x, summit.y + 0.7, summit.z), 3.5, v3(1.0, 0.45, 0.12) * (2.2 * flicker), 0)
    }
    glow.replace(glows)
    if lit {
        let t = Float(scene.time)
        let flicker = 0.8 + 0.12 * sin(t * 11) + 0.08 * sin(t * 27 + 1.3)
        let lamp = SceneLight.point(v3(summit.x, summit.y + 0.9, summit.z), colour: SceneLight.colour(kelvin: 1900), intensity: 3.5 * flicker, range: 60)
        if scene.lights.isEmpty { scene.lights.append(lamp) } else { scene.lights[0] = lamp }
    } else if !scene.lights.isEmpty {
        scene.lights.removeAll()
    }
    if game.hudRevision() != hudRevision {
        hudRevision = game.hudRevision()
        hud.replace(game.hud())
    }
    hud.transform = game.hudTransform()
}
scene.cameraRig = { _ in game.camera() }

host.handle("game") { arguments in
    var words = saltmere.Words()
    for word in arguments { words.push_back(std.string(word)) }
    let answer = String(game.command(words))
    scene.update?(scene)
    return answer
}

host.handle("audio") { arguments in
    var words = saltmere.Words()
    for word in arguments { words.push_back(std.string(word)) }
    return String(game.audio(words))
}

host.run()
