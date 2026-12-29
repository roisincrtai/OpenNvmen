import Foundation
import simd

struct Key {
    var t: Float
    var eye: Point
    var look = Point(0, 0, 0)
    var body: Float = 0
    var lens: Float = 0.75
    var roll: Float = 0
    var level: Float = 0
}

struct Mark {
    var t: Float
    var over: Float
    var across: Float = 0
    var ahead: Float = 0
    var lens: Float = 0.75
    var roll: Float = 0
    var body: Float = 0
    var level: Float = 0
    var lead: Float = 0
}

enum Film { case world, sun, cloud, spiral, stones, hole, last }

struct Flyby {
    var near: Float
    var tilt: Float
    var start: Float
    var slow: Float = 0.17
    var peak: Float = 0.60

    func offset(_ u: Float) -> Point {
        let s = u < peak ? (u - peak) / peak : (u - peak) / (1 - peak), reach = u < peak ? start : start * (1 - peak) / peak
        let z = reach * (slow * s + (1 - slow) * s * s * s)
        return Point(near * sin(tilt), -near * cos(tilt), z)
    }
}

func eased5(_ x: Float) -> Float {
    let u = clamped(x)
    return u * u * u * (u * (u * 6 - 15) + 10)
}

func curve(_ keys: [Key], _ t: Float, _ value: (Key) -> Float) -> Float {
    guard keys.count > 1 else { return keys.first.map(value) ?? 0 }
    if t <= keys[0].t { return value(keys[0]) }
    if t >= keys[keys.count - 1].t { return value(keys[keys.count - 1]) }
    let k = (keys.lastIndex { $0.t <= t } ?? 0)
    func slope(_ i: Int) -> Float { (value(keys[i + 1]) - value(keys[i])) / (keys[i + 1].t - keys[i].t) }
    func tangent(_ i: Int) -> Float {
        if i == 0 { return slope(0) }
        if i == keys.count - 1 { return slope(i - 1) }
        let a = slope(i - 1), b = slope(i)
        return a * b <= 0 ? 0 : 2 * a * b / (a + b)
    }
    let h = keys[k + 1].t - keys[k].t, u = (t - keys[k].t) / h, a = value(keys[k]), b = value(keys[k + 1])
    let uu = u * u, uuu = uu * u
    return (2 * uuu - 3 * uu + 1) * a + (uuu - 2 * uu + u) * h * tangent(k) + (3 * uu - 2 * uuu) * b + (uuu - uu) * h * tangent(k + 1)
}

func mirrored(_ keys: [Key], _ m: Float) -> [Key] {
    keys.map { k in
        var out = k
        out.eye.x *= m
        out.look.x *= m
        out.roll *= m
        return out
    }
}

let arrival: [Key] = [
    Key(t: 0, eye: Point(420, -60, -9000), lens: 0.42), Key(t: 0.30, eye: Point(300, -40, -3600), lens: 0.46), Key(t: 0.52, eye: Point(170, -8, -1150), lens: 0.6),
    Key(t: 0.68, eye: Point(84, 16, -210), lens: 0.86, roll: 0.06), Key(t: 0.76, eye: Point(66, 26, 60), look: Point(0, 0, -40), lens: 0.94, roll: 0.10), Key(t: 1, eye: Point(110, 74, 620), look: Point(0, 0, -400), body: 0.42, lens: 0.8),
]

let overhead: [Key] = [
    Key(t: 0, eye: Point(-240, -210, -4200), lens: 0.6), Key(t: 0.34, eye: Point(-160, -170, -1300), lens: 0.7), Key(t: 0.52, eye: Point(-70, -110, -150), lens: 0.98, roll: -0.12),
    Key(t: 0.62, eye: Point(-40, -104, 170), lens: 1.0, roll: -0.16), Key(t: 0.78, eye: Point(20, -130, 1100), lens: 0.76), Key(t: 1, eye: Point(80, -160, 3600), lens: 0.6),
]

