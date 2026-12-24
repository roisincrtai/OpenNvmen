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
public typealias Space = numen.render.Space
public typealias Look = numen.render.Look

public final class Mesh {
    public private(set) var data: MeshData
    public var material: Material
    public var transform = Transform()
    public var visible = true
    public var castsShadow = true
    public var onlyReflected = false
    public var textures = SurfaceTextures()
    private(set) var vertexCount: Int
    private(set) var indexCount: Int
    private(set) var revision = 0
    private(set) var bounds: numen.Bounds3
    private(set) var surfaced: Bool
    public internal(set) var instances: Instances?
    var cullBounds: numen.Bounds3 { instances?.bounds ?? bounds }

    public init(_ data: MeshData, material: Material = Material()) {
        self.data = data
        self.material = material
        bounds = data.bounds
        surfaced = data.hasSurface()
        vertexCount = Int(data.vertexCount())
        indexCount = Int(data.indexCount())
    }

    public func replace(_ data: MeshData) {
        self.data = data
        bounds = data.bounds
        surfaced = data.hasSurface()
        vertexCount = Int(data.vertexCount())
        indexCount = Int(data.indexCount())
        revision += 1
    }

    var water: Bool { material.shading == .Water }
    var looked: Bool { material.look.kind != .None }
    var blended: Bool { looked && numen.render.blendOf(material.look.kind) != .Opaque }

    func copyVertices(into pointer: UnsafeMutablePointer<Float>) {
        numen.render.copyVertices(data, pointer)
    }

    func copyIndices(into pointer: UnsafeMutablePointer<UInt32>) {
        numen.render.copyIndices(data, pointer)
    }

    func copySurface(into pointer: UnsafeMutablePointer<Float>) {
        numen.render.copySurface(data, pointer)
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
    public var space = Space()
    public var cameraRig: ((Scene) -> Camera)?
    public var features = FeatureList()
    public var lights: [SceneLight] = []
    public var rendering = Rendering()
    public var tracing = Tracing()
    public private(set) var meshes: [Mesh] = []

    public init() {}

    @discardableResult
    public func add(_ data: MeshData, material: Material = Material()) -> Mesh {
        let mesh = Mesh(data, material: material)
        meshes.append(mesh)
        return mesh
    }

    enum Pass { case shadow, reflection, main, water, looks, blended }

    func drawn(_ pass: Pass, width: Int, height: Int) -> [Mesh] {
        let camera = view
        let aspect = Float(width) / Float(max(height, 1))
        var matrix = camera.viewProjection(aspect, .ZeroToOne)
        if pass == .shadow {
            matrix = numen.render.lightViewProjection(environment, camera, .ZeroToOne)
        } else if pass == .reflection {
            matrix = matrix * numen.render.mirror(water.level)
        }
        let found = meshes.filter { item in
            guard item.indexCount > 0, item.visible, item.water == (pass == .water), !item.onlyReflected || pass == .reflection else { return false }
            switch pass {
            case .shadow: if !item.castsShadow || item.blended { return false }
            case .looks: if !item.looked || item.blended { return false }
            case .blended: if !item.blended { return false }
            case .reflection:
                if item.looked || numen.render.highest(item.cullBounds, item.transform) < water.level { return false }
            default: if item.looked { return false }
            }
            return item.material.followsCamera || numen.render.overlaps(item.cullBounds, item.transform, matrix)
        }
        guard pass == .blended else { return found }
        return found.filter { numen.render.blendOf($0.material.look.kind) == .Alpha } + found.filter { numen.render.blendOf($0.material.look.kind) != .Alpha }
    }

    public var view: Camera {
        guard followsPath else { return camera }
        if let cameraRig { return cameraRig(self) }
        return path.empty() ? camera : path.sample(Float(time), camera)
    }

    public var hasPath: Bool { cameraRig != nil || !path.empty() }
    var hasLooks: Bool { meshes.contains { $0.looked && $0.visible } }
    var hasBlended: Bool { meshes.contains { $0.blended && $0.visible } }

    var hasWater: Bool { meshes.contains { $0.water && $0.visible } }
    var reflects: Bool { water.planarReflection && hasWater }
    var triangles: Int { meshes.reduce(0) { $0 + $1.indexCount / 3 } }

    func advance(by seconds: Double) {
        if !paused { time += seconds * speed }
    }

    func prepare() {
        if followsSunPath, let sunPath { environment.sun = sunPath(time) }
        update?(self)
        features.prepare(time)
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

    func spaceConstants(width: Int, height: Int) -> [Float] {
        var out = [Float](repeating: 0, count: Int(numen.render.kSpaceFloats))
        let camera = view
        out.withUnsafeMutableBufferPointer {
            numen.render.packSpace(space, environment.sun, camera, Int32(width), Int32(height), $0.baseAddress)
        }
        return out
    }

    func lookConstants(_ mesh: Mesh) -> [Float] {
        var out = [Float](repeating: 0, count: Int(numen.render.kLookFloats))
        out.withUnsafeMutableBufferPointer { numen.render.packLook(mesh.material.look, $0.baseAddress) }
        return out
    }

    func drawConstants(_ mesh: Mesh) -> [Float] {
        var out = [Float](repeating: 0, count: Int(numen.render.kDrawFloats))
        let camera = view
        out.withUnsafeMutableBufferPointer {
            numen.render.packDraw(mesh.material, mesh.transform, camera, mesh.textures.mask, mesh.surfaced, $0.baseAddress)
        }
        if let instances = mesh.instances {
            out[66] = 1
            out[67] = instances.swayCoefficient
        }
        return out
    }
}

public enum Stage {
    case picture(Picture)
    case scene(Scene)
    case canvas(Canvas)
    case custom(Drawing)
}
