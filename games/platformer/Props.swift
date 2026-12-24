import Foundation
import NumenProcedural
import NumenRender

struct SpriteArt {
    var sheet: Sheet
    var fox = FoxFrames()
    var creatures: [Species: CreatureFrames] = [:]
    var boar = BoarFrames()
    var crate: Int32 = 0
    var splinters: [Int32] = []
    var rocks: [Int32] = []
    var mushroom: [Int32] = []
    var seed: Int32 = 0
    var post: Int32 = 0
    var lantern: [Int32] = []
    var glow: Int32 = 0
    var dot: Int32 = 0
    var spark: Int32 = 0
    var leaves: [Int32] = []
    var drop: Int32 = 0
    var mote: Int32 = 0
    var flames: [Int32] = []
    var smoke: Int32 = 0
    var beam: Int32 = 0
    var shadow: Int32 = 0
    var font: [Character: Int32] = [:]
    var logo: Int32 = 0
    var button: [Int32] = []
    var marker: Int32 = 0
}

func paintCrate(_ d: inout Drawing) {
    var rng = Random(5001)
    let wood = hex(0x9a6a3e), deep = hex(0x5a3a1e)
    d.rect(v(0.02, 0.0), v(0.98, 0.96), 0.03, Paint(hex(0x2a1a0e)))
    for k in 0..<4 {
        let y0 = 0.04 + Float(k) * 0.23, y1 = y0 + 0.21
        let c = rng.jitter(wood, 0.12)
        d.rect(v(0.05, y0), v(0.95, y1), 0.015, d.gradient(blend(c, white, 0.12), scaled(c, 0.72), v(0, y1), v(0, y0)))
        for _ in 0..<7 {
            let y = rng.range(y0 + 0.02, y1 - 0.02), x = rng.range(0.05, 0.6)
            d.capsule(v(x, y), v(x + rng.range(0.15, 0.4), y + rng.range(-0.008, 0.008)), 0.004, Paint(alpha(deep, 0.6)))
        }
        if rng.chance(0.5) { d.ellipse(v(rng.range(0.2, 0.8), (y0 + y1) / 2), v(0.025, 0.018), 0, Paint(alpha(deep, 0.8))) }
    }
    for x in [Float(0.12), Float(0.88)] {
        d.rect(v(x - 0.07, 0.02), v(x + 0.07, 0.94), 0.015, d.gradient(blend(wood, white, 0.05), scaled(wood, 0.6), v(x - 0.07, 0), v(x + 0.07, 0)))
    }
    d.taper(v(0.18, 0.12), v(0.82, 0.86), 0.06, 0.06, d.gradient(blend(wood, white, 0.15), scaled(wood, 0.65), v(0, 0.86), v(0, 0.12)))
    d.taper(v(0.18, 0.12), v(0.82, 0.86), 0.012, 0.012, Paint(alpha(white, 0.1)))
    for (x, y) in [(Float(0.12), Float(0.1)), (0.88, 0.1), (0.12, 0.86), (0.88, 0.86), (0.5, 0.5)] as [(Float, Float)] {
        d.circle(v(x, y), 0.022, Paint(hex(0x2a2624)))
        d.circle(v(x - 0.006, y + 0.006), 0.008, Paint(alpha(white, 0.4)))
    }
    for (x, y) in [(Float(0.02), Float(0.0)), (0.84, 0.0), (0.02, 0.82), (0.84, 0.82)] as [(Float, Float)] {
        d.rect(v(x, y), v(x + 0.14, y + 0.14), 0.02, d.gradient(hex(0x5a5a5e), hex(0x26262a), v(0, y + 0.14), v(0, y)))
    }
    d.rect(v(0.02, 0.9), v(0.98, 0.96), 0.02, Paint(alpha(white, 0.12)))
}

