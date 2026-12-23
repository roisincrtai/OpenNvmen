import Foundation
import NumenRender

public typealias Rendering = numen.render.Rendering
public typealias LightSource = numen.scene.Light

public struct SceneLight {
    public var light: LightSource
    public var position: numen.Vec3
    public var direction: numen.Vec3
    public var right: numen.Vec3
    public var enabled = true

    public init(_ light: LightSource, position: numen.Vec3, direction: numen.Vec3 = numen.Vec3(x: 0, y: -1, z: 0),
                right: numen.Vec3 = numen.Vec3(x: 1, y: 0, z: 0)) {
        self.light = light
        self.position = position
        self.direction = direction
        self.right = right
    }

    public static func colour(kelvin: Float) -> numen.Vec3 { numen.render.blackbody(kelvin) }

    public static func point(_ position: numen.Vec3, colour: numen.Vec3, intensity: Float, range: Float = .infinity, shadows: Bool = true) -> SceneLight {
        var l = LightSource()
        l.kind = .Point
        l.colour = colour
        l.intensity = intensity
        l.range = range
        l.castsShadows = shadows
        return SceneLight(l, position: position)
    }

    public static func spot(_ position: numen.Vec3, toward target: numen.Vec3, colour: numen.Vec3, intensity: Float, angle: Float,
                            inner: Float? = nil, range: Float = .infinity, shadows: Bool = true) -> SceneLight {
        var l = LightSource()
        l.kind = .Spot
        l.colour = colour
        l.intensity = intensity
        l.range = range
        l.outerConeAngle = angle
        l.innerConeAngle = inner ?? angle * 0.7
        l.castsShadows = shadows
        let d = numen.Vec3(x: target.x - position.x, y: target.y - position.y, z: target.z - position.z)
        return SceneLight(l, position: position, direction: d)
    }

    public static func area(_ position: numen.Vec3, facing direction: numen.Vec3, right: numen.Vec3, size: numen.Vec2, colour: numen.Vec3,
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

final class SceneLighting {
    var lights = numen.render.LightList()
    var cascades = numen.render.Cascades()
    var history = numen.render.FrameHistory()
    private var skySignature: [Float] = []
    private var skyFrames = 0

    func prepare(_ scene: Scene, width: Int, height: Int, depth: numen.ClipDepth) {
        let camera = scene.view
        let aspect = Float(width) / Float(max(height, 1))
        lights.clear()
        for item in scene.lights where item.enabled {
            _ = lights.add(item.light, item.position, item.direction, item.right)
        }
        lights.build(camera, aspect, scene.rendering.clusters, scene.rendering.localShadows, depth)
        if scene.shadows {
            cascades = numen.render.cascadesFor(scene.environment, scene.rendering.cascades, camera, aspect, depth)
        } else {
            cascades = numen.render.Cascades()
        }
    }

    func imageLit(_ scene: Scene) -> Bool { scene.rendering.image.enabled && !scene.space.enabled }

    func environmentLevels(_ scene: Scene) -> Int {
        let size = max(16, Int(scene.rendering.image.size))
        return min(6, Int(numen.render.mipCount(Int32(size), Int32(size))))
    }

    func constants(_ scene: Scene, width: Int, height: Int, depth: numen.ClipDepth, ySign: Float, reflection: Bool, levels: Int) -> [Float] {
        var out = scene.frameConstants(width: width, height: height, depth: depth, ySign: ySign, reflection: reflection)
        var view = numen.render.RenderingView()
        view.camera = scene.view
        view.width = Int32(width)
        view.height = Int32(height)
        view.depth = depth
        view.reflection = reflection
        view.imageLighting = imageLit(scene) && levels > 0
        view.environmentLevels = Float(max(levels, 1))
        view.exposure = scene.environment.tone.exposure
        out.withUnsafeMutableBufferPointer {
            numen.render.packRendering(view, scene.environment, scene.rendering, cascades, lights, history, $0.baseAddress)
        }
        return out
    }

    func skyChanged(_ frame: [Float], force: Bool) -> Bool {
        let picked = Array(frame[32..<52]) + Array(frame[84..<92])
        let moving = frame[84] > 0 && (frame[88] != 0 || frame[89] != 0)
        let differs = picked.count != skySignature.count || zip(picked, skySignature).contains { abs($0 - $1) > 2e-3 * max(0.05, abs($1)) }
        skyFrames += 1
        guard force || differs || (moving && skyFrames >= 8) else { return false }
        skySignature = picked
        skyFrames = 0
        return true
    }
}

extension Scene {
    func casters(_ matrix: numen.Mat4) -> [Mesh] {
        meshes.filter { item in
            guard item.indexCount > 0, item.visible, !item.water, item.castsShadow, !item.blended else { return false }
            return item.material.followsCamera || numen.render.overlaps(item.data.bounds, item.transform, matrix)
        }
    }
}
