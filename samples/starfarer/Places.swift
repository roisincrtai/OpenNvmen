import Foundation
import simd
import NvmenEffects
import StarfarerCore

struct Heavenly {
    var kind: HeavenlyBody.Kind
    var from: Point
    var to: Point
    var radius: Float
    var colour: Point
    var second = Point(0.5, 0.5, 0.5)
    var axis = Point(0.2, 0.95, 0.1)
    var ring = SIMD2<Float>(0, 0)
    var spin: Float = 0.004

    func offset(_ u: Float) -> Point { from + (to - from) * u }

    func seen(from ship: Point, _ u: Float, _ time: Float) -> HeavenlyBody {
        HeavenlyBody(kind: kind, position: ship + offset(u), radius: radius, colour: colour, second: second, axis: axis, turn: time * spin, ring: ring)
    }
}

struct Place {
    var name: String
    var kin: String
    var first: Act
    var second: Act? = nil
    var bodies: [Heavenly] = []
    var shots: [Cut]
    var origin: Int? = nil
    var field: Field? = nil
}

struct Field {
    var count: Int
    var flat: Float
    var ice = false
}

func empty(speed: Float = 420, stars: Float = 1.1, exposure: Float = 1, sun: Float = 7.5, fill: Point = Point(0.4, 0.44, 0.6), toward: Point? = nil, colour: Point = Point(1, 0.92, 0.82), disc: Float = 1, band: Float = 1) -> Act {
    Act(name: "", speed: speed, coverage: 0, floor: -90000, thickness: 1000, density: 1e-9, glow: 0, inner: Point(1, 1, 1), outer: Point(1, 1, 1), dust: Point(0, 0, 0), fill: fill, sun: sun, exposure: exposure,
        stars: stars, sunward: toward.map { simd_normalize($0) }, sunColour: colour, disc: disc, band: band, empty: true)
}

func gas(_ inner: Point, _ outer: Point, _ dust: Point, cover: Float = 0.28, floor: Float = -1100, thick: Float = 1700, density: Float = 1 / 1250, glow: Float = 0.85, speed: Float = 420, sun: Float = 7.5, exposure: Float = 1,
         fill: Point, seed: Float, toward: Point? = nil, colour: Point = Point(1, 0.9, 0.78), disc: Float = 1, storm: Float = 0, lamps: [Point]? = nil, stars: Float = 1.1, band: Float = 1) -> Act {
    Act(name: "", speed: speed, coverage: cover, floor: floor, thickness: thick, density: density, glow: glow, inner: inner, outer: outer, dust: dust, fill: fill, sun: sun, exposure: exposure, stars: stars, storm: storm,
        seed: seed, sunward: toward.map { simd_normalize($0) }, sunColour: colour, disc: disc, band: band, lamps: lamps)
}

func borrowed(_ from: Double, _ bars: Double, at: Double = 0) -> [Cut] {
    original.filter { $0.bar >= from && $0.bar < from + bars }.map { Cut(bar: $0.bar - from + at, bars: $0.bars, shot: $0.shot) }
}

func worldShots(_ m: Float, last: Int = 0, near: Float = 1) -> [Cut] {
    [
        Cut(bar: 0, bars: 4, shot: .toward(body: 0, back: (560 * near, 430 * near), side: (150 * m, 70 * m), rise: (84, 48), lens: 0.8)),
        Cut(bar: 4, bars: 3, shot: .ride(from: Point(-290 * m, 34, -70), to: Point(-230 * m, 20, 110), look: Point(0, 0, 6), lookTo: Point(0, 0, 0), lens: 0.64)),
        Cut(bar: 7, bars: 3, shot: .toward(body: last, back: (390, 320), side: (-96 * m, -40 * m), rise: (44, 30), lens: 0.62)),
        Cut(bar: 10, bars: 2.5, shot: .stand(ahead: 3.3, aside: -64 * m, above: 28, lens: 0.8)),
        Cut(bar: 12.5, bars: 3.5, shot: .toward(body: 0, back: (330, 940), side: (44 * m, 120 * m), rise: (30, 120), lens: 0.72)),
    ]
}

func sunShots(_ m: Float, last: Int = 0) -> [Cut] {
    [
        Cut(bar: 0, bars: 4, shot: .toward(body: 0, back: (680, 440), side: (-110 * m, 90 * m), rise: (46, 40), lens: 0.95)),
        Cut(bar: 4, bars: 2.5, shot: .ride(from: Point(30 * m, 21, 38), to: Point(23 * m, 17, 6), look: Point(3 * m, 6, -80), lookTo: Point(0, 4, -160), lens: 0.86)),
        Cut(bar: 6.5, bars: 3, shot: .toward(body: last, back: (430, 350), side: (130 * m, 60 * m), rise: (-34, 22), lens: 0.72)),
        Cut(bar: 9.5, bars: 3, shot: .ride(from: Point(-104 * m, -46, -250), to: Point(-60 * m, -26, -200), look: Point(0, 0, 0), lookTo: Point(0, 0, 20), lens: 0.78)),
        Cut(bar: 12.5, bars: 3.5, shot: .toward(body: 0, back: (300, 820), side: (-40 * m, -120 * m), rise: (24, 96), lens: 0.8)),
    ]
}

func cloudShots(_ m: Float) -> [Cut] {
    [
        Cut(bar: 0, bars: 3.5, shot: .ride(from: Point(170 * m, 120, 560), to: Point(96 * m, 60, 330), look: Point(0, 0, -160), lookTo: Point(0, 0, -80), lens: 0.7)),
        Cut(bar: 3.5, bars: 3, shot: .ride(from: Point(-310 * m, 30, -90), to: Point(-240 * m, 14, 110), look: Point(0, 0, 6), lookTo: Point(0, 0, 0), lens: 0.64)),
        Cut(bar: 6.5, bars: 3, shot: .ride(from: Point(70 * m, 540, 260), to: Point(20 * m, 380, 40), look: Point(0, 0, -70), lookTo: Point(0, 0, -30), lens: 0.74)),
        Cut(bar: 9.5, bars: 2.5, shot: .stand(ahead: 3.4, aside: 72 * m, above: -24, lens: 0.76)),
        Cut(bar: 12, bars: 4, shot: .ride(from: Point(-330 * m, 110, 340), to: Point(-460 * m, 190, 240), look: Point(0, 0, -140), lookTo: Point(0, 0, -200), lens: 0.72)),
    ]
}

func galaxyShots(_ m: Float) -> [Cut] {
    [
        Cut(bar: 0, bars: 5, shot: .toward(body: 0, back: (760, 540), side: (190 * m, 110 * m), rise: (-60, -30), lens: 0.86)),
        Cut(bar: 5, bars: 2.5, shot: .ride(from: Point(250 * m, 20, -130), to: Point(210 * m, 50, 60), look: Point(0, 0, -20), lookTo: Point(0, 0, 0), lens: 0.6)),
        Cut(bar: 7.5, bars: 4, shot: .toward(body: 0, back: (420, 360), side: (-100 * m, 40 * m), rise: (50, 66), lens: 0.6)),
        Cut(bar: 11.5, bars: 4.5, shot: .toward(body: 0, back: (300, 1100), side: (30 * m, 150 * m), rise: (20, -90), lens: 0.86)),
    ]
}

func stoneShots(_ m: Float) -> [Cut] {
    [
        Cut(bar: 0, bars: 3, shot: .ride(from: Point(26 * m, 52, 300), to: Point(-64 * m, 34, 230), look: Point(0, 6, -160), lookTo: Point(0, 0, -140), lens: 0.86)),
        Cut(bar: 3, bars: 3, shot: .ride(from: Point(0, 13.5, -34), to: Point(0, 12.5, -40), look: Point(20 * m, 0, -400), lookTo: Point(-14 * m, 4, -400), lens: 1.0)),
        Cut(bar: 6, bars: 2, shot: .stand(ahead: 3.1, aside: 58 * m, above: 36, lens: 0.82)),
        Cut(bar: 8, bars: 3, shot: .ride(from: Point(230 * m, 26, -20), to: Point(170 * m, 60, 180), look: Point(0, 0, 0), lookTo: Point(0, 0, -40), lens: 0.74)),
        Cut(bar: 11, bars: 2, shot: .ride(from: Point(-104 * m, -46, -250), to: Point(-60 * m, -26, -200), look: Point(0, 0, 0), lookTo: Point(0, 0, 20), lens: 0.78)),
        Cut(bar: 13, bars: 3, shot: .ride(from: Point(-34 * m, -26, 250), to: Point(60 * m, 70, 420), look: Point(0, 0, -160), lookTo: Point(0, 0, -160), lens: 0.94)),
    ]
}

