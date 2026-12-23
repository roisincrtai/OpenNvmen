import Foundation
import NumenEffects
import NumenEffectsCore
import NumenHost
import NumenProcedural
import NumenRender
import NumenAudio
import NumenSound

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v2(_ x: Float, _ y: Float) -> numen.Vec2 { numen.Vec2(x: x, y: y) }
func v4(_ x: Float, _ y: Float, _ z: Float, _ w: Float) -> numen.Vec4 { numen.Vec4(x: x, y: y, z: z, w: w) }
func smooth(_ a: Float, _ b: Float, _ x: Float) -> Float {
    let t = min(max((x - a) / (b - a), 0), 1)
    return t * t * (3 - 2 * t)
}

let summit: Float = 1900
let craterRadius: Float = 280
let noise = numen.procedural.Noise(41)

func landform(_ x: Float, _ z: Float) -> Float {
    let r = (x * x + z * z).squareRoot()
    var hills = numen.procedural.Fractal()
    hills.octaves = 7
    hills.frequency = 1.0 / 1800
    let warped = noise.warp(v2(x, z), hills, 500)
    let shoreline = 6400 + 700 * noise.fbm(v2(x * 0.7, z * 0.7), hills)
    let land = 1 - smooth(shoreline - 1400, shoreline + 600, (warped.x * warped.x + warped.y * warped.y).squareRoot())
    let cone = summit * pow(max(1 - r / 6200, 0), 1.75)
    var gullies = numen.procedural.Fractal()
    gullies.octaves = 5
    gullies.frequency = 1.0 / 260
    let around = r > 1 ? v2(x / r * 2400 + x * 0.12, z / r * 2400 + z * 0.12) : v2(0, 0)
    let carve = noise.ridged(around, gullies) * 130 * smooth(300, 1400, r) * (1 - smooth(4200, 6200, r))
    var rough = numen.procedural.Fractal()
    rough.octaves = 8
    rough.frequency = 1.0 / 900
    let lumps = noise.fbm(v2(x + 3100, z - 700), rough) * (60 + 90 * smooth(5000, 9000, r))
    let rimDistance = (r - craterRadius) / 70
    let rim = 45 * exp(-rimDistance * rimDistance)
    let bowl = r < craterRadius ? 170 * (1 - (r / craterRadius) * (r / craterRadius)) : 0
    let floor: Float = -160 - 60 * smooth(7000, 11000, r)
    let island = cone + rim - bowl - carve + lumps + 30
    return floor + (island - floor) * land
}

let resolution: Int32 = 577
let span: Float = 24000
var field = numen.procedural.Heightfield(resolution, resolution, span / Float(resolution - 1), v2(-span / 2, -span / 2))
for row in 0..<field.rows {
    for column in 0..<field.columns {
        let p = field.position(column, row)
        field.set(column, row, landform(p.x, p.z))
    }
}

let scene = Scene()
scene.environment.atmosphere.turbidity = 4.5
scene.environment.atmosphere.brightness = 1
scene.environment.fog.density = 0.00007
scene.environment.fog.falloff = 0.0007
scene.environment.fog.sunScatter = 1.0
scene.environment.clouds.coverage = 0.35
scene.environment.clouds.altitude = 4200
scene.environment.clouds.scale = 1.0 / 3000
scene.environment.clouds.shadow = 0.5
scene.environment.clouds.wind = v2(10, 4)
scene.environment.shadows.radius = 9000
scene.environment.shadows.depth = 20000
scene.environment.shadows.size = 4096
scene.environment.shadows.normalOffset = 12
scene.environment.shadows.bias = 0.0008
scene.environment.tone.exposure = 1.6

var ground = Material()
ground.shading = .Terrain
ground.detail = 1
ground.detailScale = 0.05
ground.palette.grass = v3(0.06, 0.08, 0.035)
ground.palette.meadow = v3(0.09, 0.085, 0.06)
ground.palette.rock = v3(0.075, 0.068, 0.064)
ground.palette.snow = v3(0.16, 0.15, 0.145)
ground.palette.sand = v3(0.05, 0.048, 0.047)
ground.palette.snowLine = 1150
ground.palette.snowBlend = 260
ground.palette.snowSlope = 0.2
ground.palette.rockSlope = 0.86
ground.palette.rockBlend = 0.08
ground.palette.sandHeight = 6
ground.palette.waterLevel = 0
ground.palette.detail = 1
ground.palette.detailScale = 0.05
for tile in numen.render.terrainTiles(field, v3(0, 1, 0), 12) {
    scene.add(tile, material: ground)
}

