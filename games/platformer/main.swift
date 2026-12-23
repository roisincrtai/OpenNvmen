import Foundation
import NumenAudio
import NumenHost
import NumenPhysics2D
import NumenProcedural
import NumenRender

typealias V2 = numen.Vec2
typealias Rgba = numen.procedural.Rgba
typealias Paint = numen.procedural.Paint
typealias Drawing = numen.procedural.Drawing
typealias Sprite = numen.render.Sprite

func v(_ x: Float, _ y: Float) -> V2 { V2(x: x, y: y) }
func hex(_ h: UInt32, _ a: Float = 1) -> Rgba {
    Rgba(r: Float((h >> 16) & 255) / 255, g: Float((h >> 8) & 255) / 255, b: Float(h & 255) / 255, a: a)
}
func fill(_ c: Rgba) -> Paint { Paint(c) }
func alpha(_ c: Rgba, _ a: Float) -> Rgba { Rgba(r: c.r, g: c.g, b: c.b, a: a) }
func blend(_ a: Rgba, _ b: Rgba, _ t: Float) -> Rgba { numen.procedural.mix(a, b, t) }
func scaled(_ c: Rgba, _ k: Float) -> Rgba { Rgba(r: c.r * k, g: c.g * k, b: c.b * k, a: c.a) }
let white = Rgba(r: 1, g: 1, b: 1, a: 1)

struct Random {
    var state: UInt32
    init(_ seed: UInt32) { state = seed == 0 ? 1 : seed }
    mutating func next() -> Float {
        state ^= state << 13
        state ^= state >> 17
        state ^= state << 5
        return Float(state >> 8) / 16777216
    }
    mutating func range(_ a: Float, _ b: Float) -> Float { a + (b - a) * next() }
}

enum Theme: Int { case forest = 0, cave = 1 }

struct Look {
    var ground: Rgba
    var groundDeep: Rgba
    var top: Rgba
    var topLight: Rgba
    var stone: Rgba
    var plank: Rgba
    var thorn: Rgba
    var slime: Rgba
    var slimeDeep: Rgba
    var shell: Rgba
    var shellDeep: Rgba
    var skyTop: Rgba
    var skyMid: Rgba
    var skyLow: Rgba
    var tint: Rgba
    var glow: Rgba
}

let looks: [Look] = [
    Look(ground: hex(0x6b3f2e), groundDeep: hex(0x3a2030), top: hex(0x4f9a4a), topLight: hex(0xa6d36a), stone: hex(0x8a7a8f),
         plank: hex(0xa66a3f), thorn: hex(0x5a2d4a), slime: hex(0x7fe0a0), slimeDeep: hex(0x2f8a6a), shell: hex(0x3fb0c0),
         shellDeep: hex(0x4a2a7a), skyTop: hex(0x231a4a), skyMid: hex(0x8a3b6e), skyLow: hex(0xf6a55a), tint: hex(0xfff0e6),
         glow: hex(0xffd27a)),
    Look(ground: hex(0x2c3a5a), groundDeep: hex(0x121a30), top: hex(0x5ad6e0), topLight: hex(0xc6f6ff), stone: hex(0x5a6a8a),
         plank: hex(0x6a7aa8), thorn: hex(0x8a5ae0), slime: hex(0xd08aff), slimeDeep: hex(0x6a2aa8), shell: hex(0xff9a5a),
         shellDeep: hex(0x8a2a3a), skyTop: hex(0x05070f), skyMid: hex(0x0c1a2c), skyLow: hex(0x14344a), tint: hex(0xe6f2ff),
         glow: hex(0x7af0ff)),
]

struct Art {
    var sprites = numen.render.Atlas(2048, 2048, 2)
    var scenery = numen.render.Atlas(2048, 2048, 2)
    var hero: [String: [Int32]] = [:]
    var tiles: [[Int32]] = [[], []]
    var planks: [Int32] = []
    var thorns: [Int32] = []
    var movers: [Int32] = []
    var crate: Int32 = 0
    var crateCracked: Int32 = 0
    var spring: [Int32] = []
    var seed: Int32 = 0
    var glow: Int32 = 0
    var dot: Int32 = 0
    var spark: Int32 = 0
    var leaf: Int32 = 0
    var chip: Int32 = 0
    var drop: Int32 = 0
    var beetle: [Int32] = []
    var beetleFace: Int32 = 0
    var slime: [Int32] = []
    var slimeFace: Int32 = 0
    var post: Int32 = 0
    var lantern: [Int32] = []
    var arch: [Int32] = []
    var rune: [Int32] = []
    var heart: Int32 = 0
    var font: [Character: Int32] = [:]
    var decor: [[Int32]] = [[], []]
    var strips: [[Int32]] = [[], []]
}

let unit: Float = 64

func frame(_ atlas: inout numen.render.Atlas, _ w: Float, _ h: Float, _ draw: (inout Drawing) -> Void, extrude: Bool = false) -> Int32 {
    let index = atlas.add(Int32(w * unit), Int32(h * unit))
    var d = Drawing()
    d.origin = v(0, h)
    draw(&d)
    atlas.paint(index, unit, d)
    if extrude { atlas.extrude(index) }
    return index
}

struct Pose {
    var legFront: Float = 0
    var legBack: Float = 0
    var armFront: Float = 0.3
    var armBack: Float = -0.3
    var bob: Float = 0
    var lean: Float = 0
    var ears: Float = 0
    var tail: Float = 0
    var eyes = 0
    var tuck: Float = 0
}

let fur = hex(0xe8762c), furDeep = hex(0xb4511d), cream = hex(0xfbe7cc), ink = hex(0x2a1a16)
let scarf = hex(0x1fa08f), scarfDeep = hex(0x13665e), leather = hex(0x7a4a2a), boot = hex(0x4a2c1c)

func paintHero(_ d: inout Drawing, _ p: Pose) {
    d.origin = V2(x: d.origin.x + 0.75, y: d.origin.y - 0.1)
    let hip = v(-0.02, 0.42 + p.bob)
    let length: Float = 0.36 - p.tuck * 0.1
    func foot(_ a: Float) -> V2 { v(hip.x + sin(a) * length, hip.y - cos(a) * length) }
    let back = foot(p.legBack)
    d.capsule(hip, back, 0.075, fill(furDeep))
    d.ellipse(v(back.x + 0.04, back.y + 0.02), v(0.1, 0.06), 0, fill(scaled(boot, 0.8)))
    let shoulder = v(0.04 + p.lean * 0.4, 0.68 + p.bob)
    let backHand = v(shoulder.x + sin(p.armBack) * 0.24, shoulder.y - cos(p.armBack) * 0.24)
    d.capsule(shoulder, backHand, 0.05, fill(furDeep))
    let t0 = v(-0.16, 0.5 + p.bob), t1 = v(-0.42, 0.52 + p.bob + p.tail * 0.5), t2 = v(-0.64, 0.72 + p.bob + p.tail)
    d.taper(t0, t1, 0.08, 0.17, fill(furDeep))
    d.taper(t1, t2, 0.17, 0.15, d.gradient(fur, furDeep, v(-0.4, 0.75), v(-0.4, 0.35)))
    d.circle(v(t2.x - 0.04, t2.y + 0.03), 0.12, fill(cream))
    d.ellipse(v(p.lean * 0.2, 0.56 + p.bob), v(0.22, 0.25), -p.lean, d.gradient(fur, furDeep, v(0, 0.8), v(0, 0.3)))
    d.ellipse(v(0.07 + p.lean * 0.2, 0.52 + p.bob), v(0.12, 0.16), -p.lean, fill(cream))
    d.capsule(v(-0.12, 0.74 + p.bob), v(0.12, 0.4 + p.bob), 0.025, fill(leather))
    d.rect(v(-0.26, 0.34 + p.bob), v(-0.06, 0.52 + p.bob), 0.04, fill(leather))
    d.rect(v(-0.26, 0.47 + p.bob), v(-0.06, 0.52 + p.bob), 0.02, fill(scaled(leather, 0.75)))
    d.circle(v(-0.16, 0.45 + p.bob), 0.022, fill(hex(0xe0b050)))
    let front = foot(p.legFront)
    d.capsule(hip, front, 0.08, fill(fur))
    d.ellipse(v(front.x + 0.05, front.y + 0.02), v(0.11, 0.065), 0, fill(boot))
    let head = v(0.1 + p.lean * 0.35, 0.94 + p.bob)
    let tilt = p.ears * 0.16
    d.point(v(head.x - 0.2, head.y + 0.12)); d.point(v(head.x - 0.02, head.y + 0.2)); d.point(v(head.x - 0.2 - tilt, head.y + 0.5 - tilt * 0.5))
    d.fill(fill(furDeep))
    d.point(v(head.x - 0.06, head.y + 0.2)); d.point(v(head.x + 0.14, head.y + 0.14)); d.point(v(head.x + 0.02 - tilt * 1.2, head.y + 0.52 - tilt * 0.6))
    d.fill(fill(fur))
    d.point(v(head.x - 0.02, head.y + 0.2)); d.point(v(head.x + 0.09, head.y + 0.16)); d.point(v(head.x + 0.02 - tilt * 1.1, head.y + 0.4 - tilt * 0.5))
    d.fill(fill(hex(0x5a2a1a)))
    d.circle(head, 0.26, d.gradient(fur, furDeep, v(0, head.y + 0.2), v(0, head.y - 0.25)))
    d.ellipse(v(head.x + 0.1, head.y - 0.1), v(0.18, 0.11), 0.1, fill(cream))
    d.point(v(head.x + 0.08, head.y + 0.04)); d.point(v(head.x + 0.41, head.y - 0.05)); d.point(v(head.x + 0.38, head.y - 0.13)); d.point(v(head.x + 0.1, head.y - 0.16))
    d.fill(fill(cream))
    d.circle(v(head.x + 0.4, head.y - 0.07), 0.045, fill(ink))
    d.ellipse(v(head.x - 0.1, head.y - 0.06), v(0.06, 0.04), 0, fill(alpha(hex(0xff9a8a), 0.5)))
    let eye = v(head.x + 0.12, head.y + 0.03)
    switch p.eyes {
    case 1:
        d.capsule(v(eye.x - 0.04, eye.y), v(eye.x + 0.04, eye.y + 0.01), 0.015, fill(ink))
    case 2:
        d.capsule(v(eye.x - 0.04, eye.y - 0.04), v(eye.x + 0.04, eye.y + 0.04), 0.014, fill(ink))
        d.capsule(v(eye.x - 0.04, eye.y + 0.04), v(eye.x + 0.04, eye.y - 0.04), 0.014, fill(ink))
    default:
        d.ellipse(eye, v(0.04, 0.06), 0, fill(ink))
        d.circle(v(eye.x + 0.012, eye.y + 0.025), 0.015, fill(white))
    }
    d.ellipse(v(head.x - 0.02 + p.lean * 0.1, 0.72 + p.bob), v(0.21, 0.075), -p.lean * 0.5, fill(scarf))
    d.ellipse(v(head.x - 0.02 + p.lean * 0.1, 0.70 + p.bob), v(0.2, 0.03), -p.lean * 0.5, fill(scarfDeep))
    d.circle(v(head.x - 0.16, 0.71 + p.bob), 0.055, fill(scarfDeep))
    let frontHand = v(shoulder.x + 0.04 + sin(p.armFront) * 0.25, shoulder.y - cos(p.armFront) * 0.25)
    d.capsule(v(shoulder.x + 0.04, shoulder.y), frontHand, 0.055, fill(fur))
    d.circle(frontHand, 0.055, fill(cream))
}

