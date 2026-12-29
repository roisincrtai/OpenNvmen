import Foundation
import NvmenRender

public typealias Rendering = nvmen.render.Rendering
public typealias LightSource = nvmen.scene.Light

public struct SceneLight {
    public var light: LightSource
    public var position: nvmen.Vec3
    public var direction: nvmen.Vec3
    public var right: nvmen.Vec3
    public var enabled = true

    public init(_ light: LightSource, position: nvmen.Vec3, direction: nvmen.Vec3 = nvmen.Vec3(x: 0, y: -1, z: 0),
                right: nvmen.Vec3 = nvmen.Vec3(x: 1, y: 0, z: 0)) {
        self.light = light
        self.position = position
        self.direction = direction
        self.right = right
    }

    public static func colour(kelvin: Float) -> nvmen.Vec3 { nvmen.render.blackbody(kelvin) }

    public static func point(_ position: nvmen.Vec3, colour: nvmen.Vec3, intensity: Float, range: Float = .infinity, shadows: Bool = true) -> SceneLight {
        var l = LightSource()
        l.kind = .Point
        l.colour = colour
        l.intensity = intensity
        l.range = range
        l.castsShadows = shadows
        return SceneLight(l, position: position)
    }

    public static func spot(_ position: nvmen.Vec3, toward target: nvmen.Vec3, colour: nvmen.Vec3, intensity: Float, angle: Float,
                            inner: Float? = nil, range: Float = .infinity, shadows: Bool = true) -> SceneLight {
        var l = LightSource()
        l.kind = .Spot
        l.colour = colour
        l.intensity = intensity
        l.range = range
        l.outerConeAngle = angle
        l.innerConeAngle = inner ?? angle * 0.7
        l.castsShadows = shadows
        let d = nvmen.Vec3(x: target.x - position.x, y: target.y - position.y, z: target.z - position.z)
        return SceneLight(l, position: position, direction: d)
    }

    public static func area(_ position: nvmen.Vec3, facing direction: nvmen.Vec3, right: nvmen.Vec3, size: nvmen.Vec2, colour: nvmen.Vec3,
                            intensity: Float, disc: Bool = false, twoSided: Bool = false, range: Float = .infinity) -> SceneLight {
        var l = LightSource()
        l.kind = .Area
        l.shape = disc ? .Disc : .Rectangle
        l.size = size
        l.colour = colour
        l.intensity = intensity
        l.twoSided = twoSided
        l.range = range
        l.castsShadows = false
        return SceneLight(l, position: position, direction: direction, right: right)
    }
}

struct ShadowWork {
    var index: Int
    var matrix: nvmen.Mat4
    var casters: [Mesh]
}

final class SceneLighting {
    var lights = nvmen.render.LightList()
    var cascades = nvmen.render.Cascades()
    var history = nvmen.render.FrameHistory()
    private(set) var dueCascades: [ShadowWork] = []
    private var cascadeSignatures: [[Float]] = Array(repeating: [], count: 4)
    private var tileSignatures: [[Float]] = []
    private var frameIndex = 0
    private var skySignature: [Float] = []
    private var skyFrames = 0
    private var skyStage: Int?
    static let skyStages = 4

    static func samples(_ scene: Scene) -> Int {
        let asked = Int(scene.rendering.post.multisamples)
        guard asked > 1, !scene.space.enabled, !scene.hasLooks, !scene.space.bloom.enabled else { return 1 }
        return asked >= 4 ? 4 : 2
    }

    func temporal(_ scene: Scene, multisamples: Int) -> Bool {
        scene.rendering.post.antiAliasing == .Taa && multisamples == 1 && !scene.space.enabled
    }

    var temporalView: [Float] {
        var m = nvmen.render.inverseViewProjection(history)
        var out: [Float] = []
        withUnsafeBytes(of: &m) { out.append(contentsOf: $0.bindMemory(to: Float.self)) }
        return out
    }

    func prepare(_ scene: Scene, width: Int, height: Int, depth: nvmen.ClipDepth, exact: Bool, temporal: Bool = false) {
        let camera = scene.view
        let aspect = Float(width) / Float(max(height, 1))
        frameIndex += 1
        nvmen.render.advanceHistory(&history, camera, Int32(width), Int32(height), depth, temporal, exact)
        lights.clear()
        for item in scene.lights where item.enabled {
            _ = lights.add(item.light, item.position, item.direction, item.right)
        }
        lights.build(camera, aspect, scene.rendering.clusters, scene.rendering.localShadows, depth)
        dueCascades = []
        guard scene.shadows else {
            cascades = nvmen.render.Cascades()
            cascadeSignatures = Array(repeating: [], count: 4)
            return
        }
        let fresh = nvmen.render.cascadesFor(scene.environment, scene.rendering.cascades, camera, aspect, depth)
        let reset = fresh.count != cascades.count || fresh.tileSize != cascades.tileSize
        if reset { cascadeSignatures = Array(repeating: [], count: 4) }
        let periods = [1, 2, 4, 4], offsets = [0, 1, 2, 0]
        for i in 0..<Int(fresh.count) {
            let periodic = frameIndex % periods[i] == offsets[i]
            let drift = reset ? Float.infinity : nvmen.render.cascadeDrift(cascades, fresh, Int32(i))
            guard exact || reset || periodic || drift > 0.04 || scene.rendering.cascades.everyFrame else { continue }
            let matrix = nvmen.render.cascadeMatrix(fresh, Int32(i))
            let casters = scene.casters(matrix)
            let signature = Self.signature(matrix, casters, scene)
            guard signature != cascadeSignatures[i] else { continue }
            cascadeSignatures[i] = signature
            if reset {
                cascades = fresh
            } else {
                nvmen.render.adoptCascade(&cascades, fresh, Int32(i))
            }
            dueCascades.append(ShadowWork(index: i, matrix: matrix, casters: casters))
        }
        if reset { cascades = fresh }
    }

