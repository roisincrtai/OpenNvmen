import AppKit
import Foundation
import simd
import NvmenAudio
import NvmenEffects
import NvmenHost
import NvmenNavigation
import NvmenRender
import NvmenSound
import StarfarerCore

let voyage = Voyage(bar: starfarer.kBar, sectionBars: Double(starfarer.kSectionBars))
let ending = 5.0

func placed(_ position: Point, _ rotation: nvmen.Quat = nvmen.Quat(), _ scale: Float = 1) -> Transform {
    var t = Transform()
    t.position = v3(position)
    t.rotation = rotation
    t.scale = v3(scale, scale, scale)
    return t
}

func textures(_ maps: nvmen.render.SurfaceMaps) -> SurfaceTextures {
    var out = SurfaceTextures(albedo: Texture(maps.albedo), normal: Texture(maps.normal), orm: Texture(maps.orm), emissive: maps.emissive.empty() ? nil : Texture(maps.emissive))
    out.tilesPerMetre = 1
    return out
}

let craft = starfarer.craft()
var hullTextures = SurfaceTextures(), ringTextures = SurfaceTextures()
let stoneKinds: [starfarer.Stone] = [.Rock, .Ice, .Salt, .Cobalt, .Violet, .Iron]
var stoneTextures = Array(repeating: SurfaceTextures(), count: stoneKinds.count)
var shapes: [[nvmen.render.MeshData]] = Array(repeating: [], count: 7)
let making = DispatchGroup(), guarding = NSLock()
func make(_ work: @escaping () -> Void) { DispatchQueue.global(qos: .userInitiated).async(group: making, execute: work) }
make {
    let made = textures(starfarer.plates(starfarer.PlateRecipe()))
    guarding.withLock { hullTextures = made }
}
make {
    var recipe = starfarer.PlateRecipe()
    recipe.seed = 5
    recipe.size = 1024
    recipe.metres = 16
    recipe.paint = v3(0.5, 0.52, 0.55)
    recipe.windows = 0
    recipe.wear = 0.7
    let made = textures(starfarer.plates(recipe))
    guarding.withLock { ringTextures = made }
}
for (k, kind) in stoneKinds.enumerated() {
    make {
        let made = textures(starfarer.regolith(1024, UInt32(k * 5 + 3), kind))
        guarding.withLock { stoneTextures[k] = made }
    }
}
for k in 0..<shapes.count {
    make {
        let levels = [Int32(6), 5, 3, 2].map { starfarer.asteroid(UInt32(k * 7 + 3), $0) }
        guarding.withLock { shapes[k] = levels }
    }
}
making.wait()

let scene = Scene()
scene.environment.clouds.coverage = 0
scene.environment.fog.density = 0
scene.environment.atmosphere.turbidity = 0.4
scene.environment.atmosphere.discBrightness = 0
scene.environment.atmosphere.glow = 0
scene.environment.shadows.enabled = true
scene.environment.shadows.radius = 700
scene.environment.shadows.depth = 5000
scene.environment.shadows.normalOffset = 2
scene.rendering.cascades.distance = 1500
scene.rendering.cascades.split = 0.4
scene.rendering.cascades.everyFrame = true
scene.environment.shadows.size = 4096
scene.rendering.post.occlusion.enabled = true
scene.rendering.post.occlusion.radius = 2.4
scene.rendering.post.occlusion.strength = 0.9
scene.rendering.post.motionBlur.enabled = true
scene.rendering.post.motionBlur.shutter = 0.45
scene.camera.nearPlane = 1
scene.camera.farPlane = 120000

let sunlight = simd_normalize(Point(0.74, 0.43, -0.52))
func shine(from way: Point) { scene.environment.sun = Sun(azimuth: atan2(way.x, way.z), elevation: asin(min(max(way.y, -1), 1))) }
shine(from: sunlight)

var hullLook = Material()
hullLook.surface.emissiveIntensity = 5
hullLook.surface.normalScale = 1.1
var ringLook = Material()
ringLook.surface.normalScale = 1.2
var glassLook = Material()
glassLook.surface.clearCoat = 1

