import Foundation
import NumenProcedural
import NumenRender

struct ThemeArt {
    var sheet: Sheet
    var tiles: [[Int32]] = [[], [], [], []]
    var soil: [Int32] = []
    var lip: Int32 = 0
    var plank: Int32 = 0
    var hazard: [Int32] = []
    var hazardTop: [Int32] = []
    var mover: Int32 = 0
    var decor: [Int32] = []
    var decorSize: [V2] = []
    var backs: [Int32] = []
    var backSize: [V2] = []
    var goal: Int32 = 0
    var goalSize = v(3, 4)
    var gate: Int32 = 0
    var block: Int32 = 0
    var stalactite: Int32 = 0
    var bracket: Int32 = 0
    var fall: Int32 = 0
}

struct Ground {
    var body: Rgba
    var deep: Rgba
    var stone: Rgba
    var top: Rgba
    var topLight: Rgba
    var line: Rgba
}

let grounds: [Ground] = [
    Ground(body: hex(0x4a3526), deep: hex(0x221710), stone: hex(0x7a6e62), top: hex(0x3e5a24), topLight: hex(0x9aa04a), line: hex(0x1a120c)),
    Ground(body: hex(0x8c8272), deep: hex(0x4a443c), stone: hex(0xb8ae9a), top: hex(0xa49a86), topLight: hex(0xd8d0bc), line: hex(0x3a342c)),
    Ground(body: hex(0x6a6458), deep: hex(0x2e2c28), stone: hex(0x9a988e), top: hex(0x4a6a2e), topLight: hex(0x9ab45a), line: hex(0x24221e)),
    Ground(body: hex(0x6e6a64), deep: hex(0x34322e), stone: hex(0x8e8a82), top: hex(0x3e4a2a), topLight: hex(0x7a8a50), line: hex(0x1c1a18)),
]

func pebble(_ d: inout Drawing, _ c: V2, _ r: V2, _ angle: Float, _ base: Rgba, _ rng: inout Random) {
    d.ellipse(v(c.x + r.x * 0.15, c.y - r.y * 0.25), v(r.x * 1.05, r.y * 1.0), angle, Paint(alpha(black, 0.35)))
    let colour = rng.jitter(base, 0.15)
    d.ellipse(c, r, angle, d.gradient(blend(colour, white, 0.22), scaled(colour, 0.62), v(c.x - r.x * 0.4, c.y + r.y), v(c.x + r.x * 0.3, c.y - r.y)))
    d.ellipse(v(c.x - r.x * 0.3, c.y + r.y * 0.4), v(r.x * 0.35, r.y * 0.22), angle, Paint(alpha(white, 0.18)))
}

func paintSoil(_ d: inout Drawing, _ theme: Theme, _ kind: Int) {
    let g = grounds[theme.rawValue]
    var rng = Random(UInt32(theme.rawValue * 211 + kind * 37 + 9))
    let c = v(1, 0.7)
    switch (theme, kind) {
    case (.forest, 0), (.forest, 1), (.stream, 1):
        d.soft(c, v(0.8, 0.45), rng.range(-0.2, 0.2), alpha(g.deep, 0.55), layers: 5)
        for _ in 0..<(kind == 0 ? 5 : 3) {
            var p = v(rng.range(0.1, 0.4), rng.range(1.1, 1.35)), h = rng.range(-0.6, 0.2)
            var pts = [p]
            for _ in 0..<9 {
                h += rng.range(-0.45, 0.45)
                p = add(p, mul(dir(h), rng.range(0.12, 0.22)))
                p = v(min(max(p.x, 0.1), 1.9), min(max(p.y, 0.1), 1.3))
                pts.append(p)
            }
            let r = rng.range(0.025, 0.05)
            d.path(pts.map { v($0.x + 0.012, $0.y - 0.012) }, r * 1.3, Paint(alpha(g.line, 0.6)))
            d.path(pts, r, d.gradient(hex(0xa8865e), hex(0x6a4a30), v(0, 1.4), v(0, 0)))
            d.path(pts.map { v($0.x - r * 0.3, $0.y + r * 0.3) }, r * 0.3, Paint(alpha(hex(0xe0c090), 0.35)))
        }
        for _ in 0..<3 { pebble(&d, v(rng.range(0.4, 1.6), rng.range(0.3, 1.1)), v(rng.range(0.08, 0.16), rng.range(0.06, 0.11)), rng.range(-0.5, 0.5), g.stone, &rng) }
    case (.cave, _):
        let y = rng.range(0.5, 0.9)
        var top: [V2] = [], bottom: [V2] = []
        for i in 0...12 {
            let x = 0.05 + 1.9 * Float(i) / 12
            let swell = sin(Float(i) / 12 * 3.1416) * rng.range(0.14, 0.24)
            top.append(v(x, y + swell * 0.6))
            bottom.append(v(x, y - swell))
        }
        d.shape(top + bottom.reversed(), d.gradient(blend(g.stone, white, 0.25), scaled(g.body, 0.8), v(0, y + 0.2), v(0, y - 0.25)))
        d.path(top, 0.012, Paint(alpha(white, 0.35)))
        d.path(bottom, 0.014, Paint(alpha(g.line, 0.6)))
        if kind % 2 == 1 { for _ in 0..<4 { d.ring(v(rng.range(0.3, 1.7), rng.range(0.25, 1.15)), rng.range(0.04, 0.09), 0.012, Paint(alpha(g.stone, 0.5))) } }
        for _ in 0..<3 { pebble(&d, v(rng.range(0.3, 1.7), rng.range(0.2, 1.2)), v(rng.range(0.06, 0.12), rng.range(0.05, 0.09)), rng.range(-0.5, 0.5), g.stone, &rng) }
    case (.ruin, 0), (.ruin, 1):
        let x0 = rng.range(0.15, 0.4), x1 = rng.range(1.4, 1.85), y0 = rng.range(0.15, 0.35), y1 = rng.range(0.95, 1.25)
        let colour = rng.jitter(g.stone, 0.1)
        d.rect(v(x0 - 0.03, y0 - 0.03), v(x1 + 0.03, y1 + 0.03), 0.06, Paint(alpha(g.line, 0.7)))
        d.rect(v(x0, y0), v(x1, y1), 0.05, d.gradient(blend(colour, white, 0.12), scaled(colour, 0.6), v(0, y1), v(0, y0)))
        if kind == 1 { for k in 0..<5 { d.rect(v(x0 + 0.1 + Float(k) * (x1 - x0 - 0.2) / 5, y0 + 0.08), v(x0 + 0.14 + Float(k) * (x1 - x0 - 0.2) / 5, y1 - 0.08), 0.02, Paint(alpha(black, 0.2))) } }
        d.path([v(rng.range(x0, x1), y1), v(rng.range(x0, x1), (y0 + y1) / 2), v(rng.range(x0, x1), y0)], 0.01, Paint(alpha(g.line, 0.8)))
        d.soft(v(x0 + 0.2, y1 - 0.05), v(0.25, 0.08), 0, alpha(hex(0x3e5a2a), 0.6), layers: 3)
    default:
        d.soft(c, v(0.85, 0.5), 0, alpha(g.deep, 0.35), layers: 5)
        for _ in 0..<7 {
            pebble(&d, v(rng.range(0.2, 1.8), rng.range(0.25, 1.15)), v(rng.range(0.07, 0.2), rng.range(0.05, 0.13)), rng.range(-0.5, 0.5),
                   rng.pick([g.stone, scaled(g.stone, 0.8), blend(g.stone, hex(0xa89a80), 0.4)]), &rng)
        }
    }
}