func heroPoses() -> [(String, [Pose])] {
    var idle: [Pose] = []
    for i in 0..<4 {
        let a = Float(i) / 4 * 2 * .pi
        idle.append(Pose(legFront: 0.06, legBack: -0.08, armFront: 0.25 + 0.05 * sin(a), armBack: -0.2, bob: 0.012 * sin(a), lean: 0,
                         ears: 0.05 * sin(a + 1), tail: 0.06 * sin(a), eyes: i == 3 ? 1 : 0))
    }
    var run: [Pose] = []
    for i in 0..<8 {
        let a = Float(i) / 8 * 2 * .pi
        run.append(Pose(legFront: 0.8 * sin(a), legBack: -0.8 * sin(a), armFront: -0.9 * sin(a) + 0.2, armBack: 0.9 * sin(a) - 0.2,
                        bob: 0.035 * cos(2 * a), lean: 0.12, ears: 0.35, tail: 0.08 * sin(a + 1.2)))
    }
    let jump = Pose(legFront: 0.55, legBack: -0.15, armFront: 2.4, armBack: 2.0, bob: 0.02, lean: 0.05, ears: 0.55, tail: -0.12, tuck: 0.5)
    let fall = Pose(legFront: 0.25, legBack: -0.35, armFront: 1.5, armBack: -1.4, bob: 0, lean: -0.02, ears: -0.15, tail: 0.18)
    let land = Pose(legFront: 0.5, legBack: -0.5, armFront: 0.8, armBack: -0.6, bob: -0.07, lean: 0.08, ears: 0.25, tail: -0.05, tuck: 0.4)
    let hurt = Pose(legFront: 0.4, legBack: -0.3, armFront: 2.6, armBack: 2.2, bob: 0.02, lean: -0.1, ears: 0.6, tail: 0.25, eyes: 2)
    return [("idle", idle), ("run", run), ("jump", [jump]), ("fall", [fall]), ("land", [land]), ("hurt", [hurt])]
}

func wrapped(_ width: Float, _ body: (Float) -> Void) {
    for k in [-1, 0, 1] as [Float] { body(k * width) }
}

func paintTile(_ d: inout Drawing, _ look: Look, _ mask: Int, _ theme: Theme, _ seed: UInt32) {
    let up = mask & 1 != 0, right = mask & 2 != 0, down = mask & 4 != 0, left = mask & 8 != 0
    let r: Float = 0.22
    let body = d.gradient(look.ground, look.groundDeep, v(0, 1), v(0, 0))
    d.rect(v(0, 0), v(1, 1), r, body)
    if !(up && left) { d.rect(v(0, 0.5), v(0.5, 1), 0, body) }
    if !(up && right) { d.rect(v(0.5, 0.5), v(1, 1), 0, body) }
    if !(down && left) { d.rect(v(0, 0), v(0.5, 0.5), 0, body) }
    if !(down && right) { d.rect(v(0.5, 0), v(1, 0.5), 0, body) }
    var rng = Random(seed &* 2654435761 &+ 17)
    for _ in 0..<5 {
        let c = v(rng.range(0.12, 0.88), rng.range(0.1, up ? 0.72 : 0.9))
        d.ellipse(c, v(rng.range(0.05, 0.11), rng.range(0.04, 0.08)), rng.range(0, 3), fill(alpha(look.stone, 0.55)))
        d.ellipse(v(c.x - 0.015, c.y + 0.015), v(0.03, 0.02), 0, fill(alpha(white, 0.18)))
    }
    if theme == .forest {
        for _ in 0..<2 {
            let x = rng.range(0.1, 0.9)
            d.point(v(x, up ? 0.8 : 1)); d.point(v(x + rng.range(-0.15, 0.15), 0.5)); d.point(v(x + rng.range(-0.2, 0.2), 0.15))
            d.stroke(0.018, fill(alpha(hex(0x2a1410), 0.5)))
        }
    } else {
        for _ in 0..<2 {
            let x = rng.range(0.15, 0.85), y = rng.range(0.15, 0.65)
            d.point(v(x, y)); d.point(v(x + rng.range(-0.2, 0.2), y + rng.range(0.1, 0.25))); d.point(v(x + rng.range(-0.25, 0.25), y + rng.range(0.25, 0.4)))
            d.stroke(0.02, fill(alpha(look.top, 0.35)))
        }
    }
    if up {
        if theme == .forest {
            d.rect(v(left ? 0.02 : -0.1, 0.78), v(right ? 0.98 : 1.1, 1), 0.08, d.gradient(look.topLight, look.top, v(0, 1), v(0, 0.8)))
            var x: Float = left ? 0.06 : 0
            while x < (right ? 0.94 : 1) {
                let h = rng.range(0.06, 0.16)
                d.point(v(x - 0.035, 0.98)); d.point(v(x + 0.02, 0.98 + h)); d.point(v(x + 0.04, 0.98))
                d.fill(fill(look.topLight))
                x += rng.range(0.07, 0.13)
            }
            for _ in 0..<3 {
                let x = rng.range(0.1, 0.9)
                d.point(v(x, 0.8)); d.point(v(x + 0.04, 0.7 - rng.range(0, 0.08)))
                d.stroke(0.02, fill(look.top))
            }
        } else {
            d.rect(v(left ? 0.02 : -0.1, 0.84), v(right ? 0.98 : 1.1, 1), 0.06, d.gradient(look.topLight, look.top, v(0, 1), v(0, 0.84)))
            for _ in 0..<2 {
                let x = rng.range(0.15, 0.85), h = rng.range(0.12, 0.26), w = rng.range(0.05, 0.09)
                d.point(v(x - w, 0.96)); d.point(v(x, 0.96 + h)); d.point(v(x + w, 0.96))
                d.fill(d.gradient(look.topLight, look.top, v(0, 0.96 + h), v(0, 0.96)))
            }
        }
    }
    if left { d.rect(v(0, 0.1), v(0.06, up ? 0.8 : 1), 0.03, fill(alpha(white, 0.08))) }
    if right { d.rect(v(0.94, 0.1), v(1, up ? 0.8 : 1), 0.03, fill(alpha(hex(0x000000), 0.15))) }
    if down { d.rect(v(0.05, 0), v(0.95, 0.06), 0.03, fill(alpha(hex(0x000000), 0.2))) }
}

func paintStrip(_ d: inout Drawing, _ theme: Theme, _ index: Int, _ w: Float, _ h: Float) {
    var rng = Random(UInt32(theme.rawValue * 97 + index * 13 + 5))
    if theme == .forest {
        switch index {
        case 0:
            for _ in 0..<9 {
                let x = rng.range(0, w), y = rng.range(h * 0.45, h * 0.85), rx = rng.range(3, 7), ry = rng.range(0.3, 0.6)
                wrapped(w) { o in
                    d.ellipse(v(x + o, y), v(rx, ry), 0, fill(alpha(hex(0xffb0a0), 0.22)))
                    d.ellipse(v(x + o + rx * 0.3, y + ry * 0.4), v(rx * 0.6, ry * 0.7), 0, fill(alpha(hex(0xffd0b0), 0.18)))
                }
            }
        case 1:
            wrapped(w) { o in
                var x: Float = -2
                d.point(v(o - 2, 0))
                var k = 0
                while x < w + 2 {
                    let peak = 3.5 + 3 * abs(sin(Float(k) * 1.7 + 0.5)) + rng.range(0, 1.2)
                    d.point(v(o + x, peak))
                    x += rng.range(1.6, 3)
                    d.point(v(o + x, peak - rng.range(1.5, 2.6)))
                    x += rng.range(1, 2)
                    k += 1
                }
                d.point(v(o + w + 2, 0))
                d.fill(d.gradient(hex(0x6a4a8a), hex(0x8a5a8a), v(0, 7), v(0, 0)))
            }
            for _ in 0..<10 {
                let x = rng.range(0, w), y = rng.range(3, 5.5)
                wrapped(w) { o in d.capsule(v(o + x, y), v(o + x + rng.range(0.4, 1.2), y - rng.range(0.3, 0.9)), 0.05, fill(alpha(hex(0xd9a0c0), 0.5))) }
            }
        case 2:
            wrapped(w) { o in
                var x: Float = -1
                d.point(v(o - 1, 0))
                while x < w + 1 {
                    d.point(v(o + x, 2.6 + 0.8 * sin(x * 0.4)))
                    x += 0.5
                }
                d.point(v(o + w + 1, 0))
                d.fill(fill(hex(0x3f2c5e)))
            }
            for _ in 0..<26 {
                let x = rng.range(0, w), base = 2.2 + 0.8 * sin(x * 0.4), tall = rng.range(1.6, 3.6), wide = tall * 0.28
                wrapped(w) { o in
                    d.capsule(v(o + x, base - 0.3), v(o + x, base + 0.3), 0.06, fill(hex(0x2c1f40)))
                    for layer in 0..<3 {
                        let f = Float(layer) / 3
                        d.point(v(o + x - wide * (1 - f), base + tall * f * 0.9)); d.point(v(o + x, base + tall * (f + 0.4) * 0.9))
                        d.point(v(o + x + wide * (1 - f), base + tall * f * 0.9))
                        d.fill(fill(hex(0x34264f)))
                    }
                }
            }
        case 3:
            for _ in 0..<11 {
                let x = rng.range(0, w), r = rng.range(0.25, 0.5), lean = rng.range(-0.3, 0.3)
                wrapped(w) { o in
                    d.taper(v(o + x, -0.5), v(o + x + lean, h - 1), r, r * 0.6, d.gradient(hex(0x1e1a2e), hex(0x2c2238), v(o + x - r, 0), v(o + x + r, 0)))
                    d.capsule(v(o + x + lean * 0.5, h * 0.45), v(o + x + lean * 0.5 + rng.range(-1.5, 1.5), h * 0.6), 0.08, fill(hex(0x221b30)))
                }
            }
            for _ in 0..<40 {
                let x = rng.range(0, w), y = rng.range(h - 4, h + 0.5), r = rng.range(0.8, 1.8)
                wrapped(w) { o in d.circle(v(o + x, y), r, fill(scaled(hex(0x241c34), rng.range(0.85, 1.15)))) }
            }
        default:
            for _ in 0..<30 {
                let x = rng.range(0, w), r = rng.range(0.3, 0.9)
                wrapped(w) { o in
                    d.circle(v(o + x, r * 0.6), r, fill(hex(0x110c1a)))
                    for _ in 0..<3 {
                        let a = rng.range(-1, 1)
                        d.point(v(o + x + a * 0.1, 0)); d.point(v(o + x + a * 0.6, r * 1.6 + rng.range(0, 0.6)))
                        d.stroke(0.03, fill(hex(0x110c1a)))
                    }
                }
            }
        }
    } else {
        switch index {
        case 0:
            d.rect(v(-w, 0), v(2 * w, h), 0, d.gradient(hex(0x0e1830), hex(0x08101e), v(0, h), v(0, 0)))
            for _ in 0..<70 {
                let x = rng.range(0, w), y = rng.range(0, h), r = rng.range(0.5, 1.6)
                wrapped(w) { o in d.circle(v(o + x, y), r, fill(alpha(hex(0x16264a), 0.6))) }
            }
            for _ in 0..<26 {
                let x = rng.range(0, w), y = rng.range(1, h - 1)
                wrapped(w) { o in
                    d.point(v(o + x, y)); d.point(v(o + x + rng.range(-1, 1), y + rng.range(-1, 1))); d.point(v(o + x + rng.range(-2, 2), y + rng.range(-2, 2)))
                    d.stroke(0.03, fill(alpha(hex(0x3a8ab0), 0.35)))
                }
            }
        case 1:
            for top in [true, false] {
                wrapped(w) { o in
                    var x: Float = -1
                    d.point(v(o - 1, top ? h : 0))
                    while x < w + 1 {
                        let reach = rng.range(1.5, top ? 5.5 : 4.0)
                        d.point(v(o + x, top ? h - 0.8 : 0.8))
                        x += rng.range(0.4, 0.9)
                        d.point(v(o + x, top ? h - reach : reach))
                        x += rng.range(0.4, 0.9)
                    }
                    d.point(v(o + w + 1, top ? h : 0))
                    d.fill(d.gradient(hex(0x1a2440), hex(0x0e1428), v(0, top ? h - 4 : 4), v(0, top ? h : 0)))
                }
            }
        case 2:
            for _ in 0..<14 {
                let x = rng.range(1, w - 1), y = rng.range(1.5, h - 2.5)
                let hue = rng.next() < 0.5 ? hex(0x6af0ff) : hex(0xc08aff)
                wrapped(w) { o in
                    d.glow(v(o + x, y + 0.5), 2.4, alpha(hue, 0.35), 2)
                    for _ in 0..<5 {
                        let a = rng.range(-0.7, 0.7), l = rng.range(0.6, 1.6), wd = rng.range(0.12, 0.22)
                        let base = v(o + x + rng.range(-0.4, 0.4), y)
                        let tip = v(base.x + sin(a) * l, base.y + cos(a) * l)
                        d.point(v(base.x - wd, base.y)); d.point(tip); d.point(v(base.x + wd, base.y))
                        d.fill(d.gradient(alpha(white, 0.9), alpha(hue, 0.8), tip, base))
                    }
                }
            }
        default:
            for _ in 0..<22 {
                let x = rng.range(0, w), wd = rng.range(0.3, 0.8), tall = rng.range(0.8, 2.2)
                wrapped(w) { o in
                    d.point(v(o + x - wd, 0)); d.point(v(o + x - wd * 0.2, tall)); d.point(v(o + x + wd * 0.3, tall * 0.9)); d.point(v(o + x + wd, 0))
                    d.fill(fill(hex(0x04060c)))
                }
            }
        }
    }
}