let vanish: [Key] = [
    Key(t: 0, eye: Point(-150, 62, -560), lens: 0.6), Key(t: 0.30, eye: Point(-74, 30, -170), lens: 0.86), Key(t: 0.44, eye: Point(-56, 22, 110), lens: 0.96, roll: -0.1),
    Key(t: 0.62, eye: Point(-90, 50, 700), lens: 0.74), Key(t: 0.8, eye: Point(-160, 120, 2600), lens: 0.56), Key(t: 1, eye: Point(-260, 240, 9000), lens: 0.46),
]

let farewell: [Key] = [
    Key(t: 0, eye: Point(90, 40, -240), lens: 0.84), Key(t: 0.35, eye: Point(170, 100, -520), body: 0.35, lens: 0.72), Key(t: 0.7, eye: Point(120, 70, -330), body: 0.2, lens: 0.7),
    Key(t: 0.86, eye: Point(60, 24, -90), lens: 0.92), Key(t: 1, eye: Point(48, 18, 330), look: Point(0, 0, -100), lens: 0.9, roll: 0.08),
]

let skim: [Key] = [
    Key(t: 0, eye: Point(210, 150, 520), look: Point(0, -30, -260), lens: 0.8), Key(t: 0.4, eye: Point(70, 54, 230), look: Point(0, -34, -300), lens: 0.94, roll: 0.10),
    Key(t: 0.75, eye: Point(-60, 34, 160), look: Point(0, -30, -300), lens: 1.0, roll: -0.12), Key(t: 1, eye: Point(-190, 70, 260), look: Point(0, -20, -160), lens: 0.9, roll: -0.05),
]

let godview: [Key] = [
    Key(t: 0, eye: Point(40, 1500, 420), look: Point(0, 0, -60), lens: 0.56, roll: -0.35), Key(t: 0.45, eye: Point(10, 620, 170), look: Point(0, 0, -30), lens: 0.66), Key(t: 1, eye: Point(-50, 260, 130), look: Point(0, 0, -40), lens: 0.86, roll: 0.3),
]

let nose: [Key] = [
    Key(t: 0, eye: Point(34, 26, 66), look: Point(4, 2, -120), lens: 0.92), Key(t: 0.5, eye: Point(19, 17, -10), look: Point(2, -10, -200), body: 0.25, lens: 1.02, roll: 0.05), Key(t: 1, eye: Point(8, 15, -46), look: Point(0, -30, -300), body: 0.4, lens: 1.08, roll: -0.06),
]

let crane: [Key] = [
    Key(t: 0, eye: Point(22, 17, 44), look: Point(0, 6, -60), lens: 0.9), Key(t: 0.28, eye: Point(44, 40, 130), look: Point(0, 0, -60), body: 0.15, lens: 0.86), Key(t: 0.65, eye: Point(-110, 190, 560), look: Point(0, 0, -120), body: 0.4, lens: 0.78),
    Key(t: 1, eye: Point(-330, 420, 1500), body: 0.5, lens: 0.7),
]

let transit: [Key] = [
    Key(t: 0, eye: Point(-1500, 60, 5200), body: 0.95, lens: 0.34), Key(t: 0.4, eye: Point(-700, 40, 3000), body: 0.7, lens: 0.36), Key(t: 0.75, eye: Point(-140, 40, 900), body: 0.35, lens: 0.5), Key(t: 1, eye: Point(80, 36, 230), look: Point(0, 0, -80), body: 0.12, lens: 0.78, roll: 0.08),
]

let slingshot: [Key] = [
    Key(t: 0, eye: Point(520, 40, 200), lens: 0.6), Key(t: 0.3, eye: Point(230, 10, -130), lens: 0.74, roll: 0.14), Key(t: 0.55, eye: Point(40, -46, -330), lens: 0.86, roll: 0.24), Key(t: 0.8, eye: Point(-190, 10, -140), lens: 0.8, roll: 0.1), Key(t: 1, eye: Point(-420, 90, 210), body: 0.2, lens: 0.66),
]

