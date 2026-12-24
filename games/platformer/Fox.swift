import Foundation
import NumenProcedural
import NumenRender

let foxBack = hex(0x9c4216), foxSide = hex(0xd2692a), foxBright = hex(0xeb8f45), foxGlow = hex(0xf7b878)
let foxCream = hex(0xf1e3cc), foxBelly = hex(0xd9c9b4), foxStocking = hex(0x2b1a12), foxGrizzle = hex(0xbfae9c)
let foxEar = hex(0x241510), foxEye = hex(0xd99a2b), foxNose = hex(0x17100d)
let foxWidth: Float = 2.2, foxHeight: Float = 1.3, foxDensity: Float = 104

struct FoxPose {
    var hip = v(-0.33, 0.5)
    var shoulder = v(0.25, 0.52)
    var head = v(0.55, 0.7)
    var tilt: Float = 0
    var ears: Float = 0
    var tailAngle: Float = 3.3
    var tailCurl: Float = 0.12
    var tailWave: Float = 0
    var paws: [V2] = [v(-0.36, 0), v(0.22, 0), v(-0.28, 0), v(0.3, 0)]
    var lifts: [Float] = [0, 0, 0, 0]
    var eye = 0
    var mouth: Float = 0
    var breathe: Float = 0
    var flick: Float = 0
    var sitting = false
}

func blendPose(_ a: FoxPose, _ b: FoxPose, _ t: Float) -> FoxPose {
    var p = a
    p.hip = mid(a.hip, b.hip, t)
    p.shoulder = mid(a.shoulder, b.shoulder, t)
    p.head = mid(a.head, b.head, t)
    p.tilt = lerp(a.tilt, b.tilt, t)
    p.ears = lerp(a.ears, b.ears, t)
    p.tailAngle = lerp(a.tailAngle, b.tailAngle, t)
    p.tailCurl = lerp(a.tailCurl, b.tailCurl, t)
    p.tailWave = lerp(a.tailWave, b.tailWave, t)
    p.paws = (0..<4).map { mid(a.paws[$0], b.paws[$0], t) }
    p.lifts = (0..<4).map { lerp(a.lifts[$0], b.lifts[$0], t) }
    p.mouth = lerp(a.mouth, b.mouth, t)
    p.breathe = lerp(a.breathe, b.breathe, t)
    p.flick = lerp(a.flick, b.flick, t)
    p.eye = t < 0.5 ? a.eye : b.eye
    return p
}

func coat(_ d: inout Drawing, from a: V2, to b: V2, width: Float, flow: Float, count: Int, length: Float, top: [Rgba], under: [Rgba], _ seed: UInt32) {
    var rng = Random(seed)
    let axis = atan2(b.y - a.y, b.x - a.x)
    let normal = axis + 1.5708
    for k in 0..<count {
        let t = rng.next()
        let s = rng.range(-1, 1)
        let base = add(mid(a, b, t), mul(dir(normal), s * width))
        let upper = s > 0
        let lit = (s + 1) / 2
        let colours = upper ? top : under
        var colour = rng.pick(colours)
        colour = scaled(colour, 0.82 + 0.3 * lit)
        let l = length * rng.range(0.55, 1.25) * (1 - 0.35 * abs(s))
        let f = flow + s * 0.35 + rng.range(-0.18, 0.18)
        let w = (k % 5 == 0 ? 0.012 : 0.0075) * rng.range(0.8, 1.2)
        d.strand(base, add(base, mul(dir(f), l)), w, colour)
    }
}

func reach(_ root: V2, _ target: V2, _ a: Float, _ b: Float, bend: Float) -> V2 {
    let d = sub(target, root)
    let l = clamp(len(d), abs(a - b) + 0.01, a + b - 0.005)
    let cosA = clamp((a * a + l * l - b * b) / (2 * a * l), -1, 1)
    let angle = atan2(d.y, d.x) + bend * acos(cosA)
    return add(root, mul(dir(angle), a))
}