let hull = scene.add(craft.hull, material: hullLook)
hull.textures = hullTextures
let ring = scene.add(craft.ring, material: ringLook)
ring.textures = ringTextures
func unseen() -> Mesh {
    let mesh = scene.add(nvmen.render.sphere(1, 72, 48, v3(Point(0.3, 0.3, 0.3)), 0.95))
    mesh.onlyReflected = true
    return mesh
}
let likeness = [unseen(), unseen(), unseen()]
var mirroredPlace = -1
func reflect(_ bodies: [HeavenlyBody], _ place: Int) {
    for (k, mesh) in likeness.enumerated() {
        guard k < bodies.count else {
            mesh.visible = false
            continue
        }
        let body = bodies[k]
        if place != mirroredPlace {
            let sun = [.star, .galaxy, .cluster, .hole].contains(body.kind)
            let paint = sun ? body.colour : body.kind == .ocean ? Point(0.16, 0.24, 0.36) : (body.colour + body.second) * 0.5
            mesh.replace(nvmen.render.sphere(1, sun ? 24 : 72, sun ? 16 : 48, v3(paint), 0.95))
            mesh.material.surface.emissive = v3(paint)
            mesh.material.surface.emissiveIntensity = body.kind == .star ? 9 : body.kind == .hole ? 5 : sun ? 1.6 : 0
        }
        mesh.visible = true
        let flat = body.kind == .galaxy || body.kind == .hole, tip = simd_quatf(from: Point(0, 1, 0), to: simd_normalize(body.axis))
        var turned = nvmen.Quat()
        if flat { turned = nvmen.Quat(x: tip.imag.x, y: tip.imag.y, z: tip.imag.z, w: tip.real) }
        mesh.transform = placed(body.position, turned, body.radius * (body.kind == .galaxy ? 0.55 : body.kind == .hole ? 5 : body.kind == .cluster ? 0.35 : 1))
        if flat { mesh.transform.scale.y *= 0.04 }
    }
    mirroredPlace = place
}
var bounce = false
var rays = !CommandLine.arguments.contains("opengl")

let ship = [hull, ring, scene.add(craft.frame), scene.add(craft.fittings), scene.add(craft.nozzles), scene.add(craft.glass, material: glassLook)]

struct Rock {
    var place: Point
    var size: Float
    var belt: Int
    var turn: nvmen.Quat
    var shape: Int
    var skin: Int
}

let sections = Double(starfarer.kSectionBars) * starfarer.kBar
struct Belt {
    var place: Int
    var from: Float
    var to: Float
    var begins: Double
    var ends: Double
    var count: Int
    var flat: Float
    var ice: Bool
    var salt: Int
}

let belts: [Belt] = places.indices.filter { places[$0].field != nil }.enumerated().map { k, place in
    let plan = places[place].field!, first = Double(place * 2) * sections
    return Belt(place: place, from: voyage.starts[place * 2] - 5000, to: voyage.end(place) + 2600, begins: first, ends: first + sections * 2 - 0.01, count: plan.count, flat: plan.flat, ice: plan.ice, salt: k * 40000)
}

func belt(_ b: Belt) -> [Rock] {
    let beltFrom = b.from, beltTo = b.to
    var rocks: [Rock] = []
    var cells: [Int64: [SIMD4<Float>]] = [:]
    var eyes: [Point] = []
    for time in stride(from: b.begins, to: b.ends, by: 0.025) {
        let eye = voyage.view(time).eye
        if let last = eyes.last, simd_length(last - eye) < 8 { continue }
        eyes.append(eye)
        let key = Int64(floor(-eye.z / 400))
        cells[key, default: []].append(SIMD4(eye, 0))
    }
    for k in b.salt..<b.salt + b.count {
        let along = beltFrom + (beltTo - beltFrom) * chance(k, 1), middle = Voyage.route(along)
        let angle = 2 * Float.pi * chance(k, 2), away = 70 + 5200 * pow(chance(k, 3), 2.1)
        let flat = b.flat
        let place = middle + Point(cos(angle) * away, sin(angle) * away * flat, 0)
        let pick = chance(k, 4)
        var size = 3 + 26 * pow(chance(k, 5), 4)
        if pick > 0.93 { size = 30 + 90 * pow(chance(k, 6), 2) }
        if pick > 0.993 { size = 130 + 260 * chance(k, 6) }
        let edge = min((along - beltFrom) / 4200, (beltTo - along) / 2600)
        guard chance(k, 7) < clamped(edge) + 0.02 else { continue }
        var gap = Float.infinity
        for step in -3...3 {
            let on = Voyage.route(along + Float(step) * (size + 40) * 0.5)
            gap = min(gap, simd_length(place - on))
        }
        guard gap > size * 1.5 + 66 else { continue }
        let key = Int64(floor(-place.z / 400)), reach = Int64(size * 1.6 / 400) + 1
        var clear = true
        for c in key - reach...key + reach where clear {
            for eye in cells[c] ?? [] where simd_length(Point(eye.x, eye.y, eye.z) - place) < size * 1.55 + 12 {
                clear = false
                break
            }
        }
        guard clear else { continue }
        let axis = simd_normalize(Point(chance(k, 8) - 0.5, chance(k, 9) - 0.5, chance(k, 10) - 0.5) + Point(0.001, 0, 0))
        let hero = gap < 330 + size && size > 9, rare = chance(k, 13) < (hero ? 0.55 : 0.30), skin = rare ? 2 + Int(chance(k, 14) * 3.999) : b.ice ? 1 : 0
        let shape = Int(chance(k, 12) * 6.999)
        rocks.append(Rock(place: place, size: size, belt: b.place, turn: nvmen.Quat.axisAngle(v3(axis), chance(k, 11) * 6.283), shape: rare && !hero ? (skin + shape % 2 * 3) % 7 : shape, skin: skin))
    }
    return rocks
}

