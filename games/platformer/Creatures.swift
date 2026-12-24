import Foundation
import NumenProcedural
import NumenRender

enum Species: Int, CaseIterable {
    case hedgehog, toad, salamander, cricket, bat, crayfish, frog, rat

    var name: String {
        switch self {
        case .hedgehog: return "hedgehog"
        case .toad: return "toad"
        case .salamander: return "salamander"
        case .cricket: return "cave cricket"
        case .bat: return "bat"
        case .crayfish: return "crayfish"
        case .frog: return "frog"
        case .rat: return "rat"
        }
    }
}

struct CreatureFrames {
    var moves: [Int32] = []
    var down: Int32 = 0
    var size = v(1.2, 0.8)
}

let creatureSize: [Species: V2] = [.hedgehog: v(1.1, 0.7), .toad: v(1.1, 0.8), .salamander: v(1.4, 0.5), .cricket: v(1.4, 1.0),
                                   .bat: v(1.5, 0.9), .crayfish: v(1.4, 0.7), .frog: v(1.2, 0.8), .rat: v(1.5, 0.6)]

func centred(_ d: inout Drawing, _ w: Float) { d.origin = V2(x: d.origin.x + w / 2, y: d.origin.y) }

func paintHedgehog(_ d: inout Drawing, _ t: Float, curled: Bool) {
    centred(&d, 1.1)
    let spineDark = hex(0x3a2a1e), spineMid = hex(0x6a5440), tipLight = hex(0xe8dcc8)
    var rng = Random(1201)
    if curled {
        d.circle(v(0, 0.27), 0.25, d.gradient(spineMid, spineDark, v(0, 0.5), v(0, 0.02)))
        for _ in 0..<170 {
            let a = rng.range(0, 2 * .pi), r = rng.range(0.12, 0.24)
            let base = v(cos(a) * r, 0.27 + sin(a) * r)
            let out = a + rng.range(-0.5, 0.2)
            let tip = add(base, mul(dir(out), rng.range(0.07, 0.11)))
            d.strand(base, tip, 0.012, rng.pick([spineDark, spineMid, hex(0x4a3828)]))
            d.strand(mid(base, tip, 0.65), tip, 0.006, alpha(tipLight, 0.9))
        }
        d.ellipse(v(0.17, 0.12), v(0.06, 0.04), 0.4, Paint(hex(0x9a7a5e)))
        d.circle(v(0.22, 0.1), 0.018, Paint(hex(0x15100c)))
        return
    }
    let step = sin(t * 2 * .pi)
    for (k, x) in [Float(-0.14), Float(0.16)].enumerated() {
        let swing = (k == 0 ? step : -step) * 0.05
        d.capsule(v(x, 0.12), v(x + swing - 0.02, 0.02), 0.03, Paint(hex(0x2a1e16)))
    }
    d.ellipse(v(0.02, 0.1), v(0.3, 0.08), 0, Paint(hex(0x8a6c52)))
    d.ellipse(v(-0.02, 0.2), v(0.32, 0.19), 0, d.gradient(spineMid, spineDark, v(0, 0.4), v(0, 0.05)))
    for _ in 0..<190 {
        let a = rng.range(0.15, 3.05), r = rng.range(0.6, 1.0)
        let base = v(-0.02 + cos(a) * 0.3 * r, 0.16 + sin(a) * 0.18 * r)
        let out = a + 0.55 + rng.range(-0.2, 0.2)
        let tip = add(base, mul(dir(out), rng.range(0.09, 0.15)))
        d.strand(base, tip, 0.012, rng.pick([spineDark, spineMid, hex(0x4a3828), hex(0x2a1e16)]))
        d.strand(mid(base, tip, 0.6), tip, 0.006, alpha(rng.pick([tipLight, hex(0xc8b8a0)]), 0.9))
    }
    d.shape([v(0.18, 0.24), v(0.3, 0.2), v(0.44, 0.11), v(0.43, 0.08), v(0.3, 0.06), v(0.16, 0.08)], d.gradient(hex(0xb08e6e), hex(0x7a5e46), v(0, 0.22), v(0, 0.06)))
    furPatch(&d, v(0.28, 0.13), v(0.08, 0.05), -0.3, 3.4, count: 20, length: 0.04, width: 0.007, [hex(0xc8a888), hex(0x6a5038)], 1202)
    d.circle(v(0.445, 0.095), 0.022, d.gradient(hex(0x3a2e28), hex(0x0e0a08), v(0, 0.11), v(0, 0.08)))
    d.circle(v(0.45, 0.1), 0.006, Paint(alpha(white, 0.6)))
    d.circle(v(0.3, 0.17), 0.018, Paint(hex(0x0e0a08)))
    d.circle(v(0.305, 0.176), 0.005, Paint(alpha(white, 0.85)))
    d.ellipse(v(0.22, 0.23), v(0.03, 0.025), 0, Paint(hex(0x6a4e3a)))
    for (k, x) in [Float(-0.08), Float(0.24)].enumerated() {
        let swing = (k == 0 ? -step : step) * 0.05
        d.capsule(v(x, 0.1), v(x + swing + 0.02, 0.02), 0.032, Paint(hex(0x3a2a20)))
        d.ellipse(v(x + swing + 0.04, 0.018), v(0.035, 0.015), 0, Paint(hex(0x5a4030)))
    }
}