let lookback: [Key] = [
    Key(t: 0, eye: Point(-90, 44, -200), body: 0.1, lens: 0.86, roll: -0.08), Key(t: 0.4, eye: Point(40, 80, -520), body: 0.45, lens: 0.76), Key(t: 0.75, eye: Point(170, 60, -430), body: 0.4, lens: 0.74), Key(t: 1, eye: Point(210, 24, -150), body: 0.2, lens: 0.84, roll: 0.1),
]

let ignitionLow: [Key] = [
    Key(t: 0, eye: Point(46, -20, 176), look: Point(0, 0, 100), lens: 0.80, roll: -0.10), Key(t: 0.36, eye: Point(38, -14, 164), look: Point(0, 0, 104), lens: 0.78, roll: -0.05),
    Key(t: 0.46, eye: Point(50, -18, 196), look: Point(0, 0, 112), lens: 0.86), Key(t: 1, eye: Point(150, 30, 420), look: Point(0, 0, 60), lens: 0.80, roll: 0.08),
]

let ignitionSide: [Key] = [
    Key(t: 0, eye: Point(118, 34, 60), look: Point(0, 0, 84), lens: 0.74, roll: 0.06), Key(t: 0.38, eye: Point(88, 22, 118), look: Point(0, 0, 108), lens: 0.72),
    Key(t: 0.5, eye: Point(94, 20, 140), look: Point(0, 0, 130), lens: 0.80, roll: -0.05), Key(t: 1, eye: Point(170, 60, 250), look: Point(0, 0, 70), lens: 0.84, roll: -0.12),
]

func spliced(_ cuts: [Cut], _ shot: Cut) -> [Cut] {
    let from = shot.bar, to = shot.bar + shot.bars
    var out: [Cut] = []
    for cut in cuts {
        let end = cut.bar + cut.bars
        if end <= from + 0.01 || cut.bar >= to - 0.01 {
            out.append(cut)
            continue
        }
        if from - cut.bar > 0.8 { out.append(Cut(bar: cut.bar, bars: from - cut.bar, keys: cut.keys)) }
        if end - to > 0.8 { out.append(Cut(bar: to, bars: end - to, keys: cut.keys)) }
    }
    out.append(shot)
    out.sort { $0.bar < $1.bar }
    for k in out.indices.dropLast() { out[k].bars = out[k + 1].bar - out[k].bar }
    if let first = out.first, first.bar > 0 { out[0] = Cut(bar: 0, bars: first.bars + first.bar, keys: first.keys) }
    return out
}

func filmed(_ place: Place, _ index: Int) -> [Cut] {
    let s = Stage(place: place, side: index % 2 == 0 ? 1 : -1), turn = Double(Voyage.turns[index % 3 == 2 ? 2 : 1]) * 16
    return spliced(film(place, index), s.move(turn - 0.62, 1.75, index % 2 == 0 ? ignitionLow : ignitionSide, index % 4 < 2 ? 1 : -1))
}

func orbit(from: Float, sweep: Float, near: Float, far: Float, low: Float, high: Float, lens: Float = 0.74) -> [Key] {
    (0...8).map { k in
        let t = Float(k) / 8, a = from + sweep * t, r = far + (near - far) * sin(t * .pi * 0.62) / sin(.pi * 0.62)
        return Key(t: t, eye: Point(sin(a) * r, low + (high - low) * t + 0.10 * r * sin(t * .pi * 2), cos(a) * r), body: 0.16 * sin(t * .pi), lens: lens + 0.12 * sin(t * .pi), roll: 0.10 * sin(t * .pi * 1.3))
    }
}

struct Stage {
    var place: Place
    var side: Float

    func facing(_ bar: Double) -> Point? {
        guard let body = place.bodies.first else { return nil }
        return simd_normalize(body.offset(Float(bar / 16)))
    }

