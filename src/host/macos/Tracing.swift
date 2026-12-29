import Foundation
import Metal
@_implementationOnly import NvmenLight
@_implementationOnly import NvmenLightCore
@_implementationOnly import NvmenLightScene
import NvmenRender
import OpenGL.GL3

public struct Tracing {
    public var shadows = false
    public var reflections = false
    public var ao = false
    public var gi = false
    public var path = false
    public var samples = 1
    public var denoise = true
    public var hardware = true
    public var occlusionRadius: Float = 1.5

    public init() {}

    public var inFrame: Bool { !path && (shadows || reflections || ao || gi) }
    public var mode: String { path ? "path" : inFrame ? "hybrid" : "raster" }
    public var flags: SIMD4<Float> { SIMD4(shadows ? 1 : 0, ao ? 1 : 0, gi ? 1 : 0, reflections ? 1 : 0) }
}

public struct TracedFrame<Image> {
    public let shade: Image
    public let indirect: Image
    public let reflection: Image
    public let flags: SIMD4<Float>
}

final class SceneMirror {
    private final class Seen {
        weak var mesh: Mesh?
        let id: UInt64
        init(_ mesh: Mesh, _ id: UInt64) {
            self.mesh = mesh
            self.id = id
        }
    }

    var mirror = nvmen.light.Mirror()
    private var seen: [ObjectIdentifier: Seen] = [:]
    private var next: UInt64 = 1
    private(set) var milliseconds: Double = 0

    private func key(_ mesh: Mesh) -> UInt64 {
        let identity = ObjectIdentifier(mesh)
        if let found = seen[identity], found.mesh === mesh { return found.id }
        let made = Seen(mesh, next)
        next += 1
        seen[identity] = made
        return made.id
    }

    private static func pointer<R>(_ texture: Texture?, _ body: (UnsafePointer<nvmen.render.TextureData>?) -> R) -> R {
        guard let texture else { return body(nil) }
        return withUnsafePointer(to: texture.data) { body($0) }
    }

    private static func local(_ light: SceneLight) -> nvmen.light.LocalLight? {
        guard light.enabled, light.light.intensity > 0 else { return nil }
        let source = light.light
        var l = nvmen.light.LocalLight()
        l.position = light.position
        l.direction = nvmen.normalize(light.direction)
        l.right = nvmen.normalize(light.right)
        l.radiance = nvmen.Vec3(x: source.colour.x * source.intensity, y: source.colour.y * source.intensity, z: source.colour.z * source.intensity)
        l.range = source.range.isFinite && source.range > 0 ? source.range : 0
        l.shadows = source.castsShadows
        l.radius = 0.05
        switch source.kind {
        case .Point:
            l.kind = .Point
        case .Spot:
            l.kind = .Spot
            l.cosInner = cos(source.innerConeAngle)
            l.cosOuter = cos(source.outerConeAngle)
        case .Area:
            l.kind = source.shape == .Disc ? .Disc : .Rectangle
            l.width = source.size.x
            l.height = source.size.y
            l.twoSided = source.twoSided
            l.shadows = true
        default:
            return nil
        }
        return l
    }

    func sync(_ scene: Scene, width: Int, height: Int, environment: Bool, levels: Int, path: Bool, probeInterval: Int = 1, every: (Int, Int, Int) = (1, 1, 1)) {
        let started = Date()
        let tracing = scene.tracing
        mirror.start(scene.view, scene.environment, Int32(max(width, 1)), Int32(max(height, 1)))
        for mesh in scene.meshes where mesh.indexCount > 0 && mesh.instances == nil {
            let id = key(mesh)
            if mirror.wants(id, Int64(mesh.revision), mesh.material) {
                let textures = mesh.textures
                Self.pointer(textures.albedo) { albedo in
                    Self.pointer(textures.orm) { orm in
                        Self.pointer(textures.emissive) { emissive in
                            mirror.build(id, Int64(mesh.revision), mesh.data, mesh.material, albedo, orm, emissive)
                        }
                    }
                }
            }
            mirror.place(id, mesh.transform, mesh.visible, mesh.castsShadow)
        }
        for light in scene.lights {
            if let made = Self.local(light) { mirror.addLight(made) }
        }
        let image = scene.rendering.image
        mirror.environmentScale = scene.environment.tone.ambient * (image.enabled ? image.diffuse : 1)
        mirror.settings.mode = path ? .Path : .Hybrid
        mirror.settings.samplesPerFrame = Int32(path ? min(max(tracing.samples, 1), 64) : 1)
        mirror.settings.denoise = tracing.denoise
        mirror.settings.denoiseUntil = 64
        mirror.settings.maxBounces = 6
        mirror.settings.shadows = tracing.shadows
        mirror.settings.occlusion = tracing.ao
        mirror.settings.indirect = tracing.gi
        mirror.settings.reflections = tracing.reflections
        mirror.settings.occlusionRadius = tracing.occlusionRadius
        mirror.settings.environment = environment && !path
        mirror.settings.environmentLevels = Float(max(levels, 1))
        mirror.settings.probeInterval = Int32(max(probeInterval, 1))
        mirror.settings.indirectEvery = Int32(every.0)
        mirror.settings.reflectionEvery = Int32(every.1)
        mirror.settings.occlusionEvery = Int32(every.2)
        mirror.finish()
        milliseconds = Date().timeIntervalSince(started) * 1000
    }
}