var fields: [[Rock]] = Array(repeating: [], count: belts.count)
DispatchQueue.concurrentPerform(iterations: belts.count) { k in
    let made = belt(belts[k])
    guarding.withLock { fields[k] = made }
}
let rocks = fields.flatMap { $0 }
var layers: [(place: Int, mesh: Mesh)] = []
var tumbling: [(rock: Rock, mesh: Mesh, axis: nvmen.Vec3, rate: Float)] = []
var stoneLook = Material()
stoneLook.surface.normalScale = 1.3
var glossyLook = stoneLook
glossyLook.surface.clearCoat = 1
glossyLook.surface.clearCoatRoughness = 0.16
func look(_ skin: Int) -> Material { skin == 3 || skin == 4 ? glossyLook : stoneLook }

for (rocks, belt) in zip(fields, belts) {
    var dressed = 0
    var groups: [Int: [[Transform]]] = [:]
    for (k, rock) in rocks.enumerated() {
        var gap = Float.infinity
        for step in -2...2 { gap = min(gap, simd_length(rock.place - Voyage.route(-rock.place.z + Float(step) * 60))) }
        if gap < 330 + rock.size, rock.size > 9, dressed < 70 {
            dressed += 1
            let axis = simd_normalize(Point(chance(k, 21) - 0.5, chance(k, 22) - 0.5, chance(k, 23) - 0.5) + Point(0.001, 0, 0))
            let mesh = scene.add(shapes[rock.shape][rock.size > 60 ? 0 : 1], material: look(rock.skin))
            mesh.textures = stoneTextures[rock.skin]
            tumbling.append((rock, mesh, v3(axis), (0.05 + 0.3 * chance(k, 24)) * min(26 / rock.size, 1)))
            continue
        }
        groups[rock.skin * 10 + rock.shape, default: [[], [], []]][rock.size > 120 ? 2 : rock.size > 28 ? 1 : 0].append(placed(rock.place, rock.turn, rock.size))
    }
    for (key, sizes) in groups.sorted(by: { $0.key < $1.key }) {
        let shape = key % 10, skin = key / 10
        for (k, list) in sizes.enumerated() where !list.isEmpty {
            let untils: [Float] = k == 0 ? [160, 700, 9000] : k == 1 ? [500, 2600, 26000] : [2600, 9000, 60000]
            let first = k == 0 ? 1 : 0
            let levels = (0..<3).map { (data: shapes[shape][min(first + $0, 3)], until: untils[$0]) }
            for mesh in scene.instances(levels: levels, transforms: list, material: look(skin), cellSize: k == 2 ? 4000 : skin > 1 ? 2600 : 900) {
                mesh.textures = stoneTextures[skin]
                layers.append((belt.place, mesh))
            }
        }
    }
}

let space = DeepSpace()
space.light = sunlight
space.lightColour = SIMD3(1.0, 0.9, 0.78)
space.seed = 3.7
space.motes = 1400
space.moteBox = 320
space.moteSize = 0.045
let drives = Thrusters()
let bloom = Bloom(threshold: 1.5, strength: 0.42, radius: 3)
let lettering = Caption()
scene.features.append(space)
scene.features.append(drives)
scene.features.append(bloom)
scene.features.append(lettering)

do {
    let warm = NSColor(srgbRed: 1, green: 0.965, blue: 0.92, alpha: 1), cool = NSColor(srgbRed: 0.86, green: 0.92, blue: 1, alpha: 1)
    let title = NSFont.systemFont(ofSize: 118, weight: .ultraLight), names = NSFont.systemFont(ofSize: 58, weight: .light), kinds = NSFont.systemFont(ofSize: 26, weight: .regular)
    lettering.add("title", text: "STARFARER", font: title, colour: warm, centre: SIMD2(0, 0.31), tracking: 64)
    for (k, place) in places.enumerated() {
        lettering.add("name\(k)", text: place.name, font: names, colour: warm, centre: SIMD2(0, -0.345), tracking: 20)
        lettering.add("kind\(k)", text: place.kin, font: kinds, colour: cool, centre: SIMD2(0, -0.4), tracking: 4)
    }
    for (k, entry) in journal.enumerated() {
        lettering.add("log\(k)", text: entry.text, font: NSFont.monospacedDigitSystemFont(ofSize: 24, weight: .regular), colour: NSColor(srgbRed: 1, green: 0.86, blue: 0.66, alpha: 1), centre: SIMD2(0, -0.448), tracking: 2.5)
    }
}