func furPatch(_ d: inout Drawing, _ centre: V2, _ radii: V2, _ angle: Float, _ flow: Float, count: Int, length: Float, width: Float,
              _ colours: [Rgba], _ seed: UInt32, bias: Float = 0) {
    var rng = Random(seed)
    for _ in 0..<count {
        let a = rng.range(0, 2 * .pi), r = rng.next().squareRoot()
        let local = v(cos(a) * radii.x * r, sin(a) * radii.y * r + bias * radii.y)
        let p = add(centre, turn(local, v(0, 0), angle))
        let l = length * rng.range(0.6, 1.2)
        let f = flow + rng.range(-0.25, 0.25)
        d.strand(p, add(p, mul(dir(f), l)), width * rng.range(0.7, 1.2), rng.pick(colours))
    }
}

func paintFoxLeg(_ d: inout Drawing, _ root: V2, _ paw: V2, lift: Float, fore: Bool, far: Bool) {
    let shade: Float = far ? 0.62 : 1
    let fur = scaled(fore ? foxSide : foxBack, shade), fur2 = scaled(foxBright, shade), sock = scaled(foxStocking, far ? 0.75 : 1)
    if fore {
        let wrist = v(paw.x - lift * 0.05, paw.y + 0.07 - lift * 0.01)
        let elbow = reach(root, wrist, 0.21, 0.21, bend: 1)
        d.taper(root, elbow, 0.085, 0.055, d.gradient(fur2, fur, v(0, root.y), v(0, elbow.y)))
        d.taper(elbow, wrist, 0.05, 0.034, d.gradient(blend(fur, sock, 0.5), sock, v(0, elbow.y), v(0, wrist.y)))
        let toe = v(wrist.x + 0.06 - lift * 0.05, paw.y + 0.025 + lift * 0.02)
        d.taper(wrist, toe, 0.034, 0.03, Paint(sock))
        d.ellipse(v(toe.x + 0.01, toe.y - 0.005), v(0.045, 0.026), -lift * 0.6, Paint(sock))
        if !far {
            d.strand(v(elbow.x - 0.02, elbow.y), v(elbow.x - 0.06, elbow.y - 0.07), 0.012, alpha(foxCream, 0.5))
            coat(&d, from: root, to: elbow, width: 0.05, flow: atan2(elbow.y - root.y, elbow.x - root.x), count: 30, length: 0.05,
                 top: [foxBright, foxGlow, foxSide], under: [foxSide, foxBack], 812)
        }
    } else {
        let hock = v(paw.x - 0.07 - lift * 0.04, paw.y + 0.15 - lift * 0.02)
        let knee = reach(root, hock, 0.23, 0.25, bend: -1)
        d.taper(root, knee, 0.13, 0.07, d.gradient(fur2, fur, v(root.x - 0.1, root.y + 0.05), v(knee.x, knee.y)))
        d.taper(knee, hock, 0.062, 0.036, d.gradient(fur, blend(fur, sock, 0.7), v(0, knee.y), v(0, hock.y)))
        let toe = v(paw.x + 0.04 - lift * 0.06, paw.y + 0.025 + lift * 0.03)
        d.taper(hock, toe, 0.036, 0.03, Paint(sock))
        d.ellipse(v(toe.x + 0.012, toe.y - 0.004), v(0.05, 0.026), -lift * 0.7, Paint(sock))
        if !far {
            furPatch(&d, mid(root, knee, 0.4), v(0.07, 0.06), 0, -1.9, count: 40, length: 0.055, width: 0.008, [foxGlow, foxBack, foxBright, foxSide], 811)
        }
    }
}

func tailPoints(_ p: FoxPose) -> [V2] {
    var points: [V2] = []
    var at = add(p.hip, v(-0.13, 0.05))
    var angle = p.tailAngle
    points.append(at)
    for i in 0..<7 {
        angle += p.tailCurl + p.tailWave * sin(Float(i) * 0.9)
        at = add(at, mul(dir(angle), 0.105))
        points.append(at)
    }
    return points
}

