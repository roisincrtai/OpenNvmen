import Foundation
import NumenAudio
import NumenEffects
import NumenEffectsCore
import NumenHost
import NumenProcedural
import NumenRender
import NumenSound

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v2(_ x: Float, _ y: Float) -> numen.Vec2 { numen.Vec2(x: x, y: y) }
func v4(_ x: Float, _ y: Float, _ z: Float, _ w: Float) -> numen.Vec4 { numen.Vec4(x: x, y: y, z: z, w: w) }

var recipe = numen.procedural.TerrainRecipe()
recipe.seed = 71
recipe.resolution = 513
recipe.size = 14000
recipe.baseHeight = 10
recipe.hillHeight = 45
recipe.hillScale = 1100
recipe.mountainHeight = 420
recipe.mountainScale = 3800
recipe.ridgeShare = 0.4
recipe.mountainCover = 0.45
recipe.octaves = 9
recipe.warp = 400
recipe.warpScale = 3000
recipe.peakSharpness = 1.1
var pond = numen.procedural.Basin()
pond.centre = v2(0, -300)
pond.radius = 900
pond.floor = -14
pond.rim = 0.35
pond.shape = 4
recipe.basins.push_back(pond)
let field = numen.procedural.generate(recipe)

var distantRecipe = recipe
distantRecipe.resolution = 257
distantRecipe.size = 70000
distantRecipe.octaves = 7
distantRecipe.basins.clear()
var distant = numen.procedural.generate(distantRecipe)
for row in 0..<distant.rows {
    for column in 0..<distant.columns {
        let p = distant.position(column, row)
        let r = max(abs(p.x), abs(p.z))
        let w = min(max((r - 5600) / 900, 0), 1)
        let keep = w * w * (3 - 2 * w)
        distant.set(column, row, p.y * keep - (1 - keep) * 600)
    }
}

func ground(_ x: Float, _ z: Float) -> Float { max(field.sample(v2(x, z)), 0) }

let scene = Scene()
scene.environment.atmosphere.turbidity = 6
scene.environment.fog.density = 0.00022
scene.environment.fog.falloff = 0.0009
scene.environment.fog.sunScatter = 0.3
scene.environment.clouds.coverage = 0.93
scene.environment.clouds.altitude = 1500
scene.environment.clouds.scale = 1.0 / 2600
scene.environment.clouds.shadow = 0.9
scene.environment.clouds.density = 1.8
scene.environment.clouds.brightness = 0.4
scene.environment.clouds.wind = v2(9, 2)
scene.environment.shadows.radius = 1400
scene.environment.shadows.depth = 9000
scene.environment.tone.exposure = 1.25

var soil = Material()
soil.shading = .Terrain
soil.detail = 1
soil.detailScale = 0.08
soil.palette.snowLine = 5000
soil.palette.rockSlope = 0.85
soil.palette.rockBlend = 0.07
soil.palette.sandHeight = 1.5
soil.palette.waterLevel = 0
soil.palette.detail = 1
soil.palette.detailScale = 0.08
for tile in numen.render.terrainTiles(field, v3(0, 1, 0), 8) {
    scene.add(tile, material: soil)
}
var far = soil
far.detail = 0
for tile in numen.render.terrainTiles(distant, v3(0, 1, 0), 4) {
    scene.add(tile, material: far).castsShadow = false
}

var sea = numen.procedural.Sea()
sea.seed = 9
sea.windAngle = 0.2
sea.windSpeed = 6
sea.count = 16
sea.shortest = 0.08
sea.spread = 1.2
sea.choppiness = 0.6
scene.water.waves = numen.procedural.windWaves(sea)
scene.water.displacedWaves = 0
scene.water.level = 0
scene.water.planarReflection = true
scene.water.ripple = 0.5
scene.water.rippleScale = 0.7
scene.water.roughness = 0.06
scene.water.refraction = 0.04
scene.water.shoreFoam = 0.3
scene.water.foam = 0.25
scene.water.gusts = 1
scene.water.gustScale = 0.012
scene.water.wind = v2(6, 1.5)
scene.water.rainStrength = 1
scene.water.rain = 1
scene.water.scatter = v3(0.004, 0.012, 0.014)
scene.water.subsurface = v3(0.004, 0.014, 0.016)
scene.water.absorption = v3(0.5, 0.18, 0.14)
var water = Material()
water.shading = .Water
let surface = withUnsafePointer(to: field) { numen.render.water($0, 0, v2(0, -300), v2(2400, 2400), 200, 200, v3(0, 1, 0)) }
scene.add(surface, material: water)

