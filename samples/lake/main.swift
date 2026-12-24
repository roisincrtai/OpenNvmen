import Foundation
import NumenHost
import NumenProcedural
import NumenRender
import NumenAudio
import NumenSound

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v2(_ x: Float, _ y: Float) -> numen.Vec2 { numen.Vec2(x: x, y: y) }

var recipe = numen.procedural.TerrainRecipe()
recipe.seed = 23
recipe.resolution = 577
recipe.size = 9000
recipe.baseHeight = 14
recipe.hillHeight = 60
recipe.hillScale = 900
recipe.mountainHeight = 1300
recipe.mountainScale = 2600
recipe.ridgeShare = 0.6
recipe.mountainCover = 0.7
recipe.octaves = 10
recipe.warp = 300
recipe.warpScale = 2600
recipe.peakSharpness = 1.35
var basin = numen.procedural.Basin()
basin.centre = v2(0, 0)
basin.radius = 2000
basin.floor = -30
basin.rim = 0.35
basin.shape = 5
recipe.basins.push_back(basin)
var inlet = numen.procedural.Basin()
inlet.centre = v2(1300, -1500)
inlet.radius = 800
inlet.floor = -10
inlet.rim = 0.4
inlet.shape = 4
recipe.basins.push_back(inlet)
let field = numen.procedural.generate(recipe)

var distantRecipe = recipe
distantRecipe.resolution = 257
distantRecipe.size = 60000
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

let scene = Scene()
scene.environment.atmosphere.turbidity = 2.6
scene.environment.fog.density = 0.00007
scene.environment.fog.falloff = 0.0012
scene.environment.fog.sunScatter = 0.9
scene.environment.clouds.coverage = 0.46
scene.environment.clouds.altitude = 2600
scene.environment.clouds.scale = 1.0 / 2200
scene.environment.clouds.shadow = 0.6
scene.environment.clouds.wind = v2(12, -5)
scene.environment.shadows.radius = 1600
scene.environment.shadows.depth = 9000
scene.environment.shadows.size = 2048
scene.environment.shadows.normalOffset = 4
scene.environment.shadows.bias = 0.0008
scene.environment.tone.exposure = 1.0

var ground = Material()
ground.shading = .Terrain
ground.detail = 1
ground.detailScale = 0.08
ground.palette.snowLine = 1000
ground.palette.snowBlend = 160
ground.palette.snowSlope = 0.7
ground.palette.rockSlope = 0.8
ground.palette.rockBlend = 0.07
ground.palette.sandHeight = 3.5
ground.palette.waterLevel = 0
ground.palette.detail = 1
ground.palette.detailScale = 0.08
ground.palette.macro = 0.4
for tile in numen.render.terrainTiles(field, v3(0, 1, 0), 8) {
    scene.add(tile, material: ground).dressTerrain(rock: .computed(.Rock, seed: 4), ground: .computed(.Grass, seed: 5), shore: .computed(.Sand, seed: 6), snow: .computed(.Snow))
}
var far = ground
far.detail = 0
for tile in numen.render.terrainTiles(distant, v3(0, 1, 0), 4) {
    scene.add(tile, material: far).castsShadow = false
}

var sea = numen.procedural.Sea()
sea.seed = 5
sea.windAngle = 0.4
sea.windSpeed = 2.6
sea.count = 16
sea.fetch = 1500
sea.shortest = 0.08
sea.spread = 2.0
sea.choppiness = 0.5
scene.water.waves = numen.procedural.windWaves(sea)
scene.water.displacedWaves = 0
scene.water.level = 0
scene.water.planarReflection = true
scene.water.ripple = 0.6
scene.water.rippleScale = 0.7
scene.water.roughness = 0.03
scene.water.refraction = 0.05
scene.water.shoreFoam = 0.35
scene.water.foam = 0.2
scene.water.gusts = 1
scene.water.gustScale = 0.01
scene.water.wind = v2(3, 1.2)
scene.water.rainStrength = 0.7
scene.water.scatter = v3(0.004, 0.016, 0.02)
scene.water.subsurface = v3(0.004, 0.02, 0.022)
scene.water.absorption = v3(0.5, 0.16, 0.12)

var water = Material()
water.shading = .Water
let surface = withUnsafePointer(to: field) { numen.render.water($0, 0, v2(200, -250), v2(3600, 3600), 240, 240, v3(0, 1, 0)) }
scene.add(surface, material: water)

func boat() -> MeshData {
    var mesh = MeshData()
    let wood = v3(0.32, 0.17, 0.08)
    let paint = v3(0.7, 0.68, 0.6)
    var place = Transform()
    place.position = v3(0, -0.05, 0)
    numen.render.append(&mesh, numen.render.box(v3(1.4, 0.5, 4.2), wood, 0.7), place)
    place.position = v3(0, 0.22, 0)
    numen.render.append(&mesh, numen.render.box(v3(1.46, 0.08, 4.26), paint, 0.5), place)
    place.position = v3(0, 0.3, -0.4)
    numen.render.append(&mesh, numen.render.box(v3(1.2, 0.08, 0.35), wood, 0.7), place)
    place.position = v3(0, 0.3, 0.9)
    numen.render.append(&mesh, numen.render.box(v3(1.2, 0.08, 0.35), wood, 0.7), place)
    return mesh
}

