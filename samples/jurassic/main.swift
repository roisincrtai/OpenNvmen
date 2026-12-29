import AppKit
import Foundation
import JurassicCore
import NvmenAudio
import NvmenEffects
import NvmenHost
import NvmenRender
import NvmenSound
import simd

func v2(_ x: Float, _ y: Float) -> nvmen.Vec2 { nvmen.Vec2(x: x, y: y) }
func v3(_ x: Float, _ y: Float, _ z: Float) -> nvmen.Vec3 { nvmen.Vec3(x: x, y: y, z: z) }
func ramp(_ a: Float, _ b: Float, _ x: Float) -> Float {
    let t = min(max((x - a) / (b - a), 0), 1)
    return t * t * (3 - 2 * t)
}

func textures(_ maps: nvmen.render.SurfaceMaps) -> SurfaceTextures {
    var out = SurfaceTextures(albedo: Texture(maps.albedo), normal: Texture(maps.normal), orm: Texture(maps.orm))
    out.tilesPerMetre = 1
    return out
}

var valley = jurassic.Valley(1)
let length = Double(valley.length())
let land = valley.nearLand(), distance = valley.farLand(), voices = valley.voices()
let scene = Scene()

scene.environment.atmosphere.turbidity = 3.4
scene.environment.fog.density = 0.0011
scene.environment.fog.falloff = 0.018
scene.environment.fog.baseHeight = 1
scene.environment.fog.sunScatter = 1.1
scene.environment.clouds.coverage = 0.42
scene.environment.clouds.altitude = 2400
scene.environment.clouds.scale = 1.0 / 2100
scene.environment.clouds.shadow = 0.3
scene.environment.clouds.wind = v2(9, 6)
scene.environment.shadows.size = 4096
scene.environment.tone.exposure = 1.1

var ground = Material()
ground.shading = .Terrain
ground.detail = 1
ground.palette.grass = v3(0.044, 0.066, 0.020)
ground.palette.meadow = v3(0.066, 0.072, 0.028)
ground.palette.rock = v3(0.20, 0.155, 0.12)
ground.palette.sand = v3(0.25, 0.195, 0.135)
ground.palette.snowLine = 1e6
ground.palette.sandHeight = 0.55
ground.palette.waterLevel = 0
ground.palette.rockSlope = 0.74
ground.palette.rockBlend = 0.08
ground.palette.macro = 0.5
ground.palette.macroScale = 60
let sunrise = v3(0, 1, 0)
let began = Date()
for tile in nvmen.render.terrainTiles(land, sunrise, 8) {
    scene.add(tile, material: ground).dressTerrain(rock: .computed(.Rock, seed: 4), ground: .computed(.Earth, seed: 5), shore: .computed(.Sand, seed: 6), snow: .computed(.Snow))
}
var far = ground
far.detail = 0
far.palette.grass = v3(0.038, 0.050, 0.022)
far.palette.meadow = v3(0.050, 0.055, 0.026)
for tile in nvmen.render.terrainTiles(distance, sunrise, 4) { scene.add(tile, material: far).castsShadow = false }

var sea = nvmen.procedural.Sea()
sea.seed = 9
sea.windSpeed = 1.7
sea.windAngle = 1.2
sea.count = 16
sea.fetch = 300
sea.shortest = 0.05
sea.spread = 2
sea.choppiness = 0.4
scene.water.waves = nvmen.procedural.windWaves(sea)
scene.water.displacedWaves = 0
scene.water.level = 0
scene.water.planarReflection = true
scene.water.ripple = 0.42
scene.water.rippleScale = 1.1
scene.water.roughness = 0.03
scene.water.refraction = 0.05
scene.water.shoreFoam = 0.08
scene.water.foam = 0
scene.water.scatter = v3(0.012, 0.016, 0.009)
scene.water.subsurface = v3(0.010, 0.014, 0.007)
scene.water.absorption = v3(0.72, 0.52, 0.60)
var water = Material()
water.shading = .Water
let river = withUnsafePointer(to: land) { nvmen.render.water($0, 0, v2(0, 0), v2(260, 1500), 130, 600, v3(0, 1, 0)) }
scene.add(river, material: water)

struct Stand {
    var kind: jurassic.Plant
    var variants: Int
    var until: [Float]
    var sway: Float
    var cell: Float
}