func paintToad(_ d: inout Drawing, _ pose: Int, frog: Bool) {
    centred(&d, frog ? 1.2 : 1.1)
    let skin = frog ? hex(0x5a7a3a) : hex(0x7a6440), deep = frog ? hex(0x2e4a22) : hex(0x4a3a26), belly = frog ? hex(0xd8d09a) : hex(0xc8b490)
    let lift: Float = pose == 2 ? 0.12 : (pose == 1 ? -0.04 : 0)
    let stretch: Float = pose == 2 ? 1.25 : 1
    if pose == 2 {
        d.taper(v(-0.18, 0.16 + lift), v(-0.44, 0.08 + lift), 0.07, 0.04, Paint(deep))
        d.taper(v(-0.44, 0.08 + lift), v(-0.6, 0.02 + lift), 0.04, 0.025, Paint(scaled(skin, 0.8)))
        d.ellipse(v(-0.62, 0.02 + lift), v(0.06, 0.02), -0.2, Paint(scaled(skin, 0.7)))
    } else {
        d.ellipse(v(-0.18, 0.1 + lift), v(0.14, 0.09), 0.3, d.gradient(skin, deep, v(0, 0.2), v(0, 0.02)))
        d.ellipse(v(-0.08, 0.03), v(0.12, 0.03), 0, Paint(scaled(skin, 0.7)))
    }
    let body = v(0, 0.18 + lift)
    d.ellipse(body, v(0.28 * stretch, frog ? 0.15 : 0.17), pose == 2 ? 0.15 : 0, d.gradient(blend(skin, white, 0.12), deep, v(0, body.y + 0.16), v(0, body.y - 0.12)))
    d.ellipse(v(0.04, body.y - 0.08), v(0.22, 0.06), 0, d.gradient(alpha(belly, 0), belly, v(0, body.y - 0.03), v(0, body.y - 0.13)))
    var rng = Random(frog ? 1301 : 1302)
    let count = frog ? 14 : 60
    for _ in 0..<count {
        let p = v(rng.range(-0.24, 0.2) * stretch, body.y + rng.range(-0.02, 0.14))
        let r = frog ? rng.range(0.02, 0.045) : rng.range(0.01, 0.028)
        d.circle(p, r, Paint(alpha(frog ? hex(0x22381a) : scaled(deep, 0.8), frog ? 0.7 : 0.8)))
        if !frog { d.circle(add(p, v(-r * 0.3, r * 0.3)), r * 0.45, Paint(alpha(hex(0xd8c090), 0.45))) }
    }
    if frog { d.path([v(-0.22, body.y + 0.08), v(0.0, body.y + 0.12), v(0.2, body.y + 0.1)], 0.01, Paint(alpha(hex(0xc8d890), 0.6))) }
    d.ellipse(v(0.24 * stretch, body.y + 0.02), v(0.1, 0.08), 0, d.gradient(skin, deep, v(0, body.y + 0.1), v(0, body.y - 0.06)))
    d.path([v(0.15, body.y - 0.02), v(0.26, body.y - 0.03), v(0.33 * stretch, body.y - 0.01)], 0.007, Paint(alpha(hex(0x1a120a), 0.8)))
    if !frog { d.ellipse(v(0.06, body.y + 0.1), v(0.08, 0.035), 0.1, Paint(alpha(hex(0x9a8050), 0.8))) }
    let eye = v(0.2 * stretch, body.y + 0.1)
    d.circle(eye, 0.045, d.gradient(blend(skin, white, 0.2), deep, add(eye, v(0, 0.04)), add(eye, v(0, -0.04))))
    d.circle(add(eye, v(0.01, 0.005)), 0.03, d.gradient(hex(0xe8c050), hex(0x9a6a1a), add(eye, v(0, 0.03)), add(eye, v(0, -0.02))))
    d.ellipse(add(eye, v(0.01, 0.005)), v(0.022, 0.009), 0, Paint(hex(0x0a0806)))
    d.circle(add(eye, v(0.0, 0.02)), 0.007, Paint(alpha(white, 0.9)))
    if pose == 2 {
        d.taper(v(0.18, body.y - 0.06), v(0.34, body.y - 0.16), 0.03, 0.02, Paint(skin))
        d.ellipse(v(0.37, body.y - 0.17), v(0.04, 0.015), -0.4, Paint(scaled(skin, 0.8)))
    } else {
        d.taper(v(0.16, body.y - 0.06), v(0.2, 0.02), 0.032, 0.022, Paint(skin))
        d.ellipse(v(0.23, 0.015), v(0.045, 0.015), 0, Paint(scaled(skin, 0.8)))
    }
}

