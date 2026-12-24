import Foundation
import NumenEffects
import NumenHost
import NumenProcedural
import NumenRender
import ResonanceCore

private func clamped(_ x: Float) -> Float { min(max(x, 0), 1) }
private func eased(_ x: Float) -> Float {
    let t = clamped(x)
    return t * t * (3 - 2 * t)
}

struct Leg {
    var points: [SIMD3<Float>] = []
    var spacing: Float = 40
    var speed: Float = 150
    var from: Double = 0

    func at(_ distance: Float) -> SIMD3<Float> {
        let x = min(max(distance / spacing, 0), Float(points.count - 1) - 0.001)
        let i = Int(x), u = x - Float(i)
        let a = points[max(i - 1, 0)], b = points[i], c = points[min(i + 1, points.count - 1)], d = points[min(i + 2, points.count - 1)]
        let first = 2 * b, second = (c - a) * u
        let third = (2 * a - 5 * b + 4 * c - d) * (u * u), fourth = (3 * b - a - 3 * c + d) * (u * u * u)
        return 0.5 * (first + second + third + fourth)
    }

    func travelled(_ clock: Double) -> Float { max(Float(clock - from), 0) * speed + 200 }

    func heading(_ distance: Float) -> Float {
        let a = at(distance - 60), b = at(distance + 420)
        return atan2(b.x - a.x, -(b.z - a.z))
    }
}

func flown(_ base: Camera, _ place: SIMD3<Float>, _ yaw: Float, _ slope: Float, _ bank: Float, _ gaze: SIMD2<Float>) -> Camera {
    var camera = base
    let look = yaw + gaze.x, tilt = min(max(slope + gaze.y, -1.3), 1.4), c = cos(tilt)
    let forward = SIMD3(sin(look) * c, sin(tilt), -cos(look) * c)
    let right = SIMD3(cos(look), 0, sin(look))
    let up = SIMD3(right.y * forward.z - right.z * forward.y, right.z * forward.x - right.x * forward.z, right.x * forward.y - right.y * forward.x)
    let roll = bank * cos(gaze.x)
    let tipped = up * cos(roll) + right * sin(roll)
    camera.position = v3(place.x, place.y, place.z)
    camera.target = v3(place.x + forward.x * 100, place.y + forward.y * 100, place.z + forward.z * 100)
    camera.up = v3(tipped.x, tipped.y, tipped.z)
    return camera
}

final class Flight {
    let scene = Scene()
    private let field: numen.procedural.Heightfield
    private var valley = Leg(), summit = Leg(), night = Leg(), ridge = Leg(), day = Leg()
    private let sky: NightSky
    private var lit: resonance.Place?
    private let flames = Flames()
    private var beacons: [(place: SIMD3<Float>, lit: Double)] = []
    private var bowls: [Mesh] = []
    private static let beaconScale: Float = 5

    init() {
        var curtains = Aurora()
        curtains.brightness = 1.1
        curtains.heading = 0.5
        curtains.steps = 24
        sky = NightSky(aurora: curtains, starDensity: 1, starBrightness: 1)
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
        field = numen.procedural.generate(recipe)
        ground(recipe)
        weather()
        valley = route(length: 10600, speed: 105, from: Self.start(.Valley), above: 85) { along, sides in
            let floor = along.reduce(0, +) / Float(along.count), walls = sides.reduce(0, +) / Float(sides.count)
            return walls - floor - 0.25 * (along.max()! - along.min()!)
        }
        summit = route(length: 9400, speed: 155, from: Self.start(.Dawn), above: 60, glide: 0.085) { along, _ in
            let crest = along.firstIndex(of: along.max()!)!, where_ = Float(crest) / Float(along.count)
            guard where_ > 0.16, where_ < 0.3 else { return -10000 }
            let after = along[(crest + 4)...]
            return along[crest] - after.reduce(0, +) / Float(after.count) - 0.4 * (after.max()! - along[crest] + 400)
        }
        night = route(length: 2700, speed: 80, from: Self.start(.Night), above: 190) { along, sides in
            sides.max()! + sides.reduce(0, +) / Float(sides.count) - along.max()!
        }
        ridge = route(length: 5200, speed: 215, from: Self.start(.Ridge), above: 26) { along, sides in
            let floor = along.reduce(0, +) / Float(along.count), walls = sides.reduce(0, +) / Float(sides.count)
            return walls - 0.8 * floor - 0.5 * (along.max()! - along.min()!)
        }
        day = route(length: 4700, speed: 150, from: Self.start(.Day), above: 95) { along, _ in along.reduce(0, +) / Float(along.count) - 0.3 * (along.max()! - along.min()!) }
        light()
        scene.camera.verticalFov = 0.98
        scene.camera.nearPlane = 1.5
        scene.camera.farPlane = 90000
    }

