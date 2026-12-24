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
recipe.resolution = 769
recipe.size = 9000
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
        let w = min(max((r - 3600) / 800, 0), 1)
        let keep = w * w * (3 - 2 * w)
        distant.set(column, row, p.y * keep - (1 - keep) * 600)
    }
}

func ground(_ x: Float, _ z: Float) -> Float { max(field.sample(v2(x, z)), 0) }

let scene = Scene()
scene.environment.atmosphere.turbidity = 3.2
scene.environment.fog.density = 0.00042
scene.environment.fog.falloff = 0.0007
scene.environment.fog.sunScatter = 0.15
scene.environment.clouds.coverage = 0.97
scene.environment.clouds.altitude = 1300
scene.environment.clouds.scale = 1.0 / 1900
scene.environment.clouds.shadow = 0.95
scene.environment.clouds.density = 2.6
scene.environment.clouds.brightness = 0.28
scene.environment.clouds.wind = v2(9, 2)
scene.environment.shadows.radius = 900
scene.environment.shadows.depth = 7000
scene.environment.tone.exposure = 1.1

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
soil.palette.macro = 0.5
func wet(_ kind: SurfaceKind, seed: UInt32, roughness: Float, darker: Float) -> SurfaceTextures {
    var recipe = numen.render.surfaceRecipe(kind, seed)
    recipe.base = recipe.base * darker
    recipe.second = recipe.second * darker
    recipe.roughness = roughness
    return SurfaceTextures.computed(recipe)
}
let wetRock = wet(.Rock, seed: 31, roughness: 0.32, darker: 0.7)
let wetTurf = wet(.Grass, seed: 32, roughness: 0.45, darker: 0.75)
let wetSand = wet(.Earth, seed: 33, roughness: 0.25, darker: 0.6)
for tile in numen.render.terrainTiles(field, v3(0, 1, 0), 8) {
    scene.add(tile, material: soil).dressTerrain(rock: wetRock, ground: wetTurf, shore: wetSand, snow: .computed(.Snow))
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

var shore: Float = 600
for step in 0..<1000 {
    let z = -300 + Float(step) * 2
    if field.sample(v2(-60, z)) > 0.4 {
        shore = z
        break
    }
}
let stand = v2(-60, shore + 14)
let eye = v3(stand.x, ground(stand.x, stand.y) + 2.4, stand.y)
scene.camera.farPlane = 80000
scene.camera.nearPlane = 0.5
scene.camera.verticalFov = 0.95
scene.camera.position = eye
scene.camera.target = v3(-500, 700, -6500)

var rain = Emitter()
rain.seed = 5
rain.count = 32000
rain.lifetime = 5
rain.lifetimeSpread = 0.1
rain.shape = numen.effects.Shape.Box
rain.origin = v3(eye.x, eye.y + 12, eye.z - 20)
rain.extent = v3(60, 16, 60)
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
rain.floor = eye.y - 6
rain.wrap = v3(120, 34, 120)
rain.centre = eye
rain.blend = numen.effects.Blend.Alpha
var splash = Emitter()
splash.seed = 6
splash.count = 9000
splash.lifetime = 0.22
splash.lifetimeSpread = 0.4
splash.shape = numen.effects.Shape.Disc
splash.origin = v3(eye.x, 0.02, shore - 45)
splash.extent = v3(70, 0, 50)
splash.direction = v3(0, 1, 0)
splash.spread = 0.7
splash.speed = 1.3
splash.speedSpread = 0.5
splash.gravity = v3(0, -9.81, 0)
splash.sizeStart = 0.02
splash.sizeEnd = 0.008
splash.colourStart = v4(0.75, 0.78, 0.84, 0.5)
splash.colourEnd = v4(0.75, 0.78, 0.84, 0)
splash.brightness = 0.9
splash.fadeIn = 0.01
splash.stretch = 0.02
splash.lit = true
splash.floor = 0
splash.blend = numen.effects.Blend.Alpha

var mist = Emitter()
mist.seed = 7
mist.count = 500
mist.lifetime = 14
mist.lifetimeSpread = 0.4
mist.shape = numen.effects.Shape.Box
mist.origin = v3(eye.x, 2.5, shore - 120)
mist.extent = v3(220, 2.5, 150)
mist.direction = v3(1, 0.05, 0.2)
mist.spread = 0.6
mist.speed = 1.2
mist.gravity = v3(0, 0, 0)
mist.wind = v3(1.5, 0, 0.4)
mist.turbulence = 0.6
mist.turbulenceRate = 0.1
mist.sizeStart = 10
mist.sizeEnd = 22
mist.colourStart = v4(0.55, 0.58, 0.62, 0.05)
mist.colourEnd = v4(0.55, 0.58, 0.62, 0)
mist.brightness = 0.7
mist.fadeIn = 0.3
mist.lit = true
mist.blend = numen.effects.Blend.Alpha
scene.features.append(Particles([rain, splash, mist]))

func tuft(_ variant: Int) -> MeshData {
    var mesh = MeshData()
    var dice = UInt32(9100 + variant * 131)
    func unit() -> Float {
        dice = dice &* 1664525 &+ 1013904223
        return Float(dice >> 8) / 16777216
    }
    for _ in 0..<9 {
        let a = unit() * 2 * .pi
        let spread = 0.12 * unit().squareRoot()
        let root = v3(cos(a) * spread, 0, sin(a) * spread)
        let height = 0.45 * (0.5 + 0.7 * unit())
        let face = unit() * 2 * .pi
        let side = v3(cos(face), 0, sin(face))
        let lean = 0.12 + 0.4 * unit()
        let bend = v3(-side.z * lean * height, 0, side.x * lean * height)
        let width = 0.011 + 0.009 * unit()
        let shade = 0.7 + 0.5 * unit()
        let base = v3(0.035 * shade, 0.06 * shade, 0.022 * shade)
        let tip = v3(0.08 * shade, 0.12 * shade, 0.04 * shade)
        let mid = root + v3(0, height * 0.55, 0) + bend * 0.3
        let top = root + v3(0, height, 0) + bend
        var v = numen.render.Vertex()
        v.normal = numen.normalize(v3(0, 0.8, 0) + bend * 0.6)
        v.roughness = 0.35
        func put(_ p: numen.Vec3, _ colour: numen.Vec3, _ occlusion: Float) -> UInt32 {
            v.position = p
            v.albedo = colour
            v.occlusion = occlusion
            mesh.add(v)
            return UInt32(mesh.vertexCount() - 1)
        }
        let r0 = put(root - side * width, base, 0.45)
        let r1 = put(root + side * width, base, 0.45)
        let m0 = put(mid - side * (width * 0.7), (base + tip) * 0.5, 0.8)
        let m1 = put(mid + side * (width * 0.7), (base + tip) * 0.5, 0.8)
        let t = put(top, tip, 1)
        mesh.triangle(r0, m0, r1)
        mesh.triangle(r1, m0, m1)
        mesh.triangle(m0, t, m1)
    }
    return mesh
}

let grassVariants = 6
var meadow = [[Transform]](repeating: [], count: grassVariants)
var scatter = UInt32(77)
func jitter() -> Float {
    scatter = scatter &* 1664525 &+ 1013904223
    return Float(scatter >> 8) / 16777216
}
for z in stride(from: eye.z - 110, through: eye.z + 70, by: 0.6) {
    for x in stride(from: eye.x - 110, through: eye.x + 110, by: 0.6) {
        let px = x + (jitter() - 0.5) * 0.6, pz = z + (jitter() - 0.5) * 0.6
        let h = field.sample(v2(px, pz))
        guard h > 0.35 else { continue }
        let slope = abs(field.sample(v2(px + 1, pz)) - h) + abs(field.sample(v2(px, pz + 1)) - h)
        guard slope < 0.6, jitter() < 0.85 else { continue }
        var t = Transform()
        t.position = v3(px, h - 0.02, pz)
        t.rotation = numen.Quat.axisAngle(v3(0, 1, 0), jitter() * 2 * .pi)
        let size = 0.7 + 0.7 * jitter()
        t.scale = v3(size, size * (0.8 + 0.5 * jitter()), size)
        meadow[Int(jitter() * Float(grassVariants)) % grassVariants].append(t)
    }
}
for variant in 0..<grassVariants where !meadow[variant].isEmpty {
    let blades = scene.instances(tuft(variant), transforms: meadow[variant], sway: 0.12, fadeDistance: 80, cellSize: 16)
    blades.castsShadow = false
}

let track: Float = 8
func cellCentre(_ time: Double) -> numen.Vec3 {
    let t = Float(time.truncatingRemainder(dividingBy: 600))
    return v3(-2400 + track * t, 0, -6400 + 600 * sin(t / 90))
}

var cell = Volume()
cell.form = numen.effects.Form.Tower
cell.base = cellCentre(0)
cell.radius = 1900
cell.height = 10500
cell.topRadius = 5200
cell.curve = 0.8
cell.anvil = 0.75
cell.density = 0.006
cell.noiseScale = 1.0 / 650
cell.erosion = 0.8
cell.octaves = 6
cell.drift = v3(track, 0, 0)
cell.billow = 25
cell.swirl = 0.3
cell.albedo = v3(0.22, 0.23, 0.26)
cell.ambient = 0.35
cell.flashColour = v3(0.72, 0.76, 1.0)
cell.flashRadius = 2200
cell.sunlight = 0.45
cell.forward = 0.3
cell.steps = 72
cell.lightSteps = 4
cell.floor = 1150

func shaft(_ offset: numen.Vec3, _ radius: Float) -> Volume {
    var v = Volume()
    v.form = numen.effects.Form.Plume
    v.base = cellCentre(0) + offset
    v.radius = radius
    v.height = 1250
    v.topRadius = radius * 1.4
    v.curve = 0.6
    v.density = 0.0016
    v.noiseScale = 1.0 / 260
    v.erosion = 0.55
    v.octaves = 4
    v.drift = v3(track, 0, 0)
    v.billow = -45
    v.albedo = v3(0.32, 0.33, 0.36)
    v.ambient = 0.5
    v.flashColour = v3(0.72, 0.76, 1.0)
    v.flashRadius = 2000
    v.sunlight = 0.25
    v.forward = 0.2
    v.steps = 32
    v.lightSteps = 2
    return v
}

func scud(_ offset: numen.Vec3, _ radius: Float) -> Volume {
    var v = Volume()
    v.form = numen.effects.Form.Ellipsoid
    v.base = cellCentre(0) + offset
    v.radius = radius
    v.height = 520
    v.density = 0.007
    v.noiseScale = 1.0 / 320
    v.erosion = 0.85
    v.octaves = 5
    v.drift = v3(track + 3, 0, 1)
    v.billow = 6
    v.albedo = v3(0.15, 0.155, 0.17)
    v.ambient = 0.3
    v.flashColour = v3(0.72, 0.76, 1.0)
    v.flashRadius = 1800
    v.sunlight = 0.3
    v.forward = 0.25
    v.steps = 40
    v.lightSteps = 2
    return v
}

let offsets: [numen.Vec3] = [v3(0, 0, 0), v3(-700, 0, 500), v3(800, 0, -300), v3(-1400, 900, 300), v3(1300, 880, 400), v3(0, 860, 1300),
                             v3(-300, 900, -1200)]
var storm = [cell, shaft(offsets[1], 650), shaft(offsets[2], 800), shaft(v3(300, 0, 900), 550)]
for k in 3..<offsets.count { storm.append(scud(offsets[k], 1500 + Float(k) * 120)) }
let placed = [v3(0, 0, 0), offsets[1], offsets[2], v3(300, 0, 900)] + Array(offsets[3...])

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
        r.width = 7
    }
    r.detail = 8
    recipes.append(r)
}
var schedule = StrikeSchedule()
schedule.seed = 23
schedule.interval = 5.5
schedule.jitter = 0.7
schedule.brightness = 170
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

scene.features.append(Volumes(storm) { time, volumes in
    let centre = cellCentre(time)
    let s = lightning.strike(at: time)
    let lit = s.index >= 0 && s.brightness > 0.001
    for k in 0..<volumes.count {
        volumes[k].base = centre + placed[k]
        volumes[k].flash = lit ? midpoint(bolts[s.index]) : centre
        volumes[k].flashStrength = lit ? (k == 0 ? 36 : 22) * s.brightness : 0
    }
})

scene.sunPath = { _ in Sun(azimuth: 2.4, elevation: 0.3) }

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
    scene.environment.clouds.brightness = 0.28 + (s.index >= 0 ? 2.4 * s.brightness : 0)
    if s.index >= 0, s.brightness > 0.01 {
        let box = bolts[s.index].bounds
        let low = v3((box.lower.x + box.upper.x) / 2, box.lower.y + 250, (box.lower.z + box.upper.z) / 2)
        scene.lights = [SceneLight.point(low, colour: v3(0.78, 0.82, 1.0), intensity: 6e7 * s.brightness, range: 40000, shadows: false)]
    } else if !scene.lights.isEmpty {
        scene.lights = []
    }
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