func worldShotsB(_ m: Float, last: Int = 0) -> [Cut] {
    [
        Cut(bar: 0, bars: 4, shot: .toward(body: 0, back: (330, 620), side: (210 * m, -90 * m), rise: (-60, 50), lens: 0.86)),
        Cut(bar: 4, bars: 3, shot: .ride(from: Point(130 * m, 52, -430), to: Point(70 * m, 26, -270), look: Point(0, 0, 40), lookTo: Point(0, 0, 10), lens: 0.66)),
        Cut(bar: 7, bars: 3.5, shot: .toward(body: last, back: (520, 380), side: (70 * m, 150 * m), rise: (110, 46), lens: 0.7)),
        Cut(bar: 10.5, bars: 2, shot: .ride(from: Point(-62 * m, -30, 215), to: Point(-88 * m, -18, 160), look: Point(0, 6, -120), lookTo: Point(0, 6, -150), lens: 0.8)),
        Cut(bar: 12.5, bars: 3.5, shot: .ride(from: Point(180 * m, 60, 300), to: Point(90 * m, 190, 820), look: Point(0, 0, -100), lookTo: Point(0, 20, -420), lens: 0.78)),
    ]
}

func sunShotsB(_ m: Float, last: Int = 0) -> [Cut] {
    [
        Cut(bar: 0, bars: 4, shot: .toward(body: 0, back: (900, 610), side: (170 * m, 30 * m), rise: (-80, 60), lens: 0.86)),
        Cut(bar: 4, bars: 3, shot: .ride(from: Point(260 * m, 24, 120), to: Point(230 * m, 60, -110), look: Point(0, 0, 0), lookTo: Point(0, 0, -10), lens: 0.62)),
        Cut(bar: 7, bars: 3, shot: .toward(body: 0, back: (250, 210), side: (-60 * m, 50 * m), rise: (56, 40), lens: 0.98)),
        Cut(bar: 10, bars: 2.5, shot: .stand(ahead: 3.2, aside: 70 * m, above: 30, lens: 0.78)),
        Cut(bar: 12.5, bars: 3.5, shot: .toward(body: last, back: (420, 1000), side: (60 * m, 210 * m), rise: (40, 150), lens: 0.74)),
    ]
}

func cloudShotsB(_ m: Float) -> [Cut] {
    [
        Cut(bar: 0, bars: 4, shot: .ride(from: Point(40 * m, 300, 520), to: Point(10 * m, 120, 360), look: Point(0, 0, -240), lookTo: Point(0, 0, -160), lens: 0.86)),
        Cut(bar: 4, bars: 3, shot: .ride(from: Point(150 * m, 40, -400), to: Point(60 * m, 74, -290), look: Point(0, 0, 30), lookTo: Point(0, 0, 10), lens: 0.68)),
        Cut(bar: 7, bars: 2.5, shot: .stand(ahead: 3.5, aside: -80 * m, above: 44, lens: 0.72)),
        Cut(bar: 9.5, bars: 3, shot: .ride(from: Point(30 * m, 21, 38), to: Point(23 * m, 17, 6), look: Point(3 * m, 6, -80), lookTo: Point(0, 4, -160), lens: 0.88)),
        Cut(bar: 12.5, bars: 3.5, shot: .ride(from: Point(290 * m, -30, 60), to: Point(380 * m, 150, 420), look: Point(0, 0, -40), lookTo: Point(0, 0, -260), lens: 0.74)),
    ]
}

func galaxyShotsB(_ m: Float) -> [Cut] {
    [
        Cut(bar: 0, bars: 4.5, shot: .toward(body: 0, back: (380, 620), side: (-160 * m, -90 * m), rise: (70, -20), lens: 0.8)),
        Cut(bar: 4.5, bars: 3, shot: .ride(from: Point(-120 * m, 60, 420), to: Point(-60 * m, 30, 270), look: Point(0, 0, -160), lookTo: Point(0, 0, -100), lens: 0.7)),
        Cut(bar: 7.5, bars: 4, shot: .toward(body: 0, back: (1000, 760), side: (240 * m, 160 * m), rise: (120, 70), lens: 0.94)),
        Cut(bar: 11.5, bars: 4.5, shot: .toward(body: 0, back: (260, 900), side: (-36 * m, -170 * m), rise: (-26, 120), lens: 0.78)),
    ]
}

let holeUnder = Heavenly(kind: .hole, from: Point(-3000, -5400, -50000), to: Point(10500, -5800, 12000), radius: 2700, colour: Point(1.0, 0.66, 0.36), axis: Point(0.10, 0.985, 0.14))

func holeShots(_ m: Float) -> [Cut] {
    [
        Cut(bar: 0, bars: 4.5, shot: .toward(body: 0, back: (760, 520), side: (170 * m, 80 * m), rise: (90, 70), lens: 0.8)),
        Cut(bar: 4.5, bars: 2.5, shot: .ride(from: Point(-90 * m, 84, 330), to: Point(-150 * m, 110, 250), look: Point(20 * m, -40, -200), lookTo: Point(30 * m, -50, -160), lens: 0.86)),
        Cut(bar: 7, bars: 3, shot: .toward(body: 0, back: (420, 340), side: (-90 * m, 30 * m), rise: (70, 90), lens: 0.9)),
        Cut(bar: 10, bars: 3.5, shot: .ride(from: Point(-250 * m, 200, 170), to: Point(-280 * m, 170, 20), look: Point(20 * m, -30, -50), lookTo: Point(30 * m, -30, -10), lens: 0.98)),
        Cut(bar: 13.5, bars: 2.5, shot: .toward(body: 0, back: (460, 900), side: (-60 * m, -160 * m), rise: (110, 260), lens: 0.9)),
    ]
}

let sunlike = Point(1.0, 0.86, 0.66), orange = Point(1.0, 0.62, 0.32), red = Point(1.0, 0.27, 0.10), blueWhite = Point(0.66, 0.80, 1.0)
let sky = Point(0.24, 0.50, 1.0)
let rosy: [Point] = [Point(1.0, 0.42, 0.55) * 2.6, Point(1.0, 0.75, 0.62) * 2.3, Point(1.0, 0.34, 0.62) * 2.0, Point(0.72, 0.62, 1.0) * 1.7]

