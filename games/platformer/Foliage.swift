import Foundation
import NumenProcedural
import NumenRender

struct LeafColours {
    var dark: Rgba
    var mid: Rgba
    var lit: Rgba
    var glow: Rgba
    var bark: Rgba
}

func beechLeaf(_ d: inout Drawing, _ at: V2, _ length: Float, _ angle: Float, tilt: Float, curl: Float, _ colour: Rgba, underside: Rgba? = nil, veins: Bool = false) {
    let axis = dir(angle), side = v(-axis.y, axis.x)
    let width = length * 0.31 * tilt
    let n = 9
    var left: [V2] = [], right: [V2] = []
    for i in 0...n {
        let t = Float(i) / Float(n)
        let shape = pow(sin(.pi * pow(t, 0.75)), 0.9) * (1 - 0.2 * t)
        let wave = 1 + 0.07 * sin(t * .pi * 9)
        let base = add(at, mul(axis, t * length))
        left.append(add(base, mul(side, width * shape * wave)))
        right.append(sub(base, mul(side, width * shape * wave * (1 - curl))))
    }
    d.shape(left + right.reversed(), Paint(colour))
    if let underside, curl > 0.2 {
        let fold = (0...n).map { i -> V2 in
            let t = Float(i) / Float(n)
            let shape = pow(sin(.pi * pow(t, 0.75)), 0.9) * (1 - 0.2 * t)
            return sub(add(at, mul(axis, t * length)), mul(side, width * shape * curl * 0.7))
        }
        d.shape(fold + right.reversed(), Paint(underside))
    }
    if veins {
        let vein = alpha(scaled(colour, 0.7), 0.8)
        d.path([at, add(at, mul(axis, length * 0.96))], length * 0.018, Paint(vein))
        for k in 1...6 {
            let t = Float(k) / 7.5
            let a = add(at, mul(axis, t * length))
            let reach = width * pow(sin(.pi * pow(t, 0.75)), 0.9) * 0.85
            d.path([a, add(add(a, mul(axis, length * 0.1)), mul(side, reach))], length * 0.009, Paint(alpha(vein, 0.5)))
            d.path([a, sub(add(a, mul(axis, length * 0.1)), mul(side, reach * (1 - curl)))], length * 0.009, Paint(alpha(vein, 0.5)))
        }
    }
}

func branchSites(_ d: inout Drawing, _ from: V2, _ heading: Float, _ length: Float, _ radius: Float, _ depth: Int, _ bark: Rgba,
                 _ rng: inout Random, _ sites: inout [V2], draw: Bool) {
    var pts = [from]
    var p = from, h = heading
    for _ in 0..<4 {
        h += rng.range(-0.18, 0.18)
        p = add(p, mul(dir(h), length / 4))
        pts.append(p)
    }
    if draw {
        for i in 0..<(pts.count - 1) {
            let t0 = Float(i) / 4, t1 = Float(i + 1) / 4
            d.taper(pts[i], pts[i + 1], radius * (1 - t0 * 0.6), radius * (1 - t1 * 0.6), Paint(bark))
        }
    }
    sites.append(p)
    if depth > 0 {
        let count = 2 + rng.index(2)
        for k in 0..<count {
            let at = pts[2 + rng.index(2)]
            let spread: Float = k % 2 == 0 ? 1 : -1
            branchSites(&d, at, h + spread * rng.range(0.35, 0.8), length * rng.range(0.5, 0.7), radius * 0.55, depth - 1, bark, &rng, &sites, draw: draw)
        }
    } else {
        sites.append(pts[2])
    }
}

