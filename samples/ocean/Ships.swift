import Foundation
import NumenHost
import NumenProcedural
import NumenRender

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v2(_ x: Float, _ y: Float) -> numen.Vec2 { numen.Vec2(x: x, y: y) }

struct Design {
    var name: String
    var length: Float
    var beam: Float
    var draft: Float
    var freeboard: Float
    var sheer: Float
    var forecastle: Float
    var sterncastle: Float
    var masts: [(at: Float, height: Float, courses: Int, lateen: Bool)]
    var hull: numen.Vec3
    var trim: numen.Vec3
    var canvas: numen.Vec3
    var flag: numen.Vec3
}

let designs: [Design] = [
    Design(name: "carrack", length: 30, beam: 9.5, draft: 3.2, freeboard: 3.4, sheer: 2.2, forecastle: 0.3, sterncastle: 0.32,
           masts: [(0.68, 18, 2, false), (0.47, 24, 3, false), (0.2, 15, 1, true)],
           hull: v3(0.24, 0.13, 0.06), trim: v3(0.42, 0.08, 0.05), canvas: v3(0.78, 0.72, 0.6), flag: v3(0.75, 0.08, 0.06)),
    Design(name: "galleon", length: 38, beam: 10.5, draft: 3.8, freeboard: 3.8, sheer: 1.6, forecastle: 0.2, sterncastle: 0.28,
           masts: [(0.72, 22, 3, false), (0.5, 29, 3, false), (0.25, 18, 1, true)],
           hull: v3(0.2, 0.11, 0.05), trim: v3(0.55, 0.42, 0.12), canvas: v3(0.8, 0.76, 0.66), flag: v3(0.85, 0.7, 0.15)),
    Design(name: "galleon", length: 36, beam: 10, draft: 3.6, freeboard: 3.6, sheer: 1.7, forecastle: 0.2, sterncastle: 0.28,
           masts: [(0.72, 21, 3, false), (0.5, 28, 3, false), (0.25, 17, 1, true)],
           hull: v3(0.16, 0.1, 0.06), trim: v3(0.1, 0.18, 0.4), canvas: v3(0.76, 0.73, 0.66), flag: v3(0.9, 0.9, 0.85)),
    Design(name: "caravel", length: 21, beam: 6.5, draft: 2.2, freeboard: 2.2, sheer: 1.4, forecastle: 0, sterncastle: 0.26,
           masts: [(0.62, 15, 1, true), (0.4, 12, 1, true), (0.2, 9, 1, true)],
           hull: v3(0.3, 0.18, 0.09), trim: v3(0.35, 0.2, 0.08), canvas: v3(0.84, 0.8, 0.7), flag: v3(0.8, 0.1, 0.1)),
]

func vertex(_ p: numen.Vec3, _ n: numen.Vec3, _ colour: numen.Vec3, _ roughness: Float) -> numen.render.Vertex {
    var v = numen.render.Vertex()
    v.position = p
    v.normal = n
    v.albedo = colour
    v.roughness = roughness
    return v
}

func smoothNormals(_ positions: [numen.Vec3], _ triangles: [(Int, Int, Int)]) -> [numen.Vec3] {
    var normals = Array(repeating: v3(0, 0, 0), count: positions.count)
    for (a, b, c) in triangles {
        let n = numen.cross(positions[b] - positions[a], positions[c] - positions[a])
        normals[a] = normals[a] + n
        normals[b] = normals[b] + n
        normals[c] = normals[c] + n
    }
    return normals.map { numen.length($0) > 1e-8 ? numen.normalize($0) : v3(0, 1, 0) }
}

func addSurface(_ mesh: inout MeshData, _ positions: [numen.Vec3], _ triangles: [(Int, Int, Int)], _ colours: [numen.Vec3], _ roughness: Float) {
    let base = UInt32(mesh.vertexCount())
    let normals = smoothNormals(positions, triangles)
    for i in 0..<positions.count {
        mesh.add(vertex(positions[i], normals[i], colours[i], roughness))
    }
    for (a, b, c) in triangles {
        mesh.triangle(base + UInt32(a), base + UInt32(b), base + UInt32(c))
    }
}

func halfBreadth(_ u: Float) -> Float {
    let bow = u > 0.62 ? pow(max(1 - (u - 0.62) / 0.38, 0), 0.75) : 1
    let stern = u < 0.18 ? 0.72 + 0.28 * pow(u / 0.18, 0.6) : 1
    return bow * stern
}