let atlas: [Place] = [
    Place(name: "EARTH", kin: "Planet  ·  the Solar System", first: empty(speed: 300, stars: 0.9, exposure: 1, fill: Point(0.36, 0.5, 0.86), toward: Point(-0.62, 0.62, 0.48)),
          bodies: [Heavenly(kind: .ocean, from: Point(5200, -12800, -13500), to: Point(9000, -13800, -17500), radius: 12200, colour: Point(0.006, 0.036, 0.10), second: sky, axis: Point(0.38, 0.92, 0.08), spin: 0.002),
                   Heavenly(kind: .moon, from: Point(-24000, 9000, -52000), to: Point(-23000, 9600, -50000), radius: 1500, colour: Point(0.15, 0.14, 0.13), second: Point(0.44, 0.43, 0.41))],
          shots: [Cut(bar: 0, bars: 4.5, shot: .toward(body: 0, back: (900, 560), side: (230, 130), rise: (130, 84), lens: 0.9))] + worldShots(1, last: 1).dropFirst().map { $0.bar == 4 ? Cut(bar: 4.5, bars: 2.5, shot: $0.shot) : $0 }),
    Place(name: "THE MOON", kin: "Moon of Earth", first: empty(speed: 360, fill: Point(0.42, 0.44, 0.5), toward: Point(0.82, 0.32, 0.30)),
          bodies: [Heavenly(kind: .moon, from: Point(-9000, -5200, -17000), to: Point(-8000, -4600, -11500), radius: 7400, colour: Point(0.13, 0.125, 0.12), second: Point(0.42, 0.41, 0.39), spin: 0.001),
                   Heavenly(kind: .ocean, from: Point(30000, 11000, -56000), to: Point(30000, 9500, -58000), radius: 4600, colour: Point(0.006, 0.036, 0.10), second: sky)],
          shots: worldShots(-1, last: 1)),
    Place(name: "MARS", kin: "Planet  ·  the Solar System", first: empty(speed: 380, fill: Point(0.66, 0.44, 0.34), toward: Point(-0.72, 0.30, 0.42)),
          bodies: [Heavenly(kind: .moon, from: Point(15000, -5000, -22000), to: Point(12500, -4200, -15500), radius: 9400, colour: Point(0.17, 0.062, 0.028), second: Point(0.66, 0.32, 0.17), axis: Point(0.42, 0.9, 0.1), spin: 0.002)],
          shots: worldShots(1)),
    Place(name: "THE ASTEROID BELT", kin: "Between Mars and Jupiter", first: liked[2], second: liked[3], shots: borrowed(16, 16), origin: 2, field: Field(count: 15000, flat: 0.42)),
    Place(name: "JUPITER", kin: "Gas giant  ·  the Solar System", first: empty(speed: 420, fill: Point(0.62, 0.52, 0.42), toward: Point(0.72, 0.34, 0.50)),
          bodies: [Heavenly(kind: .giant, from: Point(-22000, -3500, -31000), to: Point(-19000, -2600, -24500), radius: 15500, colour: Point(0.76, 0.60, 0.44), second: Point(0.40, 0.20, 0.11), axis: Point(0.08, 0.99, 0.05), spin: 0.006),
                   Heavenly(kind: .moon, from: Point(21000, 5200, -47000), to: Point(19500, 5000, -46000), radius: 1900, colour: Point(0.52, 0.40, 0.14), second: Point(0.80, 0.70, 0.36))],
          shots: worldShots(1, last: 1)),
    Place(name: "SATURN", kin: "Ringed giant  ·  the Solar System", first: empty(speed: 420, fill: Point(0.6, 0.52, 0.4), toward: Point(0.62, 0.52, 0.58)),
          bodies: [Heavenly(kind: .giant, from: Point(-17000, 1500, -38000), to: Point(-14500, 1800, -30000), radius: 9800, colour: Point(0.82, 0.68, 0.46), second: Point(0.56, 0.40, 0.24), axis: Point(0.36, 0.90, 0.24), ring: SIMD2(1.32, 2.36), spin: 0.006),
                   Heavenly(kind: .moon, from: Point(24000, 9000, -52000), to: Point(23000, 9000, -51000), radius: 1700, colour: Point(0.55, 0.40, 0.20), second: Point(0.70, 0.55, 0.32))],
          shots: worldShots(-1, last: 0)),
    Place(name: "THE RINGS OF SATURN", kin: "Ice and dust, a few metres thick", first: empty(speed: 360, fill: Point(0.62, 0.55, 0.46), toward: Point(0.70, 0.40, 0.45)),
          bodies: [Heavenly(kind: .giant, from: Point(-27000, 700, -31000), to: Point(-26000, 700, -28000), radius: 15000, colour: Point(0.82, 0.68, 0.46), second: Point(0.56, 0.40, 0.24), axis: Point(0.035, 0.999, 0.02), ring: SIMD2(1.32, 3.4), spin: 0.004)],
          shots: [Cut(bar: 0, bars: 3.5, shot: .toward(body: 0, back: (420, 330), side: (110, 60), rise: (40, 26), lens: 0.9))] + stoneShots(1).dropFirst().map { $0.bar == 3 ? Cut(bar: 3.5, bars: 2.5, shot: $0.shot) : $0 }, field: Field(count: 13000, flat: 0.05, ice: true)),
    Place(name: "NEPTUNE", kin: "Ice giant  ·  the Solar System", first: empty(speed: 320, exposure: 1.1, sun: 6.5, fill: Point(0.28, 0.42, 0.9), toward: Point(-0.72, 0.26, 0.52)),
          bodies: [Heavenly(kind: .giant, from: Point(18000, -2500, -27000), to: Point(15000, -1800, -20500), radius: 11500, colour: Point(0.16, 0.34, 0.86), second: Point(0.08, 0.20, 0.62), axis: Point(0.46, 0.88, 0.1), ring: SIMD2(0, 0), spin: 0.005),
                   Heavenly(kind: .moon, from: Point(-19000, 7000, -44000), to: Point(-18000, 7000, -43000), radius: 1800, colour: Point(0.55, 0.46, 0.44), second: Point(0.80, 0.76, 0.74))],
          shots: worldShots(1, last: 1)),
    Place(name: "THE KUIPER BELT", kin: "Where the Solar System ends", first: gas(Point(0.35, 0.45, 0.8), Point(0.14, 0.32, 0.6), Point(0.36, 0.42, 0.55), cover: 0.05, floor: -5200, thick: 2400, density: 1 / 2600, glow: 0.4, speed: 380, sun: 7, exposure: 1.1, fill: Point(0.36, 0.44, 0.62), seed: 9.1),
          shots: stoneShots(-1), field: Field(count: 10000, flat: 0.42, ice: true)),
    Place(name: "INTERSTELLAR SPACE", kin: "Between the stars", first: liked[4],
          shots: [Cut(bar: 0, bars: 5, shot: original[12].shot), Cut(bar: 5, bars: 5, shot: original[13].shot)] + galaxyRide, origin: 4),
    Place(name: "ALPHA CENTAURI", kin: "The nearest star system  ·  4.4 light-years", first: empty(speed: 440, fill: Point(0.72, 0.6, 0.46), toward: Point(-15000, 2400, -30000), colour: Point(1, 0.9, 0.74), disc: 0),
          bodies: [Heavenly(kind: .star, from: Point(-15000, 2400, -36000), to: Point(-15500, 2600, -27000), radius: 5200, colour: sunlike),
                   Heavenly(kind: .star, from: Point(17000, 6500, -66000), to: Point(17500, 6800, -60000), radius: 3400, colour: orange)],
          shots: sunShots(1, last: 1)),
    Place(name: "PROXIMA CENTAURI", kin: "Red dwarf  ·  4.2 light-years, the nearest of all", first: gas(Point(1.0, 0.24, 0.12), Point(0.5, 0.16, 0.12), Point(0.6, 0.28, 0.18), cover: 0.12, floor: -2600, thick: 1700, density: 1 / 1500, glow: 0.6, speed: 420, sun: 6.5, exposure: 1.1, fill: Point(0.8, 0.3, 0.2), seed: 12.4, toward: Point(12000, 5200, -26000), colour: Point(1, 0.42, 0.24), disc: 0),
          bodies: [Heavenly(kind: .star, from: Point(13000, 5200, -32000), to: Point(11000, 4600, -22000), radius: 6800, colour: red)], shots: sunShots(1)),
    Place(name: "PROXIMA B", kin: "Planet of Proxima Centauri", first: empty(speed: 320, exposure: 1.2, sun: 6, fill: Point(0.6, 0.26, 0.2), toward: Point(24000, 6000, -30000), colour: Point(1, 0.46, 0.28), disc: 0),
          bodies: [Heavenly(kind: .ocean, from: Point(-13000, -6000, -19000), to: Point(-11500, -5600, -14000), radius: 9200, colour: Point(0.03, 0.03, 0.045), second: Point(0.9, 0.42, 0.30), axis: Point(-0.2, 0.96, 0.2), spin: 0.001),
                   Heavenly(kind: .star, from: Point(24000, 6000, -40000), to: Point(24000, 6000, -40000), radius: 3600, colour: red)],
          shots: worldShots(-1, last: 1)),
    Place(name: "SIRIUS", kin: "Binary star  ·  Canis Major  ·  8.6 light-years", first: empty(speed: 460, exposure: 0.95, fill: Point(0.5, 0.62, 1.0), toward: Point(-14000, 5000, -30000), colour: Point(0.78, 0.88, 1), disc: 0),
          bodies: [Heavenly(kind: .star, from: Point(-15000, 4800, -36000), to: Point(-14000, 5000, -26000), radius: 7600, colour: blueWhite),
                   Heavenly(kind: .star, from: Point(19000, 2000, -52000), to: Point(17000, 2500, -47000), radius: 420, colour: Point(0.86, 0.92, 1.0))],
          shots: sunShots(1, last: 1)),
    Place(name: "THE PLEIADES", kin: "Star cluster  ·  Taurus  ·  440 light-years", first: gas(Point(0.28, 0.44, 1.0), Point(0.20, 0.50, 1.0), Point(0.34, 0.44, 0.62), cover: 0.24, floor: -1700, glow: 0.9, speed: 300, fill: Point(0.36, 0.5, 0.95), seed: 21.3, colour: Point(0.8, 0.88, 1), lamps: [blueWhite * 2.6, blueWhite * 2.2, blueWhite * 2.0, blueWhite * 1.8]),
          bodies: [(-9000, 5200, -42000, 620), (4000, 7400, -46000, 520), (12000, 4200, -52000, 560), (-2000, 3200, -56000, 440), (-17000, 8600, -52000, 420)].map { Heavenly(kind: .star, from: Point($0.0, $0.1, $0.2), to: Point($0.0, $0.1, $0.2 + 6000), radius: $0.3, colour: Point(0.62, 0.78, 1.0)) },
          shots: cloudShots(1)),
    Place(name: "BETELGEUSE", kin: "Red supergiant  ·  Orion", first: empty(speed: 460, exposure: 0.95, fill: Point(0.86, 0.38, 0.2), toward: Point(-30000, 3000, -30000), colour: Point(1, 0.55, 0.32), disc: 0),
          bodies: [Heavenly(kind: .star, from: Point(-44000, 1000, -46000), to: Point(-41000, 1200, -36000), radius: 34000, colour: Point(1.0, 0.36, 0.13), spin: 0.001)],
          shots: sunShots(-1)),
    Place(name: "THE ORION NEBULA", kin: "Stellar nursery  ·  1,340 light-years", first: liked[0], second: liked[1], shots: borrowed(0, 16), origin: 0),
    Place(name: "THE HORSEHEAD NEBULA", kin: "Dark nebula  ·  Orion", first: gas(Point(0.95, 0.16, 0.24), Point(0.62, 0.12, 0.26), Point(0.24, 0.13, 0.10), cover: 0.40, floor: -1500, thick: 2300, density: 1 / 820, glow: 0.5, speed: 340, sun: 8.5, exposure: 1.1, fill: Point(0.7, 0.3, 0.34), seed: 31.8, toward: Point(0.35, 0.42, -0.84)),
          shots: cloudShots(-1)),
    Place(name: "THE ROSETTE NEBULA", kin: "Emission nebula  ·  Monoceros  ·  5,200 light-years", first: gas(Point(1.0, 0.18, 0.40), Point(0.95, 0.40, 0.66), Point(0.78, 0.40, 0.42), cover: 0.36, floor: -1000, thick: 2100, density: 1 / 1150, glow: 1.0, speed: 360, fill: Point(0.95, 0.46, 0.66), seed: 42.6, lamps: rosy),
          shots: cloudShots(1)),
    Place(name: "THE CRAB NEBULA", kin: "Remains of the supernova of 1054  ·  Taurus", first: liked[5], shots: borrowed(40, 8) + [
        Cut(bar: 8, bars: 2.5, shot: .ride(from: Point(230, 60, 60), to: Point(200, 20, -140), look: Point(0, 0, 0), lookTo: Point(0, 0, 0), lens: 0.66)),
        Cut(bar: 10.5, bars: 2.5, shot: .stand(ahead: 3.2, aside: -70, above: 30, lens: 0.8)),
        Cut(bar: 13, bars: 3, shot: .ride(from: Point(110, 90, 380), to: Point(-120, 130, 520), look: Point(0, 0, -160), lookTo: Point(0, 0, -200), lens: 0.8))], origin: 5),
    Place(name: "THE EAGLE NEBULA", kin: "The Pillars of Creation  ·  Serpens", first: gas(Point(0.96, 0.50, 0.20), Point(0.12, 0.56, 0.60), Point(0.74, 0.50, 0.28), cover: 0.42, floor: -2300, thick: 3000, density: 1 / 900, glow: 0.85, speed: 380, sun: 8.5, fill: Point(0.6, 0.6, 0.56), seed: 55.2, lamps: [Point(0.6, 0.9, 1.0) * 2.4, Point(1, 0.8, 0.5) * 2.4, Point(0.5, 0.9, 0.95) * 2, Point(1, 0.7, 0.45) * 1.8]),
          shots: cloudShots(-1)),
    Place(name: "THE LAGOON NEBULA", kin: "Emission nebula  ·  Sagittarius", first: gas(Point(1.0, 0.30, 0.52), Point(0.42, 0.44, 0.95), Point(0.70, 0.42, 0.50), cover: 0.27, floor: -900, thick: 1500, glow: 0.95, speed: 420, fill: Point(0.8, 0.5, 0.8), seed: 63.9, lamps: rosy), shots: cloudShots(1)),
    Place(name: "THE CARINA NEBULA", kin: "Emission nebula  ·  Carina  ·  8,500 light-years", first: liked[6], second: liked[7], shots: borrowed(48, 16), origin: 6),
    Place(name: "THE HELIX NEBULA", kin: "The last breath of a star like the Sun  ·  Aquarius", first: gas(Point(1.0, 0.30, 0.16), Point(0.10, 0.62, 0.72), Point(0.5, 0.42, 0.36), cover: 0.22, floor: -1800, thick: 1900, density: 1 / 1500, glow: 0.95, speed: 280, sun: 6.5, fill: Point(0.4, 0.66, 0.7), seed: 71.5, toward: Point(6000, 5000, -30000), colour: Point(0.86, 0.94, 1), disc: 0),
          bodies: [Heavenly(kind: .star, from: Point(7000, 5600, -40000), to: Point(6000, 5000, -34000), radius: 520, colour: Point(0.84, 0.93, 1.0))], shots: cloudShots(-1)),
    Place(name: "OMEGA CENTAURI", kin: "Globular cluster  ·  ten million stars", first: empty(speed: 380, stars: 0.8, fill: Point(0.7, 0.62, 0.5), toward: Point(0.3, 0.5, 0.8), disc: 0),
          bodies: [Heavenly(kind: .cluster, from: Point(-9000, 4200, -40000), to: Point(-7000, 3600, -27000), radius: 19000, colour: Point(1.0, 0.84, 0.62), second: Point(1.0, 0.55, 0.32))], shots: galaxyShots(1)),
    Place(name: "THE BELT OF VEGA", kin: "Debris belt  ·  Lyra  ·  25 light-years", first: gas(Point(0.42, 0.5, 0.9), Point(0.2, 0.44, 0.8), Point(0.5, 0.46, 0.46), cover: 0.08, floor: -4600, thick: 2400, density: 1 / 2200, glow: 0.5, speed: 420, sun: 8.5, fill: Point(0.42, 0.48, 0.62), seed: 82.2, toward: Point(-12000, 5200, -26000), colour: Point(0.82, 0.90, 1), disc: 0),
          bodies: [Heavenly(kind: .star, from: Point(-14000, 5600, -40000), to: Point(-13000, 5400, -34000), radius: 3600, colour: Point(0.72, 0.84, 1.0))], shots: stoneShots(1), field: Field(count: 12000, flat: 0.34)),
    Place(name: "TRAPPIST-1", kin: "Seven planets around one red dwarf  ·  Aquarius", first: empty(speed: 400, exposure: 1.1, fill: Point(0.7, 0.4, 0.3), toward: Point(-8000, 4200, -30000), colour: Point(1, 0.6, 0.4), disc: 0),
          bodies: [Heavenly(kind: .star, from: Point(-9000, 4600, -44000), to: Point(-8000, 4200, -38000), radius: 3000, colour: Point(1.0, 0.34, 0.14)),
                   Heavenly(kind: .ocean, from: Point(12000, -4200, -24000), to: Point(10500, -3800, -19000), radius: 6400, colour: Point(0.01, 0.05, 0.09), second: Point(0.5, 0.6, 0.9), axis: Point(0.1, 0.98, 0.1)),
                   Heavenly(kind: .moon, from: Point(-20000, -5000, -40000), to: Point(-19000, -4800, -38000), radius: 3400, colour: Point(0.22, 0.10, 0.06), second: Point(0.6, 0.4, 0.3)),
                   Heavenly(kind: .moon, from: Point(4200, 6400, -60000), to: Point(4200, 6400, -58000), radius: 1900, colour: Point(0.36, 0.40, 0.44), second: Point(0.7, 0.74, 0.78)),
                   Heavenly(kind: .giant, from: Point(26000, 9000, -70000), to: Point(26000, 9000, -68000), radius: 2800, colour: Point(0.5, 0.6, 0.66), second: Point(0.3, 0.42, 0.5))],
          shots: worldShots(1, last: 1)),
    Place(name: "THE HEART OF THE MILKY WAY", kin: "Centre of our galaxy  ·  26,000 light-years from Earth", first: gas(Point(1.0, 0.62, 0.30), Point(0.95, 0.34, 0.44), Point(0.66, 0.42, 0.28), cover: 0.24, floor: -1500, thick: 1900, density: 1 / 1250, glow: 0.95, speed: 440, fill: Point(0.86, 0.6, 0.42), seed: 88.7, toward: Point(-9000, 4000, -42000), colour: Point(1, 0.82, 0.58), disc: 0, lamps: [Point(1, 0.74, 0.44) * 2.6, Point(1, 0.6, 0.5) * 2.4, Point(1, 0.84, 0.6) * 2.2, Point(0.8, 0.8, 1) * 1.8], stars: 1.7, band: 2.2),
          bodies: [Heavenly(kind: .cluster, from: Point(-10000, 5200, -46000), to: Point(-6000, 4200, -27000), radius: 26000, colour: Point(1.0, 0.80, 0.52), second: Point(1.0, 0.56, 0.34))],
          shots: [Cut(bar: 0, bars: 4.5, shot: .toward(body: 0, back: (700, 480), side: (150, 60), rise: (70, 40), lens: 0.9))] + cloudShots(1).dropFirst().map { $0.bar == 3.5 ? Cut(bar: 4.5, bars: 2, shot: $0.shot) : $0 }),
    Place(name: "SAGITTARIUS A*", kin: "Black hole of four million suns", first: empty(speed: 440, stars: 1.6, fill: Point(0.86, 0.56, 0.36), toward: Point(-2000, -9000, -30000), colour: Point(1, 0.76, 0.5), disc: 0, band: 1.6),
          bodies: [holeUnder], shots: holeShots(1)),
    Place(name: "THE MILKY WAY", kin: "Our galaxy, seen from outside", first: empty(speed: 460, stars: 0.22, fill: Point(0.5, 0.52, 0.7), toward: Point(0.4, 0.5, 0.75), disc: 0, band: 0),
          bodies: [Heavenly(kind: .galaxy, from: Point(2000, -15000, -36000), to: Point(-4000, -14000, -30000), radius: 34000, colour: Point(1.0, 0.80, 0.55), second: Point(0.52, 0.68, 1.0), axis: Point(0.10, 0.86, 0.46), ring: SIMD2(4.2, 1.0))], shots: galaxyShots(1)),
    Place(name: "THE TARANTULA NEBULA", kin: "Large Magellanic Cloud", first: gas(Point(1.0, 0.24, 0.42), Point(0.24, 0.50, 0.85), Point(0.62, 0.40, 0.46), cover: 0.40, floor: -1000, thick: 2300, density: 1 / 950, glow: 0.9, speed: 380, sun: 4.4, exposure: 1.15, fill: Point(0.7, 0.44, 0.76), seed: 96.4, disc: 0.4, storm: 1, lamps: rosy), shots: cloudShots(-1)),
    Place(name: "THE ANDROMEDA GALAXY", kin: "Spiral galaxy  ·  2.5 million light-years", first: empty(speed: 420, stars: 0.25, fill: Point(0.56, 0.54, 0.66), toward: Point(-0.4, 0.5, 0.75), disc: 0, band: 0),
          bodies: [Heavenly(kind: .galaxy, from: Point(-12000, 6000, -52000), to: Point(-9000, 5000, -40000), radius: 36000, colour: Point(1.0, 0.82, 0.60), second: Point(0.58, 0.70, 1.0), axis: Point(0.34, 0.90, 0.30), ring: SIMD2(5.4, 1.25))], shots: galaxyShots(-1)),
    Place(name: "THE WHIRLPOOL GALAXY", kin: "Spiral galaxy  ·  Canes Venatici", first: empty(speed: 420, stars: 0.25, fill: Point(0.5, 0.5, 0.74), toward: Point(0.5, 0.4, 0.75), disc: 0, band: 0),
          bodies: [Heavenly(kind: .galaxy, from: Point(7000, 7000, -52000), to: Point(5000, 6000, -40000), radius: 25000, colour: Point(1.0, 0.76, 0.52), second: Point(0.46, 0.64, 1.0), axis: Point(-0.24, 0.40, 0.88), ring: SIMD2(3.4, 0.9)),
                   Heavenly(kind: .galaxy, from: Point(-20000, 21000, -60000), to: Point(-17000, 18000, -48000), radius: 7000, colour: Point(1.0, 0.74, 0.50), second: Point(0.9, 0.76, 0.62), axis: Point(0.4, 0.5, 0.76), ring: SIMD2(2.0, 1.5))], shots: galaxyShots(1)),
    Place(name: "THE SOMBRERO GALAXY", kin: "Galaxy  ·  Virgo", first: empty(speed: 420, stars: 0.25, fill: Point(0.6, 0.54, 0.5), toward: Point(-0.5, 0.4, 0.75), disc: 0, band: 0),
          bodies: [Heavenly(kind: .galaxy, from: Point(-6000, 3600, -50000), to: Point(-4000, 3000, -38000), radius: 30000, colour: Point(1.0, 0.82, 0.62), second: Point(0.86, 0.80, 0.80), axis: Point(0.14, 0.985, 0.10), ring: SIMD2(6.8, 3.4))], shots: galaxyShots(-1)),
    Place(name: "A NEW WORLD", kin: "It has no name yet", first: empty(speed: 420, fill: Point(0.44, 0.56, 0.86), toward: Point(-26000, 11000, -40000), colour: Point(1, 0.88, 0.72), disc: 0),
          bodies: [Heavenly(kind: .ocean, from: Point(6000, -14500, -21000), to: Point(-2500, -14200, -14000), radius: 12800, colour: Point(0.004, 0.05, 0.10), second: Point(0.26, 0.56, 1.0), axis: Point(-0.3, 0.94, 0.16), ring: SIMD2(0, 0), spin: 0.002),
                   Heavenly(kind: .star, from: Point(-30000, 11000, -56000), to: Point(-30000, 12000, -56000), radius: 2300, colour: sunlike),
                   Heavenly(kind: .moon, from: Point(26000, 9000, -58000), to: Point(25000, 9500, -57000), radius: 1900, colour: Point(0.36, 0.30, 0.28), second: Point(0.66, 0.60, 0.56))],
          shots: worldShots(-1, last: 1)),
    Place(name: "HOMEWARD", kin: "A dawn over the new world", first: empty(speed: 340, fill: Point(0.6, 0.52, 0.66), toward: Point(-6000, 1500, -60000), colour: Point(1, 0.80, 0.58), disc: 0),
          bodies: [Heavenly(kind: .ocean, from: Point(2000, -22600, -11000), to: Point(0, -22000, -12500), radius: 20600, colour: Point(0.004, 0.05, 0.10), second: Point(0.26, 0.56, 1.0), axis: Point(-0.3, 0.94, 0.16), spin: 0.001),
                   Heavenly(kind: .star, from: Point(-7000, -9000, -60000), to: Point(-6000, 5200, -60000), radius: 2300, colour: sunlike)],
          shots: [Cut(bar: 0, bars: 5, shot: .toward(body: 1, back: (420, 520), side: (120, 60), rise: (60, 84), lens: 0.8)),
                  Cut(bar: 5, bars: 4, shot: .ride(from: Point(200, 14, -170), to: Point(250, 40, 60), look: Point(0, 0, -20), lookTo: Point(0, 0, 10), lens: 0.56)),
                  Cut(bar: 9, bars: 7, shot: .ride(from: Point(24, 60, 330), to: Point(60, 170, 1500), look: Point(0, 0, -300), lookTo: Point(0, 40, -1100), lens: 0.7))]),
]