func paintLip(_ d: inout Drawing, _ theme: Theme) {
    let g = grounds[theme.rawValue]
    var rng = Random(UInt32(theme.rawValue * 59 + 4))
    let edge: Float = 0.3, top: Float = 0.9
    let outline = [v(0, top + 0.02), v(edge + 0.2, top + 0.01), v(edge + 0.33, top - 0.06), v(edge + 0.36, top - 0.2), v(edge + 0.28, top - 0.36),
                   v(edge + 0.12, top - 0.5), v(edge - 0.05, top - 0.62), v(0, top - 0.66)]
    d.shape(outline, d.gradient(blend(g.body, white, 0.06), g.deep, v(0, top), v(0, top - 0.66)))
    d.path(Array(outline.dropFirst(2)), 0.02, Paint(alpha(g.line, 0.6)))
    for _ in 0..<6 {
        var p = v(edge + rng.range(-0.15, 0.25), top - rng.range(0.4, 0.6)), h: Float = -1.5708 + rng.range(-0.3, 0.3)
        var pts = [p]
        let l = rng.range(0.15, 0.45)
        for _ in 0..<5 {
            h += rng.range(-0.25, 0.25)
            p = add(p, mul(dir(h), l / 5))
            pts.append(v(p.x, max(p.y, 0.02)))
        }
        d.path(pts, rng.range(0.006, 0.012), Paint(theme == .cave ? alpha(g.stone, 0.7) : hex(0x7a5a3a)))
    }
    switch theme {
    case .forest, .stream:
        d.rect(v(0, top - 0.06), v(edge + 0.3, top + 0.04), 0.05, d.gradient(g.top, scaled(g.top, 0.6), v(0, top + 0.04), v(0, top - 0.06)))
        for _ in 0..<26 {
            let x = rng.range(0, edge + 0.32), droop = x > edge + 0.12
            let a: Float = droop ? rng.range(-0.9, -0.2) : rng.range(1.2, 1.9)
            let l = rng.range(0.06, 0.16)
            d.taper(v(x, top), add(v(x, top), mul(dir(a), l)), 0.012, 0.002, Paint(rng.chance(0.3) ? g.topLight : g.top))
        }
    case .cave:
        d.rect(v(0, top - 0.05), v(edge + 0.3, top + 0.02), 0.04, Paint(blend(g.topLight, g.top, 0.5)))
        for _ in 0..<3 {
            let x = rng.range(edge, edge + 0.3)
            d.taper(v(x, top - 0.3), v(x, top - 0.3 - rng.range(0.1, 0.25)), 0.03, 0.004, Paint(alpha(hex(0xe8dcc0), 0.6)))
        }
    case .ruin:
        d.rect(v(0, top - 0.12), v(edge + 0.26, top + 0.02), 0.02, d.gradient(g.stone, scaled(g.stone, 0.6), v(0, top), v(0, top - 0.12)))
        d.soft(v(edge, top - 0.1), v(0.18, 0.06), 0, alpha(hex(0x3e5a2a), 0.7), layers: 3)
    }
}

