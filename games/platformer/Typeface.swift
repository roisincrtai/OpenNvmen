import Foundation
import NumenProcedural
import NumenRender

typealias Stroke = [(Float, Float)]

func arc(_ cx: Float, _ cy: Float, _ rx: Float, _ ry: Float, _ a0: Float, _ a1: Float) -> Stroke {
    let n = max(6, Int(abs(a1 - a0) / 12))
    return (0...n).map { i in
        let a = (a0 + (a1 - a0) * Float(i) / Float(n)) * .pi / 180
        return (cx + rx * cos(a), cy + ry * sin(a))
    }
}

let bowlB: Stroke = [(0.6, 6), (2.3, 6)] + arc(2.3, 4.6, 1.2, 1.4, 90, -90) + [(0.6, 3.2)]
let bowlLowB: Stroke = [(0.6, 3.2), (2.5, 3.2)] + arc(2.5, 1.6, 1.3, 1.6, 90, -90) + [(0.6, 0)]
let bowlP: Stroke = [(0.6, 6), (2.2, 6)] + arc(2.2, 4.4, 1.5, 1.6, 90, -90) + [(0.6, 2.8)]

let glyphs: [Character: [Stroke]] = [
    "0": [arc(2, 3, 1.6, 3, 90, 450)],
    "1": [[(1.1, 4.8), (2.2, 6), (2.2, 0)]],
    "2": [arc(2, 4.3, 1.6, 1.7, 160, -25) + [(0.4, 0), (3.8, 0)]],
    "3": [arc(2, 4.6, 1.4, 1.4, 150, -90), arc(2, 1.6, 1.7, 1.6, 90, -150)],
    "4": [[(3, 0), (3, 6), (0.3, 1.8), (3.9, 1.8)]],
    "5": [[(3.6, 6), (0.9, 6), (0.7, 3.3)] + arc(2, 1.9, 1.7, 1.9, 125, -150)],
    "6": [arc(2.1, 1.9, 1.6, 1.9, 180, 540), [(0.5, 1.9), (0.8, 4.2), (1.8, 5.7), (3.2, 6)]],
    "7": [[(0.4, 6), (3.8, 6), (1.6, 0)]],
    "8": [arc(2, 4.6, 1.3, 1.4, 270, 630), arc(2, 1.6, 1.7, 1.6, 90, 450)],
    "9": [arc(1.9, 4.1, 1.6, 1.9, 0, 360), [(3.5, 4.1), (3.2, 1.8), (2.2, 0.3), (0.8, 0)]],
    "A": [[(0.2, 0), (2, 6), (3.8, 0)], [(0.9, 2.2), (3.1, 2.2)]],
    "B": [[(0.6, 0), (0.6, 6)], bowlB, bowlLowB],
    "C": [arc(2.3, 3, 1.9, 3, 40, 320)],
    "D": [[(0.6, 0), (0.6, 6)], [(0.6, 6), (1.8, 6)] + arc(1.8, 3, 2.0, 3, 90, -90) + [(0.6, 0)]],
    "E": [[(3.6, 6), (0.6, 6), (0.6, 0), (3.6, 0)], [(0.6, 3.1), (2.8, 3.1)]],
    "F": [[(3.6, 6), (0.6, 6), (0.6, 0)], [(0.6, 3.1), (2.8, 3.1)]],
    "G": [arc(2.2, 3, 1.9, 3, 40, 330) + [(3.9, 2.8), (2.6, 2.8)]],
    "H": [[(0.6, 0), (0.6, 6)], [(3.4, 0), (3.4, 6)], [(0.6, 3.1), (3.4, 3.1)]],
    "I": [[(2, 0), (2, 6)]],
    "J": [[(3.2, 6), (3.2, 1.6)] + arc(1.9, 1.6, 1.3, 1.6, 0, -180)],
    "K": [[(0.6, 0), (0.6, 6)], [(3.6, 6), (0.6, 2.4)], [(1.6, 3.4), (3.8, 0)]],
    "L": [[(0.6, 6), (0.6, 0), (3.6, 0)]],
    "M": [[(0.4, 0), (0.7, 6), (2, 1.4), (3.3, 6), (3.6, 0)]],
    "N": [[(0.6, 0), (0.6, 6), (3.4, 0), (3.4, 6)]],
    "O": [arc(2, 3, 1.9, 3, 90, 450)],
    "P": [[(0.6, 0), (0.6, 6)], bowlP],
    "Q": [arc(2, 3, 1.9, 3, 90, 450), [(2.4, 1.4), (3.9, -0.4)]],
    "R": [[(0.6, 0), (0.6, 6)], bowlP, [(1.8, 2.8), (3.7, 0)]],
    "S": [arc(2, 4.5, 1.5, 1.5, 25, 270), arc(2, 1.5, 1.6, 1.5, 90, -155)],
    "T": [[(0.2, 6), (3.8, 6)], [(2, 6), (2, 0)]],
    "U": [[(0.6, 6), (0.6, 1.8)] + arc(2, 1.8, 1.4, 1.8, 180, 360) + [(3.4, 6)]],
    "V": [[(0.2, 6), (2, 0), (3.8, 6)]],
    "W": [[(0.1, 6), (1.0, 0), (2, 4.4), (3.0, 0), (3.9, 6)]],
    "X": [[(0.4, 6), (3.6, 0)], [(3.6, 6), (0.4, 0)]],
    "Y": [[(0.3, 6), (2, 3), (3.7, 6)], [(2, 3), (2, 0)]],
    "Z": [[(0.5, 6), (3.6, 6), (0.4, 0), (3.7, 0)]],
    "x": [[(0.8, 4), (3.2, 0)], [(3.2, 4), (0.8, 0)]],
    ",": [[(1.7, 0.7), (1.0, -0.8)]],
    "'": [[(1.7, 6), (1.3, 4.5)]],
    "-": [[(0.7, 3), (3.3, 3)]],
    "!": [[(1.7, 6), (1.6, 2)]],
    "?": [arc(2.1, 4.6, 1.5, 1.4, 160, -60) + [(2.1, 2.9), (2.1, 2)]],
    "/": [[(0.4, 0), (3.8, 6)]],
    "&": [[(4.0, 0), (1.2, 3.6), (1.0, 5.0), (2.0, 6.0), (3.0, 5.0), (2.6, 3.8), (0.6, 2.0), (0.8, 0.5), (2.2, 0.0), (3.8, 1.6)]],
]

