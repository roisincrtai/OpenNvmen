import Foundation
import simd
import NvmenEffects
import NvmenHost
import NvmenProcedural
import NvmenRender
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
    private let field: nvmen.procedural.Heightfield
    private var valley = Leg(), summit = Leg(), night = Leg(), ridge = Leg(), day = Leg(), meadow = Leg(), desert = Leg(), autumn = Leg()
    private var near: [Mesh] = []
    private var tiles: [(levels: [Mesh], low: SIMD2<Float>, high: SIMD2<Float>)] = []
    private var distant: [Mesh] = []
    private var looks: [Look: (palette: nvmen.render.TerrainPalette, textures: SurfaceTextures)] = [:]
    private enum Look: CaseIterable { case dawn, green, gold, desert, night }
    private var trees: [(meshes: [Mesh], season: resonance.Place?)] = []
    private var sky: NightSky
    private var lit: resonance.Place?
    private let flames = Flames()
    private var beacons: [(place: SIMD3<Float>, lit: Double)] = []
    private var bowls: [Mesh] = []
    private static let beaconScale: Float = 5

    init() {
        var curtains = Aurora()
        curtains.brightness = 0.2
        curtains.heading = 0.5
        sky = NightSky(aurora: curtains, starDensity: 1, starBrightness: 1)
        sky.auroraScale = 0.25
        var recipe = nvmen.procedural.TerrainRecipe()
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
        field = nvmen.procedural.generate(recipe)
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
        let low: ([Float], [Float]) -> Float = { along, sides in
            let floor = along.reduce(0, +) / Float(along.count), walls = sides.reduce(0, +) / Float(sides.count)
            return 0.7 * walls - 1.6 * floor - 0.6 * (along.max()! - along.min()!)
        }
        meadow = route(length: 3000, speed: 120, from: Self.start(.Meadow), above: 45, score: low)
        desert = route(length: 2900, speed: 170, from: Self.start(.Desert), above: 34) { along, sides in
            let floor = along.reduce(0, +) / Float(along.count), walls = sides.reduce(0, +) / Float(sides.count)
            return walls - floor - 1.1 * (along.max()! - along.min()!)
        }
        autumn = meadow
        autumn.from = Self.start(.Autumn)
        autumn.speed = 90
        autumn.points.reverse()
        light()
        forest()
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
        if here == .Night {
            let ahead = night.at(1200), yaw = night.heading(1200)
            sky.aurora?.centre = v2(ahead.x + sin(yaw) * 190000, ahead.z - cos(yaw) * 190000)
            sky.aurora?.heading = yaw + 0.35
        }
        var e = scene.environment
        e.atmosphere = .init()
        e.atmosphere.turbidity = 2.6
        e.clouds.coverage = 0.46
        e.clouds.brightness = 1
        e.fog.density = 0.00016
        e.tone.ambient = 1.15
        var look = Look.dawn
        switch here {
        case .Meadow, .Autumn:
            look = here == .Meadow ? .green : .gold
            e.atmosphere.turbidity = here == .Meadow ? 2 : 3.6
            e.clouds.coverage = here == .Meadow ? 0.36 : 0.5
            e.fog.density = here == .Meadow ? 0.00004 : 0.00009
            e.tone.ambient = 1.5
        case .Desert:
            look = .desert
            e.atmosphere.turbidity = 2.6
            e.clouds.coverage = 0.2
            e.fog.density = 0.00005
        case .Valley:
            e.atmosphere.turbidity = 5
            e.atmosphere.tint = v3(1.2, 0.93, 0.74)
            e.fog.density = 0.00009
            e.tone.ambient = 2
        case .Night:
            e.atmosphere.turbidity = 1.4
            look = .night
            e.atmosphere.tint = v3(0.5, 0.72, 1.15)
            e.atmosphere.brightness = 0.1
            e.atmosphere.sunIntensity = 1.9
            e.atmosphere.discRadius = 0.015
            e.atmosphere.discBrightness = 8
            e.clouds.coverage = 0.12
            e.clouds.brightness = 0.1
            e.fog.density = 0.00004
        case .Ridge:
            e.atmosphere.turbidity = 5
            e.atmosphere.tint = v3(1.2, 0.93, 0.74)
            e.clouds.coverage = 0.5
            e.fog.density = 0.0001
            e.tone.ambient = 1.8
        case .Day:
            e.atmosphere.turbidity = 4.5
            e.atmosphere.tint = v3(1.18, 0.94, 0.77)
            e.clouds.coverage = 0.34
            e.fog.density = 0.00008
            e.tone.ambient = 1.5
        case .Dawn:
            e.atmosphere.turbidity = 4
            e.atmosphere.tint = v3(1.16, 0.94, 0.78)
            e.tone.ambient = 1.5
        default:
            break
        }
        if let chosen = looks[look] {
            for tile in near { (tile.material.palette, tile.textures) = (chosen.palette, chosen.textures) }
            for tile in distant { tile.material.palette = chosen.palette }
        }
        for (meshes, season) in trees { for mesh in meshes { mesh.visible = (here == .Meadow || here == .Autumn) && (season == nil || season == here) } }
        scene.environment = e
        scene.features.removeAll()
        scene.features.append(here == .Night ? sky : flames)
    }

    var exposure: Float { lit == .Night ? 1.7 : lit == .Meadow ? 1.35 : lit == .Desert ? 1.15 : lit == .Autumn ? 1.5 : lit == .Day ? 1.75 : lit == .Ridge ? 2.3 : lit == .Valley ? 2.7 : 1.9 }

    private func height(_ x: Float, _ z: Float) -> Float { max(field.sample(v2(x, z)), 0) }

    private func ground(_ recipe: nvmen.procedural.TerrainRecipe) {
        var wide = recipe
        wide.resolution = 321
        wide.size = 110000
        wide.octaves = 7
        var distant = nvmen.procedural.generate(wide)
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
        look.palette.snowLine = 20000
        look.palette.grass = v3(0.115, 0.082, 0.026)
        look.palette.meadow = v3(0.22, 0.14, 0.045)
        look.palette.rock = v3(0.2, 0.098, 0.052)
        look.palette.rockSlope = 0.74
        look.palette.rockBlend = 0.09
        look.palette.detail = 1
        look.palette.detailScale = 0.05
        look.palette.layerFade = 5000
        look.palette.macro = 0.85
        look.palette.macroScale = 140
        for (level, step) in [Int32(1), 2, 4].enumerated() {
            for (k, tile) in nvmen.render.terrainTiles(field, v3(0, 1, 0), 16, step, level == 0 ? 30 : 60).enumerated() {
                let mesh = scene.add(tile, material: look)
                near.append(mesh)
                if level == 0 { tiles.append(([], SIMD2(tile.bounds.lower.x, tile.bounds.lower.z), SIMD2(tile.bounds.upper.x, tile.bounds.upper.z))) }
                tiles[k].levels.append(mesh)
            }
        }
        for kind in Look.allCases {
            near[0].material.palette = Self.palette(kind, look.palette)
            let grown = kind == .green || kind == .gold
            near[0].dressTerrain(rock: .computed(.Rock, seed: 7), ground: .computed(grown ? .Grass : kind == .desert ? .Sand : .Earth, seed: 8), shore: .computed(.Earth, seed: 9),
                                 snow: .computed(.Snow, seed: 10), scale: 0.2)
            looks[kind] = (near[0].material.palette, near[0].textures)
        }
        look.detail = 0
        for tile in nvmen.render.terrainTiles(distant, v3(0, 1, 0), 6) {
            let mesh = scene.add(tile, material: look)
            mesh.castsShadow = false
            self.distant.append(mesh)
        }
    }

    private static func unit(_ k: Int, _ salt: Int) -> Float {
        var h = UInt32(truncatingIfNeeded: k) &* 2_654_435_761 &+ UInt32(truncatingIfNeeded: salt) &* 3_266_489_917
        h ^= h >> 15
        h = h &* 2_246_822_519
        h ^= h >> 13
        h = h &* 3_266_489_917
        h ^= h >> 16
        return Float(h & 0xFFFFFF) / Float(0x1000000)
    }

    private static func patches(_ x: Float, _ z: Float, _ size: Float, _ salt: Int) -> Float {
        var sum: Float = 0, weight: Float = 0.62, scale = 1 / size
        for octave in 0..<3 {
            let u = x * scale, v = z * scale, i = floor(u), j = floor(v), a = eased(u - i), b = eased(v - j)
            func at(_ m: Float, _ n: Float) -> Float { unit(Int(i + m) &* 73_856_093 ^ Int(j + n) &* 19_349_663, salt + octave) }
            sum += weight * ((at(0, 0) * (1 - a) + at(1, 0) * a) * (1 - b) + (at(0, 1) * (1 - a) + at(1, 1) * a) * b)
            weight *= 0.42
            scale *= 2.7
        }
        return sum
    }

    private func forest() {
        typealias Kind = nvmen.effects.TreeKind
        let grown: [(kind: Kind, seeds: Int)] = [(.Spruce, 5), (.Fir, 3), (.ScotsPine, 3), (.Birch, 3), (.Beech, 3), (.Larch, 2), (.Shrub, 3), (.Snag, 1)]
        var stands = grown.map { [[Transform]](repeating: [], count: $0.seeds) }
        var taken: [Int64: [SIMD3<Float>]] = [:]
        func roomy(_ x: Float, _ z: Float, _ reach: Float) -> Bool {
            let i = Int64(floor(x / 9)), j = Int64(floor(z / 9))
            for a in i - 1...i + 1 { for b in j - 1...j + 1 {
                for other in taken[(a << 32) ^ (b & 0xFFFF_FFFF)] ?? [] {
                    let dx = other.x - x, dz = other.y - z, apart = (other.z + reach) * 0.62
                    if dx * dx + dz * dz < apart * apart { return false }
                }
            } }
            taken[(i << 32) ^ (j & 0xFFFF_FFFF), default: []].append(SIMD3(x, z, reach))
            return true
        }
        for k in 0..<46000 {
            let d = 3500 * Self.unit(k, 1), here = meadow.at(min(d, 2960)), yaw = meadow.heading(min(d, 2960)), across = Self.unit(k, 2) - 0.5
            let side = across * 2100, past = max(d - 2960, 0)
            let x = here.x + cos(yaw) * side + sin(yaw) * past, z = here.z + sin(yaw) * side - cos(yaw) * past, y = height(x, z)
            let steep = max(abs(height(x + 12, z) - y), abs(height(x, z + 12) - y)) / 12
            guard steep < 0.85, y < 1500 else { continue }
            let clearing = 0.16 * (1 - eased((abs(side) - 25) / 120)), thick = Self.patches(x, z, 330, 5) - clearing - 0.12 * eased((steep - 0.45) / 0.3)
            let inside = eased((thick - 0.4) / 0.2), dice = Self.unit(k, 8)
            guard Self.unit(k, 3) < 0.015 + 0.95 * inside * inside else { continue }
            let mix = Self.patches(x + 900, z - 400, 420, 15), lone = inside < 0.25
            let kind: Int
            if dice > 0.985 { kind = 7 }
            else if lone { kind = dice < 0.42 ? 6 : dice < 0.62 ? 3 : dice < 0.76 ? 2 : dice < 0.88 ? 4 : 0 }
            else if steep > 0.5 || y > 900 { kind = dice < 0.4 ? 0 : dice < 0.68 ? 2 : dice < 0.94 ? 5 : 6 }
            else if mix > 0.56 { kind = dice < 0.4 ? 4 : dice < 0.68 ? 3 : dice < 0.8 ? 0 : dice < 0.88 ? 1 : 6 }
            else if mix > 0.47 { kind = dice < 0.36 ? 0 : dice < 0.52 ? 1 : dice < 0.66 ? 3 : dice < 0.78 ? 4 : dice < 0.86 ? 5 : dice < 0.93 ? 2 : 6 }
            else { kind = dice < 0.62 ? 0 : dice < 0.86 ? 1 : dice < 0.92 ? 2 : dice < 0.96 ? 5 : 6 }
            let age = Self.unit(k, 7), scale = kind == 6 ? 0.7 + 0.8 * age : (0.3 + 0.85 * pow(age, 0.55)) * (0.72 + 0.28 * inside)
            guard roomy(x, z, (kind == 6 ? 1.6 : kind == 4 ? 5.2 : 3.4) * scale) else { continue }
            let width = scale * (0.86 + 0.3 * Self.unit(k, 9)), lean = 0.075 * Self.unit(k, 10) * Self.unit(k, 11), way = 6.283 * Self.unit(k, 12)
            let stood = turned(v3(cos(way), 0, sin(way)), lean) * turned(v3(0, 1, 0), 6.283 * Self.unit(k, 6))
            var tree = placed(v3(x, y - 0.35 - 1.5 * steep * scale, z), stood)
            tree.scale = v3(width, scale, width)
            stands[kind][Int(Self.unit(k, 13) * Float(grown[kind].seeds))].append(tree)
        }
        var bark = Material()
        bark.surface.roughness = 1
        for (kind, group) in grown.enumerated() {
            let turns = [Kind.Birch, .Beech, .Larch, .Shrub].contains(group.kind)
            for seed in 0..<group.seeds where !stands[kind][seed].isEmpty {
                for autumn in turns ? [false, true] : [false] {
                    var recipe = nvmen.effects.treeRecipe(group.kind, UInt32(seed + 1), autumn)
                    let levels = [(Float(1), Float(240)), (0.4, 800), (0.1, 4600)].map { detail, until -> (data: nvmen.render.MeshData, until: Float) in
                        recipe.detail = detail
                        return (nvmen.effects.tree(recipe), group.kind == .Shrub ? min(until, 1500) : until)
                    }
                    let meshes = scene.instances(levels: levels, transforms: stands[kind][seed], material: bark, sway: group.kind == .Snag ? 0 : 0.18, cellSize: 90)
                    trees.append((meshes, turns ? (autumn ? .Autumn : .Meadow) : nil))
                }
            }
        }
    }

    private static func palette(_ look: Look, _ base: nvmen.render.TerrainPalette) -> nvmen.render.TerrainPalette {
        var p = base
        switch look {
        case .dawn: break
        case .green, .gold:
            p.rockSlope = 0.71
            p.rockBlend = 0.1
            p.macro = 0.9
            p.macroScale = 90
            p.rock = v3(0.27, 0.25, 0.22)
            p.grass = look == .green ? v3(0.05, 0.08, 0.022) : v3(0.15, 0.095, 0.028)
            p.meadow = look == .green ? v3(0.115, 0.135, 0.045) : v3(0.27, 0.17, 0.05)
        case .desert:
            p.grass = v3(0.56, 0.33, 0.16)
            p.meadow = v3(0.66, 0.43, 0.22)
            p.rock = v3(0.5, 0.23, 0.11)
        case .night:
            p.grass = v3(0.05, 0.042, 0.03)
            p.meadow = v3(0.085, 0.066, 0.045)
            p.rock = v3(0.11, 0.078, 0.06)
        }
        return p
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
        typealias Found = (value: Float, start: SIMD2<Float>, yaw: Float)
        let columns = 15
        var found = [Found](repeating: (-Float.infinity, SIMD2(0, 0), 0), count: columns)
        found.withUnsafeMutableBufferPointer { slots in
            nonisolated(unsafe) let slots = slots
            DispatchQueue.concurrentPerform(iterations: columns) { column in
                let x = -8400 + 1200 * Float(column)
                var best: Found = (-Float.infinity, SIMD2(0, 0), 0), along: [Float] = [], sides: [Float] = []
                for z in stride(from: Float(-8400), through: 8400, by: 1200) {
                    for turn in 0..<16 {
                        let a = Float(turn) / 16 * 2 * .pi, end = line(SIMD2(x, z), a, length)
                        guard abs(end.x) < 8800, abs(end.y) < 8800 else { continue }
                        along.removeAll(keepingCapacity: true)
                        sides.removeAll(keepingCapacity: true)
                        for d in stride(from: Float(0), through: length, by: 160) {
                            let p = line(SIMD2(x, z), a, d)
                            along.append(height(p.x, p.y))
                            sides.append(height(p.x + 650 * cos(a), p.y + 650 * sin(a)))
                            sides.append(height(p.x - 650 * cos(a), p.y - 650 * sin(a)))
                        }
                        let value = score(along, sides)
                        if value > best.value { best = (value, SIMD2(x, z), a) }
                    }
                }
                slots[column] = best
            }
        }
        var best = found[0]
        for other in found where other.value > best.value { best = other }
        let start = best.start, yaw = best.yaw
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
        let dawn = here == .Dawn, leg = dawn ? summit : here == .Night ? night : here == .Ridge ? ridge : here == .Day ? day : here == .Meadow ? meadow : here == .Desert ? desert : here == .Autumn ? autumn : valley, d = leg.travelled(clock)
        place = leg.at(d)
        for tile in tiles {
            let away = simd_length(simd_max(simd_max(tile.low - SIMD2(place.x, place.z), SIMD2(place.x, place.z) - tile.high), SIMD2(repeating: 0)))
            let level = away < 1900 ? 0 : away < 4600 ? 1 : 2
            for (k, mesh) in tile.levels.enumerated() where mesh.visible != (k == level) { mesh.visible = k == level }
        }
        yaw = leg.heading(d)
        let turning = (leg.heading(d + 160) - leg.heading(d - 160)).remainder(dividingBy: 2 * .pi)
        bank = min(max(turning * 1.1, -0.42), 0.42)
        let climb = leg.at(d + 260) - leg.at(d - 40)
        slope = min(max(climb.y / 300, -0.3), 0.25) * 0.45 - (dawn ? 0.05 : here == .Night ? -0.02 : here == .Ridge ? 0.03 : 0.09)
        let bar = Float(clock / resonance.barAt(1))
        if here == .Night {
            scene.environment.sun = Sun(azimuth: .pi - night.heading(1200) - 1.1, elevation: 0.55)
        } else if here == .Ridge {
            scene.environment.sun = Sun(azimuth: .pi - ridge.heading(2500) - 0.85, elevation: 0.13)
        } else if here == .Meadow {
            scene.environment.sun = Sun(azimuth: .pi - meadow.heading(1500) - 2.1, elevation: 0.66)
        } else if here == .Desert {
            scene.environment.sun = Sun(azimuth: .pi - desert.heading(1500) + 1.7, elevation: 0.5)
        } else if here == .Autumn {
            scene.environment.sun = Sun(azimuth: .pi - autumn.heading(1500) - 1.2, elevation: 0.27)
        } else if here == .Day {
            scene.environment.sun = Sun(azimuth: .pi - day.heading(2000) + 0.95, elevation: 0.14)
        } else if dawn {
            let rise = -0.035 + 0.075 * clamped((bar - Float(resonance.kEye) - 4.5) / 11) + 0.11 * eased((bar - Float(resonance.kTriumph) + 0.5) / 9)
            scene.environment.sun = Sun(azimuth: .pi - summit.heading(3400) - 0.28, elevation: rise)
        } else {
            scene.environment.sun = Sun(azimuth: .pi - valley.heading(3000) + 0.55, elevation: 0.07 + 0.08 * clamped((bar - Float(resonance.kSoar) + 2) / 36))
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