func paintTile(_ d: inout Drawing, _ theme: Theme, _ mask: Int, _ variant: Int) {
    let g = grounds[theme.rawValue]
    let up = mask & 1 != 0, right = mask & 2 != 0, down = mask & 4 != 0, left = mask & 8 != 0
    var rng = Random(UInt32(mask * 31 + variant * 977 + theme.rawValue * 7919 + 3))
    let r: Float = theme == .ruin ? 0.06 : 0.2
    let body = d.gradient(g.body, g.deep, v(0, 1.4), v(0, -0.4))
    d.rect(v(0, 0), v(1, 1), r, body)
    if !(up && left) { d.rect(v(0, 0.5), v(0.5, 1), 0, body) }
    if !(up && right) { d.rect(v(0.5, 0.5), v(1, 1), 0, body) }
    if !(down && left) { d.rect(v(0, 0), v(0.5, 0.5), 0, body) }
    if !(down && right) { d.rect(v(0.5, 0), v(1, 0.5), 0, body) }
    let top: Float = up ? 0.8 : 1
    switch theme {
    case .forest:
        d.speckle(v(0, 0), v(1, top), 260, 0.012, alpha(g.deep, 0.7), UInt32(mask * 13 + variant + 1))
        d.speckle(v(0, 0), v(1, top), 120, 0.01, alpha(hex(0x8a6a4a), 0.5), UInt32(mask * 17 + variant + 2))
        for _ in 0..<4 {
            pebble(&d, v(rng.range(0.1, 0.9), rng.range(0.1, top - 0.1)), v(rng.range(0.04, 0.1), rng.range(0.03, 0.07)), rng.range(-0.5, 0.5), g.stone, &rng)
        }
        for _ in 0..<2 {
            var p = v(rng.range(0, 1), top - 0.02)
            var pts = [p]
            for _ in 0..<4 {
                p = add(p, v(rng.range(-0.15, 0.15), -rng.range(0.12, 0.25)))
                pts.append(p)
            }
            d.path(pts, 0.016, Paint(alpha(hex(0x8a6a48), 0.7)))
            d.path(pts.map { v($0.x + 0.01, $0.y + 0.01) }, 0.006, Paint(alpha(hex(0xb89a70), 0.4)))
        }
    case .cave:
        for k in 0..<5 {
            let y = Float(k) * 0.22 + rng.range(0, 0.08)
            var pts: [V2] = []
            for i in 0...6 { pts.append(v(Float(i) / 6, y + 0.03 * sin(Float(i) * 1.3 + Float(variant)))) }
            d.path(pts, rng.range(0.01, 0.03), Paint(alpha(k % 2 == 0 ? g.stone : g.deep, 0.35)))
        }
        for _ in 0..<5 {
            let x = rng.range(0.05, 0.95)
            d.taper(v(x, top), v(x + rng.range(-0.05, 0.05), top - rng.range(0.3, 0.8)), rng.range(0.02, 0.05), 0.005, Paint(alpha(hex(0xe8dcc0), 0.22)))
        }
        d.speckle(v(0, 0), v(1, top), 200, 0.012, alpha(g.deep, 0.6), UInt32(mask * 19 + variant + 5))
        for _ in 0..<6 { d.ellipse(v(rng.range(0.05, 0.95), rng.range(0.05, top)), v(rng.range(0.01, 0.03), rng.range(0.008, 0.02)), 0, Paint(alpha(hex(0x2a241e), 0.6))) }
    case .stream:
        d.speckle(v(0, 0), v(1, top), 300, 0.014, alpha(g.deep, 0.6), UInt32(mask * 23 + variant + 7))
        for _ in 0..<7 {
            pebble(&d, v(rng.range(0.05, 0.95), rng.range(0.08, top - 0.06)), v(rng.range(0.06, 0.16), rng.range(0.05, 0.11)), rng.range(-0.4, 0.4),
                   rng.pick([g.stone, hex(0x8a8a86), hex(0xa8a294), hex(0x6a6e6a)]), &rng)
        }
        for _ in 0..<5 { d.circle(v(rng.range(0.1, 0.9), rng.range(0.1, top)), rng.range(0.008, 0.02), Paint(alpha(hex(0xc8d0a0), 0.5))) }
    case .ruin:
        let rowsOf = 2
        for row in 0..<rowsOf {
            let y0 = Float(row) * 0.5, y1 = y0 + 0.5
            let offset: Float = (row + variant) % 2 == 0 ? 0 : 0.5
            var x0: Float = -offset
            while x0 < 1 {
                let x1 = x0 + rng.range(0.7, 1.0)
                let colour = rng.jitter(g.stone, 0.12)
                d.rect(v(x0 + 0.02, y0 + 0.02), v(x1 - 0.02, y1 - 0.02), 0.03, d.gradient(blend(colour, white, 0.1), scaled(colour, 0.7), v(0, y1), v(0, y0)))
                d.speckle(v(max(0, x0), y0), v(min(1, x1), y1), 220, 0.01, alpha(scaled(colour, 0.6), 0.6), UInt32(row * 7 + mask * 3 + variant + 11))
                if rng.chance(0.4) {
                    let cx = rng.range(max(0, x0) + 0.05, min(1, x1) - 0.05)
                    d.path([v(cx, y1 - 0.03), v(cx + rng.range(-0.06, 0.06), (y0 + y1) / 2), v(cx + rng.range(-0.1, 0.1), y0 + 0.05)], 0.006, Paint(alpha(g.line, 0.7)))
                }
                if rng.chance(0.35) { d.soft(v(rng.range(max(0, x0), min(1, x1)), y1 - 0.06), v(0.12, 0.05), 0, alpha(hex(0x3e5a2a), 0.6), layers: 3) }
                d.rect(v(x0 + 0.02, y1 - 0.06), v(x1 - 0.02, y1 - 0.02), 0.02, Paint(alpha(white, 0.08)))
                x0 = x1
            }
            d.rect(v(0, y0 - 0.015), v(1, y0 + 0.02), 0, Paint(alpha(g.line, 0.8)))
        }
    }
    if up {
        switch theme {
        case .forest:
            d.rect(v(left ? 0.02 : -0.1, 0.74), v(right ? 0.98 : 1.1, 1), 0.08, d.gradient(g.top, hex(0x2a3a18), v(0, 1), v(0, 0.74)))
            d.speckle(v(0, 0.76), v(1, 0.98), 500, 0.012, alpha(hex(0x6a7a34), 0.7), UInt32(mask * 29 + variant + 13))
            for _ in 0..<7 {
                let c = v(rng.range(0.05, 0.95), rng.range(0.82, 0.98))
                let hue = rng.pick([hex(0xb05a26), hex(0x8a4a22), hex(0xc8882e), hex(0x6a4a2a)])
                d.ellipse(c, v(rng.range(0.03, 0.05), rng.range(0.012, 0.02)), rng.range(-0.6, 0.6), Paint(hue))
            }
            var x: Float = left ? 0.04 : -0.02
            while x < (right ? 0.96 : 1.02) {
                let h = rng.range(0.08, 0.24), lean = rng.range(-0.06, 0.1)
                let lit = rng.chance(0.35)
                d.taper(v(x, 0.9), v(x + lean, 0.96 + h), 0.014, 0.002, Paint(lit ? blend(g.topLight, hex(0xe0b060), 0.4) : rng.pick([g.top, hex(0x4e6e2a), hex(0x2e4a1a)])))
                x += rng.range(0.025, 0.05)
            }
        case .cave:
            d.rect(v(left ? 0.02 : -0.1, 0.84), v(right ? 0.98 : 1.1, 1), 0.06, d.gradient(g.topLight, g.top, v(0, 1), v(0, 0.84)))
            d.rect(v(0.05, 0.95), v(0.95, 0.99), 0.02, Paint(alpha(white, 0.25)))
            for _ in 0..<3 {
                let x = rng.range(0.1, 0.9)
                d.ellipse(v(x, 0.97), v(rng.range(0.04, 0.09), 0.02), 0, Paint(alpha(hex(0xf0e8d8), 0.4)))
            }
        case .stream:
            d.rect(v(left ? 0.02 : -0.1, 0.76), v(right ? 0.98 : 1.1, 1), 0.08, d.gradient(g.top, hex(0x2a3e1c), v(0, 1), v(0, 0.76)))
            for _ in 0..<4 { pebble(&d, v(rng.range(0.08, 0.92), rng.range(0.86, 0.96)), v(rng.range(0.04, 0.07), rng.range(0.025, 0.04)), 0, hex(0xa8a69a), &rng) }
            var x: Float = left ? 0.04 : -0.02
            while x < (right ? 0.96 : 1.02) {
                let h = rng.range(0.06, 0.2)
                d.taper(v(x, 0.9), v(x + rng.range(-0.05, 0.06), 0.96 + h), 0.012, 0.002, Paint(rng.pick([g.top, g.topLight, hex(0x5a7a34), hex(0x3a5a24)])))
                x += rng.range(0.03, 0.06)
            }
        case .ruin:
            d.rect(v(left ? 0.0 : -0.05, 0.9), v(right ? 1.0 : 1.05, 1), 0.02, d.gradient(blend(g.stone, white, 0.2), g.stone, v(0, 1), v(0, 0.9)))
            if rng.chance(0.6) {
                let x = rng.range(0.1, 0.9)
                for _ in 0..<6 { d.taper(v(x + rng.range(-0.05, 0.05), 0.95), v(x + rng.range(-0.08, 0.08), 1.0 + rng.range(0.05, 0.16)), 0.012, 0.002, Paint(rng.pick([g.top, g.topLight]))) }
            }
        }
    }
    let shadow = alpha(black, 0.3)
    if left { d.rect(v(0, 0.08), v(0.05, top), 0.02, Paint(alpha(white, 0.07))) }
    if right { d.rect(v(0.94, 0.08), v(1, top), 0.02, Paint(shadow)) }
    if down {
        d.rect(v(0.04, 0), v(0.96, 0.07), 0.03, Paint(alpha(black, 0.35)))
        if theme == .cave {
            for _ in 0..<3 {
                let x = rng.range(0.12, 0.88), l = rng.range(0.1, 0.3)
                d.taper(v(x, 0.04), v(x, -l + 0.05), 0.04, 0.004, d.gradient(hex(0xd8ccb0), hex(0x8a8070), v(0, 0.04), v(0, -l)))
            }
        }
        if theme == .forest {
            for _ in 0..<3 {
                let x = rng.range(0.1, 0.9)
                d.path([v(x, 0.05), v(x + rng.range(-0.05, 0.05), -0.05), v(x + rng.range(-0.1, 0.1), -0.15)], 0.01, Paint(alpha(hex(0x6a4a30), 0.8)))
            }
        }
    }
}

func paintPlank(_ d: inout Drawing, _ theme: Theme) {
    var rng = Random(UInt32(4000 + theme.rawValue))
    switch theme {
    case .forest, .stream:
        let bark = theme == .forest ? hex(0x5a4030) : hex(0x4a4036)
        d.rect(v(0, 0.1), v(1, 0.46), 0.0, d.gradient(blend(bark, white, 0.15), scaled(bark, 0.5), v(0, 0.46), v(0, 0.1)))
        for _ in 0..<14 {
            let y = rng.range(0.14, 0.42), x = rng.range(-0.1, 0.9)
            d.capsule(v(x, y), v(x + rng.range(0.1, 0.3), y + rng.range(-0.01, 0.01)), 0.006, Paint(alpha(scaled(bark, 0.4), 0.8)))
        }
        if theme == .forest {
            d.rect(v(0, 0.4), v(1, 0.5), 0.03, d.gradient(hex(0x6a8a34), hex(0x3a5a20), v(0, 0.5), v(0, 0.4)))
            d.speckle(v(0, 0.4), v(1, 0.5), 400, 0.01, alpha(hex(0x9aa84a), 0.7), 4101)
        } else {
            d.rect(v(0, 0.36), v(1, 0.44), 0.02, Paint(alpha(white, 0.18)))
        }
    case .cave:
        d.rect(v(0, 0.12), v(1, 0.48), 0.03, d.gradient(hex(0xb0a690), hex(0x5a5246), v(0, 0.48), v(0, 0.12)))
        d.speckle(v(0, 0.12), v(1, 0.48), 300, 0.012, alpha(hex(0x3a342c), 0.6), 4102)
        d.rect(v(0, 0.42), v(1, 0.48), 0.02, Paint(alpha(white, 0.25)))
        for _ in 0..<2 { let x = rng.range(0.2, 0.8); d.taper(v(x, 0.13), v(x, -0.12), 0.03, 0.004, Paint(hex(0xb8ac94))) }
    case .ruin:
        d.rect(v(0, 0.18), v(1, 0.46), 0.0, d.gradient(hex(0x6a5038), hex(0x3a2a1e), v(0, 0.46), v(0, 0.18)))
        for _ in 0..<10 {
            let y = rng.range(0.2, 0.44), x = rng.range(-0.1, 0.9)
            d.capsule(v(x, y), v(x + rng.range(0.15, 0.4), y), 0.005, Paint(alpha(hex(0x241a12), 0.7)))
        }
        d.rect(v(0.42, 0.16), v(0.58, 0.48), 0.01, Paint(alpha(hex(0x2a2a2e), 0.9)))
        d.circle(v(0.5, 0.32), 0.025, Paint(hex(0x5a5a60)))
    }
}