func paintTail(_ d: inout Drawing, _ p: FoxPose) {
    let points = tailPoints(p)
    let radii: [Float] = [0.06, 0.085, 0.11, 0.125, 0.125, 0.115, 0.095, 0.06]
    for i in 1..<points.count {
        let a = points[i - 1], b = points[i]
        let tip = i >= 6
        let c0 = tip ? foxCream : (i <= 1 ? foxBack : foxSide)
        d.taper(a, b, radii[i - 1], radii[i], d.gradient(blend(c0, foxGlow, 0.25), scaled(c0, 0.78), v(0, max(a.y, b.y) + 0.1), v(0, min(a.y, b.y) - 0.1)))
    }
    var rng = Random(4051)
    for i in 1..<points.count {
        let a = points[i - 1], b = points[i]
        let axis = atan2(b.y - a.y, b.x - a.x)
        for _ in 0..<34 {
            let t = rng.next()
            let base = mid(a, b, t)
            let side: Float = rng.chance(0.5) ? 1 : -1
            let r = radii[i] * rng.range(0.3, 0.95)
            let root = add(base, mul(dir(axis + side * 1.5708), r * 0.7))
            let out = axis + side * rng.range(0.25, 0.7)
            let tip = i >= 6 || (i == 5 && t > 0.7)
            let colour = tip ? rng.pick([foxCream, white, hex(0xe6d8c4)]) : rng.pick([foxBright, foxBack, foxGlow, foxGrizzle, hex(0x5a2a12)])
            d.strand(root, add(root, mul(dir(out), rng.range(0.05, 0.11))), rng.range(0.009, 0.016), colour)
        }
    }
    d.circle(points[points.count - 1], 0.045, Paint(foxCream))
}