let galaxyRide: [Cut] = [
    Cut(bar: 10, bars: 2.5, shot: .stand(ahead: 3.3, aside: 66, above: -22, lens: 0.78)),
    Cut(bar: 12.5, bars: 3.5, shot: .ride(from: Point(-60, 60, 330), to: Point(-20, 120, 760), look: Point(0, 0, -160), lookTo: Point(0, 0, -300), lens: 0.76)),
]

let cuts: [Cut] = places.enumerated().flatMap { k, place in place.shots.map { Cut(bar: $0.bar + Double(k) * 16, bars: $0.bars, shot: $0.shot) } }

func moon(_ from: Point, _ to: Point, _ radius: Float, _ dark: Point, _ light: Point) -> Heavenly { Heavenly(kind: .moon, from: from, to: to, radius: radius, colour: dark, second: light, axis: Point(0.3, 0.94, 0.1), spin: 0.0015) }
func giant(_ from: Point, _ to: Point, _ radius: Float, _ light: Point, _ dark: Point, _ axis: Point, _ ring: SIMD2<Float> = SIMD2(0, 0)) -> Heavenly { Heavenly(kind: .giant, from: from, to: to, radius: radius, colour: light, second: dark, axis: axis, ring: ring, spin: 0.005) }
func star(_ from: Point, _ to: Point, _ radius: Float, _ colour: Point) -> Heavenly { Heavenly(kind: .star, from: from, to: to, radius: radius, colour: colour) }
func spiral(_ from: Point, _ to: Point, _ radius: Float, _ axis: Point, _ shape: SIMD2<Float>, _ warm: Point = Point(1.0, 0.80, 0.56), _ blue: Point = Point(0.52, 0.68, 1.0)) -> Heavenly { Heavenly(kind: .galaxy, from: from, to: to, radius: radius, colour: warm, second: blue, axis: axis, ring: shape) }