    private static func start(_ here: resonance.Place) -> Double {
        for k in 0..<Int32(resonance.kTripCount) where resonance.tripPlace(k) == here { return resonance.tripFrom(k) }
        return 0
    }

    private func enter(_ here: resonance.Place) {
        lit = here
        var e = scene.environment
        e.atmosphere = .init()
        e.atmosphere.turbidity = 2.6
        e.clouds.coverage = 0.46
        e.clouds.brightness = 1
        e.fog.density = 0.00016
        e.tone.ambient = 1.15
        switch here {
        case .Night:
            e.atmosphere.turbidity = 1.4
            e.atmosphere.brightness = 0.03
            e.atmosphere.sunIntensity = 0.62
            e.atmosphere.discRadius = 0.015
            e.atmosphere.discBrightness = 8
            e.clouds.coverage = 0.12
            e.clouds.brightness = 0.1
            e.fog.density = 0.00004
        case .Ridge:
            e.clouds.coverage = 0.6
            e.fog.density = 0.00022
        case .Day:
            e.atmosphere.turbidity = 1.7
            e.clouds.coverage = 0.3
            e.fog.density = 0.00006
        default:
            break
        }
        scene.environment = e
        scene.features.removeAll()
        scene.features.append(here == .Night ? sky : flames)
    }

    var exposure: Float { lit == .Night ? 1.9 : lit == .Day ? 0.85 : lit == .Ridge ? 1.25 : 1.5 }

    private func height(_ x: Float, _ z: Float) -> Float { max(field.sample(v2(x, z)), 0) }

    private func ground(_ recipe: numen.procedural.TerrainRecipe) {
        var wide = recipe
        wide.resolution = 321
        wide.size = 110000
        wide.octaves = 7
        var distant = numen.procedural.generate(wide)
        for row in 0..<distant.rows {
            for column in 0..<distant.columns {
                let p = distant.position(column, row)
                let keep = eased((max(abs(p.x), abs(p.z)) - 9000) / 2200)
                distant.set(column, row, p.y * keep - (1 - keep) * 900)
            }
        }
        var look = Material()
        look.shading = .Terrain
        look.detail = 1
        look.detailScale = 0.05
        look.palette.snowLine = 420
        look.palette.snowBlend = 380
        look.palette.grass = v3(0.1, 0.095, 0.06)
        look.palette.meadow = v3(0.17, 0.145, 0.1)
        look.palette.rock = v3(0.2, 0.185, 0.175)
        look.palette.snowSlope = 0.66
        look.palette.rockSlope = 0.8
        look.palette.rockBlend = 0.07
        look.palette.detail = 1
        look.palette.detailScale = 0.05
        look.palette.layerFade = 5000
        look.palette.macro = 0.5
        for tile in numen.render.terrainTiles(field, v3(0, 1, 0), 10) {
            scene.add(tile, material: look).dressTerrain(rock: .computed(.Rock, seed: 7), ground: .computed(.Earth, seed: 8), shore: .computed(.Earth, seed: 9),
                                                         snow: .computed(.Snow, seed: 10), scale: 0.2)
        }
        look.detail = 0
        for tile in numen.render.terrainTiles(distant, v3(0, 1, 0), 6) { scene.add(tile, material: look).castsShadow = false }
    }