func leafCluster(_ d: inout Drawing, _ c: V2, _ r: Float, _ crown: V2, _ crownRadius: Float, _ sun: V2, _ colours: LeafColours, _ leafSize: Float,
                 _ count: Int, _ rng: inout Random, flat: Bool) {
    let side = dir(atan2(sun.y, sun.x))
    let offset = sub(c, crown)
    let facing = clamp((offset.x * side.x + offset.y * side.y) / max(crownRadius, 0.01) * 0.5 + 0.5, 0, 1)
    let edge = clamp(len(offset) / max(crownRadius, 0.01), 0, 1)
    for pass in 0..<3 {
        let n = pass == 0 ? count / 2 : (pass == 1 ? count : count * 2 / 3)
        for _ in 0..<n {
            let a = rng.range(0, 6.2832), q = sqrt(rng.next()) * r
            var p = add(c, v(cos(a) * q, sin(a) * q * 0.8))
            let along = (p.x - c.x) * side.x + (p.y - c.y) * side.y
            if pass == 0 { p = sub(p, mul(side, r * 0.25)) }
            if pass == 2 && along < -r * 0.1 { continue }
            let s = leafSize * rng.range(0.7, 1.3)
            var colour: Rgba
            if flat {
                colour = pass == 2 ? blend(colours.mid, colours.lit, facing * 0.6) : colours.mid
            } else {
                switch pass {
                case 0: colour = colours.dark
                case 1: colour = blend(colours.dark, colours.mid, 0.4 + 0.6 * facing)
                default: colour = blend(colours.mid, colours.lit, clamp(facing * 0.8 + along / r * 0.4, 0, 1))
                }
                colour = rng.jitter(colour, 0.06)
            }
            let angle = rng.range(0, 6.2832)
            let curl: Float = rng.chance(0.25) ? rng.range(0.3, 0.7) : 0
            beechLeaf(&d, sub(p, mul(dir(angle), s)), s * 2, angle, tilt: rng.range(0.4, 1), curl: curl, colour, underside: flat ? nil : blend(colour, colours.lit, 0.35))
            if !flat && pass == 2 && edge > 0.72 && facing > 0.45 && rng.chance(0.5) {
                let a = rng.range(0, 6.2832)
                beechLeaf(&d, add(p, mul(side, s * 0.3)), s * 1.7, a, tilt: rng.range(0.5, 1), curl: 0, alpha(colours.glow, 0.55))
            }
        }
    }
}

func leafTree(_ d: inout Drawing, _ base: V2, _ height: Float, _ colours: LeafColours, _ sun: V2, _ rng: inout Random,
              trunk: Bool = true, flat: Bool = false, leafSize: Float = 0.1, density: Int = 22) {
    let lean = rng.range(-0.08, 0.08)
    let top = add(base, v(lean * height, height * 0.5))
    if trunk { d.taper(base, top, height * 0.035, height * 0.022, Paint(colours.bark)) }
    var sites: [V2] = []
    let limbs = 4 + rng.index(3)
    for k in 0..<limbs {
        let a = 1.5708 + (Float(k) / Float(max(limbs - 1, 1)) - 0.5) * 2.1 + rng.range(-0.15, 0.15)
        let from = add(base, v(lean * height * 0.9, height * rng.range(0.38, 0.5)))
        branchSites(&d, from, a, height * rng.range(0.24, 0.34), height * 0.016, 1, colours.bark, &rng, &sites, draw: trunk)
    }
    sites.append(add(top, v(0, height * 0.12)))
    var centre = v(0, 0)
    for s in sites { centre = add(centre, s) }
    centre = mul(centre, 1 / Float(max(sites.count, 1)))
    var radius: Float = 0
    for s in sites { radius = max(radius, len(sub(s, centre))) }
    for s in sites.sorted(by: { ($0.x - centre.x) * sun.x + ($0.y - centre.y) * sun.y < ($1.x - centre.x) * sun.x + ($1.y - centre.y) * sun.y }) {
        leafCluster(&d, s, height * rng.range(0.07, 0.11), centre, radius, sun, colours, leafSize, density, &rng, flat: flat)
    }
}