let jupiterCream = Point(0.76, 0.60, 0.44), jupiterRust = Point(0.40, 0.20, 0.11), saturnGold = Point(0.82, 0.68, 0.46), saturnBrown = Point(0.56, 0.40, 0.24)

let wideWorlds: [Place] = [
    Place(name: "VENUS", kin: "Planet  ·  the Solar System", first: empty(speed: 380, fill: Point(0.8, 0.66, 0.44), toward: Point(0.70, 0.40, 0.52), colour: Point(1, 0.95, 0.86)),
          bodies: [giant(Point(-15000, -4200, -24000), Point(-13500, -3800, -18000), 10800, Point(0.90, 0.78, 0.54), Point(0.74, 0.58, 0.34), Point(0.12, 0.98, 0.16))], shots: worldShotsB(1)),
    Place(name: "MERCURY", kin: "The smallest planet  ·  the Solar System", first: empty(speed: 440, sun: 8.5, fill: Point(0.6, 0.5, 0.4), toward: Point(12000, 5000, -30000), disc: 0),
          bodies: [moon(Point(-9000, -5200, -19000), Point(-8200, -4600, -14000), 6200, Point(0.12, 0.10, 0.085), Point(0.40, 0.35, 0.30)), star(Point(15000, 6500, -42000), Point(14500, 6400, -40000), 4200, Point(1, 0.92, 0.76))], shots: worldShotsB(-1, last: 1)),
    Place(name: "THE SUN", kin: "Our star  ·  eight light-minutes from Earth", first: empty(speed: 460, exposure: 0.95, fill: Point(0.86, 0.64, 0.36), toward: Point(20000, 2000, -30000), colour: Point(1, 0.88, 0.66), disc: 0),
          bodies: [star(Point(36000, -2000, -48000), Point(33000, -1500, -35000), 27000, Point(1.0, 0.74, 0.42))], shots: sunShots(-1)),
    Place(name: "CERES", kin: "Dwarf planet of the asteroid belt", first: empty(speed: 320, fill: Point(0.44, 0.44, 0.48), toward: Point(-0.66, 0.42, 0.58)),
          bodies: [moon(Point(9000, -3000, -16000), Point(7600, -2600, -11000), 5200, Point(0.12, 0.12, 0.125), Point(0.36, 0.36, 0.37))], shots: worldShots(1), field: Field(count: 3200, flat: 0.4)),
    Place(name: "IO", kin: "Volcano moon of Jupiter", first: empty(speed: 420, fill: Point(0.7, 0.6, 0.36), toward: Point(0.60, 0.36, 0.60)),
          bodies: [moon(Point(8200, -4200, -17000), Point(7200, -3800, -12000), 5600, Point(0.62, 0.28, 0.06), Point(0.92, 0.80, 0.30)), giant(Point(-34000, 9000, -62000), Point(-33000, 9000, -60000), 21000, jupiterCream, jupiterRust, Point(0.08, 0.99, 0.05))], shots: worldShotsB(1, last: 1)),
    Place(name: "EUROPA", kin: "Ice moon of Jupiter  ·  an ocean beneath", first: empty(speed: 340, fill: Point(0.56, 0.6, 0.7), toward: Point(0.64, 0.40, 0.48)),
          bodies: [moon(Point(-9000, -5000, -17000), Point(-7800, -4600, -12000), 6600, Point(0.50, 0.30, 0.18), Point(0.88, 0.88, 0.86)), giant(Point(36000, 8000, -66000), Point(35000, 8000, -64000), 19000, jupiterCream, jupiterRust, Point(0.08, 0.99, 0.05))], shots: worldShots(-1, last: 1)),
    Place(name: "TITAN", kin: "Hazy moon of Saturn", first: empty(speed: 360, fill: Point(0.8, 0.56, 0.26), toward: Point(-0.66, 0.44, 0.40)),
          bodies: [giant(Point(8800, -5600, -17000), Point(7600, -5200, -12500), 7600, Point(0.86, 0.56, 0.22), Point(0.78, 0.46, 0.16), Point(0.2, 0.96, 0.1)),
                   giant(Point(-32000, 11000, -64000), Point(-31000, 11000, -62000), 11500, saturnGold, saturnBrown, Point(0.30, 0.92, 0.22), SIMD2(1.32, 2.36))], shots: worldShotsB(-1, last: 1)),
    Place(name: "ENCELADUS", kin: "Moon of Saturn  ·  fountains of ice", first: empty(speed: 320, exposure: 0.95, fill: Point(0.62, 0.68, 0.8), toward: Point(0.62, 0.46, 0.54)),
          bodies: [moon(Point(-7600, -3600, -14500), Point(-6600, -3200, -10000), 4700, Point(0.62, 0.72, 0.82), Point(0.95, 0.96, 0.97)), giant(Point(30000, 7000, -60000), Point(29000, 7000, -58000), 13000, saturnGold, saturnBrown, Point(0.20, 0.97, 0.14), SIMD2(1.32, 2.36))], shots: worldShots(1, last: 1)),
    Place(name: "URANUS", kin: "Ice giant, lying on its side", first: empty(speed: 380, fill: Point(0.42, 0.66, 0.72), toward: Point(-0.56, 0.42, 0.62)),
          bodies: [giant(Point(17000, -2200, -30000), Point(14500, -1800, -22500), 10400, Point(0.56, 0.82, 0.86), Point(0.42, 0.72, 0.80), Point(0.94, 0.26, 0.22), SIMD2(1.72, 1.96)), moon(Point(-21000, 7000, -50000), Point(-20000, 7000, -49000), 1500, Point(0.30, 0.29, 0.28), Point(0.56, 0.55, 0.54))], shots: worldShotsB(1, last: 0)),
    Place(name: "TRITON", kin: "Moon of Neptune  ·  it circles backwards", first: empty(speed: 330, fill: Point(0.44, 0.5, 0.74), toward: Point(-0.60, 0.40, 0.54)),
          bodies: [moon(Point(8600, -4400, -16500), Point(7400, -4000, -11800), 5800, Point(0.46, 0.38, 0.36), Point(0.84, 0.80, 0.78)), giant(Point(-33000, 9000, -62000), Point(-32000, 9000, -60000), 15000, Point(0.16, 0.34, 0.86), Point(0.08, 0.20, 0.62), Point(0.46, 0.88, 0.1))], shots: worldShots(-1, last: 1)),
    Place(name: "PLUTO", kin: "Dwarf planet, with its moon Charon", first: empty(speed: 300, exposure: 1.1, sun: 6, fill: Point(0.46, 0.44, 0.5), toward: Point(0.66, 0.36, 0.50)),
          bodies: [moon(Point(-8600, -3600, -16000), Point(-7400, -3200, -11000), 5400, Point(0.24, 0.13, 0.08), Point(0.84, 0.72, 0.58)), moon(Point(16000, 6500, -36000), Point(15500, 6500, -35000), 2700, Point(0.24, 0.23, 0.23), Point(0.50, 0.49, 0.48))], shots: worldShotsB(-1, last: 1)),
    Place(name: "KEPLER-16", kin: "A planet with two suns  ·  245 light-years", first: empty(speed: 400, fill: Point(0.7, 0.54, 0.42), toward: Point(14000, 5000, -34000), colour: Point(1, 0.80, 0.56), disc: 0),
          bodies: [giant(Point(-15000, -5000, -26000), Point(-13500, -4600, -20000), 9400, Point(0.72, 0.66, 0.56), Point(0.46, 0.38, 0.32), Point(0.24, 0.95, 0.12)), star(Point(15000, 6000, -46000), Point(14500, 5800, -44000), 3700, orange), star(Point(24500, 8200, -50000), Point(23800, 8200, -48000), 1500, red)], shots: worldShots(1, last: 1)),
    Place(name: "55 CANCRI E", kin: "A world of lava  ·  41 light-years", first: empty(speed: 440, exposure: 0.95, sun: 8.5, fill: Point(0.86, 0.42, 0.2), toward: Point(-16000, 6000, -26000), colour: Point(1, 0.84, 0.6), disc: 0),
          bodies: [moon(Point(9800, -5200, -17500), Point(8400, -4800, -12400), 7000, Point(0.95, 0.20, 0.03), Point(0.10, 0.06, 0.05)), star(Point(-24000, 8000, -46000), Point(-23000, 8000, -44000), 10500, sunlike)], shots: worldShotsB(1, last: 1)),
    Place(name: "HD 189733 B", kin: "Deep blue giant, where it rains glass  ·  64 light-years", first: empty(speed: 460, fill: Point(0.36, 0.5, 0.95), toward: Point(0.62, 0.42, 0.52), colour: Point(1, 0.88, 0.74)),
          bodies: [giant(Point(-18000, -3200, -28000), Point(-15500, -2800, -21000), 12600, Point(0.12, 0.30, 0.86), Point(0.62, 0.76, 0.95), Point(0.18, 0.97, 0.10)), star(Point(30000, 9000, -70000), Point(30000, 9000, -68000), 3000, orange)], shots: worldShots(-1, last: 1)),
]

