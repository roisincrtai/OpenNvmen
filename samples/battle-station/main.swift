import Foundation
import NumenHost
import NumenNavigation
import NumenProcedural
import NumenRender
import NumenAudio
import NumenSound

typealias Vec3 = numen.Vec3

func v3(_ x: Float, _ y: Float, _ z: Float) -> Vec3 { Vec3(x: x, y: y, z: z) }
func unit(_ bits: UInt32) -> Float { numen.procedural.unit(numen.procedural.hash(bits)) }

func placed(_ position: Vec3, _ rotation: numen.Quat = numen.Quat(), _ scale: Float = 1) -> Transform {
    var t = Transform()
    t.position = position
    t.rotation = rotation
    t.scale = v3(scale, scale, scale)
    return t
}

func looked(_ kind: numen.render.LookKind, _ setup: (inout Look) -> Void) -> Material {
    var material = Material()
    material.look.kind = kind
    setup(&material.look)
    return material
}

func vertex(_ p: Vec3, _ n: Vec3, _ albedo: Vec3, _ roughness: Float, _ metalness: Float, _ mask: Float) -> numen.render.Vertex {
    var v = numen.render.Vertex()
    v.position = p
    v.normal = n
    v.albedo = albedo
    v.roughness = roughness
    v.metalness = metalness
    v.depth = mask
    return v
}

func addQuad(_ mesh: inout MeshData, _ a: Vec3, _ b: Vec3, _ c: Vec3, _ d: Vec3, _ n: Vec3, _ albedo: Vec3, _ mask: Float) {
    let i = UInt32(mesh.vertexCount())
    for p in [a, b, c, d] { mesh.add(vertex(p, n, albedo, 0.5, 0.7, mask)) }
    mesh.triangle(i, i + 1, i + 2)
    mesh.triangle(i, i + 2, i + 3)
}

func addBlock(_ mesh: inout MeshData, _ base: Vec3, _ up: Vec3, _ east: Vec3, _ size: Vec3, _ albedo: Vec3, _ mask: Float) {
    let north = numen.cross(up, east)
    let hx = east * (size.x * 0.5), hz = north * (size.z * 0.5), hy = up * size.y
    let b0 = base - hx - hz, b1 = base + hx - hz, b2 = base + hx + hz, b3 = base - hx + hz
    let t0 = b0 + hy, t1 = b1 + hy, t2 = b2 + hy, t3 = b3 + hy
    addQuad(&mesh, t0, t3, t2, t1, up, albedo, mask)
    addQuad(&mesh, b0, b1, t1, t0, north * -1, albedo, mask)
    addQuad(&mesh, b1, b2, t2, t1, east, albedo, mask)
    addQuad(&mesh, b2, b3, t3, t2, north, albedo, mask)
    addQuad(&mesh, b3, b0, t0, t3, east * -1, albedo, mask)
}

func tangentFrame(_ up: Vec3) -> (Vec3, Vec3) {
    let east = numen.normalize(numen.cross(v3(0, 1, 0), up))
    let safe = numen.length(east) > 0.01 ? east : v3(1, 0, 0)
    return (safe, numen.cross(up, safe))
}

let radius: Float = 1000
let canyonHalf: Float = 0.045
let canyonDepth: Float = 42
let ribs = 10
let ribLongitude: Float = 0.25

func surfaceRadius(_ latitude: Float) -> Float {
    let a = abs(latitude)
    if a < canyonHalf * 0.55 { return radius - canyonDepth }
    if a < canyonHalf * 0.75 { return radius - canyonDepth * 0.62 }
    if a < canyonHalf { return radius - canyonDepth * 0.3 }
    return radius
}

let grain = numen.procedural.Noise(17)

func wear(_ d: Vec3) -> Float {
    var f = numen.procedural.Fractal()
    f.octaves = 5
    f.frequency = 1.0 / 90
    let p = d * radius
    let streak = grain.fbm(numen.Vec2(x: p.x * 0.35 + p.z, y: p.y * 3), f)
    let patch = grain.fbm(numen.Vec2(x: p.x - 400, y: p.z + p.y * 0.7), f)
    return min(max(0.86 + 0.16 * patch - 0.14 * max(streak, 0), 0.55), 1.05)
}