    func circle(_ bar: Double, _ bars: Double, _ turn: Float, near: Float, far: Float, lens: Float = 0.76) -> Cut {
        guard facing(bar) != nil else {
            return Cut(bar: bar, bars: bars, keys: mirrored(orbit(from: 0.5, sweep: 2.8 * turn, near: near, far: far, low: -0.1 * near, high: 0.5 * near, lens: lens), side))
        }
        let keys = (0...8).map { k -> Key in
            let t = Float(k) / 8, aim = facing(bar + bars * Double(t)) ?? Point(0, 0, -1)
            let across = simd_normalize(simd_cross(aim, abs(aim.y) > 0.94 ? Point(0, 0, 1) : Point(0, 1, 0))), above = simd_cross(across, aim)
            let swing = (t - 0.5) * 1.9 * turn, r = far + (near - far) * sin(t * .pi * 0.62) / sin(.pi * 0.62)
            let eye = (-aim * cos(swing) + across * sin(swing)) * r + above * (r * (0.10 + 0.34 * sin(t * .pi)))
            return Key(t: t, eye: eye, body: 0.22 * sin(t * .pi), lens: lens + 0.12 * sin(t * .pi), roll: 0.12 * turn * sin(t * .pi * 1.3))
        }
        return Cut(bar: bar, bars: bars, keys: keys)
    }

    func sweep(_ bar: Double, _ bars: Double, _ turn: Float) -> Cut {
        guard facing(bar) != nil else { return Cut(bar: bar, bars: bars, keys: mirrored(overhead, side * turn)) }
        let keys = overhead.map { key -> Key in
            let aim = facing(bar + bars * Double(key.t)) ?? Point(0, -1, 0), flat = simd_normalize(Point(aim.x, aim.y, 0) + Point(0, -0.001, 0))
            var out = key
            out.eye = Point(0, 0, key.eye.z) - flat * simd_length(Point(key.eye.x, key.eye.y, 0)) * 1.15
            out.eye += Point(-flat.y, flat.x, 0) * (50 * turn)
            out.roll *= turn
            return out
        }
        return Cut(bar: bar, bars: bars, keys: keys)
    }

    func shot(_ bar: Double, _ bars: Double, _ marks: [Mark], _ turn: Float = 1) -> Cut {
        func at(_ t: Float, _ value: (Mark) -> Float) -> Float { curve(marks.map { Key(t: $0.t, eye: Point(value($0), 0, 0)) }, t) { $0.eye.x } }
        let keys = (0...14).map { k -> Key in
            let t = Float(k) / 14, aim = facing(bar + bars * Double(t)) ?? Point(0, -1, 0), ahead = Point(0, 0, -1)
            let level = simd_length(simd_cross(aim, ahead)) > 0.12 ? simd_normalize(simd_cross(aim, ahead)) : Point(1, 0, 0)
            let eye = -aim * at(t) { $0.over } + level * (at(t) { $0.across } * side * turn) + ahead * at(t) { $0.ahead }
            return Key(t: t, eye: eye, look: ahead * at(t) { $0.lead }, body: at(t) { $0.body }, lens: at(t) { $0.lens }, roll: at(t) { $0.roll } * side * turn, level: at(t) { $0.level })
        }
        return Cut(bar: bar, bars: bars, keys: keys)
    }

    func speck(_ bar: Double, _ bars: Double, _ far: Float, _ turn: Float = 1) -> Cut {
        shot(bar, bars, [Mark(t: 0, over: far, across: -far * 0.20, ahead: -far * 0.10, lens: 0.36, roll: 0.10), Mark(t: 0.6, over: far * 0.72, across: far * 0.02, lens: 0.34, body: 0.04), Mark(t: 1, over: far * 0.40, across: far * 0.10, ahead: far * 0.08, lens: 0.36, roll: -0.08)], turn)
    }

    func vertigo(_ bar: Double, _ bars: Double, _ turn: Float = 1) -> Cut {
        shot(bar, bars, [Mark(t: 0, over: 190, across: 60, ahead: -70, lens: 1.12, roll: -0.05), Mark(t: 0.35, over: 420, across: 90, ahead: -110, lens: 0.62), Mark(t: 0.7, over: 1050, across: 120, ahead: -150, lens: 0.28), Mark(t: 1, over: 2300, across: 160, ahead: -200, lens: 0.135, roll: 0.05)], turn)
    }