func paintHazard(_ d: inout Drawing, _ theme: Theme, _ frame: Int) {
    var rng = Random(UInt32(4200 + theme.rawValue * 11 + frame))
    switch theme {
    case .forest:
        d.rect(v(0, 0), v(1, 0.3), 0, d.gradient(hex(0x3a2a1e), hex(0x1e140e), v(0, 0.3), v(0, 0)))
        for k in 0..<4 {
            var pts: [V2] = []
            let x0 = rng.range(-0.2, 0.6), h = rng.range(0.5, 0.85)
            for i in 0...8 {
                let t = Float(i) / 8
                pts.append(v(x0 + t * rng.range(0.5, 0.7), 0.1 + h * sin(t * .pi)))
            }
            d.path(pts, 0.022, Paint(k % 2 == 0 ? hex(0x5a2a2a) : hex(0x4a2430)))
            for i in stride(from: 1, to: pts.count - 1, by: 1) {
                let p = pts[i]
                d.shape([v(p.x - 0.015, p.y), v(p.x + 0.015, p.y), v(p.x + rng.range(-0.03, 0.03), p.y + rng.range(0.05, 0.08))], Paint(hex(0xc8a890)))
            }
            if rng.chance(0.6) {
                let p = pts[rng.index(pts.count)]
                d.ellipse(p, v(0.07, 0.035), rng.range(-0.8, 0.8), d.gradient(hex(0x5a7a34), hex(0x2a4a1a), add(p, v(0, 0.03)), add(p, v(0, -0.03))))
            }
        }
    case .cave:
        d.rect(v(0, 0), v(1, 0.2), 0, Paint(hex(0x4a443c)))
        for i in 0..<5 {
            let x = 0.1 + Float(i) * 0.2 + rng.range(-0.05, 0.05), h = rng.range(0.4, 0.85), w = rng.range(0.07, 0.11), lean = rng.range(-0.08, 0.08)
            let tip = v(x + lean, h)
            d.shape([v(x - w, 0.05), tip, v(x + w, 0.05)], d.gradient(hex(0xdce8f0, 0.92), hex(0x8aa0b4, 0.9), tip, v(x, 0.05)))
            d.shape([v(x - w * 0.2, 0.05), tip, v(x + w, 0.05)], Paint(alpha(white, 0.25)))
            d.path([v(x - w * 0.2, 0.08), tip], 0.006, Paint(alpha(white, 0.8)))
        }
    case .stream:
        d.rect(v(0, 0), v(1, 1), 0, d.gradient(hex(0x1e3a40, 0.92), hex(0x0e1c20, 0.98), v(0, 1), v(0, 0)))
        for _ in 0..<8 {
            let y = rng.range(0.1, 0.9), x = rng.range(-0.2, 1.0)
            d.capsule(v(x, y), v(x + rng.range(0.2, 0.5), y + rng.range(-0.03, 0.03)), 0.01, Paint(alpha(hex(0x6a9aa0), 0.25)))
        }
    case .ruin:
        d.rect(v(0, 0), v(1, 0.14), 0.02, d.gradient(hex(0x4a3a32), hex(0x2a2220), v(0, 0.14), v(0, 0)))
        for i in 0..<4 {
            let x = 0.125 + Float(i) * 0.25
            d.rect(v(x - 0.025, 0.1), v(x + 0.025, 0.62), 0.01, d.gradient(hex(0x7a5a48), hex(0x3a2a24), v(x - 0.025, 0), v(x + 0.025, 0)))
            d.shape([v(x - 0.05, 0.6), v(x, 0.82), v(x + 0.05, 0.6)], d.gradient(hex(0x9a8a80), hex(0x4a3a34), v(x, 0.82), v(x, 0.6)))
            d.speckle(v(x - 0.025, 0.12), v(x + 0.025, 0.6), 600, 0.008, alpha(hex(0xa05a2a), 0.6), UInt32(4300 + i))
        }
        d.rect(v(0, 0.3), v(1, 0.36), 0.01, Paint(hex(0x3a302c)))
    }
}

func paintWaterTop(_ d: inout Drawing, _ frame: Int) {
    let phase = Float(frame) / 4
    d.rect(v(0, 0), v(1, 0.85), 0, d.gradient(hex(0x2a5058, 0.85), hex(0x1e3a40, 0.92), v(0, 0.85), v(0, 0)))
    var rng = Random(4400)
    for k in 0..<5 {
        let y = 0.7 + Float(k) * 0.035
        var pts: [V2] = []
        for i in 0...10 {
            let x = Float(i) / 10
            pts.append(v(x, y + 0.03 * sin((x + phase) * 2 * .pi * Float(k % 2 + 1) + Float(k))))
        }
        d.path(pts, 0.012, Paint(alpha(blend(hex(0x8ab8c0), white, Float(k) * 0.15), 0.35 + Float(k) * 0.1)))
    }
    for _ in 0..<9 {
        let x = (rng.range(0, 1) + phase).truncatingRemainder(dividingBy: 1), y = rng.range(0.74, 0.92)
        wrapped(1, &rng) { o, rng in d.ellipse(v(x + o, y), v(rng.range(0.04, 0.1), rng.range(0.012, 0.025)), 0, Paint(alpha(white, rng.range(0.5, 0.85)))) }
    }
    d.rect(v(0, 0.84), v(1, 0.9), 0.02, Paint(alpha(white, 0.35)))
}