func hullShape(_ d: Design, _ u: Float, _ v: Float) -> (Float, Float) {
    let z = (u - 0.5) * d.length
    let rise = d.sheer * (pow(abs(u - 0.45) / 0.55, 2))
    let top = d.freeboard + rise
    let keel = -d.draft * (1 - 0.35 * pow(abs(u - 0.45) / 0.55, 3))
    let y = keel + (top - keel) * v
    let bilge = pow(max(1 - pow(1 - v, 2.4), 0), 0.55)
    let tumble = 1 - 0.14 * pow(v, 3)
    let x = d.beam * 0.5 * halfBreadth(u) * bilge * tumble
    _ = z
    return (x, y)
}

func line(_ mesh: inout MeshData, _ a: numen.Vec3, _ b: numen.Vec3, _ radius: Float, _ colour: numen.Vec3) {
    let d = b - a
    let length = numen.length(d)
    guard length > 1e-4 else { return }
    let dir = d * (1 / length)
    let up = v3(0, 1, 0)
    let axis = numen.cross(up, dir)
    var place = Transform()
    place.position = a
    let s = numen.length(axis)
    if s > 1e-5 {
        place.rotation = numen.Quat.axisAngle(axis * (1 / s), atan2(s, numen.dot(up, dir)))
    } else if dir.y < 0 {
        place.rotation = numen.Quat.axisAngle(v3(1, 0, 0), .pi)
    }
    numen.render.append(&mesh, numen.render.cylinder(radius, length, 5, colour, 0.8), place)
}

