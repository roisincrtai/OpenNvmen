import Foundation
import simd
import NvmenHost
import NvmenRender

typealias Point = SIMD3<Float>

func clamped(_ x: Float) -> Float { min(max(x, 0), 1) }
func eased(_ x: Float) -> Float {
    let t = clamped(x)
    return t * t * (3 - 2 * t)
}
func v3(_ x: Float, _ y: Float, _ z: Float) -> nvmen.Vec3 { nvmen.Vec3(x: x, y: y, z: z) }
func v3(_ p: Point) -> nvmen.Vec3 { nvmen.Vec3(x: p.x, y: p.y, z: p.z) }
func point(_ v: nvmen.Vec3) -> Point { Point(v.x, v.y, v.z) }

func chance(_ k: Int, _ salt: Int) -> Float {
    var h = UInt32(truncatingIfNeeded: k) &* 2_654_435_761 &+ UInt32(truncatingIfNeeded: salt) &* 3_266_489_917
    h ^= h >> 15
    h = h &* 2_246_822_519
    h ^= h >> 13
    h = h &* 3_266_489_917
    h ^= h >> 16
    return Float(h & 0xFFFFFF) / Float(0x1000000)
}

struct Act {
    var name: String
    var speed: Float
    var coverage: Float
    var floor: Float
    var thickness: Float
    var density: Float
    var glow: Float
    var inner: Point
    var outer: Point
    var dust: Point
    var fill: Point
    var sun: Float
    var exposure: Float
    var stars: Float
    var storm: Float = 0
    var seed: Float = 3.7
    var sunward: Point? = nil
    var sunColour = Point(1.0, 0.9, 0.78)
    var disc: Float = 1
    var band: Float = 1
    var lamps: [Point]? = nil
    var empty = false
}

let liked: [Act] = [
    Act(name: "First light", speed: 300, coverage: 0.10, floor: -2100, thickness: 1500, density: 1 / 1500, glow: 0.62, inner: Point(0.92, 0.28, 0.26), outer: Point(0.16, 0.34, 0.62), dust: Point(0.55, 0.36, 0.25),
        fill: Point(0.42, 0.45, 0.8), sun: 7, exposure: 1.0, stars: 1.1),
    Act(name: "The rose sea", speed: 420, coverage: 0.26, floor: -900, thickness: 1500, density: 1 / 1300, glow: 0.72, inner: Point(1.0, 0.22, 0.34), outer: Point(0.2, 0.42, 0.75), dust: Point(0.6, 0.36, 0.26),
        fill: Point(0.75, 0.42, 0.62), sun: 7, exposure: 1.0, stars: 0.9),
    Act(name: "The belt", speed: 330, coverage: 0.06, floor: -5200, thickness: 2400, density: 1 / 2400, glow: 0.5, inner: Point(0.95, 0.42, 0.2), outer: Point(0.14, 0.42, 0.5), dust: Point(0.6, 0.42, 0.28),
        fill: Point(0.62, 0.58, 0.66), sun: 13, exposure: 1.3, stars: 1),
    Act(name: "Through the stones", speed: 380, coverage: 0.10, floor: -4200, thickness: 2400, density: 1 / 2100, glow: 0.55, inner: Point(1.0, 0.4, 0.18), outer: Point(0.12, 0.44, 0.52), dust: Point(0.62, 0.42, 0.28),
        fill: Point(0.64, 0.58, 0.62), sun: 13, exposure: 1.3, stars: 1),
    Act(name: "Silence", speed: 150, coverage: 0.05, floor: -5200, thickness: 2600, density: 1 / 2600, glow: 0.55, inner: Point(0.8, 0.36, 0.3), outer: Point(0.14, 0.46, 0.58), dust: Point(0.55, 0.42, 0.32),
        fill: Point(0.36, 0.46, 0.6), sun: 7.5, exposure: 1.0, stars: 1.3),
    Act(name: "The storm", speed: 330, coverage: 0.42, floor: -900, thickness: 2300, density: 1 / 900, glow: 0.85, inner: Point(0.5, 0.22, 0.8), outer: Point(0.14, 0.42, 0.78), dust: Point(0.46, 0.4, 0.56),
        fill: Point(0.42, 0.42, 0.85), sun: 3.6, exposure: 1.2, stars: 0.5, storm: 1),
    Act(name: "Open heavens", speed: 520, coverage: 0.30, floor: -1300, thickness: 1900, density: 1 / 1250, glow: 0.95, inner: Point(1.0, 0.34, 0.26), outer: Point(0.12, 0.6, 0.66), dust: Point(0.8, 0.52, 0.3),
        fill: Point(0.72, 0.6, 0.6), sun: 8.5, exposure: 1.0, stars: 1.2),
    Act(name: "Onward", speed: 340, coverage: 0.18, floor: -1900, thickness: 1700, density: 1 / 1400, glow: 0.8, inner: Point(1.0, 0.42, 0.22), outer: Point(0.16, 0.5, 0.7), dust: Point(0.75, 0.5, 0.32),
        fill: Point(0.62, 0.55, 0.62), sun: 8, exposure: 1.0, stars: 1.3),
]