func paintSalamander(_ d: inout Drawing, _ t: Float) {
    centred(&d, 1.4)
    let skin = hex(0xe8c8bc), deep = hex(0xb88a80), gill = hex(0xd8606a)
    let wave = sin(t * 2 * .pi)
    var spine: [V2] = []
    for i in 0..<12 {
        let x = 0.5 - Float(i) * 0.085
        spine.append(v(x, 0.11 + 0.015 * sin(Float(i) * 0.8 + t * 2 * .pi)))
    }
    let radii: [Float] = [0.035, 0.055, 0.06, 0.06, 0.058, 0.055, 0.05, 0.042, 0.034, 0.026, 0.018, 0.008]
    for (k, x) in [Float(0.3), Float(-0.12)].enumerated() {
        let s = (k == 0 ? wave : -wave) * 0.04
        d.path([v(x, 0.09), v(x + 0.05 + s, 0.05), v(x + 0.07 + s, 0.0)], 0.014, Paint(scaled(deep, 0.85)))
    }
    for i in 1..<spine.count {
        d.taper(spine[i - 1], spine[i], radii[i - 1], radii[i], d.gradient(blend(skin, white, 0.25), deep, v(0, 0.17), v(0, 0.05)))
    }
    d.shape([spine[6], spine[11], add(spine[11], v(0, 0.03)), add(spine[6], v(0, 0.07))], Paint(alpha(skin, 0.6)))
    var rng = Random(1401)
    for _ in 0..<30 {
        let p = mid(spine[1], spine[9], rng.next())
        d.circle(add(p, v(0, rng.range(-0.02, 0.04))), rng.range(0.004, 0.01), Paint(alpha(hex(0xa06a60), 0.5)))
    }
    for k in 0..<3 {
        let base = add(spine[1], v(-0.02 * Float(k), 0.03))
        for j in 0..<4 {
            let a = 1.8 + Float(k) * 0.35 + Float(j) * 0.08
            d.strand(base, add(base, mul(dir(a + wave * 0.05), 0.06)), 0.009, alpha(gill, 0.85))
        }
    }
    d.ellipse(add(spine[0], v(0.03, 0.0)), v(0.07, 0.035), 0, d.gradient(skin, deep, v(0, 0.14), v(0, 0.08)))
    d.circle(add(spine[0], v(0.05, 0.015)), 0.006, Paint(alpha(hex(0x5a3a3a), 0.6)))
    for (k, x) in [Float(0.36), Float(-0.06)].enumerated() {
        let s = (k == 0 ? -wave : wave) * 0.04
        d.path([v(x, 0.09), v(x + 0.05 + s, 0.04), v(x + 0.08 + s, 0.0)], 0.016, Paint(skin))
        d.circle(v(x + 0.09 + s, 0.005), 0.012, Paint(deep))
    }
    d.taper(add(spine[2], v(0, 0.04)), add(spine[7], v(0, 0.04)), 0.008, 0.004, Paint(alpha(white, 0.45)))
}