struct Strike {
    var time: Double
    var offset: Point
    var power: Float
}

let strikes: [Strike] = acts.indices.filter { acts[$0].storm > 0 }.flatMap { section in
    (0..<15).map { n in
        let k = section * 100 + n, time = sections * Double(section) + 1.2 + (sections - 1.5) * (Double(n) + 0.7 * Double(chance(k, 41))) / 15
        let side: Float = chance(k, 42) < 0.5 ? -1 : 1
        return Strike(time: time, offset: Point(side * (900 + 1700 * chance(k, 43)), -500 + 1500 * chance(k, 44), -(700 + 2600 * chance(k, 45))), power: 0.8 + 1.6 * chance(k, 46))
    }
}

func flash(_ time: Double) -> SIMD4<Float> {
    var out = SIMD4<Float>(0, 0, 0, 0)
    for strike in strikes {
        let t = Float(time - strike.time)
        guard t >= 0, t < 1.6 else { continue }
        let beat = exp(-t * 9) + 0.8 * exp(-abs(t - 0.13) * 34) + 0.5 * exp(-abs(t - 0.31) * 22) + 0.18 * exp(-t * 3)
        let power = beat * strike.power * 2.2
        if power > out.w {
            let ship = voyage.frame(strike.time), p = ship.place + ship.right * strike.offset.x + ship.up * strike.offset.y - ship.forward * strike.offset.z
            out = SIMD4(p, power)
        }
    }
    return out
}

let driveColour = SIMD3<Float>(0.32, 0.6, 1.0)
var rig = scene.camera
var showing = voyage.view(0)
var dark: Float = 1