func wallPoint(_ lat: Float, _ lon: Float, _ r: Float) -> Vec3 {
    v3(cos(lat) * cos(lon), sin(lat), cos(lat) * sin(lon)) * r
}

func wallWork() -> MeshData {
    var mesh = MeshData()
    let walls: [(Float, Float, Float)] = [(canyonHalf * 0.55, radius - canyonDepth, radius - canyonDepth * 0.62),
                                          (canyonHalf * 0.75, radius - canyonDepth * 0.62, radius - canyonDepth * 0.3),
                                          (canyonHalf, radius - canyonDepth * 0.3, radius)]
    var seed: UInt32 = 900
    for (w, (lat, low, high)) in walls.enumerated() {
        for sign: Float in [-1, 1] {
            let l = lat * sign
            let steps = 1600
            for s in 0..<steps {
                seed &+= 1
                let pick = unit(seed &* 5)
                if pick > 0.55 { continue }
                let lon = 2 * Float.pi * (Float(s) + unit(seed &* 7)) / Float(steps)
                let up = numen.normalize(wallPoint(l, lon, 1))
                let east = v3(-sin(lon), 0, cos(lon))
                let into = v3(0, -sign, 0)
                let wall = high - low
                if pick < 0.2 {
                    let y = low + wall * (0.15 + 0.6 * unit(seed &* 11))
                    let depth = 0.6 + 1.8 * unit(seed &* 13)
                    let base = wallPoint(l, lon, y) + into * (depth * 0.5)
                    addBlock(&mesh, base, up, east, v3(2 + 6 * unit(seed &* 17), 1 + 3 * unit(seed &* 19), depth), v3(0.8, 0.8, 0.83), 0.6)
                } else if w < 2 && pick < 0.28 {
                    let base = wallPoint(l * 0.92, lon, low)
                    addBlock(&mesh, base, up, east, v3(1.2, wall * (0.4 + 0.5 * unit(seed &* 29)), 1.2), v3(0.7, 0.7, 0.74), 0.6)
                }
            }
        }
    }
    for (lat, low, high) in walls {
        for sign: Float in [-1, 1] {
            let l = lat * sign
            let into = v3(0, -sign, 0)
            let runs = 600
            for (k, share) in [Float(0.18), 0.82].enumerated() {
                let y = low + (high - low) * share
                let thick: Float = k == 0 ? 0.8 : 0.5
                for s in 0..<runs {
                    let lon = 2 * Float.pi * (Float(s) + 0.5) / Float(runs)
                    let up = numen.normalize(wallPoint(l, lon, 1))
                    let east = v3(-sin(lon), 0, cos(lon))
                    let piece = 2 * Float.pi * (radius - 20) / Float(runs) * 1.02
                    addBlock(&mesh, wallPoint(l, lon, y) + into * (thick * 0.6), east, up, v3(thick, piece, thick), v3(0.5, 0.5, 0.53), 0.6)
                    if s % 6 == 0 {
                        addBlock(&mesh, wallPoint(l, lon, y) + into * (thick * 0.6), east, up, v3(thick * 1.6, 0.5, thick * 1.6), v3(0.62, 0.62, 0.65), 0.6)
                    }
                }
            }
        }
    }
    return mesh
}