func paintCricket(_ d: inout Drawing, _ pose: Int) {
    centred(&d, 1.4)
    let shell = hex(0x7a5a3a), deep = hex(0x3a2818), band = hex(0xa88a62)
    let lift: Float = pose == 2 ? 0.16 : (pose == 1 ? -0.04 : 0)
    let body = v(0, 0.3 + lift)
    if pose == 2 {
        d.taper(v(-0.12, body.y), v(-0.48, body.y + 0.06), 0.05, 0.025, Paint(shell))
        d.taper(v(-0.48, body.y + 0.06), v(-0.7, body.y - 0.12), 0.014, 0.008, Paint(deep))
    } else {
        d.taper(v(-0.12, body.y), v(-0.34, body.y + 0.28), 0.06, 0.03, d.gradient(band, shell, v(0, body.y + 0.2), v(0, body.y)))
        d.taper(v(-0.34, body.y + 0.28), v(-0.42, 0.01), 0.014, 0.008, Paint(deep))
    }
    for (k, x) in [Float(0.12), Float(0.2)].enumerated() {
        let f = Float(k)
        d.path([v(x, body.y - 0.05), v(x + 0.08, body.y - 0.16 + f * 0.02), v(x + 0.12, 0.01)], 0.008, Paint(deep))
    }
    for i in 0..<6 {
        let f = Float(i)
        let c = v(0.14 - f * 0.07, body.y + 0.02 + 0.06 * sin((f + 1) * 0.45))
        d.ellipse(c, v(0.07, 0.085 - f * 0.006), -0.2, d.gradient(band, deep, v(0, c.y + 0.08), v(0, c.y - 0.08)))
        d.path([v(c.x + 0.05, c.y + 0.06), v(c.x + 0.06, c.y - 0.06)], 0.006, Paint(alpha(deep, 0.6)))
    }
    d.ellipse(v(0.24, body.y - 0.01), v(0.07, 0.06), 0.4, d.gradient(band, shell, v(0, body.y + 0.05), v(0, body.y - 0.06)))
    d.circle(v(0.27, body.y + 0.01), 0.016, Paint(hex(0x150e08)))
    d.circle(v(0.275, body.y + 0.016), 0.005, Paint(alpha(white, 0.8)))
    var a = v(0.28, body.y + 0.04)
    var heading: Float = 1.2
    var antenna: [V2] = [a]
    for _ in 0..<14 {
        heading -= 0.12
        a = add(a, mul(dir(heading), 0.07))
        antenna.append(a)
    }
    d.path(antenna, 0.004, Paint(alpha(deep, 0.9)))
    d.path(antenna.map { v($0.x - 0.03, $0.y - 0.01) }, 0.0035, Paint(alpha(deep, 0.6)))
    if pose != 2 {
        d.taper(v(-0.14, body.y - 0.02), v(-0.04, 0.02), 0.012, 0.006, Paint(deep))
    }
    d.ellipse(v(-0.06, body.y + 0.08), v(0.05, 0.012), -0.2, Paint(alpha(white, 0.3)))
}

func paintBat(_ d: inout Drawing, _ t: Float) {
    centred(&d, 1.5)
    d.origin = V2(x: d.origin.x, y: d.origin.y - 0.45)
    let fur = hex(0x4a3428), skin = hex(0x2a1c18), membrane = hex(0x3a2420)
    let flap = sin(t * 2 * .pi)
    let shoulder = v(0.06, 0.04)
    for side in [Float(1), Float(-1)] {
        let far = side < 0
        let lift = flap * 0.35 + (far ? 0.08 : 0)
        let elbow = add(shoulder, v(-0.18, 0.12 + lift * 0.4))
        let wrist = add(elbow, v(-0.2, 0.06 + lift * 0.5))
        let fingers = [add(wrist, v(-0.3, 0.14 + lift * 0.4)), add(wrist, v(-0.36, -0.02 + lift * 0.3)), add(wrist, v(-0.28, -0.18 + lift * 0.2)), add(wrist, v(-0.12, -0.28 + lift * 0.1))]
        let tail = v(-0.2, -0.04)
        let shade: Float = far ? 0.65 : 1
        var edge = [shoulder, elbow, wrist, fingers[0]]
        for k in 1..<fingers.count {
            edge.append(mid(fingers[k - 1], fingers[k], 0.5))
            edge.append(fingers[k])
        }
        edge.append(tail)
        d.shape(edge.map { v($0.x * (far ? 0.85 : 1), $0.y) }, d.gradient(alpha(scaled(membrane, shade * 1.2), 0.9), alpha(scaled(membrane, shade), 0.95), v(0, 0.3), v(0, -0.2)))
        d.path([shoulder, elbow, wrist].map { v($0.x * (far ? 0.85 : 1), $0.y) }, 0.014, Paint(scaled(skin, shade)))
        for f in fingers { d.path([wrist, f].map { v($0.x * (far ? 0.85 : 1), $0.y) }, 0.006, Paint(scaled(skin, shade * 1.3))) }
        if !far { d.circle(wrist, 0.012, Paint(skin)) }
    }
    d.ellipse(v(-0.04, -0.0), v(0.12, 0.07), -0.2, d.gradient(hex(0x6a4c38), fur, v(0, 0.06), v(0, -0.06)))
    furPatch(&d, v(-0.04, 0.0), v(0.1, 0.05), -0.2, 3.3, count: 26, length: 0.03, width: 0.008, [hex(0x6a4c38), fur, hex(0x8a6a50)], 1501)
    d.circle(v(0.1, 0.02), 0.05, d.gradient(hex(0x6a4c38), fur, v(0, 0.06), v(0, -0.03)))
    d.shape([v(0.07, 0.05), v(0.1, 0.06), v(0.06, 0.14)], Paint(skin))
    d.shape([v(0.11, 0.055), v(0.135, 0.05), v(0.13, 0.13)], Paint(scaled(skin, 1.3)))
    d.ellipse(v(0.15, 0.01), v(0.03, 0.02), -0.3, Paint(hex(0x3a2420)))
    d.circle(v(0.12, 0.03), 0.009, Paint(hex(0x050303)))
    d.circle(v(0.123, 0.033), 0.003, Paint(alpha(white, 0.8)))
}