func paintHead(_ d: inout Drawing, _ p: FoxPose) {
    let c = p.head, t = p.tilt
    func at(_ x: Float, _ y: Float) -> V2 { turn(v(c.x + x, c.y + y), c, t) }
    let flat = p.ears
    let farEar = [at(-0.04, 0.06), at(0.04, 0.07), at(-0.0 - flat * 0.12, 0.26 - flat * 0.1)]
    d.shape(farEar, Paint(scaled(foxEar, 0.8)))
    d.ellipse(at(-0.03, -0.0), v(0.135, 0.105), t, d.gradient(foxBright, foxSide, at(0, 0.1), at(0, -0.1)))
    d.ellipse(at(-0.06, -0.055), v(0.1, 0.07), t - 0.3, d.gradient(foxCream, hex(0xd8c4a8), at(0, -0.02), at(0, -0.12)))
    let muzzleTop = [at(0.02, 0.07), at(0.14, 0.03), at(0.235, 0.0), at(0.245, -0.025), at(0.16, -0.04), at(0.04, -0.035)]
    d.shape(muzzleTop, d.gradient(foxGlow, foxSide, at(0, 0.06), at(0, -0.03)))
    let open = p.mouth * 0.03
    let jaw = [at(0.03, -0.04), at(0.16, -0.042 - open * 0.4), at(0.22, -0.035 - open), at(0.2, -0.06 - open), at(0.08, -0.085 - open * 0.5), at(-0.02, -0.08)]
    d.shape(jaw, d.gradient(foxCream, hex(0xcdb89c), at(0, -0.04), at(0, -0.09)))
    if p.mouth > 0.2 {
        d.shape([at(0.06, -0.045), at(0.2, -0.04), at(0.18, -0.045 - open)], Paint(hex(0x5a1c1a)))
        d.ellipse(at(0.12, -0.05 - open * 0.6), v(0.035, 0.012), t, Paint(hex(0xc8606a)))
    }
    d.path([at(0.235, -0.03), at(0.14, -0.045), at(0.06, -0.04)], 0.006, Paint(alpha(foxNose, 0.8)))
    d.ellipse(at(0.24, -0.008), v(0.026, 0.02), t - 0.2, d.gradient(hex(0x3a2a24), foxNose, at(0, 0.01), at(0, -0.02)))
    d.circle(at(0.245, 0.0), 0.006, Paint(alpha(white, 0.5)))
    furPatch(&d, at(-0.05, 0.02), v(0.1, 0.07), t, 3.4 + t, count: 60, length: 0.045, width: 0.007, [foxGlow, foxBack, foxBright, foxSide], 211)
    furPatch(&d, at(0.08, 0.03), v(0.08, 0.035), t, 3.2 + t, count: 30, length: 0.035, width: 0.006, [foxGlow, foxBright, foxSide], 213)
    furPatch(&d, at(-0.08, -0.06), v(0.08, 0.04), t, 3.6 + t, count: 44, length: 0.06, width: 0.008, [foxCream, white, hex(0xd8c4a8)], 212)
    furPatch(&d, at(-0.13, -0.05), v(0.04, 0.05), t, 3.9 + t, count: 20, length: 0.07, width: 0.008, [foxCream, white], 214)
    let eye = at(0.07, 0.022)
    d.path([at(0.075, 0.005), at(0.11, -0.02), at(0.15, -0.03)], 0.008, Paint(alpha(hex(0x3a1a10), 0.7)))
    switch p.eye {
    case 1:
        d.path([at(0.045, 0.024), at(0.075, 0.02), at(0.1, 0.026)], 0.006, Paint(foxNose))
    case 2:
        d.path([at(0.045, 0.034), at(0.1, 0.02)], 0.007, Paint(foxNose))
        d.path([at(0.045, 0.01), at(0.1, 0.022)], 0.007, Paint(foxNose))
    default:
        d.ellipse(eye, v(0.031, 0.017), t - 0.25, Paint(foxNose))
        d.ellipse(eye, v(0.024, 0.013), t - 0.25, d.gradient(hex(0xf0c050), hex(0xa0601a), add(eye, v(0, 0.012)), add(eye, v(0, -0.012))))
        d.ellipse(eye, v(0.0045, 0.012), t, Paint(foxNose))
        d.circle(add(eye, v(0.008, 0.006)), 0.0045, Paint(alpha(white, 0.9)))
    }
    let flick = p.flick
    let nearEar = [at(-0.08, 0.05), at(0.02, 0.085), at(-0.05 - flat * 0.16 - flick * 0.1, 0.29 - flat * 0.13 - flick * 0.05)]
    d.shape(nearEar, d.gradient(foxSide, foxEar, at(0, 0.08), at(0, 0.22)))
    let inner = [at(-0.055, 0.07), at(0.0, 0.085), at(-0.045 - flat * 0.14 - flick * 0.09, 0.24 - flat * 0.11 - flick * 0.045)]
    d.shape(inner, d.gradient(foxCream, alpha(foxCream, 0.2), at(0, 0.07), at(0, 0.22)))
    var rng = Random(97)
    for _ in 0..<8 {
        let base = mid(inner[0], inner[1], rng.next())
        d.strand(base, add(base, v(rng.range(-0.04, 0.0), rng.range(0.05, 0.1))), 0.007, alpha(white, 0.7))
    }
    d.path([nearEar[0], nearEar[2]], 0.008, Paint(alpha(foxEar, 0.9)))
}