let wideStars: [Place] = [
    Place(name: "BARNARD'S STAR", kin: "Red dwarf  ·  6 light-years", first: empty(speed: 420, exposure: 1.05, fill: Point(0.8, 0.34, 0.2), toward: Point(-12000, 3600, -26000), colour: Point(1, 0.46, 0.26), disc: 0),
          bodies: [star(Point(-14000, 3800, -36000), Point(-12500, 3600, -25000), 7200, Point(1.0, 0.30, 0.12)), moon(Point(14000, -3000, -30000), Point(13000, -2800, -27000), 2600, Point(0.16, 0.11, 0.09), Point(0.44, 0.32, 0.26))], shots: sunShotsB(1, last: 1)),
    Place(name: "EPSILON ERIDANI", kin: "Young star with belts of its own  ·  10 light-years", first: gas(Point(0.9, 0.6, 0.36), Point(0.5, 0.36, 0.34), Point(0.5, 0.4, 0.32), cover: 0.06, floor: -4800, thick: 2300, density: 1 / 2300, glow: 0.5, speed: 400, sun: 8, fill: Point(0.6, 0.46, 0.36), seed: 104.3, toward: Point(11000, 5000, -28000), colour: Point(1, 0.78, 0.52), disc: 0),
          bodies: [star(Point(13000, 5600, -42000), Point(12000, 5400, -36000), 3800, orange)], shots: stoneShots(-1), field: Field(count: 11000, flat: 0.3)),
    Place(name: "ARCTURUS", kin: "Orange giant  ·  Boötes  ·  37 light-years", first: empty(speed: 460, exposure: 0.95, fill: Point(0.86, 0.54, 0.3), toward: Point(-30000, 5000, -34000), colour: Point(1, 0.74, 0.46), disc: 0),
          bodies: [star(Point(-36000, 3000, -48000), Point(-33000, 3000, -37000), 24000, Point(1.0, 0.58, 0.27))], shots: sunShotsB(-1)),
    Place(name: "ALDEBARAN", kin: "The eye of the Bull  ·  65 light-years", first: empty(speed: 440, exposure: 0.95, fill: Point(0.86, 0.46, 0.24), toward: Point(26000, 6000, -30000), colour: Point(1, 0.66, 0.40), disc: 0),
          bodies: [star(Point(33000, 5000, -46000), Point(30000, 5000, -35000), 21000, Point(1.0, 0.48, 0.19)), giant(Point(-15000, -3600, -36000), Point(-14000, -3400, -33000), 3400, Point(0.5, 0.44, 0.40), Point(0.30, 0.24, 0.24), Point(0.2, 0.96, 0.1))], shots: sunShots(1, last: 1)),
    Place(name: "POLARIS", kin: "The north star  ·  Ursa Minor", first: empty(speed: 420, exposure: 0.95, fill: Point(0.7, 0.68, 0.66), toward: Point(4000, 9000, -30000), colour: Point(1, 0.96, 0.86), disc: 0),
          bodies: [star(Point(5000, 9500, -40000), Point(4200, 8600, -29000), 8800, Point(1.0, 0.92, 0.78)), star(Point(-20000, 5000, -60000), Point(-19000, 5000, -57000), 900, Point(0.96, 0.94, 0.9))], shots: sunShots(-1, last: 1)),
    Place(name: "RIGEL", kin: "Blue supergiant  ·  Orion  ·  860 light-years", first: gas(Point(0.3, 0.42, 0.95), Point(0.2, 0.4, 0.9), Point(0.34, 0.4, 0.56), cover: 0.14, floor: -2600, thick: 1700, density: 1 / 1500, glow: 0.7, speed: 460, sun: 8.5, exposure: 0.95, fill: Point(0.42, 0.56, 1.0), seed: 112.9, toward: Point(24000, 6000, -30000), colour: Point(0.72, 0.84, 1), disc: 0),
          bodies: [star(Point(32000, 6000, -48000), Point(29000, 6000, -37000), 22000, Point(0.56, 0.74, 1.0))], shots: sunShotsB(1)),
    Place(name: "ANTARES", kin: "Heart of the Scorpion  ·  550 light-years", first: gas(Point(1.0, 0.44, 0.18), Point(0.8, 0.34, 0.24), Point(0.6, 0.34, 0.2), cover: 0.20, floor: -1900, thick: 1700, density: 1 / 1400, glow: 0.8, speed: 420, fill: Point(0.86, 0.42, 0.22), seed: 121.4, toward: Point(-26000, 5000, -30000), colour: Point(1, 0.55, 0.30), disc: 0),
          bodies: [star(Point(-38000, 5000, -50000), Point(-35000, 5000, -39000), 27000, Point(1.0, 0.33, 0.11)), star(Point(25000, 8000, -66000), Point(24000, 8000, -62000), 1200, blueWhite)], shots: sunShotsB(-1, last: 1)),
    Place(name: "HERCULES CLUSTER", kin: "Three hundred thousand old stars  ·  22,000 light-years", first: empty(speed: 400, stars: 0.7, fill: Point(0.66, 0.64, 0.62), toward: Point(-0.4, 0.5, 0.75), disc: 0),
          bodies: [Heavenly(kind: .cluster, from: Point(8000, 3000, -42000), to: Point(5500, 2600, -25000), radius: 15500, colour: Point(0.96, 0.90, 0.80), second: Point(0.62, 0.76, 1.0))], shots: galaxyShotsB(1)),
    Place(name: "THE VELA PULSAR", kin: "Neutron star  ·  it turns eleven times a second", first: gas(Point(0.36, 0.5, 1.0), Point(0.8, 0.30, 0.55), Point(0.4, 0.42, 0.6), cover: 0.30, floor: -1400, thick: 2100, density: 1 / 1100, glow: 0.9, speed: 460, sun: 6.5, fill: Point(0.46, 0.54, 0.95), seed: 133.1, toward: Point(5000, 5000, -30000), colour: Point(0.76, 0.88, 1), disc: 0, lamps: [blueWhite * 2.8, Point(0.7, 0.6, 1) * 2.2, blueWhite * 2, Point(1, 0.5, 0.7) * 1.7]),
          bodies: [star(Point(6000, 6000, -42000), Point(5200, 5400, -36000), 380, Point(0.70, 0.86, 1.0))], shots: cloudShotsB(1)),
]

