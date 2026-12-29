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
        fill: Point(0.45, 0.4, 0.42), sun: 8, exposure: 1.05, stars: 1),
    Act(name: "Through the stones", speed: 380, coverage: 0.10, floor: -4200, thickness: 2400, density: 1 / 2100, glow: 0.55, inner: Point(1.0, 0.4, 0.18), outer: Point(0.12, 0.44, 0.52), dust: Point(0.62, 0.42, 0.28),
        fill: Point(0.5, 0.4, 0.38), sun: 8, exposure: 1.05, stars: 1),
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

enum Shot {
    case toward(body: Int, back: (Float, Float), side: (Float, Float), rise: (Float, Float), lens: Float)
    case ride(from: Point, to: Point, look: Point, lookTo: Point, lens: Float)
    case stand(ahead: Double, aside: Float, above: Float, lens: Float)
}

struct Cut {
    var bar: Double
    var bars: Double
    var shot: Shot
}

let original: [Cut] = [
    Cut(bar: 0, bars: 4.5, shot: .stand(ahead: 3.6, aside: 74, above: -34, lens: 0.72)),
    Cut(bar: 4.5, bars: 3.5, shot: .ride(from: Point(150, 74, 430), to: Point(96, 44, 250), look: Point(0, 0, -120), lookTo: Point(0, 0, -60), lens: 0.66)),
    Cut(bar: 8, bars: 3, shot: .ride(from: Point(-290, 34, -70), to: Point(-230, 20, 110), look: Point(0, 0, 6), lookTo: Point(0, 0, 0), lens: 0.64)),
    Cut(bar: 11, bars: 3, shot: .ride(from: Point(70, 560, 260), to: Point(20, 380, 40), look: Point(0, 0, -70), lookTo: Point(0, 0, -30), lens: 0.74)),
    Cut(bar: 14, bars: 2, shot: .ride(from: Point(30, 21, 38), to: Point(23, 17, 6), look: Point(3, 6, -80), lookTo: Point(0, 4, -160), lens: 0.86)),
    Cut(bar: 16, bars: 2, shot: .stand(ahead: 3.3, aside: -62, above: 26, lens: 0.8)),
    Cut(bar: 18, bars: 3, shot: .ride(from: Point(26, 52, 300), to: Point(-64, 34, 230), look: Point(0, 6, -160), lookTo: Point(0, 0, -140), lens: 0.86)),
    Cut(bar: 21, bars: 3, shot: .ride(from: Point(0, 13.5, -34), to: Point(0, 12.5, -40), look: Point(20, 0, -400), lookTo: Point(-14, 4, -400), lens: 1.0)),
    Cut(bar: 24, bars: 2, shot: .ride(from: Point(-104, -46, -250), to: Point(-60, -26, -200), look: Point(0, 0, 0), lookTo: Point(0, 0, 20), lens: 0.78)),
    Cut(bar: 26, bars: 2, shot: .stand(ahead: 3.1, aside: 58, above: 36, lens: 0.82)),
    Cut(bar: 28, bars: 2, shot: .ride(from: Point(230, 26, -20), to: Point(170, 60, 180), look: Point(0, 0, 0), lookTo: Point(0, 0, -40), lens: 0.74)),
    Cut(bar: 30, bars: 2, shot: .ride(from: Point(-34, -26, 250), to: Point(20, 30, 270), look: Point(0, 0, -160), lookTo: Point(0, 0, -160), lens: 0.94)),
    Cut(bar: 32, bars: 4, shot: .ride(from: Point(330, 60, 240), to: Point(400, 110, -160), look: Point(0, 0, 0), lookTo: Point(0, 0, 0), lens: 0.6)),
    Cut(bar: 36, bars: 4, shot: .ride(from: Point(78, 26, 176), to: Point(58, 40, 146), look: Point(0, 0, 66), lookTo: Point(0, 2, 50), lens: 0.62)),
    Cut(bar: 40, bars: 3, shot: .ride(from: Point(-90, 40, 330), to: Point(50, 60, 280), look: Point(0, 0, -90), lookTo: Point(0, 0, -90), lens: 0.8)),
    Cut(bar: 43, bars: 2, shot: .ride(from: Point(-240, -34, -120), to: Point(-250, 10, 20), look: Point(0, 0, 0), lookTo: Point(0, 0, 0), lens: 0.66)),
    Cut(bar: 45, bars: 3, shot: .ride(from: Point(0, 26, 116), to: Point(0, 24, 96), look: Point(0, 8, -300), lookTo: Point(0, 12, -300), lens: 0.92)),
    Cut(bar: 48, bars: 2.5, shot: .stand(ahead: 3.8, aside: 88, above: 40, lens: 0.7)),
    Cut(bar: 50.5, bars: 3, shot: .ride(from: Point(-420, 130, 420), to: Point(-300, 70, 520), look: Point(0, 0, -160), lookTo: Point(0, 0, -200), lens: 0.72)),
    Cut(bar: 53.5, bars: 2.5, shot: .ride(from: Point(60, 420, -150), to: Point(150, 300, -260), look: Point(0, 0, 0), lookTo: Point(0, 0, 0), lens: 0.7)),
    Cut(bar: 56, bars: 3.5, shot: .ride(from: Point(200, 14, -170), to: Point(250, 40, 60), look: Point(0, 0, -20), lookTo: Point(0, 0, 10), lens: 0.56)),
    Cut(bar: 59.5, bars: 4.5, shot: .ride(from: Point(24, 60, 330), to: Point(50, 130, 880), look: Point(0, 0, -300), lookTo: Point(0, 30, -700), lens: 0.7)),
]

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
        let index = cut(time), c = cuts[index], ship = frame(time)
        let u = clamped(Float((time / bar - c.bar) / c.bars)), e = 0.6 * u + 0.4 * eased(u)
        let t = Float(time)
        func world(_ p: Point) -> Point { ship.place + ship.right * p.x + ship.up * p.y - ship.forward * p.z }
        switch c.shot {
        case let .toward(body, back, side, rise, lens):
            let place = index_(time), aim = simd_normalize(places[place].bodies[body].offset(within(time)))
            let level = abs(aim.y) > 0.97 ? Point(1, 0, 0) : Point(0, 1, 0)
            let across = simd_normalize(simd_cross(aim, level)), above = simd_cross(across, aim)
            let sway = across * (sin(t * 0.61) * 0.9) + above * (sin(t * 0.47 + 1) * 0.9)
            let far = back.0 + (back.1 - back.0) * e
            let eye = ship.place - aim * far + across * (side.0 + (side.1 - side.0) * e) + above * (rise.0 + (rise.1 - rise.0) * e) + sway
            return View(eye: eye, target: eye + aim * far, up: above, lens: lens, cut: index)
        case let .ride(from, to, look, lookTo, lens):
            let near = min(simd_length(from), simd_length(to))
            let sway = Point(sin(t * 0.83) + 0.5 * sin(t * 1.91 + 1), sin(t * 0.71 + 2) + 0.5 * sin(t * 1.63), sin(t * 0.52 + 4)) * min(near * 0.006, 1.6)
            return View(eye: world(from + (to - from) * e + sway), target: world(look + (lookTo - look) * e), up: simd_normalize(ship.up * 0.6 + Point(0, 0.4, 0)), lens: lens, cut: index)
        case let .stand(ahead, aside, above, lens):
            let there = frame(c.bar * bar + ahead * bar / 1.7)
            let eye = there.place + there.right * aside + there.up * above
            let shake = Point(sin(t * 31), sin(t * 37 + 1), sin(t * 29 + 2)) * (1.1 * exp(-simd_length(ship.place - eye) / 90))
            return View(eye: eye, target: ship.place + shake, up: Point(0, 1, 0), lens: lens, cut: index)
        }
    }
}
