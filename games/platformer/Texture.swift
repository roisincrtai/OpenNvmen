import Foundation
import NumenProcedural
import NumenRender
import PlatformerPixels

func lattice(_ x: Int32, _ y: Int32, _ seed: UInt32) -> Float {
    Float(mixHash(mixHash(UInt32(bitPattern: x), UInt32(bitPattern: y)), seed) >> 8) / 16777216
}

func wrap(_ i: Int32, _ period: Int32) -> Int32 { period > 0 ? ((i % period) + period) % period : i }

func noise2(_ x: Float, _ y: Float, _ seed: UInt32, _ px: Int32 = 0, _ py: Int32 = 0) -> Float {
    let fx = floor(x), fy = floor(y)
    let ix = Int32(fx), iy = Int32(fy)
    let u = x - fx, w = y - fy
    let su = u * u * (3 - 2 * u), sw = w * w * (3 - 2 * w)
    let x0 = wrap(ix, px), x1 = wrap(ix &+ 1, px), y0 = wrap(iy, py), y1 = wrap(iy &+ 1, py)
    let a = lattice(x0, y0, seed), b = lattice(x1, y0, seed)
    let c = lattice(x0, y1, seed), d = lattice(x1, y1, seed)
    return a + (b - a) * su + (c - a) * sw + (a - b - c + d) * su * sw
}

struct Field {
    var size = v(1, 1)
    var wrapX = false
    var wrapY = false

    static let tile = Field(size: v(1, 1), wrapX: true, wrapY: true)
    static let free = Field()
    static func strip(_ size: V2) -> Field { Field(size: size, wrapX: true, wrapY: false) }

    func cycles(_ f: Float, _ length: Float, _ wraps: Bool) -> (Float, Int32) {
        guard wraps else { return (f, 0) }
        let n = max(1, (f * length).rounded())
        return (n / length, Int32(n))
    }

    func n(_ p: V2, _ fx: Float, _ fy: Float, _ seed: UInt32) -> Float {
        let (ax, px) = cycles(fx, size.x, wrapX), (ay, py) = cycles(fy, size.y, wrapY)
        return noise2(p.x * ax, p.y * ay, seed, px, py)
    }

    func f(_ p: V2, _ fx: Float, _ fy: Float, _ seed: UInt32, octaves: Int = 4) -> Float {
        var sum: Float = 0, amplitude: Float = 0.5, total: Float = 0, k: Float = 1
        for o in 0..<octaves {
            sum += n(p, fx * k, fy * k, seed &+ UInt32(o) &* 977) * amplitude
            total += amplitude
            amplitude *= 0.5
            k *= 2
        }
        return sum / total
    }
}

func ramp(_ x: Float, _ a: Float, _ b: Float) -> Float { smooth((x - a) / (b - a)) }

func mixed(_ c: Rgba, _ to: Rgba, _ t: Float) -> Rgba {
    let k = clamp(t, 0, 1)
    return Rgba(r: c.r + (to.r - c.r) * k, g: c.g + (to.g - c.g) * k, b: c.b + (to.b - c.b) * k, a: c.a)
}

func shade(_ c: Rgba, _ k: Float) -> Rgba { Rgba(r: c.r * k, g: c.g * k, b: c.b * k, a: c.a) }

extension Sheet {
    mutating func texture(_ index: Int32, _ scale: Float, _ body: (V2, Rgba) -> Rgba) {
        guard index >= 0, index != atlas.white() else { return }
        let f = platformer.frameRect(atlas, index)
        let h = Float(f.height) / scale
        for py in 0..<f.height {
            for px in 0..<f.width {
                let x = f.x + px, y = f.y + py
                let c = platformer.pixel(atlas, x, y)
                guard c.a > 0.002 else { continue }
                let p = v((Float(px) + 0.5) / scale, h - (Float(py) + 0.5) / scale)
                var out = body(p, c)
                out.a = c.a
                platformer.setPixel(&atlas, x, y, out)
            }
        }
    }
}

func brushed(_ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32, strength: Float) -> Rgba {
    let stroke = F.f(p, 0.9, 5.5, seed, octaves: 3)
    let fine = F.n(p, 7, 26, seed &+ 5)
    let k = 1 + (stroke - 0.5) * strength + (fine - 0.5) * strength * 0.35
    let warm = (F.n(p, 0.6, 1.4, seed &+ 9) - 0.5) * strength * 0.5
    return Rgba(r: c.r * k * (1 + warm), g: c.g * k, b: c.b * k * (1 - warm), a: c.a)
}

func litter(_ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32) -> Rgba {
    let green = c.g > c.r * 1.05 && c.g > c.b * 1.2
    let m = F.f(p, 5, 5, seed)
    var out = shade(c, 0.78 + 0.44 * m)
    if green {
        let blade = F.n(p, 60, 9, seed &+ 3)
        return shade(out, 0.85 + 0.3 * blade)
    }
    let leaf = F.n(v(p.x + m * 0.15, p.y), 18, 18, seed &+ 7)
    if leaf > 0.7 {
        let hue = F.n(p, 3, 3, seed &+ 11)
        let tone = hue < 0.33 ? hex(0x9a4a22) : (hue < 0.66 ? hex(0xb07a32) : hex(0x6a4a2a))
        out = mixed(out, tone, ramp(leaf, 0.7, 0.8) * 0.75)
    }
    let pebble = F.n(p, 40, 40, seed &+ 13)
    if pebble > 0.86 { out = mixed(out, hex(0x9a8c78), 0.4) }
    return out
}