func paintFox(_ d: inout Drawing, _ p: FoxPose) {
    d.origin = V2(x: d.origin.x + foxWidth / 2, y: d.origin.y)
    let spine = atan2(p.shoulder.y - p.hip.y, p.shoulder.x - p.hip.x)
    paintFoxLeg(&d, add(p.hip, v(0.04, -0.02)), p.paws[0], lift: p.lifts[0], fore: false, far: true)
    paintFoxLeg(&d, add(p.shoulder, v(-0.02, -0.04)), p.paws[1], lift: p.lifts[1], fore: true, far: true)
    paintTail(&d, p)
    let waist = mid(p.hip, p.shoulder, 0.5)
    d.taper(p.hip, p.shoulder, 0.15, 0.165, d.gradient(foxSide, foxBack, v(0, waist.y - 0.12), v(0, waist.y + 0.16)))
    d.ellipse(add(p.hip, v(0.02, 0.0)), v(0.18, 0.165), spine, d.gradient(foxBright, foxBack, v(p.hip.x - 0.1, p.hip.y + 0.12), v(p.hip.x + 0.1, p.hip.y - 0.12)))
    d.ellipse(add(p.shoulder, v(0.02, -0.02)), v(0.175, 0.175 + p.breathe * 0.01), spine, d.gradient(foxBright, foxSide, v(0, p.shoulder.y + 0.15), v(0, p.shoulder.y - 0.15)))
    d.ellipse(add(waist, v(0.02, -0.09)), v(0.24, 0.07), spine, d.gradient(alpha(foxBelly, 0), foxBelly, v(0, waist.y - 0.04), v(0, waist.y - 0.14)))
    d.taper(add(p.hip, v(0.02, 0.15)), add(p.shoulder, v(-0.02, 0.165)), 0.03, 0.03, Paint(alpha(foxBack, 0.7)))
    d.taper(add(p.hip, v(0.0, 0.16)), add(p.shoulder, v(0.0, 0.18)), 0.012, 0.012, Paint(alpha(foxGlow, 0.45)))
    coat(&d, from: add(p.shoulder, v(0.1, 0.0)), to: add(p.hip, v(-0.1, 0.0)), width: 0.15, flow: spine + 3.25, count: 260, length: 0.075,
         top: [foxBright, foxBack, foxGlow, foxSide, hex(0x8a3a14)], under: [foxSide, foxBright, foxBack], 301)
    coat(&d, from: add(p.shoulder, v(0.05, 0.13)), to: add(p.hip, v(-0.05, 0.13)), width: 0.035, flow: spine + 3.2, count: 90, length: 0.07,
         top: [hex(0x6a2a10), foxBack, foxGrizzle], under: [foxBack, hex(0x7a3414)], 304)
    furPatch(&d, add(p.hip, v(-0.02, 0.05)), v(0.13, 0.1), spine, spine + 3.6, count: 70, length: 0.06, width: 0.008, [foxGrizzle, foxBack, hex(0x7a3a1a), foxBright], 302)
    furPatch(&d, add(waist, v(0.0, -0.1)), v(0.22, 0.04), spine, spine + 3.8, count: 70, length: 0.06, width: 0.008, [foxCream, foxBelly, hex(0xf8ecd8)], 303)
    coat(&d, from: add(p.shoulder, v(0.02, 0.2)), to: add(p.hip, v(0.0, 0.18)), width: 0.012, flow: spine + 3.1, count: 60, length: 0.05,
         top: [foxGlow, hex(0xffd0a0)], under: [foxBright], 305)
    paintFoxLeg(&d, add(p.hip, v(0.06, 0.0)), p.paws[2], lift: p.lifts[2], fore: false, far: false)
    paintFoxLeg(&d, add(p.shoulder, v(0.03, -0.03)), p.paws[3], lift: p.lifts[3], fore: true, far: false)
    let neckBase = add(p.shoulder, v(0.08, 0.06)), neckTop = add(p.head, v(-0.09, -0.03))
    d.taper(neckBase, neckTop, 0.13, 0.1, d.gradient(foxBright, foxSide, v(0, neckTop.y + 0.1), v(0, neckBase.y - 0.1)))
    d.ellipse(mid(neckBase, neckTop, 0.55), v(0.07, 0.12), atan2(neckTop.y - neckBase.y, neckTop.x - neckBase.x) - 1.2,
              d.gradient(foxCream, hex(0xe0d0b8), v(0, neckTop.y), v(0, neckBase.y)))
    furPatch(&d, add(mid(neckBase, neckTop, 0.6), v(0.06, -0.03)), v(0.06, 0.1), 0, -1.3, count: 64, length: 0.06, width: 0.008, [foxCream, white, hex(0xd8c8b0)], 401)
    furPatch(&d, add(mid(neckBase, neckTop, 0.4), v(-0.05, 0.05)), v(0.07, 0.07), 0, 3.6, count: 54, length: 0.06, width: 0.008, [foxBright, foxBack, foxGlow, foxSide], 402)
    paintHead(&d, p)
}

func gaitPaw(_ phase: Float, duty: Float, base: Float, amplitude: Float, lift: Float) -> (V2, Float) {
    let f = phase - floor(phase)
    if f < duty {
        return (v(base + amplitude * (1 - 2 * f / duty), 0), 0)
    }
    let s = (f - duty) / (1 - duty)
    let raise = sin(s * .pi)
    return (v(base - amplitude + 2 * amplitude * smooth(s), lift * raise * (s < 0.5 ? 1.2 : 0.9)), raise)
}

