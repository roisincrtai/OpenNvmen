import Foundation
import Metal

struct MetalFeatureBytes: FeatureBytes {
    let buffer: MTLBuffer
    let offset: Int
}

final class MetalFeatureState: FeatureState {
    let buffer: MTLBuffer
    let items: Int
    let floatsPerItem: Int

    init(buffer: MTLBuffer, items: Int, floatsPerItem: Int) {
        self.buffer = buffer
        self.items = items
        self.floatsPerItem = floatsPerItem
    }
}

struct MetalFeatureTarget: FeatureTexture {
    let name: String
    let texture: MTLTexture
}

final class MetalFeatures {
    private let device: MTLDevice
    private let lock = NSLock()
    private var libraries: [String: MTLLibrary] = [:]
    private var compiling: Set<String> = []
    private var failed: Set<String> = []
    private var renders: [String: MTLRenderPipelineState] = [:]
    private var computes: [String: MTLComputePipelineState] = [:]
    private var broken: Set<String> = []
    private var faulty: Set<String> = []
    private var depthStates: [Int: MTLDepthStencilState] = [:]
    private var states: [String: MetalFeatureState] = [:]
    private var targets: [String: MTLTexture] = [:]
    private var arenas: [[MTLBuffer]] = Array(repeating: [], count: 4)
    private var arena = 0
    private var used = 0
    private var buffer = 0

    let emptyBuffer: MTLBuffer

    init?(device: MTLDevice) {
        self.device = device
        guard let empty = device.makeBuffer(length: 4096, options: .storageModeShared) else { return nil }
        emptyBuffer = empty
    }

    func beginFrame() {
        arena = (arena + 1) % arenas.count
        used = 0
        buffer = 0
    }

    func bytes(_ count: Int, _ fill: (UnsafeMutableRawPointer) -> Void) -> MetalFeatureBytes? {
        let size = max((count + 255) / 256 * 256, 256)
        while true {
            if buffer < arenas[arena].count {
                let current = arenas[arena][buffer]
                if used + size <= current.length {
                    let offset = used
                    used += size
                    fill(current.contents().advanced(by: offset))
                    return MetalFeatureBytes(buffer: current, offset: offset)
                }
                buffer += 1
                used = 0
            } else {
                guard let made = device.makeBuffer(length: max(size, 1 << 18), options: .storageModeShared) else { return nil }
                arenas[arena].append(made)
            }
        }
    }

    func state(_ name: String, floatsPerItem: Int, items: Int, initial: ((UnsafeMutablePointer<Float>) -> Void)?) -> MetalFeatureState? {
        if let found = states[name], found.items == items, found.floatsPerItem == floatsPerItem { return found }
        let length = max(floatsPerItem * items * 4, 16)
        guard let made = device.makeBuffer(length: length, options: .storageModeShared) else { return nil }
        let pointer = made.contents().bindMemory(to: Float.self, capacity: length / 4)
        pointer.initialize(repeating: 0, count: length / 4)
        initial?(pointer)
        let state = MetalFeatureState(buffer: made, items: items, floatsPerItem: floatsPerItem)
        states[name] = state
        return state
    }