let wideClouds: [Place] = [
    Place(name: "THE FLAME NEBULA", kin: "Emission nebula  ·  Orion", first: gas(Point(1.0, 0.46, 0.14), Point(0.9, 0.26, 0.16), Point(0.46, 0.24, 0.14), cover: 0.40, floor: -1300, thick: 2300, density: 1 / 900, glow: 0.95, speed: 400, sun: 8, fill: Point(0.86, 0.46, 0.26), seed: 141.7, toward: Point(-0.3, 0.45, -0.84), colour: Point(1, 0.8, 0.56), lamps: [Point(1, 0.7, 0.36) * 2.6, Point(1, 0.56, 0.3) * 2.4, Point(1, 0.8, 0.5) * 2, Point(1, 0.5, 0.36) * 1.8]), shots: cloudShotsB(-1)),
    Place(name: "THE NORTH AMERICA NEBULA", kin: "Emission nebula  ·  Cygnus", first: gas(Point(1.0, 0.28, 0.30), Point(0.9, 0.48, 0.44), Point(0.70, 0.42, 0.36), cover: 0.32, floor: -1100, thick: 1900, density: 1 / 1150, glow: 0.95, speed: 440, fill: Point(0.9, 0.5, 0.52), seed: 152.2, lamps: rosy), shots: cloudShotsB(1)),
    Place(name: "THE VEIL NEBULA", kin: "Remains of a star that burst  ·  Cygnus", first: gas(Point(0.20, 0.66, 0.90), Point(1.0, 0.28, 0.30), Point(0.36, 0.42, 0.5), cover: 0.20, floor: -1500, thick: 2300, density: 1 / 1300, glow: 1.05, speed: 340, sun: 6.5, fill: Point(0.42, 0.6, 0.8), seed: 163.8, lamps: [Point(0.4, 0.86, 1) * 2.4, Point(1, 0.5, 0.5) * 2.2, Point(0.5, 0.9, 1) * 2, Point(1, 0.6, 0.6) * 1.6]), shots: cloudShots(1)),
    Place(name: "THE RING NEBULA", kin: "Dying star  ·  Lyra", first: gas(Point(0.16, 0.60, 0.66), Point(1.0, 0.42, 0.16), Point(0.5, 0.42, 0.34), cover: 0.24, floor: -1700, thick: 1900, density: 1 / 1400, glow: 0.95, speed: 320, sun: 6.5, fill: Point(0.5, 0.66, 0.62), seed: 172.6, toward: Point(-5000, 6000, -30000), colour: Point(0.88, 0.95, 1), disc: 0),
          bodies: [star(Point(-6000, 6400, -40000), Point(-5000, 6000, -34000), 480, Point(0.84, 0.93, 1.0))], shots: cloudShotsB(-1)),
    Place(name: "THE CAT'S EYE NEBULA", kin: "Dying star  ·  Draco", first: gas(Point(0.30, 0.82, 0.62), Point(0.86, 0.34, 0.66), Point(0.4, 0.46, 0.46), cover: 0.30, floor: -1300, thick: 2000, density: 1 / 1200, glow: 0.95, speed: 360, sun: 6.5, fill: Point(0.46, 0.76, 0.7), seed: 184.9, toward: Point(6000, 5600, -30000), colour: Point(0.9, 1, 0.96), disc: 0, lamps: [Point(0.5, 1, 0.8) * 2.4, Point(1, 0.5, 0.8) * 2.2, Point(0.6, 1, 0.9) * 2, Point(1, 0.8, 0.6) * 1.7]),
          bodies: [star(Point(7000, 6200, -42000), Point(6000, 5800, -36000), 600, Point(0.86, 1.0, 0.98))], shots: cloudShots(-1)),
    Place(name: "THE OMEGA NEBULA", kin: "Emission nebula  ·  Sagittarius", first: gas(Point(1.0, 0.34, 0.46), Point(1.0, 0.58, 0.40), Point(0.74, 0.44, 0.38), cover: 0.35, floor: -900, thick: 1900, density: 1 / 1100, glow: 1.0, speed: 400, fill: Point(0.92, 0.52, 0.54), seed: 193.5, lamps: rosy), shots: cloudShotsB(1)),
    Place(name: "THE TRIFID NEBULA", kin: "Red, blue and dark in one cloud  ·  Sagittarius", first: gas(Point(1.0, 0.24, 0.42), Point(0.22, 0.42, 1.0), Point(0.44, 0.34, 0.46), cover: 0.34, floor: -1200, thick: 2100, density: 1 / 1050, glow: 0.95, speed: 380, fill: Point(0.72, 0.5, 0.86), seed: 204.1, lamps: [Point(1, 0.46, 0.6) * 2.5, blueWhite * 2.4, Point(1, 0.5, 0.7) * 2, blueWhite * 1.8]), shots: cloudShotsB(-1)),
]