func arrange(_ time: Double) {
    let act = acts[voyage.act(time)], rail = voyage.frame(time), t = Float(time), bank = voyage.bank(time)
    let frame = (place: rail.place, forward: rail.forward, right: rail.right * cos(bank) - rail.up * sin(bank), up: rail.up * cos(bank) + rail.right * sin(bank))
    let view = voyage.view(min(time, voyage.length - 0.001))
    showing = view
    let turn = nvmen.navigation.orientation(v3(frame.forward), v3(frame.up))
    for part in ship { part.transform = placed(frame.place, turn) }
    func world(_ p: Point) -> Point { frame.place + frame.right * p.x + frame.up * p.y - frame.forward * p.z }
    var burst = act.storm > 0 ? flash(time) : SIMD4(0, 0, 0, 0)
    let near = simd_length(Point(burst.x, burst.y, burst.z) - frame.place)
    let lift = burst.w / (1 + near * near / 6e6)
    burst.w *= 1
    space.flash = burst
    space.coverage = act.coverage
    space.floor = act.floor
    space.thickness = act.thickness
    space.density = act.density
    space.brightness = act.glow
    space.inner = act.inner
    space.outer = act.outer
    space.dust = act.dust
    space.stars = act.stars
    space.disc = act.storm > 0 ? 0.35 : act.disc
    space.seed = act.seed
    space.bandStrength = act.band
    space.steps = act.empty ? 4 : 54
    let sunward = act.sunward ?? sunlight
    space.light = sunward
    space.lightColour = act.sunColour
    shine(from: sunward)
    let spot = voyage.index_(time), within = voyage.within(time)
    space.bodies = places[spot].bodies.map { $0.seen(from: frame.place, within, t) }.sorted { simd_length($0.position - view.eye) - $0.radius > simd_length($1.position - view.eye) - $1.radius }
    reflect(places[spot].bodies.map { $0.seen(from: frame.place, within, t) }, spot)
    space.clearing = act.storm > 0 ? 3200 : 0
    let velocity = frame.forward * act.speed
    let earlier = voyage.view(max(time - 0.02, 0))
    let sweep = earlier.cut == view.cut && time > 0.03 ? (view.eye - earlier.eye) / 0.02 : velocity, pace = simd_length(sweep)
    space.travel = sweep * (0.011 * min(1, 1600 / max(pace, 1)))
    space.moteBrightness = act.storm > 0 ? 0.5 : 1.1
    let vista = frame.place + frame.forward * 21000
    space.glowing = [
        NebulaStar(position: vista + Point(-7000, -1800, 0), radius: 2100, colour: SIMD3(1.0, 0.72, 0.52) * 2.2),
        NebulaStar(position: vista + Point(5200, -2400, -9000), radius: 2600, colour: SIMD3(0.55, 0.74, 1.0) * 2.0),
        NebulaStar(position: frame.place + Point(-9000, -2000, 2500), radius: 1900, colour: SIMD3(1.0, 0.6, 0.7) * 1.6),
        NebulaStar(position: frame.place + Point(8200, -2600, 6000), radius: 2000, colour: SIMD3(0.6, 0.85, 1.0) * 1.4),
    ]
    if let lamps = act.lamps { for k in space.glowing.indices { space.glowing[k].colour = lamps[k % lamps.count] } }
    scene.environment.atmosphere.tint = v3(act.fill)
    scene.environment.atmosphere.sunIntensity = act.sun
    scene.environment.atmosphere.brightness = (0.18 + 0.16 * min(lift, 1)) * 7 / act.sun
    scene.environment.tone.ambient = 1.2

    let engine = voyage.engine(time), throttle = engine.power
    var plumes: [Thruster] = [], lights: [SceneLight] = [], embers: [Beacon] = []
    for k in 0..<Int32(starfarer.kNozzles) {
        let at = world(point(starfarer.nozzleAt(k)) + Point(0, 0, -0.2)), radius = starfarer.nozzleRadius(k), big = k == 0
        plumes.append(Thruster(position: at, direction: -frame.forward, radius: radius * 0.92, length: radius * (big ? 26 : 21) * (0.9 + 0.22 * throttle), colour: driveColour * (big ? 6 : 5), power: throttle, start: engine.start, reach: engine.reach))
        if k < 5 {
            plumes.append(Thruster(position: at - frame.forward * (radius * 5), direction: -frame.forward, radius: radius * 0.8, length: radius * (big ? 150 : 120), colour: Point(0.30, 0.44, 0.86) * (big ? 0.62 : 0.4), power: throttle, start: engine.start, reach: min(engine.reach * 0.3 + max(engine.since - 0.3, 0) * 0.5, 1), trail: true))
        }
        if engine.ember > 0.01 { embers.append(Beacon(position: at + frame.forward * (radius * 0.5), size: radius * 1.5, colour: Point(1.0, 0.24, 0.05) * (0.8 * engine.ember))) }
        if engine.flash > 0.01 {
            let spread = 1 - engine.flash
            embers.append(Beacon(position: at - frame.forward * (radius * (1 + 7 * spread)), size: radius * (5 + 22 * spread), colour: (driveColour * 0.45 + Point(1, 1, 1) * 0.55) * (11 * engine.flash * engine.flash)))
        }
    }
    drives.plumes = plumes
    let away = simd_length(frame.place - view.eye), traced = rays && away < 1000
    scene.tracing.reflections = traced
    scene.rendering.cascades.distance = min(pow(1.35, (log(away + 420) / log(1.35)).rounded(.up)), 6000)
    scene.tracing.gi = traced && bounce
    let gleam = clamped((away - 700) / 2500) * min(throttle, 1.6)
    drives.beacons = embers
    if gleam > 0 {
        let beam = Beacon(position: world(Point(0, 0, view.eye.z > frame.place.z ? 126 : -126)), size: max(3, away * 0.0042), colour: driveColour * (5 * gleam) + Point(3, 3, 3) * gleam)
        drives.beacons.append(beam)
    }
    lights.append(.point(v3(world(Point(0, 0, 128))), colour: v3(0.36, 0.62, 1), intensity: 26000 * throttle + 90000 * engine.flash, range: 700, shadows: false))
    let beat = Float(time.truncatingRemainder(dividingBy: 1.5)), strobe = exp(-pow((beat - 0.06) / 0.035, 2)) + exp(-pow((beat - 0.24) / 0.035, 2))
    let slow = Float((time + 0.75).truncatingRemainder(dividingBy: 1.5)), pulse = exp(-pow((slow - 0.2) / 0.13, 2)), glowing = max(1, away * 0.011)
    drives.beacons += (0..<starfarer.kLamps).map { k in
        let place = world(point(starfarer.lampAt(k))), colour = point(starfarer.lampColour(k))
        if k < 2 { return Beacon(position: place, size: max(3 + 9 * strobe, glowing * 1.3), colour: colour * (2 + 26 * strobe)) }
        if k < 6 { return Beacon(position: place, size: max(3 + 7 * pulse, glowing), colour: colour * (2.5 + 14 * pulse)) }
        return Beacon(position: place, size: 2.8, colour: colour * 6)
    }
    if strobe > 0.02 {
        for k in Int32(0)..<2 { lights.append(.point(v3(world(point(starfarer.lampAt(k)) * Point(1, 1.9, 1))), colour: v3(1, 0.96, 0.88), intensity: 5200 * strobe, range: 130, shadows: false)) }
    }
    if burst.w > 0.05 {
        let toward = simd_normalize(Point(burst.x, burst.y, burst.z) - frame.place)
        lights.append(.point(v3(frame.place + toward * 420), colour: v3(0.66, 0.76, 1), intensity: 260000 * min(lift, 1.5), range: 2400, shadows: false))
    }
    scene.lights = lights
    for layer in layers { layer.mesh.visible = layer.place == spot }
    for (k, item) in tumbling.enumerated() {
        let far = simd_length(item.rock.place - view.eye)
        item.mesh.visible = item.rock.belt == spot && far < 9000
        guard item.mesh.visible else { continue }
        tumbling[k].mesh.transform = placed(item.rock.place, nvmen.Quat.axisAngle(item.axis, t * item.rate) * item.rock.turn, item.rock.size)
    }
    let rise = eased(t / 3.2), left = Float(voyage.length - time)
    let since = Float(time - Double(spot) * sections * 2), until = Float(Double(spot + 1) * sections * 2 - time)
    let seam = (spot == 0 ? 1 : eased(since / 0.7)) * (spot == places.count - 1 ? 1 : eased(until / 0.55))
    dark = rise * eased((left + 0.4) / 5) * seam
    if until < 2.4, spot < places.count - 1 {
        space.travel += velocity * (0.16 * eased(1 - until / 2.4))
        space.moteBrightness *= 1 + 3 * eased(1 - until / 2.4)
    }
    scene.environment.tone.exposure = act.exposure * max(dark, 0.0001)
    lettering.exposure = act.exposure * max(dark, 0.0001)
    rig.position = v3(view.eye)
    rig.target = v3(view.target)
    rig.up = v3(view.up)
    rig.verticalFov = view.lens
}