func paintMover(_ d: inout Drawing, _ theme: Theme) {
    var rng = Random(UInt32(4500 + theme.rawValue))
    switch theme {
    case .forest, .stream:
        let bark = theme == .forest ? hex(0x5a4232) : hex(0x5a4a3a)
        d.capsule(v(0.25, 0.3), v(2.75, 0.3), 0.27, d.gradient(blend(bark, white, 0.18), scaled(bark, 0.45), v(0, 0.57), v(0, 0.03)))
        for _ in 0..<40 {
            let y = rng.range(0.1, 0.5), x = rng.range(0.1, 2.6)
            d.capsule(v(x, y), v(x + rng.range(0.1, 0.35), y), 0.007, Paint(alpha(scaled(bark, 0.35), 0.8)))
        }
        d.ellipse(v(2.86, 0.3), v(0.13, 0.26), 0, d.gradient(hex(0xc8a070), hex(0x8a6a48), v(0, 0.55), v(0, 0.05)))
        for k in 0..<4 { d.ellipse(v(2.86, 0.3), v(0.11 - Float(k) * 0.025, 0.22 - Float(k) * 0.05), 0, Paint(alpha(hex(0x6a4a30), 0.4))) }
        if theme == .forest {
            d.rect(v(0.2, 0.48), v(2.7, 0.6), 0.05, d.gradient(hex(0x6a8a34), hex(0x3a5a20), v(0, 0.6), v(0, 0.48)))
            d.speckle(v(0.2, 0.48), v(2.7, 0.6), 300, 0.012, alpha(hex(0x9aa84a), 0.8), 4501)
        } else {
            d.rect(v(0.3, 0.45), v(2.7, 0.52), 0.03, Paint(alpha(white, 0.2)))
            d.rect(v(0.1, 0.02), v(2.8, 0.14), 0.05, Paint(alpha(hex(0x1e3a40), 0.5)))
        }
    case .cave:
        d.shape([v(0.02, 0.58), v(2.98, 0.58), v(2.8, 0.2), v(2.2, 0.0), v(0.9, 0.02), v(0.2, 0.2)], d.gradient(hex(0xa89e88), hex(0x4a443a), v(0, 0.58), v(0, 0)))
        d.speckle(v(0.1, 0.05), v(2.9, 0.56), 200, 0.014, alpha(hex(0x2e2a24), 0.6), 4502)
        d.rect(v(0.05, 0.5), v(2.95, 0.58), 0.03, Paint(alpha(white, 0.25)))
    case .ruin:
        d.rect(v(0.0, 0.12), v(3.0, 0.58), 0.04, d.gradient(hex(0x6a5038), hex(0x3a2a1e), v(0, 0.58), v(0, 0.12)))
        for i in 0..<6 { d.rect(v(Float(i) * 0.5 + 0.02, 0.14), v(Float(i) * 0.5 + 0.48, 0.56), 0.02, Paint(alpha(Float(i % 2) == 0 ? white : black, 0.06))) }
        for x in [Float(0.3), Float(2.7)] {
            d.rect(v(x - 0.08, 0.1), v(x + 0.08, 0.6), 0.02, Paint(hex(0x2e2e32)))
            d.circle(v(x, 0.5), 0.04, Paint(hex(0x6a6a70)))
            d.circle(v(x, 0.2), 0.04, Paint(hex(0x6a6a70)))
        }
    }
}

func paintDecor(_ d: inout Drawing, _ theme: Theme, _ kind: Int) {
    var rng = Random(UInt32(4600 + theme.rawValue * 31 + kind))
    switch (theme, kind) {
    case (.forest, 0):
        for k in 0..<9 {
            let a = -1.1 + Float(k) * 0.28 + rng.range(-0.08, 0.08)
            var p = v(0.5, 0)
            var heading = 1.5708 + a
            var stem: [V2] = [p]
            for _ in 0..<8 {
                heading -= a * 0.12
                p = add(p, mul(dir(heading), 0.08))
                stem.append(p)
            }
            let green = rng.pick([hex(0x3e6a2a), hex(0x4e7a30), hex(0x2e5a22)])
            d.path(stem, 0.008, Paint(scaled(green, 0.7)))
            for i in 1..<stem.count {
                let t = Float(i) / Float(stem.count)
                let l = 0.09 * (1 - t * 0.7)
                let n = sub(stem[i], stem[i - 1])
                let side = atan2(n.y, n.x)
                for s in [Float(1), Float(-1)] { d.strand(stem[i], add(stem[i], mul(dir(side + s * 1.2), l)), 0.016, blend(green, hex(0x9ab050), t * 0.4)) }
            }
        }
    case (.forest, 1):
        for _ in 0..<30 {
            let x = rng.range(0.25, 0.75), h = rng.range(0.15, 0.45)
            d.taper(v(x, 0), v(x + rng.range(-0.15, 0.15), h), 0.012, 0.002, Paint(rng.pick([hex(0x4e6e2a), hex(0x6a8a3a), hex(0xa09a50), hex(0x3a5a22)])))
        }
    case (.forest, 2):
        for k in 0..<3 {
            let x = 0.32 + Float(k) * 0.16, h = rng.range(0.14, 0.3), r = rng.range(0.07, 0.12)
            d.taper(v(x, 0), v(x + 0.01, h), 0.025, 0.02, d.gradient(hex(0xe8dcc8), hex(0xb8a890), v(0, h), v(0, 0)))
            d.ellipse(v(x + 0.01, h), v(r, r * 0.55), 0, d.gradient(hex(0xc87a3a), hex(0x7a3a1a), v(0, h + r * 0.5), v(0, h - r * 0.2)))
            d.ellipse(v(x + 0.01, h - r * 0.25), v(r * 0.95, r * 0.15), 0, Paint(hex(0xe0d0b0)))
            d.circle(v(x - r * 0.3, h + r * 0.2), r * 0.15, Paint(alpha(white, 0.3)))
        }
    case (.forest, _):
        for _ in 0..<5 {
            let x = rng.range(0.3, 0.7), h = rng.range(0.2, 0.4)
            d.path([v(x, 0), v(x + rng.range(-0.04, 0.04), h * 0.5), v(x + rng.range(-0.06, 0.06), h)], 0.008, Paint(hex(0x3e6a2a)))
            for b in 0..<3 {
                let p = v(x + rng.range(-0.05, 0.05), h - Float(b) * 0.05)
                d.ellipse(p, v(0.025, 0.035), 0.3, d.gradient(hex(0x8a8ad8), hex(0x4a4aa0), add(p, v(0, 0.03)), add(p, v(0, -0.03))))
            }
        }
        for _ in 0..<10 { d.taper(v(rng.range(0.25, 0.75), 0), v(rng.range(0.2, 0.8), rng.range(0.1, 0.25)), 0.01, 0.002, Paint(hex(0x4e7a30))) }
    case (.cave, 0):
        for k in 0..<6 {
            let a = -0.7 + Float(k) * 0.28 + rng.range(-0.1, 0.1), l = rng.range(0.35, 0.8), w = rng.range(0.05, 0.08)
            let base = v(0.5 + Float(k - 3) * 0.06, 0)
            let tip = add(base, mul(dir(1.5708 - a), l))
            let side = mul(dir(-a), w)
            d.shape([sub(base, side), sub(tip, mul(side, 0.6)), add(tip, v(0, 0.06)), add(tip, mul(side, 0.6)), add(base, side)],
                    d.gradient(hex(0xf0f6fa, 0.88), hex(0x9ab4c8, 0.85), tip, base))
            d.shape([base, add(tip, v(0, 0.06)), add(tip, mul(side, 0.6)), add(base, side)], Paint(alpha(hex(0x5a7088), 0.35)))
            d.path([sub(base, mul(side, 0.3)), add(tip, v(0, 0.05))], 0.006, Paint(alpha(white, 0.85)))
        }
    case (.cave, 1):
        d.shape([v(0.25, 0), v(0.45, 0.5), v(0.5, 0.62), v(0.56, 0.5), v(0.75, 0)], d.gradient(hex(0xd8ccb0), hex(0x7a7060), v(0, 0.6), v(0, 0)))
        for k in 0..<4 { d.ellipse(v(0.5, 0.1 + Float(k) * 0.12), v(0.2 - Float(k) * 0.04, 0.02), 0, Paint(alpha(hex(0x5a5246), 0.4))) }
        d.path([v(0.47, 0.1), v(0.49, 0.55)], 0.01, Paint(alpha(white, 0.35)))
    case (.cave, 2):
        for _ in 0..<6 { pebble(&d, v(rng.range(0.2, 0.8), rng.range(0.03, 0.08)), v(rng.range(0.05, 0.1), rng.range(0.03, 0.06)), 0, hex(0xa09884), &rng) }
    case (.cave, _):
        for k in 0..<4 {
            let x = 0.3 + Float(k) * 0.13, h = rng.range(0.1, 0.25)
            d.path([v(x, 0), v(x + 0.02, h)], 0.01, Paint(hex(0xd8d0c0)))
            d.ellipse(v(x + 0.02, h), v(0.05, 0.025), 0, d.gradient(hex(0xf0e8d8), hex(0xa89a80), v(0, h + 0.02), v(0, h - 0.02)))
        }
    case (.stream, 0):
        for _ in 0..<14 {
            let x = rng.range(0.3, 0.7), h = rng.range(0.5, 0.95)
            d.taper(v(x, 0), v(x + rng.range(-0.1, 0.12), h), 0.016, 0.003, Paint(rng.pick([hex(0x5a7a3a), hex(0x7a8a4a), hex(0x4a6a2a)])))
        }
        for _ in 0..<2 {
            let x = rng.range(0.4, 0.6), h = rng.range(0.7, 0.9)
            d.path([v(x, 0), v(x, h)], 0.008, Paint(hex(0x5a6a34)))
            d.capsule(v(x, h), v(x, h + 0.14), 0.025, Paint(hex(0x5a3a24)))
        }
    case (.stream, 1):
        for _ in 0..<3 { pebble(&d, v(rng.range(0.25, 0.75), rng.range(0.06, 0.14)), v(rng.range(0.1, 0.2), rng.range(0.06, 0.12)), 0, hex(0x9a988e), &rng) }
    case (.stream, 2):
        for _ in 0..<26 {
            let x = rng.range(0.25, 0.75), h = rng.range(0.12, 0.35)
            d.taper(v(x, 0), v(x + rng.range(-0.12, 0.12), h), 0.012, 0.002, Paint(rng.pick([hex(0x5a7a3a), hex(0x8aa04a), hex(0x3e5a24)])))
        }
        for _ in 0..<4 {
            let p = v(rng.range(0.3, 0.7), rng.range(0.2, 0.3))
            d.circle(p, 0.02, Paint(hex(0xf0e8c0)))
            d.circle(p, 0.008, Paint(hex(0xe0b030)))
        }
    case (.stream, _):
        paintDecor(&d, .forest, 0)
    case (.ruin, 0):
        for _ in 0..<5 {
            let c = v(rng.range(0.2, 0.8), rng.range(0.05, 0.15))
            let s = rng.range(0.06, 0.13)
            d.shape([v(c.x - s, c.y - s * 0.6), v(c.x + s * 0.8, c.y - s * 0.7), v(c.x + s, c.y + s * 0.4), v(c.x - s * 0.5, c.y + s * 0.7)],
                    d.gradient(hex(0x9a968e), hex(0x4a4842), v(0, c.y + s), v(0, c.y - s)))
        }
    case (.ruin, 1):
        for _ in 0..<20 {
            let x = rng.range(0.3, 0.7), h = rng.range(0.12, 0.35)
            d.taper(v(x, 0), v(x + rng.range(-0.12, 0.12), h), 0.012, 0.002, Paint(rng.pick([hex(0x3e4a2a), hex(0x5a6a3a), hex(0x6a6a44)])))
        }
    case (.ruin, 2):
        var p = v(0.5, 0)
        var pts = [p]
        for _ in 0..<8 {
            p = add(p, v(rng.range(-0.1, 0.1), 0.1))
            pts.append(p)
        }
        d.path(pts, 0.01, Paint(hex(0x3a3a22)))
        for q in pts.dropFirst() {
            for s in [Float(-1), Float(1)] {
                let leaf = add(q, v(s * 0.07, 0.02))
                d.shape([q, add(leaf, v(s * 0.03, 0.04)), add(leaf, v(s * 0.05, -0.02)), add(q, v(s * 0.02, -0.03))], Paint(rng.pick([hex(0x2e4a24), hex(0x3e5a2a), hex(0x4a6a30)])))
            }
        }
    default:
        d.rect(v(0.3, 0), v(0.7, 0.22), 0.04, d.gradient(hex(0x8a8680), hex(0x4a4842), v(0, 0.22), v(0, 0)))
        d.rect(v(0.26, 0.2), v(0.74, 0.27), 0.02, Paint(hex(0x9a968e)))
    }
}