func paintCrayfish(_ d: inout Drawing, _ t: Float) {
    centred(&d, 1.4)
    let shell = hex(0x5a4a2e), deep = hex(0x2e2414), glint = hex(0xa89a72), claw = hex(0x6a4a2a)
    let step = sin(t * 2 * .pi)
    for k in 0..<4 {
        let f = Float(k)
        let x = 0.05 - f * 0.07
        let s = (k % 2 == 0 ? step : -step) * 0.03
        d.path([v(x, 0.1), v(x + 0.04 + s, 0.07), v(x + 0.06 + s, 0.0)], 0.008, Paint(scaled(deep, 0.9)))
    }
    var segs: [V2] = []
    for i in 0..<6 {
        let f = Float(i)
        segs.append(v(-0.18 - f * 0.07, 0.13 - f * f * 0.006))
    }
    for (i, c) in segs.enumerated().reversed() {
        let r: Float = 0.07 - Float(i) * 0.007
        d.ellipse(c, v(0.05, r), -0.1 - Float(i) * 0.12, d.gradient(glint, shell, v(0, c.y + r), v(0, c.y - r)))
        d.path([v(c.x - 0.03, c.y + r * 0.8), v(c.x - 0.04, c.y - r * 0.7)], 0.006, Paint(alpha(deep, 0.7)))
    }
    let fan = segs[5]
    d.shape([fan, add(fan, v(-0.12, 0.06)), add(fan, v(-0.15, -0.02)), add(fan, v(-0.1, -0.08))], d.gradient(glint, shell, add(fan, v(0, 0.06)), add(fan, v(0, -0.08))))
    d.ellipse(v(0.0, 0.15), v(0.2, 0.09), 0.05, d.gradient(blend(glint, white, 0.15), shell, v(0, 0.24), v(0, 0.06)))
    d.path([v(-0.12, 0.2), v(0.0, 0.23), v(0.14, 0.2)], 0.006, Paint(alpha(deep, 0.6)))
    var rng = Random(1601)
    for _ in 0..<26 { d.circle(v(rng.range(-0.16, 0.16), rng.range(0.1, 0.22)), rng.range(0.004, 0.01), Paint(alpha(deep, 0.5))) }
    d.ellipse(v(-0.04, 0.2), v(0.08, 0.02), 0.1, Paint(alpha(white, 0.25)))
    let raise = 0.03 * (step + 1)
    for (k, side) in [Float(-1), Float(1)].enumerated() {
        let shade: Float = k == 0 ? 0.7 : 1
        let elbow = v(0.24, 0.12 + raise * 0.5)
        let hand = v(0.38, 0.16 + raise + side * 0.01)
        d.taper(v(0.14, 0.12), elbow, 0.025, 0.02, Paint(scaled(claw, shade)))
        d.taper(elbow, hand, 0.022, 0.035, Paint(scaled(claw, shade)))
        d.shape([hand, add(hand, v(0.16, 0.05)), add(hand, v(0.17, 0.035)), add(hand, v(0.04, -0.005))], d.gradient(scaled(glint, shade), scaled(claw, shade), add(hand, v(0, 0.04)), hand))
        d.shape([add(hand, v(0.02, -0.01)), add(hand, v(0.15, 0.0)), add(hand, v(0.14, -0.015)), add(hand, v(0.0, -0.03))], Paint(scaled(claw, shade * 0.8)))
    }
    d.circle(v(0.19, 0.2), 0.014, Paint(hex(0x0a0806)))
    d.circle(v(0.193, 0.204), 0.004, Paint(alpha(white, 0.8)))
    d.path([v(0.2, 0.18), v(0.4, 0.3 + step * 0.01), v(0.6, 0.34)], 0.004, Paint(deep))
    d.path([v(0.2, 0.17), v(0.42, 0.24), v(0.62, 0.22 - step * 0.01)], 0.004, Paint(alpha(deep, 0.8)))
}