    func horizon(_ bar: Double, _ bars: Double, _ turn: Float = 1) -> Cut {
        shot(bar, bars, [Mark(t: 0, over: 70, across: 330, ahead: -420, lens: 0.70, level: 1, lead: 90), Mark(t: 0.4, over: 26, across: 150, ahead: -60, lens: 0.88, roll: 0.07, level: 1, lead: 40), Mark(t: 0.75, over: 44, across: 96, ahead: 130, lens: 0.98, roll: -0.05, level: 1, lead: -30),
                         Mark(t: 1, over: 90, across: -40, ahead: 270, lens: 0.92, level: 1, lead: -60)], turn)
    }

    func beneath(_ bar: Double, _ bars: Double, _ turn: Float = 1) -> Cut {
        shot(bar, bars, [Mark(t: 0, over: 1050, across: 260, ahead: 3300, lens: 0.50, level: 1), Mark(t: 0.40, over: 230, across: 90, ahead: 640, lens: 0.72, level: 1), Mark(t: 0.56, over: 92, across: 54, ahead: 40, lens: 1.05, roll: 0.16, level: 1), Mark(t: 0.72, over: 170, across: 20, ahead: -480, lens: 0.84, roll: 0.06, level: 1),
                         Mark(t: 1, over: 820, across: -140, ahead: -2300, lens: 0.56, level: 1)], turn)
    }

    func corkscrew(_ bar: Double, _ bars: Double, _ turn: Float = 1) -> Cut {
        let keys = (0...16).map { k -> Key in
            let t = Float(k) / 16, a = (0.6 + 5.4 * eased(t)) * side * turn, r = 210 - 96 * sin(t * .pi)
            return Key(t: t, eye: Point(cos(a) * r, sin(a) * r, 420 - 760 * t), look: Point(0, 0, -30), lens: 0.82 + 0.16 * sin(t * .pi), roll: 0.55 * sin(t * .pi * 2) * side * turn)
        }
        return Cut(bar: bar, bars: bars, keys: keys)
    }

    func dive(_ bar: Double, _ bars: Double, _ turn: Float = 1) -> Cut {
        shot(bar, bars, [Mark(t: 0, over: 2600, across: 500, ahead: -300, lens: 0.50, roll: 0.5), Mark(t: 0.35, over: 900, across: 260, ahead: -240, lens: 0.66, roll: 0.28), Mark(t: 0.68, over: 150, across: 110, ahead: -150, lens: 0.98, roll: 0.06, body: 0.10, level: 0.8, lead: 60), Mark(t: 1, over: 40, across: 74, ahead: -120, lens: 1.06, roll: -0.06, body: 0.06, level: 1, lead: 90)], turn)
    }

    func against(_ bar: Double, _ bars: Double, _ turn: Float = 1) -> Cut {
        let sun = place.first.sunward ?? simd_normalize(Point(0.74, 0.43, -0.52)), aside = simd_normalize(simd_cross(sun, Point(0, 1, 0.001))), above = simd_cross(aside, sun)
        let marks: [(Float, Float, Float, Float, Float)] = [(0, 900, -150, -60, 0.42), (0.45, 470, -20, -14, 0.50), (0.75, 330, 26, 8, 0.62), (1, 240, 110, 40, 0.80)]
        return Cut(bar: bar, bars: bars, keys: marks.map { t, far, x, y, lens in Key(t: t, eye: -sun * far + aside * (x * side * turn) + above * y, lens: lens, roll: 0.10 * (0.5 - t) * side) })
    }

    func colossus(_ bar: Double, _ bars: Double, _ far: Float, _ turn: Float = 1) -> Cut {
        shot(bar, bars, [Mark(t: 0, over: 60, across: 70, ahead: -130, lens: 0.92, level: 0.6), Mark(t: 0.3, over: 150, across: 200, ahead: -460, lens: 0.80, body: 0.10, level: 0.6), Mark(t: 0.65, over: far * 0.24, across: far * 0.10, ahead: -far * 0.30, lens: 0.66, body: 0.30, level: 0.5), Mark(t: 1, over: far * 0.7, across: far * 0.2, ahead: -far, lens: 0.58, body: 0.45, level: 0.4)], turn)
    }