func foxIdle(_ i: Int, _ count: Int) -> FoxPose {
    var p = FoxPose()
    let a = Float(i) / Float(count) * 2 * .pi
    p.breathe = sin(a)
    p.shoulder.y += 0.006 * sin(a)
    p.head.y += 0.008 * sin(a + 0.4)
    p.tilt = 0.04 * sin(a)
    p.tailAngle = 3.55
    p.tailCurl = 0.1
    p.tailWave = 0.06 * sin(a)
    p.ears = 0
    let k = Float(i) / Float(count)
    p.flick = k > 0.55 && k < 0.7 ? sin((k - 0.55) / 0.15 * .pi) : 0
    p.eye = i == count - 3 ? 1 : (i == count - 2 ? 2 : 0)
    p.mouth = k > 0.1 && k < 0.25 ? 0.25 : 0
    p.head.x += 0.012 * sin(a * 0.5)
    return p
}

func foxGait(_ i: Int, _ count: Int, gallop: Bool) -> FoxPose {
    var p = FoxPose()
    let t = Float(i) / Float(count)
    let offsets: [Float] = gallop ? [0.0, 0.52, 0.1, 0.62] : [0.5, 0.0, 0.0, 0.5]
    let duty: Float = gallop ? 0.36 : 0.55
    let amplitude: Float = gallop ? 0.24 : 0.13
    let lift: Float = gallop ? 0.16 : 0.08
    let bases: [Float] = [-0.33, 0.25, -0.29, 0.29]
    let flex = gallop ? 0.07 * cos(2 * .pi * (t - 0.1)) : 0
    let bob = gallop ? 0.035 * cos(4 * .pi * (t - 0.18)) + 0.02 : 0.012 * cos(4 * .pi * t)
    p.hip = v(-0.33 - flex * 0.5, 0.5 + bob + (gallop ? 0.02 * sin(2 * .pi * t) : 0))
    p.shoulder = v(0.25 + flex * 0.5, 0.51 + bob - (gallop ? 0.025 * sin(2 * .pi * t) : 0))
    p.head = v(0.57 + flex * 0.5 + (gallop ? 0.03 : 0), 0.66 + bob * 0.4 - (gallop ? 0.03 : 0))
    p.tilt = gallop ? -0.12 : -0.03
    p.ears = gallop ? 0.35 : 0.1
    p.tailAngle = gallop ? 3.2 : 3.4
    p.tailCurl = gallop ? 0.03 : 0.08
    p.tailWave = (gallop ? 0.09 : 0.05) * sin(2 * .pi * t + 1)
    for k in 0..<4 {
        let shift: Float = k == 0 || k == 2 ? -flex * 0.5 : flex * 0.5
        let (paw, raise) = gaitPaw(t + offsets[k], duty: duty, base: bases[k] + shift, amplitude: amplitude, lift: lift)
        p.paws[k] = paw
        p.lifts[k] = raise
    }
    p.mouth = gallop ? 0.35 : 0.1
    return p
}