let stripSizes: [(Float, Float)] = [(48, 6), (40, 8), (36, 6), (30, 12), (24, 3)]
let caveStripSizes: [(Float, Float)] = [(40, 16), (30, 16), (26, 16), (22, 4)]

func paintArt() -> Art {
    var art = Art()
    for (name, poses) in heroPoses() {
        art.hero[name] = poses.map { pose in frame(&art.sprites, 1.5, 1.5) { d in paintHero(&d, pose) } }
    }
    for theme in [Theme.forest, .cave] {
        let look = looks[theme.rawValue]
        for mask in 0..<16 {
            art.tiles[theme.rawValue].append(frame(&art.sprites, 1, 1, { d in paintTile(&d, look, mask, theme, UInt32(mask * 7 + theme.rawValue)) }, extrude: true))
        }
        art.planks.append(frame(&art.sprites, 1, 0.5, { d in
            if theme == .forest {
                d.rect(v(0, 0.12), v(1, 0.46), 0.05, d.gradient(look.plank, scaled(look.plank, 0.6), v(0, 0.46), v(0, 0.12)))
                d.rect(v(0, 0.4), v(1, 0.46), 0.02, fill(alpha(white, 0.2)))
                d.circle(v(0.15, 0.29), 0.035, fill(scaled(look.plank, 0.4)))
                d.circle(v(0.85, 0.29), 0.035, fill(scaled(look.plank, 0.4)))
                d.capsule(v(0.3, 0.12), v(0.2, -0.1), 0.03, fill(scaled(look.plank, 0.5)))
            } else {
                d.rect(v(0, 0.16), v(1, 0.46), 0.08, d.gradient(look.topLight, look.plank, v(0, 0.46), v(0, 0.16)))
                d.rect(v(0.05, 0.38), v(0.95, 0.44), 0.02, fill(alpha(white, 0.4)))
            }
        }, extrude: true))
        art.thorns.append(frame(&art.sprites, 1, 1) { d in
            var rng = Random(UInt32(31 + theme.rawValue))
            for i in 0..<5 {
                let x = 0.1 + Float(i) * 0.2, hgt = rng.range(0.45, 0.75), wd: Float = 0.1
                d.point(v(x - wd, 0)); d.point(v(x + rng.range(-0.06, 0.06), hgt)); d.point(v(x + wd, 0))
                d.fill(d.gradient(theme == .forest ? hex(0xd0a0c0) : hex(0xe0d0ff), look.thorn, v(0, hgt), v(0, 0)))
            }
            if theme == .forest {
                d.point(v(0, 0.2)); d.point(v(0.3, 0.35)); d.point(v(0.6, 0.15)); d.point(v(1, 0.3))
                d.stroke(0.05, fill(scaled(look.thorn, 0.8)))
            }
        })
        art.movers.append(frame(&art.sprites, 3, 0.6) { d in
            if theme == .forest {
                d.rect(v(0.02, 0.05), v(2.98, 0.55), 0.24, d.gradient(hex(0x8a5a3a), hex(0x4a2c1c), v(0, 0.55), v(0, 0.05)))
                d.ellipse(v(0.25, 0.3), v(0.18, 0.22), 0, fill(hex(0xc89a6a)))
                d.ring(v(0.25, 0.3), 0.1, 0.025, fill(hex(0x8a5a3a)))
                d.rect(v(0.3, 0.45), v(2.9, 0.58), 0.06, d.gradient(hex(0x8ad06a), hex(0x4f9a4a), v(0, 0.6), v(0, 0.45)))
                for i in 0..<6 { d.capsule(v(0.6 + Float(i) * 0.4, 0.28), v(0.8 + Float(i) * 0.4, 0.22), 0.015, fill(hex(0x3a2216))) }
            } else {
                d.point(v(0.05, 0.55)); d.point(v(2.95, 0.55)); d.point(v(2.5, 0.05)); d.point(v(1.5, -0.0)); d.point(v(0.5, 0.05))
                d.fill(d.gradient(hex(0x4a6aa8), hex(0x1a2440), v(0, 0.55), v(0, 0)))
                d.rect(v(0.05, 0.45), v(2.95, 0.58), 0.05, d.gradient(look.topLight, look.top, v(0, 0.58), v(0, 0.45)))
                for i in 0..<5 { d.glow(v(0.4 + Float(i) * 0.55, 0.25), 0.18, alpha(look.top, 0.8), 2) }
            }
        })
        var decor: [Int32] = []
        if theme == .forest {
            decor.append(frame(&art.sprites, 1, 1) { d in
                for (i, c) in [hex(0xffc0d8), hex(0xfff0a0), hex(0xc0e0ff)].enumerated() {
                    let x = 0.25 + Float(i) * 0.25, h = 0.35 + Float(i % 2) * 0.15
                    d.capsule(v(x, 0), v(x + 0.03, h), 0.02, fill(hex(0x4f9a4a)))
                    for k in 0..<5 {
                        let a = Float(k) / 5 * 2 * .pi
                        d.circle(v(x + 0.03 + cos(a) * 0.06, h + sin(a) * 0.06), 0.045, fill(c))
                    }
                    d.circle(v(x + 0.03, h), 0.035, fill(hex(0xffb030)))
                }
            })
            decor.append(frame(&art.sprites, 1, 1) { d in
                for k in 0..<7 {
                    let a = -1.2 + Float(k) * 0.4
                    d.point(v(0.5, 0)); d.point(v(0.5 + sin(a) * 0.3, cos(a) * 0.4)); d.point(v(0.5 + sin(a) * 0.55, cos(a) * 0.6))
                    d.stroke(0.04, fill(k % 2 == 0 ? hex(0x3f8a4a) : hex(0x5aaa5a)))
                }
            })
        } else {
            decor.append(frame(&art.sprites, 1, 1) { d in
                for k in 0..<4 {
                    let a = -0.6 + Float(k) * 0.4, l = 0.45 + Float(k % 2) * 0.3, base = v(0.5 + Float(k - 2) * 0.08, 0)
                    let tip = v(base.x + sin(a) * l, base.y + cos(a) * l)
                    d.point(v(base.x - 0.09, 0)); d.point(tip); d.point(v(base.x + 0.09, 0))
                    d.fill(d.gradient(white, look.top, tip, base))
                }
            })
            decor.append(frame(&art.sprites, 1, 1) { d in
                for k in 0..<3 {
                    let x = 0.3 + Float(k) * 0.2, h = 0.2 + Float(k % 2) * 0.12
                    d.capsule(v(x, 0), v(x, h), 0.015, fill(hex(0x8a9ac0)))
                    d.ellipse(v(x, h), v(0.1, 0.05), 0, fill(hex(0xb08aff)))
                    d.glow(v(x, h), 0.14, alpha(hex(0xd0b0ff), 0.6), 2)
                }
            })
        }
        art.decor[theme.rawValue] = decor
        let sizes = theme == .forest ? stripSizes : caveStripSizes
        for (i, size) in sizes.enumerated() {
            let index = art.scenery.add(Int32(size.0 * 21.33), Int32(size.1 * 21.33))
            var d = Drawing()
            d.origin = v(0, size.1)
            paintStrip(&d, theme, i, size.0, size.1)
            art.scenery.paint(index, 21.33, d)
            art.scenery.extrude(index)
            art.strips[theme.rawValue].append(index)
        }
    }
    art.crate = frame(&art.sprites, 1, 1) { d in
        d.rect(v(0.04, 0.02), v(0.96, 0.94), 0.06, d.gradient(hex(0xc8884a), hex(0x8a5a2a), v(0, 0.94), v(0, 0)))
        for y in [0.32, 0.62] as [Float] { d.rect(v(0.04, y - 0.015), v(0.96, y + 0.015), 0, fill(hex(0x6a3a1a))) }
        d.capsule(v(0.14, 0.12), v(0.86, 0.84), 0.06, fill(hex(0xe0a060)))
        d.capsule(v(0.14, 0.12), v(0.86, 0.84), 0.025, fill(hex(0xa86a3a)))
        d.rect(v(0.04, 0.02), v(0.96, 0.1), 0.04, fill(hex(0x5a3218)))
        d.rect(v(0.04, 0.86), v(0.96, 0.94), 0.04, fill(hex(0xe8b070)))
        for (x, y) in [(0.12, 0.12), (0.88, 0.12), (0.12, 0.84), (0.88, 0.84)] as [(Float, Float)] { d.circle(v(x, y), 0.035, fill(hex(0x3a2a20))) }
    }
    art.crateCracked = frame(&art.sprites, 1, 1) { d in
        d.point(v(0.5, 0.94)); d.point(v(0.42, 0.6)); d.point(v(0.6, 0.45)); d.point(v(0.45, 0.1))
        d.stroke(0.03, fill(hex(0x2a1a10)))
    }
    for squeeze in [0, 1] {
        art.spring.append(frame(&art.sprites, 1, 1) { d in
            let top: Float = squeeze == 0 ? 0.62 : 0.32
            d.rect(v(0.1, 0), v(0.9, 0.14), 0.05, fill(hex(0x4a4a5a)))
            let coils = 4
            for i in 0..<coils {
                let y0 = 0.14 + (top - 0.2) * Float(i) / Float(coils), y1 = 0.14 + (top - 0.2) * Float(i + 1) / Float(coils)
                d.capsule(v(0.22, y0), v(0.78, (y0 + y1) / 2), 0.035, fill(hex(0xd0d4e0)))
                d.capsule(v(0.78, (y0 + y1) / 2), v(0.22, y1), 0.035, fill(hex(0x9aa0b0)))
            }
            d.rect(v(0.05, top - 0.08), v(0.95, top + 0.06), 0.06, d.gradient(hex(0xff7a8a), hex(0xc03a5a), v(0, top + 0.06), v(0, top - 0.08)))
            d.rect(v(0.15, top + 0.01), v(0.85, top + 0.04), 0.02, fill(alpha(white, 0.5)))
        })
    }
    art.seed = frame(&art.sprites, 0.6, 0.6) { d in
        d.point(v(0.3, 0.5)); d.point(v(0.46, 0.28)); d.point(v(0.4, 0.1)); d.point(v(0.3, 0.06)); d.point(v(0.2, 0.1)); d.point(v(0.14, 0.28))
        d.fill(d.gradient(hex(0xfff6b0), hex(0xf0a020), v(0.2, 0.45), v(0.4, 0.08)))
        d.ellipse(v(0.24, 0.28), v(0.04, 0.09), 0.3, fill(alpha(white, 0.7)))
        d.ellipse(v(0.4, 0.5), v(0.1, 0.045), 0.5, fill(hex(0x7ad05a)))
        d.capsule(v(0.3, 0.48), v(0.33, 0.56), 0.015, fill(hex(0x5aa040)))
    }
    art.glow = frame(&art.sprites, 1, 1) { d in d.glow(v(0.5, 0.5), 0.5, white, 2.2) }
    art.dot = frame(&art.sprites, 0.25, 0.25) { d in d.circle(v(0.125, 0.125), 0.1, fill(white)) }
    art.spark = frame(&art.sprites, 0.5, 0.5) { d in
        d.glow(v(0.25, 0.25), 0.25, alpha(white, 0.8), 3)
        d.point(v(0.25, 0.02)); d.point(v(0.29, 0.21)); d.point(v(0.48, 0.25)); d.point(v(0.29, 0.29)); d.point(v(0.25, 0.48))
        d.point(v(0.21, 0.29)); d.point(v(0.02, 0.25)); d.point(v(0.21, 0.21))
        d.fill(fill(white))
    }
    art.leaf = frame(&art.sprites, 0.4, 0.4) { d in
        d.ellipse(v(0.2, 0.2), v(0.16, 0.08), 0.6, fill(white))
        d.capsule(v(0.08, 0.08), v(0.32, 0.32), 0.012, fill(alpha(hex(0x000000), 0.3)))
    }
    art.chip = frame(&art.sprites, 0.25, 0.25) { d in
        d.point(v(0.02, 0.05)); d.point(v(0.2, 0.02)); d.point(v(0.23, 0.18)); d.point(v(0.08, 0.22)); d.fill(fill(white))
    }
    art.drop = frame(&art.sprites, 0.2, 0.4) { d in
        d.circle(v(0.1, 0.1), 0.07, fill(white))
        d.point(v(0.03, 0.12)); d.point(v(0.1, 0.36)); d.point(v(0.17, 0.12)); d.fill(fill(white))
    }
    for i in 0..<2 {
        let look = looks[i]
        art.beetle.append(frame(&art.sprites, 1, 1) { d in
            d.circle(v(0.5, 0.5), 0.42, d.gradient(look.shell, look.shellDeep, v(0.3, 0.85), v(0.7, 0.15)))
            for k in 0..<4 {
                let a = Float(k) * 0.55 - 0.8
                d.point(v(0.5 + cos(a + 1.6) * 0.42, 0.5 + sin(a + 1.6) * 0.42))
                d.point(v(0.5 + cos(a) * 0.12, 0.5 + sin(a) * 0.12))
                d.point(v(0.5 + cos(a - 1.6) * 0.42, 0.5 + sin(a - 1.6) * 0.42))
                d.stroke(0.022, fill(alpha(look.shellDeep, 0.9)))
            }
            d.ring(v(0.5, 0.5), 0.41, 0.04, fill(alpha(look.shellDeep, 0.8)))
            d.circle(v(0.5, 0.5), 0.07, fill(alpha(white, 0.3)))
        })
        art.slime.append(frame(&art.sprites, 1.1, 1) { d in
            d.point(v(0.08, 0.04)); d.point(v(1.02, 0.04)); d.point(v(1.0, 0.25)); d.point(v(0.86, 0.56)); d.point(v(0.62, 0.74))
            d.point(v(0.48, 0.74)); d.point(v(0.24, 0.56)); d.point(v(0.1, 0.25))
            d.fill(d.gradient(look.slime, look.slimeDeep, v(0, 0.74), v(0, 0)))
            d.ellipse(v(0.55, 0.06), v(0.46, 0.05), 0, fill(alpha(look.slimeDeep, 0.8)))
            d.ellipse(v(0.36, 0.52), v(0.1, 0.06), 0.5, fill(alpha(white, 0.55)))
            d.circle(v(0.2, 0.2), 0.04, fill(alpha(white, 0.3)))
            d.circle(v(0.82, 0.34), 0.03, fill(alpha(white, 0.3)))
        })
    }
    art.beetleFace = frame(&art.sprites, 0.5, 0.4) { d in
        for x in [0.14, 0.34] as [Float] {
            d.ellipse(v(x, 0.2), v(0.07, 0.09), 0, fill(white))
            d.circle(v(x + 0.025, 0.19), 0.04, fill(ink))
        }
        d.capsule(v(0.18, 0.3), v(0.08, 0.4), 0.015, fill(ink))
        d.capsule(v(0.32, 0.3), v(0.42, 0.4), 0.015, fill(ink))
    }
    art.slimeFace = frame(&art.sprites, 0.6, 0.4) { d in
        for x in [0.16, 0.42] as [Float] {
            d.ellipse(v(x, 0.24), v(0.08, 0.1), 0, fill(white))
            d.circle(v(x + 0.03, 0.22), 0.045, fill(ink))
            d.circle(v(x + 0.045, 0.26), 0.015, fill(white))
        }
        d.point(v(0.24, 0.08)); d.point(v(0.29, 0.04)); d.point(v(0.34, 0.08))
        d.stroke(0.018, fill(ink))
    }
    art.post = frame(&art.sprites, 1, 2) { d in
        d.rect(v(0.42, 0), v(0.58, 1.6), 0.04, d.gradient(hex(0x8a5a3a), hex(0x5a3820), v(0.42, 0), v(0.58, 0)))
        d.rect(v(0.3, 0), v(0.7, 0.14), 0.05, fill(hex(0x6a6a7a)))
        d.capsule(v(0.5, 1.56), v(0.78, 1.56), 0.04, fill(hex(0x5a3820)))
        d.capsule(v(0.76, 1.56), v(0.76, 1.44), 0.015, fill(hex(0x3a3a44)))
    }
    for lit in [false, true] {
        art.lantern.append(frame(&art.sprites, 0.5, 0.6) { d in
            d.rect(v(0.1, 0.06), v(0.4, 0.46), 0.06, fill(lit ? hex(0xffd27a, 0.95) : hex(0x6a6a80, 0.8)))
            d.rect(v(0.06, 0.42), v(0.44, 0.52), 0.04, fill(hex(0x3a3a44)))
            d.rect(v(0.06, 0.0), v(0.44, 0.08), 0.04, fill(hex(0x3a3a44)))
            d.capsule(v(0.25, 0.08), v(0.25, 0.44), 0.015, fill(hex(0x3a3a44)))
            if lit { d.ellipse(v(0.25, 0.22), v(0.06, 0.1), 0, fill(hex(0xfff6d0))) }
        })
    }
    for i in 0..<2 {
        let stone = i == 0 ? hex(0x9a8aa8) : hex(0x5a6a90), deep = i == 0 ? hex(0x5a4a6a) : hex(0x2a3458)
        art.arch.append(frame(&art.sprites, 3, 4) { d in
            d.rect(v(0.1, 0), v(0.75, 3.0), 0.1, d.gradient(stone, deep, v(0.1, 0), v(0.75, 0)))
            d.rect(v(2.25, 0), v(2.9, 3.0), 0.1, d.gradient(stone, deep, v(2.25, 0), v(2.9, 0)))
            d.ring(v(1.5, 2.6), 1.05, 0.62, d.gradient(stone, deep, v(0, 3.7), v(0, 2.2)))
            d.rect(v(0, 0), v(3, 0.25), 0.06, fill(deep))
            d.circle(v(1.5, 3.62), 0.22, fill(hex(0xffe08a)))
            var rng = Random(UInt32(77 + i))
            for _ in 0..<6 {
                let x = rng.next() < 0.5 ? rng.range(0.2, 0.65) : rng.range(2.35, 2.8), y = rng.range(0.4, 2.8)
                d.ellipse(v(x, y), v(rng.range(0.08, 0.16), 0.05), 0, fill(alpha(white, 0.15)))
            }
            for _ in 0..<5 {
                let x = rng.range(0.2, 2.8)
                d.point(v(x, rng.range(2.6, 3.4))); d.point(v(x + rng.range(-0.2, 0.2), rng.range(1.8, 2.4)))
                d.stroke(0.03, fill(i == 0 ? hex(0x5aa050) : hex(0x5ad6e0)))
            }
        })
    }
    for k in 0..<6 {
        art.rune.append(frame(&art.sprites, 0.5, 0.6) { d in
            for s in 0..<Int(numen.procedural.inventedGlyph(UInt32(400 + k)).size()) {
                let strokes = numen.procedural.inventedGlyph(UInt32(400 + k))
                for q in strokes[s].points { d.point(v(0.05 + q.x * 0.1, 0.55 - q.y * 0.08)) }
                d.stroke(0.03, fill(white))
            }
        })
    }
    art.heart = frame(&art.sprites, 0.8, 0.8) { d in
        var p = Pose()
        p.eyes = 0
        let head = v(0.4, 0.33)
        d.point(v(head.x - 0.2, head.y + 0.12)); d.point(v(head.x - 0.02, head.y + 0.2)); d.point(v(head.x - 0.2, head.y + 0.5)); d.fill(fill(furDeep))
        d.point(v(head.x - 0.06, head.y + 0.2)); d.point(v(head.x + 0.14, head.y + 0.14)); d.point(v(head.x + 0.02, head.y + 0.52)); d.fill(fill(fur))
        d.circle(head, 0.26, d.gradient(fur, furDeep, v(0, head.y + 0.2), v(0, head.y - 0.25)))
        d.ellipse(v(head.x + 0.1, head.y - 0.1), v(0.18, 0.11), 0.1, fill(cream))
        d.circle(v(head.x + 0.3, head.y - 0.08), 0.045, fill(ink))
        d.ellipse(v(head.x + 0.1, head.y + 0.03), v(0.04, 0.06), 0, fill(ink))
        d.ellipse(v(head.x - 0.02, head.y - 0.24), v(0.22, 0.07), 0, fill(scarf))
        _ = p
    }
    for c in "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZx-:!/" {
        art.font[c] = frame(&art.sprites, 0.5, 0.75) { d in
            let text = String(c)
            d.text(text, v(0.08, 0.08), 0.58, 0.06, fill(hex(0x1a1020)))
            d.text(text, v(0.08, 0.08), 0.58, 0.032, fill(white))
        }
    }
    return art
}

