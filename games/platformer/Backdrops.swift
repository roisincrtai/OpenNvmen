import Foundation
import NumenProcedural
import NumenRender

struct StripSpec {
    let size: V2
    let density: Float
    let parallax: Float
    let bottom: Float
    var base: Rgba? = nil
    var haze: Float = 0
}

let stripSpecs: [[StripSpec]] = [
    [StripSpec(size: v(48, 8), density: 24, parallax: 0.03, bottom: 0.2),
     StripSpec(size: v(44, 7), density: 28, parallax: 0.08, bottom: -5.0, base: hex(0x6a5a78), haze: 0.5),
     StripSpec(size: v(40, 9), density: 36, parallax: 0.2, bottom: -6.0, base: hex(0x3e3450), haze: 0.4),
     StripSpec(size: v(36, 14), density: 48, parallax: 0.45, bottom: -6.8, base: hex(0x1e1a1e), haze: 0.25),
     StripSpec(size: v(30, 4), density: 56, parallax: 1.35, bottom: -7.7)],
    [StripSpec(size: v(40, 16), density: 24, parallax: 0.1, bottom: -8),
     StripSpec(size: v(34, 16), density: 32, parallax: 0.25, bottom: -8, haze: 0.35),
     StripSpec(size: v(30, 16), density: 44, parallax: 0.5, bottom: -8, haze: 0.25),
     StripSpec(size: v(26, 16), density: 40, parallax: 1.35, bottom: -8.5)],
    [StripSpec(size: v(52, 9), density: 24, parallax: 0.03, bottom: -3.5, base: hex(0x8aa4bc)),
     StripSpec(size: v(44, 10), density: 28, parallax: 0.1, bottom: -5.5, base: hex(0x5a7a7e), haze: 0.5),
     StripSpec(size: v(38, 10), density: 36, parallax: 0.24, bottom: -6.2, base: hex(0x2e4a3e), haze: 0.45),
     StripSpec(size: v(32, 10), density: 48, parallax: 0.5, bottom: -7.0, base: hex(0x2a3426), haze: 0.25),
     StripSpec(size: v(26, 4), density: 56, parallax: 1.35, bottom: -7.7)],
    [StripSpec(size: v(56, 10), density: 20, parallax: 0.01, bottom: -2),
     StripSpec(size: v(48, 7), density: 26, parallax: 0.06, bottom: -4.8, base: hex(0x0e1426), haze: 0.4),
     StripSpec(size: v(40, 10), density: 32, parallax: 0.18, bottom: -5.8, base: hex(0x0a0e1a), haze: 0.35),
     StripSpec(size: v(36, 12), density: 44, parallax: 0.42, bottom: -6.6, base: hex(0x080a12), haze: 0.2),
     StripSpec(size: v(28, 4), density: 56, parallax: 1.35, bottom: -7.7)],
]

func wave(_ x: Float, _ w: Float, _ terms: [(Float, Float, Float)]) -> Float {
    var y: Float = 0
    for (k, a, p) in terms { y += a * sin(2 * .pi * k * x / w + p) }
    return y
}

func ridge(_ d: inout Drawing, _ w: Float, step: Float, floor: Float = -1, _ height: (Float) -> Float, _ paint: Paint) {
    wrapped(w) { o in
        d.point(v(o - 1, floor))
        var x: Float = -1
        while x <= w + 1 {
            d.point(v(o + x, height(x)))
            x += step
        }
        d.point(v(o + w + 1, floor))
        d.fill(paint)
    }
}

func conifer(_ d: inout Drawing, _ base: V2, _ h: Float, _ colour: Rgba, rim: Rgba? = nil, droop: Float = 0.3) {
    let tiers = max(4, Int(h * 3))
    d.taper(base, add(base, v(0, h)), h * 0.025, h * 0.008, Paint(scaled(colour, 0.7)))
    for i in 0..<tiers {
        let t = Float(i) / Float(tiers)
        let y = base.y + h * (0.12 + 0.88 * t)
        let w = h * 0.26 * (1 - t) + h * 0.03
        d.shape([v(base.x - w, y - h * 0.06 - droop * w * 0.4), v(base.x, y + h * 0.12), v(base.x + w, y - h * 0.06 - droop * w * 0.4)], Paint(colour))
        if let rim { d.shape([v(base.x + w * 0.2, y + h * 0.06), v(base.x, y + h * 0.12), v(base.x + w, y - h * 0.06 - droop * w * 0.4), v(base.x + w * 0.8, y - h * 0.05)], Paint(rim)) }
    }
}

