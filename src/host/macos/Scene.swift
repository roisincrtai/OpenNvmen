import Foundation
import NvmenRender

public typealias Camera = nvmen.render.Camera
public typealias CameraPath = nvmen.render.CameraPath
public typealias Environment = nvmen.render.Environment
public typealias WaterLook = nvmen.render.WaterLook
public typealias Material = nvmen.render.Material
public typealias MeshData = nvmen.render.MeshData
public typealias Transform = nvmen.Transform
public typealias Sun = nvmen.render.Sun
public typealias Space = nvmen.render.Space
public typealias Look = nvmen.render.Look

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
    private(set) var bounds: nvmen.Bounds3
    private(set) var surfaced: Bool
    public internal(set) var instances: Instances?
    var cullBounds: nvmen.Bounds3 { instances?.bounds ?? bounds }
    var before: (transform: Transform, frame: Int)?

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
    var blended: Bool { looked && nvmen.render.blendOf(material.look.kind) != .Opaque }

    func copyVertices(into pointer: UnsafeMutablePointer<Float>) {
        nvmen.render.copyVertices(data, pointer)
    }

    func copyIndices(into pointer: UnsafeMutablePointer<UInt32>) {
        nvmen.render.copyIndices(data, pointer)
    }

    func copySurface(into pointer: UnsafeMutablePointer<Float>) {
        nvmen.render.copySurface(data, pointer)
    }
}

public final class Scene {
    public var camera = Camera()
    public var path = CameraPath()
    public var followsPath = true
    public var environment = Environment()
    public var water = WaterLook()
    public var time: Double = 0
    private var drawnFrames = 0
    public var paused = false
    public var speed: Double = 1
    public var sunPath: ((Double) -> Sun)?
    public var followsSunPath = true
    public var update: ((Scene) -> Void)?
    public var updatesUnseen = false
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
            matrix = nvmen.render.lightViewProjection(environment, camera, .ZeroToOne)
        } else if pass == .reflection {
            matrix = matrix * nvmen.render.mirror(water.level)
        }
        let found = meshes.filter { item in
            guard item.indexCount > 0, item.visible, item.water == (pass == .water), !item.onlyReflected || pass == .reflection else { return false }
            switch pass {
            case .shadow: if !item.castsShadow || item.blended { return false }
            case .looks: if !item.looked || item.blended { return false }
            case .blended: if !item.blended { return false }
            case .reflection:
                if item.looked || nvmen.render.highest(item.cullBounds, item.transform) < water.level { return false }
            default: if item.looked { return false }
            }
            return item.material.followsCamera || nvmen.render.overlaps(item.cullBounds, item.transform, matrix)
        }
        guard pass == .blended else { return found }
        return found.filter { nvmen.render.blendOf($0.material.look.kind) == .Alpha } + found.filter { nvmen.render.blendOf($0.material.look.kind) != .Alpha }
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

    func frameConstants(width: Int, height: Int, depth: nvmen.ClipDepth, ySign: Float, reflection: Bool) -> [Float] {
        var view = nvmen.render.View()
        view.camera = self.view
        view.width = Int32(width)
        view.height = Int32(height)
        view.depth = depth
        view.ySign = ySign
        var out = [Float](repeating: 0, count: Int(nvmen.render.kFrameFloats))
        out.withUnsafeMutableBufferPointer {
            nvmen.render.packFrame(view, environment, water, Float(time), reflection, $0.baseAddress)
        }
        return out
    }

    func spaceConstants(width: Int, height: Int) -> [Float] {
        var out = [Float](repeating: 0, count: Int(nvmen.render.kSpaceFloats))
        let camera = view
        out.withUnsafeMutableBufferPointer {
            nvmen.render.packSpace(space, environment.sun, camera, Int32(width), Int32(height), $0.baseAddress)
        }
        return out
    }

    func lookConstants(_ mesh: Mesh) -> [Float] {
        var out = [Float](repeating: 0, count: Int(nvmen.render.kLookFloats))
        out.withUnsafeMutableBufferPointer { nvmen.render.packLook(mesh.material.look, $0.baseAddress) }
        return out
    }

    func moved(width: Int, height: Int) -> [(mesh: Mesh, carry: [Float])] {
        drawn(.main, width: width, height: height).compactMap { mesh in
            guard !mesh.material.followsCamera, let before = mesh.before, before.frame == drawnFrames, !Scene.same(before.transform, mesh.transform) else { return nil }
            var out = [Float](repeating: 0, count: Int(nvmen.render.kCarryFloats))
            out.withUnsafeMutableBufferPointer { nvmen.render.packCarry(mesh.transform, before.transform, $0.baseAddress) }
            return (mesh, out)
        }
    }

    func rememberPlaces() {
        drawnFrames += 1
        for mesh in meshes where mesh.visible { mesh.before = (mesh.transform, drawnFrames) }
    }

    private static func same(_ a: Transform, _ b: Transform) -> Bool {
        a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z
            && a.rotation.x == b.rotation.x && a.rotation.y == b.rotation.y && a.rotation.z == b.rotation.z && a.rotation.w == b.rotation.w
            && a.scale.x == b.scale.x && a.scale.y == b.scale.y && a.scale.z == b.scale.z
    }

    func drawConstants(_ mesh: Mesh) -> [Float] {
        var out = [Float](repeating: 0, count: Int(nvmen.render.kDrawFloats))
        let camera = view
        out.withUnsafeMutableBufferPointer {
            nvmen.render.packDraw(mesh.material, mesh.transform, camera, mesh.textures.mask, mesh.surfaced, $0.baseAddress)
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