func fern(_ d: inout Drawing, _ base: V2, _ length: Float, _ angle: Float, _ colour: Rgba, _ rim: Rgba, _ rng: inout Random) {
    var pts: [V2] = [base]
    var p = base, h = angle
    let steps = 14
    let curl = rng.range(0.05, 0.12) * (angle > 1.5708 ? 1 : -1)
    for _ in 0..<steps {
        h += curl
        p = add(p, mul(dir(h), length / Float(steps)))
        pts.append(p)
    }
    d.path(pts, length * 0.008, Paint(colour))
    for i in 1..<pts.count {
        let t = Float(i) / Float(steps)
        let a = pts[i], heading = atan2(pts[i].y - pts[i - 1].y, pts[i].x - pts[i - 1].x)
        let leaflet = length * 0.16 * (1 - t * 0.85) * (t < 0.12 ? t / 0.12 : 1)
        for s in [Float(1), Float(-1)] {
            let tip = add(a, mul(dir(heading + s * 1.15), leaflet))
            d.taper(a, tip, length * 0.014 * (1 - t * 0.6), length * 0.003, Paint(rng.jitter(colour, 0.05)))
            if s > 0 { d.taper(add(a, v(0, length * 0.004)), add(tip, v(0, length * 0.004)), length * 0.006, length * 0.002, Paint(alpha(rim, 0.5 * (1 - t)))) }
        }
    }
}

func blade(_ d: inout Drawing, _ base: V2, _ height: Float, _ lean: Float, _ width: Float, _ colour: Rgba, _ rim: Rgba?) {
    let mid = v(base.x + lean * 0.4, base.y + height * 0.55)
    let tip = v(base.x + lean, base.y + height)
    d.taper(base, mid, width, width * 0.6, Paint(colour))
    d.taper(mid, tip, width * 0.6, width * 0.08, Paint(colour))
    if let rim { d.taper(v(mid.x + width * 0.3, mid.y), v(tip.x + width * 0.1, tip.y), width * 0.25, 0.002, Paint(rim)) }
}

func undergrowth(_ d: inout Drawing, _ w: Float, _ h: Float, _ colour: Rgba, _ rim: Rgba, _ rng: inout Random, ferns: Int, blades: Int) {
    for _ in 0..<ferns {
        let x = rng.range(0, w), l = rng.range(1.4, 3.2)
        wrapped(w, &rng) { o, rng in
            for k in 0..<5 {
                let a = 1.5708 + (Float(k) - 2) * rng.range(0.32, 0.45)
                fern(&d, v(o + x + rng.range(-0.1, 0.1), -0.1), l * rng.range(0.75, 1.1), a, blend(colour, rim, rng.next() * 0.15), rim, &rng)
            }
        }
    }
    for _ in 0..<blades {
        let x = rng.range(0, w)
        wrapped(w, &rng) { o, rng in
            blade(&d, v(o + x, -0.1), rng.range(0.5, min(h, 2.4)), rng.range(-0.5, 0.5), rng.range(0.025, 0.05), blend(colour, rim, rng.next() * 0.2),
                  rng.chance(0.4) ? alpha(rim, 0.6) : nil)
        }
    }
}

func beechSprig(_ d: inout Drawing, _ rng: inout Random) {
    let stem = [v(0.5, 0), v(0.47, 0.25), v(0.52, 0.5), v(0.5, 0.72)]
    d.path(stem, 0.012, Paint(hex(0x5a4030)))
    let greens = [hex(0x5a7a2a), hex(0x6e8e34), hex(0x88a040), hex(0x4a6a24)]
    for k in 0..<11 {
        let t = 0.18 + Float(k) / 11 * 0.8
        let side: Float = k % 2 == 0 ? 1 : -1
        let at = v(0.5 + side * 0.02, t * 0.72)
        let angle = 1.5708 - side * rng.range(0.6, 1.2)
        let colour = rng.pick(greens)
        let curl: Float = rng.chance(0.3) ? rng.range(0.3, 0.6) : 0
        beechLeaf(&d, at, rng.range(0.17, 0.26) * (1.1 - t * 0.4), angle, tilt: rng.range(0.55, 1), curl: curl, colour, underside: blend(colour, hex(0xc8d090), 0.4), veins: true)
    }
}