func hull(_ d: Design) -> MeshData {
    var mesh = MeshData()
    let stations = 36, levels = 12
    var positions: [numen.Vec3] = []
    var colours: [numen.Vec3] = []
    var triangles: [(Int, Int, Int)] = []
    for side in [Float(1), -1] {
        let base = positions.count
        for i in 0...stations {
            let u = Float(i) / Float(stations)
            for j in 0...levels {
                let v = Float(j) / Float(levels)
                let (x, y) = hullShape(d, u, v)
                positions.append(v3(x * side, y, (u - 0.5) * d.length))
                let band = v > 0.78 && v < 0.86
                let below = y < 0.15
                colours.append(band ? d.trim : below ? d.hull * 0.6 + v3(0.05, 0.06, 0.05) : d.hull)
            }
        }
        for i in 0..<stations {
            for j in 0..<levels {
                let a = base + i * (levels + 1) + j, b = a + levels + 1
                if side > 0 {
                    triangles.append((a, b, a + 1))
                    triangles.append((a + 1, b, b + 1))
                } else {
                    triangles.append((a, a + 1, b))
                    triangles.append((a + 1, b + 1, b))
                }
            }
        }
    }
    addSurface(&mesh, positions, triangles, colours, 0.75)

    var transom: [numen.Vec3] = []
    var transomColours: [numen.Vec3] = []
    var transomTriangles: [(Int, Int, Int)] = []
    for j in 0...levels {
        let v = Float(j) / Float(levels)
        let (x, y) = hullShape(d, 0, v)
        transom.append(v3(x, y, -d.length * 0.5))
        transom.append(v3(-x, y, -d.length * 0.5))
        let colour = y < 0.15 ? d.hull * 0.6 : (j % 3 == 0 ? d.trim : d.hull)
        transomColours.append(colour)
        transomColours.append(colour)
    }
    for j in 0..<levels {
        let a = j * 2
        transomTriangles.append((a, a + 1, a + 2))
        transomTriangles.append((a + 1, a + 3, a + 2))
    }
    for i in 0..<transom.count {
        mesh.add(vertex(transom[i], v3(0, 0, -1), transomColours[i], 0.75))
    }
    let transomBase = UInt32(mesh.vertexCount()) - UInt32(transom.count)
    for (a, b, c) in transomTriangles {
        mesh.triangle(transomBase + UInt32(a), transomBase + UInt32(b), transomBase + UInt32(c))
    }

    var deck: [numen.Vec3] = []
    var deckColours: [numen.Vec3] = []
    var deckTriangles: [(Int, Int, Int)] = []
    let planks = v3(0.42, 0.33, 0.22)
    for i in 0...stations {
        let u = Float(i) / Float(stations)
        let (x, y) = hullShape(d, u, 0.97)
        deck.append(v3(-x, y - 0.25, (u - 0.5) * d.length))
        deck.append(v3(x, y - 0.25, (u - 0.5) * d.length))
        deckColours.append(planks)
        deckColours.append(planks)
    }
    for i in 0..<stations {
        let a = i * 2
        deckTriangles.append((a, a + 2, a + 1))
        deckTriangles.append((a + 1, a + 2, a + 3))
    }
    addSurface(&mesh, deck, deckTriangles, deckColours, 0.85)

    func castle(_ from: Float, _ to: Float, _ height: Float) {
        let mid = (from + to) * 0.5
        let (x, y) = hullShape(d, mid, 1)
        var place = Transform()
        place.position = v3(0, y - 0.2, (mid - 0.5) * d.length)
        let width = x * 1.75
        numen.render.append(&mesh, numen.render.box(v3(width, height, (to - from) * d.length), d.hull, 0.75), place)
        place.position = v3(0, y - 0.2 + height * 0.5 + 0.05, (mid - 0.5) * d.length)
        numen.render.append(&mesh, numen.render.box(v3(width + 0.12, 0.25, (to - from) * d.length + 0.12), d.trim, 0.6), place)
        for k in 0..<4 {
            let t = (Float(k) + 0.5) / 4
            let z = ((from + (to - from) * t) - 0.5) * d.length
            for s in [Float(-1), 1] {
                place.position = v3(s * (width * 0.5 + 0.02), y - 0.2 + height * 0.05, z)
                numen.render.append(&mesh, numen.render.box(v3(0.06, height * 0.35, 0.5), v3(0.05, 0.04, 0.03), 0.9), place)
            }
        }
    }
    if d.sterncastle > 0 { castle(0.0, d.sterncastle, d.freeboard * 0.9) }
    if d.forecastle > 0 { castle(1 - d.forecastle - 0.06, 0.94, d.freeboard * 0.6) }

    for k in 0..<6 {
        let u = 0.25 + Float(k) * 0.08
        let (x, y) = hullShape(d, u, 0.62)
        for s in [Float(-1), 1] {
            var place = Transform()
            place.position = v3(s * (x + 0.02), y, (u - 0.5) * d.length)
            numen.render.append(&mesh, numen.render.box(v3(0.05, 0.55, 0.6), v3(0.04, 0.03, 0.02), 0.9), place)
        }
    }

    let (_, bowTop) = hullShape(d, 1, 1)
    line(&mesh, v3(0, bowTop - 0.4, d.length * 0.5), v3(0, bowTop + 2.4, d.length * 0.5 + d.length * 0.28), 0.22, v3(0.3, 0.2, 0.1))
    let rope = v3(0.12, 0.1, 0.08)
    let mastWood = v3(0.36, 0.26, 0.15)
    var tops: [numen.Vec3] = []
    for m in d.masts {
        let (_, y) = hullShape(d, m.at, 1)
        let z = (m.at - 0.5) * d.length
        var place = Transform()
        place.position = v3(0, y - 0.5, z)
        numen.render.append(&mesh, numen.render.cylinder(0.32 * m.height / 25, m.height, 8, mastWood, 0.7), place)
        let top = v3(0, y - 0.5 + m.height, z)
        tops.append(top)
        let (x, _) = hullShape(d, m.at, 0.95)
        for s in [Float(-1), 1] {
            for k in 0..<3 {
                let offset = (Float(k) - 1) * 1.1
                line(&mesh, v3(s * x, y - 0.2, z + offset), top - v3(0, m.height * 0.12, 0), 0.03, rope)
            }
        }
        if !m.lateen {
            place.position = v3(0, y - 0.5 + m.height * 0.62, z)
            numen.render.append(&mesh, numen.render.cylinder(1.1 * m.height / 25, 0.5, 10, mastWood, 0.7), place)
        }
    }
    for k in 0..<(tops.count - 1) {
        line(&mesh, tops[k], tops[k + 1] - v3(0, 4, 0), 0.035, rope)
    }
    if let first = tops.first {
        line(&mesh, first, v3(0, bowTop + 2.2, d.length * 0.5 + d.length * 0.27), 0.04, rope)
    }
    return mesh
}

struct Sail {
    var mesh: Mesh
    var local: Transform
    var billow: Float
}