func wallWindows() -> MeshData {
    var mesh = MeshData()
    let walls: [(Float, Float, Float)] = [(canyonHalf * 0.55, radius - canyonDepth, radius - canyonDepth * 0.62),
                                          (canyonHalf * 0.75, radius - canyonDepth * 0.62, radius - canyonDepth * 0.3),
                                          (canyonHalf, radius - canyonDepth * 0.3, radius)]
    var seed: UInt32 = 4000
    for (lat, low, high) in walls {
        for sign: Float in [-1, 1] {
            let l = lat * sign
            let into = v3(0, -sign, 0)
            let bays = 900
            for b in 0..<bays {
                seed &+= 1
                if unit(seed &* 3) > 0.3 { continue }
                let lon0 = 2 * Float.pi * Float(b) / Float(bays)
                let rows = 1 + Int(unit(seed &* 5) * 3)
                let columns = 3 + Int(unit(seed &* 7) * 6)
                let warm = unit(seed &* 11) > 0.25
                let wall = high - low
                for row in 0..<rows {
                    let y = low + wall * (0.25 + 0.5 * (Float(row) + 0.5) / Float(rows))
                    for c in 0..<columns {
                        seed &+= 1
                        if unit(seed &* 13) < 0.22 { continue }
                        let lon = lon0 + Float(c) * 1.6 / radius
                        let centre = wallPoint(l, lon, y) + into * 0.12
                        let up = numen.normalize(wallPoint(l, lon, 1))
                        let east = v3(-sin(lon), 0, cos(lon))
                        let hx = east * 0.55, hy = up * 0.4
                        let level = 0.7 + 0.5 * unit(seed &* 17)
                        let colour = warm ? v3(1.0, 0.8, 0.55) * level : v3(0.6, 0.8, 1.0) * level
                        addQuad(&mesh, centre - hx - hy, centre + hx - hy, centre + hx + hy, centre - hx + hy, into, colour, 1)
                    }
                }
            }
        }
    }
    return mesh
}

func hull() -> MeshData {
    var mesh = MeshData()
    var profile: [(Float, Float)] = []
    let steps = 220
    for k in 0...steps {
        let lat = -Float.pi / 2 + Float.pi * Float(k) / Float(steps)
        profile.append((lat, surfaceRadius(lat)))
    }
    for edge in [canyonHalf * 0.55, canyonHalf * 0.75, canyonHalf] {
        for sign: Float in [-1, 1] {
            profile.append((sign * edge - sign * 0.0001, surfaceRadius(sign * edge - sign * 0.0002)))
            profile.append((sign * edge + sign * 0.0001, surfaceRadius(sign * edge + sign * 0.0002)))
        }
    }
    profile.sort { $0.0 < $1.0 }
    let segments = 480
    let rows = profile.count
    for (lat, r) in profile {
        let mask: Float = abs(lat) < canyonHalf + 0.002 ? 1 : (abs(lat) < 0.2 ? 0.25 : 0.05)
        for s in 0...segments {
            let lon = 2 * Float.pi * Float(s) / Float(segments)
            let d = v3(cos(lat) * cos(lon), sin(lat), cos(lat) * sin(lon))
            let grime = wear(d)
            mesh.add(vertex(d * r, d, v3(grime, grime, grime * 1.02), 0.5, 0.7, mask))
        }
    }
    let w = UInt32(segments + 1)
    for row in 0..<UInt32(rows - 1) {
        for s in 0..<UInt32(segments) {
            let i = row * w + s
            mesh.triangle(i, i + w, i + 1)
            mesh.triangle(i + 1, i + w, i + w + 1)
        }
    }
    return mesh
}

func canyonWalls() -> MeshData {
    var mesh = MeshData()
    let segments = 480
    let edges: [(Float, Float, Float)] = [(canyonHalf * 0.55, radius - canyonDepth, radius - canyonDepth * 0.62),
                                          (canyonHalf * 0.75, radius - canyonDepth * 0.62, radius - canyonDepth * 0.3),
                                          (canyonHalf, radius - canyonDepth * 0.3, radius)]
    for (lat, low, high) in edges {
        for sign: Float in [-1, 1] {
            let l = lat * sign
            for s in 0..<segments {
                let a0 = 2 * Float.pi * Float(s) / Float(segments), a1 = 2 * Float.pi * Float(s + 1) / Float(segments)
                let d0 = v3(cos(l) * cos(a0), sin(l), cos(l) * sin(a0)), d1 = v3(cos(l) * cos(a1), sin(l), cos(l) * sin(a1))
                let outward = v3(0, -sign, 0)
                addQuad(&mesh, d0 * low, d1 * low, d1 * high, d0 * high, outward, v3(0.9, 0.9, 0.95), 1)
            }
        }
    }
    return mesh
}