func paintBack(_ d: inout Drawing, _ theme: Theme, _ kind: Int, _ size: V2) {
    var rng = Random(UInt32(4800 + theme.rawValue * 17 + kind))
    let w = size.x, h = size.y
    switch theme {
    case .forest:
        let x = w / 2, r: Float = kind == 0 ? 0.42 : 0.3
        let bark = kind == 0 ? hex(0x6a645c) : hex(0x4a3a2e)
        for s in [Float(-1), Float(1)] {
            d.shape([v(x + s * r, 1.2), v(x + s * (r + 0.6), 0), v(x + s * r * 0.3, 0)], d.gradient(scaled(bark, 0.9), scaled(bark, 0.5), v(0, 1.2), v(0, 0)))
        }
        d.taper(v(x, 0), v(x + 0.05, h), r * 1.1, r * 0.85, d.gradient(blend(bark, hex(0xf0a060), 0.25), scaled(bark, 0.45), v(x - r, 0), v(x + r, 0)))
        for _ in 0..<(kind == 0 ? 30 : 60) {
            let y = rng.range(0.2, h), xx = x + rng.range(-r * 0.8, r * 0.8)
            if kind == 0 {
                d.ellipse(v(xx, y), v(rng.range(0.04, 0.12), rng.range(0.01, 0.025)), 0, Paint(alpha(rng.pick([hex(0x8a847a), hex(0x3a3630)]), 0.5)))
            } else {
                d.capsule(v(xx, y), v(xx + rng.range(-0.02, 0.02), y + rng.range(0.2, 0.5)), 0.012, Paint(alpha(hex(0x1e1610), 0.6)))
            }
        }
        d.taper(v(x - r * 0.7, 0.3), v(x - r * 0.6, h), 0.05, 0.04, Paint(alpha(hex(0xffb070), 0.22)))
        d.soft(v(x + r * 0.4, h * 0.3), v(0.25, 1.2), 0, alpha(hex(0x4a6a2a), 0.5), layers: 4)
    case .cave:
        let x = w / 2
        if kind == 0 {
            d.shape([v(x - 0.9, 0), v(x - 0.35, h * 0.45), v(x - 0.2, h), v(x + 0.25, h), v(x + 0.4, h * 0.5), v(x + 0.95, 0)], d.gradient(hex(0xb0a48c), hex(0x5a5246), v(x - 0.5, 0), v(x + 0.6, 0)))
            for k in 0..<14 {
                let y = Float(k) / 14 * h
                d.ellipse(v(x, y), v(0.5 * (1.2 - Float(k) / 14), 0.05), 0, Paint(alpha(hex(0x4a4238), 0.3)))
            }
            for _ in 0..<6 { let xx = x + rng.range(-0.3, 0.3); d.taper(v(xx, h * rng.range(0.4, 0.9)), v(xx, h * 0.1), 0.05, 0.02, Paint(alpha(hex(0xe8dcc0), 0.2))) }
        } else {
            for k in 0..<7 {
                let a = -0.6 + Float(k) * 0.2 + rng.range(-0.05, 0.05), l = rng.range(1.0, 2.2), wd = rng.range(0.12, 0.2)
                let base = v(x + Float(k - 3) * 0.14, 0)
                let tip = add(base, mul(dir(1.5708 - a), l))
                let side = mul(dir(-a), wd)
                d.shape([sub(base, side), sub(tip, mul(side, 0.5)), add(tip, v(0, 0.12)), add(tip, mul(side, 0.5)), add(base, side)],
                        d.gradient(hex(0xe8f2f8, 0.8), hex(0x7a94a8, 0.75), tip, base))
                d.shape([base, add(tip, v(0, 0.12)), add(tip, mul(side, 0.5)), add(base, side)], Paint(alpha(hex(0x3a5068), 0.35)))
                d.path([sub(base, mul(side, 0.3)), add(tip, v(0, 0.1))], 0.012, Paint(alpha(white, 0.7)))
            }
        }
    case .stream:
        if kind == 0 {
            for _ in 0..<5 { pebble(&d, v(w / 2 + rng.range(-0.8, 0.8), rng.range(0.3, 1.0)), v(rng.range(0.4, 0.8), rng.range(0.3, 0.6)), rng.range(-0.3, 0.3), hex(0x8a8a82), &rng) }
            d.speckle(v(0.2, 0), v(w - 0.2, 1.6), 30, 0.04, alpha(hex(0xb8c08a), 0.6), 4801)
        } else {
            let x = w / 2
            d.taper(v(x, 0), v(x + 0.08, h), 0.2, 0.14, d.gradient(hex(0xf0ece4), hex(0xa8a49c), v(x - 0.2, 0), v(x + 0.2, 0)))
            for _ in 0..<26 {
                let y = rng.range(0.3, h)
                d.capsule(v(x + rng.range(-0.18, 0.0), y), v(x + rng.range(0.02, 0.18), y + rng.range(-0.02, 0.02)), rng.range(0.012, 0.025), Paint(alpha(hex(0x2a2826), 0.8)))
            }
        }
    case .ruin:
        let x = w / 2
        if kind == 0 {
            d.rect(v(x - 0.4, 0), v(x + 0.4, h * 0.8), 0.02, d.gradient(hex(0x8a8a90), hex(0x4a4a52), v(x - 0.4, 0), v(x + 0.4, 0)))
            for k in 0..<7 { d.rect(v(x - 0.34 + Float(k) * 0.1, 0.4), v(x - 0.3 + Float(k) * 0.1, h * 0.78), 0.02, Paint(alpha(black, 0.18))) }
            d.rect(v(x - 0.55, 0), v(x + 0.55, 0.4), 0.02, Paint(hex(0x6a6a72)))
            d.shape([v(x - 0.5, h * 0.8), v(x + 0.5, h * 0.8), v(x + 0.3, h * 0.86), v(x - 0.1, h * 0.95), v(x - 0.45, h * 0.84)], Paint(hex(0x7a7a82)))
            paintIvy(&d, v(x - 0.3, h * 0.82), 2.6, &rng)
        } else {
            d.rect(v(0.2, 0), v(w - 0.2, h * 0.7), 0.0, d.gradient(hex(0x6a6a72), hex(0x34343c), v(0, h), v(0, 0)))
            d.rect(v(x - 0.5, h * 0.25), v(x + 0.5, h * 0.55), 0.0, Paint(hex(0x10141e)))
            d.circle(v(x, h * 0.55), 0.5, Paint(hex(0x10141e)))
            for row in 0..<Int(h * 0.7 / 0.4) {
                d.rect(v(0.2, Float(row) * 0.4), v(w - 0.2, Float(row) * 0.4 + 0.03), 0, Paint(alpha(black, 0.3)))
            }
            d.shape([v(0.2, h * 0.7), v(0.8, h * 0.82), v(1.4, h * 0.72), v(w - 0.2, h * 0.76), v(w - 0.2, h * 0.7)], Paint(hex(0x5a5a62)))
            paintIvy(&d, v(0.6, h * 0.72), 3.0, &rng)
        }
    }
}