func foxAir(_ kind: Int) -> FoxPose {
    var p = FoxPose()
    switch kind {
    case 0:
        p.hip = v(-0.34, 0.5)
        p.shoulder = v(0.26, 0.56)
        p.head = v(0.58, 0.76)
        p.tilt = 0.1
        p.paws = [v(-0.62, 0.12), v(0.36, 0.3), v(-0.56, 0.06), v(0.42, 0.26)]
        p.lifts = [0.2, 1, 0.1, 1]
        p.ears = 0.4
        p.tailAngle = 3.0
        p.tailCurl = -0.02
    case 1:
        p.hip = v(-0.33, 0.52)
        p.shoulder = v(0.25, 0.52)
        p.head = v(0.57, 0.7)
        p.paws = [v(-0.45, 0.22), v(0.3, 0.22), v(-0.4, 0.18), v(0.36, 0.2)]
        p.lifts = [0.9, 0.9, 0.9, 0.9]
        p.ears = 0.3
        p.tailAngle = 3.25
        p.tailCurl = 0.05
    case 2:
        p.hip = v(-0.32, 0.54)
        p.shoulder = v(0.25, 0.5)
        p.head = v(0.56, 0.64)
        p.tilt = -0.15
        p.paws = [v(-0.28, 0.24), v(0.48, 0.04), v(-0.22, 0.2), v(0.54, 0.02)]
        p.lifts = [0.9, 0.1, 0.9, 0.0]
        p.ears = 0.2
        p.tailAngle = 3.55
        p.tailCurl = 0.06
    case 3:
        p.hip = v(-0.3, 0.38)
        p.shoulder = v(0.24, 0.42)
        p.head = v(0.54, 0.58)
        p.tilt = -0.05
        p.paws = [v(-0.3, 0), v(0.3, 0), v(-0.24, 0), v(0.36, 0)]
        p.ears = 0.15
        p.tailAngle = 3.5
        p.tailCurl = 0.1
    case 4:
        p.hip = v(-0.3, 0.55)
        p.shoulder = v(0.22, 0.6)
        p.head = v(0.5, 0.8)
        p.tilt = 0.35
        p.paws = [v(-0.55, 0.2), v(0.42, 0.28), v(-0.5, 0.12), v(0.5, 0.2)]
        p.lifts = [0.5, 0.8, 0.5, 0.8]
        p.ears = 1
        p.eye = 2
        p.mouth = 0.8
        p.tailAngle = 2.7
        p.tailCurl = 0.25
    default:
        p.hip = v(-0.22, 0.2)
        p.shoulder = v(0.16, 0.6)
        p.head = v(0.32, 0.92)
        p.tilt = 0.05
        p.paws = [v(-0.12, 0), v(0.2, 0), v(-0.06, 0), v(0.26, 0)]
        p.ears = 0
        p.tailAngle = 0.1
        p.tailCurl = 0.2
        p.sitting = true
    }
    return p
}

struct FoxFrames {
    var idle: [Int32] = []
    var trot: [Int32] = []
    var run: [Int32] = []
    var rise: [Int32] = []
    var apex: Int32 = 0
    var fall: [Int32] = []
    var land: [Int32] = []
    var hurt: Int32 = 0
    var sit: Int32 = 0
    var head: Int32 = 0
}

func paintFoxFrames(_ sheet: inout Sheet) -> FoxFrames {
    var f = FoxFrames()
    let density = foxDensity
    f.idle = (0..<16).map { i in sheet.frame(foxWidth, foxHeight, density: density) { d in paintFox(&d, foxIdle(i, 16)) } }
    f.trot = (0..<12).map { i in sheet.frame(foxWidth, foxHeight, density: density) { d in paintFox(&d, foxGait(i, 12, gallop: false)) } }
    f.run = (0..<16).map { i in sheet.frame(foxWidth, foxHeight, density: density) { d in paintFox(&d, foxGait(i, 16, gallop: true)) } }
    let stand = foxIdle(0, 16), crouch = foxAir(3), up = foxAir(0), top = foxAir(1), down = foxAir(2)
    let rises = [blendPose(stand, crouch, 0.7), blendPose(crouch, up, 0.7), up, blendPose(up, top, 0.5)]
    f.rise = rises.map { pose in sheet.frame(foxWidth, foxHeight, density: density) { d in paintFox(&d, pose) } }
    f.apex = sheet.frame(foxWidth, foxHeight, density: density) { d in paintFox(&d, top) }
    let falls = [blendPose(top, down, 0.5), down, blendPose(down, crouch, 0.25)]
    f.fall = falls.map { pose in sheet.frame(foxWidth, foxHeight, density: density) { d in paintFox(&d, pose) } }
    let lands = [crouch, blendPose(crouch, stand, 0.45), blendPose(crouch, stand, 0.8)]
    f.land = lands.map { pose in sheet.frame(foxWidth, foxHeight, density: density) { d in paintFox(&d, pose) } }
    f.hurt = sheet.frame(foxWidth, foxHeight, density: density) { d in paintFox(&d, foxAir(4)) }
    f.sit = sheet.frame(foxWidth, foxHeight, density: density) { d in paintSittingFox(&d) }
    f.head = sheet.frame(0.8, 0.8) { d in
        d.origin = V2(x: d.origin.x - 0.12, y: d.origin.y)
        var p = FoxPose()
        p.head = v(0.5, 0.3)
        paintHead(&d, p)
    }
    return f
}

