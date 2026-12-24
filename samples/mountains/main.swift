import Foundation
import NumenHost
import NumenProcedural
import NumenRender
import NumenAudio
import NumenSound

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v2(_ x: Float, _ y: Float) -> numen.Vec2 { numen.Vec2(x: x, y: y) }

var recipe = numen.procedural.TerrainRecipe()
recipe.seed = 7
recipe.resolution = 641
recipe.size = 22000
recipe.baseHeight = 40
recipe.hillHeight = 160
recipe.hillScale = 2200
recipe.mountainHeight = 2700
recipe.mountainScale = 5200
recipe.ridgeShare = 0.7
recipe.mountainCover = 0.62
recipe.octaves = 10
recipe.warp = 700
recipe.warpScale = 6000
recipe.peakSharpness = 1.5
let field = numen.procedural.generate(recipe)

var distantRecipe = recipe
distantRecipe.resolution = 321
distantRecipe.size = 110000
distantRecipe.octaves = 7
var distant = numen.procedural.generate(distantRecipe)
for row in 0..<distant.rows {
    for column in 0..<distant.columns {
        let p = distant.position(column, row)
        let r = max(abs(p.x), abs(p.z))
        let w = min(max((r - 9000) / 2200, 0), 1)
        let keep = w * w * (3 - 2 * w)
        distant.set(column, row, p.y * keep - (1 - keep) * 900)
    }
}

let scene = Scene()
scene.environment.atmosphere.turbidity = 2.2
scene.environment.fog.density = 0.000055
scene.environment.fog.falloff = 0.00055
scene.environment.fog.sunScatter = 0.8
scene.environment.clouds.coverage = 0.5
scene.environment.clouds.altitude = 3600
scene.environment.clouds.scale = 1.0 / 3400
scene.environment.clouds.shadow = 0.7
scene.environment.clouds.wind = v2(28, 9)
scene.environment.shadows.radius = 3200
scene.environment.shadows.depth = 14000
scene.environment.shadows.size = 2048
scene.environment.shadows.normalOffset = 12
scene.environment.shadows.bias = 0.0008
scene.environment.tone.exposure = 1.15
scene.environment.tone.ambient = 1.15

var ground = Material()
ground.shading = .Terrain
ground.detail = 1
ground.detailScale = 0.05
ground.palette.snowLine = 1450
ground.palette.snowBlend = 220
ground.palette.snowSlope = 0.7
ground.palette.rockSlope = 0.8
ground.palette.rockBlend = 0.07
ground.palette.detail = 1
ground.palette.detailScale = 0.05
ground.palette.layerFade = 12000
ground.palette.macro = 0.5
for tile in numen.render.terrainTiles(field, v3(0, 1, 0), 10) {
    scene.add(tile, material: ground).dressTerrain(rock: .computed(.Rock, seed: 7), ground: .computed(.Grass, seed: 8), shore: .computed(.Earth, seed: 9), snow: .computed(.Snow, seed: 10), scale: 0.2)
}
var far = ground
far.detail = 0
for tile in numen.render.terrainTiles(distant, v3(0, 1, 0), 6) {
    scene.add(tile, material: far).castsShadow = false
}

let day: Float = 360
scene.sunPath = { time in
    let phase = 2 * Float.pi * Float(time) / day
    return Sun(azimuth: 0.25 + 0.75 * sin(phase), elevation: 0.55 - 0.2 * cos(phase))
}

func clearance(_ at: numen.Vec2, _ reach: Float) -> Float {
    var top: Float = 0
    for dx in stride(from: -reach, through: reach, by: reach / 4) {
        for dz in stride(from: -reach, through: reach, by: reach / 4) {
            top = max(top, field.sample(v2(at.x + dx, at.y + dz)))
        }
    }
    return top
}

let route: [(Float, Float, Float)] = [
    (-6500, 6200, 420), (-4200, 3600, 260), (-1600, 1500, 220), (1200, -400, 260),
    (3600, -2600, 320), (4800, -5200, 480), (2400, -7200, 560), (-800, -6000, 420),
    (-3800, -4200, 360), (-6200, -1400, 420), (-7400, 2600, 520),
]

func along(_ u: Float) -> (numen.Vec2, Float) {
    let n = Float(route.count)
    let x = (u.truncatingRemainder(dividingBy: 1) + 1).truncatingRemainder(dividingBy: 1) * n
    let i = Int(x)
    let f = x - Float(i)
    let a = route[i % route.count], b = route[(i + 1) % route.count]
    let s = f * f * (3 - 2 * f)
    return (v2(a.0 + (b.0 - a.0) * f, a.1 + (b.1 - a.1) * f), a.2 + (b.2 - a.2) * s)
}

scene.camera.farPlane = 90000
scene.camera.nearPlane = 2
scene.camera.verticalFov = 0.85
scene.camera.position = v3(-9000, 3500, 9000)
scene.camera.target = v3(0, 600, 0)
scene.path.duration = 300
let samples = 44
var heights: [Float] = []
for k in 0..<samples {
    let (at, above) = along(Float(k) / Float(samples))
    heights.append(clearance(at, 420) + above)
}
for k in 0..<samples {
    let smooth = (heights[(k + samples - 1) % samples] + heights[k] * 2 + heights[(k + 1) % samples]) / 4
    let height = max(smooth, heights[k])
    let (at, _) = along(Float(k) / Float(samples))
    let (ahead, _) = along(Float(k) / Float(samples) + 0.06)
    let reach = numen.length(v3(ahead.x - at.x, 0, ahead.y - at.y))
    let look = max(height - 0.05 * reach, max(field.sample(ahead), 0) + 120)
    let fov: Float = 0.8 + 0.08 * sin(Float(k) * 0.6)
    scene.path.add(v3(at.x, height, at.y), v3(ahead.x, look, ahead.y), fov)
}

let sound = Soundtrack()
sound.endless("wind", volume: 0.4) { numen.audio.wind(sound.rate, 14, 0.4, $0) }
sound.endless("gusts", volume: 0.2) { numen.audio.wind(sound.rate, 12, 1, $0) }
sound.endless("stream", volume: 0.1) { numen.audio.stream(sound.rate, 8, $0) }
sound.variants("cry", count: 8, voices: 2) { numen.audio.gull(sound.rate, $0) }
var cries = Cue(14, 30, seed: 6)
sound.follow(scene) { scene in
    let view = scene.view
    let ground = max(field.sample(v2(view.position.x, view.position.z)), 0)
    let above = max(view.position.y - ground, 0)
    let high = min(max((view.position.y - 600) / 2600, 0), 1)
    sound.level("gusts", 0.15 + 0.5 * high)
    sound.level("wind", 0.45 - 0.15 * high)
    sound.level("stream", 0.14 * max(0, 1 - above / 300))
    if cries.due(scene.time) {
        let at = view.position + v3(cries.range(-1500, 1500), cries.range(150, 600), cries.range(-1500, 1500))
        sound.call("cry", at: at, volume: 0.5, near: 60, far: 3000)
    }
}

let host = Host(title: "Mountains - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.run()