func crown(_ d: inout Drawing, _ c: V2, _ r: Float, _ colour: Rgba, _ lit: Rgba, _ rng: inout Random, blobs: Int = 9) {
    for _ in 0..<blobs {
        let p = add(c, v(rng.range(-r, r), rng.range(-r * 0.6, r * 0.7)))
        let s = r * rng.range(0.35, 0.6)
        d.ellipse(p, v(s, s * 0.8), 0, d.gradient(blend(colour, lit, 0.35), colour, add(p, v(s * 0.6, s)), add(p, v(-s * 0.4, -s))))
    }
}

func paintStrip(_ d: inout Drawing, _ theme: Theme, _ index: Int, _ size: V2) {
    let w = size.x, h = size.y
    var rng = Random(UInt32(theme.rawValue * 97 + index * 13 + 5))
    switch (theme, index) {
    case (.forest, 0):
        for _ in 0..<16 {
            let x = rng.range(0, w), y = rng.range(h * 0.3, h * 0.9), rx = rng.range(2.5, 7), ry = rng.range(0.18, 0.45)
            wrapped(w, &rng) { o, rng in
                d.soft(v(x + o, y), v(rx, ry), rng.range(-0.04, 0.04), alpha(hex(0x8a6a8a), 0.35), layers: 4)
                d.soft(v(x + o + rx * 0.1, y - ry * 0.35), v(rx * 0.8, ry * 0.55), 0, alpha(hex(0xffb88a), 0.45), layers: 4)
                d.soft(v(x + o + rx * 0.2, y - ry * 0.5), v(rx * 0.5, ry * 0.25), 0, alpha(hex(0xffd8a8), 0.4), layers: 3)
            }
        }
    case (.forest, 1):
        ridge(&d, w, step: 0.25, { x in 3.6 + wave(x, w, [(2, 1.2, 0.3), (5, 0.5, 1.1), (11, 0.18, 2.0)]) },
              d.gradient(hex(0x9a8aa8), hex(0x6a5a78), v(0, 5.5), v(0, 0)))
        for _ in 0..<160 {
            let x = rng.range(0, w)
            let top = 3.6 + wave(x, w, [(2, 1.2, 0.3), (5, 0.5, 1.1), (11, 0.18, 2.0)])
            wrapped(w, &rng) { o, rng in d.circle(v(o + x, top - 0.05), rng.range(0.08, 0.2), Paint(hex(0x8a7a98))) }
        }
        ridge(&d, w, step: 0.25, { x in 2.2 + wave(x, w, [(3, 0.8, 2.3), (7, 0.35, 0.4), (13, 0.12, 1.0)]) },
              d.gradient(hex(0x7a6488), hex(0x5a4a6a), v(0, 3.5), v(0, 0)))
    case (.forest, 2):
        ridge(&d, w, step: 0.3, { x in 3.0 + wave(x, w, [(3, 0.6, 0.0), (8, 0.3, 1.0)]) }, Paint(hex(0x4a3e5e)))
        for _ in 0..<90 {
            let x = rng.range(0, w), base = 2.4 + wave(x, w, [(3, 0.6, 0.0), (8, 0.3, 1.0)]), tall = rng.range(2.0, 4.6)
            let colour = blend(hex(0x3e3452), hex(0x52466a), rng.next() * 0.5)
            wrapped(w, &rng) { o, rng in
                if rng.chance(0.55) {
                    conifer(&d, v(o + x, base), tall, colour, rim: alpha(hex(0xc8806a), 0.35))
                } else {
                    d.taper(v(o + x, base), v(o + x, base + tall * 0.6), 0.06, 0.04, Paint(colour))
                    crown(&d, v(o + x, base + tall * 0.7), tall * 0.3, colour, hex(0xb87a6a), &rng, blobs: 6)
                }
            }
        }
        d.rect(v(-w, 0), v(2 * w, 2.6), 0, d.gradient(hex(0x3e3450), alpha(hex(0x3e3450), 0), v(0, 1.6), v(0, 2.6)))
    case (.forest, 3):
        for _ in 0..<9 {
            let x = rng.range(0, w), r = rng.range(0.28, 0.55), lean = rng.range(-0.15, 0.15)
            let bark = rng.chance(0.5) ? hex(0x4a4440) : hex(0x3a2e26)
            wrapped(w, &rng) { o, rng in
                d.taper(v(o + x, -0.5), v(o + x + lean, h + 0.5), r, r * 0.7, d.gradient(scaled(bark, 0.55), blend(bark, hex(0xd08050), 0.3), v(o + x - r, 0), v(o + x + r, 0)))
                for _ in 0..<26 {
                    let y = rng.range(0, h)
                    d.capsule(v(o + x + lean * y / h + rng.range(-r, r) * 0.7, y), v(o + x + lean * y / h + rng.range(-r, r) * 0.7, y + rng.range(0.1, 0.4)), 0.02, Paint(alpha(black, 0.25)))
                }
                d.taper(v(o + x + r * 0.6, 0), v(o + x + lean + r * 0.5, h), 0.04, 0.03, Paint(alpha(hex(0xffa060), 0.3)))
                for k in 0..<2 {
                    let y = h * rng.range(0.45, 0.8)
                    let s: Float = k == 0 ? 1 : -1
                    d.taper(v(o + x + lean * y / h, y), v(o + x + lean * y / h + s * rng.range(1.2, 2.4), y + rng.range(0.6, 1.4)), r * 0.3, 0.04, Paint(scaled(bark, 0.6)))
                }
            }
        }
        for _ in 0..<70 {
            let x = rng.range(0, w), y = rng.range(h - 3.5, h + 0.8), r = rng.range(0.7, 1.6)
            let green = blend(hex(0x1e2a18), hex(0x2e3a1e), rng.next())
            wrapped(w) { o in
                d.ellipse(v(o + x, y), v(r, r * 0.75), 0, d.gradient(blend(green, hex(0xc88050), 0.25), scaled(green, 0.7), v(o + x + r * 0.5, y + r), v(o + x - r * 0.5, y - r)))
                d.speckle(v(o + x - r * 0.7, y - r * 0.5), v(o + x + r * 0.7, y + r * 0.5), 18, 0.05, alpha(hex(0x5a6a30), 0.5), UInt32(x * 100))
            }
        }
        for _ in 0..<40 {
            let x = rng.range(0, w), r = rng.range(0.4, 1.0)
            wrapped(w, &rng) { o, rng in d.ellipse(v(o + x, r * 0.4), v(r * 1.4, r), 0, Paint(blend(hex(0x1a2214), hex(0x2a321c), rng.next()))) }
        }
    case (.forest, _):
        for _ in 0..<22 {
            let x = rng.range(0, w)
            wrapped(w) { o in
                for k in 0..<7 {
                    let a = -1.0 + Float(k) * 0.33
                    var p = v(o + x, 0)
                    var heading = 1.5708 + a
                    var pts = [p]
                    for _ in 0..<6 {
                        heading -= a * 0.18
                        p = add(p, mul(dir(heading), 0.3))
                        pts.append(p)
                    }
                    d.path(pts, 0.05, Paint(hex(0x0c0a08)))
                    for q in pts.dropFirst() { d.ellipse(q, v(0.16, 0.05), heading, Paint(hex(0x100e0a))) }
                }
            }
        }
        for _ in 0..<60 {
            let x = rng.range(0, w)
            wrapped(w, &rng) { o, rng in d.taper(v(o + x, 0), v(o + x + rng.range(-0.4, 0.4), rng.range(0.6, 1.8)), 0.04, 0.01, Paint(hex(0x0e0c0a))) }
        }
    case (.cave, 0):
        d.rect(v(-w, 0), v(2 * w, h), 0, d.gradient(hex(0x1e1c1a), hex(0x0c0c0e), v(0, h * 0.5), v(0, 0)))
        for k in 0..<18 {
            let y = Float(k) / 18 * h
            ridge(&d, w, step: 0.5, floor: y - 0.4, { x in y + 0.25 + wave(x, w, [(3, 0.3, Float(k)), (9, 0.1, Float(k) * 2)]) }, Paint(alpha(k % 2 == 0 ? hex(0x2a2622) : hex(0x161412), 0.6)))
        }
        for _ in 0..<40 {
            let x = rng.range(0, w), top = rng.range(h * 0.5, h), l = rng.range(1.0, 4.0)
            wrapped(w, &rng) { o, rng in d.taper(v(o + x, top), v(o + x + rng.range(-0.2, 0.2), top - l), rng.range(0.15, 0.4), 0.05, Paint(alpha(hex(0x3a342c), 0.5))) }
        }
        let shaft = rng.range(w * 0.3, w * 0.7)
        wrapped(w) { o in
            d.shape([v(o + shaft - 0.6, h), v(o + shaft + 0.6, h), v(o + shaft + 3.0, 0), v(o + shaft - 1.8, 0)], d.gradient(alpha(hex(0x8aa0a8), 0.25), alpha(hex(0x8aa0a8), 0.0), v(0, h), v(0, 0)))
        }
    case (.cave, 1), (.cave, 2):
        let near = index == 2
        let stone = near ? hex(0x5a5246) : hex(0x34302a), lit = near ? hex(0x9a8e78) : hex(0x5a5448)
        for _ in 0..<(near ? 9 : 14) {
            let x = rng.range(0, w), top = rng.range(near ? 2.0 : 3.0, near ? 6.0 : 7.0), wd = rng.range(0.25, near ? 0.9 : 0.6)
            wrapped(w) { o in
                d.shape([v(o + x - wd * 2, h + 0.1), v(o + x + wd * 2, h + 0.1), v(o + x + wd * 0.3, h - top * 0.6), v(o + x, h - top), v(o + x - wd * 0.3, h - top * 0.6)],
                        d.gradient(lit, stone, v(o + x - wd, 0), v(o + x + wd, 0)))
                d.path([v(o + x - wd * 0.5, h), v(o + x - wd * 0.1, h - top * 0.8)], 0.03, Paint(alpha(white, 0.12)))
            }
        }
        for _ in 0..<(near ? 7 : 11) {
            let x = rng.range(0, w), tall = rng.range(1.2, near ? 4.5 : 3.5), wd = rng.range(0.3, near ? 1.0 : 0.7)
            wrapped(w) { o in
                d.shape([v(o + x - wd * 1.6, -0.1), v(o + x - wd * 0.3, tall * 0.6), v(o + x, tall), v(o + x + wd * 0.3, tall * 0.6), v(o + x + wd * 1.6, -0.1)],
                        d.gradient(lit, stone, v(o + x - wd, 0), v(o + x + wd, 0)))
                for k in 0..<Int(tall * 3) { d.ellipse(v(o + x, Float(k) * 0.33), v(wd * (1.3 - Float(k) / (tall * 3)), 0.04), 0, Paint(alpha(black, 0.12))) }
            }
        }
        if !near {
            for _ in 0..<3 {
                let x = rng.range(0, w), wd = rng.range(0.4, 0.7)
                wrapped(w) { o in
                    d.taper(v(o + x, 0), v(o + x, h), wd, wd * 0.6, d.gradient(lit, stone, v(o + x - wd, 0), v(o + x + wd, 0)))
                    d.ellipse(v(o + x, h * 0.5), v(wd * 0.75, 0.6), 0, Paint(stone))
                }
            }
        } else {
            for _ in 0..<6 {
                let x = rng.range(1, w - 1), y = rng.range(0.4, 2.0)
                wrapped(w, &rng) { o, rng in
                    d.soft(v(o + x, y + 0.4), v(1.2, 0.8), 0, alpha(hex(0x6a8aa0), 0.2), layers: 4)
                    for _ in 0..<7 {
                        let a = rng.range(-0.8, 0.8), l = rng.range(0.4, 1.3), wd = rng.range(0.07, 0.15)
                        let base = v(o + x + rng.range(-0.4, 0.4), y)
                        let tip = add(base, mul(dir(1.5708 - a), l))
                        let side = mul(dir(-a), wd)
                        d.shape([sub(base, side), sub(tip, mul(side, 0.5)), add(tip, v(0, 0.08)), add(tip, mul(side, 0.5)), add(base, side)],
                                d.gradient(hex(0xe8f4fa, 0.85), hex(0x7a94a8, 0.8), tip, base))
                        d.path([sub(base, mul(side, 0.3)), add(tip, v(0, 0.07))], 0.012, Paint(alpha(white, 0.7)))
                    }
                }
            }
            let pool = rng.range(w * 0.2, w * 0.8)
            wrapped(w) { o in
                d.ellipse(v(o + pool, 0.3), v(3.2, 0.35), 0, d.gradient(hex(0x4a6a78, 0.8), hex(0x1a2a30, 0.9), v(0, 0.65), v(0, 0)))
                for k in 0..<5 { d.capsule(v(o + pool - 2 + Float(k) * 0.9, 0.35), v(o + pool - 1.4 + Float(k) * 0.9, 0.35), 0.02, Paint(alpha(white, 0.35))) }
            }
        }
    case (.cave, _):
        for _ in 0..<10 {
            let x = rng.range(0, w), l = rng.range(1.5, 4.5), wd = rng.range(0.3, 0.9)
            wrapped(w) { o in d.shape([v(o + x - wd * 1.8, h + 0.1), v(o + x + wd * 1.8, h + 0.1), v(o + x + wd * 0.3, h - l * 0.6), v(o + x, h - l), v(o + x - wd * 0.3, h - l * 0.6)], Paint(hex(0x080706))) }
        }
        ridge(&d, w, step: 0.3, floor: h + 0.2, { x in h - 0.6 + wave(x, w, [(4, 0.3, 0.2), (9, 0.2, 1.3)]) }, Paint(hex(0x080706)))
        for _ in 0..<14 {
            let x = rng.range(0, w), r = rng.range(0.4, 1.1)
            wrapped(w) { o in d.ellipse(v(o + x, r * 0.3), v(r * 1.5, r), 0, Paint(hex(0x0a0908))) }
        }
    case (.stream, 0):
        for _ in 0..<10 {
            let x = rng.range(0, w), y = rng.range(h * 0.7, h), rx = rng.range(2.5, 6)
            wrapped(w, &rng) { o, rng in d.soft(v(o + x, y), v(rx, rng.range(0.2, 0.5)), 0, alpha(white, 0.5), layers: 4) }
        }
        let peaks: (Float) -> Float = { x in 4.2 + wave(x, w, [(3, 1.6, 0.4), (7, 0.9, 1.7), (13, 0.35, 0.2), (23, 0.12, 2.2)]) }
        ridge(&d, w, step: 0.15, peaks, d.gradient(hex(0x9ab0c8), hex(0x7a92ac), v(0, 6.5), v(0, 1)))
        var x: Float = 0
        while x < w {
            let y = peaks(x), slope = peaks(x + 0.15) - y
            if y > 4.4 {
                let snow = min(y - 4.4, 1.2)
                wrapped(w) { o in
                    d.path([v(o + x, y - 0.02), v(o + x + 0.05, y - snow)], 0.09, Paint(alpha(slope < 0 ? hex(0xf4f8fc) : hex(0xb8c8dc), 0.9)))
                }
            }
            if slope > 0.02 { wrapped(w) { o in d.path([v(o + x, y), v(o + x - 0.3, y - 1.6)], 0.05, Paint(alpha(hex(0x5a7088), 0.3))) } }
            x += 0.12
        }
        d.rect(v(-w, 0), v(2 * w, 3.0), 0, d.gradient(hex(0xa8bcd0), alpha(hex(0xa8bcd0), 0), v(0, 1.5), v(0, 3.0)))
    case (.stream, 1):
        let hill: (Float) -> Float = { x in 5.0 + wave(x, w, [(2, 1.3, 1.0), (5, 0.6, 0.3), (11, 0.2, 2.0)]) }
        ridge(&d, w, step: 0.2, hill, d.gradient(hex(0x6a8a8c), hex(0x4a6a6a), v(0, 7), v(0, 0)))
        for _ in 0..<260 {
            let x = rng.range(0, w), top = hill(x), y = rng.range(top - 3.5, top - 0.1)
            wrapped(w, &rng) { o, rng in conifer(&d, v(o + x, y), rng.range(0.4, 0.8), blend(hex(0x3e5e5a), hex(0x547472), rng.next())) }
        }
        let fallX = rng.range(w * 0.3, w * 0.6)
        wrapped(w) { o in
            d.shape([v(o + fallX - 0.6, hill(fallX) - 0.3), v(o + fallX + 0.6, hill(fallX) - 0.3), v(o + fallX + 0.5, 1.2), v(o + fallX - 0.5, 1.2)], Paint(hex(0x3a4a4a)))
            for k in 0..<6 {
                let xx = o + fallX - 0.3 + Float(k) * 0.12
                d.taper(v(xx, hill(fallX) - 0.4), v(xx + 0.02, 1.0), 0.05, 0.07, Paint(alpha(hex(0xe8f0f4), 0.7)))
            }
            d.soft(v(o + fallX, 1.1), v(1.6, 0.6), 0, alpha(white, 0.7), layers: 5)
        }
        d.rect(v(-w, 0), v(2 * w, 2.4), 0, d.gradient(hex(0x8aa4b0), alpha(hex(0x8aa4b0), 0), v(0, 0.8), v(0, 2.4)))
    case (.stream, 2):
        ridge(&d, w, step: 0.3, { x in 3.0 + wave(x, w, [(3, 0.5, 0.0), (8, 0.25, 1.0)]) }, Paint(hex(0x2e4a3e)))
        for _ in 0..<70 {
            let x = rng.range(0, w), base = 2.4 + wave(x, w, [(3, 0.5, 0.0), (8, 0.25, 1.0)]), tall = rng.range(2.6, 5.8)
            let colour = blend(hex(0x1e3a30), hex(0x2e4e40), rng.next())
            wrapped(w) { o in conifer(&d, v(o + x, base), tall, colour, rim: alpha(hex(0x8ab898), 0.25), droop: 0.6) }
        }
        for k in 0..<3 {
            let y = 0.6 + Float(k) * 0.7
            d.rect(v(-w, y - 0.6), v(2 * w, y + 0.6), 0, d.gradient(alpha(hex(0xd8e4ea), 0.0), alpha(hex(0xd8e4ea), 0.3 - Float(k) * 0.08), v(0, y + 0.6), v(0, y)))
        }
    case (.stream, 3):
        for _ in 0..<7 {
            let x = rng.range(0, w)
            wrapped(w, &rng) { o, rng in
                d.taper(v(o + x, 0.5), v(o + x + rng.range(-0.3, 0.3), h + 0.5), 0.18, 0.12, d.gradient(hex(0xd8d4ca), hex(0x8a867e), v(o + x - 0.2, 0), v(o + x + 0.2, 0)))
                for _ in 0..<18 {
                    let y = rng.range(0.6, h)
                    d.capsule(v(o + x + rng.range(-0.16, 0), y), v(o + x + rng.range(0.02, 0.16), y), rng.range(0.02, 0.04), Paint(alpha(hex(0x222220), 0.8)))
                }
                crown(&d, v(o + x, h - 0.8), 1.6, hex(0x3a5a2a), hex(0xc8d890), &rng, blobs: 12)
            }
        }
        for _ in 0..<26 {
            let x = rng.range(0, w)
            wrapped(w, &rng) { o, rng in
                let c = v(o + x, rng.range(0.2, 1.0)), r = v(rng.range(0.6, 1.4), rng.range(0.4, 0.8)), a = rng.range(-0.2, 0.2)
                pebble(&d, c, r, a, hex(0x6a6a64), &rng)
            }
        }
        for _ in 0..<30 {
            let x = rng.range(0, w), r = rng.range(0.5, 1.1)
            wrapped(w, &rng) { o, rng in crown(&d, v(o + x, r * 0.7), r, hex(0x2a3e20), hex(0x8aa060), &rng, blobs: 5) }
        }
    case (.stream, _):
        for _ in 0..<120 {
            let x = rng.range(0, w)
            wrapped(w, &rng) { o, rng in d.taper(v(o + x, 0), v(o + x + rng.range(-0.3, 0.3), rng.range(1.0, 2.6)), 0.04, 0.008, Paint(hex(0x10140c))) }
        }
        for _ in 0..<12 {
            let x = rng.range(0, w), y = rng.range(1.8, 2.8)
            wrapped(w) { o in
                d.path([v(o + x, 0), v(o + x + 0.05, y)], 0.02, Paint(hex(0x10140c)))
                d.capsule(v(o + x + 0.05, y), v(o + x + 0.05, y + 0.3), 0.06, Paint(hex(0x14100a)))
            }
        }
    case (.ruin, 0):
        for _ in 0..<700 {
            let x = rng.range(0, w), y = rng.range(1.5, h), r = rng.range(0.012, 0.035)
            let a = rng.range(0.3, 1.0)
            wrapped(w, &rng) { o, rng in d.circle(v(o + x, y), r, Paint(alpha(rng.pick([white, hex(0xd8e4ff), hex(0xfff0d8)]), a))) }
        }
        for _ in 0..<18 {
            let x = rng.range(0, w), y = rng.range(h * 0.5, h)
            wrapped(w) { o in
                d.circle(v(o + x, y), 0.05, Paint(white))
                d.capsule(v(o + x - 0.22, y), v(o + x + 0.22, y), 0.008, Paint(alpha(white, 0.6)))
                d.capsule(v(o + x, y - 0.22), v(o + x, y + 0.22), 0.008, Paint(alpha(white, 0.6)))
            }
        }
        for _ in 0..<8 {
            let x = rng.range(0, w), y = rng.range(h * 0.35, h * 0.75), rx = rng.range(3, 7)
            wrapped(w) { o in
                d.soft(v(o + x, y), v(rx, 0.35), 0, alpha(hex(0x1e2840), 0.9), layers: 4)
                d.soft(v(o + x, y + 0.2), v(rx * 0.8, 0.12), 0, alpha(hex(0x8a9ac0), 0.35), layers: 3)
            }
        }
    case (.ruin, 1):
        ridge(&d, w, step: 0.2, { x in 3.6 + wave(x, w, [(2, 1.4, 0.8), (6, 0.6, 0.2), (14, 0.2, 1.4)]) }, d.gradient(hex(0x1e2840), hex(0x10162a), v(0, 5), v(0, 0)))
        var x: Float = 0
        while x < w {
            let y = 3.6 + wave(x, w, [(2, 1.4, 0.8), (6, 0.6, 0.2), (14, 0.2, 1.4)])
            wrapped(w) { o in d.circle(v(o + x, y - 0.03), 0.03, Paint(alpha(hex(0x8a9ac8), 0.5))) }
            x += 0.1
        }
    case (.ruin, 2):
        let hill: (Float) -> Float = { x in 2.2 + wave(x, w, [(2, 0.9, 0.0), (5, 0.4, 1.0)]) }
        ridge(&d, w, step: 0.25, hill, Paint(hex(0x0e1220)))
        for _ in 0..<3 {
            let cx = rng.range(0, w)
            wrapped(w, &rng) { o, rng in
                let base = hill(cx) - 0.2
                d.rect(v(o + cx - 2.4, base), v(o + cx + 2.4, base + 2.2), 0, Paint(hex(0x121828)))
                for k in 0..<10 { d.rect(v(o + cx - 2.4 + Float(k) * 0.5, base + 2.2), v(o + cx - 2.2 + Float(k) * 0.5, base + 2.45), 0, Paint(hex(0x121828))) }
                for t in [Float(-2.6), Float(0.2), Float(2.6)] {
                    let tall = rng.range(3.2, 5.0)
                    d.rect(v(o + cx + t - 0.45, base), v(o + cx + t + 0.45, base + tall), 0, d.gradient(hex(0x1a2236), hex(0x2a3654), v(o + cx + t - 0.45, 0), v(o + cx + t + 0.45, 0)))
                    d.shape([v(o + cx + t - 0.45, base + tall), v(o + cx + t - 0.1, base + tall + 0.5), v(o + cx + t + 0.3, base + tall + 0.2), v(o + cx + t + 0.45, base + tall)], Paint(hex(0x1a2236)))
                    if rng.chance(0.7) { d.circle(v(o + cx + t, base + tall * 0.6), 0.07, Paint(hex(0xffb050, 0.9))) }
                }
            }
        }
    case (.ruin, 3):
        for _ in 0..<5 {
            let cx = rng.range(0, w), span = rng.range(1.6, 2.4), count = 2 + rng.index(3), tall = rng.range(4.5, 7)
            wrapped(w, &rng) { o, rng in
                for k in 0...count {
                    let x = o + cx + Float(k) * span
                    let broken = rng.chance(0.3)
                    let top = broken ? tall * rng.range(0.4, 0.8) : tall
                    d.rect(v(x - 0.32, 0), v(x + 0.32, top), 0, d.gradient(hex(0x2a3248), hex(0x4a5672), v(x - 0.32, 0), v(x + 0.32, 0)))
                    d.rect(v(x - 0.42, top - 0.25), v(x + 0.42, top), 0, Paint(hex(0x3a445e)))
                    d.rect(v(x + 0.18, 0), v(x + 0.32, top), 0, Paint(alpha(hex(0x9aaad0), 0.25)))
                    if k < count && !broken {
                        d.ring(v(x + span / 2, tall - 0.25), span / 2, 0.35, d.gradient(hex(0x4a5672), hex(0x2a3248), v(0, tall + span / 2), v(0, tall - 0.5)))
                    }
                                        paintIvy(&d, v(x - 0.2, top - 0.1), rng.range(1.0, 3.0), &rng)
                }
            }
        }
        for _ in 0..<20 {
            let x = rng.range(0, w), s = rng.range(0.3, 0.9)
            wrapped(w) { o in d.shape([v(o + x - s, 0), v(o + x - s * 0.7, s * 0.8), v(o + x + s * 0.4, s), v(o + x + s, 0)], d.gradient(hex(0x3a4460), hex(0x1a2032), v(0, s), v(0, 0))) }
        }
    default:
        for _ in 0..<26 {
            let x = rng.range(0, w), s = rng.range(0.3, 1.0)
            wrapped(w) { o in d.shape([v(o + x - s, 0), v(o + x - s * 0.6, s * 0.7), v(o + x + s * 0.3, s * 0.9), v(o + x + s, 0)], Paint(hex(0x06070c))) }
        }
        for _ in 0..<8 {
            let x = rng.range(0, w)
            wrapped(w, &rng) { o, rng in
                                paintIvy(&d, v(o + x, 2.8), 2.6, &rng)
            }
        }
        for _ in 0..<50 {
            let x = rng.range(0, w)
            wrapped(w, &rng) { o, rng in d.taper(v(o + x, 0), v(o + x + rng.range(-0.3, 0.3), rng.range(0.4, 1.2)), 0.04, 0.01, Paint(hex(0x08090a))) }
        }
    }
}

struct SceneryArt {
    var sheet: Sheet
    var strips: [Int32] = []
}

func paintScenery(_ theme: Theme) -> SceneryArt {
    var art = SceneryArt(sheet: Sheet(2048, 2560, unit: 32))
    for (i, spec) in stripSpecs[theme.rawValue].enumerated() {
        art.strips.append(art.sheet.frame(spec.size.x, spec.size.y, extrude: true, density: spec.density, relief: 0,
                                          finish: { p, c in brushed(.strip(spec.size), p, c, UInt32(90 + i), strength: 0.22) }) { d in paintStrip(&d, theme, i, spec.size) })
    }
    if art.sheet.missing > 0 { note("platformer: \(art.sheet.missing) strips did not fit the \(theme) scenery") }
    return art
}
