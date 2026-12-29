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
var hullTextures = SurfaceTextures(), ringTextures = SurfaceTextures(), rockTextures = SurfaceTextures(), iceTextures = SurfaceTextures()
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
make {
    let made = textures(starfarer.regolith(1024, 3, false))
    guarding.withLock { rockTextures = made }
}
make {
    let made = textures(starfarer.regolith(1024, 8, true))
    guarding.withLock { iceTextures = made }
}
for k in 0..<shapes.count {
    make {
        let levels = [Int32(6), 5, 3, 2].map { starfarer.asteroid(UInt32(k * 7 + 3), $0, 1) }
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
scene.rendering.cascades.split = 0.9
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
let ship = [hull, ring, scene.add(craft.frame), scene.add(craft.fittings), scene.add(craft.nozzles), scene.add(craft.glass, material: glassLook)]

struct Rock {
    var place: Point
    var size: Float
    var belt: Int
    var turn: nvmen.Quat
    var shape: Int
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
    for time in stride(from: b.begins, to: b.ends, by: 0.05) {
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
        rocks.append(Rock(place: place, size: size, belt: b.place, turn: nvmen.Quat.axisAngle(v3(axis), chance(k, 11) * 6.283), shape: Int(chance(k, 12) * 6.999)))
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

for (rocks, belt) in zip(fields, belts) {
    var dressed = 0
    func dress(_ mesh: Mesh) { mesh.textures = belt.ice ? iceTextures : rockTextures }
    var groups: [[[Transform]]] = Array(repeating: Array(repeating: [], count: 3), count: shapes.count)
    for (k, rock) in rocks.enumerated() {
        var gap = Float.infinity
        for step in -2...2 { gap = min(gap, simd_length(rock.place - Voyage.route(-rock.place.z + Float(step) * 60))) }
        if gap < 330 + rock.size, rock.size > 9, dressed < 70 {
            dressed += 1
            let axis = simd_normalize(Point(chance(k, 21) - 0.5, chance(k, 22) - 0.5, chance(k, 23) - 0.5) + Point(0.001, 0, 0))
            let mesh = scene.add(shapes[rock.shape][rock.size > 60 ? 0 : 1], material: stoneLook)
            dress(mesh)
            tumbling.append((rock, mesh, v3(axis), (0.05 + 0.3 * chance(k, 24)) * min(26 / rock.size, 1)))
            continue
        }
        groups[rock.shape][rock.size > 120 ? 2 : rock.size > 28 ? 1 : 0].append(placed(rock.place, rock.turn, rock.size))
    }
    for (shape, sizes) in groups.enumerated() {
        for (k, list) in sizes.enumerated() where !list.isEmpty {
            let untils: [Float] = k == 0 ? [160, 700, 9000] : k == 1 ? [500, 2600, 26000] : [2600, 9000, 60000]
            let first = k == 0 ? 1 : 0
            let levels = (0..<3).map { (data: shapes[shape][min(first + $0, 3)], until: untils[$0]) }
            for mesh in scene.instances(levels: levels, transforms: list, material: stoneLook, cellSize: k == 2 ? 4000 : 900) {
                dress(mesh)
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
    let act = acts[voyage.act(time)], frame = voyage.frame(time), t = Float(time)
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
    space.clearing = act.storm > 0 ? 3200 : 0
    let velocity = frame.forward * act.speed
    if case .stand = cuts[view.cut].shot { space.travel = Point(0, 0, 0) } else { space.travel = velocity * 0.011 }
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

    let throttle = 0.9 + 0.1 * sin(t * 3.1) * sin(t * 1.7)
    var plumes: [Thruster] = [], lights: [SceneLight] = []
    for k in 0..<Int32(starfarer.kNozzles) {
        let at = world(point(starfarer.nozzleAt(k)) + Point(0, 0, -0.2)), radius = starfarer.nozzleRadius(k)
        plumes.append(Thruster(position: at, direction: -frame.forward, radius: radius * 0.92, length: radius * (k == 0 ? 17 : 13), colour: driveColour * (k == 0 ? 6 : 5), power: throttle))
    }
    drives.plumes = plumes
    lights.append(.point(v3(world(Point(0, 0, 128))), colour: v3(0.36, 0.62, 1), intensity: 26000 * throttle, range: 700, shadows: false))
    drives.beacons = (0..<starfarer.kLamps).map { k in
        let blink: Float = k < 2 ? pow(max(0, sin(t * 2.6 + Float(k) * .pi)), 24) * 1.0 : k < 6 ? 0.55 + 0.45 * pow(max(0, sin(t * 1.7)), 8) : 0.8
        return Beacon(position: world(point(starfarer.lampAt(k))), size: 2.6, colour: point(starfarer.lampColour(k)) * (7 * blink))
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

let sound = Soundtrack(master: 0.8)
let stock = NSLock()
var made: [[starfarer.Samples?]] = Array(repeating: Array(repeating: nil, count: Int(starfarer.kParts)), count: Int(starfarer.kSections))
var stored: Set<Int> = []
var sung = -1
var heard: [String: Int] = [:]
var passes: [(time: Double, key: String)] = []
let composing = OperationQueue()
composing.qualityOfService = .utility
composing.maxConcurrentOperationCount = max(ProcessInfo.processInfo.activeProcessorCount / 3, 2)
var asked: Set<Int> = []
func compose(_ section: Int) {
    guard section >= 0, section < Int(starfarer.kSections), !asked.contains(section) else { return }
    asked.insert(section)
    for part in 0..<Int(starfarer.kParts) {
        composing.addOperation {
            let samples = starfarer.stem(Int32(section), Int32(part))
            stock.withLock { made[section][part] = samples }
        }
    }
}
for section in 0..<3 { compose(section) }

func forget(before section: Int) {
    for old in stored where old < section - 1 || old > section + 3 {
        stored.remove(old)
        asked.remove(old)
        for part in 0..<Int(starfarer.kParts) { sound.engine.forget(std.string("stem\(old).\(part)")) }
    }
}

let silence: starfarer.Samples = {
    var one = starfarer.Samples()
    one.push_back(0)
    return one
}()

func ready(_ section: Int) -> Bool { stock.withLock { made[section].allSatisfy { $0 != nil } } }

func keep(_ section: Int) {
    guard section < Int(starfarer.kSections), !stored.contains(section), ready(section) else { return }
    for part in 0..<Int(starfarer.kParts) {
        guard let samples = stock.withLock({ made[section][part] }), samples.size() > 0 else { continue }
        sound.store("stem\(section).\(part)", samples, voices: 1)
    }
    stock.withLock { for part in 0..<Int(starfarer.kParts) { made[section][part] = made[section][part].map { $0.size() > 0 ? silence : starfarer.Samples() } } }
    stored.insert(section)
}

sound.variants("pass", count: 4, voices: 2) { starfarer.passage(9, $0) }
sound.variants("boulder", count: 8, voices: 6) { starfarer.boulder(3.4, $0) }
sound.variants("strike", count: 6, voices: 4) { starfarer.discharge($0) }
sound.store("reactor", starfarer.reactor(14, 5), voices: 2)
sound.emit("reactor", at: v3(0, -2, -20), volume: 0, loop: true, near: 7, far: 260, key: "reactor")

let whooshes: [(time: Double, rock: Point)] = {
    var out: [(Double, Point)] = []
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
        out.append((best.time, rock.place))
    }
    return out.sorted { $0.0 < $1.0 }
}()

func inside(_ p: Point) -> Point {
    let forward = simd_normalize(showing.target - showing.eye), right = simd_normalize(simd_cross(forward, showing.up)), up = simd_cross(right, forward), d = p - showing.eye
    return Point(simd_dot(d, right), simd_dot(d, up), -simd_dot(d, forward)) * 0.1
}

var before = -1.0
func play(_ time: Double) {
    let section = voyage.act(time), jumped = time < before || time > before + 0.6, into = time - Double(section) * sections
    for k in section..<min(section + 3, Int(starfarer.kSections)) {
        compose(k)
        keep(k)
    }
    forget(before: section)
    func crossed(_ moment: Double) -> Bool { !jumped && before < moment && moment <= time }
    if jumped {
        sung = into < 0.6 ? -1 : section
        for part in 0..<Int(starfarer.kParts) { for s in 0..<Int(starfarer.kSections) { sound.stop("live\(s).\(part)", fade: 0.4) } }
        passes.removeAll()
    }
    if sung != section, stored.contains(section), time < voyage.length {
        sung = section
        for part in 0..<Int(starfarer.kParts) where (stock.withLock { made[section][part]?.size() ?? 0 }) > 0 {
            let seat = starfarer.seatOf(Int32(part))
            sound.emit("stem\(section).\(part)", at: v3(seat.x, seat.y, seat.z), volume: seat.level, near: 4.5, far: 200, bus: "music", key: "live\(section).\(part)")
        }
    }
    let here = inside(voyage.frame(time).place - voyage.frame(time).forward * -60), dying = Float(clamped(Float((voyage.length - time) / 4)))
    sound.move("reactor", to: v3(here))
    let act = acts[section]
    sound.level("reactor", time < voyage.length ? 0.34 * dying * eased(Float(time) / 4) : 0)
    sound.pitch("reactor", 0.9 + act.speed / 2600)
    for (k, cut) in cuts.enumerated() {
        guard case let .stand(ahead, _, _, _) = cut.shot else { continue }
        let peak = cut.bar * voyage.bar + ahead * voyage.bar / 1.7
        if crossed(max(peak - 4.05, cut.bar * voyage.bar)) {
            sound.call("pass", at: v3(inside(voyage.frame(time).place)), volume: 1, near: 14, far: 500, pitch: 0.98...1.02)
            heard["pass\(k)"] = 1
        }
    }
    for whoosh in whooshes where crossed(whoosh.time - 1.1) {
        var at = inside(whoosh.rock)
        at *= 6 / max(simd_length(at), 0.1)
        at.z = min(at.z, 1)
        sound.call("boulder", at: v3(at), volume: 0.5, near: 5, far: 200, pitch: 0.8...1.2)
    }
    for strike in strikes where crossed(strike.time + 0.12) {
        let p = simd_normalize(strike.offset) * 9
        sound.call("strike", at: v3(p), volume: 0.42 + 0.16 * strike.power, near: 8, far: 300, pitch: 0.8...1.1)
    }
    sound.listen(at: v3(0, 0, 0), facing: v3(0, 0, -1))
    sound.update()
    before = time
}

var titled = false
var named = -1
var begun = false
scene.paused = true
let opening = Date()
scene.update = { scene in
    if !begun {
        for k in 0..<2 { keep(k) }
        if stored.contains(0) || Date().timeIntervalSince(opening) > 20 {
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
    let spot = voyage.index_(time), since = scene.time - Double(spot) * sections * 2
    if spot != named, since > (spot == 0 ? 5.0 : 1.3), scene.time < voyage.length {
        lettering.hideAll()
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
host.handle("voyage") { arguments in
    if arguments.count == 2, arguments[0] == "bar", let bar = Double(arguments[1]) {
        scene.time = bar * voyage.bar
    } else if !arguments.isEmpty {
        return failure("usage: voyage [bar N]")
    }
    return success([("place", "\"\(places[voyage.index_(min(scene.time, voyage.length - 0.001))].name)\""), ("bar", String(format: "%.2f", scene.time / voyage.bar)), ("cut", "\(showing.cut)"),
                    ("length", String(format: "%.2f", voyage.length)), ("rocks", "\(rocks.count)"), ("tumbling", "\(tumbling.count)"), ("whooshes", "\(whooshes.count)"),
                    ("composed", "\(stored.count)")])
}
let viewer = Viewer(scene, host: host)
host.run()