let forestRows: [String] = [
    "                                                                                                                               ##",
    "                                                                                                                               ##",
    "                                                                                                                               ##",
    "                                                                                                                               ##",
    "                                                                                                                               ##",
    "                                           ooo                 ooo                                                             ##",
    "                                  ooooo                       =====                oooo                 oooo                   ##",
    "                                  =====                                                                 ====                   ##",
    "                                                     ooo                          -                oo                          ##",
    "                     ooo                                               oooo                                                    ##",
    "                            o o   ooooo  ^        Kooo   S C       |   ooo  B                    ooo  S     C                  ##",
    "     ooo                        ##########     ################       ##########                ###############  ooo           ##",
    "  P      f        oooo   B   C  ##########     ################       ##########  ooooo   xx    ###############     oooooo  G  ##",
    "###############   ########################xxxxx################       ###########################################################",
    "###############   #############################################       ###########################################################",
    "###############   #############################################       ###########################################################",
]

let caveRows: [String] = [
    "##           ############                ##############                                                      ##",
    "##           ############                ##############                                                      ##",
    "##           ############                ##############                                                      ##",
    "##                                       ##############                                                      ##",
    "##                                                                                                           ##",
    "##                         ooooo                                                                             ##",
    "##                         =====                              oooo                                           ##",
    "##                                  ooo                                       ooooo                          ##",
    "##                                            ooo                  S          =====                          ##",
    "##            ooo                C  -                        ##########                        ooo           ##",
    "##                                         K     B    ^      ##########     oo                               ##",
    "##   oo                  ##########      ##############      ########## |       B    CC          S  *     G  ##",
    "##P     *          S     ##########      ##############      ##########   ###############   ###################",
    "###########  ######################xxxxxx##############      ##########   ###############xxx###################",
    "###########  ##########################################xxxxxx##########   #####################################",
    "###########  ##########################################################   #####################################",
]

struct LevelInfo {
    let name: String
    let theme: Theme
    let rows: [String]
}

let levels = [LevelInfo(name: "DUSK FOREST", theme: .forest, rows: forestRows), LevelInfo(name: "CRYSTAL HOLLOW", theme: .cave, rows: caveRows)]

enum Foe { case beetle, slime }