func meridianRibs() -> MeshData {
    var mesh = MeshData()
    for rib in 0..<ribs {
        let base = ribLongitude + 2 * Float.pi * Float(rib) / Float(ribs)
        for side: Float in [-1, 1] {
            let lon = base + side * 0.022
            let steps = 160
            for k in 0..<steps {
                let l0 = canyonHalf + 0.01 + (Float.pi / 2 - 0.09 - canyonHalf) * Float(k) / Float(steps)
                let l1 = canyonHalf + 0.01 + (Float.pi / 2 - 0.09 - canyonHalf) * Float(k + 1) / Float(steps)
                for hemisphere: Float in [-1, 1] {
                    let a = l0 * hemisphere, b = l1 * hemisphere
                    let d0 = v3(cos(a) * cos(lon), sin(a), cos(a) * sin(lon)), d1 = v3(cos(b) * cos(lon), sin(b), cos(b) * sin(lon))
                    let mid = numen.normalize(d0 + d1)
                    let east = numen.normalize(v3(-sin(lon), 0, cos(lon)))
                    let height: Float = 26 + 6 * sin(Float(k) * 0.37)
                    let length = numen.length(d1 - d0) * radius
                    addBlock(&mesh, mid * radius, mid, east, v3(9, height, length * 1.02), v3(0.82, 0.83, 0.86), 0.4)
                }
            }
        }
    }
    return mesh
}

func greebles() -> MeshData {
    var mesh = MeshData()
    var placedCount = 0
    var seed: UInt32 = 1
    while placedCount < 5200 {
        seed &+= 1
        let u = unit(seed &* 3), w = unit(seed &* 7 &+ 1)
        var lat = asin(2 * u - 1)
        let lon = 2 * Float.pi * w
        let ribPhase = (lon - ribLongitude) / (2 * Float.pi) * Float(ribs)
        let nearRib = abs(ribPhase - ribPhase.rounded()) * 2 * Float.pi / Float(ribs)
        let inCanyon = placedCount < 1800
        if inCanyon { lat = (unit(seed &* 11) * 2 - 1) * canyonHalf * 0.5 }
        if !inCanyon && abs(lat) < canyonHalf + 0.01 { continue }
        if !inCanyon && abs(lat) > Float.pi / 2 - 0.12 { continue }
        if !inCanyon && nearRib > 0.12 && unit(seed &* 13) > 0.35 { continue }
        let d = v3(cos(lat) * cos(lon), sin(lat), cos(lat) * sin(lon))
        let (east, _) = tangentFrame(d)
        let big = unit(seed &* 17)
        let floor = surfaceRadius(lat)
        var size: Vec3
        var mask: Float = 0.2
        if inCanyon {
            let tall = 6 + 36 * big * big
            size = v3(4 + 10 * unit(seed &* 19), tall, 4 + 10 * unit(seed &* 23))
            mask = 1
        } else if nearRib < 0.04 {
            size = v3(2 + 6 * unit(seed &* 19), 2 + 10 * big * big, 2 + 8 * unit(seed &* 23))
            mask = 0.5
        } else {
            size = v3(4 + 30 * unit(seed &* 19) * big, 1 + 6 * big, 4 + 30 * unit(seed &* 23) * big)
        }
        let tone = 0.7 + 0.35 * unit(seed &* 29)
        addBlock(&mesh, d * (floor - 0.5), d, east, size, v3(tone, tone, tone * 1.03), mask)
        placedCount += 1
    }
    return mesh
}

func crown() -> MeshData {
    var mesh = MeshData()
    let pole = v3(0, 1, 0)
    numen.render.append(&mesh, numen.render.torus(150, 16, 96, 14, v3(0.75, 0.76, 0.8), 0.4), placed(pole * (radius + 4)))
    numen.render.append(&mesh, numen.render.torus(92, 9, 96, 10, v3(0.6, 0.6, 0.66), 0.4), placed(pole * (radius + 10)))
    for k in 0..<6 {
        let a = Float(k) / 6 * 2 * .pi
        let foot = v3(cos(a) * 150, radius + 6, sin(a) * 150)
        let tip = v3(cos(a) * 40, radius + 120, sin(a) * 40)
        let bend = v3(cos(a) * 70, 20, sin(a) * 70)
        var points = numen.render.Path()
        for i in 0...20 {
            let t = Float(i) / 20, s = 1 - t
            let mid = (foot + tip) * 0.5 + bend
            points.push_back(foot * (s * s) + mid * (2 * s * t) + tip * (t * t))
        }
        numen.render.append(&mesh, numen.render.tube(points, 15, 10, v3(0.7, 0.72, 0.78), 0.35), Transform())
        numen.render.append(&mesh, numen.render.box(v3(40, 18, 40), v3(0.55, 0.55, 0.6), 0.5), placed(foot))
    }
    return mesh
}