let rowing = scene.add(boat())
let mooring = v2(-120, 160)

scene.sunPath = { time in
    let t = Float(time)
    return Sun(azimuth: .pi * 1.25 + 0.2 * sin(2 * .pi * t / 400), elevation: 0.2 + 0.07 * sin(2 * .pi * t / 260))
}

scene.update = { scene in
    let t = Float(scene.time)
    let shower = sin(2 * .pi * (t - 40) / 120)
    scene.water.rain = max(0, shower - 0.25) * 1.4
    let overcast = max(0, shower + 0.1) / 1.1
    scene.environment.clouds.coverage = 0.46 + 0.42 * overcast
    scene.environment.clouds.density = 1 + 1.2 * overcast
    scene.environment.clouds.brightness = 1 - 0.45 * overcast
    let drift = v2(mooring.x + 6 * sin(t * 0.03), mooring.y + 4 * sin(t * 0.021 + 1))
    let bob = 0.05 * sin(t * 1.7) + 0.03 * sin(t * 2.9 + 1)
    var transform = Transform()
    transform.position = v3(drift.x, bob - 0.05, drift.y)
    let yaw = 0.6 + 0.25 * sin(t * 0.05)
    let roll = 0.025 * sin(t * 1.3)
    transform.rotation = numen.Quat.axisAngle(v3(0, 1, 0), yaw) * numen.Quat.axisAngle(v3(0, 0, 1), roll)
    rowing.transform = transform
    let speed = abs(0.05 * 1.7 * cos(t * 1.7) + 0.03 * 2.9 * cos(t * 2.9 + 1))
    scene.water.setBody(0, drift, 2.4, 0.06 + speed * 0.9)
}

func height(_ x: Float, _ z: Float, _ above: Float) -> Float {
    var top: Float = 0
    for dx in stride(from: Float(-60), through: 60, by: 30) {
        for dz in stride(from: Float(-60), through: 60, by: 30) {
            top = max(top, field.sample(v2(x + dx, z + dz)))
        }
    }
    return top + above
}

func key(_ x: Float, _ z: Float, _ above: Float, _ tx: Float, _ tz: Float, _ lift: Float, _ fov: Float) {
    scene.path.add(v3(x, height(x, z, above), z), v3(tx, max(field.sample(v2(tx, tz)), 0) + lift, tz), fov)
}

scene.camera.farPlane = 60000
scene.camera.nearPlane = 0.5
scene.camera.verticalFov = 0.9
scene.camera.position = v3(-600, 30, 800)
scene.camera.target = v3(300, 40, -1000)
scene.path.duration = 200
key(-160, 220, 3.5, -120, 160, 0.4, 0.85)
key(-500, 600, 14, 200, -900, 60, 0.9)
key(-700, -200, 22, 900, -400, 80, 0.9)
key(-200, -900, 10, 1300, -1500, 40, 0.85)
key(500, -600, 16, -400, 700, 60, 0.9)
key(400, 400, 8, -120, 160, 2, 0.8)

let sound = Soundtrack()
sound.endless("lapping", volume: 0.45) { numen.audio.lapping(sound.rate, 12, $0) }
sound.endless("birds", volume: 0.4) { numen.audio.birds(sound.rate, 20, $0) }
sound.endless("breeze", volume: 0.16) { numen.audio.wind(sound.rate, 12, 0.2, $0) }
sound.endless("rain", volume: 0) { numen.audio.rain(sound.rate, 10, 0.7, $0) }
sound.variants("knock", count: 10, voices: 3) { numen.audio.creak(sound.rate, $0) }
sound.variants("chirp", count: 10, voices: 4) { numen.audio.chirp(sound.rate, $0) }
sound.endless("hull", takes: 2, volume: 0.5, fade: 1.5, drift: 0.4, bus: "effects", at: rowing.transform.position, near: 2, far: 60) {
    numen.audio.lapping(sound.rate, 6, $0)
}
var knocks = Cue(3, 8, seed: 5)
var calls = Cue(4, 11, seed: 8)
sound.follow(scene) { scene in
    sound.level("rain", min(scene.water.rain, 1) * 0.7)
    sound.level("birds", 0.4 * (1 - min(scene.water.rain, 1) * 0.7))
    sound.move("hull", to: rowing.transform.position)
    if knocks.due(scene.time) { sound.call("knock", at: rowing.transform.position, volume: 0.45, near: 2, far: 80) }
    if calls.due(scene.time) {
        let view = scene.view
        let at = view.position + v3(calls.range(-120, 120), calls.range(4, 30), calls.range(-160, 40))
        sound.call("chirp", at: at, volume: 0.6, near: 5, far: 300)
    }
}

let host = Host(title: "Lake - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.run()