let stands = [
    Stand(kind: .Conifer, variants: 4, until: [90, 300, 1500], sway: 0.35, cell: 48), Stand(kind: .Sapling, variants: 3, until: [45, 150, 650], sway: 0.16, cell: 32),
    Stand(kind: .TreeFern, variants: 4, until: [34, 110, 520], sway: 0.14, cell: 24), Stand(kind: .Cycad, variants: 3, until: [28, 90, 320], sway: 0.05, cell: 24),
    Stand(kind: .Fern, variants: 4, until: [20, 52, 210], sway: 0.07, cell: 12), Stand(kind: .Horsetail, variants: 3, until: [22, 60, 170], sway: 0.09, cell: 12),
    Stand(kind: .Boulder, variants: 3, until: [30, 90, 420], sway: 0, cell: 32), Stand(kind: .Log, variants: 2, until: [40, 120, 400], sway: 0, cell: 32),
]
var growths: [Int: [Transform]] = [:]
for g in valley.growth() {
    var t = Transform()
    t.position = g.place
    t.rotation = nvmen.Quat.axisAngle(v3(0, 1, 0), g.turn) * nvmen.Quat.axisAngle(v3(1, 0, 0), g.lean)
    t.scale = v3(g.size, g.size, g.size)
    growths[Int(g.kind.rawValue) * 8 + Int(g.variant), default: []].append(t)
}
let bark = textures(jurassic.bark(41))
var planted = 0
for stand in stands {
    for v in 0..<stand.variants {
        let kind = Int(stand.kind.rawValue)
        guard let transforms = growths[kind * 8 + v], !transforms.isEmpty else { continue }
        planted += transforms.count
        let levels = (0..<3).map { (data: jurassic.plant(stand.kind, UInt32(10 * kind + v + 1), Int32($0)), until: stand.until[$0]) }
        let made = scene.instances(levels: levels, transforms: transforms, sway: stand.sway, cellSize: stand.cell)
        if stand.kind == .Fern || stand.kind == .Horsetail { made[1...].forEach { $0.castsShadow = false } }
        made[2].castsShadow = stand.kind == .Conifer
        let wood = jurassic.wood(stand.kind, UInt32(10 * kind + v + 1))
        if wood.vertexCount() > 0 {
            let share = wood.bounds.upper.y / levels[0].data.bounds.upper.y
            scene.instances(levels: [(data: wood, until: stand.until[0])], transforms: transforms, sway: stand.sway * share * share, cellSize: stand.cell)[0].textures = bark
        }
    }
}

func hide(_ metres: Float, _ scales: Int32, _ relief: Float, _ gloss: Float, _ seed: UInt32) -> SurfaceTextures {
    var recipe = jurassic.SkinRecipe()
    recipe.metres = metres
    recipe.scales = scales
    recipe.relief = relief
    recipe.gloss = gloss
    recipe.seed = seed
    return textures(jurassic.hide(recipe))
}

let keratin = textures(jurassic.keratin(23))
let hides = [hide(0.42, 54, 0.0021, 0.34, 3), hide(0.75, 40, 0.005, 0.22, 5), hide(0.42, 40, 0.003, 0.26, 7), hide(0.22, 34, 0.0014, 0.38, 9)]
var bodies: [(soft: Mesh, hard: Mesh, level: Int32)] = []
for k in 0..<valley.actors() {
    let soft = scene.add(MeshData()), hard = scene.add(MeshData())
    soft.textures = hides[Int(valley.kindOf(k).rawValue)]
    hard.textures = keratin
    bodies.append((soft, hard, -1))
}

let bloom = Bloom()
bloom.strength = 0.09
bloom.threshold = 1.3
scene.features.append(bloom)
let lettering = Caption()
scene.features.append(lettering)
let cast: [(at: Double, until: Double, name: String, about: String)] = [
    (18.5, 27, "BRACHIOSAURUS", "22 metres long, 38 tonnes. It browsed where nothing else could reach."),
    (59.5, 69, "STEGOSAURUS", "Seventeen plates along its back, four spikes on its tail."),
    (83, 92, "DRYOSAURUS", "A quick browser that lived in herds and trusted its legs."),
    (105.5, 114, "ALLOSAURUS", "Eight and a half metres. The hunter of the Morrison plains."),
]
do {
    let warm = NSColor(srgbRed: 1, green: 0.95, blue: 0.86, alpha: 1), soft = NSColor(srgbRed: 0.95, green: 0.9, blue: 0.82, alpha: 1)
    lettering.add("title", text: "JURASSIC", font: NSFont.systemFont(ofSize: 118, weight: .ultraLight), colour: warm, centre: SIMD2(0, 0.22), tracking: 60)
    lettering.add("when", text: "150 million years ago, at sunrise", font: NSFont.systemFont(ofSize: 34, weight: .light), colour: soft, centre: SIMD2(0, 0.12), tracking: 5)
    for (k, card) in cast.enumerated() {
        lettering.add("name\(k)", text: card.name, font: NSFont.systemFont(ofSize: 56, weight: .light), colour: warm, centre: SIMD2(0, -0.345), tracking: 18)
        lettering.add("about\(k)", text: card.about, font: NSFont.systemFont(ofSize: 27, weight: .regular), colour: soft, centre: SIMD2(0, -0.4), tracking: 1.5)
    }
}