let acts: [Act] = places.flatMap { [$0.first, $0.second ?? $0.first] }

struct Voyage {
    let bar: Double
    let sectionBars: Double
    private(set) var starts: [Float] = [0]

    init(bar: Double, sectionBars: Double) {
        self.bar = bar
        self.sectionBars = sectionBars
        let leg = Float(bar * sectionBars)
        var before: [Float] = [0]
        for act in liked { before.append(before.last! + act.speed * leg) }
        starts = places.flatMap { place -> [Float] in
            let first = place.origin.map { before[$0] } ?? 0
            return [first, first + place.first.speed * leg]
        }
    }

    var length: Double { bar * sectionBars * Double(acts.count) }

    func act(_ time: Double) -> Int { min(max(Int(time / (bar * sectionBars)), 0), acts.count - 1) }

    func travelled(_ time: Double) -> Float {
        let k = act(time)
        return starts[k] + acts[k].speed * Float(time - Double(k) * bar * sectionBars)
    }

    func end(_ place: Int) -> Float { starts[place * 2 + 1] + acts[place * 2 + 1].speed * Float(bar * sectionBars) }

    static func route(_ s: Float) -> Point {
        Point(1500 * sin(s / 7900) + 420 * sin(s / 2900 + 1.1), 420 * sin(s / 5200 + 0.6) + 130 * sin(s / 1900), -s)
    }

    func frame(_ time: Double) -> (place: Point, forward: Point, right: Point, up: Point) {
        let s = travelled(time), here = Self.route(s)
        let forward = simd_normalize(Self.route(s + 60) - Self.route(s - 60))
        let before = simd_normalize(Self.route(s - 340) - Self.route(s - 460)), after = simd_normalize(Self.route(s + 460) - Self.route(s + 340))
        let bend = (after - before) / 800
        let roll = bend * 5200 + Point(0, 1, 0)
        let right = simd_normalize(simd_cross(forward, roll))
        return (here, forward, right, simd_cross(right, forward))
    }
}

struct Cut {
    var bar: Double
    var bars: Double
    var keys: [Key]
}

struct View {
    var eye: Point
    var target: Point
    var up: Point
    var lens: Float
    var cut: Int
}

extension Voyage {
    func index_(_ time: Double) -> Int { min(max(Int(time / (bar * sectionBars * 2)), 0), places.count - 1) }
    func within(_ time: Double) -> Float { clamped(Float(time / (bar * sectionBars * 2) - Double(index_(time)))) }

    func cut(_ time: Double) -> Int {
        let b = time / bar
        return cuts.lastIndex { $0.bar <= b } ?? 0
    }