    func move(_ bar: Double, _ bars: Double, _ keys: [Key], _ turn: Float = 1) -> Cut { Cut(bar: bar, bars: bars, keys: mirrored(keys, side * turn)) }
}

func planetFilm(_ name: String, _ s: Stage) -> [Cut]? {
    switch name {
    case "EARTH": return [s.move(0, 4, transit), s.vertigo(4, 2.8), s.horizon(6.8, 2.8), s.beneath(9.6, 2.3), s.move(11.9, 1.7, lookback), s.move(13.6, 2.4, vanish, -1)]
    case "VENUS": return [s.speck(0, 3.6, 5200), s.corkscrew(3.6, 2.3), s.dive(5.9, 3.1), s.horizon(9, 2.2, -1), s.against(11.2, 2.1), s.move(13.3, 2.7, vanish)]
    case "MERCURY": return [s.move(0, 3.8, arrival), s.dive(3.8, 2.3, -1), s.beneath(6.1, 2.4), s.move(8.5, 1.9, nose), s.horizon(10.4, 2.6), s.move(13, 3, farewell)]
    case "MARS": return [s.move(0, 3.2, crane), s.speck(3.2, 2.7, 4200, -1), s.horizon(5.9, 2.5), s.move(8.4, 1.9, skim), s.beneath(10.3, 2.4, -1), s.colossus(12.7, 3.3, 9000)]
    case "JUPITER": return [s.speck(0, 4.6, 11000), s.vertigo(4.6, 2.6, -1), s.dive(7.2, 2.8), s.horizon(10, 2.4), s.colossus(12.4, 3.6, 16000)]
    case "SATURN": return [s.move(0, 4, transit), s.speck(4, 2.6, 7000), s.dive(6.6, 2.7, -1), s.corkscrew(9.3, 2.2), s.move(11.5, 1.8, slingshot), s.colossus(13.3, 2.7, 9000, -1)]
    case "URANUS": return [s.move(0, 3.8, arrival, -1), s.corkscrew(3.8, 2.4, -1), s.dive(6.2, 2.4), s.vertigo(8.6, 2.6), s.against(11.2, 2), s.move(13.2, 2.8, farewell)]
    case "NEPTUNE": return [s.speck(0, 3.8, 6400, -1), s.move(3.8, 2.2, nose), s.beneath(6, 2.6), s.horizon(8.6, 2.6, -1), s.circle(11.2, 2.2, 1, near: 180, far: 520), s.colossus(13.4, 2.6, 14000)]
    default: return nil
    }
}