    func target(_ name: String, format: FeatureFormat, width: Int, height: Int) -> MTLTexture? {
        let pixels: MTLPixelFormat = format == .r32Float ? .r32Float : .rgba16Float
        if let found = targets[name], found.width == width, found.height == height, found.pixelFormat == pixels { return found }
        let description = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: pixels, width: width, height: height, mipmapped: false)
        description.usage = [.renderTarget, .shaderRead]
        description.storageMode = .private
        let made = device.makeTexture(descriptor: description)
        targets[name] = made
        return made
    }

    func library(_ source: String, wait: Bool) -> MTLLibrary? {
        lock.lock()
        if let found = libraries[source] {
            lock.unlock()
            return found
        }
        if failed.contains(source) {
            lock.unlock()
            return nil
        }
        let started = compiling.contains(source)
        if !started { compiling.insert(source) }
        lock.unlock()
        let full = Shading.join(Shading.metalFeaturePrelude, source)
        let options = MTLCompileOptions()
        if #available(macOS 15.0, *) {
            options.mathMode = .fast
        } else {
            options.fastMathEnabled = true
        }
        if wait {
            let made = try? device.makeLibrary(source: full, options: options)
            lock.lock()
            if let made { libraries[source] = made } else { failed.insert(source) }
            compiling.remove(source)
            lock.unlock()
            return made
        }
        if !started {
            device.makeLibrary(source: full, options: options) { [weak self] made, error in
                guard let self else { return }
                if let error, made == nil { FileHandle.standardError.write("feature shaders: \(error)\n".data(using: .utf8)!) }
                self.lock.lock()
                if let made { self.libraries[source] = made } else { self.failed.insert(source) }
                self.compiling.remove(source)
                self.lock.unlock()
            }
        }
        return nil
    }

    func render(_ d: FeatureDescription, depth: Bool, samples: Int, wait: Bool, format: MTLPixelFormat = .rgba16Float) -> MTLRenderPipelineState? {
        let key = "\(d.vertex)|\(d.fragment)|\(d.blend)|\(depth)|\(samples)|\(format.rawValue)|\(d.owner.hashValue)"
        if let found = renders[key] { return found }
        guard !broken.contains(key), let library = library(d.source, wait: wait) else { return nil }
        guard let vertex = library.makeFunction(name: d.vertex), let fragment = library.makeFunction(name: d.fragment) else {
            FileHandle.standardError.write("feature pipeline \(d.vertex) \(d.fragment): no such function\n".data(using: .utf8)!)
            broken.insert(key)
            faulty.insert("\(d.vertex) \(d.fragment)")
            return nil
        }
        let description = MTLRenderPipelineDescriptor()
        description.vertexFunction = vertex
        description.fragmentFunction = fragment
        description.rasterSampleCount = samples
        let colour = description.colorAttachments[0]!
        colour.pixelFormat = format
        switch d.blend {
        case .opaque:
            colour.isBlendingEnabled = false
        case .alpha:
            colour.isBlendingEnabled = true
            colour.sourceRGBBlendFactor = .sourceAlpha
            colour.destinationRGBBlendFactor = .oneMinusSourceAlpha
            colour.sourceAlphaBlendFactor = .one
            colour.destinationAlphaBlendFactor = .oneMinusSourceAlpha
        case .premultiplied:
            colour.isBlendingEnabled = true
            colour.sourceRGBBlendFactor = .one
            colour.destinationRGBBlendFactor = .oneMinusSourceAlpha
            colour.sourceAlphaBlendFactor = .one
            colour.destinationAlphaBlendFactor = .oneMinusSourceAlpha
        case .additive:
            colour.isBlendingEnabled = true
            colour.sourceRGBBlendFactor = .one
            colour.destinationRGBBlendFactor = .one
            colour.sourceAlphaBlendFactor = .zero
            colour.destinationAlphaBlendFactor = .one
        case .minimum:
            colour.isBlendingEnabled = true
            colour.rgbBlendOperation = .min
            colour.alphaBlendOperation = .min
            colour.sourceRGBBlendFactor = .one
            colour.destinationRGBBlendFactor = .one
            colour.sourceAlphaBlendFactor = .one
            colour.destinationAlphaBlendFactor = .one
        }
        if depth { description.depthAttachmentPixelFormat = .depth32Float }
        do {
            let made = try device.makeRenderPipelineState(descriptor: description)
            renders[key] = made
            return made
        } catch {
            FileHandle.standardError.write("feature pipeline \(d.fragment): \(error)\n".data(using: .utf8)!)
            broken.insert(key)
            faulty.insert("\(d.vertex) \(d.fragment)")
            return nil
        }
    }

    func compute(_ source: String, owner: ObjectIdentifier, _ function: String, wait: Bool) -> MTLComputePipelineState? {
        let key = "\(function)|\(owner.hashValue)"
        if let found = computes[key] { return found }
        guard !broken.contains(key), let library = library(source, wait: wait) else { return nil }
        guard let kernel = library.makeFunction(name: function), let made = try? device.makeComputePipelineState(function: kernel) else {
            FileHandle.standardError.write("feature step \(function): no such kernel, or it did not build\n".data(using: .utf8)!)
            broken.insert(key)
            faulty.insert(function)
            return nil
        }
        computes[key] = made
        return made
    }

    func compiled(_ source: String) -> (done: Bool, failed: Bool) {
        lock.lock()
        defer { lock.unlock() }
        if libraries[source] != nil { return (true, false) }
        return (failed.contains(source), failed.contains(source))
    }

    func report(_ feature: Feature?, _ source: String, _ program: String, made: Bool) {
        let state = compiled(source)
        if made { FeatureReports.shared.compiled(feature) }
        else if state.failed { FeatureReports.shared.failed(feature, "library") }
        else if state.done && faulty.contains(program) { FeatureReports.shared.failed(feature, program) }
    }

    func depthState(test: Bool, write: Bool) -> MTLDepthStencilState? {
        let key = (test ? 1 : 0) + (write ? 2 : 0)
        if let found = depthStates[key] { return found }
        let description = MTLDepthStencilDescriptor()
        description.depthCompareFunction = test ? .lessEqual : .always
        description.isDepthWriteEnabled = write
        let made = device.makeDepthStencilState(descriptor: description)
        depthStates[key] = made
        return made
    }
}

