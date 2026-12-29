import AppKit
import Metal
import MetalKit
import NvmenRender

final class MetalSurface: MTKView {
    var retina = true

    override func setFrameSize(_ size: NSSize) {
        super.setFrameSize(size)
        fit()
    }

    override func viewDidChangeBackingProperties() {
        super.viewDidChangeBackingProperties()
        fit()
    }

    func fit() {
        if !retina { drawableSize = CGSize(width: max(bounds.width, 1), height: max(bounds.height, 1)) }
    }
}

final class MetalGraphics: Graphics {
    let kind = GraphicsKind.metal
    let view: NSView
    let retina: Bool
    private let surface: MetalSurface
    private let device: MTLDevice
    private let queue: MTLCommandQueue
    private let pipeline: MTLRenderPipelineState
    private var scenery: MetalScenery?
    var frameBudget = 1000.0 / 60
    var adaptiveScale = false
    private var scale = RenderScale()
    var renderScale: Double { scale.value }
    var ready: (() -> Void)?
    var recorder: Recorder? {
        didSet { surface.framebufferOnly = recorder == nil }
    }
    private var sprites: MetalCanvas?
    private let sceneryReady = DispatchSemaphore(value: 0)
    private var madeScenery: MetalScenery?
    private var sceneryStarted = false
    private let timing = NSLock()
    private var timings = Timings()
    private static let framesInFlight = 3
    private static let drawablesAhead = 2
    private let inFlight = DispatchSemaphore(value: MetalGraphics.framesInFlight)
    private let ahead = DispatchSemaphore(value: MetalGraphics.drawablesAhead)
    private var ring: [MTLBuffer?] = Array(repeating: nil, count: MetalGraphics.framesInFlight)
    private var ringIndex = 0

    private static let shaders = """
    #include <metal_stdlib>
    using namespace metal;

    struct Vertex {
        packed_float2 point;
        packed_float4 colour;
    };

    struct Shaded {
        float4 position [[position]];
        float4 colour;
    };

    vertex Shaded shape_vertex(uint id [[vertex_id]], const device Vertex *vertices [[buffer(0)]]) {
        Shaded out;
        out.position = float4(float2(vertices[id].point), 0.0, 1.0);
        out.colour = float4(vertices[id].colour);
        return out;
    }

    fragment float4 shape_fragment(Shaded in [[stage_in]]) {
        return in.colour;
    }
    """

    init?(frame: NSRect, retina: Bool) {
        guard let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue() else { return nil }
        guard let library = try? device.makeLibrary(source: Self.shaders, options: nil),
              let vertex = library.makeFunction(name: "shape_vertex"),
              let fragment = library.makeFunction(name: "shape_fragment") else { return nil }
        let description = MTLRenderPipelineDescriptor()
        description.vertexFunction = vertex
        description.fragmentFunction = fragment
        description.colorAttachments[0].pixelFormat = .bgra8Unorm
        guard let pipeline = try? device.makeRenderPipelineState(descriptor: description) else { return nil }
        let surface = MetalSurface(frame: frame, device: device)
        surface.retina = retina
        surface.colorPixelFormat = .bgra8Unorm
        surface.isPaused = true
        surface.enableSetNeedsDisplay = false
        surface.autoResizeDrawable = retina
        surface.fit()
        if let layer = surface.layer as? CAMetalLayer {
            layer.maximumDrawableCount = 3
            layer.allowsNextDrawableTimeout = true
        }
        self.retina = retina
        self.device = device
        self.queue = queue
        self.pipeline = pipeline
        self.surface = surface
        self.view = surface
    }

    var gpuPasses: [(name: String, milliseconds: Double)] { scenery?.clock?.totals.passes ?? [] }

    var gpuMilliseconds: Double {
        timing.lock()
        defer { timing.unlock() }
        return timings.average
    }

    private func vertexBuffer(_ vertices: [Float]) -> MTLBuffer? {
        let length = vertices.count * MemoryLayout<Float>.stride
        ringIndex = (ringIndex + 1) % ring.count
        if let buffer = ring[ringIndex], buffer.length >= length {
            vertices.withUnsafeBytes { buffer.contents().copyMemory(from: $0.baseAddress!, byteCount: length) }
            return buffer
        }
        let buffer = device.makeBuffer(bytes: vertices, length: max(length, 4096), options: .storageModeShared)
        ring[ringIndex] = buffer
        return buffer
    }

    private func encode(_ picture: Picture, into texture: MTLTexture, on commands: MTLCommandBuffer) {
        let pass = MTLRenderPassDescriptor()
        let (r, g, b, a) = picture.clear.unit
        pass.colorAttachments[0].texture = texture
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColor(red: Double(r), green: Double(g), blue: Double(b), alpha: Double(a))
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        let vertices = picture.vertices
        if !vertices.isEmpty, let buffer = vertexBuffer(vertices) {
            encoder.setRenderPipelineState(pipeline)
            encoder.setVertexBuffer(buffer, offset: 0, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: vertices.count / Picture.floatsPerVertex)
        }
        encoder.endEncoding()
    }

