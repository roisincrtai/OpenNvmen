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

let resolution: Int32 = 865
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
ground.palette.grass = v3(0.055, 0.085, 0.03)
ground.palette.meadow = v3(0.11, 0.095, 0.065)
ground.palette.rock = v3(0.045, 0.04, 0.038)
ground.palette.snow = v3(0.2, 0.185, 0.17)
ground.palette.sand = v3(0.035, 0.033, 0.032)
ground.palette.snowLine = 1150
ground.palette.snowBlend = 260
ground.palette.snowSlope = 0.2
ground.palette.rockSlope = 0.86
ground.palette.rockBlend = 0.08
ground.palette.sandHeight = 6
ground.palette.waterLevel = 0
ground.palette.detail = 1
ground.palette.detailScale = 0.05
ground.palette.layerFade = 12000
ground.palette.macro = 0.6
ground.palette.macroScale = 260
for tile in numen.render.terrainTiles(field, v3(0, 1, 0), 12) {
    scene.add(tile, material: ground).dressTerrain(rock: .computed(.Asphalt, seed: 11), ground: .computed(.Earth, seed: 12), shore: .computed(.Sand, seed: 13), snow: .computed(.Snow))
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
    look.width = 80 * size
    look.widthEnd = 260 * size
    look.across = 10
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
lava.cooling = 2600
lava.pulse = 220
lava.strength = 20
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
scene.features.append(Particles(particles))

let lean = v3(0.42, 0, 0.14)

var recipes: [BoltRecipe] = []
for k in 0..<6 {
    var r = BoltRecipe()
    r.seed = UInt32(60 + k)
    let h = craterFloor + 2400 + Float(k % 3) * 700
    let a = Float(k) * 1.1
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
let top = craterFloor + 6800
let drift = v3(lean.x * 6800, 0, lean.z * 6800)
var vent = Emitter()
vent.seed = 90
vent.shape = numen.effects.Shape.Disc
vent.origin = v3(0, craterFloor + 30, 0)
vent.extent = v3(180, 10, 180)
vent.direction = v3(0, 1, 0)
vent.spread = 0.22
vent.speed = 140
vent.speedSpread = 0.35
vent.gravity = v3(0, 4, 0)
vent.drag = 0.035
vent.wind = wind
vent.lifetime = 110
vent.lifetimeSpread = 0.25
vent.fadeIn = 0.03
vent.lit = true
vent.blend = numen.effects.Blend.Alpha
var ash = ParticleSystem(vent)
ash.capacity = 8192
ash.rate = 75
ash.sprite = .Smoke
ash.sorted = true
ash.shadow = 0.6
ash.soft = 80
ash.cellSize = 700
ash.rotation = 6.2832
ash.spin = 0.05
ash.spinSpread = 1
ash.addSize(0, 110)
ash.addSize(0.25, 480)
ash.addSize(1, 1500)
ash.addColour(0, v4(0.10, 0.09, 0.085, 0.95))
ash.addColour(0.35, v4(0.20, 0.19, 0.18, 0.75))
ash.addColour(0.8, v4(0.30, 0.29, 0.28, 0.35))
ash.addColour(1, v4(0.34, 0.33, 0.32, 0))
var lobes = numen.effects.ForceField()
lobes.kind = .Noise
lobes.strength = 35
lobes.scale = 1.0 / 700
lobes.rate = 0.04
ash.addField(lobes)
var umbrella = numen.effects.ForceField()
umbrella.kind = .Attractor
umbrella.position = v3(drift.x, top, drift.z)
umbrella.strength = -2.0e4
umbrella.falloff = 1
umbrella.scale = 900
umbrella.radius = 6000
ash.addField(umbrella)
var cap = numen.effects.ForceField()
cap.kind = .Wind
cap.position = v3(drift.x, top + 400, drift.z)
cap.extent = v3(30000, 1400, 30000)
cap.axis = numen.normalize(v3(wind.x, 0, wind.z))
cap.strength = 18
cap.scale = 0.25
cap.radius = 600
ash.addField(cap)
var ceiling = numen.effects.ForceField()
ceiling.kind = .Drag
ceiling.position = v3(drift.x, top + 1500, drift.z)
ceiling.extent = v3(30000, 1200, 30000)
ceiling.strength = 0.6
ceiling.radius = 400
ash.addField(ceiling)
var glow = numen.effects.PointLight()
glow.position = v3(0, craterFloor + 60, 0)
glow.colour = v3(1.0, 0.38, 0.09)
glow.intensity = 5.0e6
glow.range = 3500
ash.addLight(glow)
var flash = numen.effects.PointLight()
flash.position = v3(0, top, 0)
flash.colour = v3(0.75, 0.8, 1.0)
flash.intensity = 0
flash.range = 9000
ash.addLight(flash)
var columns = [ash]
for (i, mouth) in mouths.enumerated() {
    var source = Emitter()
    source.seed = UInt32(40 + i)
    source.shape = numen.effects.Shape.Disc
    source.origin = mouth
    source.extent = v3(60, 2, 60)
    source.direction = v3(0, 1, 0)
    source.spread = 0.5
    source.speed = 6
    source.speedSpread = 0.5
    source.gravity = v3(0, 1.4, 0)
    source.drag = 0.08
    source.wind = wind
    source.lifetime = 24
    source.lifetimeSpread = 0.3
    source.fadeIn = 0.1
    source.lit = true
    source.blend = numen.effects.Blend.Alpha
    var steam = ParticleSystem(source)
    steam.capacity = 768
    steam.rate = 24
    steam.sprite = .Smoke
    steam.sorted = true
    steam.shadow = 0.4
    steam.soft = 30
    steam.rotation = 6.2832
    steam.spin = 0.08
    steam.spinSpread = 1
    steam.addSize(0, 18)
    steam.addSize(0.3, 90)
    steam.addSize(1, 260)
    steam.addColour(0, v4(0.92, 0.92, 0.93, 0.0))
    steam.addColour(0.1, v4(0.92, 0.92, 0.93, 0.28))
    steam.addColour(0.6, v4(0.88, 0.89, 0.91, 0.12))
    steam.addColour(1, v4(0.86, 0.87, 0.9, 0))
    var curl = numen.effects.ForceField()
    curl.kind = .Noise
    curl.strength = 3
    curl.scale = 1.0 / 90
    curl.rate = 0.1
    steam.addField(curl)
    columns.append(steam)
}
let ashColumn = ParticleSystems(columns, name: "ash")
ashColumn.warmLimit = 60
scene.features.append(ashColumn)
let previousUpdate = scene.update
scene.update = { scene in
    previousUpdate?(scene)
    let s = lightning.strike(at: scene.time)
    if s.index >= 0, s.brightness > 0.001 {
        let box = bolts[s.index].bounds
        ashColumn.systems[0].lights[1].position = v3((box.lower.x + box.upper.x) / 2, (box.lower.y + box.upper.y) / 2, (box.lower.z + box.upper.z) / 2)
        ashColumn.systems[0].lights[1].intensity = 4e7 * s.brightness
    } else {
        ashColumn.systems[0].lights[1].intensity = 0
    }
}

var glows: [SceneLight] = []
for (k, m) in middles.enumerated() {
    let lift = v3(m.x, m.y + 60, m.z)
    glows.append(SceneLight.point(lift, colour: SceneLight.colour(kelvin: 1350), intensity: 2.5e4 * (k % 2 == 0 ? 1 : 0.8), range: 1100, shadows: false))
}
scene.lights = glows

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
sound.endless("rumble", volume: 0.6) { numen.audio.rumble(sound.rate, 16, $0) }
sound.endless("wind", volume: 0.25) { numen.audio.wind(sound.rate, 12, 0.6, $0) }
sound.variants("blast", count: 6, voices: 4) { numen.audio.blast(sound.rate, 1.6, $0) }
sound.endless("bubbling", volume: 1, fade: 2, drift: 0.4, bus: "effects", at: v3(0, craterFloor + 10, 0), near: 300, far: 14000) {
    numen.audio.bubbling(sound.rate, 10, $0)
}
for (index, m) in middles.prefix(6).enumerated() {
    sound.endless("crackle\(index)", takes: 2, volume: 0.8, fade: 2, drift: 0.4, bus: "effects", at: m, near: 120, far: 5000) {
        numen.audio.crackle(sound.rate, 10, $0)
    }
}
let space = SoundSpace(sound, scene: scene)
var lastStrike = -1.0
var blasts = Cue(6, 16, seed: 17)
sound.follow(scene) { scene in
    let time = scene.time
    let s = lightning.strike(at: time)
    if s.index >= 0, s.brightness > 0.2, time - Double(s.since) > lastStrike + 0.5 {
        lastStrike = time - Double(s.since)
        var points: [numen.Vec3] = []
        let segments = bolts[s.index].segments
        for k in 0..<Int(segments.size()) where segments[k].level == 0 {
            if points.isEmpty { points.append(segments[k].a) }
            points.append(segments[k].b)
        }
        if points.count >= 2 { space.thunder(points, seed: UInt32(s.index * 31) &+ UInt32(lastStrike), volume: 1) }
    }
    if blasts.due(time) {
        sound.call("blast", at: v3(0, craterFloor + 60, 0), volume: 0.9, near: 500, far: 25000)
    }
}

let host = Host(title: "Volcano - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.run()