let wideDeep: [Place] = [
    Place(name: "CYGNUS X-1", kin: "Black hole feeding on a blue supergiant  ·  7,000 light-years", first: empty(speed: 440, stars: 1.2, fill: Point(0.5, 0.6, 0.95), toward: Point(-24000, 9000, -26000), colour: Point(0.74, 0.86, 1), disc: 0),
          bodies: [star(Point(-40000, 11000, -62000), Point(-36000, 10000, -44000), 14500, Point(0.58, 0.76, 1.0)),
                   Heavenly(kind: .hole, from: Point(9000, -3600, -46000), to: Point(-8800, -4400, 9000), radius: 1900, colour: Point(0.80, 0.86, 1.0), axis: Point(-0.22, 0.95, 0.16))],
          shots: holeShots(-1).map { cut in
              if case let .toward(_, back, side, rise, lens) = cut.shot { return Cut(bar: cut.bar, bars: cut.bars, shot: .toward(body: 1, back: back, side: side, rise: rise, lens: lens)) }
              return cut
          }),
    Place(name: "THE TRIANGULUM GALAXY", kin: "Spiral galaxy  ·  2.7 million light-years", first: empty(speed: 420, stars: 0.25, fill: Point(0.5, 0.54, 0.74), toward: Point(0.4, 0.5, 0.75), disc: 0, band: 0),
          bodies: [spiral(Point(9000, 8000, -52000), Point(7000, 7000, -40000), 27000, Point(0.34, 0.62, 0.70), SIMD2(2.6, 0.45))], shots: galaxyShotsB(-1)),
    Place(name: "THE PINWHEEL GALAXY", kin: "Spiral galaxy  ·  Ursa Major  ·  21 million light-years", first: empty(speed: 420, stars: 0.25, fill: Point(0.48, 0.54, 0.8), toward: Point(-0.5, 0.4, 0.75), disc: 0, band: 0),
          bodies: [spiral(Point(-6000, 5000, -50000), Point(-4000, 4000, -38000), 28000, Point(0.10, 0.22, 0.97), SIMD2(3.0, 0.55), Point(1.0, 0.84, 0.62), Point(0.44, 0.64, 1.0))], shots: galaxyShotsB(1)),
    Place(name: "CENTAURUS A", kin: "Two galaxies become one  ·  12 million light-years", first: empty(speed: 440, stars: 0.25, fill: Point(0.66, 0.54, 0.44), toward: Point(0.5, 0.4, 0.75), disc: 0, band: 0),
          bodies: [Heavenly(kind: .cluster, from: Point(4000, 4000, -52000), to: Point(3000, 3400, -39000), radius: 27000, colour: Point(1.0, 0.82, 0.58), second: Point(1.0, 0.7, 0.44)),
                   spiral(Point(4000, 4000, -51000), Point(3000, 3400, -38000), 19000, Point(-0.42, 0.90, 0.10), SIMD2(1.4, 1.7), Point(1.0, 0.70, 0.42), Point(0.92, 0.50, 0.42))], shots: galaxyShots(1)),
    Place(name: "THE ANTENNAE", kin: "Two galaxies in collision  ·  Corvus", first: empty(speed: 460, stars: 0.25, fill: Point(0.6, 0.5, 0.7), toward: Point(-0.4, 0.5, 0.75), disc: 0, band: 0),
          bodies: [spiral(Point(-13000, 7000, -54000), Point(-10000, 5400, -40000), 19000, Point(0.52, 0.66, 0.54), SIMD2(2.3, 1.0)), spiral(Point(9000, 1500, -52000), Point(7000, 1200, -39000), 17000, Point(-0.44, 0.50, 0.74), SIMD2(-2.6, 1.0), Point(1.0, 0.74, 0.50), Point(0.66, 0.66, 1.0))], shots: galaxyShots(-1)),
    Place(name: "M87*", kin: "Black hole of six billion suns  ·  Virgo", first: empty(speed: 460, stars: 0.5, fill: Point(0.86, 0.6, 0.4), toward: Point(-2000, -9000, -30000), colour: Point(1, 0.78, 0.5), disc: 0, band: 0),
          bodies: [Heavenly(kind: .cluster, from: Point(3000, 9000, -90000), to: Point(2000, 9000, -84000), radius: 70000, colour: Point(1.0, 0.80, 0.52), second: Point(1.0, 0.7, 0.44)),
                   Heavenly(kind: .hole, from: Point(4000, -7000, -54000), to: Point(-12500, -7400, 8000), radius: 3400, colour: Point(1.0, 0.58, 0.24), axis: Point(-0.14, 0.97, 0.20))],
          shots: holeShots(-1).map { cut in
              if case let .toward(_, back, side, rise, lens) = cut.shot { return Cut(bar: cut.bar, bars: cut.bars, shot: .toward(body: 1, back: back, side: side, rise: rise, lens: lens)) }
              return cut
          }),
]

let course = [
    "EARTH", "THE MOON", "VENUS", "MERCURY", "THE SUN", "MARS", "THE ASTEROID BELT", "CERES", "JUPITER", "IO", "EUROPA", "SATURN", "THE RINGS OF SATURN", "TITAN", "ENCELADUS", "URANUS", "NEPTUNE", "TRITON", "PLUTO", "THE KUIPER BELT",
    "INTERSTELLAR SPACE", "ALPHA CENTAURI", "PROXIMA CENTAURI", "PROXIMA B", "BARNARD'S STAR", "SIRIUS", "EPSILON ERIDANI", "THE BELT OF VEGA", "ARCTURUS", "ALDEBARAN", "THE PLEIADES", "POLARIS", "RIGEL", "BETELGEUSE", "ANTARES",
    "THE ORION NEBULA", "THE HORSEHEAD NEBULA", "THE FLAME NEBULA", "THE ROSETTE NEBULA", "THE NORTH AMERICA NEBULA", "THE VEIL NEBULA", "THE CRAB NEBULA", "THE VELA PULSAR", "THE EAGLE NEBULA", "THE OMEGA NEBULA", "THE LAGOON NEBULA",
    "THE TRIFID NEBULA", "THE CARINA NEBULA", "THE HELIX NEBULA", "THE RING NEBULA", "THE CAT'S EYE NEBULA", "TRAPPIST-1", "KEPLER-16", "55 CANCRI E", "HD 189733 B", "HERCULES CLUSTER", "OMEGA CENTAURI", "CYGNUS X-1",
    "THE HEART OF THE MILKY WAY", "SAGITTARIUS A*", "THE MILKY WAY", "THE TARANTULA NEBULA", "THE ANDROMEDA GALAXY", "THE TRIANGULUM GALAXY", "THE WHIRLPOOL GALAXY", "THE PINWHEEL GALAXY", "THE SOMBRERO GALAXY", "CENTAURUS A", "THE ANTENNAE", "M87*",
    "A NEW WORLD", "HOMEWARD",
]

let places: [Place] = {
    let all = atlas + wideWorlds + wideStars + wideClouds + wideDeep
    let chosen = course.map { name in all.first { $0.name == name }! }
    precondition(chosen.count == Int(starfarer.kPlaces) && all.count == chosen.count)
    return chosen
}()
