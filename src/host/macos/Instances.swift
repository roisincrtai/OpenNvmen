import Foundation
import Metal
import OpenGL.GL3
import simd
import NumenRender

public final class Instances {
    public private(set) var transforms: [Transform]
    public var sway: Float
    public var fadeDistance: Float
    public var nearDistance: Float = 0
    public let cellSize: Float
    public var exact = false
    private let local: numen.Bounds3
    private(set) var bounds = numen.Bounds3()
    private var cells: [Int64: [Int]] = [:]
    private var centres: [Int64: SIMD3<Float>] = [:]
    private var packed: [Float] = []
    private var boxes: [Int64: numen.Bounds3] = [:]
    private var shown: [Int64] = []
    private var placed: [(first: Int, count: Int, box: numen.Bounds3)] = []
    private(set) var visible: [Float] = []
    private(set) var count = 0
    private(set) var revision = 0

    static let floats = 16

    init(_ transforms: [Transform], local: numen.Bounds3, sway: Float, fadeDistance: Float, cellSize: Float) {
        self.transforms = transforms
        self.local = local
        self.sway = sway
        self.fadeDistance = fadeDistance
        self.cellSize = max(cellSize, 1)
        rebuild()
    }

    public func update(_ transforms: [Transform]) {
        self.transforms = transforms
        rebuild()
    }

    var swayCoefficient: Float {
        let height = max(local.upper.y, 0.05)
        return sway / (height * height)
    }

    private static func unit(_ i: Int, _ salt: UInt32) -> Float {
        var h = UInt32(truncatingIfNeeded: i) &* 2_654_435_761 &+ salt &* 40_503
        h ^= h >> 15
        h = h &* 2_246_822_519
        h ^= h >> 13
        return Float(h & 0xFFFF) / 65535
    }

    private func key(_ x: Float, _ z: Float) -> Int64 {
        let cx = Int64(floor(x / cellSize)), cz = Int64(floor(z / cellSize))
        return (cx << 32) ^ (cz & 0xFFFF_FFFF)
    }

    private func rebuild() {
        packed = []
        packed.reserveCapacity(transforms.count * Self.floats)
        cells = [:]
        centres = [:]
        boxes = [:]
        var box = numen.Bounds3()
        let corners = (0..<8).map { c -> SIMD3<Float> in
            SIMD3(c & 1 == 0 ? local.lower.x : local.upper.x, c & 2 == 0 ? local.lower.y : local.upper.y, c & 4 == 0 ? local.lower.z : local.upper.z)
        }
        for (i, t) in transforms.enumerated() {
            var matrix = t.matrix()
            let m = withUnsafeBytes(of: &matrix) { Array($0.bindMemory(to: Float.self).prefix(16)) }
            packed += [m[0], m[1], m[2], Self.unit(i, 1) * 6.2831853,
                       m[4], m[5], m[6], 0.7 + 0.6 * Self.unit(i, 2),
                       m[8], m[9], m[10], 0.82 + 0.36 * Self.unit(i, 3),
                       m[12], m[13], m[14], 0]
            let k = key(m[12], m[14])
            var cell = boxes[k] ?? numen.Bounds3()
            for c in corners {
                let p = SIMD3(m[0] * c.x + m[4] * c.y + m[8] * c.z + m[12], m[1] * c.x + m[5] * c.y + m[9] * c.z + m[13],
                              m[2] * c.x + m[6] * c.y + m[10] * c.z + m[14])
                box.include(numen.Vec3(x: p.x, y: p.y, z: p.z))
                cell.include(numen.Vec3(x: p.x, y: p.y, z: p.z))
            }
            boxes[k] = cell
            cells[k, default: []].append(i)
            centres[k, default: .zero] += SIMD3(m[12], m[13], m[14])
        }
        for (k, members) in cells { centres[k] = (centres[k] ?? .zero) / Float(members.count) }
        bounds = box
        shown = []
        placed = []
        revision += 1
        visible = []
        count = 0
    }