func paintSittingFox(_ d: inout Drawing) {
    d.origin = V2(x: d.origin.x + foxWidth / 2, y: d.origin.y)
    var p = FoxPose()
    p.head = v(0.3, 0.98)
    p.tilt = 0.08
    p.hip = v(-0.2, 0.24)
    p.shoulder = v(0.1, 0.62)
    p.tailAngle = 0.15
    p.tailCurl = 0.22
    let tailBase = v(-0.36, 0.06)
    var tail: [V2] = [tailBase]
    var angle: Float = 0.05
    var at = tailBase
    for _ in 0..<7 {
        angle += 0.12
        at = add(at, mul(dir(angle), 0.1))
        tail.append(v(at.x, max(0.06, at.y * 0.35)))
    }
    paintFoxLeg(&d, v(-0.14, 0.3), v(-0.02, 0), lift: 0, fore: false, far: true)
    d.ellipse(v(-0.2, 0.22), v(0.22, 0.2), 0.4, d.gradient(foxBright, foxBack, v(-0.3, 0.4), v(-0.1, 0.05)))
    d.taper(v(-0.16, 0.24), v(0.1, 0.62), 0.19, 0.16, d.gradient(foxSide, foxBack, v(0.1, 0.4), v(-0.2, 0.4)))
    d.ellipse(v(0.14, 0.5), v(0.12, 0.19), -0.3, d.gradient(foxCream, hex(0xd8c4a8), v(0, 0.66), v(0, 0.3)))
    furPatch(&d, v(-0.06, 0.4), v(0.14, 0.2), 1.1, 4.2, count: 160, length: 0.07, width: 0.008, [foxBright, foxBack, foxGlow, foxSide], 501)
    furPatch(&d, v(0.15, 0.52), v(0.08, 0.15), -0.3, -1.6, count: 90, length: 0.06, width: 0.008, [foxCream, white, hex(0xd8c8b0)], 502)
    paintFoxLeg(&d, v(0.12, 0.52), v(0.2, 0), lift: 0, fore: true, far: true)
    paintFoxLeg(&d, v(0.16, 0.5), v(0.28, 0), lift: 0, fore: true, far: false)
    paintFoxLeg(&d, v(-0.1, 0.28), v(0.06, 0), lift: 0, fore: false, far: false)
    let radii: [Float] = [0.07, 0.09, 0.1, 0.1, 0.095, 0.085, 0.07, 0.05]
    for i in 1..<tail.count {
        let tip = i >= 6
        let c0 = tip ? foxCream : foxSide
        d.taper(tail[i - 1], tail[i], radii[i - 1], radii[i], d.gradient(blend(c0, foxGlow, 0.25), scaled(c0, 0.8), v(0, 0.2), v(0, 0)))
    }
    var rng = Random(907)
    for i in 1..<tail.count {
        for _ in 0..<10 {
            let base = mid(tail[i - 1], tail[i], rng.next())
            let colour = i >= 6 ? rng.pick([foxCream, white]) : rng.pick([foxBright, foxBack, foxGlow])
            d.strand(add(base, v(0, rng.range(-0.05, 0.05))), add(base, v(rng.range(0.03, 0.09), rng.range(-0.04, 0.06))), 0.012, colour)
        }
    }
    let neckBase = v(0.12, 0.66), neckTop = add(p.head, v(-0.06, -0.06))
    d.taper(neckBase, neckTop, 0.13, 0.1, d.gradient(foxBright, foxSide, v(0, neckTop.y + 0.1), v(0, neckBase.y - 0.1)))
    furPatch(&d, v(0.2, 0.78), v(0.06, 0.08), 0, -1.4, count: 20, length: 0.06, width: 0.01, [foxCream, white], 503)
    paintHead(&d, p)
}
