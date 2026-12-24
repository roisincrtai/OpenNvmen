import Foundation
import NumenRender

public typealias Atlas = numen.render.Atlas
public typealias SpriteBatch = numen.render.SpriteBatch
public typealias Camera2D = numen.render.Camera2D

public enum Blend {
    case alpha
    case additive
}

public final class CanvasTexture {
    public let width: Int
    public let height: Int
    public private(set) var bytes: [UInt8]
    public let smooth: Bool
    public private(set) var version = 0

    init(width: Int, height: Int, bytes: [UInt8], smooth: Bool) {
        self.width = width
        self.height = height
        self.bytes = bytes
        self.smooth = smooth
    }

    public func replace(_ atlas: Atlas) {
        let data = atlas.bytes()
        bytes = Array(data)
        version += 1
    }
}

public struct CanvasLight {
    public var x: Float
    public var y: Float
    public var height: Float
    public var colour: (Float, Float, Float)
    public var radius: Float
    public var intensity: Float
    public var size: Float

    public init(x: Float, y: Float, height: Float = 40, colour: (Float, Float, Float) = (1, 1, 1), radius: Float = 200, intensity: Float = 1, size: Float = 8) {
        self.x = x
        self.y = y
        self.height = height
        self.colour = colour
        self.radius = radius
        self.intensity = intensity
        self.size = size
    }
}

public struct CanvasShadows {
    public var mask: Int
    public var x: Float
    public var y: Float
    public var width: Float
    public var height: Float

    public init(mask: Int, x: Float, y: Float, width: Float, height: Float) {
        self.mask = mask
        self.x = x
        self.y = y
        self.width = width
        self.height = height
    }
}

public final class CanvasLayer {
    public static let maximumLights = 24
    public var texture: Int
    public var blend: Blend
    public var transform: [Float] = [1, 0, 0, 0, 1, 0]
    public var batch = SpriteBatch()
    public var visible = true
    public var normals: Int?
    public var ambient: (Float, Float, Float) = (1, 1, 1)
    public var lights: [CanvasLight] = []
    public var shadows: CanvasShadows?

    public init(texture: Int, blend: Blend = .alpha) {
        self.texture = texture
        self.blend = blend
    }

    public func view(_ camera: Camera2D, aspect: Float, parallax: numen.Vec2 = numen.Vec2(x: 1, y: 1), anchor: numen.Vec2 = numen.Vec2()) {
        let m = camera.transform(aspect, parallax, anchor)
        transform = [m[0], m[1], m[2], m[3], m[4], m[5]]
    }

    public func screen(width: Float, height: Float) {
        transform = [2 / width, 0, -1, 0, 2 / height, -1]
    }

    var floats: Int { Int(batch.floats()) }

    var lit: Bool { normals != nil || !lights.isEmpty }

    func lighting(textures: Int) -> [Float] {
        let used = Array(lights.prefix(Self.maximumLights))
        let mapped = normals.map { $0 >= 0 && $0 < textures } ?? false
        let masked = shadows.map { $0.mask >= 0 && $0.mask < textures && $0.width > 0 && $0.height > 0 } ?? false
        var out: [Float] = [ambient.0, ambient.1, ambient.2, 0, Float(used.count), mapped ? 1 : 0, masked ? 1 : 0, 0]
        if let shadows, masked {
            out += [shadows.x, shadows.y, shadows.width, shadows.height]
        } else {
            out += [0, 0, 1, 1]
        }
        for light in used {
            out += [light.x, light.y, light.height, max(light.radius, 0.001)]
            out += [light.colour.0 * light.intensity, light.colour.1 * light.intensity, light.colour.2 * light.intensity, max(light.size, 0)]
        }
        out += [Float](repeating: 0, count: (Self.maximumLights - used.count) * 8)
        return out
    }
}

public final class Canvas {
    public var clear: (Float, Float, Float) = (0, 0, 0)
    public var time: Double = 0
    public var paused = false
    public var speed: Double = 1
    public let step: Double
    public private(set) var ticks = 0
    public var tick: ((Canvas) -> Void)?
    public var draw: ((Canvas) -> Void)?
    public private(set) var textures: [CanvasTexture] = []
    public var layers: [CanvasLayer] = []
    public var aspect: Float = 16.0 / 9.0
    public var width = 1
    public var height = 1
    private var pending: Double = 0
    private var drawnAt = -1
    private var drawnAspect: Float = 0

    public init(step: Double = 1.0 / 120.0) {
        self.step = step
    }

    @discardableResult
    public func texture(_ atlas: Atlas, smooth: Bool = true) -> Int {
        textures.append(CanvasTexture(width: Int(atlas.width()), height: Int(atlas.height()), bytes: Array(atlas.bytes()), smooth: smooth))
        return textures.count - 1
    }

    @discardableResult
    public func layer(_ texture: Int, blend: Blend = .alpha) -> CanvasLayer {
        let layer = CanvasLayer(texture: texture, blend: blend)
        layers.append(layer)
        return layer
    }

    var quads: Int { layers.reduce(0) { $0 + ($1.visible ? $1.floats / Int(numen.render.kSpriteFloats * numen.render.kSpriteVertices) : 0) } }

    func advance(by seconds: Double) {
        guard !paused else { return }
        run(seconds * speed)
    }

    func run(_ seconds: Double) {
        pending += seconds
        while pending >= step * 0.999 {
            pending -= step
            time += step
            ticks += 1
            tick?(self)
        }
        if pending < 0 { pending = 0 }
    }

    public func advanceSteps(_ count: Int) {
        for _ in 0..<max(count, 0) {
            time += step
            ticks += 1
            tick?(self)
        }
    }

    func prepare(width: Int, height: Int) {
        self.width = max(width, 1)
        self.height = max(height, 1)
        let shape = Float(self.width) / Float(self.height)
        guard drawnAt != ticks || drawnAspect != shape else { return }
        aspect = shape
        drawnAt = ticks
        drawnAspect = shape
        draw?(self)
    }

    public func redrawNow() {
        drawnAt = -1
    }
}