let sound = Soundtrack(master: 0.72, voices: 160, delayLines: 96, maxDelay: 1.5)
let hall = starfarer.Hall()
sound.engine.addRoom(hall.x, hall.y, hall.z, hall.inner, hall.outer, hall.size, hall.decay, hall.wet, hall.halfX, hall.halfY, hall.halfZ, hall.reflectivity)
sound.engine.shapeRoom(hall.damping, hall.preDelay, hall.diffusion, hall.drift, hall.lowCut)
sound.engine.setBusReverbSend(std.string("music"), hall.send)
sound.engine.setBusCompressor(std.string("music"), hall.threshold, hall.ratio, hall.attack, hall.release, hall.makeup)
sound.engine.setBusLimiter(std.string("master"), hall.ceiling)
var output = Output.current()
func fit(_ output: Output) {
    sound.engine.setBinaural(output.headphones)
    sound.engine.setSpeakers(output.builtIn ? 13 : 0)
}
fit(output)
var orchestra = starfarer.Orchestra(3, 0)
var seated = false
var chairs: [UInt32] = []
func seat() {
    guard !seated, orchestra.ready() else { return }
    let at = sound.engine.now() + 4800
    for k in 0..<orchestra.tracks() {
        let chair = orchestra.seatOf(k)
        chairs.append(sound.engine.seat(orchestra.player(k), std.string("music"), chair.level, chair.x, chair.y, chair.z, chair.near, 400, at))
    }
    seated = true
}
var listened = Date()
let motion = starfarer.Motion()
var engines: [[UInt32]] = [[], []], stones: [UInt32] = []
do {
    let at = sound.engine.now() + 2400, bus = std.string("effects")
    for set in 0..<2 {
        for k in 0..<Int32(starfarer.kDrives) {
            let hull = k == Int32(starfarer.kDrives) - 1
            engines[set].append(sound.engine.seat(motion.drive(Int32(set), k), bus, 0, 0, 0, -100, hull ? 2.4 : k == 0 ? 5 : 3, 4000, at, false))
        }
    }
    for k in 0..<Int32(starfarer.kStones) { stones.append(sound.engine.seat(motion.stone(k), bus, 0, 0, 0, -100, 1.5, 4000, at, false)) }
}