let glyphDots: [Character: [(Float, Float)]] = [".": [(1.6, 0.4)], ":": [(1.6, 0.6), (1.6, 3.8)], "!": [(1.6, 0.4)], "?": [(2.1, 0.4)], ",": [(1.7, 0.7)]]

func penWidth(_ dx: Float, _ dy: Float, _ weight: Float) -> Float {
    let a = atan2(dy, dx)
    return weight * (0.42 + 1.05 * abs(sin(a - 0.6)))
}

func inkStroke(_ d: inout Drawing, _ pts: [V2], _ weight: Float, _ grow: Float, _ paint: Paint) {
    guard pts.count > 1 else { return }
    var widths: [Float] = []
    for i in pts.indices {
        let a = pts[max(i - 1, 0)], b = pts[min(i + 1, pts.count - 1)]
        widths.append(penWidth(b.x - a.x, b.y - a.y, weight) + grow)
    }
    for i in 0..<(pts.count - 1) { d.taper(pts[i], pts[i + 1], widths[i], widths[i + 1], paint) }
}

func serifs(_ s: Stroke, _ u: Float) -> [(V2, Float)] {
    var out: [(V2, Float)] = []
    guard s.count > 1 else { return out }
    for (end, next) in [(s[0], s[1]), (s[s.count - 1], s[s.count - 2])] {
        let dx = next.0 - end.0, dy = next.1 - end.1
        guard abs(dy) > abs(dx) * 1.4, end.1 < 0.35 || end.1 > 5.65 else { continue }
        out.append((v(end.0, end.1), dy > 0 ? 1 : -1))
    }
    return out
}

func paintLetter(_ d: inout Drawing, _ c: Character, _ fillPaint: Paint, _ outline: Rgba, at origin: V2, height: Float, weight: Float) {
    let u = height / 6
    var rng = Random(UInt32(c.unicodeScalars.first?.value ?? 7) &* 131 &+ 17)
    let strokes = glyphs[c] ?? []
    let shaky: [[V2]] = strokes.map { s in s.map { p in v(origin.x + (p.0 + rng.range(-0.04, 0.04)) * u, origin.y + (p.1 + rng.range(-0.04, 0.04)) * u) } }
    let outer = Paint(outline)
    for (pass, paint) in [(weight * 0.55, outer), (0, fillPaint)] {
        for s in shaky { inkStroke(&d, s, weight, pass, paint) }
        for s in strokes {
            for (p, side) in serifs(s, u) {
                let at = v(origin.x + p.x * u, origin.y + (p.y + side * 0.05) * u)
                let r = weight * 0.32 + pass
                d.taper(at, v(at.x - 0.5 * u, at.y), r, weight * 0.1 + pass, paint)
                d.taper(at, v(at.x + 0.5 * u, at.y), r, weight * 0.1 + pass, paint)
                d.taper(at, v(at.x, at.y + side * 0.7 * u), weight * 0.5 + pass, weight * 0.3 + pass, paint)
            }
        }
        for p in glyphDots[c] ?? [] { d.ellipse(v(origin.x + p.0 * u, origin.y + p.1 * u), v(weight * 1.25 + pass, weight * 1.05 + pass), 0.6, paint) }
    }
}