struct Enemy {
    var kind: Foe
    var body = numen.physics.Body2()
    var dir: Float = -1
    var alive = true
    var gone: Float = 0
    var timer: Float = 1
    var roll: Float = 0
    var squash: Float = 0
    var grounded = false
}

struct Seed {
    var position: V2
    var taken = false
    var phase: Float
    var rise: Float = 0
}

struct Crate {
    var column: Int
    var row: Int
    var broken = false
    var shake: Float = 0
}

struct Spring {
    var position: V2
    var squeeze: Float = 0
}

struct Mover {
    var base: V2
    var reach: V2
    var period: Float
    var box = numen.physics.Box2()
    var velocity = V2()
}

struct Firefly {
    var base: V2
    var phase: Float
    var speed: Float
    var size: Float
}

enum Phase: String { case playing, dying, cleared, over }

let step: Float = 1.0 / 120.0
let heroHalf = v(0.28, 0.45)

final class Game {
    var level = 0
    var theme = Theme.forest
    var grid = numen.physics.TileGrid()
    var tiles = numen.render.TileLayer()
    var decor: [(V2, Int32, Float)] = []
    var columns = 0
    var rows = 0
    var hero = numen.physics.PlatformerController()
    var seeds: [Seed] = []
    var enemies: [Enemy] = []
    var crates: [Crate] = []
    var springs: [Spring] = []
    var movers: [Mover] = []
    var checkpoints: [(V2, Bool)] = []
    var goal = V2()
    var start = V2()
    var respawn = V2()
    var solids = numen.physics.Solids()
    var score = 0
    var lives = 3
    var collected = 0
    var total = 0
    var phase = Phase.playing
    var timer: Float = 0
    var invulnerable: Float = 0
    var camera = Camera2D()
    var dust = numen.render.Particles2D(2400, 9)
    var lights = numen.render.Particles2D(1600, 21)
    var rng = Random(5)
    var clock: Float = 0
    var banner = ""
    var bannerTime: Float = 0
    var scarfPoints: [V2] = []
    var scarfOld: [V2] = []
    var wasGrounded = false
    var jumps = 0
    var squash = v(1, 1)
    var stride: Float = 0
    var deaths = 0
    var stomps = 0
    var broken = 0
    var bounces = 0
    var flies: [Firefly] = []
    var runDust: Float = 0
    var event = ""
    var sounds: [String] = []

    init() {
        load(0, fresh: true)
    }

    func play(_ name: String) { sounds.append(name) }

    func load(_ index: Int, fresh: Bool) {
        level = index
        let info = levels[index]
        theme = info.theme
        rows = info.rows.count
        columns = info.rows.map { $0.count }.max() ?? 0
        grid = numen.physics.TileGrid(Int32(columns), Int32(rows), 1)
        tiles = numen.render.TileLayer(Int32(columns), Int32(rows), 1)
        seeds = []
        enemies = []
        crates = []
        springs = []
        movers = []
        checkpoints = []
        decor = []
        flies = []
        if fresh {
            score = 0
            lives = 3
            collected = 0
            deaths = 0
            stomps = 0
            broken = 0
            bounces = 0
        }
        total = 0
        clock = 0
        stride = 0
        runDust = 0
        timer = 0
        event = ""
        sounds = []
        rng = Random(UInt32(5 + index))
        dust = numen.render.Particles2D(2400, UInt32(9 + index))
        lights = numen.render.Particles2D(1600, UInt32(21 + index))
        let cells: [[Character]] = info.rows.map { Array($0) + Array(repeating: " ", count: columns - $0.count) }
        func at(_ c: Int, _ r: Int) -> Character {
            if c < 0 || c >= columns { return "#" }
            if r < 0 { return "#" }
            if r >= rows { return " " }
            return cells[rows - 1 - r][c]
        }
        var decorRng = Random(UInt32(101 + index))
        for r in 0..<rows {
            for c in 0..<columns {
                let ch = at(c, r)
                let x = Float(c), y = Float(r)
                switch ch {
                case "#":
                    grid.set(Int32(c), Int32(r), .Solid)
                    var mask = 0
                    if at(c, r + 1) != "#" { mask |= 1 }
                    if at(c + 1, r) != "#" { mask |= 2 }
                    if at(c, r - 1) != "#" { mask |= 4 }
                    if at(c - 1, r) != "#" { mask |= 8 }
                    tiles.set(Int32(c), Int32(r), art.tiles[theme.rawValue][mask])
                    if mask & 1 != 0 && at(c, r + 1) == " " && decorRng.next() < 0.22 {
                        let pick = art.decor[theme.rawValue][decorRng.next() < 0.5 ? 0 : 1]
                        decor.append((v(x + 0.5, y + 1), pick, decorRng.range(0.6, 1.0)))
                    }
                case "=":
                    grid.set(Int32(c), Int32(r), .OneWay)
                    tiles.set(Int32(c), Int32(r), -1)
                case "x":
                    grid.set(Int32(c), Int32(r), .Hazard)
                case "o":
                    seeds.append(Seed(position: v(x + 0.5, y + 0.5), phase: Float(c) * 0.7))
                    total += 1
                case "B", "S":
                    var e = Enemy(kind: ch == "B" ? .beetle : .slime)
                    e.body.position = v(x + 0.5, y)
                    e.body.half = ch == "B" ? v(0.36, 0.38) : v(0.4, 0.33)
                    e.timer = 0.6 + Float(c % 5) * 0.2
                    enemies.append(e)
                case "C":
                    crates.append(Crate(column: c, row: r))
                    total += 1
                case "^":
                    springs.append(Spring(position: v(x + 0.5, y)))
                case "-":
                    movers.append(Mover(base: v(x + 0.5, y + 0.5), reach: v(2.5, 0), period: 4.2))
                case "|":
                    movers.append(Mover(base: v(x + 0.5, y), reach: v(0, 2.4), period: 3.6))
                case "K":
                    checkpoints.append((v(x + 0.5, y), false))
                case "G":
                    goal = v(x + 0.5, y)
                case "P":
                    start = v(x + 0.5, y)
                case "f", "*":
                    decor.append((v(x + 0.5, y), art.decor[theme.rawValue][0], 1))
                default:
                    break
                }
            }
        }
        var flyRng = Random(UInt32(7 + index * 3))
        for _ in 0..<Int(Float(columns) * 0.6) {
            flies.append(Firefly(base: v(flyRng.range(0, Float(columns)), flyRng.range(2, Float(rows) - 3)), phase: flyRng.range(0, 6.28),
                                 speed: flyRng.range(0.3, 0.9), size: flyRng.range(0.25, 0.6)))
        }
        respawn = start
        camera = Camera2D()
        camera.height = 13
        camera.low = v(0, -1)
        camera.high = v(Float(columns), Float(rows) + 1)
        dust.clear()
        lights.clear()
        clock = 0
        banner = "SORREL IN " + info.name
        bannerTime = 2.6
        phase = .playing
        timer = 0
        spawn()
        moveMovers()
    }

    func spawn() {
        hero = numen.physics.PlatformerController()
        hero.body.half = heroHalf
        hero.place(respawn)
        jumps = 0
        wasGrounded = false
        squash = v(1, 1)
        invulnerable = 1.2
        camera.snap(hero.body.position, 16.0 / 9.0)
        scarfPoints = (0..<7).map { i in v(respawn.x - Float(i) * 0.1, respawn.y + 0.72) }
        scarfOld = scarfPoints
    }

    func moveMovers() {
        for i in movers.indices {
            let m = movers[i]
            let w = 2 * Float.pi / m.period
            let s = sin(clock * w), c = cos(clock * w)
            let centre = v(m.base.x + m.reach.x * s, m.base.y + m.reach.y * s)
            movers[i].box = numen.physics.Box2(low: v(centre.x - 1.5, centre.y - 0.5), high: v(centre.x + 1.5, centre.y))
            movers[i].velocity = v(m.reach.x * w * c, m.reach.y * w * c)
        }
        solids.clear()
        for m in movers {
            solids.push_back(numen.physics.Solid2(box: m.box, velocity: m.velocity, oneWay: true, enabled: true))
        }
        for c in crates {
            let b = numen.physics.Box2(low: v(Float(c.column), Float(c.row)), high: v(Float(c.column + 1), Float(c.row + 1)))
            solids.push_back(numen.physics.Solid2(box: b, velocity: V2(), oneWay: false, enabled: !c.broken))
        }
    }

    func controls(_ input: Input) -> numen.physics.PlatformerInput {
        var i = numen.physics.PlatformerInput()
        var axis: Float = 0
        if input.isDown("right") || input.isDown("d") { axis += 1 }
        if input.isDown("left") || input.isDown("a") { axis -= 1 }
        if input.stick != 0 && axis == 0 { axis = input.stick }
        i.move = axis
        i.jump = input.isDown("space") || input.isDown("up") || input.isDown("w") || input.isDown("z")
        i.run = input.isDown("shift") || input.isDown("x")
        i.down = input.isDown("down") || input.isDown("s")
        return i
    }

    func tick(_ input: Input) {
        clock += step
        bannerTime = max(0, bannerTime - step)
        moveMovers()
        switch phase {
        case .playing: playing(controls(input))
        case .dying: dying()
        case .cleared: clearing()
        case .over: ending()
        }
        enemiesStep()
        for i in springs.indices { springs[i].squeeze = max(0, springs[i].squeeze - step * 4) }
        for i in crates.indices { crates[i].shake = max(0, crates[i].shake - step * 4) }
        for i in seeds.indices where seeds[i].rise > 0 {
            seeds[i].position.y += seeds[i].rise * step
            seeds[i].rise = max(0, seeds[i].rise - 14 * step)
        }
        scarf()
        ambience()
        dust.update(step)
        lights.update(step)
        squash = v(squash.x + (1 - squash.x) * min(1, step * 12), squash.y + (1 - squash.y) * min(1, step * 12))
        let aspect: Float = 16.0 / 9.0
        camera.track(hero.body.position, hero.body.velocity, hero.grounded, step, aspect)
    }

    func burst(_ at: V2, _ colour: Rgba, count: Int32, speed: Float, frame: Int32, life: Float = 0.6, size: Float = 0.2,
               gravity: Float = 6, glow: Bool = false, up: Float = 1) {
        var b = numen.render.Burst()
        b.count = count
        b.position = at
        b.velocity = v(0, up)
        b.spread = v(speed, speed)
        b.life = life
        b.lifeSpread = life * 0.4
        b.size = size
        b.endSize = size * 0.2
        b.gravity = gravity
        b.drag = 2
        b.spin = 6
        b.frame = frame
        b.colour = colour
        b.endColour = alpha(colour, 0)
        if glow { lights.burst(b) } else { dust.burst(b) }
    }

    func heroBox() -> numen.physics.Box2 { hero.body.box() }