final class MetalFeatureContext: FeatureContext {
    let kind = GraphicsKind.metal
    let width: Int
    let height: Int
    let features: MetalFeatures
    let commands: MTLCommandBuffer
    let wait: Bool
    var frame: [Float]
    var feature: Feature?
    var encoder: MTLRenderCommandEncoder?
    var hasDepth = false
    var samples = 1
    var far = false
    var sceneDepth: MTLTexture?
    var sceneColour: MTLTexture?
    private var computeEncoder: MTLComputeCommandEncoder?
    private var targetEncoder: MTLRenderCommandEncoder?
    private var targetTexture: MTLTexture?

    init(features: MetalFeatures, commands: MTLCommandBuffer, width: Int, height: Int, frame: [Float], wait: Bool) {
        self.features = features
        self.commands = commands
        self.width = width
        self.height = height
        self.frame = frame
        self.wait = wait
    }

    var depth: FeatureTexture { FeatureTextureName(name: "depth") }
    var hdr: FeatureTexture { FeatureTextureName(name: "hdr") }

    func bytes(_ count: Int, _ fill: (UnsafeMutableRawPointer) -> Void) -> FeatureBytes {
        features.bytes(count, fill) ?? MetalFeatureBytes(buffer: features.emptyBuffer, offset: 0)
    }

    func state(_ name: String, floatsPerItem: Int, items: Int, initial: ((UnsafeMutablePointer<Float>) -> Void)?) -> FeatureState {
        features.state(name, floatsPerItem: floatsPerItem, items: items, initial: initial) ?? MetalFeatureState(buffer: features.emptyBuffer, items: 0, floatsPerItem: floatsPerItem)
    }

    func pipeline(vertex: String, fragment: String, blend: FeatureBlend, depthTest: Bool, depthWrite: Bool) -> FeaturePipeline {
        FeatureDescription(source: feature?.metalSource ?? "", owner: feature.map { ObjectIdentifier($0) } ?? ObjectIdentifier(features), vertex: vertex, fragment: fragment, blend: blend, depthTest: depthTest, depthWrite: depthWrite)
    }

    func draw(_ pipeline: FeaturePipeline, vertexCount: Int, instanceCount: Int, bytes: [FeatureBytes], states: [FeatureState], textures: [FeatureTexture]) {
        guard let encoder, let d = pipeline as? FeatureDescription, vertexCount > 0, instanceCount > 0 else { return }
        let built = features.render(d, depth: hasDepth, samples: samples, wait: wait)
        features.report(feature, d.source, "\(d.vertex) \(d.fragment)", made: built != nil)
        guard let made = built else { return }
        encoder.setRenderPipelineState(made)
        if hasDepth, let state = features.depthState(test: d.depthTest || far, write: d.depthWrite && !far) { encoder.setDepthStencilState(state) }
        bind(encoder, vertexCount: vertexCount, instanceCount: instanceCount, bytes: bytes, states: states, textures: textures)
    }

    func target(_ name: String, format: FeatureFormat, scale: Float) -> FeatureTexture {
        let size = featureTargetSize(width, height, scale)
        guard let made = features.target(name, format: format, width: size.width, height: size.height) else { return FeatureTextureName(name: name) }
        return MetalFeatureTarget(name: name, texture: made)
    }

    func draw(_ pipeline: FeaturePipeline, into target: FeatureTexture, clear: SIMD4<Float>?, vertexCount: Int, instanceCount: Int,
              bytes: [FeatureBytes], states: [FeatureState], textures: [FeatureTexture]) {
        guard encoder == nil, computeEncoder == nil, let t = target as? MetalFeatureTarget, let d = pipeline as? FeatureDescription else { return }
        if targetEncoder == nil || targetTexture !== t.texture || clear != nil {
            endTargets()
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = t.texture
            pass.colorAttachments[0].storeAction = .store
            if let clear {
                pass.colorAttachments[0].loadAction = .clear
                pass.colorAttachments[0].clearColor = MTLClearColor(red: Double(clear.x), green: Double(clear.y), blue: Double(clear.z), alpha: Double(clear.w))
            } else {
                pass.colorAttachments[0].loadAction = .load
            }
            targetEncoder = commands.makeRenderCommandEncoder(descriptor: pass)
            targetTexture = t.texture
        }
        guard let encoder = targetEncoder, vertexCount > 0, instanceCount > 0 else { return }
        let built = features.render(d, depth: false, samples: 1, wait: wait, format: t.texture.pixelFormat)
        features.report(feature, d.source, "\(d.vertex) \(d.fragment)", made: built != nil)
        guard let made = built else { return }
        encoder.setRenderPipelineState(made)
        bind(encoder, vertexCount: vertexCount, instanceCount: instanceCount, bytes: bytes, states: states, textures: textures)
    }