func paintMushroom(_ d: inout Drawing, _ squeeze: Float) {
    let capTop: Float = 0.78 - squeeze * 0.22
    d.taper(v(0.5, 0), v(0.52, capTop - 0.1), 0.12, 0.09, d.gradient(hex(0xf0e8d8), hex(0xa89a82), v(0.38, 0), v(0.62, 0)))
    d.ellipse(v(0.52, capTop - 0.22), v(0.13, 0.03), 0, Paint(alpha(hex(0xe8dcc0), 0.9)))
    d.ellipse(v(0.5, capTop - 0.08), v(0.5 + squeeze * 0.06, 0.1), 0, Paint(hex(0xd8c8a8)))
    for k in 0..<18 {
        let x = 0.08 + Float(k) * 0.048
        d.path([v(x, capTop - 0.12), v(0.5 + (x - 0.5) * 0.4, capTop - 0.03)], 0.004, Paint(alpha(hex(0x8a7a60), 0.7)))
    }
    d.ellipse(v(0.5, capTop), v(0.49 + squeeze * 0.06, 0.2 - squeeze * 0.06), 0, d.gradient(hex(0xc88a52), hex(0x7a4a26), v(0, capTop + 0.2), v(0, capTop - 0.08)))
    var rng = Random(5101)
    for _ in 0..<26 {
        let x = rng.range(0.12, 0.88), y = capTop + rng.range(-0.02, 0.15) * (1 - abs(x - 0.5) * 1.6)
        d.ellipse(v(x, y), v(rng.range(0.02, 0.04), rng.range(0.012, 0.02)), rng.range(-0.3, 0.3), Paint(alpha(hex(0xf0e0c0), 0.75)))
    }
    d.ellipse(v(0.38, capTop + 0.11), v(0.14, 0.04), -0.15, Paint(alpha(white, 0.22)))
}

func paintLetter(_ d: inout Drawing, _ c: Character, _ fillPaint: Paint, _ outline: Rgba, at origin: V2, height: Float, weight: Float) {
    let u = height / 6
    func line(_ pts: [(Float, Float)], _ r: Float, _ p: Paint) { d.path(pts.map { v(origin.x + $0.0 * u, origin.y + $0.1 * u) }, r, p) }
    func dotAt(_ x: Float, _ y: Float, _ r: Float, _ p: Paint) { d.circle(v(origin.x + x * u, origin.y + y * u), r, p) }
    let outer = Paint(outline)
    switch c {
    case ".": dotAt(1.5, 0.5, weight * 1.4, outer); dotAt(1.5, 0.5, weight * 0.9, fillPaint)
    case ",": line([(1.6, 0.8), (1.0, -0.6)], weight * 1.3, outer); line([(1.6, 0.8), (1.0, -0.6)], weight * 0.8, fillPaint)
    case "'": line([(1.6, 6), (1.3, 4.6)], weight * 1.3, outer); line([(1.6, 6), (1.3, 4.6)], weight * 0.8, fillPaint)
    case "-": line([(0.6, 3), (3.6, 3)], weight * 1.5, outer); line([(0.6, 3), (3.6, 3)], weight, fillPaint)
    case ":": for y in [Float(1), Float(4)] { dotAt(1.6, y, weight * 1.4, outer); dotAt(1.6, y, weight * 0.9, fillPaint) }
    case "!":
        line([(1.6, 6), (1.6, 2)], weight * 1.5, outer); line([(1.6, 6), (1.6, 2)], weight, fillPaint)
        dotAt(1.6, 0.5, weight * 1.4, outer); dotAt(1.6, 0.5, weight * 0.9, fillPaint)
    case "?":
        let q: [(Float, Float)] = [(0.6, 4.8), (1.4, 5.9), (3.0, 5.9), (3.8, 4.8), (3.4, 3.6), (2.2, 2.8), (2.2, 2.0)]
        line(q, weight * 1.5, outer); line(q, weight, fillPaint)
        dotAt(2.2, 0.5, weight * 1.4, outer); dotAt(2.2, 0.5, weight * 0.9, fillPaint)
    case "/": line([(0.4, 0), (3.8, 6)], weight * 1.5, outer); line([(0.4, 0), (3.8, 6)], weight, fillPaint)
    case "&":
        let a: [(Float, Float)] = [(4.0, 0), (1.2, 3.6), (1.0, 5.0), (2.0, 6.0), (3.0, 5.0), (2.6, 3.8), (0.6, 2.0), (0.8, 0.5), (2.2, 0.0), (3.8, 1.6)]
        line(a, weight * 1.5, outer); line(a, weight, fillPaint)
    default:
        d.text(String(c), origin, height, weight * 1.5, outer)
        d.text(String(c), origin, height, weight, fillPaint)
    }
}

let fontCharacters = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZx.,'-:!?/&"