public final class MetalSceneTrace {
    private let light: MetalLight
    private let mirror = SceneMirror()
    public var cpuMilliseconds: Double { mirror.milliseconds }
    public var timeRender: ((MTLRenderPassDescriptor, String) -> Void)? {
        get { light.timeRender }
        set { light.timeRender = newValue }
    }
    public var timeCompute: ((MTLComputePassDescriptor, String) -> Void)? {
        get { light.timeCompute }
        set { light.timeCompute = newValue }
    }

    public init?(device: MTLDevice) {
        guard let made = MetalLight(device: device) else { return nil }
        light = made
    }

    public func encode(_ scene: Scene, commands: MTLCommandBuffer, width: Int, height: Int, environment: MTLTexture?) -> TracedFrame<MTLTexture>? {
        let tracing = scene.tracing
        guard tracing.inFrame, width > 0, height > 0 else { return nil }
        light.hardware = tracing.hardware
        mirror.sync(scene, width: (width + 1) / 2, height: (height + 1) / 2, environment: environment != nil, levels: environment?.mipmapLevelCount ?? 1,
                    path: false, probeInterval: 4, every: (2, 2, 2))
        guard let traced = light.encodeTrace(mirror.mirror.world(), commands: commands, fullWidth: width, fullHeight: height, environment: environment) else {
            return nil
        }
        return TracedFrame(shade: traced.shade, indirect: traced.indirect, reflection: traced.reflection, flags: tracing.flags)
    }

    public func path(_ scene: Scene, commands: MTLCommandBuffer, into target: MTLTexture, environment: MTLTexture?) {
        light.hardware = scene.tracing.hardware
        mirror.sync(scene, width: target.width, height: target.height, environment: false, levels: 1, path: true)
        light.encodePath(mirror.mirror.world(), commands: commands, into: target)
    }
}

public final class OpenGLSceneTrace {
    private let light: OpenGLLight
    private let mirror = SceneMirror()
    public var cpuMilliseconds: Double { mirror.milliseconds }
    public var mark: ((String) -> Void)? {
        get { light.mark }
        set { light.mark = newValue }
    }

    public init?() {
        guard let made = OpenGLLight() else { return nil }
        light = made
    }

    public func render(_ scene: Scene, width: Int, height: Int, environment: GLuint) -> TracedFrame<GLuint>? {
        let tracing = scene.tracing
        guard tracing.inFrame, width > 0, height > 0 else { return nil }
        var levels = 1
        if environment != 0 {
            var size: GLint = 1
            glActiveTexture(GLenum(GL_TEXTURE0 + 15))
            glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), environment)
            glGetTexLevelParameteriv(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X), 0, GLenum(GL_TEXTURE_WIDTH), &size)
            glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), 0)
            levels = 1 + Int(log2(Double(max(size, 1))))
        }
        mirror.sync(scene, width: (width + 3) / 4, height: (height + 3) / 4, environment: environment != 0, levels: levels, path: false, probeInterval: 8, every: (4, 2, 4))
        guard let traced = light.traceScene(mirror.mirror.world(), fullWidth: width, fullHeight: height, environment: environment) else { return nil }
        return TracedFrame(shade: traced.shade, indirect: traced.indirect, reflection: traced.reflection, flags: tracing.flags)
    }

    public func path(_ scene: Scene, width: Int, height: Int, into framebuffer: GLuint, environment: GLuint) {
        mirror.sync(scene, width: width, height: height, environment: false, levels: 1, path: true)
        light.path(mirror.mirror.world(), into: framebuffer, width: width, height: height)
    }
}

func tracingCommand(_ arguments: [String], _ scene: Scene) -> String {
    var t = scene.tracing
    let on: (String) -> Bool? = { $0 == "on" ? true : $0 == "off" ? false : nil }
    switch arguments.first {
    case nil, "status":
        guard arguments.count <= 1 else { return failure("usage: light status") }
    case "mode":
        guard arguments.count == 2 else { return failure("usage: light mode raster|hybrid|path") }
        switch arguments[1] {
        case "raster":
            t.path = false
            t.shadows = false
            t.reflections = false
            t.ao = false
            t.gi = false
        case "hybrid":
            t.path = false
            if !t.inFrame {
                t.shadows = true
                t.reflections = true
                t.ao = true
                t.gi = true
            }
        case "path":
            t.path = true
        default:
            return failure("usage: light mode raster|hybrid|path")
        }
    case "shadows", "reflections", "ao", "gi", "denoise", "hardware":
        guard arguments.count == 2, let value = on(arguments[1]) else { return failure("usage: light \(arguments[0]) on|off") }
        switch arguments[0] {
        case "shadows": t.shadows = value
        case "reflections": t.reflections = value
        case "ao": t.ao = value
        case "gi": t.gi = value
        case "denoise": t.denoise = value
        default: t.hardware = value
        }
    case "samples":
        guard arguments.count == 2, let n = Int(arguments[1]), n >= 1, n <= 64 else { return failure("usage: light samples N (1 to 64)") }
        t.samples = n
    default:
        return failure("usage: light [status | mode raster|hybrid|path | shadows|reflections|ao|gi on|off | samples N | denoise on|off | hardware on|off]")
    }
    scene.tracing = t
    let word: (Bool) -> String = { $0 ? "on" : "off" }
    return success([("mode", t.mode), ("shadows", word(t.shadows)), ("reflections", word(t.reflections)), ("ao", word(t.ao)), ("gi", word(t.gi)),
                    ("samples", String(t.samples)), ("denoise", word(t.denoise)), ("hardware", word(t.hardware))])
}