    private func weather() {
        scene.environment.atmosphere.turbidity = 2.6
        scene.environment.fog.density = 0.00016
        scene.environment.fog.falloff = 0.0011
        scene.environment.fog.sunScatter = 1
        scene.environment.clouds.coverage = 0.46
        scene.environment.clouds.altitude = 4200
        scene.environment.clouds.scale = 1.0 / 3400
        scene.environment.clouds.shadow = 0.4
        scene.environment.clouds.wind = v2(28, 9)
        scene.environment.shadows.radius = 3200
        scene.environment.shadows.depth = 14000
        scene.environment.shadows.size = 2048
        scene.environment.shadows.normalOffset = 12
        scene.environment.shadows.bias = 0.0008
        scene.environment.tone.ambient = 1.15
        scene.space.bloom.enabled = true
        scene.space.bloom.threshold = 1.6
        scene.space.bloom.strength = 0.08
    }

    private func route(length: Float, speed: Float, from: Double, above: Float, glide: Float = 1, score: ([Float], [Float]) -> Float) -> Leg {
        func line(_ start: SIMD2<Float>, _ yaw: Float, _ d: Float) -> SIMD2<Float> {
            let bend = 330 * sin(d / 1150) + 120 * sin(d / 520 + 1)
            return start + SIMD2(sin(yaw), -cos(yaw)) * d + SIMD2(cos(yaw), sin(yaw)) * bend
        }
        var best = -Float.infinity, start = SIMD2<Float>(0, 0), yaw: Float = 0
        for x in stride(from: Float(-8400), through: 8400, by: 1200) {
            for z in stride(from: Float(-8400), through: 8400, by: 1200) {
                for turn in 0..<16 {
                    let a = Float(turn) / 16 * 2 * .pi, end = line(SIMD2(x, z), a, length)
                    guard abs(end.x) < 8800, abs(end.y) < 8800 else { continue }
                    var along: [Float] = [], sides: [Float] = []
                    for d in stride(from: Float(0), through: length, by: 160) {
                        let p = line(SIMD2(x, z), a, d)
                        along.append(height(p.x, p.y))
                        sides.append(height(p.x + 650 * cos(a), p.y + 650 * sin(a)))
                        sides.append(height(p.x - 650 * cos(a), p.y - 650 * sin(a)))
                    }
                    let value = score(along, sides)
                    if value > best { (best, start, yaw) = (value, SIMD2(x, z), a) }
                }
            }
        }
        var leg = Leg(spacing: 40, speed: speed, from: from)
        let count = Int(length / leg.spacing)
        let flat = (0...count).map { line(start, yaw, Float($0) * leg.spacing) }
        let tops = flat.map { p in
            var top: Float = 0
            for dx in stride(from: Float(-60), through: 60, by: 30) { for dz in stride(from: Float(-60), through: 60, by: 30) { top = max(top, height(p.x + dx, p.y + dz)) } }
            return top
        }
        let envelope = tops.indices.map { i in tops[max(i - 4, 0)...min(i + 6, count)].max()! }
        var level = envelope.indices.map { i -> Float in
            var sum: Float = 0, total: Float = 0
            for k in max(i - 12, 0)...min(i + 12, count) {
                let w = exp(-Float((k - i) * (k - i)) / 50)
                sum += envelope[k] * w
                total += w
            }
            return max(sum / total, tops[i] + 12) + above
        }
        for i in level.indices.dropFirst() { level[i] = max(level[i], level[i - 1] - glide * leg.spacing) }
        leg.points = zip(flat, level).map { SIMD3($0.x, $1, $0.y) }
        return leg
    }

    private func light() {
        let marble = Finishes.make(.Rock, 31, size: 512, tint: (0.5, 0.46, 0.42), roughness: 1)
        let bronze = Finishes.make(.Rust, 32, size: 512, wear: 0.6, tint: (0.5, 0.4, 0.3), roughness: 1.2)
        for k in 0..<11 {
            let d = 1580 + 730 * Float(k), here = valley.at(d), yaw = valley.heading(d)
            let side: Float = k % 2 == 0 ? 1 : -1
            var place = here, top = -Float.infinity
            for out in stride(from: Float(130), through: 420, by: 40) {
                for along in stride(from: Float(-200), through: 200, by: 40) {
                    let x = here.x + cos(yaw) * side * out + sin(yaw) * along, z = here.z + sin(yaw) * side * out - cos(yaw) * along
                    let y = height(x, z) - out * 0.12
                    if y > top { (top, place) = (y, SIMD3(x, height(x, z) - 4, z)) }
                }
            }
            beacons.append((place, resonance.barAt(Double(resonance.kSoar) + 0.75 + 2.6 * Double(k))))
            let stand = scene.add(resonance.pillar(), material: marble.1), dish = scene.add(resonance.bowl(), material: bronze.1)
            stand.dress(marble.0, scale: 0.1)
            dish.dress(bronze.0, scale: 0.1)
            stand.transform = placed(v3(place.x, place.y, place.z), scale: Self.beaconScale)
            dish.transform = placed(v3(place.x, place.y + 5.2 * Self.beaconScale, place.z), scale: Self.beaconScale)
            bowls.append(dish)
        }
    }