func paintSprites() -> SpriteArt {
    var art = SpriteArt(sheet: Sheet(4096, 3072, unit: 128))
    art.fox = paintFoxFrames(&art.sheet)
    art.creatures = paintCreatures(&art.sheet)
    art.boar = paintBoarFrames(&art.sheet)
    art.crate = art.sheet.frame(1, 1) { d in paintCrate(&d) }
    for k in 0..<3 {
        art.splinters.append(art.sheet.frame(0.5, 0.18) { d in
            var rng = Random(UInt32(5200 + k))
            let wood = rng.jitter(hex(0x9a6a3e), 0.1)
            d.shape([v(0.02, 0.04), v(0.3 + rng.range(0, 0.1), 0.02), v(0.48, 0.07 + rng.range(0, 0.05)), v(0.42, 0.14), v(0.04, 0.14)],
                    d.gradient(blend(wood, white, 0.1), scaled(wood, 0.6), v(0, 0.14), v(0, 0.02)))
            d.capsule(v(0.06, 0.08), v(0.36, 0.09), 0.004, Paint(alpha(hex(0x5a3a1e), 0.7)))
        })
    }
    for k in 0..<3 {
        art.rocks.append(art.sheet.frame(0.5, 0.5) { d in
            var rng = Random(UInt32(5300 + k))
            var pts: [V2] = []
            for i in 0..<7 {
                let a = Float(i) / 7 * 2 * .pi
                pts.append(add(v(0.25, 0.25), mul(dir(a), rng.range(0.14, 0.22))))
            }
            d.shape(pts, d.gradient(hex(0xa8a296), hex(0x4a4640), v(0.1, 0.45), v(0.4, 0.05)))
            d.speckle(v(0.05, 0.05), v(0.45, 0.45), 300, 0.008, alpha(hex(0x2a2826), 0.6), UInt32(5310 + k))
            d.path([pts[1], pts[2], pts[3]], 0.01, Paint(alpha(white, 0.25)))
        })
    }
    art.mushroom = [art.sheet.frame(1, 1) { d in paintMushroom(&d, 0) }, art.sheet.frame(1, 1) { d in paintMushroom(&d, 1) }]
    art.seed = art.sheet.frame(0.6, 0.6) { d in
        d.shape([v(0.3, 0.56), v(0.44, 0.32), v(0.42, 0.14), v(0.3, 0.05), v(0.18, 0.14), v(0.16, 0.32)], d.gradient(hex(0xffd890, 0.95), hex(0xa8500e, 0.95), v(0.22, 0.5), v(0.38, 0.06)))
        d.ellipse(v(0.31, 0.2), v(0.08, 0.1), 0.2, Paint(alpha(hex(0xfff0b0), 0.55)))
        d.ellipse(v(0.32, 0.22), v(0.03, 0.045), 0.3, Paint(alpha(hex(0x6a3a10), 0.6)))
        d.ellipse(v(0.23, 0.34), v(0.025, 0.08), 0.35, Paint(alpha(white, 0.75)))
        d.circle(v(0.37, 0.14), 0.015, Paint(alpha(white, 0.5)))
    }
    art.post = art.sheet.frame(1, 2.2) { d in
        d.rect(v(0.42, 0), v(0.58, 1.9), 0.03, d.gradient(hex(0x8a6a4a), hex(0x3a2818), v(0.42, 0), v(0.58, 0)))
        var rng = Random(5401)
        for _ in 0..<10 { let y = rng.range(0.1, 1.8); d.capsule(v(0.45, y), v(0.47, y + 0.2), 0.006, Paint(alpha(hex(0x2a1a10), 0.7))) }
        d.rect(v(0.46, 1.78), v(0.92, 1.86), 0.02, d.gradient(hex(0x7a5a3a), hex(0x3a2818), v(0, 1.86), v(0, 1.78)))
        d.path([v(0.82, 1.78), v(0.82, 1.64)], 0.008, Paint(hex(0x2a2a2e)))
        d.ellipse(v(0.5, 0.04), v(0.2, 0.05), 0, Paint(alpha(black, 0.4)))
    }
    for lit in [false, true] {
        art.lantern.append(art.sheet.frame(0.5, 0.7) { d in
            d.path([v(0.25, 0.7), v(0.25, 0.6)], 0.01, Paint(hex(0x2a2a2e)))
            d.shape([v(0.14, 0.6), v(0.36, 0.6), v(0.25, 0.68)], Paint(hex(0x2e2e32)))
            d.rect(v(0.1, 0.1), v(0.4, 0.56), 0.03, Paint(lit ? hex(0xffd890, 0.95) : hex(0x3a4048, 0.85)))
            if lit {
                d.ellipse(v(0.25, 0.28), v(0.07, 0.13), 0, d.gradient(white, hex(0xffb040), v(0, 0.4), v(0, 0.16)))
            } else {
                d.rect(v(0.13, 0.13), v(0.2, 0.53), 0.02, Paint(alpha(white, 0.2)))
            }
            for x in [Float(0.1), Float(0.25), Float(0.4)] { d.path([v(x, 0.1), v(x, 0.56)], 0.012, Paint(hex(0x26262a))) }
            d.rect(v(0.06, 0.52), v(0.44, 0.6), 0.02, Paint(hex(0x34343a)))
            d.rect(v(0.06, 0.04), v(0.44, 0.12), 0.02, Paint(hex(0x34343a)))
        })
    }
    art.glow = art.sheet.frame(1, 1) { d in d.glow(v(0.5, 0.5), 0.5, white, 2.2) }
    art.dot = art.sheet.frame(0.25, 0.25) { d in d.circle(v(0.125, 0.125), 0.1, Paint(white)) }
    art.mote = art.sheet.frame(0.25, 0.25) { d in d.glow(v(0.125, 0.125), 0.12, white, 1.6) }
    art.spark = art.sheet.frame(0.5, 0.5) { d in
        d.glow(v(0.25, 0.25), 0.25, alpha(white, 0.7), 3)
        d.capsule(v(0.03, 0.25), v(0.47, 0.25), 0.012, Paint(alpha(white, 0.8)))
        d.capsule(v(0.25, 0.03), v(0.25, 0.47), 0.012, Paint(alpha(white, 0.8)))
        d.circle(v(0.25, 0.25), 0.04, Paint(white))
    }
    for k in 0..<3 {
        art.leaves.append(art.sheet.frame(0.4, 0.4) { d in
            let c = v(0.2, 0.2)
            let l: Float = 0.17, w: Float = k == 0 ? 0.08 : (k == 1 ? 0.06 : 0.1)
            var pts: [V2] = []
            for i in 0..<12 {
                let t = Float(i) / 11
                pts.append(add(c, turn(v(-l + 2 * l * t, w * sin(t * .pi) * (k == 2 ? (1 + 0.15 * sin(t * 18)) : 1)), v(0, 0), 0.6)))
            }
            for i in (0..<12).reversed() {
                let t = Float(i) / 11
                pts.append(add(c, turn(v(-l + 2 * l * t, -w * sin(t * .pi) * (k == 2 ? (1 + 0.15 * sin(t * 18)) : 1)), v(0, 0), 0.6)))
            }
            d.shape(pts, d.gradient(white, hex(0xb0b0b0), v(0.05, 0.35), v(0.35, 0.05)))
            d.path([add(c, turn(v(-l * 1.2, 0), v(0, 0), 0.6)), add(c, turn(v(l, 0), v(0, 0), 0.6))], 0.006, Paint(alpha(hex(0x606060), 0.8)))
            for s in [Float(-0.08), Float(0), Float(0.08)] {
                let a = add(c, turn(v(s, 0), v(0, 0), 0.6))
                d.path([a, add(a, turn(v(0.04, w * 0.7), v(0, 0), 0.6))], 0.004, Paint(alpha(hex(0x808080), 0.6)))
                d.path([a, add(a, turn(v(0.04, -w * 0.7), v(0, 0), 0.6))], 0.004, Paint(alpha(hex(0x808080), 0.6)))
            }
        })
    }
    art.drop = art.sheet.frame(0.2, 0.4) { d in
        d.circle(v(0.1, 0.1), 0.06, d.gradient(white, hex(0xb0c0c8), v(0, 0.16), v(0, 0.04)))
        d.shape([v(0.045, 0.12), v(0.1, 0.34), v(0.155, 0.12)], Paint(alpha(white, 0.8)))
        d.circle(v(0.08, 0.12), 0.015, Paint(white))
    }
    for k in 0..<6 {
        art.flames.append(art.sheet.frame(0.5, 0.9) { d in
            var rng = Random(UInt32(5500 + k))
            let sway = sin(Float(k) / 6 * 2 * .pi) * 0.04
            for (i, colour) in [hex(0xc83a10, 0.55), hex(0xf07a20, 0.7), hex(0xffb040, 0.8), hex(0xfff0b0, 0.95)].enumerated() {
                let s = 1 - Float(i) * 0.22
                let tip = v(0.25 + sway * (1.5 - Float(i) * 0.3) + rng.range(-0.02, 0.02), 0.1 + 0.75 * s + rng.range(-0.04, 0.04))
                d.shape([v(0.25 - 0.14 * s, 0.14), v(0.25 - 0.12 * s, 0.32 * s + 0.1), tip, v(0.25 + 0.12 * s, 0.32 * s + 0.1), v(0.25 + 0.14 * s, 0.14), v(0.25, 0.06)], Paint(colour))
                d.circle(v(0.25, 0.16), 0.13 * s, Paint(colour))
            }
        })
    }
    art.smoke = art.sheet.frame(0.6, 0.6) { d in
        d.soft(v(0.3, 0.3), v(0.28, 0.28), 0, alpha(white, 0.5), layers: 6)
    }
    art.beam = art.sheet.frame(1, 1) { d in
        for k in 0..<10 {
            let f = Float(k) / 10
            d.rect(v(0.5 - 0.5 * (1 - f), 0), v(0.5 + 0.5 * (1 - f), 1), 0, d.gradient(alpha(white, 0.0), alpha(white, 0.1), v(0, 0), v(0, 1)))
        }
    }
    art.shadow = art.sheet.frame(1, 0.4) { d in d.soft(v(0.5, 0.2), v(0.48, 0.16), 0, alpha(black, 0.7), layers: 5) }
    for c in fontCharacters {
        art.font[c] = art.sheet.frame(0.5, 0.75) { d in
            paintLetter(&d, c, d.gradient(white, hex(0xd8d0c0), v(0, 0.66), v(0, 0.08)), alpha(hex(0x140c08), 0.85), at: v(0.08, 0.08), height: 0.58, weight: 0.034)
        }
    }
    art.logo = art.sheet.frame(4.6, 1.3, density: 200) { d in
        let gold = d.gradient(hex(0xfff2c8), hex(0xd08a3a), v(0, 1.15), v(0, 0.2))
        var x: Float = 0.12
        for c in "SORREL" {
            paintLetter(&d, c, Paint(alpha(black, 0.5)), alpha(black, 0.35), at: v(x + 0.04, 0.12), height: 1.0, weight: 0.1)
            paintLetter(&d, c, gold, hex(0x2a140a), at: v(x, 0.18), height: 1.0, weight: 0.075)
            x += 0.74
        }
    }
    for hover in [false, true] {
        art.button.append(art.sheet.frame(3.6, 0.8) { d in
            d.rect(v(0.04, 0.04), v(3.56, 0.76), 0.16, Paint(alpha(black, 0.5)))
            d.rect(v(0.06, 0.06), v(3.54, 0.74), 0.15, d.gradient(hover ? hex(0x6a4a2c, 0.92) : hex(0x2a221c, 0.82), hover ? hex(0x3a2614, 0.92) : hex(0x140f0c, 0.82), v(0, 0.74), v(0, 0.06)))
            d.rect(v(0.12, 0.62), v(3.48, 0.68), 0.03, Paint(alpha(white, hover ? 0.22 : 0.1)))
            for (a, b) in [(v(0.2, 0.08), v(3.4, 0.08)), (v(0.2, 0.72), v(3.4, 0.72))] { d.path([a, b], 0.008, Paint(alpha(hex(0xe0b070), hover ? 0.9 : 0.45))) }
        })
    }
    art.marker = art.sheet.frame(0.6, 0.6) { d in
        d.circle(v(0.3, 0.3), 0.22, Paint(alpha(black, 0.5)))
        d.circle(v(0.3, 0.3), 0.18, d.gradient(hex(0xffe0a0), hex(0xc06a20), v(0, 0.48), v(0, 0.12)))
        d.circle(v(0.3, 0.3), 0.07, Paint(hex(0x3a1a0a)))
    }
    if art.sheet.missing > 0 { note("platformer: \(art.sheet.missing) sprites did not fit the sprite sheet") }
    return art
}
