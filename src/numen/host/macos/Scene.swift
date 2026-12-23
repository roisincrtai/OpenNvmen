import Foundation
import NumenRender

public typealias Camera = numen.render.Camera
public typealias CameraPath = numen.render.CameraPath
public typealias Environment = numen.render.Environment
public typealias WaterLook = numen.render.WaterLook
public typealias Material = numen.render.Material
public typealias MeshData = numen.render.MeshData
public typealias Transform = numen.Transform
public typealias Sun = numen.render.Sun

public final class Mesh {
    public let data: MeshData
    public var material: Material
    public var transform = Transform()
    public var visible = true
    public var castsShadow = true
    let vertexCount: Int
    let indexCount: Int

    public init(_ data: MeshData, material: Material = Material()) {
        self.data = data
        self.material = material
        vertexCount = Int(data.vertexCount())
        indexCount = Int(data.indexCount())
    }

    var water: Bool { material.shading == .Water }

    func copyVertices(into pointer: UnsafeMutablePointer<Float>) {
        numen.render.copyVertices(data, pointer)
    }

    func copyIndices(into pointer: UnsafeMutablePointer<UInt32>) {
        numen.render.copyIndices(data, pointer)
    }
}

public final class Scene {
    public var camera = Camera()
    public var path = CameraPath()
    public var followsPath = true
    public var environment = Environment()
    public var water = WaterLook()
    public var time: Double = 0
    public var paused = false
    public var speed: Double = 1
    public var sunPath: ((Double) -> Sun)?
    public var followsSunPath = true
    public var update: ((Scene) -> Void)?
    public private(set) var meshes: [Mesh] = []

    public init() {}

    @discardableResult
    public func add(_ data: MeshData, material: Material = Material()) -> Mesh {
        let mesh = Mesh(data, material: material)
        meshes.append(mesh)
        return mesh
    }

    enum Pass { case shadow, reflection, main, water }

    func drawn(_ pass: Pass, width: Int, height: Int) -> [Mesh] {
        let camera = view
        let aspect = Float(width) / Float(max(height, 1))
        var matrix = camera.viewProjection(aspect, .ZeroToOne)
        if pass == .shadow {
            matrix = numen.render.lightViewProjection(environment, camera, .ZeroToOne)
        } else if pass == .reflection {
            matrix = matrix * numen.render.mirror(water.level)
        }
        return meshes.filter { item in
            guard item.indexCount > 0, item.visible, item.water == (pass == .water) else { return false }
            if pass == .shadow && !item.castsShadow { return false }
            return item.material.followsCamera || numen.render.overlaps(item.data.bounds, item.transform, matrix)
        }
    }

    public var view: Camera {
        followsPath && !path.empty() ? path.sample(Float(time), camera) : camera
    }

    var hasWater: Bool { meshes.contains { $0.water && $0.visible } }
    var reflects: Bool { water.planarReflection && hasWater }
    var triangles: Int { meshes.reduce(0) { $0 + $1.indexCount / 3 } }

    func advance(by seconds: Double) {
        if !paused { time += seconds * speed }
    }

    func prepare() {
        if followsSunPath, let sunPath { environment.sun = sunPath(time) }
        update?(self)
    }

    var shadows: Bool { environment.shadows.enabled && environment.sun.elevation > 0 }
    var shadowSize: Int { max(Int(environment.shadows.size), 1) }

    func frameConstants(width: Int, height: Int, depth: numen.ClipDepth, ySign: Float, reflection: Bool) -> [Float] {
        var view = numen.render.View()
        view.camera = self.view
        view.width = Int32(width)
        view.height = Int32(height)
        view.depth = depth
        view.ySign = ySign
        var out = [Float](repeating: 0, count: Int(numen.render.kFrameFloats))
        out.withUnsafeMutableBufferPointer {
            numen.render.packFrame(view, environment, water, Float(time), reflection, $0.baseAddress)
        }
        return out
    }

    func drawConstants(_ mesh: Mesh) -> [Float] {
        var out = [Float](repeating: 0, count: Int(numen.render.kDrawFloats))
        let camera = view
        out.withUnsafeMutableBufferPointer {
            numen.render.packDraw(mesh.material, mesh.transform, camera, $0.baseAddress)
        }
        return out
    }
}

public enum Stage {
    case picture(Picture)
    case scene(Scene)
    case custom(Drawing)
}