func paintRat(_ d: inout Drawing, _ t: Float) {
    centred(&d, 1.5)
    let fur = hex(0x6a5a4a), deep = hex(0x3a3028), light = hex(0x9a8a76), pink = hex(0xd8a09a)
    let step = sin(t * 2 * .pi)
    var tail: [V2] = []
    for i in 0..<12 {
        let f = Float(i)
        tail.append(v(-0.2 - f * 0.045, 0.12 - f * 0.006 + 0.02 * sin(f * 0.5 + t * 2 * .pi)))
    }
    for i in 1..<tail.count { d.taper(tail[i - 1], tail[i], 0.022 - Float(i) * 0.0016, 0.02 - Float(i) * 0.0016, Paint(blend(pink, deep, 0.45))) }
    for i in stride(from: 1, to: tail.count, by: 1) { d.circle(tail[i], 0.004, Paint(alpha(deep, 0.4))) }
    for (k, x) in [Float(-0.12), Float(0.12)].enumerated() {
        let s = (k == 0 ? step : -step) * 0.05
        d.path([v(x, 0.1), v(x - 0.02 + s, 0.04), v(x + 0.02 + s, 0.01)], 0.016, Paint(scaled(fur, 0.6)))
    }
    d.ellipse(v(-0.04, 0.14), v(0.2, 0.11), 0.05, d.gradient(light, deep, v(0, 0.25), v(0, 0.03)))
    furPatch(&d, v(-0.04, 0.15), v(0.18, 0.09), 0.05, 3.3, count: 70, length: 0.05, width: 0.008, [fur, deep, light, hex(0x7a6a58)], 1701)
    d.shape([v(0.1, 0.2), v(0.22, 0.17), v(0.32, 0.1), v(0.31, 0.08), v(0.2, 0.05), v(0.08, 0.06)], d.gradient(light, fur, v(0, 0.2), v(0, 0.05)))
    furPatch(&d, v(0.18, 0.12), v(0.08, 0.05), -0.3, 3.4, count: 22, length: 0.035, width: 0.007, [fur, light, deep], 1702)
    d.circle(v(0.325, 0.088), 0.014, Paint(pink))
    d.circle(v(0.2, 0.14), 0.016, Paint(hex(0x080605)))
    d.circle(v(0.205, 0.146), 0.005, Paint(alpha(white, 0.9)))
    d.ellipse(v(0.13, 0.21), v(0.04, 0.045), 0.3, d.gradient(pink, scaled(pink, 0.6), v(0, 0.25), v(0, 0.17)))
    for k in 0..<3 {
        let f = Float(k)
        d.path([v(0.3, 0.09), v(0.42, 0.11 - f * 0.03)], 0.002, Paint(alpha(hex(0xd8d0c8), 0.7)))
    }
    for (k, x) in [Float(-0.16), Float(0.16)].enumerated() {
        let s = (k == 0 ? -step : step) * 0.05
        d.path([v(x, 0.1), v(x - 0.02 + s, 0.04), v(x + 0.03 + s, 0.01)], 0.018, Paint(fur))
        d.ellipse(v(x + 0.05 + s, 0.01), v(0.03, 0.01), 0, Paint(pink))
    }
}

func paintCreatures(_ sheet: inout Sheet) -> [Species: CreatureFrames] {
    var out: [Species: CreatureFrames] = [:]
    for species in Species.allCases {
        let size = creatureSize[species] ?? v(1.2, 0.8)
        var f = CreatureFrames()
        f.size = size
        switch species {
        case .hedgehog:
            f.moves = (0..<4).map { i in sheet.frame(size.x, size.y) { d in paintHedgehog(&d, Float(i) / 4, curled: false) } }
            f.down = sheet.frame(size.x, size.y) { d in paintHedgehog(&d, 0, curled: true) }
        case .toad, .frog:
            f.moves = (0..<3).map { i in sheet.frame(size.x, size.y) { d in paintToad(&d, i, frog: species == .frog) } }
            f.down = f.moves[1]
        case .salamander:
            f.moves = (0..<4).map { i in sheet.frame(size.x, size.y) { d in paintSalamander(&d, Float(i) / 4) } }
            f.down = f.moves[0]
        case .cricket:
            f.moves = (0..<3).map { i in sheet.frame(size.x, size.y) { d in paintCricket(&d, i) } }
            f.down = f.moves[2]
        case .bat:
            f.moves = (0..<4).map { i in sheet.frame(size.x, size.y) { d in paintBat(&d, Float(i) / 4) } }
            f.down = f.moves[1]
        case .crayfish:
            f.moves = (0..<4).map { i in sheet.frame(size.x, size.y) { d in paintCrayfish(&d, Float(i) / 4) } }
            f.down = f.moves[0]
        case .rat:
            f.moves = (0..<4).map { i in sheet.frame(size.x, size.y) { d in paintRat(&d, Float(i) / 4) } }
            f.down = f.moves[0]
        }
        out[species] = f
    }
    return out
}