let scene = Scene()
scene.space.enabled = true
scene.space.ambient = v3(0.15, 0.155, 0.175)
scene.space.light.point = false
scene.space.light.colour = v3(1.0, 0.93, 0.84)
scene.space.light.intensity = 4.2
scene.space.light.discRadius = 0.012
scene.space.light.discBrightness = 30
scene.space.stars.density = 1.1
scene.space.stars.brightness = 1
scene.space.stars.seed = 11
scene.space.stars.band = v3(-0.4, 0.8, 0.45)
scene.space.stars.bandStrength = 0.5
scene.space.nebula.inner = v3(0.18, 0.08, 0.30)
scene.space.nebula.outer = v3(0.06, 0.10, 0.22)
scene.space.nebula.density = 0.45
scene.space.nebula.scale = 1.1
scene.space.nebula.seed = 2
scene.space.nebula.brightness = 0.12
scene.space.bloom.enabled = true
scene.space.bloom.threshold = 1.0
scene.space.bloom.strength = 0.14
scene.space.flare.strength = 0.45
scene.space.flare.threshold = 3
scene.environment.sun.azimuth = 0.7
scene.environment.sun.elevation = 0.42
scene.environment.shadows.enabled = true
scene.environment.shadows.radius = 700
scene.environment.shadows.depth = 5000
scene.environment.shadows.size = 4096
scene.environment.shadows.normalOffset = 3
scene.environment.shadows.bias = 0.0006
scene.environment.tone.exposure = 1.0

var plating = looked(.Machine) {
    $0.primary = v3(0.62, 0.63, 0.66)
    $0.secondary = v3(0.38, 0.39, 0.42)
    $0.accent = v3(0.10, 0.16, 0.20)
    $0.glow = v3(1.0, 0.82, 0.56)
    $0.emission = 0.9
    $0.scale = 0.03
    $0.seed = 3
    $0.density = 0.12
    $0.speed = 1
}
scene.add(hull(), material: plating)
scene.add(canyonWalls(), material: plating)
var ribPlating = plating
ribPlating.look.scale = 0.09
ribPlating.look.seed = 8
scene.add(meridianRibs(), material: ribPlating)
var blockPlating = plating
blockPlating.look.scale = 0.12
blockPlating.look.seed = 5
blockPlating.look.density = 0.2
scene.add(greebles(), material: blockPlating)
scene.add(wallWork(), material: blockPlating)
let windows = scene.add(wallWindows(), material: looked(.Emissive) { $0.emission = 1.8 })
windows.castsShadow = false
var crownPlating = plating
crownPlating.look.scale = 0.05
crownPlating.look.seed = 13
scene.add(crown(), material: crownPlating)

let lens = scene.add(numen.render.cap(radius + 30, v3(0, 1, 0), 0.075, 24, 96, v3(0.5, 0.9, 1.0), 0.2), material: looked(.Emissive) {
    $0.emission = 2
})
lens.castsShadow = false
let core = scene.add(numen.render.billboard(80, v3(0.45, 0.85, 1.0)), material: looked(.Glow) { $0.emission = 2 })
core.transform = placed(v3(0, radius + 95, 0))
let beam = scene.add(numen.render.arc(v3(0, radius + 30, 0), v3(0, radius + 118, 0), v3(0, 0, 0), 16, 28, 12, v3(1, 1, 1)), material: looked(.Plasma) {
    $0.primary = v3(0.3, 0.7, 1.0)
    $0.accent = v3(0.85, 0.95, 1.0)
    $0.emission = 2
    $0.scale = 0.05
    $0.speed = 40
})
beam.castsShadow = false