var sea = numen.procedural.Sea()
sea.seed = 9
sea.windAngle = 0.6
sea.windSpeed = 7
sea.count = 20
sea.shortest = 0.4
sea.spread = 1.0
sea.choppiness = 0.7
scene.water.waves = numen.procedural.windWaves(sea)
scene.water.displacedWaves = 6
scene.water.level = 0
scene.water.ripple = 0.4
scene.water.rippleScale = 0.5
scene.water.roughness = 0.06
scene.water.shoreFoam = 0.7
scene.water.foam = 0.5
scene.water.wind = v2(4, 2)
scene.water.scatter = v3(0.002, 0.01, 0.016)
scene.water.subsurface = v3(0.004, 0.02, 0.03)
scene.water.absorption = v3(0.5, 0.12, 0.08)

var water = Material()
water.shading = .Water
let surface = withUnsafePointer(to: field) { numen.render.water($0, 0, v2(0, 0), v2(60000, 60000), 480, 480, v3(0, 1, 0)) }
scene.add(surface, material: water)

let wind = v3(9, 0, 3)
let craterFloor = field.sample(v2(0, 0))
let vents: [(Float, UInt32, Float)] = [(0.35, 3, 1.0), (1.55, 5, 0.85), (2.6, 8, 0.7), (3.9, 11, 0.9), (5.1, 13, 0.6)]
var flows: [MeshData] = []
var mouths: [numen.Vec3] = []
var middles: [numen.Vec3] = []
for (angle, seed, size) in vents {
    var recipe = numen.effects.FlowRecipe()
    recipe.seed = seed
    let start = craterRadius + 40
    recipe.start = v2(cos(angle) * start, sin(angle) * start)
    recipe.step = 14
    recipe.steps = 900
    recipe.inertia = 0.82
    recipe.meander = 0.35
    recipe.stopBelow = -3
    let path = withUnsafePointer(to: field) { numen.effects.downhill($0.pointee, recipe) }
    var look = numen.effects.RibbonRecipe()
    look.width = 36 * size
    look.widthEnd = 120 * size
    look.across = 6
    look.lift = 1.2
    look.bulge = 3
    look.albedo = v3(0.035, 0.03, 0.028)
    look.roughness = 0.9
    flows.append(withUnsafePointer(to: field) { numen.effects.ribbon($0.pointee, path, look) })
    if let last = path.last, last.y < 8 {
        mouths.append(v3(last.x, 0, last.z))
    }
    if path.count > 2 {
        middles.append(path[path.count / 3])
    }
}

var lava = LavaLook()
lava.creep = 7
lava.cooling = 1400
lava.pulse = 220
lava.strength = 14
lava.scale = 1.0 / 16
scene.features.append(Lava(flows, look: lava))

var fountain = Emitter()
fountain.seed = 21
fountain.count = 3500
fountain.lifetime = 5
fountain.lifetimeSpread = 0.4
fountain.shape = numen.effects.Shape.Disc
fountain.origin = v3(0, craterFloor + 10, 0)
fountain.extent = v3(70, 6, 70)
fountain.spread = 0.32
fountain.speed = 125
fountain.speedSpread = 0.35
fountain.drag = 0.04
fountain.wind = wind
fountain.sizeStart = 7
fountain.sizeEnd = 3
fountain.colourStart = v4(1.0, 0.45, 0.1, 1)
fountain.colourEnd = v4(0.6, 0.08, 0.02, 0)
fountain.brightness = 9
fountain.fadeIn = 0.02
fountain.stretch = 0.035
fountain.floor = craterFloor - 40