let boarSize = v(3.0, 1.8)

func paintBoar(_ d: inout Drawing, _ t: Float, mode: Int) {
    centred(&d, boarSize.x)
    let hair = hex(0x3a2e26), deep = hex(0x1e1712), light = hex(0x7a6858), snout = hex(0x5a4438), tusk = hex(0xe8dcc0), hoof = hex(0x16100c)
    let gallop = mode == 1
    let phase = t * 2 * .pi
    let bob: Float = gallop ? 0.05 * sin(phase * 2) : 0.015 * sin(phase * 2)
    let low: Float = mode == 3 ? -0.12 : 0
    let headDrop: Float = mode == 2 ? 0.1 : (mode == 3 ? 0.22 : (gallop ? 0.08 : 0))
    let shoulder = v(0.42, 0.78 + bob + low), hip = v(-0.62, 0.72 + bob + low)
    func leg(_ root: V2, _ phase: Float, fore: Bool, far: Bool) {
        let shade: Float = far ? 0.6 : 1
        let swing: Float = gallop ? 0.28 : 0.14
        var foot = v(root.x + swing * sin(phase), 0.02 + max(0, cos(phase)) * (gallop ? 0.16 : 0.07))
        if mode == 2 && fore && !far { foot = v(root.x + 0.2, 0.14 + 0.08 * max(0, sin(t * 4 * .pi))) }
        if mode == 3 { foot = v(root.x + (fore ? 0.18 : -0.18), 0.02) }
        let knee = reach(root, foot, 0.34, 0.36, bend: fore ? 1 : -1)
        d.taper(root, knee, fore ? 0.14 : 0.17, 0.08, Paint(scaled(hair, shade)))
        d.taper(knee, foot, 0.075, 0.05, Paint(scaled(deep, shade)))
        d.shape([add(foot, v(-0.05, 0.02)), add(foot, v(0.07, 0.02)), add(foot, v(0.08, -0.02)), add(foot, v(-0.05, -0.02))], Paint(scaled(hoof, shade)))
    }
    leg(add(hip, v(0.05, -0.1)), phase + 0.5, fore: false, far: true)
    leg(add(shoulder, v(0.0, -0.15)), phase + 2.2, fore: true, far: true)
    d.ellipse(v(-0.1, 0.78 + bob + low), v(0.72, 0.4), 0.04, d.gradient(blend(hair, light, 0.25), deep, v(0, 1.15 + low), v(0, 0.4 + low)))
    d.ellipse(add(shoulder, v(0.02, 0.08)), v(0.42, 0.42), -0.1, d.gradient(blend(hair, light, 0.3), deep, v(0, shoulder.y + 0.45), v(0, shoulder.y - 0.35)))
    d.ellipse(add(hip, v(0.06, 0.02)), v(0.36, 0.36), 0.1, d.gradient(blend(hair, light, 0.2), deep, v(0, hip.y + 0.35), v(0, hip.y - 0.3)))
    var rng = Random(1801)
    for _ in 0..<260 {
        let x = rng.range(-0.85, 0.75)
        let top = 0.78 + bob + low + 0.38 * (1 - pow(abs(x + 0.05) / 0.85, 2)) + (x > 0.1 ? 0.08 : 0)
        let y = rng.range(top - 0.55, top)
        let a: Float = 3.4 + rng.range(-0.3, 0.3) + (y > top - 0.12 ? 0.6 : 0)
        d.strand(v(x, y), add(v(x, y), mul(dir(a), rng.range(0.07, 0.15))), rng.range(0.008, 0.014), rng.pick([hair, deep, light, hex(0x5a4a3e), hex(0x2a221c)]))
    }
    for i in 0..<34 {
        let x = 0.5 - Float(i) * 0.04
        let top = 0.78 + bob + low + 0.38 * (1 - pow(abs(x + 0.05) / 0.85, 2)) + (x > 0.1 ? 0.08 : 0)
        d.strand(v(x, top - 0.04), v(x - 0.06 + rng.range(-0.02, 0.02), top + 0.08 + rng.range(0, 0.06) * (x > 0 ? 1.5 : 0.6)), 0.014, rng.pick([deep, hair, light]))
    }
    leg(add(hip, v(0.12, -0.12)), phase, fore: false, far: false)
    leg(add(shoulder, v(0.06, -0.18)), phase + 3.6, fore: true, far: false)
    let head = v(0.82, 0.74 + bob + low - headDrop)
    let tilt: Float = -0.25 - headDrop * 0.8
    func at(_ x: Float, _ y: Float) -> V2 { turn(v(head.x + x, head.y + y), head, tilt) }
    d.ellipse(head, v(0.3, 0.26), tilt, d.gradient(blend(hair, light, 0.2), deep, at(0, 0.25), at(0, -0.25)))
    d.shape([at(0.1, 0.16), at(0.5, 0.06), at(0.62, 0.04), at(0.64, -0.12), at(0.5, -0.16), at(0.12, -0.2)], d.gradient(snout, deep, at(0, 0.1), at(0, -0.18)))
    d.ellipse(at(0.64, -0.04), v(0.04, 0.09), tilt, d.gradient(hex(0x8a6a5e), hex(0x4a3630), at(0, 0.05), at(0, -0.12)))
    d.ellipse(at(0.655, -0.02), v(0.012, 0.02), tilt, Paint(hex(0x1a1010)))
    d.ellipse(at(0.655, -0.08), v(0.012, 0.02), tilt, Paint(hex(0x1a1010)))
    let tuskBase = at(0.44, -0.12)
    d.shape([tuskBase, at(0.5, -0.04), at(0.46, 0.06), at(0.42, 0.06), at(0.43, -0.03), at(0.38, -0.12)], d.gradient(tusk, hex(0xa89878), at(0, 0.06), at(0, -0.12)))
    d.path([at(0.38, -0.14), at(0.6, -0.12)], 0.012, Paint(alpha(deep, 0.8)))
    furPatch(&d, at(-0.05, 0.02), v(0.22, 0.2), tilt, 3.2 + tilt, count: 60, length: 0.08, width: 0.011, [hair, deep, light], 1802)
    let eye = at(0.16, 0.06)
    if mode == 3 {
        d.path([add(eye, v(-0.03, 0.0)), add(eye, v(0.03, 0.005))], 0.007, Paint(hex(0x0a0606)))
    } else {
        d.circle(eye, 0.026, Paint(hex(0x140c0a)))
        d.circle(eye, 0.018, Paint(mode == 1 || mode == 2 ? hex(0x7a2a1a) : hex(0x3a2418)))
        d.circle(add(eye, v(0.006, 0.008)), 0.006, Paint(alpha(white, 0.8)))
    }
    d.shape([at(-0.14, 0.18), at(-0.02, 0.22), at(-0.16, 0.42 - headDrop * 0.3)], d.gradient(hair, deep, at(0, 0.2), at(0, 0.4)))
    d.shape([at(-0.12, 0.2), at(-0.05, 0.22), at(-0.14, 0.36)], Paint(alpha(hex(0x6a5048), 0.8)))
    let tailRoot = add(hip, v(-0.34, 0.12))
    d.path([tailRoot, add(tailRoot, v(-0.08, -0.06 + 0.04 * sin(phase * 3))), add(tailRoot, v(-0.1, -0.24))], 0.018, Paint(deep))
    d.ellipse(add(tailRoot, v(-0.1, -0.26)), v(0.03, 0.06), 0.2, Paint(hair))
}

struct BoarFrames {
    var walk: [Int32] = []
    var charge: [Int32] = []
    var paw: [Int32] = []
    var dazed: Int32 = 0
}

func paintBoarFrames(_ sheet: inout Sheet) -> BoarFrames {
    var f = BoarFrames()
    f.walk = (0..<6).map { i in sheet.frame(boarSize.x, boarSize.y) { d in paintBoar(&d, Float(i) / 6, mode: 0) } }
    f.charge = (0..<6).map { i in sheet.frame(boarSize.x, boarSize.y) { d in paintBoar(&d, Float(i) / 6, mode: 1) } }
    f.paw = (0..<2).map { i in sheet.frame(boarSize.x, boarSize.y) { d in paintBoar(&d, Float(i) / 4, mode: 2) } }
    f.dazed = sheet.frame(boarSize.x, boarSize.y) { d in paintBoar(&d, 0, mode: 3) }
    return f
}