var bayLights = MeshData()
for k in 0..<720 {
    let lon = 2 * Float.pi * Float(k) / 720
    for sign: Float in [-1, 1] {
        let lat = sign * canyonHalf * 0.62
        let d = v3(cos(lat) * cos(lon), sin(lat), cos(lat) * sin(lon))
        numen.render.addBillboard(&bayLights, d * (radius - canyonDepth * 0.62 + 1.5), 2.4, sign > 0 ? v3(1.0, 0.55, 0.25) : v3(0.4, 0.8, 1.0), Float(k % 12) / 12)
    }
}
for rib in 0..<ribs {
    let lon = ribLongitude + 2 * Float.pi * Float(rib) / Float(ribs)
    for k in 0..<70 {
        let lat = canyonHalf + 0.02 + (Float.pi / 2 - 0.12 - canyonHalf) * Float(k) / 70
        for hemisphere: Float in [-1, 1] {
            for side: Float in [-1, 1] {
                let l = lat * hemisphere, o = lon + side * 0.022
                let d = v3(cos(l) * cos(o), sin(l), cos(l) * sin(o))
                numen.render.addBillboard(&bayLights, d * (radius + 33), 1.8, v3(1.0, 0.25, 0.15), Float(k % 7) / 7)
            }
        }
    }
}
scene.add(bayLights, material: looked(.Glow) {
    $0.emission = 5
    $0.pulse = 0.85
    $0.speed = 2.2
})

let planet = scene.add(numen.render.icosphere(1, 6, v3(1, 1, 1), 0.8), material: looked(.Planet) {
    $0.primary = v3(0.32, 0.30, 0.20)
    $0.secondary = v3(0.03, 0.10, 0.20)
    $0.accent = v3(0.55, 0.42, 0.28)
    $0.glow = v3(1.0, 0.7, 0.4)
    $0.haze = v3(0.35, 0.55, 0.95)
    $0.scale = 2.2
    $0.seed = 9
    $0.density = 0.55
    $0.detail = 0.8
    $0.emission = 1.2
    $0.speed = 1
})
planet.transform = placed(v3(-22000, -6000, -38000), numen.Quat.axisAngle(v3(0.2, 1, 0), 0.4), 12000)
planet.castsShadow = false
let air = scene.add(numen.render.icosphere(1, 5, v3(1, 1, 1), 1), material: looked(.Atmosphere) {
    $0.primary = v3(0.35, 0.55, 1.0)
    $0.accent = v3(1.0, 0.5, 0.3)
    $0.reach = 1 / 1.03
    $0.hazeDensity = 3
    $0.emission = 0.5
})
air.transform = placed(v3(-22000, -6000, -38000), numen.Quat(), 12000 * 1.03)
air.castsShadow = false

struct Patrol {
    var axis: Vec3
    var height: Float
    var phase: Float
    var speed: Float
}

var patrols: [Patrol] = []
for k in 0..<10 {
    let h = UInt32(k * 97 + 5)
    let axis = numen.normalize(v3(unit(h) - 0.5, 1, unit(h + 1) - 0.5))
    patrols.append(Patrol(axis: axis, height: radius + 90 + 260 * unit(h + 2), phase: unit(h + 3) * 6.28, speed: 0.05 + 0.03 * unit(h + 4)))
}

func ship() -> MeshData {
    var mesh = MeshData()
    numen.render.append(&mesh, numen.render.box(v3(5, 3, 18), v3(0.7, 0.7, 0.75), 0.4), Transform())
    numen.render.append(&mesh, numen.render.box(v3(16, 1, 6), v3(0.6, 0.6, 0.65), 0.4), placed(v3(0, 0, 3)))
    numen.render.append(&mesh, numen.render.cone(2.6, 8, 12, v3(0.8, 0.8, 0.82), 0.3),
                        placed(v3(0, 0, -9), numen.Quat.axisAngle(v3(1, 0, 0), -.pi / 2)))
    return mesh
}

let shipShape = ship()
var shipPlating = plating
shipPlating.look.scale = 0.4
shipPlating.look.seed = 21
let ships = patrols.map { _ in scene.add(shipShape, material: shipPlating) }
let engines = scene.add(MeshData(), material: looked(.Glow) { $0.emission = 6 })
engines.castsShadow = false