func paintIvy(_ d: inout Drawing, _ start: V2, _ length: Float, _ rng: inout Random) {
    var p = start
    var pts = [p]
    for _ in 0..<Int(length / 0.12) {
        p = add(p, v(rng.range(-0.06, 0.06), -0.12))
        pts.append(p)
    }
    d.path(pts, 0.012, Paint(hex(0x2a2a1a)))
    for q in pts {
        for s in [Float(-1), Float(1)] where rng.chance(0.7) {
            let c = add(q, v(s * rng.range(0.04, 0.1), rng.range(-0.04, 0.04)))
            d.shape([q, add(c, v(s * 0.05, 0.05)), add(c, v(s * 0.08, -0.02)), add(c, v(0, -0.05))], Paint(rng.pick([hex(0x24381e), hex(0x30482a), hex(0x3a5430)])))
        }
    }
}

func paintGoal(_ d: inout Drawing, _ theme: Theme) {
    var rng = Random(UInt32(4900 + theme.rawValue))
    switch theme {
    case .forest:
        for (x, w, h) in [(Float(0.5), Float(0.42), Float(2.6)), (Float(2.45), Float(0.4), Float(2.4))] {
            d.shape([v(x - w, 0), v(x - w * 0.8, h * 0.9), v(x - w * 0.2, h), v(x + w * 0.7, h * 0.94), v(x + w, 0)], d.gradient(hex(0x9a968a), hex(0x4a4840), v(x - w, 0), v(x + w, 0)))
            d.speckle(v(x - w, 0), v(x + w, h), 90, 0.03, alpha(hex(0xb8c090), 0.6), UInt32(4901 + Int(x)))
            d.soft(v(x - w * 0.3, h * 0.6), v(w * 0.5, h * 0.3), 0, alpha(hex(0x4e6a2a), 0.6), layers: 3)
        }
        d.shape([v(-0.1, 2.3), v(3.1, 2.4), v(3.0, 2.85), v(1.6, 3.05), v(-0.05, 2.8)], d.gradient(hex(0xa8a294), hex(0x5a564c), v(0, 3.0), v(0, 2.3)))
        d.speckle(v(0, 2.4), v(3, 2.9), 80, 0.03, alpha(hex(0xc8c898), 0.6), 4905)
        for k in 0..<6 {
            let a = Float(k) * 1.047
            d.circle(v(1.5 + cos(a) * 0.18, 2.62 + sin(a) * 0.1), 0.02, Paint(alpha(hex(0x3a3830), 0.8)))
        }
    case .cave:
        d.shape([v(0, 0), v(0, 3.6), v(0.6, 3.9), v(2.4, 3.9), v(3, 3.6), v(3, 0), v(2.5, 0), v(2.4, 2.6), v(1.5, 3.2), v(0.6, 2.6), v(0.5, 0)],
                d.gradient(hex(0x9a907c), hex(0x3a362e), v(0, 3.9), v(0, 0)))
        d.shape([v(0.5, 0), v(0.6, 2.6), v(1.5, 3.2), v(2.4, 2.6), v(2.5, 0)], d.gradient(hex(0xf8f0d0), hex(0xb8c8d0), v(0, 3), v(0, 0)))
        d.soft(v(1.5, 1.6), v(1.0, 1.4), 0, alpha(white, 0.6), layers: 4)
        for _ in 0..<8 { let x = rng.range(0.6, 2.4); d.taper(v(x, 3.0), v(x, rng.range(2.2, 2.8)), 0.05, 0.005, Paint(hex(0x6a6254))) }
    case .stream:
        var y: Float = 0
        for k in 0..<6 {
            let w = 0.7 - Float(k) * 0.09, h = 0.32 - Float(k) * 0.02
            d.ellipse(v(1.5 + rng.range(-0.05, 0.05), y + h), v(w, h), rng.range(-0.1, 0.1), d.gradient(hex(0xb0aea4), hex(0x5a5a54), v(0, y + 2 * h), v(0, y)))
            y += h * 1.7
        }
        d.rect(v(2.3, 0), v(2.4, 2.4), 0.02, Paint(hex(0x5a4230)))
        d.shape([v(2.4, 2.2), v(2.95, 2.1), v(2.9, 1.9), v(2.4, 1.95)], Paint(hex(0x7a5a3a)))
    case .ruin:
        d.rect(v(0, 0), v(0.6, 3.2), 0.02, d.gradient(hex(0x8a8a94), hex(0x3a3a44), v(0, 0), v(0.6, 0)))
        d.rect(v(2.4, 0), v(3.0, 3.2), 0.02, d.gradient(hex(0x8a8a94), hex(0x3a3a44), v(2.4, 0), v(3.0, 0)))
        d.ring(v(1.5, 3.0), 1.2, 0.36, d.gradient(hex(0x9a9aa4), hex(0x4a4a54), v(0, 4.2), v(0, 2.8)))
        for k in 0..<9 {
            let a = Float(k) / 8 * .pi
            d.path([add(v(1.5, 3.0), mul(dir(a), 1.02)), add(v(1.5, 3.0), mul(dir(a), 1.38))], 0.012, Paint(alpha(black, 0.4)))
        }
        paintIvy(&d, v(0.2, 3.9), 2.4, &rng)
    }
}