var rig = Camera()
rig.nearPlane = 0.12
rig.farPlane = 30000
var drawn = 0

func arrange(_ time: Double) {
    let t = Float(time)
    valley.pose(t)
    let eye = valley.eye(t)
    rig.position = eye.place
    rig.target = eye.target
    rig.verticalFov = eye.lens
    let forward = nvmen.normalize(eye.target - eye.place), side = nvmen.normalize(nvmen.cross(forward, v3(0, 1, 0)))
    rig.up = nvmen.cross(side, forward) * cos(eye.roll) + side * sin(eye.roll)
    let high = max(eye.place.y - 3, 0)
    scene.environment.shadows.radius = 70 + high * 5
    scene.environment.shadows.depth = 900 + high * 12
    scene.environment.shadows.normalOffset = 0.10 + high * 0.02
    scene.environment.shadows.bias = 0.0004
    let day = ramp(0, 206, t)
    scene.environment.sun = Sun(azimuth: 0.62 - 0.12 * day, elevation: 0.10 + 0.27 * day)
    scene.environment.tone.exposure = (2.5 - 0.75 * day) * ramp(0, 3.5, t) * (1 - ramp(200.5, 205.6, t))
    scene.environment.fog.density = 0.0016 - 0.0008 * day
    drawn = 0
    for k in bodies.indices {
        let kind = Int(valley.kindOf(Int32(k)).rawValue), middle = valley.middle(Int32(k)), away = middle - eye.place
        let size: Float = [8.5, 22, 7, 4.4][kind], reach = nvmen.length(away), depth = nvmen.dot(away, forward)
        let shown = depth > -size * 2.2 && reach < 60 * size + 200
        bodies[k].soft.visible = shown
        bodies[k].hard.visible = shown && reach < 14 * size
        guard shown else { continue }
        drawn += 1
        let level: Int32 = reach < 2.1 * size + 4 ? 0 : reach < 8 * size ? 1 : 2
        bodies[k].soft.replace(valley.soft(Int32(k), level))
        if bodies[k].hard.visible { bodies[k].hard.replace(valley.hard(Int32(k), level)) }
        bodies[k].level = level
    }
}

let sound = Soundtrack(master: 0.72, voices: 160, delayLines: 96, maxDelay: 1.5)
sound.engine.addRoom(0, 20, 0, 900, 900, 90, 2.8, 0.28, 24, 18, 34, 0.68)
sound.engine.setBusReverbSend(std.string("effects"), 0.12)
sound.engine.setBusReverbSend(std.string("music"), 0.32)
var output = Output.current()
sound.engine.setBinaural(output.headphones)
let rate = sound.rate
sound.endless("katydids", takes: 3, volume: 0.10, fade: 4) { jurassic.katydids(rate, 11, $0) }
sound.endless("breeze", volume: 0.20) { nvmen.audio.wind(rate, 14, 0.25, $0) }
sound.endless("river", volume: 0.34, bus: "effects", at: v3(0, 0, 0), near: 9, far: 260) { nvmen.audio.lapping(rate, 11, $0) }
sound.variants("boom", count: 5, voices: 3) { jurassic.boom(rate, 1, $0) }
sound.variants("roar", count: 3, voices: 2) { jurassic.roar(rate, $0) }
sound.variants("growl", count: 4, voices: 2) { jurassic.growl(rate, $0) }
sound.variants("honk", count: 7, voices: 4) { jurassic.honk(rate, $0) }
sound.variants("grunt", count: 5, voices: 2) { jurassic.grunt(rate, $0) }
for (name, tonnes) in [("tread0", Float(2)), ("tread1", 38), ("tread2", 3.5), ("tread3", 0.09)] {
    sound.variants(name, count: 8, voices: name == "tread3" ? 8 : 4) { jurassic.tread(rate, tonnes, $0) }
}

var orchestra = jurassic.players(3, 0)
var seated = false
func seat() {
    guard !seated, orchestra.ready() else { return }
    seated = true
    let at = sound.engine.now() + Int64(rate / 20)
    for k in 0..<orchestra.tracks() {
        let chair = orchestra.seatOf(k)
        _ = sound.engine.seat(orchestra.player(k), std.string("music"), chair.level, chair.x, chair.y, chair.z, chair.near, 400, at)
    }
}