func bark(_ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32) -> Rgba {
    let ridge = F.f(p, 16, 1.4, seed)
    let furrow = ramp(ridge, 0.52, 0.72)
    var out = shade(c, 1.05 - 0.5 * furrow)
    let plates = F.n(p, 9, 3, seed &+ 3)
    out = shade(out, 0.9 + 0.2 * plates)
    let moss = F.f(p, 4, 2.5, seed &+ 7)
    if moss > 0.58 { out = mixed(out, hex(0x4a6a2a), ramp(moss, 0.58, 0.72) * 0.55) }
    let lichen = F.n(p, 11, 11, seed &+ 9)
    if lichen > 0.82 { out = mixed(out, hex(0x9aa088), 0.35) }
    return out
}

func limestone(_ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32) -> Rgba {
    let warp = F.f(p, 1.6, 1.6, seed)
    let strata = sin((p.y + warp * 0.6) * 6.2832 * 3) * 0.5 + 0.5
    var out = shade(c, 0.86 + 0.18 * strata)
    let flow = F.f(p, 22, 1.1, seed &+ 3)
    out = mixed(out, hex(0xe8dcc4), ramp(flow, 0.6, 0.78) * 0.4)
    let grain = F.n(p, 50, 50, seed &+ 5)
    out = shade(out, 0.92 + 0.16 * grain)
    let pit = F.n(p, 26, 26, seed &+ 7)
    if pit > 0.84 { out = shade(out, 0.7) }
    let damp = F.f(p, 3, 3, seed &+ 9)
    return mixed(out, hex(0x5a6a6a), ramp(damp, 0.6, 0.8) * 0.25)
}

func riverRock(_ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32) -> Rgba {
    let m = F.f(p, 6, 6, seed)
    var out = shade(c, 0.8 + 0.4 * m)
    let grain = F.n(p, 60, 60, seed &+ 3)
    out = shade(out, 0.9 + 0.2 * grain)
    let lichen = F.f(p, 9, 9, seed &+ 5)
    if lichen > 0.64 { out = mixed(out, hex(0xb8b070), ramp(lichen, 0.64, 0.74) * 0.45) }
    let vein = abs(F.n(v(p.x + p.y * 0.5, p.y), 4, 1, seed &+ 7) - 0.5)
    if vein < 0.02 { out = mixed(out, hex(0xd8d4c8), 0.5) }
    return out
}

func ripples(_ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32) -> Rgba {
    let warp = F.f(p, 2.5, 2.5, seed) * 4
    let band = sin(p.y * 6.2832 * 5 + warp) * 0.5 + 0.5
    let caustic = pow(F.n(v(p.x + warp * 0.1, p.y), 9, 9, seed &+ 3), 3)
    var out = shade(c, 0.88 + 0.16 * band)
    out = mixed(out, hex(0xe8f6f8), caustic * 0.5)
    return out
}

func weathered(_ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32) -> Rgba {
    let m = F.f(p, 5, 5, seed)
    var out = shade(c, 0.8 + 0.4 * m)
    let grain = F.n(p, 55, 55, seed &+ 3)
    out = shade(out, 0.9 + 0.2 * grain)
    let pit = F.n(p, 22, 22, seed &+ 5)
    if pit > 0.8 { out = shade(out, 0.62 + (1 - pit) * 1.5) }
    let lichen = F.f(p, 7, 7, seed &+ 7)
    if lichen > 0.66 { out = mixed(out, hex(0xa8b07a), ramp(lichen, 0.66, 0.76) * 0.4) }
    let soot = F.f(p, 8, 0.8, seed &+ 9)
    return shade(out, 1 - ramp(soot, 0.6, 0.8) * 0.3)
}

func surface(_ theme: Theme, _ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32) -> Rgba {
    switch theme {
    case .forest: return litter(F, p, c, seed)
    case .cave: return limestone(F, p, c, seed)
    case .stream: return riverRock(F, p, c, seed)
    case .ruin: return weathered(F, p, c, seed)
    }
}

func woodGrain(_ F: Field, _ p: V2, _ c: Rgba, _ seed: UInt32) -> Rgba {
    let warp = F.f(p, 2, 6, seed) * 0.5
    let rings = sin((p.y + warp) * 6.2832 * 9) * 0.5 + 0.5
    var out = shade(c, 0.84 + 0.22 * rings)
    let fibre = F.n(p, 3, 60, seed &+ 3)
    out = shade(out, 0.92 + 0.14 * fibre)
    let knot = F.n(p, 3, 2, seed &+ 5)
    if knot > 0.82 { out = shade(out, 0.75) }
    return out
}

func backTexture(_ theme: Theme, _ kind: Int, _ p: V2, _ c: Rgba) -> Rgba {
    let F = Field.free
    switch (theme, kind) {
    case (.forest, _): return bark(F, p, c, UInt32(31 + kind))
    case (.cave, _): return limestone(F, p, c, UInt32(37 + kind))
    case (.stream, 0): return riverRock(F, p, c, 41)
    case (.stream, _): return bark(F, p, c, 43)
    case (.ruin, _): return weathered(F, p, c, UInt32(47 + kind))
    }
}