    func playing(_ input: numen.physics.PlatformerInput) {
        controlsHeld = input.jump
        let falling = hero.body.velocity.y
        let before = hero.jumps
        let contact = hero.step(input, step, grid, solids)
        let moverCount = movers.count
        if hero.jumps > before {
            play("jump")
            squash = v(0.82, 1.2)
            burst(hero.body.position, alpha(looks[theme.rawValue].stone, 0.7), count: 6, speed: 1.5, frame: art.dot, life: 0.35, size: 0.18, gravity: 2)
        }
        if contact.ceilingSolid >= moverCount {
            smash(Int(contact.ceilingSolid) - moverCount)
            hero.body.velocity.y = min(hero.body.velocity.y, -1)
        }
        if hero.grounded && hero.carrier >= moverCount && falling < -9 && !crates[Int(hero.carrier) - moverCount].broken {
            smash(Int(hero.carrier) - moverCount)
            hero.launch(input.jump ? 15 : 11, true)
        }
        if hero.grounded && !wasGrounded && falling < -5 {
            play("land")
            let k = min(1, -falling / 24)
            squash = v(1 + 0.25 * k, 1 - 0.25 * k)
            burst(hero.body.position, alpha(looks[theme.rawValue].stone, 0.7), count: Int32(4 + 8 * k), speed: 2.5, frame: art.dot, life: 0.4, size: 0.2, gravity: 1, up: 0.6)
        }
        if hero.grounded && abs(hero.body.velocity.x) > 7 {
            runDust += step
            if runDust > 0.07 {
                runDust = 0
                burst(v(hero.body.position.x - (hero.facingRight ? 0.2 : -0.2), hero.body.position.y + 0.05), alpha(looks[theme.rawValue].stone, 0.5),
                      count: 1, speed: 0.6, frame: art.dot, life: 0.4, size: 0.22, gravity: -0.5, up: 0.5)
            }
        }
        wasGrounded = hero.grounded
        stride += abs(hero.body.velocity.x) * step
        invulnerable = max(0, invulnerable - step)
        let box = heroBox()
        for i in springs.indices {
            let s = springs[i]
            let pad = numen.physics.Box2(low: v(s.position.x - 0.42, s.position.y), high: v(s.position.x + 0.42, s.position.y + 0.55))
            if hero.body.velocity.y <= 0 && box.overlaps(pad) && hero.body.position.y > s.position.y - 0.05 {
                hero.launch(28, false)
                springs[i].squeeze = 1
                squash = v(0.75, 1.3)
                bounces += 1
                play("spring")
                burst(v(s.position.x, s.position.y + 0.6), looks[theme.rawValue].glow, count: 10, speed: 3, frame: art.spark, life: 0.5, size: 0.3, gravity: 0, glow: true)
            }
        }
        for i in seeds.indices where !seeds[i].taken {
            let p = seeds[i].position
            let near = numen.physics.Box2(low: v(p.x - 0.35, p.y - 0.4), high: v(p.x + 0.35, p.y + 0.4))
            if box.overlaps(near) {
                seeds[i].taken = true
                collected += 1
                score += 10
                play("seed")
                burst(p, hex(0xffe08a), count: 12, speed: 3, frame: art.spark, life: 0.5, size: 0.28, gravity: 0, glow: true, up: 0.5)
                if collected % 50 == 0 {
                    lives += 1
                    banner = "EXTRA LIFE"
                    bannerTime = 1.6
                }
            }
        }
        for i in checkpoints.indices where !checkpoints[i].1 {
            let p = checkpoints[i].0
            if abs(hero.body.position.x - p.x) < 0.6 && abs(hero.body.position.y - p.y) < 2 {
                checkpoints[i].1 = true
                respawn = p
                play("checkpoint")
                banner = "CHECKPOINT"
                bannerTime = 1.4
                burst(v(p.x + 0.26, p.y + 1.55), hex(0xffd27a), count: 18, speed: 3, frame: art.spark, life: 0.8, size: 0.3, gravity: -1, glow: true)
            }
        }
        if abs(hero.body.position.x - goal.x) < 0.9 && hero.body.position.y < goal.y + 3 && hero.body.position.y >= goal.y - 0.5 {
            phase = .cleared
            timer = 0
            score += 500 + lives * 100
            play("goal")
            banner = level + 1 < levels.count ? "LEVEL CLEAR" : "WELL DONE SORREL"
            bannerTime = 3
            event = "cleared"
            return
        }
        if contact.hazard && invulnerable <= 0 { hurt() }
        if hero.body.position.y < -2 { hurt(fell: true) }
    }

    func smash(_ index: Int) {
        guard index >= 0, index < crates.count, !crates[index].broken else { return }
        crates[index].broken = true
        broken += 1
        score += 50
        let centre = v(Float(crates[index].column) + 0.5, Float(crates[index].row) + 0.5)
        play("crate")
        camera.shake(0.35)
        burst(centre, hex(0xc8884a), count: 16, speed: 4.5, frame: art.chip, life: 0.9, size: 0.26, gravity: 18, up: 3)
        seeds.append(Seed(position: centre, taken: false, phase: 0, rise: 4))
        moveMovers()
    }

    func hurt(fell: Bool = false) {
        guard phase == .playing else { return }
        phase = .dying
        timer = 0
        lives -= 1
        deaths += 1
        event = fell ? "fell" : "hurt"
        play("hurt")
        camera.shake(0.6)
        hero.body.velocity = v(hero.facingRight ? -3 : 3, fell ? 0 : 13)
        burst(v(hero.body.position.x, hero.body.position.y + 0.5), hex(0xffffff), count: 14, speed: 3.5, frame: art.spark, life: 0.6, size: 0.3, gravity: 0, glow: true)
    }

    func dying() {
        timer += step
        hero.body.velocity.y -= 40 * step
        hero.body.position = V2(x: hero.body.position.x + hero.body.velocity.x * step, y: hero.body.position.y + hero.body.velocity.y * step)
        if timer > 1.2 {
            if lives > 0 {
                phase = .playing
                spawn()
            } else {
                phase = .over
                timer = 0
                banner = "GAME OVER"
                bannerTime = 3
            }
        }
    }

    func clearing() {
        timer += step
        hero.body.velocity = v(0, 0)
        if Int(timer * 20) % 2 == 0 {
            burst(v(goal.x + rng.range(-0.9, 0.9), goal.y + rng.range(0.3, 2.8)), looks[theme.rawValue].glow, count: 1, speed: 0.6, frame: art.spark,
                  life: 0.9, size: 0.3, gravity: -1.5, glow: true)
        }
        if timer > 3 {
            let next = (level + 1) % levels.count
            load(next, fresh: next == 0)
        }
    }

    func ending() {
        timer += step
        if timer > 3 { load(0, fresh: true) }
    }

    func enemiesStep() {
        let options = numen.physics.MoveOptions()
        for i in enemies.indices {
            var e = enemies[i]
            if !e.alive {
                e.gone += step
                e.body.velocity.y -= 30 * step
                e.body.position = V2(x: e.body.position.x + e.body.velocity.x * step, y: e.body.position.y + e.body.velocity.y * step)
                e.roll += step * 9
                enemies[i] = e
                continue
            }
            if abs(e.body.position.x - camera.centre.x) > 24 {
                continue
            }
            e.body.velocity.y = max(e.body.velocity.y - 40 * step, -20)
            switch e.kind {
            case .beetle:
                e.body.velocity.x = e.dir * 2.4
            case .slime:
                if e.grounded {
                    e.body.velocity.x = 0
                    e.timer -= step
                    let dx = hero.body.position.x - e.body.position.x
                    if e.timer <= 0 && abs(dx) < 9 {
                        e.dir = dx >= 0 ? 1 : -1
                        e.body.velocity = v(e.dir * 3, 10.5)
                        e.timer = 1.5
                        e.squash = -0.35
                        if abs(dx) < 12 { play("hop") }
                    } else if e.timer <= 0 {
                        e.timer = 0.5
                    }
                }
            }
            let contact = numen.physics.move(&e.body, e.body.velocity * step, grid, solids, options)
            let landed = contact.ground && !e.grounded
            e.grounded = contact.ground
            if contact.ground && e.body.velocity.y < 0 {
                if landed && e.kind == .slime { e.squash = 0.35 }
                e.body.velocity.y = 0
            }
            if contact.left || contact.right { e.dir = -e.dir }
            if e.kind == .beetle && e.grounded {
                let ahead = v(e.body.position.x + e.dir * (e.body.half.x + 0.1), e.body.position.y - 0.3)
                let below = grid.atPoint(ahead)
                if below == .Empty || below == .Hazard { e.dir = -e.dir }
                e.roll -= e.body.velocity.x * step / 0.4
            }
            e.squash += (0 - e.squash) * min(1, step * 8)
            if contact.hazard || e.body.position.y < -3 { e.alive = false }
            if phase == .playing {
                let enemyBox = numen.physics.Box2(low: v(e.body.position.x - e.body.half.x * 0.85, e.body.position.y),
                                                  high: v(e.body.position.x + e.body.half.x * 0.85, e.body.position.y + e.body.half.y * 1.8))
                if heroBox().overlaps(enemyBox) {
                    let feet = hero.body.position.y
                    if hero.body.velocity.y < 0.5 && feet > e.body.position.y + e.body.half.y * 0.8 {
                        e.alive = false
                        e.body.velocity = v(hero.body.velocity.x * 0.4, 6)
                        stomps += 1
                        score += 100
                        hero.launch(controlsHeld ? 16 : 11, true)
                        squash = v(0.8, 1.2)
                        play("stomp")
                        camera.shake(0.25)
                        burst(v(e.body.position.x, e.body.position.y + 0.4), e.kind == .slime ? looks[theme.rawValue].slime : looks[theme.rawValue].shell,
                              count: 14, speed: 4, frame: art.dot, life: 0.6, size: 0.24, gravity: 12, up: 2)
                    } else if invulnerable <= 0 {
                        enemies[i] = e
                        hurt()
                        continue
                    }
                }
            }
            enemies[i] = e
        }
    }

    var controlsHeld = false

    func scarf() {
        let facing: Float = hero.facingRight ? 1 : -1
        let anchor = v(hero.body.position.x - facing * 0.12, hero.body.position.y + 0.72 * squash.y)
        guard scarfPoints.count == 7 else { return }
        let wind = v(-facing * 0.6 + sin(clock * 3) * 0.3, 0.2)
        for i in 1..<scarfPoints.count {
            let p = scarfPoints[i], o = scarfOld[i]
            let next = V2(x: p.x + (p.x - o.x) * 0.92 + wind.x * step * step * 10, y: p.y + (p.y - o.y) * 0.92 - 7 * step * step + wind.y * step * step * 10)
            scarfOld[i] = p
            scarfPoints[i] = next
        }
        scarfPoints[0] = anchor
        scarfOld[0] = anchor
        let rest: Float = 0.09
        for _ in 0..<4 {
            for i in 1..<scarfPoints.count {
                let a = scarfPoints[i - 1], b = scarfPoints[i]
                let d = b - a
                let l = max(numen.length(d), 1e-5)
                scarfPoints[i] = a + d * (rest / l)
            }
        }
    }

    func ambience() {
        let low = camera.viewLow(16.0 / 9.0, v(1, 1)), high = camera.viewHigh(16.0 / 9.0, v(1, 1))
        if theme == .forest {
            if rng.next() < 0.06 {
                var p = numen.render.Particle()
                p.position = v(rng.range(low.x, high.x + 4), high.y + 0.5)
                p.velocity = v(rng.range(-1.6, -0.6), rng.range(-1.2, -0.7))
                p.life = 9
                p.size = rng.range(0.22, 0.34)
                p.endSize = p.size
                p.spin = rng.range(-2, 2)
                p.frame = art.leaf
                let hue = [hex(0xe0703a), hex(0xd8a040), hex(0xb04a4a)][Int(rng.next() * 2.99)]
                p.colour = hue
                p.endColour = alpha(hue, 0.6)
                dust.emit(p)
            }
        } else {
            if rng.next() < 0.05 {
                var p = numen.render.Particle()
                p.position = v(rng.range(low.x, high.x), high.y)
                p.velocity = v(0, -1)
                p.gravity = 14
                p.life = 2
                p.size = 0.16
                p.endSize = 0.12
                p.frame = art.drop
                p.colour = alpha(hex(0x9ae6ff), 0.8)
                p.endColour = alpha(hex(0x9ae6ff), 0.4)
                dust.emit(p)
            }
            if rng.next() < 0.08 {
                var p = numen.render.Particle()
                p.position = v(rng.range(low.x, high.x), low.y + rng.range(0, 3))
                p.velocity = v(rng.range(-0.2, 0.2), rng.range(0.3, 0.7))
                p.life = 6
                p.size = rng.range(0.2, 0.4)
                p.endSize = 0.05
                p.frame = art.glow
                p.colour = alpha(hex(0xa0ffe0), 0.7)
                p.endColour = alpha(hex(0xc08aff), 0)
                lights.emit(p)
            }
        }
    }
}

let art = paintArt()
let game = Game()

struct StripPlace {
    let parallax: Float
    let bottom: Float
    let tint: Rgba
    var base: Rgba? = nil
}