    private func startScenery() {
        guard !sceneryStarted else { return }
        sceneryStarted = true
        let device = self.device, ready = sceneryReady
        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let made = MetalScenery(device: device)
            self?.timing.lock()
            self?.madeScenery = made
            self?.timing.unlock()
            ready.signal()
        }
    }

    private func takeScenery() {
        guard scenery == nil else { return }
        timing.lock()
        scenery = madeScenery
        timing.unlock()
    }

    private func waitForScenery() {
        startScenery()
        takeScenery()
        if scenery == nil {
            sceneryReady.wait()
            sceneryReady.signal()
            takeScenery()
        }
    }

    private func encode(_ stage: Stage, into texture: MTLTexture, on commands: MTLCommandBuffer) -> Bool {
        switch stage {
        case .picture(let picture):
            encode(picture, into: texture, on: commands)
            return true
        case .scene(let scene):
            startScenery()
            takeScenery()
            guard let scenery else { return false }
            scenery.encode(scene, into: texture, on: commands)
            return true
        case .canvas(let canvas):
            if sprites == nil { sprites = MetalCanvas(device: device) }
            sprites?.encode(canvas, into: texture, on: commands)
            return true
        case .custom(let drawing):
            drawing.draw(into: texture, commands: commands)
            return true
        }
    }

    func draw(_ stage: Stage) -> Bool {
        if case .scene = stage, scenery == nil {
            startScenery()
            takeScenery()
            if scenery == nil { return false }
        }
        guard ahead.wait(timeout: .now()) == .success else { return false }
        guard inFlight.wait(timeout: .now()) == .success else {
            ahead.signal()
            return false
        }
        guard let layer = surface.layer as? CAMetalLayer, let drawable = layer.nextDrawable(),
              let commands = queue.makeCommandBuffer() else {
            inFlight.signal()
            ahead.signal()
            return false
        }
        let ahead = self.ahead, ready = self.ready
        drawable.addPresentedHandler { _ in
            ahead.signal()
            if let ready { DispatchQueue.main.async(execute: ready) }
        }
        if case .scene = stage {
            scale.adapt(gpu: gpuMilliseconds, budget: frameBudget, enabled: adaptiveScale)
            scenery?.scale = scale.value
        }
        _ = encode(stage, into: drawable.texture, on: commands)
        if let recorder, !drawable.texture.isFramebufferOnly { recorder.take(drawable.texture, on: commands) }
        let inFlight = self.inFlight
        commands.addCompletedHandler { [weak self] buffer in
            inFlight.signal()
            if let ready { DispatchQueue.main.async(execute: ready) }
            let milliseconds = (buffer.gpuEndTime - buffer.gpuStartTime) * 1000
            guard let self, milliseconds > 0 else { return }
            self.timing.lock()
            self.timings.add(milliseconds)
            self.timing.unlock()
        }
        commands.present(drawable)
        commands.commit()
        return true
    }

    func read(_ stage: Stage) -> Pixels? {
        let (width, height) = pixelSize
        let description = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: width, height: height, mipmapped: false)
        description.usage = [.renderTarget]
        description.storageMode = .shared
        if case .scene = stage { waitForScenery() }
        guard let texture = device.makeTexture(descriptor: description), let commands = queue.makeCommandBuffer() else { return nil }
        scenery?.waitForFeatures = true
        scenery?.scale = 1
        _ = encode(stage, into: texture, on: commands)
        scenery?.waitForFeatures = false
        scenery?.scale = scale.value
        commands.commit()
        commands.waitUntilCompleted()
        var bytes = [UInt8](repeating: 0, count: width * height * 4)
        texture.getBytes(&bytes, bytesPerRow: width * 4, from: MTLRegionMake2D(0, 0, width, height), mipmapLevel: 0)
        for i in stride(from: 0, to: bytes.count, by: 4) { bytes.swapAt(i, i + 2) }
        return Pixels(width: width, height: height, rgba: bytes)
    }
}

final class MetalScenery {
    private let device: MTLDevice
    private var sky: MTLRenderPipelineState?
    private var skyReflected: MTLRenderPipelineState?
    private var mesh: MTLRenderPipelineState?
    private var meshReflected: MTLRenderPipelineState?
    private var water: MTLRenderPipelineState?
    private var tone: MTLRenderPipelineState?
    private var temporal: MTLRenderPipelineState?
    private var histories: [MTLTexture?] = [nil, nil]
    private var historyIndex = 0
    private var motionPass: MTLRenderPipelineState?
    private var motion: MTLTexture?
    private var shadow: MTLRenderPipelineState?
    private var shadowMap: MTLTexture?
    private var noShadow: MTLTexture?
    private let depthOn: MTLDepthStencilState?
    private let depthOff: MTLDepthStencilState?
    private let depthFar: MTLDepthStencilState?
    private var buffers: [ObjectIdentifier: (vertices: MTLBuffer, indices: MTLBuffer, revision: Int)] = [:]
    private var spaceWork: MetalSpace?
    private var size = (width: 0, height: 0)
    private var colour: MTLTexture?
    private var depth: MTLTexture?
    private var behind: MTLTexture?
    private var hdr: MTLTexture?
    private var mirrored: MTLTexture?
    private var mirroredDepth: MTLTexture?
    private var depthCopy: MTLTexture?
    private var colourCopy: MTLTexture?
    private var featureWork: MetalFeatures?
    var waitForFeatures = false
    var scale = 1.0
    private var upscale: MTLRenderPipelineState?
    private var low: MTLTexture?
    private var lighting: MetalLighting?
    private let sceneLighting = SceneLighting()
    private var multisamples = 1
    private var library: MTLLibrary?
    private var trace: MetalSceneTrace?
    private var instanceWork: MetalInstances?
    private var occlusionDepthPass: MTLRenderPipelineState?
    private var occlusionPass: MTLRenderPipelineState?
    private var occlusionBlur: MTLRenderPipelineState?
    private var occlusionDepth: MTLTexture?
    private var occlusionRaw: MTLTexture?
    private var occlusionMap: MTLTexture?
    private var lumaPass: MTLRenderPipelineState?
    private var exposurePass: MTLRenderPipelineState?
    private var lumaMap: MTLTexture?
    private var exposures: [MTLTexture?] = [nil, nil]
    private var exposureIndex = 0
    private var exposureValid = false
    private var exposureClock = CFAbsoluteTimeGetCurrent()
    private var traceTried = false
    private(set) var clock: MetalPassClock?