var bombs = fountain
bombs.seed = 22
bombs.count = 260
bombs.lifetime = 11
bombs.spread = 0.5
bombs.speed = 190
bombs.drag = 0.01
bombs.sizeStart = 14
bombs.sizeEnd = 9
bombs.colourStart = v4(1.0, 0.5, 0.15, 1)
bombs.colourEnd = v4(0.4, 0.05, 0.01, 0.2)
bombs.brightness = 12
bombs.stretch = 0.05
bombs.floor = -1e9

var embers = Emitter()
embers.seed = 23
embers.count = 5000
embers.lifetime = 16
embers.shape = numen.effects.Shape.Disc
embers.origin = v3(0, craterFloor + 60, 0)
embers.extent = v3(200, 40, 200)
embers.spread = 0.6
embers.speed = 45
embers.gravity = v3(0, 4, 0)
embers.drag = 0.15
embers.wind = v3(wind.x * 2.5, 0, wind.z * 2.5)
embers.turbulence = 18
embers.turbulenceRate = 0.6
embers.sizeStart = 3
embers.sizeEnd = 1.5
embers.colourStart = v4(1.0, 0.55, 0.15, 1)
embers.colourEnd = v4(0.7, 0.1, 0.02, 0)
embers.brightness = 7
embers.flicker = 0.6

var particles = [fountain, bombs, embers]
for (i, mouth) in mouths.enumerated() {
    var steam = Emitter()
    steam.seed = UInt32(40 + i)
    steam.count = 900
    steam.lifetime = 18
    steam.shape = numen.effects.Shape.Disc
    steam.origin = mouth
    steam.extent = v3(70, 2, 70)
    steam.spread = 0.4
    steam.speed = 7
    steam.gravity = v3(0, 1.2, 0)
    steam.drag = 0.08
    steam.wind = wind
    steam.turbulence = 6
    steam.turbulenceRate = 0.3
    steam.sizeStart = 28
    steam.sizeEnd = 170
    steam.colourStart = v4(1.0, 0.95, 0.9, 0.35)
    steam.colourEnd = v4(0.9, 0.9, 0.92, 0)
    steam.brightness = 1.4
    steam.fadeIn = 0.08
    steam.lit = true
    steam.blend = numen.effects.Blend.Alpha
    particles.append(steam)
}
scene.features.append(Particles(particles))

var plume = Volume()
plume.form = numen.effects.Form.Plume
plume.base = v3(0, craterFloor - 20, 0)
plume.radius = 230
plume.height = 6800
plume.topRadius = 2600
plume.curve = 0.75
plume.density = 0.0045
plume.noiseScale = 1.0 / 520
plume.erosion = 0.55
plume.octaves = 5
plume.drift = wind
plume.lean = v3(0.42, 0, 0.14)
plume.billow = 14
plume.swirl = 1.2
plume.albedo = v3(0.16, 0.15, 0.15)
plume.ambient = 0.8
plume.glow = v3(4.0, 1.1, 0.25)
plume.glowHeight = 650
plume.flashColour = v3(0.7, 0.75, 1.0)
plume.flashRadius = 900
plume.sunlight = 1
plume.forward = 0.45
plume.steps = 56
plume.lightSteps = 3

var recipes: [BoltRecipe] = []
for k in 0..<6 {
    var r = BoltRecipe()
    r.seed = UInt32(60 + k)
    let h = craterFloor + 2400 + Float(k % 3) * 700
    let a = Float(k) * 1.1
    let lean = plume.lean
    let centre = v3(lean.x * (h - craterFloor), h, lean.z * (h - craterFloor))
    r.start = v3(centre.x + cos(a) * 300, h, centre.z + sin(a) * 300)
    r.end = k % 2 == 0 ? v3(centre.x + cos(a + 1.4) * 1300, h - 900, centre.z + sin(a + 1.4) * 1300) : v3(cos(a) * 900, craterFloor + 200, sin(a) * 900)
    r.detail = 8
    r.jag = 0.18
    r.branching = 0.45
    r.width = 7
    recipes.append(r)
}
var schedule = StrikeSchedule()
schedule.seed = 7
schedule.interval = 4.5
schedule.jitter = 0.7
schedule.brightness = 80
let lightning = Lightning(recipes, schedule: schedule)
scene.features.append(lightning)