let whooshes: [(time: Double, rock: Point, size: Float, cut: Int)] = {
    var out: [(Double, Point, Float, Int)] = []
    let close = rocks.filter { rock in simd_length(rock.place - Voyage.route(-rock.place.z)) < 360 + rock.size * 1.4 }.sorted { $0.place.z > $1.place.z }
    for rock in close.sorted(by: { ($0.belt, -$0.place.z) < ($1.belt, -$1.place.z) }) {
        var best = (gap: Float.infinity, time: 0.0)
        guard let belt = belts.first(where: { $0.place == rock.belt }) else { continue }
        for time in stride(from: belt.begins, to: belt.ends, by: 0.1) {
            guard abs(voyage.travelled(time) + rock.place.z) < 900 else { continue }
            let gap = simd_length(voyage.view(time).eye - rock.place)
            if gap < best.gap { best = (gap, time) }
        }
        guard best.gap < rock.size * 2 + 60, rock.size > 7 else { continue }
        if let last = out.last, abs(last.0 - best.time) < 0.35 { continue }
        out.append((best.time, rock.place, rock.size, voyage.cut(best.time)))
    }
    return out.sorted { $0.0 < $1.0 }
}()

func heardFrom(_ p: Point, _ view: View) -> Point {
    let forward = simd_normalize(view.target - view.eye), right = simd_normalize(simd_cross(forward, view.up)), up = simd_cross(right, forward), d = p - view.eye
    return Point(simd_dot(d, right), simd_dot(d, up), -simd_dot(d, forward)) * starfarer.kMetres
}

let thunders = DispatchQueue(label: "starfarer.thunder", qos: .utility), clouds = NSLock()
var brewed: [Int: starfarer.Samples] = [:], brewing: Set<Int> = [], charged: Set<Int> = []

func drive(_ set: Int, _ time: Double, _ gain: Float) {
    let view = voyage.view(time), rail = voyage.frame(time), bank = voyage.bank(time)
    let right = rail.right * cos(bank) - rail.up * sin(bank), up = rail.up * cos(bank) + rail.right * sin(bank)
    let throttle = voyage.engine(time).power
    for k in 0..<Int(starfarer.kDrives) {
        let hull = k == Int(starfarer.kDrives) - 1, n = hull ? Point(0, 0, 0) : point(starfarer.nozzleAt(Int32(k)))
        let place = rail.place + right * n.x + up * n.y - rail.forward * n.z, gap = view.eye - place, metres = simd_length(gap), p = heardFrom(place, view)
        motion.setDrive(Int32(set), Int32(k), throttle, simd_dot(gap / max(metres, 1), -rail.forward), metres, 1)
        sound.engine.move(engines[set][k], p.x, p.y, p.z, 0, 0, 0)
        sound.engine.setVolume(engines[set][k], gain * (hull ? 0.34 : k == 0 ? 0.34 : 0.16))
    }
}

var before = -1.0
func play(_ time: Double) {
    let jumped = time < before || time > before + 0.6
    func crossed(_ moment: Double) -> Bool { !jumped && before < moment && moment <= time }
    let still = scene.paused || time >= voyage.length - 0.002, dying = Float(clamped(Float((voyage.length - time) / 4))), gain = still ? 0 : dying * eased(Float(time) / 3)
    let cut = voyage.cut(time), next = cut + 1 < cuts.count ? cuts[cut + 1].bar * voyage.bar + 0.001 : time
    drive(cut % 2, time, gain)
    drive(1 - cut % 2, next, 0)
    var busy = Array(repeating: false, count: Int(starfarer.kStones))
    let sweep = (showing.eye - voyage.view(max(time - 0.02, 0)).eye) / 0.02, pace = min(simd_length(sweep), 1800)
    for (k, whoosh) in whooshes.enumerated() where abs(whoosh.time - time) < 2.4 {
        let slot = k % Int(starfarer.kStones), p = heardFrom(whoosh.rock, showing), away = max(simd_length(whoosh.rock - showing.eye) - whoosh.size * 0.7, 1)
        guard !busy[slot] else { continue }
        busy[slot] = true
        let near = p * (away * starfarer.kMetres / max(simd_length(p), 0.01))
        motion.setStone(Int32(slot), whoosh.size, pace, away, 1)
        sound.engine.move(stones[slot], near.x, near.y, near.z, 0, 0, 0)
        sound.engine.setVolume(stones[slot], whoosh.cut == cut ? gain * 0.5 : 0)
    }
    for slot in busy.indices where !busy[slot] {
        motion.setStone(Int32(slot), 20, 0, 900, 0)
        sound.engine.setVolume(stones[slot], 0)
    }
    for (k, strike) in strikes.enumerated() {
        let p = strike.offset, late = strike.time + Double(starfarer.boltDelay(p.x, p.y, p.z))
        if strike.time - time > 0, strike.time - time < 9, !brewing.contains(k) {
            brewing.insert(k)
            thunders.async {
                let samples = starfarer.bolt(p.x, p.y, p.z, UInt32(k + 1))
                clouds.withLock { brewed[k] = samples }
            }
        }
        if let samples = clouds.withLock({ brewed.removeValue(forKey: k) }) {
            sound.store("bolt\(k)", samples, voices: 1)
            charged.insert(k)
        }
        if charged.contains(k), crossed(late) {
            let at = simd_normalize(heardFrom(voyage.frame(strike.time).place + p, showing)) * 9
            sound.call("bolt\(k)", at: v3(at), volume: (0.5 + 0.22 * strike.power) * min(1300 / simd_length(p), 1), near: 8, far: 300, pitch: 1.0...1.0)
        }
        if brewing.contains(k), time > late + 14 || time < strike.time - 12 {
            brewing.remove(k)
            if charged.remove(k) != nil { sound.engine.forget(std.string("bolt\(k)")) }
        }
    }
    seat()
    for (k, voice) in chairs.enumerated() where starfarer.Orchestra.wanders(Int32(k)) {
        let chair = orchestra.seatAt(Int32(k), time)
        sound.engine.move(voice, chair.x, chair.y, chair.z, 0, 0, 0)
    }
    orchestra.follow(time, !scene.paused && time < voyage.length + ending)
    if Date().timeIntervalSince(listened) > 2 {
        listened = Date()
        let found = Output.current()
        if found != output {
            output = found
            fit(found)
        }
    }
    sound.listen(at: v3(0, 0, 0), facing: v3(0, 0, -1))
    sound.update()
    before = time
}