func film(_ place: Place, _ index: Int) -> [Cut] {
    let s = Stage(place: place, side: index % 2 == 0 ? 1 : -1), kind = (index / 2) % 3
    if let own = planetFilm(place.name, s) { return own }
    switch place.film {
    case .world, .hole:
        switch kind {
        case 0: return [s.move(0, 4, transit), s.circle(4, 2.5, 1, near: 230, far: 620), s.move(6.5, 1.8, skim), s.move(8.3, 2.2, godview), s.move(10.5, 3, lookback), s.move(13.5, 2.5, vanish, -1)]
        case 1: return [s.move(0, 4.2, arrival), s.sweep(4.2, 2.3, 1), s.move(6.5, 2, nose), s.circle(8.5, 2.5, -1, near: 170, far: 420, lens: 0.88), s.move(11, 2.5, lookback, -1), s.move(13.5, 2.5, vanish)]
        default: return [s.move(0, 3.6, crane), s.circle(3.6, 2.6, -1, near: 260, far: 900), s.move(6.2, 1.9, skim, -1), s.sweep(8.1, 2.4, -1), s.circle(10.5, 2.5, 1, near: 240, far: 560), s.move(13, 3, farewell)]
        }
    case .sun:
        switch kind {
        case 0: return [s.move(0, 4, transit), s.circle(4, 3, -1, near: 240, far: 700), s.move(7, 1.8, nose), s.sweep(8.8, 2.4, 1), s.move(11.2, 2.3, lookback), s.move(13.5, 2.5, vanish)]
        case 1: return [s.move(0, 4.2, arrival, -1), s.circle(4.2, 2.6, 1, near: 200, far: 640), s.move(6.8, 2, skim), s.circle(8.8, 2.6, -1, near: 180, far: 380, lens: 0.86), s.move(11.4, 4.6, farewell)]
        default: return [s.move(0, 3.6, crane, -1), s.sweep(3.6, 2.6, 1), s.circle(6.2, 2.6, 1, near: 170, far: 420, lens: 0.86), s.move(8.8, 2, godview), s.circle(10.8, 2.6, -1, near: 260, far: 700), s.move(13.4, 2.6, vanish)]
        }
    case .cloud:
        switch kind {
        case 0: return [s.move(0, 4.2, arrival), s.move(4.2, 2.6, godview), s.move(6.8, 2.6, skim, -1), s.circle(9.4, 3.2, 1, near: 220, far: 700), s.move(12.6, 3.4, vanish, -1)]
        case 1: return [s.move(0, 3.4, crane), s.sweep(3.4, 2.6, 1), s.circle(6, 3, -1, near: 180, far: 460, lens: 0.84), s.move(9, 2, nose), s.move(11, 2.2, slingshot), s.move(13.2, 2.8, vanish)]
        default: return [s.move(0, 3.2, skim), s.circle(3.2, 3.2, -1, near: 240, far: 800), s.move(6.4, 2.8, arrival, -1), s.move(9.2, 2.4, slingshot), s.move(11.6, 1.8, godview, -1), s.move(13.4, 2.6, vanish)]
        }
    case .spiral:
        return kind == 0 ? [s.move(0, 4.4, transit), s.circle(4.4, 3.2, 1, near: 240, far: 800), s.move(7.6, 2.2, skim, -1), s.move(9.8, 3, crane), s.move(12.8, 3.2, vanish)]
            : kind == 1 ? [s.move(0, 3.8, crane), s.circle(3.8, 3, -1, near: 260, far: 900), s.move(6.8, 2.2, nose), s.sweep(9, 2.8, 1), s.move(11.8, 4.2, vanish, -1)]
            : [s.move(0, 4.2, arrival), s.circle(4.2, 3, 1, near: 200, far: 640), s.move(7.2, 2.4, skim), s.move(9.6, 2.4, godview), s.circle(12, 4, -1, near: 260, far: 1600)]
    case .stones:
        return kind != 1 ? [s.move(0, 3.4, skim), s.move(3.4, 2.4, nose), s.circle(5.8, 2.6, 1, near: 200, far: 480), s.sweep(8.4, 2.2, -1), s.move(10.6, 2, slingshot), s.move(12.6, 3.4, crane, -1)]
            : [s.move(0, 3.6, arrival, -1), s.move(3.6, 2, skim, -1), s.circle(5.6, 2.6, 1, near: 180, far: 400, lens: 0.84), s.move(8.2, 2.4, nose, -1), s.move(10.6, 2, godview), s.move(12.6, 3.4, vanish)]
    case .last:
        return [s.move(0, 4, transit), s.circle(4, 3, 1, near: 260, far: 760), s.move(7, 3, skim),
                s.move(10, 6, [Key(t: 0, eye: Point(50, 30, 200), look: Point(0, 0, -200), lens: 0.8), Key(t: 0.4, eye: Point(80, 70, 700), look: Point(0, 0, -200), body: 0.3, lens: 0.66),
                               Key(t: 0.75, eye: Point(100, 160, 3000), body: 0.6, lens: 0.56), Key(t: 1, eye: Point(120, 300, 12000), body: 0.8, lens: 0.5)])]
    }
}