func patrolPlace(_ p: Patrol, _ t: Float) -> (Vec3, Vec3) {
    let (e, n) = tangentFrame(p.axis)
    let a = p.phase + t * p.speed
    let position = (e * cos(a) + n * sin(a)) * p.height
    let ahead = (e * -sin(a) + n * cos(a))
    return (position, ahead)
}

func onSphere(_ lat: Float, _ lon: Float, _ height: Float) -> Vec3 {
    v3(cos(lat) * cos(lon), sin(lat), cos(lat) * sin(lon)) * height
}

let trench = ribLongitude + 2 * Float.pi * 3 / Float(ribs)
scene.camera.nearPlane = 0.8
scene.camera.farPlane = 160000
scene.path.duration = 150
scene.path.add(v3(5200, 1800, 3600), v3(0, 0, 0), 0.75)
scene.path.add(v3(3600, 900, 3900), v3(0, 0, 0), 0.7)
scene.path.add(onSphere(0.05, trench - 0.9, radius * 1.9), onSphere(0.0, trench - 0.4, radius), 0.8)
scene.path.add(onSphere(0.012, trench - 0.45, radius + 60), onSphere(0.0, trench - 0.2, radius - 20), 0.9)
scene.path.add(onSphere(0.0, trench - 0.12, radius - 22), onSphere(0.0, trench + 0.0, radius - 25), 0.95)
scene.path.add(onSphere(0.035, trench - 0.03, radius + 12), onSphere(0.12, trench, radius + 10), 0.95)
for k in 1...9 {
    let lat = 0.06 + Float(k) * 0.13
    scene.path.add(onSphere(lat, trench, radius + 16), onSphere(lat + 0.12, trench, radius + 12 - Float(k)), 0.95)
}
scene.path.add(onSphere(1.36, trench + 0.05, radius + 110), v3(0, radius + 150, 0), 0.9)
scene.path.add(onSphere(1.25, trench + 1.6, radius + 420), v3(0, radius + 100, 0), 0.85)
scene.path.add(onSphere(0.8, trench + 2.4, radius * 2.4), v3(0, 0, 0), 0.75)
scene.path.add(v3(1800, 2600, 5200), v3(0, 0, 0), 0.75)

scene.update = { scene in
    let t = Float(scene.time)
    let charge = 0.5 + 0.5 * sin(t * 2 * .pi / 30)
    lens.material.look.emission = 0.8 + 2.5 * charge * charge
    core.material.look.emission = 1 + 5 * charge * charge
    beam.material.look.emission = 0.6 + 4 * pow(charge, 4)
    var glows = MeshData()
    for (index, p) in patrols.enumerated() {
        let (position, ahead) = patrolPlace(p, t)
        let up = numen.normalize(position)
        ships[index].transform = placed(position, numen.navigation.orientation(ahead, up), 1)
        numen.render.addBillboard(&glows, position - ahead * 10, 6, v3(0.5, 0.8, 1.0), 0)
    }
    engines.replace(glows)
}

let sound = Soundtrack()
sound.endless("space", volume: 0.25) { numen.audio.drone(sound.rate, 16, 38, $0) }
sound.music(sound.mood(.Space, root: 43, minor: true, tempo: 70, bars: 16, energy: 0.35, seed: 6), volume: 0.18)
sound.endless("reactor", volume: 0.6, fade: 3, drift: 0.1, bus: "effects", at: v3(0, radius + 60, 0), near: 150, far: 6000) { numen.audio.hum(sound.rate, 10, 50, $0) }
for index in patrols.indices {
    sound.endless("engine\(index)", takes: 2, volume: 0.45, fade: 1.5, drift: 0.15, bus: "effects", at: ships[index].transform.position, near: 15, far: 900) {
        numen.audio.engine(sound.rate, 6, 1.2, $0)
    }
}
sound.follow(scene) { scene in
    let t = Float(scene.time)
    let charge = 0.5 + 0.5 * sin(t * 2 * .pi / 30)
    sound.pitch("reactor", 0.8 + 0.6 * charge * charge)
    sound.level("reactor", 0.4 + 0.5 * charge * charge)
    for index in patrols.indices { sound.move("engine\(index)", to: ships[index].transform.position) }
}

let host = Host(title: "Battle Station - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.run()