    func dueTiles(_ scene: Scene, recreated: Bool) -> [ShadowWork] {
        let count = Int(lights.shadowTileCount())
        if recreated || tileSignatures.count != count { tileSignatures = Array(repeating: [], count: count) }
        var work: [ShadowWork] = []
        for i in 0..<count {
            let tile = nvmen.render.shadowTileOf(lights, Int32(i))
            let casters = scene.casters(tile.matrix)
            var signature = Self.signature(tile.matrix, casters, scene)
            signature += [tile.rect.x, tile.rect.y, tile.rect.z]
            guard signature != tileSignatures[i] else { continue }
            tileSignatures[i] = signature
            work.append(ShadowWork(index: i, matrix: tile.matrix, casters: casters))
        }
        return work
    }

    func forgetTiles() { tileSignatures = [] }

    private static func signature(_ matrix: nvmen.Mat4, _ casters: [Mesh], _ scene: Scene) -> [Float] {
        var out: [Float] = []
        out.reserveCapacity(16 + casters.count * 13)
        var m = matrix
        withUnsafeBytes(of: &m) { out.append(contentsOf: $0.bindMemory(to: Float.self)) }
        let eye = scene.view.position
        for item in casters {
            let id = UInt(bitPattern: ObjectIdentifier(item).hashValue)
            out.append(Float(bitPattern: UInt32(truncatingIfNeeded: id)))
            out.append(Float(bitPattern: UInt32(truncatingIfNeeded: id >> 32)))
            out.append(Float(item.revision))
            let t = item.transform
            out += [t.position.x, t.position.y, t.position.z, t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w, t.scale.x, t.scale.y, t.scale.z]
            if item.material.followsCamera { out += [eye.x, eye.y, eye.z] }
        }
        return out
    }

    func imageLit(_ scene: Scene) -> Bool { scene.rendering.image.enabled && !scene.space.enabled }

    func environmentLevels(_ scene: Scene) -> Int {
        let size = max(16, Int(scene.rendering.image.size))
        return min(6, Int(nvmen.render.mipCount(Int32(size), Int32(size))))
    }

    func constants(_ scene: Scene, width: Int, height: Int, depth: nvmen.ClipDepth, ySign: Float, reflection: Bool, levels: Int) -> [Float] {
        var out = scene.frameConstants(width: width, height: height, depth: depth, ySign: ySign, reflection: reflection)
        var view = nvmen.render.RenderingView()
        view.camera = scene.view
        view.width = Int32(width)
        view.height = Int32(height)
        view.depth = depth
        view.reflection = reflection
        view.imageLighting = imageLit(scene) && levels > 0
        view.environmentLevels = Float(max(levels, 1))
        view.exposure = scene.environment.tone.exposure
        out.withUnsafeMutableBufferPointer {
            nvmen.render.packRendering(view, scene.environment, scene.rendering, cascades, lights, history, $0.baseAddress)
        }
        return out
    }

    func skyStages(_ frame: [Float], baked: Bool, exact: Bool) -> Range<Int> {
        let picked = Array(frame[32..<52]) + Array(frame[84..<92])
        let moving = frame[84] > 0 && (frame[88] != 0 || frame[89] != 0)
        let differs = picked.count != skySignature.count || zip(picked, skySignature).contains { abs($0 - $1) > 2e-3 * max(0.05, abs($1)) }
        skyFrames += 1
        if differs || (moving && skyFrames >= 32) || exact {
            skySignature = picked
            skyFrames = 0
            if !baked || exact {
                skyStage = nil
                return 0..<Self.skyStages
            }
            skyStage = 0
        }
        guard let stage = skyStage else { return 0..<0 }
        skyStage = stage + 1 < Self.skyStages ? stage + 1 : nil
        return stage..<(stage + 1)
    }
}

extension Scene {
    func casters(_ matrix: nvmen.Mat4) -> [Mesh] {
        meshes.filter { item in
            guard item.indexCount > 0, item.visible, !item.water, item.castsShadow, !item.blended, !item.onlyReflected else { return false }
            return item.material.followsCamera || nvmen.render.overlaps(item.cullBounds, item.transform, matrix)
        }
    }
}