let eye = v3(-150, ground(-150, 700) + 2.2, 700)
scene.camera.farPlane = 80000
scene.camera.nearPlane = 0.5
scene.camera.verticalFov = 0.95
scene.camera.position = eye
scene.camera.target = v3(200, 600, -6000)

var rain = Emitter()
rain.seed = 5
rain.count = 14000
rain.lifetime = 5
rain.lifetimeSpread = 0.1
rain.shape = numen.effects.Shape.Box
rain.origin = v3(eye.x, eye.y + 22, eye.z)
rain.extent = v3(70, 22, 70)
rain.direction = v3(0.12, -1, 0.03)
rain.spread = 0.02
rain.speed = 9
rain.speedSpread = 0.1
rain.gravity = v3(0, 0, 0)
rain.wind = v3(1.2, 0, 0.3)
rain.sizeStart = 0.012
rain.sizeEnd = 0.012
rain.colourStart = v4(0.72, 0.76, 0.82, 0.32)
rain.colourEnd = v4(0.72, 0.76, 0.82, 0.32)
rain.brightness = 0.8
rain.fadeIn = 0.02
rain.stretch = 0.06
rain.lit = true
rain.floor = eye.y - 3
rain.wrap = v3(140, 50, 140)
rain.centre = eye
rain.blend = numen.effects.Blend.Alpha
scene.features.append(Particles([rain]))

let track: Float = 8
func cellCentre(_ time: Double) -> numen.Vec3 {
    let t = Float(time.truncatingRemainder(dividingBy: 600))
    return v3(-2400 + track * t, 0, -6400 + 600 * sin(t / 90))
}

var cell = Volume()
cell.form = numen.effects.Form.Tower
cell.base = cellCentre(0)
cell.radius = 2600
cell.height = 11000
cell.topRadius = 7000
cell.curve = 0.8
cell.anvil = 0.7
cell.density = 0.0028
cell.noiseScale = 1.0 / 1100
cell.erosion = 0.5
cell.octaves = 5
cell.drift = v3(track, 0, 0)
cell.billow = 20
cell.swirl = 0.4
cell.albedo = v3(0.42, 0.43, 0.47)
cell.ambient = 0.55
cell.flashColour = v3(0.72, 0.76, 1.0)
cell.flashRadius = 2600
cell.sunlight = 0.5
cell.forward = 0.35
cell.steps = 56
cell.lightSteps = 3
cell.floor = 1350

var recipes: [BoltRecipe] = []
let places = numen.procedural.Noise(5)
for k in 0..<10 {
    var r = BoltRecipe()
    r.seed = UInt32(300 + k)
    let x = -3600 + Float(k) * 820 + 300 * places.value(v2(Float(k), 0.5))
    let z = -5200 - 2400 * (0.5 + 0.5 * places.value(v2(Float(k), 3.5)))
    if k % 4 == 3 {
        r.start = v3(x - 2600, 4200 + Float(k) * 90, z + 600)
        r.end = v3(x + 2800, 3800, z - 500)
        r.branching = 0.6
        r.jag = 0.14
        r.width = 6
    } else {
        r.start = v3(x + 400 * places.value(v2(Float(k), 7.5)), 1450 + Float(k % 3) * 250, z + 300)
        r.end = v3(x, ground(x, z), z)
        r.branching = 0.42
        r.jag = 0.18
        r.width = 5
    }
    r.detail = 8
    recipes.append(r)
}
var schedule = StrikeSchedule()
schedule.seed = 23
schedule.interval = 5.5
schedule.jitter = 0.7
schedule.brightness = 90
let lightning = Lightning(recipes, schedule: schedule)
scene.features.append(lightning)
let bolts = lightning.bolts