let bolts = lightning.bolts
scene.features.append(Volumes([plume]) { time, volumes in
    let s = lightning.strike(at: time)
    guard s.index >= 0, s.brightness > 0.001 else { return }
    let box = bolts[s.index].bounds
    let mid = v3((box.lower.x + box.upper.x) / 2, (box.lower.y + box.upper.y) / 2, (box.lower.z + box.upper.z) / 2)
    volumes[0].flash = mid
    volumes[0].flashStrength = 30 * s.brightness
})

var haze = [HazeRegion(centre: SIMD3(0, craterFloor + 120, 0), radius: 520)]
for m in middles {
    var r = HazeRegion(centre: SIMD3(m.x, m.y + 40, m.z), radius: 260)
    r.strength = 2
    haze.append(r)
}
scene.features.append(HeatHaze(Array(haze.prefix(6))))

scene.sunPath = { time in
    let t = Float(time)
    return Sun(azimuth: 2.9 + 0.05 * sin(2 * .pi * t / 500), elevation: 0.035 + 0.01 * sin(2 * .pi * t / 400))
}

scene.camera.farPlane = 90000
scene.camera.nearPlane = 2
scene.camera.verticalFov = 0.7
scene.camera.position = v3(-7000, 600, 7000)
scene.camera.target = v3(0, 1500, 0)
scene.path.duration = 240
let orbit = 18
for k in 0..<orbit {
    let a = Float(k) / Float(orbit) * 2 * .pi + 2.2
    let radius: Float = 8600 + 900 * sin(a * 2)
    let x = cos(a) * radius, z = sin(a) * radius
    let height = max(field.sample(v2(x, z)), 0) + 380 + 220 * sin(a * 3)
    scene.path.add(v3(x, height, z), v3(cos(a + 0.2) * 400, 1500 + 200 * sin(a), sin(a + 0.2) * 400), 0.62 + 0.06 * sin(a * 2))
}

let sound = Soundtrack()
sound.bed("rumble", numen.audio.rumble(sound.rate, 16, 2), volume: 0.6)
sound.bed("wind", numen.audio.wind(sound.rate, 12, 0.6, 4), volume: 0.25)
sound.store("bubbling", numen.audio.bubbling(sound.rate, 10, 6), voices: 2)
sound.store("crackle", numen.audio.crackle(sound.rate, 10, 8), voices: 8)
sound.store("thunder", numen.audio.thunder(sound.rate, 10), voices: 4)
sound.store("thunder-far", numen.audio.thunder(sound.rate, 11), voices: 4)
sound.store("blast", numen.audio.blast(sound.rate, 1.6, 12), voices: 4)
sound.emit("bubbling", at: v3(0, craterFloor + 10, 0), volume: 1, loop: true, near: 300, far: 14000, key: "crater")
for (index, m) in middles.prefix(6).enumerated() {
    sound.emit("crackle", at: m, volume: 0.8, loop: true, near: 120, far: 5000, key: "flow\(index)")
}
var lastStrike = -1.0
var pending: [(time: Double, at: numen.Vec3, far: Bool)] = []
var blasts = Cue(6, 16, seed: 17)
sound.follow(scene) { scene in
    let time = scene.time
    let view = scene.view
    let s = lightning.strike(at: time)
    if s.index >= 0, s.brightness > 0.2, time - Double(s.since) > lastStrike + 0.5 {
        lastStrike = time - Double(s.since)
        let box = bolts[s.index].bounds
        let mid = v3((box.lower.x + box.upper.x) / 2, (box.lower.y + box.upper.y) / 2, (box.lower.z + box.upper.z) / 2)
        let distance = numen.length(mid - view.position)
        pending.append((lastStrike + Double(distance / 343), mid, distance > 6000))
    }
    pending.removeAll { item in
        guard time >= item.time else { return time < item.time - 60 }
        sound.emit(item.far ? "thunder-far" : "thunder", at: item.at, volume: 1, near: 800, far: 30000)
        return true
    }
    if blasts.due(time) {
        sound.emit("blast", at: v3(0, craterFloor + 60, 0), volume: 0.9, near: 500, far: 25000)
    }
}

let host = Host(title: "Volcano - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.run()