func sailCloth(_ width: Float, _ height: Float, _ top: Float, _ triangle: Bool, _ colour: numen.Vec3) -> MeshData {
    var mesh = MeshData()
    let columns = 8, rows = 8
    var positions: [numen.Vec3] = []
    var colours: [numen.Vec3] = []
    var triangles: [(Int, Int, Int)] = []
    for r in 0...rows {
        let v = Float(r) / Float(rows)
        for c in 0...columns {
            let u = Float(c) / Float(columns)
            let span = triangle ? (1 - v) : 1 - (1 - top) * (1 - v)
            let x = (u - 0.5) * width * span + (triangle ? width * 0.5 * v * 0.9 : 0)
            let y = -v * height
            let belly = sin(.pi * u) * sin(.pi * min(v * 1.05, 1)) * (triangle ? 0.6 : 1)
            positions.append(v3(x, y, belly))
            let seam = (c % 2 == 0) ? 0.97 : 1.0
            colours.append(colour * Float(seam))
        }
    }
    for r in 0..<rows {
        for c in 0..<columns {
            let a = r * (columns + 1) + c, b = a + columns + 1
            triangles.append((a, a + 1, b))
            triangles.append((a + 1, b + 1, b))
        }
    }
    addSurface(&mesh, positions, triangles, colours, 0.9)
    let flipped = positions.map { $0 + v3(0, 0, -0.03) }
    addSurface(&mesh, flipped, triangles.map { ($0.0, $0.2, $0.1) }, colours, 0.9)
    return mesh
}

func pennant(_ colour: numen.Vec3) -> MeshData {
    var mesh = MeshData()
    let positions = [v3(0, 0, 0), v3(0, -0.9, 0), v3(0, -0.45, -3.2)]
    addSurface(&mesh, positions, [(0, 1, 2)], [colour, colour, colour], 0.8)
    addSurface(&mesh, positions.map { $0 + v3(0.02, 0, 0) }, [(0, 2, 1)], [colour, colour, colour], 0.8)
    return mesh
}

final class Ship {
    let design: Design
    let body: Mesh
    var sails: [Sail] = []
    var pennants: [(Mesh, numen.Vec3)] = []
    let centre: numen.Vec2
    let radius: Float
    let speed: Float
    let phase: Float
    var transform = Transform()
    var surface: Float = 0
    var waveNormal = v3(0, 1, 0)

    init(_ design: Design, scene: Scene, centre: numen.Vec2, radius: Float, speed: Float, phase: Float) {
        self.design = design
        self.centre = centre
        self.radius = radius
        self.speed = speed
        self.phase = phase
        body = scene.add(hull(design))
        for m in design.masts {
            let (_, deck) = hullShape(design, m.at, 1)
            let z = (m.at - 0.5) * design.length
            let foot = deck - 0.5
            if m.lateen {
                var local = Transform()
                local.position = v3(0, foot + m.height * 0.92, z)
                local.rotation = numen.Quat.axisAngle(v3(0, 1, 0), .pi / 2) * numen.Quat.axisAngle(v3(0, 0, 1), 0.5)
                let cloth = sailCloth(m.height * 0.75, m.height * 0.78, 0, true, design.canvas)
                sails.append(Sail(mesh: scene.add(cloth), local: local, billow: 0.7))
            } else {
                let spread = design.beam * 1.35 * m.height / 25
                var top = foot + m.height * 0.97
                for k in 0..<m.courses {
                    let height = m.height * (k == 0 ? 0.33 : k == 1 ? 0.27 : 0.2)
                    let width = spread * (k == 0 ? 1.2 : k == 1 ? 1.0 : 0.75)
                    var local = Transform()
                    local.position = v3(0, top, z + 0.4)
                    let cloth = sailCloth(width, height, 0.88, false, design.canvas)
                    sails.insert(Sail(mesh: scene.add(cloth), local: local, billow: 1.4), at: 0)
                    top -= height + 0.6
                }
            }
            let flag = scene.add(pennant(design.flag))
            pennants.append((flag, v3(0, foot + m.height + 0.05, z)))
        }
    }

    var meshes: [Mesh] { [body] + sails.map { $0.mesh } + pennants.map { $0.0 } }
}

func compose(_ parent: Transform, _ child: Transform) -> Transform {
    var out = Transform()
    out.position = parent.position + parent.rotation.rotate(parent.scale * child.position)
    out.rotation = parent.rotation * child.rotation
    out.scale = parent.scale * child.scale
    return out
}