func midpoint(_ bolt: numen.effects.Bolt) -> numen.Vec3 {
    let box = bolt.bounds
    return v3((box.lower.x + box.upper.x) / 2, (box.lower.y + box.upper.y) / 2, (box.lower.z + box.upper.z) / 2)
}

func channel(_ bolt: numen.effects.Bolt) -> [numen.Vec3] {
    var points: [numen.Vec3] = []
    for segment in bolt.segments where segment.level == 0 {
        if points.isEmpty { points.append(segment.a) }
        points.append(segment.b)
    }
    return points
}

scene.features.append(Volumes([cell]) { time, volumes in
    volumes[0].base = cellCentre(time)
    let s = lightning.strike(at: time)
    guard s.index >= 0, s.brightness > 0.001 else {
        volumes[0].flashStrength = 0
        return
    }
    volumes[0].flash = midpoint(bolts[s.index])
    volumes[0].flashStrength = 36 * s.brightness
})

scene.sunPath = { _ in Sun(azimuth: 0.6, elevation: 0.16) }

let sound = Soundtrack(master: 0.8)
sound.engine.setBusReverbSend(std.string("effects"), 0.25)
sound.endless("rain", volume: 0.7) { numen.audio.rain(sound.rate, 10, 0.8, $0) }
sound.endless("wind", volume: 0.3) { numen.audio.wind(sound.rate, 12, 0.6, $0) }
let space = SoundSpace(sound, scene: scene)

struct Heard {
    var voice: UInt32
    var index: Int
    var at: Double
    var nearest: numen.Vec3
    var distance: Float
}

var strikes = 0
var last: Heard?
var lastStrike = -1.0

func nearest(_ points: [numen.Vec3], _ to: numen.Vec3) -> (numen.Vec3, Float) {
    var best = points[0], distance = Float.greatestFiniteMagnitude
    for i in 0..<(points.count - 1) {
        let a = points[i], ab = points[i + 1] - points[i]
        let t = min(max(numen.dot(to - a, ab) / max(numen.dot(ab, ab), 1e-6), 0), 1)
        let p = a + ab * t
        let d = numen.length(p - to)
        if d < distance {
            distance = d
            best = p
        }
    }
    return (best, distance)
}

sound.follow(scene) { scene in
    let time = scene.time
    let s = lightning.strike(at: time)
    scene.environment.clouds.brightness = 0.4 + (s.index >= 0 ? 2.2 * s.brightness : 0)
    guard s.index >= 0, s.brightness > 0.2, time - Double(s.since) > lastStrike + 0.5 else { return }
    lastStrike = time - Double(s.since)
    let points = channel(bolts[s.index])
    guard points.count >= 2 else { return }
    let (point, distance) = nearest(points, scene.view.position)
    strikes += 1
    let voice = space.thunder(points, seed: UInt32(strikes) &* 2654435761 &+ UInt32(s.index), volume: 1)
    last = Heard(voice: voice, index: s.index, at: time, nearest: point, distance: distance)
}

func list(_ p: numen.Vec3) -> String { String(format: "[%.2f,%.2f,%.2f]", p.x, p.y, p.z) }

let host = Host(title: "Storm - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.handle("storm") { _ in
    let time = scene.time
    let view = scene.view
    var fields: [(String, String)] = [("time", String(format: "%.3f", time)), ("strikes", String(strikes)), ("cell", list(cellCentre(time))),
                                      ("listener", list(view.position)), ("forward", list(view.forward()))]
    if let h = last {
        fields += [("voice", String(h.voice)), ("bolt", String(h.index)), ("since", String(format: "%.3f", time - h.at)),
                   ("nearest", list(h.nearest)), ("distance", String(format: "%.2f", h.distance)),
                   ("expected", String(format: "%.5f", h.distance / 343.3)), ("crawler", h.index % 4 == 3 ? "true" : "false")]
    }
    return success(fields)
}
host.run()