    func select(from eye: SIMD3<Float>, offset: SIMD3<Float>) {
        let reach = nearDistance > 0 || exact ? fadeDistance : fadeDistance + cellSize * 0.75
        let near = cells.keys.filter { k in
            guard let c = centres[k] else { return false }
            let d = c + offset - eye
            let far = d.x * d.x + d.z * d.z
            return far <= reach * reach && far >= nearDistance * nearDistance
        }.sorted()
        guard near != shown || (visible.isEmpty && !near.isEmpty) else { return }
        shown = near
        var out: [Float] = []
        placed = []
        for k in near {
            placed.append((out.count / Self.floats, cells[k]?.count ?? 0, boxes[k] ?? numen.Bounds3()))
            for i in cells[k] ?? [] { out += packed[(i * Self.floats)..<((i + 1) * Self.floats)] }
        }
        visible = out
        count = out.count / Self.floats
        revision += 1
    }

    func runs(within clip: [Float]?, of mesh: Mesh, depth: Bool) -> [Range<Int>] {
        guard let clip, clip.count >= 16 else { return count > 0 ? [0..<count] : [] }
        var matrix = mesh.transform.matrix()
        let m = withUnsafeBytes(of: &matrix) { Array($0.bindMemory(to: Float.self).prefix(16)) }
        func columns(_ v: [Float]) -> simd_float4x4 {
            simd_float4x4(SIMD4(v[0], v[1], v[2], v[3]), SIMD4(v[4], v[5], v[6], v[7]), SIMD4(v[8], v[9], v[10], v[11]), SIMD4(v[12], v[13], v[14], v[15]))
        }
        let t = (columns(clip) * columns(m)).transpose, w = t.columns.3
        var planes = [w + t.columns.0, w - t.columns.0, w + t.columns.1, w - t.columns.1]
        if depth { planes.append(w) }
        let margin = 0.5 + abs(sway) * 4
        var out: [Range<Int>] = []
        for cell in placed where cell.count > 0 {
            let low = SIMD3(cell.box.lower.x, cell.box.lower.y, cell.box.lower.z) - margin, high = SIMD3(cell.box.upper.x, cell.box.upper.y, cell.box.upper.z) + margin
            let inside = planes.allSatisfy { p in
                p.x * (p.x > 0 ? high.x : low.x) + p.y * (p.y > 0 ? high.y : low.y) + p.z * (p.z > 0 ? high.z : low.z) + p.w >= 0
            }
            guard inside else { continue }
            if let last = out.last, cell.first - last.upperBound <= 4 {
                out[out.count - 1] = last.lowerBound..<(cell.first + cell.count)
            } else {
                out.append(cell.first..<(cell.first + cell.count))
            }
        }
        return out
    }

    func prepare(_ mesh: Mesh, eye: numen.Vec3) {
        var matrix = mesh.transform.matrix()
        let m = withUnsafeBytes(of: &matrix) { Array($0.bindMemory(to: Float.self).prefix(16)) }
        select(from: SIMD3(eye.x, eye.y, eye.z), offset: SIMD3(m[12], m[13], m[14]))
    }
}

public extension Scene {
    @discardableResult
    func instances(_ data: MeshData, transforms: [Transform], material: Material = Material(), sway: Float = 0, fadeDistance: Float = 200,
                   cellSize: Float = 24) -> Mesh {
        let mesh = add(data, material: material)
        mesh.instances = Instances(transforms, local: data.bounds, sway: sway, fadeDistance: fadeDistance, cellSize: cellSize)
        return mesh
    }

    @discardableResult
    func instances(levels: [(data: MeshData, until: Float)], transforms: [Transform], material: Material = Material(), sway: Float = 0, cellSize: Float = 24) -> [Mesh] {
        var from: Float = 0
        return levels.map { level in
            let mesh = instances(level.data, transforms: transforms, material: material, sway: sway, fadeDistance: level.until, cellSize: cellSize)
            mesh.instances?.nearDistance = from
            mesh.instances?.exact = true
            from = level.until.nextUp
            return mesh
        }
    }
}