let forestPlaces = [
    StripPlace(parallax: 0.03, bottom: 0.5, tint: white), StripPlace(parallax: 0.08, bottom: -4.5, tint: white, base: hex(0x8a5a8a)),
    StripPlace(parallax: 0.22, bottom: -5.8, tint: white, base: hex(0x3f2c5e)), StripPlace(parallax: 0.5, bottom: -6.5, tint: hex(0xe8e0ff)),
    StripPlace(parallax: 1.35, bottom: -7.7, tint: white),
]
let cavePlaces = [
    StripPlace(parallax: 0.12, bottom: -8, tint: white), StripPlace(parallax: 0.3, bottom: -8, tint: white),
    StripPlace(parallax: 0.55, bottom: -8, tint: white), StripPlace(parallax: 1.35, bottom: -7.7, tint: white),
]

let canvas = Canvas(step: Double(step))
let sceneryTexture = canvas.texture(art.scenery)
let spriteTexture = canvas.texture(art.sprites)
let skyLayer = canvas.layer(sceneryTexture)
let farGlow = canvas.layer(spriteTexture, blend: .additive)
let stripLayers = (0..<4).map { _ in canvas.layer(sceneryTexture) }
let worldLayer = canvas.layer(spriteTexture)
let glowLayer = canvas.layer(spriteTexture, blend: .additive)
let frontLayer = canvas.layer(sceneryTexture)
let shadeLayer = canvas.layer(spriteTexture)
let hudLayer = canvas.layer(spriteTexture)

func sprite(_ frame: Int32, _ at: V2, _ size: V2, pivot: V2 = v(0.5, 0), rotation: Float = 0, flip: Bool = false, colour: Rgba = white) -> Sprite {
    var s = Sprite()
    s.frame = frame
    s.position = at
    s.size = size
    s.pivot = pivot
    s.rotation = rotation
    s.flipX = flip
    s.colour = colour
    return s
}

func put(_ layer: CanvasLayer, _ s: Sprite) { layer.batch.add(art.sprites, s) }

func strips(_ aspect: Float) {
    let places = game.theme == .forest ? forestPlaces : cavePlaces
    let sizes = game.theme == .forest ? stripSizes : caveStripSizes
    let frames = art.strips[game.theme.rawValue]
    let count = places.count - 1
    for (i, layer) in stripLayers.enumerated() {
        layer.batch.clear()
        layer.visible = i < count
        guard i < count else { continue }
        fill(layer, frames[i], sizes[i], places[i], aspect)
    }
    frontLayer.batch.clear()
    fill(frontLayer, frames[count], sizes[count], places[count], aspect)
}

func fill(_ layer: CanvasLayer, _ frame: Int32, _ size: (Float, Float), _ place: StripPlace, _ aspect: Float) {
    let p = place.parallax
    layer.view(game.camera, aspect: aspect, parallax: v(p, p))
    let low = game.camera.viewLow(aspect, v(p, p)), high = game.camera.viewHigh(aspect, v(p, p))
    let c = game.camera.centre.y
    let y0 = c * p + place.bottom - (c - 7.5) * 0.15
    if let base = place.base { layer.batch.gradient(art.scenery, v(low.x - 1, low.y - 1), v(high.x + 1, y0 + 0.08), base, base) }
    var k = (low.x / size.0).rounded(.down)
    while k * size.0 < high.x {
        layer.batch.add(art.scenery, sprite(frame, v(k * size.0, y0), v(size.0 + 0.02, size.1), pivot: v(0, 0), colour: place.tint))
        k += 1
    }
}

func text(_ layer: CanvasLayer, _ words: String, _ at: V2, _ height: Float, _ colour: Rgba = white, centred: Bool = false) {
    let advance = height * 0.62
    var x = centred ? at.x - Float(words.count) * advance / 2 : at.x
    for c in words {
        if let f = art.font[c] { put(layer, sprite(f, v(x, at.y), v(height * 0.667, height), pivot: v(0, 0), colour: colour)) }
        x += advance
    }
}

func digits(_ value: Int, _ count: Int) -> String {
    let s = String(max(value, 0))
    return String(repeating: "0", count: max(0, count - s.count)) + s
}

func drawHero(_ layer: CanvasLayer) {
    let h = game.hero
    let facing = h.facingRight
    var name = "idle"
    var index = Int(game.clock * 3) % 4
    if game.phase == .dying {
        name = "hurt"
        index = 0
    } else {
        switch h.motion {
        case .Run:
            name = "run"
            index = Int(game.stride / 0.32) % 8
        case .Jump: name = "jump"; index = 0
        case .Fall: name = "fall"; index = 0
        case .Land: name = "land"; index = 0
        default: break
        }
    }
    let frames = art.hero[name] ?? art.hero["idle"]!
    let frame = frames[min(index, frames.count - 1)]
    let blink = game.invulnerable > 0 && Int(game.invulnerable * 14) % 2 == 0
    let colour = blink ? alpha(white, 0.35) : white
    let points = game.scarfPoints
    let scarfColour = blink ? alpha(scarf, 0.35) : scarf
    for i in 1..<points.count {
        let w: Float = 0.13 - Float(i) * 0.012
        layer.batch.line(art.sprites, art.sprites.white(), points[i - 1], points[i], w, i % 2 == 0 ? scarfColour : blend(scarfColour, scarfDeep, 0.4))
        put(layer, sprite(art.dot, points[i], v(w * 1.25, w * 1.25), pivot: v(0.5, 0.5), colour: scarfColour))
    }
    put(layer, sprite(frame, v(h.body.position.x, h.body.position.y - 0.1 * game.squash.y), v(1.5 * game.squash.x, 1.5 * game.squash.y),
                      pivot: v(0.5, 0), rotation: game.phase == .dying ? game.timer * 6 : 0, flip: !facing, colour: colour))
}

func drawWorld(_ aspect: Float) {
    let look = looks[game.theme.rawValue]
    let camera = game.camera
    let low = camera.viewLow(aspect, v(1, 1)), high = camera.viewHigh(aspect, v(1, 1))
    worldLayer.batch.clear()
    glowLayer.batch.clear()
    worldLayer.view(camera, aspect: aspect)
    glowLayer.view(camera, aspect: aspect)
    let t = game.clock
    for (at, frame, size) in game.decor where at.x > low.x - 1 && at.x < high.x + 1 {
        let sway = sin(t * 1.6 + at.x) * 0.06
        put(worldLayer, sprite(frame, at, v(size, size), pivot: v(0.5, 0.02), rotation: sway, colour: look.tint))
        if game.theme == .cave { put(glowLayer, sprite(art.glow, v(at.x, at.y + 0.4), v(1.6, 1.6), pivot: v(0.5, 0.5), colour: alpha(look.glow, 0.25 + 0.1 * sin(t * 2 + at.x)))) }
    }
    let arch = art.arch[game.theme.rawValue]
    put(worldLayer, sprite(arch, v(game.goal.x, game.goal.y), v(3, 4), pivot: v(0.5, 0)))
    for k in 0..<6 {
        let a = t * 0.9 + Float(k) * 1.047
        let r: Float = 0.8 + 0.1 * sin(t * 2 + Float(k))
        let p = v(game.goal.x + cos(a) * r * 0.7, game.goal.y + 1.6 + sin(a) * r)
        put(glowLayer, sprite(art.rune[k], p, v(0.36, 0.42), pivot: v(0.5, 0.5), colour: alpha(look.glow, 0.7)))
    }
    put(glowLayer, sprite(art.glow, v(game.goal.x, game.goal.y + 1.6), v(3.6, 4.2), pivot: v(0.5, 0.5), colour: alpha(look.glow, 0.35 + 0.1 * sin(t * 1.7))))
    for (p, lit) in game.checkpoints {
        put(worldLayer, sprite(art.post, p, v(1, 2), pivot: v(0.5, 0)))
        let swing = sin(t * 2.2 + p.x) * 0.08
        put(worldLayer, sprite(art.lantern[lit ? 1 : 0], v(p.x + 0.26, p.y + 1.44), v(0.5, 0.6), pivot: v(0.5, 1), rotation: swing))
        if lit { put(glowLayer, sprite(art.glow, v(p.x + 0.26, p.y + 1.15), v(2.4, 2.4), pivot: v(0.5, 0.5), colour: alpha(hex(0xffc060), 0.55 + 0.1 * sin(t * 9)))) }
    }
    _ = game.tiles.draw(&worldLayer.batch, art.sprites, low, high, look.tint)
    for c in 0..<game.columns where Float(c) > low.x - 1 && Float(c) < high.x + 1 {
        for r in 0..<game.rows {
            let cell = game.grid.at(Int32(c), Int32(r))
            if cell == .OneWay {
                put(worldLayer, sprite(art.planks[game.theme.rawValue], v(Float(c), Float(r) + 0.5), v(1, 0.5), pivot: v(0, 0), colour: look.tint))
            } else if cell == .Hazard {
                put(worldLayer, sprite(art.thorns[game.theme.rawValue], v(Float(c), Float(r)), v(1, 1), pivot: v(0, 0), colour: look.tint))
            }
        }
    }
    for m in game.movers {
        put(worldLayer, sprite(art.movers[game.theme.rawValue], v(m.box.low.x, m.box.high.y - 0.6), v(3, 0.6), pivot: v(0, 0), colour: look.tint))
        if game.theme == .cave { put(glowLayer, sprite(art.glow, v(m.box.low.x + 1.5, m.box.high.y - 0.3), v(3.4, 1.2), pivot: v(0.5, 0.5), colour: alpha(look.glow, 0.3))) }
    }
    for c in game.crates where !c.broken {
        let jitter = c.shake > 0 ? sin(t * 80) * 0.04 * c.shake : 0
        put(worldLayer, sprite(art.crate, v(Float(c.column) + jitter, Float(c.row)), v(1, 1), pivot: v(0, 0), colour: look.tint))
    }
    for s in game.springs {
        put(worldLayer, sprite(art.spring[s.squeeze > 0.4 ? 1 : 0], s.position, v(1, 1), pivot: v(0.5, 0), colour: look.tint))
    }
    for s in game.seeds where !s.taken && s.position.x > low.x - 1 && s.position.x < high.x + 1 {
        let bob = sin(t * 3 + s.phase) * 0.08
        let p = v(s.position.x, s.position.y + bob)
        put(worldLayer, sprite(art.seed, p, v(0.6, 0.6), pivot: v(0.5, 0.5), rotation: sin(t * 2 + s.phase) * 0.2))
        put(glowLayer, sprite(art.glow, p, v(1.3, 1.3), pivot: v(0.5, 0.5), colour: alpha(hex(0xffc84a), 0.45 + 0.15 * sin(t * 4 + s.phase))))
    }
    for e in game.enemies where e.gone < 1.5 && e.body.position.x > low.x - 2 && e.body.position.x < high.x + 2 {
        let p = e.body.position
        let fade = e.alive ? 1 : max(0, 1 - e.gone)
        switch e.kind {
        case .beetle:
            put(worldLayer, sprite(art.beetle[game.theme.rawValue], v(p.x, p.y + 0.42), v(0.92, 0.92), pivot: v(0.5, 0.5), rotation: e.roll, colour: alpha(white, fade)))
            if e.alive { put(worldLayer, sprite(art.beetleFace, v(p.x + e.dir * 0.2, p.y + 0.36), v(0.5, 0.4), pivot: v(0.5, 0.5), flip: e.dir < 0)) }
        case .slime:
            let k = e.squash
            let wobble = e.alive ? sin(t * 6 + p.x) * 0.03 : 0
            let size = e.alive ? v(1.1 * (1 + k * 0.6 + wobble), 1 * (1 - k * 0.6 - wobble)) : v(1.6 * fade + 0.01, 0.4 * fade + 0.01)
            put(worldLayer, sprite(art.slime[game.theme.rawValue], v(p.x, p.y - 0.04), size, pivot: v(0.5, 0), colour: alpha(white, 0.92 * fade)))
            if e.alive { put(worldLayer, sprite(art.slimeFace, v(p.x + e.dir * 0.08, p.y + size.y * 0.32), v(0.6 * size.x / 1.1, 0.4 * size.y), pivot: v(0.5, 0.5), flip: e.dir < 0)) }
        }
    }
    drawHero(worldLayer)
    _ = game.dust.draw(&worldLayer.batch, art.sprites)
    _ = game.lights.draw(&glowLayer.batch, art.sprites)
    for f in game.flies {
        let p = v(f.base.x + sin(t * f.speed + f.phase) * 1.6, f.base.y + sin(t * f.speed * 1.3 + f.phase * 2) * 0.9)
        guard p.x > low.x - 1 && p.x < high.x + 1 && p.y > low.y - 1 && p.y < high.y + 1 else { continue }
        let pulse = 0.5 + 0.5 * sin(t * 2.5 + f.phase * 3)
        let hue = game.theme == .forest ? hex(0xd8ff7a) : hex(0x7af0ff)
        put(glowLayer, sprite(art.glow, p, v(f.size * 1.6, f.size * 1.6), pivot: v(0.5, 0.5), colour: alpha(hue, 0.35 * pulse)))
        put(glowLayer, sprite(art.dot, p, v(0.12, 0.12), pivot: v(0.5, 0.5), colour: alpha(white, 0.8 * pulse)))
    }
}

