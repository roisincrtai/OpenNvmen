import Foundation
import NumenProcedural
import NumenRender

let mapSize = v(16, 9)
let mapNodes: [V2] = [v(2.6, 2.0), v(6.0, 4.2), v(9.9, 3.3), v(13.0, 6.5), v(14.7, 7.9)]

func trail(_ t: Float) -> V2 {
    let segments = Float(mapNodes.count - 1)
    let u = clamp(t, 0, 1) * segments
    let i = min(Int(u), mapNodes.count - 2)
    let f = u - Float(i)
    let a = mapNodes[i], b = mapNodes[i + 1]
    let bend = v(-(b.y - a.y) * 0.25, (b.x - a.x) * 0.25)
    let s = sin(f * .pi)
    return v(a.x + (b.x - a.x) * f + bend.x * s * (i % 2 == 0 ? 1 : -1), a.y + (b.y - a.y) * f + bend.y * s * (i % 2 == 0 ? 1 : -1))
}

func river(_ y: Float) -> Float { 10.8 + 1.4 * sin(y * 0.9 + 0.5) + 0.5 * sin(y * 2.3) - (9 - y) * 0.35 }

func paintMap(_ d: inout Drawing) {
    var rng = Random(6001)
    d.rect(v(0, 0), mapSize, 0, d.gradient(hex(0x5a6a3a), hex(0x8a8a5a), v(0, 0), v(0, 9)))
    for _ in 0..<90 {
        let c = v(rng.range(0, 16), rng.range(0, 9))
        d.soft(c, v(rng.range(0.6, 1.8), rng.range(0.4, 1.0)), rng.range(0, 3), alpha(rng.pick([hex(0x4a5a30), hex(0x7a7a4a), hex(0x6a6a3a), hex(0x8a805a)]), 0.5), layers: 3)
    }
    d.speckle(v(0, 0), mapSize, 600, 0.012, alpha(hex(0x3a4a24), 0.5), 6002)
    for k in 0..<5 {
        let ridgeY = 6.2 + Float(k) * 0.55
        var x: Float = 9.0 + Float(k) * 0.3
        while x < 16.2 {
            let h = rng.range(0.5, 1.1)
            let peak = v(x + rng.range(-0.1, 0.1), ridgeY + h)
            d.shape([v(x - 0.7, ridgeY - 0.2), peak, v(x + 0.7, ridgeY - 0.2)], d.gradient(hex(0x8a8478), hex(0x4a4a44), v(x - 0.4, 0), v(x + 0.5, 0)))
            d.shape([v(x - 0.7, ridgeY - 0.2), peak, v(x - 0.05, ridgeY - 0.1)], Paint(alpha(hex(0xc8c0a8), 0.5)))
            if h > 0.8 { d.shape([v(peak.x - 0.18, peak.y - 0.22), peak, v(peak.x + 0.16, peak.y - 0.25), v(peak.x, peak.y - 0.18)], Paint(hex(0xf0f0f0))) }
            x += rng.range(0.7, 1.1)
        }
    }
    for _ in 0..<520 {
        let c = v(rng.range(0.2, 7.5), rng.range(0.2, 4.2))
        if len(sub(c, v(3.0, 2.0))) > 3.4 + rng.range(-0.4, 0.4) { continue }
        let r = rng.range(0.1, 0.2)
        d.circle(add(c, v(0.04, -0.05)), r, Paint(alpha(black, 0.3)))
        d.circle(c, r, d.gradient(rng.pick([hex(0x4a6a2a), hex(0x3a5a24), hex(0x6a7a30), hex(0x8a6a2a)]), hex(0x1e3014), add(c, v(-r, r)), add(c, v(r, -r))))
    }
    for _ in 0..<180 {
        let c = v(rng.range(7.5, 15.5), rng.range(1.0, 5.6))
        if abs(c.x - river(c.y)) < 0.5 { continue }
        let r = rng.range(0.08, 0.14)
        d.circle(add(c, v(0.03, -0.04)), r, Paint(alpha(black, 0.3)))
        d.circle(c, r, d.gradient(hex(0x2e4a2a), hex(0x142414), add(c, v(-r, r)), add(c, v(r, -r))))
    }
    var bank: [V2] = []
    var y: Float = -0.2
    while y < 9.2 {
        bank.append(v(river(y), y))
        y += 0.2
    }
    d.path(bank, 0.22, Paint(hex(0x6a6a4a)))
    d.path(bank, 0.16, d.gradient(hex(0x6aa0b8), hex(0x2a5a78), v(0, 9), v(0, 0)))
    d.path(bank.map { v($0.x - 0.05, $0.y) }, 0.03, Paint(alpha(white, 0.45)))
    let fall = v(river(6.0), 6.0)
    d.soft(fall, v(0.5, 0.3), 0, alpha(white, 0.8), layers: 4)
    d.soft(v(6.0, 4.6), v(1.6, 1.0), 0, alpha(hex(0x7a6a4a), 0.8), layers: 4)
    d.ellipse(v(6.0, 4.35), v(0.32, 0.2), 0, Paint(hex(0x140e0a)))
    d.ellipse(v(5.95, 4.42), v(0.2, 0.1), 0, Paint(hex(0x2a221c)))
    d.soft(v(13.0, 6.6), v(1.2, 0.8), 0, alpha(hex(0x6a6458), 0.8), layers: 4)
    for _ in 0..<14 {
        let c = v(13.0 + rng.range(-0.6, 0.6), 6.5 + rng.range(-0.4, 0.4))
        d.rect(c, add(c, v(rng.range(0.1, 0.25), rng.range(0.1, 0.25))), 0.01, d.gradient(hex(0xb8b4a8), hex(0x5a5850), add(c, v(0, 0.25)), c))
    }
    d.ring(v(13.0, 6.5), 0.55, 0.06, Paint(alpha(hex(0x4a4840), 0.9)))
    d.soft(v(14.7, 7.9), v(0.5, 0.35), 0, alpha(hex(0x4a5a2a), 0.9), layers: 3)
    d.ellipse(v(14.7, 7.86), v(0.14, 0.08), 0, Paint(hex(0x1a120c)))
    for k in 0..<12 {
        let f = Float(k) / 12
        let a = alpha(hex(0x1a140c), 0.06)
        d.rect(v(0, 0), v(16, 0.5 * (1 - f)), 0, Paint(a))
        d.rect(v(0, 9 - 0.5 * (1 - f)), v(16, 9), 0, Paint(a))
        d.rect(v(0, 0), v(0.5 * (1 - f), 9), 0, Paint(a))
        d.rect(v(16 - 0.5 * (1 - f), 0), v(16, 9), 0, Paint(a))
    }
}

struct MapArt {
    var sheet: Sheet
    var picture: Int32 = 0
}

func paintMapArt() -> MapArt {
    var art = MapArt(sheet: Sheet(2048, 1152, unit: 120))
    art.picture = art.sheet.frame(16, 9, relief: 0, finish: { p, c in brushed(.free, p, c, 97, strength: 0.3) }) { d in paintMap(&d) }
    if art.sheet.missing > 0 { note("platformer: the map did not fit its sheet") }
    return art
}