    private(set) var yaw: Float = 0
    private(set) var place = SIMD3<Float>(0, 0, 0)
    private(set) var bank: Float = 0
    private(set) var slope: Float = 0

    func update(_ show: resonance.Show, _ clock: Double, _ here: resonance.Place) {
        if lit != here { enter(here) }
        let dawn = here == .Dawn, leg = dawn ? summit : here == .Night ? night : here == .Ridge ? ridge : here == .Day ? day : valley, d = leg.travelled(clock)
        place = leg.at(d)
        yaw = leg.heading(d)
        let turning = (leg.heading(d + 160) - leg.heading(d - 160)).remainder(dividingBy: 2 * .pi)
        bank = min(max(turning * 1.1, -0.42), 0.42)
        let climb = leg.at(d + 260) - leg.at(d - 40)
        slope = min(max(climb.y / 300, -0.3), 0.25) * 0.45 - (dawn ? 0.05 : here == .Night ? -0.02 : here == .Ridge ? 0.03 : 0.09)
        let bar = Float(clock / resonance.barAt(1))
        if here == .Night {
            scene.environment.sun = Sun(azimuth: .pi - night.heading(1200) - 1.1, elevation: 0.55)
        } else if here == .Ridge {
            scene.environment.sun = Sun(azimuth: .pi - ridge.heading(2500) - 0.5, elevation: 0.16)
        } else if here == .Day {
            scene.environment.sun = Sun(azimuth: .pi - day.heading(2000) + 0.9, elevation: 0.62)
        } else if dawn {
            let rise = -0.035 + 0.075 * clamped((bar - Float(resonance.kEye) - 4.5) / 11) + 0.11 * eased((bar - Float(resonance.kTriumph) + 0.5) / 9)
            scene.environment.sun = Sun(azimuth: .pi - summit.heading(3400) - 0.28, elevation: rise)
        } else {
            scene.environment.sun = Sun(azimuth: .pi - valley.heading(3000) + 0.55, elevation: 0.105 - 0.075 * clamped((bar - Float(resonance.kSoar) + 2) / 36))
        }
        var fires: [Flame] = [], lights: [SceneLight] = []
        var beat: Float = 0
        for k in 0..<resonance.drums() { beat = max(beat, show.drumGlow(k)) }
        for (k, beacon) in beacons.enumerated() {
            let since = Float(clock - beacon.lit), level = here != .Valley ? 0 : clamped(since / 0.5) * (1 + 1.3 * exp(-max(since, 0) / 0.7) + 0.45 * beat)
            guard level > 0.01 else { continue }
            let s = Self.beaconScale, base = SIMD3(beacon.place.x, beacon.place.y + 5.3 * s, beacon.place.z)
            for j in 0..<4 {
                let a = Float(j) * 1.7 + Float(k)
                fires.append(Flame(position: base + SIMD3(cos(a), 0, sin(a)) * (j == 0 ? 0 : 0.42 * s), height: s * (j == 0 ? 6.4 : 4) * (0.6 + 0.4 * level), width: s * (j == 0 ? 3 : 2.1),
                                   strength: min(level, 1.4), seed: Float(k * 4 + j) * 3.1, lean: SIMD3(2.2, 0, 0.8)))
            }
            lights.append(.point(v3(base.x, base.y + 2 * s, base.z), colour: v3(1, 0.5, 0.2), intensity: 14000 * level * flicker(clock, Float(k)), range: 520, shadows: false))
        }
        flames.flames = fires
        scene.lights = lights
    }

    func camera(_ gaze: SIMD2<Float>) -> Camera { flown(scene.camera, place, yaw, slope, bank, gaze) }
}