var heard = -1.0
var listened = Date()
var steps = 0
var calls = 0
func voice(_ time: Double) {
    defer { heard = time }
    sound.move("river", to: v3(jurassic.riverAt(rig.position.z), 0.2, rig.position.z + 4))
    guard time > heard, time - heard < 0.5 else { return }
    for step in valley.treads(Float(heard), Float(time)) {
        let away = nvmen.length(step.place - rig.position), kind = Int(step.kind), loud: Float = [0.5, 1.0, 0.55, 0.22][kind]
        guard away < (kind == 1 ? 160 : 70) else { continue }
        steps += 1
        let small: Float = kind == 1 && step.weight < 10 ? 0.5 : 1
        sound.call("tread\(kind)", at: step.place, volume: loud * small * min(0.7 + step.speed * 0.08, 1.3), near: kind == 1 ? 8 : 3, far: kind == 1 ? 260 : 110, pitch: (kind == 1 ? 0.88 : 0.94) / small.squareRoot()...1.08 / small.squareRoot())
    }
    for call in voices where Double(call.time) > heard && Double(call.time) <= time {
        calls += 1
        let mouth = valley.mouth(call.actor), size = valley.sizeOf(call.actor)
        let tune = 1 / max(size, 0.4).squareRoot()
        switch call.call {
        case .Boom: sound.call("boom", at: mouth, volume: 1.0 * call.power, near: 16, far: 1200, pitch: tune * 0.95...tune * 1.05)
        case .Roar: sound.call("roar", at: mouth, volume: 1.0 * call.power, near: 11, far: 1200, pitch: tune * 0.96...tune * 1.04)
        case .Growl: sound.call("growl", at: mouth, volume: 0.75 * call.power, near: 7, far: 400, pitch: tune * 0.95...tune * 1.05)
        case .Honk: sound.call("honk", at: mouth, volume: 0.42 * call.power, near: 7, far: 500, pitch: tune * 0.92...tune * 1.1)
        case .Grunt: sound.call("grunt", at: mouth, volume: 0.6 * call.power, near: 6, far: 400, pitch: tune * 0.94...tune * 1.06)
        default: break
        }
    }
}

var card = -1
var titled = false
scene.paused = true
let opening = Date()
var begun = false
scene.update = { scene in
    if !begun, Date().timeIntervalSince(opening) > 0.5 {
        begun = true
        if scene.time < 0.01 { scene.paused = false }
    }
    if scene.time >= length { scene.time = 0 }
    let time = min(max(scene.time, 0), length - 0.001)
    arrange(time)
    voice(time)
    seat()
    orchestra.follow(time, !scene.paused)
    if !titled, time > 3.4, time < 6 {
        titled = true
        lettering.show("title", for: 8)
        lettering.show("when", for: 8)
    }
    if time < 3 || time > 16 {
        if titled, time > 16 || time < 3 { titled = time > 16 }
    }
    let now = cast.firstIndex { time > $0.at && time < $0.until } ?? -1
    if now != card {
        lettering.hideAll()
        card = now
        if now >= 0 {
            lettering.show("name\(now)", for: cast[now].until - time)
            lettering.show("about\(now)", for: cast[now].until - time)
        }
    }
    lettering.exposure = max(scene.environment.tone.exposure, 0.0001)
    if Date().timeIntervalSince(listened) > 2 {
        listened = Date()
        let found = Output.current()
        if found != output {
            output = found
            sound.engine.setBinaural(found.headphones)
        }
    }
}
scene.cameraRig = { _ in rig }
arrange(0)
sound.follow(scene)

let readiness = Date().timeIntervalSince(began)
let host = Host(title: "Jurassic - Open Nvmen", scene: scene)
sound.attach(to: host)
host.handle("valley") { arguments in
    if arguments.count == 2, arguments[0] == "at", let to = Double(arguments[1]) {
        scene.time = min(max(to, 0), length - 0.01)
        arrange(scene.time)
        lettering.hideAll()
        card = -1
    } else if !arguments.isEmpty {
        return failure("usage: valley [at SECONDS]")
    }
    let eye = valley.eye(Float(min(scene.time, length - 0.001)))
    return success([("time", String(format: "%.2f", scene.time)), ("length", String(format: "%.2f", length)), ("shot", "\(eye.shot)"), ("shots", "\(valley.shots())"), ("animals", "\(bodies.count)"), ("ready", String(format: "%.2f", readiness)),
                    ("drawn", "\(drawn)"), ("plants", "\(planted)"), ("steps", "\(steps)"), ("calls", "\(calls)"), ("players", "\(seated ? orchestra.tracks() : 0)"), ("song", String(format: "%.2f", orchestra.position())), ("late", "\(orchestra.late())")])
}
let viewer = Viewer(scene, host: host)
host.run()