    func view(_ time: Double) -> View {
        let index = cut(time), c = cuts[index], ship = frame(time), t = Float(time)
        let u = clamped(Float((time / bar - c.bar) / c.bars)), keys = c.keys
        func world(_ p: Point) -> Point { ship.place + ship.right * p.x + ship.up * p.y - ship.forward * p.z }
        func point(_ value: (Key) -> Point) -> Point { Point(curve(keys, u) { value($0).x }, curve(keys, u) { value($0).y }, curve(keys, u) { value($0).z }) }
        let at = point { $0.eye }, far = simd_length(at), hand = min(far * 0.006, 2.2)
        let sway = Point(sin(t * 0.83) + 0.5 * sin(t * 1.91 + 1), sin(t * 0.71 + 2) + 0.5 * sin(t * 1.63), sin(t * 0.52 + 4)) * hand
        let rattle = Point(sin(t * 31), sin(t * 37 + 1), sin(t * 29 + 2)) * (0.9 * exp(-far / 80))
        let eye = world(at + sway), focus = world(point { $0.look } + rattle), place = index_(time)
        var way = simd_normalize(focus - eye)
        if let body = places[place].bodies.first {
            let toward = simd_normalize(ship.place + body.offset(within(time)) - eye), share = curve(keys, u) { $0.body }
            if simd_dot(way, toward) > -0.6 { way = simd_normalize(way * (1 - share) + toward * share) }
        }
        if let body = places[place].bodies.first, places[place].film == .world || places[place].film == .sun {
            let gap = ship.place + body.offset(within(time)) - eye, reach = simd_length(gap), toward = gap / max(reach, 1), half = curve(keys, u) { $0.lens } * 0.5
            let apart = acos(min(max(simd_dot(way, toward), -1), 1)), limb = asin(min(body.radius / max(reach, 1), 1)), missing = apart - limb - half * 0.45
            let seen = acos(min(max(simd_dot(way, simd_normalize(ship.place - eye)), -1), 1)), room = max(half * 0.74 - seen - atan(26 / max(far, 1)), 0)
            let swing = min(max(missing, 0), room) * eased((half * 3.4 - missing) / (half * 1.4))
            if swing > 0, apart > 0.01, apart < 3.1 {
                let aside = simd_normalize(toward - way * simd_dot(toward, way))
                way = simd_normalize(way * cos(swing) + aside * sin(swing))
            }
        }
        var steep = abs(way.y) > 0.9 ? ship.forward : ship.up * 0.6 + Point(0, 0.4, 0)
        let level = curve(keys, u) { $0.level }
        if level > 0, let body = places[place].bodies.first {
            let above = simd_normalize(eye - ship.place - body.offset(within(time)))
            if abs(simd_dot(above, way)) < 0.97 { steep = steep * (1 - level) + above * level }
        }
        let roll = curve(keys, u) { $0.roll }, right = simd_normalize(simd_cross(way, steep)), up = simd_cross(right, way)
        return View(eye: eye, target: eye + way * max(simd_length(focus - eye), 1), up: up * cos(roll) + right * sin(roll), lens: curve(keys, u) { $0.lens }, cut: index)
    }

    static let turns: [Float] = [0.2, 0.52, 0.74]
    static let coast = 2.6

    struct Engine {
        var power: Float = 1
        var start: Float = 0
        var reach: Float = 1
        var flash: Float = 0
        var ember: Float = 0
        var since: Float = 99
    }

    func ignitions(near time: Double) -> [Double] {
        let place = bar * sectionBars * 2, k = index_(time)
        return ((k - 1)...(k + 1)).filter { $0 >= 0 && $0 < places.count }.flatMap { p in Self.turns.map { (Double(p) + Double($0)) * place } }
    }

    func engine(_ time: Double) -> Engine {
        var out = Engine()
        let t = Float(time), idle = 0.95 + 0.05 * sin(t * 3.1) * sin(t * 1.7)
        out.power = idle
        for lit in ignitions(near: time) {
            let after = Float(time - lit)
            if after < 0, after > -Float(Self.coast) {
                let off = after + Float(Self.coast), cough = off > 0.34 && off < 0.46 ? Float(0.35) : 0
                out.power = max(idle * exp(-off * 7), cough)
                out.start = min(off * 1.3, 1)
                if off > 0.8 { out.power = 0 }
                out.ember = exp(-off * 0.75)
            } else if after >= 0, after < 7 {
                out.power = idle * (1 - exp(-after * 16)) * (1 + 0.95 * exp(-after / 1.5))
                out.reach = min(0.12 + after * 2.6, 1)
                out.flash = exp(-after * 4.5)
                out.ember = exp(-Float(Self.coast) * 0.75) * exp(-after * 3)
                out.since = after
            }
        }
        return out
    }

    func bank(_ time: Double) -> Float {
        let place = index_(time), u = within(time), side: Float = place % 2 == 0 ? 1 : -1
        return side * (0.75 * exp(-pow((u - 0.52) * 7, 2)) - 0.45 * exp(-pow((u - 0.74) * 8, 2)) + 0.4 * exp(-pow((u - 0.2) * 9, 2))) + 0.05 * sin(Float(time) * 0.43)
    }
}