final class MetalInstances {
    private let device: MTLDevice
    private let empty: MTLBuffer?
    private var made: [ObjectIdentifier: (revision: Int, buffer: MTLBuffer)] = [:]

    init(device: MTLDevice) {
        self.device = device
        empty = device.makeBuffer(length: 64, options: .storageModeShared)
    }

    func bind(_ item: Mesh, eye: numen.Vec3, within clip: [Float]?, depth: Bool = false, _ encoder: MTLRenderCommandEncoder) -> [Range<Int>] {
        guard let instances = item.instances else {
            encoder.setVertexBuffer(empty, offset: 0, index: 9)
            return [0..<1]
        }
        instances.prepare(item, eye: eye)
        let runs = instances.runs(within: clip, of: item, depth: depth)
        guard !runs.isEmpty else { return [] }
        let key = ObjectIdentifier(instances)
        if made[key]?.revision != instances.revision {
            guard let buffer = instances.visible.withUnsafeBytes({ device.makeBuffer(bytes: $0.baseAddress!, length: $0.count, options: .storageModeShared) }) else {
                return []
            }
            made[key] = (instances.revision, buffer)
        }
        encoder.setVertexBuffer(made[key]?.buffer, offset: 0, index: 9)
        return runs
    }
}

final class OpenGLInstances {
    static let unit: Int32 = 30
    private var empty: (buffer: GLuint, texture: GLuint) = (0, 0)
    private var made: [ObjectIdentifier: (revision: Int, buffer: GLuint, texture: GLuint)] = [:]

    private static func make(_ values: [Float]) -> (buffer: GLuint, texture: GLuint) {
        var buffer: GLuint = 0, texture: GLuint = 0
        glGenBuffers(1, &buffer)
        glGenTextures(1, &texture)
        fill(buffer, texture, values)
        return (buffer, texture)
    }

    private static func fill(_ buffer: GLuint, _ texture: GLuint, _ values: [Float]) {
        glBindBuffer(GLenum(GL_TEXTURE_BUFFER), buffer)
        values.withUnsafeBytes { glBufferData(GLenum(GL_TEXTURE_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STATIC_DRAW)) }
        glBindBuffer(GLenum(GL_TEXTURE_BUFFER), 0)
        glActiveTexture(GLenum(GL_TEXTURE0 + unit))
        glBindTexture(GLenum(GL_TEXTURE_BUFFER), texture)
        glTexBuffer(GLenum(GL_TEXTURE_BUFFER), GLenum(GL_RGBA32F), buffer)
        glActiveTexture(GLenum(GL_TEXTURE0))
    }

    static func setUnit(_ program: GLuint) {
        glUseProgram(program)
        let location = glGetUniformLocation(program, "instanceData")
        if location >= 0 { glUniform1i(location, unit) }
        glUseProgram(0)
    }

    func bind(_ item: Mesh, eye: numen.Vec3) -> Int {
        if empty.buffer == 0 { empty = Self.make([Float](repeating: 0, count: Instances.floats)) }
        guard let instances = item.instances else {
            glActiveTexture(GLenum(GL_TEXTURE0 + Self.unit))
            glBindTexture(GLenum(GL_TEXTURE_BUFFER), empty.texture)
            glActiveTexture(GLenum(GL_TEXTURE0))
            return 1
        }
        instances.prepare(item, eye: eye)
        guard instances.count > 0 else { return 0 }
        let key = ObjectIdentifier(instances)
        if let found = made[key] {
            if found.revision != instances.revision {
                Self.fill(found.buffer, found.texture, instances.visible)
                made[key] = (instances.revision, found.buffer, found.texture)
            }
        } else {
            let fresh = Self.make(instances.visible)
            made[key] = (instances.revision, fresh.buffer, fresh.texture)
        }
        glActiveTexture(GLenum(GL_TEXTURE0 + Self.unit))
        glBindTexture(GLenum(GL_TEXTURE_BUFFER), made[key]?.texture ?? empty.texture)
        glActiveTexture(GLenum(GL_TEXTURE0))
        return instances.count
    }
}