    func endTargets() {
        targetEncoder?.endEncoding()
        targetEncoder = nil
        targetTexture = nil
    }

    private func bind(_ encoder: MTLRenderCommandEncoder, vertexCount: Int, instanceCount: Int, bytes: [FeatureBytes], states: [FeatureState],
                      textures: [FeatureTexture]) {
        for (i, t) in textures.prefix(Self.maximumTextures).enumerated() {
            guard let t = t as? MetalFeatureTarget, t.texture !== targetTexture else { continue }
            encoder.setVertexTexture(t.texture, index: 7 + i)
            encoder.setFragmentTexture(t.texture, index: 7 + i)
        }
        encoder.setVertexBytes(&frame, length: frame.count * 4, index: 1)
        encoder.setFragmentBytes(&frame, length: frame.count * 4, index: 1)
        for (i, b) in bytes.prefix(1).enumerated() {
            guard let b = b as? MetalFeatureBytes else { continue }
            encoder.setVertexBuffer(b.buffer, offset: b.offset, index: 3 + i)
            encoder.setFragmentBuffer(b.buffer, offset: b.offset, index: 3 + i)
        }
        for (i, s) in states.enumerated() {
            guard let s = s as? MetalFeatureState else { continue }
            encoder.setVertexBuffer(s.buffer, offset: 0, index: 4 + i)
            encoder.setFragmentBuffer(s.buffer, offset: 0, index: 4 + i)
        }
        if let sceneDepth { encoder.setFragmentTexture(sceneDepth, index: 5) }
        if let sceneColour { encoder.setFragmentTexture(sceneColour, index: 6) }
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: vertexCount, instanceCount: instanceCount)
    }

    func step(_ state: FeatureState, function: String, bytes: [FeatureBytes], reads: [FeatureState], items: Int?) {
        guard encoder == nil, let s = state as? MetalFeatureState, s.items > 0, let source = feature?.metalSource else { return }
        let built = features.compute(source, owner: ObjectIdentifier(feature!), function, wait: wait)
        features.report(feature, source, function, made: built != nil)
        guard let made = built else { return }
        let count = min(max(items ?? s.items, 0), s.items)
        guard count > 0 else { return }
        if computeEncoder == nil { computeEncoder = commands.makeComputeCommandEncoder() }
        guard let computeEncoder else { return }
        computeEncoder.setComputePipelineState(made)
        var constants = frame
        computeEncoder.setBytes(&constants, length: constants.count * 4, index: 1)
        if let b = bytes.first as? MetalFeatureBytes { computeEncoder.setBuffer(b.buffer, offset: b.offset, index: 3) }
        computeEncoder.setBuffer(s.buffer, offset: 0, index: 4)
        for (i, read) in reads.prefix(Self.maximumReads).enumerated() {
            if let r = read as? MetalFeatureState { computeEncoder.setBuffer(r.buffer, offset: 0, index: 5 + i) }
        }
        if let sceneDepth { computeEncoder.setTexture(sceneDepth, index: 5) }
        var total = UInt32(count)
        computeEncoder.setBytes(&total, length: 4, index: 30)
        let width = made.threadExecutionWidth
        computeEncoder.dispatchThreadgroups(MTLSize(width: (count + width - 1) / width, height: 1, depth: 1),
                                            threadsPerThreadgroup: MTLSize(width: width, height: 1, depth: 1))
    }

    func read(_ state: FeatureState, _ done: @escaping ([Float]) -> Void) {
        guard let s = state as? MetalFeatureState else { return done([]) }
        let buffer = s.buffer, count = s.items * s.floatsPerItem
        commands.addCompletedHandler { _ in
            let pointer = buffer.contents().bindMemory(to: Float.self, capacity: count)
            done(Array(UnsafeBufferPointer(start: pointer, count: count)))
        }
    }

    func endCompute() {
        computeEncoder?.endEncoding()
        computeEncoder = nil
    }
}