    init(device: MTLDevice) {
        self.device = device
        let on = MTLDepthStencilDescriptor()
        on.depthCompareFunction = .less
        on.isDepthWriteEnabled = true
        depthOn = device.makeDepthStencilState(descriptor: on)
        let off = MTLDepthStencilDescriptor()
        off.depthCompareFunction = .always
        off.isDepthWriteEnabled = false
        depthOff = device.makeDepthStencilState(descriptor: off)
        let far = MTLDepthStencilDescriptor()
        far.depthCompareFunction = .lessEqual
        far.isDepthWriteEnabled = false
        depthFar = device.makeDepthStencilState(descriptor: far)
        let options = MTLCompileOptions()
        if #available(macOS 15.0, *) {
            options.mathMode = .fast
        } else {
            options.fastMathEnabled = true
        }
        let library: MTLLibrary
        do {
            library = try device.makeLibrary(source: Shading.metal, options: options)
        } catch {
            FileHandle.standardError.write("metal shaders: \(error)\n".data(using: .utf8)!)
            return
        }
        lighting = MetalLighting(device: device, library: library)
        self.library = library
        instanceWork = MetalInstances(device: device)
        lighting?.instanceWork = instanceWork
        clock = MetalPassClock(device: device)
        lighting?.clock = clock
        func make(_ vertex: String, _ fragment: String, _ format: MTLPixelFormat, samples: Int, depth: Bool) -> MTLRenderPipelineState? {
            let description = MTLRenderPipelineDescriptor()
            description.vertexFunction = library.makeFunction(name: vertex)
            description.fragmentFunction = library.makeFunction(name: fragment)
            description.colorAttachments[0].pixelFormat = format
            description.rasterSampleCount = samples
            if depth { description.depthAttachmentPixelFormat = .depth32Float }
            do {
                return try device.makeRenderPipelineState(descriptor: description)
            } catch {
                FileHandle.standardError.write("metal pipeline \(fragment): \(error)\n".data(using: .utf8)!)
                return nil
            }
        }
        sky = make("far_vertex", "sky_fragment", .rgba16Float, samples: multisamples, depth: true)
        skyReflected = make("far_vertex", "sky_fragment", .rgba16Float, samples: 1, depth: true)
        mesh = make("mesh_vertex", "mesh_fragment", .rgba16Float, samples: multisamples, depth: true)
        meshReflected = make("mesh_vertex", "mesh_fragment", .rgba16Float, samples: 1, depth: true)
        water = make("mesh_vertex", "water_fragment", .rgba16Float, samples: multisamples, depth: true)
        tone = make("screen_vertex", "tone_fragment", .bgra8Unorm, samples: 1, depth: false)
        temporal = make("screen_vertex", "temporal_fragment", .rgba16Float, samples: 1, depth: false)
        motionPass = make("motion_vertex", "motion_fragment", .rgba16Float, samples: 1, depth: true)
        upscale = make("screen_vertex", "upscale_fragment", .bgra8Unorm, samples: 1, depth: false)
        let depthOnly = MTLRenderPipelineDescriptor()
        depthOnly.vertexFunction = library.makeFunction(name: "shadow_vertex")
        depthOnly.depthAttachmentPixelFormat = .depth32Float
        shadow = try? device.makeRenderPipelineState(descriptor: depthOnly)
        let occlusionDepthOnly = MTLRenderPipelineDescriptor()
        occlusionDepthOnly.vertexFunction = library.makeFunction(name: "caster_vertex")
        occlusionDepthOnly.depthAttachmentPixelFormat = .depth32Float
        occlusionDepthPass = try? device.makeRenderPipelineState(descriptor: occlusionDepthOnly)
        occlusionPass = make("screen_vertex", "occlusion_fragment", .rg16Float, samples: 1, depth: false)
        occlusionBlur = make("screen_vertex", "occlusion_blur_fragment", .rg16Float, samples: 1, depth: false)
        lumaPass = make("screen_vertex", "luma_fragment", .r16Float, samples: 1, depth: false)
        exposurePass = make("screen_vertex", "exposure_fragment", .r32Float, samples: 1, depth: false)
        noShadow = texture(.depth32Float, 1, 1, samples: 1, read: true)
    }

    private func useSamples(_ samples: Int) {
        guard samples != multisamples, let library, device.supportsTextureSampleCount(samples) else { return }
        func make(_ vertex: String, _ fragment: String) -> MTLRenderPipelineState? {
            let description = MTLRenderPipelineDescriptor()
            description.vertexFunction = library.makeFunction(name: vertex)
            description.fragmentFunction = library.makeFunction(name: fragment)
            description.colorAttachments[0].pixelFormat = .rgba16Float
            description.rasterSampleCount = samples
            description.depthAttachmentPixelFormat = .depth32Float
            return try? device.makeRenderPipelineState(descriptor: description)
        }
        guard let madeSky = make("far_vertex", "sky_fragment"), let madeMesh = make("mesh_vertex", "mesh_fragment"),
              let madeWater = make("mesh_vertex", "water_fragment") else { return }
        sky = madeSky
        mesh = madeMesh
        water = madeWater
        multisamples = samples
        size = (0, 0)
    }

    private func sceneTrace() -> MetalSceneTrace? {
        if !traceTried {
            traceTried = true
            trace = MetalSceneTrace(device: device)
            trace?.timeRender = { [weak self] pass, name in self?.clock?.attach(pass, name) }
            trace?.timeCompute = { [weak self] pass, name in self?.clock?.attach(pass, name) }
        }
        return trace
    }

    private func meterExposure(_ scene: Scene, from shown: MTLTexture, _ frame: inout [Float], on commands: MTLCommandBuffer) -> MTLTexture? {
        let settings = scene.rendering.post.exposure
        guard settings.automatic, let lumaPass, let exposurePass else {
            exposureValid = false
            return nil
        }
        if lumaMap == nil { lumaMap = texture(.r16Float, 32, 32, samples: 1, read: true) }
        if exposures[0] == nil { exposures = [texture(.r32Float, 1, 1, samples: 1, read: true), texture(.r32Float, 1, 1, samples: 1, read: true)] }
        guard let lumaMap, let earlier = exposures[exposureIndex], let next = exposures[1 - exposureIndex] else { return nil }
        let now = CFAbsoluteTimeGetCurrent()
        let elapsed = Float(min(max(now - exposureClock, 0), 0.25))
        exposureClock = now
        let settle = waitForFeatures || !exposureValid
        var meter: [Float] = [settings.target, settings.minimum, settings.maximum, settings.compensation,
                              settings.lowPercent, settings.highPercent, 0, 0,
                              elapsed, settings.speedUp, settings.speedDown, settle ? 1 : 0]
        for (pipeline, into, name) in [(lumaPass, lumaMap, "exposure luma"), (exposurePass, next, "exposure")] {
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = into
            pass.colorAttachments[0].loadAction = .dontCare
            pass.colorAttachments[0].storeAction = .store
            clock?.attach(pass, name)
            guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return nil }
            bindFrame(&frame, encoder)
            encoder.setRenderPipelineState(pipeline)
            encoder.setFragmentBytes(&meter, length: meter.count * 4, index: 6)
            encoder.setFragmentTexture(pipeline === lumaPass ? shown : lumaMap, index: 0)
            encoder.setFragmentTexture(earlier, index: 1)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            encoder.endEncoding()
        }
        exposureIndex = 1 - exposureIndex
        exposureValid = true
        return next
    }

    private func toneInto(_ target: MTLTexture, from shown: MTLTexture, _ frame: inout [Float], _ tone: MTLRenderPipelineState, scene: Scene, on commands: MTLCommandBuffer) {
        let metered = meterExposure(scene, from: shown, &frame, on: commands)
        let final = MTLRenderPassDescriptor()
        final.colorAttachments[0].texture = target
        final.colorAttachments[0].loadAction = .dontCare
        final.colorAttachments[0].storeAction = .store
        clock?.attach(final, "tone")
        if let encoder = commands.makeRenderCommandEncoder(descriptor: final) {
            bindFrame(&frame, encoder)
            encoder.setRenderPipelineState(tone)
            encoder.setFragmentTexture(shown, index: 0)
            encoder.setFragmentTexture(metered ?? shown, index: 1)
            var toneExposure: [Float] = [metered != nil ? 1 : 0, 0, 0, 0]
            encoder.setFragmentBytes(&toneExposure, length: 16, index: 6)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            encoder.endEncoding()
        }
    }

    private func shadowTexture(_ size: Int) -> MTLTexture? {
        if let shadowMap, shadowMap.width == size { return shadowMap }
        shadowMap = texture(.depth32Float, size, size, samples: 1, read: true)
        return shadowMap
    }

    private func texture(_ format: MTLPixelFormat, _ width: Int, _ height: Int, samples: Int, read: Bool, levels: Int = 1) -> MTLTexture? {
        let description = MTLTextureDescriptor()
        description.mipmapLevelCount = levels
        description.pixelFormat = format
        description.width = width
        description.height = height
        description.textureType = samples > 1 ? .type2DMultisample : .type2D
        description.sampleCount = samples
        description.storageMode = .private
        description.usage = read ? [.renderTarget, .shaderRead] : [.renderTarget]
        return device.makeTexture(descriptor: description)
    }

    private func prepare(width: Int, height: Int) {
        guard size.width != width || size.height != height else { return }
        size = (width, height)
        depth = texture(.depth32Float, width, height, samples: multisamples, read: multisamples == 1)
        depthCopy = texture(.depth32Float, width, height, samples: 1, read: true)
        colourCopy = texture(.rgba16Float, width, height, samples: 1, read: true, levels: max(1, min(7, Int(log2(Double(max(min(width, height), 1)))))))
        behind = texture(.rgba16Float, width, height, samples: 1, read: true)
        hdr = texture(.rgba16Float, width, height, samples: 1, read: true)
        colour = multisamples > 1 ? texture(.rgba16Float, width, height, samples: multisamples, read: false) : hdr
        let half = (max(width / 2, 1), max(height / 2, 1))
        mirrored = texture(.rgba16Float, half.0, half.1, samples: 1, read: true)
        mirroredDepth = texture(.depth32Float, half.0, half.1, samples: 1, read: false)
        histories = [texture(.rgba16Float, width, height, samples: 1, read: true), texture(.rgba16Float, width, height, samples: 1, read: true)]
        motion = nil
    }

    private func buffers(for mesh: Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)? {
        let key = ObjectIdentifier(mesh)
        if let found = buffers[key], found.revision == mesh.revision { return (found.vertices, found.indices) }
        guard let vertices = device.makeBuffer(length: max(mesh.vertexCount * Int(nvmen.render.kVertexFloats) * 4, 16), options: .storageModeShared),
              let indices = device.makeBuffer(length: max(mesh.indexCount * 4, 16), options: .storageModeShared) else { return nil }
        mesh.copyVertices(into: vertices.contents().assumingMemoryBound(to: Float.self))
        mesh.copyIndices(into: indices.contents().assumingMemoryBound(to: UInt32.self))
        buffers[key] = (vertices, indices, mesh.revision)
        return (vertices, indices)
    }

    private func drawMeshes(_ scene: Scene, _ encoder: MTLRenderCommandEncoder, _ pass: Scene.Pass, within clip: [Float]?, width: Int, height: Int) {
        for item in scene.drawn(pass, width: width, height: height) {
            guard let found = buffers(for: item) else { continue }
            let runs = instanceWork?.bind(item, eye: scene.view.position, within: clip, depth: true, encoder) ?? [0..<1]
            guard !runs.isEmpty else { continue }
            var draw = scene.drawConstants(item)
            encoder.setVertexBuffer(found.vertices, offset: 0, index: 0)
            encoder.setVertexBytes(&draw, length: draw.count * 4, index: 2)
            encoder.setFragmentBytes(&draw, length: draw.count * 4, index: 2)
            lighting?.bindMaterial(item, encoder)
            for run in runs {
                encoder.drawIndexedPrimitives(type: .triangle, indexCount: item.indexCount, indexType: .uint32, indexBuffer: found.indices, indexBufferOffset: 0,
                                              instanceCount: run.count, baseVertex: 0, baseInstance: run.lowerBound)
            }
        }
    }

    private func encodeMotion(_ scene: Scene, _ frame: inout [Float], width: Int, height: Int, on commands: MTLCommandBuffer) -> Bool {
        let moved = scene.moved(width: width, height: height)
        scene.rememberPlaces()
        guard !moved.isEmpty, sceneLighting.history.valid, let motionPass, let depth else { return false }
        if motion == nil { motion = texture(.rgba16Float, width, height, samples: 1, read: true) }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = motion
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0)
        pass.colorAttachments[0].storeAction = .store
        pass.depthAttachment.texture = depth
        pass.depthAttachment.loadAction = .load
        pass.depthAttachment.storeAction = .store
        clock?.attach(pass, "motion")
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return false }
        bindFrame(&frame, encoder)
        encoder.setRenderPipelineState(motionPass)
        encoder.setDepthStencilState(depthFar)
        encoder.setDepthBias(-4, slopeScale: -1, clamp: 0)
        let clip = Array(frame[0..<16])
        for (item, carry) in moved {
            guard let found = buffers(for: item) else { continue }
            let runs = instanceWork?.bind(item, eye: scene.view.position, within: clip, depth: true, encoder) ?? [0..<1]
            guard !runs.isEmpty else { continue }
            var draw = scene.drawConstants(item), carry = carry
            encoder.setVertexBuffer(found.vertices, offset: 0, index: 0)
            encoder.setVertexBytes(&draw, length: draw.count * 4, index: 2)
            encoder.setVertexBytes(&carry, length: carry.count * 4, index: 3)
            for run in runs {
                encoder.drawIndexedPrimitives(type: .triangle, indexCount: item.indexCount, indexType: .uint32, indexBuffer: found.indices, indexBufferOffset: 0,
                                              instanceCount: run.count, baseVertex: 0, baseInstance: run.lowerBound)
            }
        }
        encoder.endEncoding()
        return true
    }

    private func encodeOcclusion(_ scene: Scene, _ frame: inout [Float], width: Int, height: Int, on commands: MTLCommandBuffer) -> Bool {
        guard let occlusionDepthPass, let occlusionPass, let occlusionBlur else { return false }
        let w = max((width + 1) / 2, 1), h = max((height + 1) / 2, 1)
        if occlusionMap?.width != w || occlusionMap?.height != h {
            occlusionDepth = texture(.depth32Float, w, h, samples: 1, read: true)
            occlusionRaw = texture(.rg16Float, w, h, samples: 1, read: true)
            occlusionMap = texture(.rg16Float, w, h, samples: 1, read: true)
        }
        guard let depthTarget = occlusionDepth, let raw = occlusionRaw, let map = occlusionMap else { return false }
        let pass = MTLRenderPassDescriptor()
        pass.depthAttachment.texture = depthTarget
        pass.depthAttachment.loadAction = .clear
        pass.depthAttachment.clearDepth = 1
        pass.depthAttachment.storeAction = .store
        clock?.attach(pass, "occlusion depth")
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return false }
        bindFrame(&frame, encoder)
        var caster = Array(frame[0..<16])
        encoder.setVertexBytes(&caster, length: 64, index: 3)
        encoder.setRenderPipelineState(occlusionDepthPass)
        encoder.setDepthStencilState(depthOn)
        for item in scene.drawn(.main, width: width, height: height) where !item.blended {
            guard let found = buffers(for: item) else { continue }
            let runs = instanceWork?.bind(item, eye: scene.view.position, within: caster, depth: true, encoder) ?? [0..<1]
            guard !runs.isEmpty else { continue }
            var draw = scene.drawConstants(item)
            encoder.setVertexBuffer(found.vertices, offset: 0, index: 0)
            encoder.setVertexBytes(&draw, length: draw.count * 4, index: 2)
            for run in runs {
                encoder.drawIndexedPrimitives(type: .triangle, indexCount: item.indexCount, indexType: .uint32, indexBuffer: found.indices, indexBufferOffset: 0,
                                              instanceCount: run.count, baseVertex: 0, baseInstance: run.lowerBound)
            }
        }
        encoder.endEncoding()
        var view = sceneLighting.temporalView + [Float(w), Float(h), 1 / Float(w), 1 / Float(h)]
        for (pipeline, target, source, name) in [(occlusionPass, raw, depthTarget, "occlusion"), (occlusionBlur, map, raw, "occlusion blur")] {
            let screen = MTLRenderPassDescriptor()
            screen.colorAttachments[0].texture = target
            screen.colorAttachments[0].loadAction = .dontCare
            screen.colorAttachments[0].storeAction = .store
            clock?.attach(screen, name)
            guard let encoder = commands.makeRenderCommandEncoder(descriptor: screen) else { return false }
            bindFrame(&frame, encoder)
            encoder.setRenderPipelineState(pipeline)
            encoder.setFragmentBytes(&view, length: view.count * 4, index: 6)
            encoder.setFragmentTexture(source, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            encoder.endEncoding()
        }
        return true
    }

    private func bindFrame(_ frame: inout [Float], _ encoder: MTLRenderCommandEncoder) {
        encoder.setVertexBytes(&frame, length: frame.count * 4, index: 1)
        encoder.setFragmentBytes(&frame, length: frame.count * 4, index: 1)
    }

    func encode(_ scene: Scene, into target: MTLTexture, on commands: MTLCommandBuffer) {
        let width = scaled(target.width, scale), height = scaled(target.height, scale)
        guard scale < 0.999, let upscale, width < target.width else {
            encodeScene(scene, into: target, on: commands)
            return
        }
        if low?.width != width || low?.height != height {
            let description = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: width, height: height, mipmapped: false)
            description.usage = [.renderTarget, .shaderRead]
            description.storageMode = .private
            low = device.makeTexture(descriptor: description)
        }
        guard let low else {
            encodeScene(scene, into: target, on: commands)
            return
        }
        encodeScene(scene, into: low, on: commands)
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = target
        pass.colorAttachments[0].loadAction = .dontCare
        pass.colorAttachments[0].storeAction = .store
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        var inverse: [Float] = [1 / Float(target.width), 1 / Float(target.height), 0, 0]
        encoder.setRenderPipelineState(upscale)
        encoder.setFragmentBytes(&inverse, length: 16, index: 0)
        encoder.setFragmentTexture(low, index: 0)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
    }

    private func encodeScene(_ scene: Scene, into target: MTLTexture, on commands: MTLCommandBuffer) {
        let width = target.width, height = target.height
        useSamples(SceneLighting.samples(scene))
        prepare(width: width, height: height)
        guard let sky, let skyReflected, let mesh, let meshReflected, let water, let tone, let colour, let depth, let behind,
              let hdr, let mirrored, let mirroredDepth else { return }
        clock?.begin()
        defer { clock?.finish(commands) }
        let antiAliased = temporal != nil && sceneLighting.temporal(scene, multisamples: multisamples)
        sceneLighting.prepare(scene, width: width, height: height, depth: .ZeroToOne, exact: waitForFeatures, temporal: antiAliased)
        let imageLit = sceneLighting.imageLit(scene)
        let levels = imageLit ? sceneLighting.environmentLevels(scene) : 0
        var frame = sceneLighting.constants(scene, width: width, height: height, depth: .ZeroToOne, ySign: 1, reflection: false, levels: levels)
        lighting?.upload(sceneLighting.lights)
        if imageLit, let lighting {
            let size = Int(scene.rendering.image.size)
            let stages = sceneLighting.skyStages(frame, baked: lighting.baked(size), exact: waitForFeatures)
            lighting.bakeSky(&frame, size: size, stages: stages, on: commands)
        }
        if scene.tracing.path, let trace = sceneTrace() {
            lighting?.traced = nil
            trace.path(scene, commands: commands, into: hdr, environment: lighting?.environment)
            toneInto(target, from: hdr, &frame, tone, scene: scene, on: commands)
            return
        }
        lighting?.traced = scene.tracing.inFrame
            ? sceneTrace()?.encode(scene, commands: commands, width: width, height: height, environment: lighting?.environment) : nil
        if let traced = lighting?.traced {
            let at = Int(nvmen.render.kFrameFloats) - 4
            frame[at] = traced.flags.x
            frame[at + 1] = traced.flags.y
            frame[at + 2] = traced.flags.z
            frame[at + 3] = traced.flags.w
        }
        let occlusionAt = Int(nvmen.render.kFrameFloats) - 8
        let occluded = frame[occlusionAt] > 0.5 && (lighting?.traced?.flags.y ?? 0) < 0.5
            && encodeOcclusion(scene, &frame, width: width, height: height, on: commands)
        if !occluded { frame[occlusionAt] = 0 }
        lighting?.occlusion = occluded ? occlusionMap : nil
        let hasWater = scene.hasWater
        let features = scene.features
        if !features.isEmpty && featureWork == nil { featureWork = MetalFeatures(device: device) }
        var context: MetalFeatureContext?
        if !features.isEmpty, let featureWork {
            featureWork.beginFrame()
            let made = MetalFeatureContext(features: featureWork, commands: commands, width: width, height: height, frame: frame, wait: waitForFeatures)
            made.sceneDepth = multisamples == 1 ? depthCopy : nil
            for feature in features.using(.compute) {
                made.feature = feature
                feature.encode(.compute, made)
            }
            made.endCompute()
            context = made
        }
        func run(_ slot: FeatureSlot, _ encoder: MTLRenderCommandEncoder, depth: Bool, samples: Int = 1) {
            guard let context else { return }
            context.encoder = encoder
            context.far = slot == .sky
            context.hasDepth = depth
            context.samples = samples
            for feature in features.using(slot) {
                context.feature = feature
                feature.encode(slot, context)
            }
            context.encoder = nil
        }
        if spaceWork == nil && (scene.space.enabled || scene.hasLooks || scene.space.bloom.enabled) { spaceWork = MetalSpace(device: device) }
        var space = scene.spaceConstants(width: width, height: height)
        spaceWork?.prepare(scene, commands, &space)
        let hasBlended = scene.hasBlended
        var lightMap = noShadow
        let casters: (Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)? = { self.buffers(for: $0) }
        if scene.shadows, sceneLighting.cascades.count > 0,
           let atlas = lighting?.renderCascades(sceneLighting, scene, &frame, on: commands, buffers: casters) {
            lightMap = atlas
        } else if scene.shadows, let shadow, let map = shadowTexture(scene.shadowSize) {
            let pass = MTLRenderPassDescriptor()
            pass.depthAttachment.texture = map
            pass.depthAttachment.loadAction = .clear
            pass.depthAttachment.clearDepth = 1
            pass.depthAttachment.storeAction = .store
            clock?.attach(pass, "shadows")
            if let encoder = commands.makeRenderCommandEncoder(descriptor: pass) {
                bindFrame(&frame, encoder)
                encoder.setRenderPipelineState(shadow)
                encoder.setDepthStencilState(depthOn)
                drawMeshes(scene, encoder, .shadow, within: nil, width: width, height: height)
                encoder.endEncoding()
            }
            lightMap = map
        }
        lighting?.renderLocalShadows(sceneLighting, scene, &frame, on: commands, buffers: casters)
        if scene.reflects {
            var reflected = sceneLighting.constants(scene, width: width, height: height, depth: .ZeroToOne, ySign: 1, reflection: true, levels: levels)
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = mirrored
            pass.colorAttachments[0].loadAction = .dontCare
            pass.colorAttachments[0].storeAction = .store
            pass.depthAttachment.texture = mirroredDepth
            pass.depthAttachment.loadAction = .clear
            pass.depthAttachment.clearDepth = 1
            pass.depthAttachment.storeAction = .dontCare
            clock?.attach(pass, "reflection")
            if let encoder = commands.makeRenderCommandEncoder(descriptor: pass) {
                bindFrame(&reflected, encoder)
                lighting?.bindLighting(encoder)
                encoder.setFragmentTexture(lightMap, index: 2)
                encoder.setRenderPipelineState(meshReflected)
                encoder.setDepthStencilState(depthOn)
                drawMeshes(scene, encoder, .reflection, within: Array(reflected[0..<16]), width: width, height: height)
                encoder.setRenderPipelineState(skyReflected)
                encoder.setDepthStencilState(depthFar)
                encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
                run(.sky, encoder, depth: true)
                encoder.endEncoding()
            }
        }
        let single = multisamples == 1
        let opaque = MTLRenderPassDescriptor()
        opaque.colorAttachments[0].loadAction = .dontCare
        if single {
            opaque.colorAttachments[0].texture = hdr
            opaque.colorAttachments[0].storeAction = .store
        } else {
            opaque.colorAttachments[0].texture = colour
            opaque.colorAttachments[0].resolveTexture = hasWater ? behind : hdr
            opaque.colorAttachments[0].storeAction = hasWater ? .storeAndMultisampleResolve : .multisampleResolve
        }
        opaque.depthAttachment.texture = depth
        opaque.depthAttachment.loadAction = .clear
        opaque.depthAttachment.clearDepth = 1
        opaque.depthAttachment.storeAction = hasWater || hasBlended || context != nil || antiAliased ? .store : .dontCare
        if !single {
            opaque.depthAttachment.resolveTexture = depthCopy
            opaque.depthAttachment.depthResolveFilter = .min
            opaque.depthAttachment.storeAction = hasWater ? .storeAndMultisampleResolve : .multisampleResolve
        }
        let flatDepth = single ? depth : (depthCopy ?? depth)
        clock?.attach(opaque, "opaque")
        if let encoder = commands.makeRenderCommandEncoder(descriptor: opaque) {
            bindFrame(&frame, encoder)
            lighting?.bindLighting(encoder)
            encoder.setFragmentTexture(lightMap, index: 2)
            let spaceSky = spaceWork?.drawSky(scene, encoder, &space) == true
            encoder.setFragmentTexture(lightMap, index: 2)
            encoder.setRenderPipelineState(mesh)
            encoder.setDepthStencilState(depthOn)
            drawMeshes(scene, encoder, .main, within: Array(frame[0..<16]), width: width, height: height)
            spaceWork?.drawLooks(scene, encoder, &space, width: width, height: height) { self.buffers(for: $0) }
            if !spaceSky {
                bindFrame(&frame, encoder)
                encoder.setRenderPipelineState(sky)
                encoder.setDepthStencilState(depthFar)
                encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
            run(.sky, encoder, depth: true, samples: multisamples)
            encoder.setFragmentTexture(lightMap, index: 2)
            run(.opaque, encoder, depth: true, samples: multisamples)
            encoder.endEncoding()
        }
        if hasWater {
            if single, let copy = commands.makeBlitCommandEncoder() {
                copy.copy(from: hdr, to: behind)
                copy.endEncoding()
            }
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].loadAction = .load
            if single {
                pass.colorAttachments[0].texture = hdr
                pass.colorAttachments[0].storeAction = .store
            } else {
                pass.colorAttachments[0].texture = colour
                pass.colorAttachments[0].resolveTexture = hdr
                pass.colorAttachments[0].storeAction = .multisampleResolve
            }
            pass.depthAttachment.texture = depth
            pass.depthAttachment.loadAction = .load
            pass.depthAttachment.storeAction = antiAliased ? .store : .dontCare
            if !single {
                pass.depthAttachment.resolveTexture = depthCopy
                pass.depthAttachment.depthResolveFilter = .min
                pass.depthAttachment.storeAction = .multisampleResolve
            }
            clock?.attach(pass, "water")
            if let encoder = commands.makeRenderCommandEncoder(descriptor: pass) {
                bindFrame(&frame, encoder)
                encoder.setRenderPipelineState(water)
                encoder.setDepthStencilState(depthOn)
                encoder.setFragmentTexture(scene.reflects ? mirrored : behind, index: 0)
                encoder.setFragmentTexture(behind, index: 1)
                encoder.setFragmentTexture(lightMap, index: 2)
                drawMeshes(scene, encoder, .water, within: Array(frame[0..<16]), width: width, height: height)
                encoder.endEncoding()
            }
        }
        if hasBlended, let spaceWork {
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = hdr
            pass.colorAttachments[0].loadAction = .load
            pass.colorAttachments[0].storeAction = .store
            pass.depthAttachment.texture = flatDepth
            pass.depthAttachment.loadAction = .load
            pass.depthAttachment.storeAction = antiAliased || !single ? .store : .dontCare
            clock?.attach(pass, "blended")
            if let encoder = commands.makeRenderCommandEncoder(descriptor: pass) {
                bindFrame(&frame, encoder)
                spaceWork.drawBlended(scene, encoder, &space, width: width, height: height) { self.buffers(for: $0) }
                encoder.endEncoding()
            }
        }
        if let context, let depthCopy, let colourCopy {
            let blended = features.using(.blended), post = features.using(.post)
            let offscreen = features.using(.offscreen)
            let stepped = !features.using(.compute).isEmpty || !offscreen.isEmpty
            if single, !blended.isEmpty || !post.isEmpty || stepped, let copy = commands.makeBlitCommandEncoder() {
                copy.copy(from: depth, to: depthCopy)
                copy.endEncoding()
            }
            context.sceneDepth = depthCopy
            for feature in offscreen {
                context.feature = feature
                feature.encode(.offscreen, context)
            }
            context.endTargets()
            if !blended.isEmpty {
                let pass = MTLRenderPassDescriptor()
                pass.colorAttachments[0].texture = hdr
                pass.colorAttachments[0].loadAction = .load
                pass.colorAttachments[0].storeAction = .store
                pass.depthAttachment.texture = flatDepth
                pass.depthAttachment.loadAction = .load
                pass.depthAttachment.storeAction = antiAliased || !single ? .store : .dontCare
                clock?.attach(pass, "features")
                if let encoder = commands.makeRenderCommandEncoder(descriptor: pass) {
                    run(.blended, encoder, depth: true)
                    encoder.endEncoding()
                }
            }
            for feature in post {
                if let copy = commands.makeBlitCommandEncoder() {
                    copy.copy(from: hdr, sourceSlice: 0, sourceLevel: 0, to: colourCopy, destinationSlice: 0, destinationLevel: 0, sliceCount: 1, levelCount: 1)
                    if colourCopy.mipmapLevelCount > 1 { copy.generateMipmaps(for: colourCopy) }
                    copy.endEncoding()
                }
                context.sceneColour = colourCopy
                let pass = MTLRenderPassDescriptor()
                pass.colorAttachments[0].texture = hdr
                pass.colorAttachments[0].loadAction = .load
                pass.colorAttachments[0].storeAction = .store
                clock?.attach(pass, "features")
                if let encoder = commands.makeRenderCommandEncoder(descriptor: pass) {
                    context.encoder = encoder
                    context.hasDepth = false
                    context.samples = 1
                    context.feature = feature
                    feature.encode(.post, context)
                    context.encoder = nil
                    encoder.endEncoding()
                }
            }
        }
        var shown = hdr
        let moving = antiAliased && encodeMotion(scene, &frame, width: width, height: height, on: commands)
        if antiAliased, let temporal, let next = histories[1 - historyIndex], let previous = histories[historyIndex] {
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = next
            pass.colorAttachments[0].loadAction = .dontCare
            pass.colorAttachments[0].storeAction = .store
            clock?.attach(pass, "temporal")
            if let encoder = commands.makeRenderCommandEncoder(descriptor: pass) {
                bindFrame(&frame, encoder)
                var view = sceneLighting.temporalView + [sceneLighting.history.valid ? 1 : 0, scene.rendering.post.taaBlend, moving ? 1 : 0, 0]
                encoder.setRenderPipelineState(temporal)
                encoder.setFragmentBytes(&view, length: view.count * 4, index: 6)
                encoder.setFragmentTexture(hdr, index: 0)
                encoder.setFragmentTexture(previous, index: 1)
                encoder.setFragmentTexture(depth, index: 2)
                encoder.setFragmentTexture(moving ? motion : previous, index: 3)
                encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
                encoder.endEncoding()
                shown = next
                historyIndex = 1 - historyIndex
            }
        }
        if spaceWork?.finish(scene, commands, hdr: hdr, into: target, &frame, &space) == true { return }
        toneInto(target, from: shown, &frame, tone, scene: scene, on: commands)
    }
}