func paintThemeArt(_ theme: Theme, paints: Bool = true) -> ThemeArt {
    var art = ThemeArt(sheet: Sheet(2048, 2048, unit: 128, paints: paints))
    for variant in 0..<4 {
        for mask in 0..<16 {
            art.tiles[variant].append(art.sheet.frame(1, 1, extrude: true, relief: 0, finish: { p, c in surface(theme, .tile, p, c, 71) }) { d in paintTile(&d, theme, mask, variant) })
        }
    }
    art.soil = (0..<4).map { kind in art.sheet.frame(2, 1.4, density: 72, finish: { p, c in surface(theme, .free, p, c, UInt32(61 + kind)) }) { d in paintSoil(&d, theme, kind) } }
    art.lip = art.sheet.frame(0.8, 1.0, density: 110) { d in paintLip(&d, theme) }
    art.plank = art.sheet.frame(1, 0.5, extrude: true, relief: 0.3, finish: { p, c in woodGrain(Field(size: v(1, 0.5), wrapX: true), p, c, 73) }) { d in paintPlank(&d, theme) }
    if theme == .stream {
        art.hazard = [art.sheet.frame(1, 1, extrude: true, relief: 0, finish: { p, c in ripples(.tile, p, c, 75) }) { d in paintHazard(&d, theme, 0) }]
        art.hazardTop = (0..<4).map { i in art.sheet.frame(1, 1, extrude: true, relief: 0, finish: { p, c in ripples(Field(size: v(1, 1), wrapX: true), v(p.x, p.y + Float(i) * 0.05), c, 75) }) { d in paintWaterTop(&d, i) } }
    } else {
        art.hazard = [art.sheet.frame(1, 1) { d in paintHazard(&d, theme, 0) }]
    }
    art.mover = art.sheet.frame(3, 0.6, relief: 0.6, finish: { p, c in woodGrain(.free, p, c, 77) }) { d in paintMover(&d, theme) }
    for kind in 0..<4 {
        let size = theme == .cave && kind == 0 ? v(1, 1) : v(1, 1)
        art.decor.append(art.sheet.frame(size.x, size.y) { d in paintDecor(&d, theme, kind) })
        art.decorSize.append(size)
    }
    let backSizes: [V2]
    switch theme {
    case .forest: backSizes = [v(2.6, 11), v(2.2, 11)]
    case .cave: backSizes = [v(2.2, 7), v(1.8, 2.6)]
    case .stream: backSizes = [v(2.4, 1.8), v(1.0, 9)]
    case .ruin: backSizes = [v(1.4, 6), v(3.0, 5)]
    }
    for (kind, size) in backSizes.enumerated() {
        art.backs.append(art.sheet.frame(size.x, size.y, density: 80, finish: { p, c in backTexture(theme, kind, p, c) }) { d in paintBack(&d, theme, kind, size) })
        art.backSize.append(size)
    }
    art.goal = art.sheet.frame(3, 4.2, density: 100, relief: 0.6, finish: { p, c in theme == .forest ? c : surface(theme, .free, p, c, 79) }) { d in paintGoal(&d, theme) }
    art.goalSize = v(3, 4.2)
    art.gate = art.sheet.frame(1, 1, extrude: true) { d in
        for i in 0..<4 {
            let x = 0.125 + Float(i) * 0.25
            d.rect(v(x - 0.04, 0), v(x + 0.04, 1), 0.01, d.gradient(hex(0x5a5a62), hex(0x24242a), v(x - 0.04, 0), v(x + 0.04, 0)))
        }
        d.rect(v(0, 0.45), v(1, 0.55), 0.01, Paint(hex(0x3a3a40)))
        d.speckle(v(0, 0), v(1, 1), 300, 0.008, alpha(hex(0x8a4a2a), 0.6), 4950)
    }
    art.block = art.sheet.frame(1, 1, relief: 0.5, finish: { p, c in weathered(.free, p, c, 81) }) { d in
        d.rect(v(0.02, 0.0), v(0.98, 0.98), 0.04, d.gradient(hex(0x9a9690), hex(0x4e4a46), v(0, 1), v(0, 0)))
        d.speckle(v(0.02, 0), v(0.98, 0.98), 400, 0.01, alpha(hex(0x3a3632), 0.6), 4951)
        d.rect(v(0.06, 0.88), v(0.94, 0.95), 0.02, Paint(alpha(white, 0.15)))
        d.path([v(0.3, 0.98), v(0.36, 0.6), v(0.28, 0.3)], 0.008, Paint(alpha(black, 0.5)))
        d.soft(v(0.7, 0.9), v(0.2, 0.08), 0, alpha(hex(0x3e5a2a), 0.7), layers: 3)
    }
    art.stalactite = art.sheet.frame(0.6, 1.2, finish: { p, c in limestone(.free, p, c, 83) }) { d in
        d.shape([v(0.04, 1.2), v(0.56, 1.2), v(0.36, 0.5), v(0.31, 0.0), v(0.26, 0.5)], d.gradient(hex(0xd8ccb0), hex(0x6a6052), v(0.1, 0), v(0.5, 0)))
        d.path([v(0.22, 1.15), v(0.29, 0.3)], 0.01, Paint(alpha(white, 0.4)))
        d.circle(v(0.31, 0.02), 0.025, Paint(alpha(hex(0xdaf0ff), 0.9)))
    }
    art.bracket = art.sheet.frame(0.6, 1.0) { d in
        d.rect(v(0.22, 0.0), v(0.38, 0.3), 0.02, Paint(hex(0x2a2a2e)))
        d.path([v(0.3, 0.15), v(0.3, 0.55)], 0.03, Paint(hex(0x3a2a20)))
        d.shape([v(0.16, 0.55), v(0.44, 0.55), v(0.38, 0.72), v(0.22, 0.72)], d.gradient(hex(0x4a3a2e), hex(0x1e1612), v(0, 0.72), v(0, 0.55)))
        d.path([v(0.18, 0.62), v(0.42, 0.62)], 0.012, Paint(hex(0x2a2a2e)))
        d.ellipse(v(0.3, 0.74), v(0.12, 0.04), 0, Paint(hex(0x1a120e)))
    }
    art.fall = art.sheet.frame(1, 1) { d in
        for k in 0..<7 {
            let x = 0.1 + Float(k) * 0.13
            d.rect(v(x - 0.05, 0), v(x + 0.05, 1), 0.02, d.gradient(alpha(white, 0.55), alpha(hex(0xa8d0e0), 0.35), v(0, 1), v(0, 0)))
        }
    }
    if art.sheet.missing > 0 { note("platformer: \(art.sheet.missing) frames did not fit the \(theme) sheet") }
    return art
}