func drawSky(_ aspect: Float) {
    let look = looks[game.theme.rawValue]
    skyLayer.batch.clear()
    skyLayer.screen(width: 1, height: 1)
    skyLayer.batch.gradient(art.scenery, v(0, 0), v(1, 0.45), look.skyLow, look.skyMid)
    skyLayer.batch.gradient(art.scenery, v(0, 0.45), v(1, 1), look.skyMid, look.skyTop)
    farGlow.batch.clear()
    let p: Float = 0.02
    farGlow.view(game.camera, aspect: aspect, parallax: v(p, p))
    let c = game.camera.centre
    if game.theme == .forest {
        let sun = v(c.x * p + 4, c.y * p + 0.6)
        put(farGlow, sprite(art.glow, sun, v(16, 16), pivot: v(0.5, 0.5), colour: alpha(hex(0xff9a50), 0.45)))
        put(farGlow, sprite(art.glow, sun, v(4.2, 4.2), pivot: v(0.5, 0.5), colour: alpha(hex(0xffe0a0), 0.8)))
        put(farGlow, sprite(art.dot, sun, v(2.2, 2.2), pivot: v(0.5, 0.5), colour: alpha(hex(0xfff0c8), 0.9)))
    } else {
        for k in 0..<5 {
            let a = Float(k) * 1.3
            let q = v(c.x * p - 10 + Float(k) * 5, c.y * p + 2 * sin(a))
            put(farGlow, sprite(art.glow, q, v(9, 9), pivot: v(0.5, 0.5), colour: alpha(k % 2 == 0 ? hex(0x3a8ab0) : hex(0x6a4ab0), 0.25 + 0.08 * sin(game.clock * 0.5 + a))))
        }
    }
}

func drawHud(_ aspect: Float) {
    shadeLayer.batch.clear()
    let width = 9 * aspect
    shadeLayer.screen(width: width, height: 9)
    let dark = hex(0x000000)
    shadeLayer.batch.gradient(art.sprites, v(0, 0), v(width, 1.3), alpha(dark, 0.45), alpha(dark, 0))
    shadeLayer.batch.gradient(art.sprites, v(0, 7.8), v(width, 9), alpha(dark, 0), alpha(dark, 0.4))
    hudLayer.batch.clear()
    hudLayer.screen(width: width, height: 9)
    put(hudLayer, sprite(art.seed, v(0.45, 8.35), v(0.55, 0.55), pivot: v(0.5, 0.5)))
    text(hudLayer, "x" + digits(game.collected, 3), v(0.8, 8.12), 0.48)
    for i in 0..<max(0, min(game.lives, 6)) {
        put(hudLayer, sprite(art.heart, v(3.4 + Float(i) * 0.62, 8.05), v(0.6, 0.6), pivot: v(0.5, 0)))
    }
    text(hudLayer, digits(game.score, 6), v(width - 0.3 - 6 * 0.48 * 0.62, 8.12), 0.48)
    text(hudLayer, levels[game.level].name, v(width / 2, 8.2), 0.34, alpha(white, 0.75), centred: true)
    if game.bannerTime > 0 {
        let a = min(1, game.bannerTime * 2)
        shadeLayer.batch.gradient(art.sprites, v(0, 4.1), v(width, 4.6), alpha(dark, 0), alpha(dark, 0.45 * a))
        shadeLayer.batch.gradient(art.sprites, v(0, 4.6), v(width, 5.1), alpha(dark, 0.45 * a), alpha(dark, 0))
        text(hudLayer, game.banner, v(width / 2, 4.3), 0.62, alpha(hex(0xfff0c0), a), centred: true)
    }
    if game.phase == .dying || game.phase == .over || (game.phase == .cleared && game.timer > 2.4) {
        let k = game.phase == .cleared ? (game.timer - 2.4) / 0.6 : (game.phase == .over ? 0.6 : max(0, game.timer - 0.7) / 0.5)
        shadeLayer.batch.gradient(art.sprites, v(0, 0), v(width, 9), alpha(dark, min(1, k)), alpha(dark, min(1, k)))
    }
}

canvas.clear = (0.02, 0.02, 0.05)
canvas.draw = { canvas in
    let aspect = canvas.aspect
    drawSky(aspect)
    strips(aspect)
    drawWorld(aspect)
    drawHud(aspect)
}

var audio = numen.audio.Engine()
if !audio.start(std.string(""), 0, 256) {
    FileHandle.standardError.write("platformer: no audio device: \(String(audio.error()))\n".data(using: .utf8)!)
}

func tone(_ wave: numen.audio.Wave, _ from: Float, _ to: Float, _ duration: Float, volume: Float = 0.4, delay: Float = 0, attack: Float = 0.004,
          release: Float = 0.06, duty: Float = 0.5, vibrato: Float = 0, lowpass: Float = 0, seed: UInt32 = 1) -> numen.audio.Tone {
    var t = numen.audio.Tone()
    t.wave = wave
    t.start = from
    t.end = to
    t.duration = duration
    t.volume = volume
    t.delay = delay
    t.attack = attack
    t.release = release
    t.duty = duty
    t.vibrato = vibrato
    t.lowpass = lowpass
    t.seed = seed
    return t
}

let recipes: [(String, [numen.audio.Tone], Int32)] = [
    ("jump", [tone(.Square, 300, 640, 0.12, volume: 0.18, duty: 0.3, lowpass: 3500), tone(.Sine, 600, 1100, 0.1, volume: 0.12)], 3),
    ("land", [tone(.Noise, 1, 1, 0.05, volume: 0.25, release: 0.06, lowpass: 600), tone(.Sine, 120, 70, 0.06, volume: 0.25)], 3),
    ("seed", [tone(.Triangle, 1320, 1320, 0.06, volume: 0.22, release: 0.12), tone(.Triangle, 1976, 1976, 0.08, volume: 0.2, delay: 0.06, release: 0.2),
              tone(.Sine, 2637, 2637, 0.05, volume: 0.08, delay: 0.06, release: 0.25)], 6),
    ("stomp", [tone(.Square, 420, 110, 0.12, volume: 0.2, duty: 0.25, lowpass: 2200), tone(.Noise, 1, 1, 0.04, volume: 0.18, lowpass: 1800, seed: 3)], 3),
    ("crate", [tone(.Noise, 1, 1, 0.12, volume: 0.4, release: 0.12, lowpass: 1400, seed: 9), tone(.Square, 180, 90, 0.08, volume: 0.15, duty: 0.4, lowpass: 900)], 3),
    ("spring", [tone(.Sine, 220, 880, 0.25, volume: 0.3, release: 0.15, vibrato: 0.08, lowpass: 0), tone(.Triangle, 440, 1760, 0.2, volume: 0.1)], 2),
    ("hurt", [tone(.Saw, 520, 130, 0.35, volume: 0.22, release: 0.1, vibrato: 0.05, lowpass: 2000), tone(.Noise, 1, 1, 0.08, volume: 0.15, lowpass: 900, seed: 5)], 2),
    ("checkpoint", [tone(.Triangle, 784, 784, 0.08, volume: 0.25), tone(.Triangle, 988, 988, 0.08, volume: 0.25, delay: 0.09),
                    tone(.Triangle, 1175, 1175, 0.16, volume: 0.25, delay: 0.18, release: 0.3)], 1),
    ("goal", [tone(.Triangle, 523, 523, 0.12, volume: 0.25), tone(.Triangle, 659, 659, 0.12, volume: 0.25, delay: 0.13),
              tone(.Triangle, 784, 784, 0.12, volume: 0.25, delay: 0.26), tone(.Triangle, 1047, 1047, 0.4, volume: 0.28, delay: 0.39, release: 0.6),
              tone(.Sine, 262, 262, 0.8, volume: 0.15, delay: 0.39, release: 0.6)], 1),
    ("hop", [tone(.Sine, 180, 360, 0.08, volume: 0.12, release: 0.05, lowpass: 900)], 4),
]
for (name, tones, voices) in recipes {
    var list = numen.audio.Tones()
    for t in tones { list.push_back(t) }
    _ = audio.synthesize(std.string(name), list, voices)
}
audio.setBusVolume(std.string("master"), 0.6)

let host = Host(title: "Platformer - Open Numen", stage: .canvas(canvas))
canvas.tick = { _ in
    game.controlsHeld = host.input.isDown("space") || host.input.isDown("up") || host.input.isDown("w") || host.input.isDown("z")
    if host.input.isDown("r") && game.phase == .playing { game.load(game.level, fresh: false) }
    game.tick(host.input)
    for name in game.sounds { _ = audio.play(std.string(name), std.string("effects"), 1) }
    game.sounds.removeAll()
    audio.update()
}

func list(_ p: V2) -> String { String(format: "[%.3f,%.3f]", p.x, p.y) }

host.handle("hero") { _ in
    let h = game.hero
    return success([
        ("position", list(h.body.position)),
        ("velocity", list(h.body.velocity)),
        ("state", json(game.phase == .playing ? String(cString: numen.physics.motionName(h.motion)) : game.phase.rawValue)),
        ("grounded", h.grounded ? "true" : "false"),
        ("facing", json(h.facingRight ? "right" : "left")),
        ("jumps", String(h.jumps)),
        ("phase", json(game.phase.rawValue)),
        ("level", String(game.level + 1)),
        ("lives", String(game.lives)),
        ("score", String(game.score)),
        ("seeds", String(game.collected)),
        ("total", String(game.total)),
        ("deaths", String(game.deaths)),
        ("stomps", String(game.stomps)),
        ("crates", String(game.broken)),
        ("springs", String(game.bounces)),
        ("checkpoint", list(game.respawn)),
        ("goal", list(game.goal)),
        ("event", json(game.event)),
    ])
}

host.handle("world") { _ in
    let movers = game.movers.map { String(format: "[%.3f,%.3f,%.3f]", ($0.box.low.x + $0.box.high.x) / 2, $0.box.high.y, $0.velocity.y) }
    let enemies = game.enemies.map { String(format: "[%.3f,%.3f,%d]", $0.body.position.x, $0.body.position.y, $0.alive ? 1 : 0) }
    return success([
        ("movers", "[" + movers.joined(separator: ",") + "]"),
        ("enemies", "[" + enemies.joined(separator: ",") + "]"),
        ("columns", String(game.columns)),
        ("rows", String(game.rows)),
        ("particles", String(game.dust.live() + game.lights.live())),
    ])
}

host.handle("level") { arguments in
    guard arguments.count == 1, let n = Int(arguments[0]), (1...levels.count).contains(n) else { return failure("usage: level 1|2") }
    game.load(n - 1, fresh: true)
    canvas.redrawNow()
    return success([("level", String(n)), ("name", json(levels[n - 1].name))])
}

host.handle("audio") { arguments in
    var words = numen.audio.Words()
    for word in arguments { words.push_back(std.string(word)) }
    return String(audio.answer(words))
}

host.run()