var titled = false
var named = -1
var logged = -1
var begun = false
scene.paused = true
scene.updatesUnseen = true
let opening = Date()
scene.update = { scene in
    if !begun {
        if Date().timeIntervalSince(opening) > 0.5 {
            begun = true
            if scene.time < 0.01 { scene.paused = false }
        }
    }
    if scene.time > voyage.length + ending { scene.time = 0 }
    let time = min(scene.time, voyage.length - 0.001)
    arrange(time)
    if !titled, scene.time > 17, scene.time < 20 {
        titled = true
        lettering.show("title", for: 5.2)
    }
    if scene.time < 5 { titled = false }
    let entry = scene.time < voyage.length ? journal.firstIndex { scene.time >= $0.from && scene.time < $0.to } ?? -1 : -1
    if entry != logged {
        if logged >= 0 { lettering.hide("log\(logged)") }
        logged = entry
        if entry >= 0 { lettering.show("log\(entry)", for: journal[entry].to - scene.time) }
    }
    let spot = voyage.index_(time), since = scene.time - Double(spot) * sections * 2
    if spot != named, named >= 0 {
        lettering.hide("name\(named)")
        lettering.hide("kind\(named)")
        named = -1
    }
    if spot != named, since > (spot == 0 ? 5.0 : 1.3), scene.time < voyage.length {
        named = spot
        if since < 12 {
            lettering.show("name\(spot)", for: 7)
            lettering.show("kind\(spot)", for: 7)
        }
    }
    play(scene.time)
}
scene.cameraRig = { _ in rig }
arrange(0)

let host = Host(title: "Starfarer - Open Nvmen", scene: scene)
sound.attach(to: host)
host.handle("rays") { arguments in
    if let first = arguments.first {
        guard ["on", "off", "full"].contains(first) else { return failure("usage: rays [on|off|full]") }
        rays = first != "off"
        bounce = first == "full"
    }
    return success([("mode", "\"\(scene.tracing.mode)\"")])
}
host.handle("voyage") { arguments in
    if arguments.count == 2, arguments[0] == "bar", let bar = Double(arguments[1]) {
        scene.time = bar * voyage.bar
    } else if !arguments.isEmpty {
        return failure("usage: voyage [bar N]")
    }
    return success([("engine", String(format: "%.2f", voyage.engine(min(scene.time, voyage.length - 0.001)).power)), ("place", "\"\(places[voyage.index_(min(scene.time, voyage.length - 0.001))].name)\""), ("bar", String(format: "%.2f", scene.time / voyage.bar)), ("cut", "\(showing.cut)"),
                    ("length", String(format: "%.2f", voyage.length)), ("rocks", "\(rocks.count)"), ("tumbling", "\(tumbling.count)"), ("whooshes", "\(whooshes.count)"),
                    ("thunders", "\(charged.count)"), ("players", "\(seated ? orchestra.tracks() : 0)"), ("song", String(format: "%.2f", orchestra.position())),
                    ("time", String(format: "%.2f", scene.time)), ("late", "\(orchestra.late())"), ("busy", String(format: "%.2f", orchestra.loadOf()))])
}
let viewer = Viewer(scene, host: host)
host.run()
