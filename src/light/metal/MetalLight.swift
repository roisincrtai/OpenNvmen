import Foundation
import Metal
import NvmenLightCore

public typealias World = nvmen.light.World

public enum LightMode: String, CaseIterable {
    case raster
    case hybrid
    case path

    public var code: nvmen.light.Mode {
        switch self {
        case .raster: return .Raster
        case .hybrid: return .Hybrid
        case .path: return .Path
        }
    }

    public init(_ mode: nvmen.light.Mode) {
        switch mode {
        case .Raster: self = .raster
        case .Hybrid: self = .hybrid
        default: self = .path
        }
    }
}

func floats(_ block: nvmen.light.Block) -> (UnsafeRawPointer?, Int) {
    (block.data.map { UnsafeRawPointer($0) }, Int(block.count) * 16)
}

public final class MetalLight {
    public let device: MTLDevice
    public let queue: MTLCommandQueue
    public let hardwareSupported: Bool
    public var hardware: Bool
    public var timeRender: ((MTLRenderPassDescriptor, String) -> Void)?
    public var timeCompute: ((MTLComputePassDescriptor, String) -> Void)?
    private var stage = "trace"
    public private(set) var gpuMilliseconds: Double = 0
    public private(set) var width = 0
    public private(set) var height = 0
    public private(set) var display: MTLTexture?
    public private(set) var linear: MTLTexture?

    private var compute: [String: MTLComputePipelineState] = [:]
    private var libraries: [Bool: MTLLibrary] = [:]
    private var gbuffer: MTLRenderPipelineState?
    private var sunState: MTLRenderPipelineState?
    private var depthState: MTLDepthStencilState?
    private var blits: [MTLPixelFormat.RawValue: MTLRenderPipelineState] = [:]
    private final class Slot {
        var buffers: [Int: MTLBuffer] = [:]
        var instanceBuffer: MTLBuffer?
        var topology: UInt64 = .max
        var geometry: UInt64 = .max
        var surface: UInt64 = .max
        var busy = false
    }

    private var slots: [Slot] = []
    private var slot = Slot()
    private let slotLock = NSLock()
    private var topology: UInt64 = .max
    private var geometry: UInt64 = .max
    private var textures: [String: MTLTexture] = [:]
    private var fixedSizes: [String: (Int, Int, MTLPixelFormat)] = [:]
    private var guidePipeline: MTLRenderPipelineState?
    private var linearBlits: [MTLPixelFormat.RawValue: MTLRenderPipelineState] = [:]
    private var emptyCube: MTLTexture?
    private var traceHistory = false
    private var probesValid = false
    private var history = false
    private var lastMode: LightMode?
    private var bottom: [MTLAccelerationStructure] = []
    private var bottomVersions: [UInt64] = []
    private var bottomDescriptors: [MTLPrimitiveAccelerationStructureDescriptor] = []
    private var top: MTLAccelerationStructure?
    private var scratch: MTLBuffer?
    private var pending: MTLCommandBuffer?
    private let timing = NSLock()

    public init?(device: MTLDevice? = MTLCreateSystemDefaultDevice()) {
        guard let device, let queue = device.makeCommandQueue() else { return nil }
        self.device = device
        self.queue = queue
        hardwareSupported = device.supportsRaytracing
        hardware = device.supportsRaytracing
        guard library(false) != nil else { return nil }
    }

    private func library(_ hardware: Bool) -> MTLLibrary? {
        if let found = libraries[hardware] { return found }
        let options = MTLCompileOptions()
        if #available(macOS 15.0, *) {
            options.mathMode = .safe
        } else {
            options.fastMathEnabled = false
        }
        options.languageVersion = .version3_1
        do {
            let made = try device.makeLibrary(source: String(nvmen.light.metalSource(hardware)), options: options)
            libraries[hardware] = made
            return made
        } catch {
            FileHandle.standardError.write("light: Metal shaders did not compile: \(error)\n".data(using: .utf8)!)
            return nil
        }
    }

    private func pipeline(_ name: String, hardware: Bool) -> MTLComputePipelineState? {
        let key = name + (hardware ? ".hw" : "")
        if let found = compute[key] { return found }
        guard let function = library(hardware)?.makeFunction(name: name),
              let made = try? device.makeComputePipelineState(function: function) else { return nil }
        compute[key] = made
        return made
    }

    private func blit(_ format: MTLPixelFormat) -> MTLRenderPipelineState? {
        if let found = blits[format.rawValue] { return found }
        guard let lib = library(false) else { return nil }
        let description = MTLRenderPipelineDescriptor()
        description.vertexFunction = lib.makeFunction(name: "blitVertex")
        description.fragmentFunction = lib.makeFunction(name: "blitFragment")
        description.colorAttachments[0].pixelFormat = format
        let made = try? device.makeRenderPipelineState(descriptor: description)
        blits[format.rawValue] = made
        return made
    }

    private func gbufferPipeline() -> MTLRenderPipelineState? {
        if let gbuffer { return gbuffer }
        guard let lib = library(false) else { return nil }
        let description = MTLRenderPipelineDescriptor()
        description.vertexFunction = lib.makeFunction(name: "gbufferVertex")
        description.fragmentFunction = lib.makeFunction(name: "gbufferFragment")
        for i in 0..<4 { description.colorAttachments[i].pixelFormat = .rgba32Float }
        description.depthAttachmentPixelFormat = .depth32Float
        gbuffer = try? device.makeRenderPipelineState(descriptor: description)
        let depth = MTLDepthStencilDescriptor()
        depth.depthCompareFunction = .less
        depth.isDepthWriteEnabled = true
        depthState = device.makeDepthStencilState(descriptor: depth)
        return gbuffer
    }

    private func upload(_ index: Int, _ block: nvmen.light.Block) {
        let (pointer, length) = floats(block)
        let size = max(length, 16)
        if slot.buffers[index] == nil || slot.buffers[index]!.length < size {
            slot.buffers[index] = device.makeBuffer(length: max(size, (slot.buffers[index]?.length ?? 0) * 3 / 2), options: .storageModeShared)
        }
        if let pointer, length > 0 { slot.buffers[index]!.contents().copyMemory(from: pointer, byteCount: length) }
    }

    private func uploadTail(_ index: Int, _ block: nvmen.light.Block, _ count: Int) -> Bool {
        let (pointer, length) = floats(block)
        guard let pointer, let buffer = slot.buffers[index], buffer.length >= length else { return false }
        let tail = count * MemoryLayout<Float>.size, start = length - tail
        guard start >= 0 else { return false }
        if tail > 0 { buffer.contents().advanced(by: start).copyMemory(from: UnsafeRawPointer(pointer).advanced(by: start), byteCount: tail) }
        return true
    }

    private static let halves: Set<String> = ["beauty", "tColour", "tMoments", "history", "historyMoments", "workA", "workB"]

    private func formatOf(_ name: String) -> MTLPixelFormat {
        name == "display" ? .rgba8Unorm : name == "depth" ? .depth32Float : Self.halves.contains(name) ? .rgba16Float : .rgba32Float
    }

    private func texture(_ name: String) -> MTLTexture {
        if let fixed = fixedSizes[name] { return sized(name, fixed.0, fixed.1, fixed.2) }
        return sized(name, width, height, formatOf(name))
    }

    private func sized(_ name: String, _ w: Int, _ h: Int, _ format: MTLPixelFormat) -> MTLTexture {
        fixedSizes[name] = w == width && h == height && format == formatOf(name) ? nil : (w, h, format)
        if let found = textures[name], found.width == w, found.height == h, found.pixelFormat == format { return found }
        let description = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: w, height: h, mipmapped: false)
        description.usage = format == .depth32Float ? [.renderTarget] : [.shaderRead, .shaderWrite, .renderTarget]
        description.storageMode = .private
        let made = device.makeTexture(descriptor: description)!
        textures[name] = made
        return made
    }

    private func swap(_ a: String, _ b: String) {
        let t = textures[a]
        textures[a] = textures[b]
        textures[b] = t
    }

    public var framesInFlight: Int {
        slotLock.lock()
        defer { slotLock.unlock() }
        return slots.filter { $0.busy }.count
    }

    public var hasFrame: Bool { textures["display"] != nil }

    private func claim(_ commands: MTLCommandBuffer) {
        slotLock.lock()
        let chosen = slots.first { !$0.busy } ?? {
            let made = Slot()
            slots.append(made)
            return made
        }()
        chosen.busy = true
        slotLock.unlock()
        slot = chosen
        commands.addCompletedHandler { [weak self] _ in
            guard let self else { return }
            self.slotLock.lock()
            chosen.busy = false
            self.slotLock.unlock()
        }
    }

    private func prepare(_ world: World, _ commands: MTLCommandBuffer) {
        claim(commands)
        if world.topologyVersion() != slot.topology || world.geometryVersion() != slot.geometry {
            let nodes = nvmen.light.nodesOf(world)
            if world.surfaceVersion() != slot.surface || !uploadTail(0, nodes, Int(world.topNodeCount() * nvmen.light.nodeFloats())) {
                upload(0, nodes)
                upload(1, nvmen.light.trianglesOf(world))
                upload(2, nvmen.light.normalsOf(world))
                upload(13, nvmen.light.opennessOf(world))
                slot.surface = world.surfaceVersion()
            }
            upload(3, nvmen.light.instancesOf(world))
            upload(5, nvmen.light.lightsOf(world))
            slot.topology = world.topologyVersion()
            slot.geometry = world.geometryVersion()
        }
        upload(4, nvmen.light.materialsOf(world))
        upload(6, nvmen.light.frameOf(world))
        upload(12, nvmen.light.localsOf(world))
    }

    private func buildAccelerations(_ world: World, _ commands: MTLCommandBuffer) {
        let meshes = Int(world.meshCount())
        let rebuild = world.topologyVersion() != topology || bottom.count != meshes
        guard let triangles = slot.buffers[1] else { return }
        var built: [(MTLAccelerationStructure, MTLPrimitiveAccelerationStructureDescriptor, Bool)] = []
        if rebuild {
            bottom = []
            bottomVersions = []
            bottomDescriptors = []
        }
        for m in 0..<meshes {
            let range = world.range(Int32(m))
            let version = world.meshVersion(Int32(m))
            if !rebuild && bottomVersions[m] == version { continue }
            let geometry = MTLAccelerationStructureTriangleGeometryDescriptor()
            geometry.vertexBuffer = triangles
            geometry.vertexBufferOffset = Int(range.firstTriangle) * 48
            geometry.vertexStride = 16
            geometry.vertexFormat = .float3
            geometry.triangleCount = Int(range.triangleCount)
            geometry.opaque = true
            let description = MTLPrimitiveAccelerationStructureDescriptor()
            description.geometryDescriptors = [geometry]
            description.usage = .refit
            if rebuild {
                let sizes = device.accelerationStructureSizes(descriptor: description)
                guard let structure = device.makeAccelerationStructure(size: sizes.accelerationStructureSize) else { continue }
                bottom.append(structure)
                bottomVersions.append(version)
                bottomDescriptors.append(description)
                built.append((structure, description, true))
            } else {
                bottomVersions[m] = version
                bottomDescriptors[m] = description
                built.append((bottom[m], description, false))
            }
        }
        var scratchSize = 0
        for (_, description, _) in built {
            let sizes = device.accelerationStructureSizes(descriptor: description)
            scratchSize = max(scratchSize, max(sizes.buildScratchBufferSize, sizes.refitScratchBufferSize))
        }
        let instances = Int(world.packedInstanceCount())
        var descriptors = [MTLAccelerationStructureInstanceDescriptor](repeating: MTLAccelerationStructureInstanceDescriptor(), count: max(instances, 1))
        let block = nvmen.light.instancesOf(world)
        if let data = block.data {
            for i in 0..<instances {
                let base = data + i * Int(nvmen.light.kInstanceTexels) * 4
                var d = MTLAccelerationStructureInstanceDescriptor()
                var matrix = MTLPackedFloat4x3()
                matrix.columns = (MTLPackedFloat3Make(base[0], base[4], base[8]), MTLPackedFloat3Make(base[1], base[5], base[9]),
                                  MTLPackedFloat3Make(base[2], base[6], base[10]), MTLPackedFloat3Make(base[3], base[7], base[11]))
                d.transformationMatrix = matrix
                d.options = .opaque
                d.mask = UInt32(max(base[41], 0))
                d.intersectionFunctionTableOffset = 0
                d.accelerationStructureIndex = UInt32(base[40])
                descriptors[i] = d
            }
        }
        let instanceLength = descriptors.count * MemoryLayout<MTLAccelerationStructureInstanceDescriptor>.stride
        if slot.instanceBuffer == nil || slot.instanceBuffer!.length < instanceLength {
            slot.instanceBuffer = device.makeBuffer(length: instanceLength, options: .storageModeShared)
        }
        descriptors.withUnsafeBytes { slot.instanceBuffer!.contents().copyMemory(from: $0.baseAddress!, byteCount: instanceLength) }
        let topDescription = MTLInstanceAccelerationStructureDescriptor()
        topDescription.instancedAccelerationStructures = bottom
        topDescription.instanceCount = instances
        topDescription.instanceDescriptorBuffer = slot.instanceBuffer
        let topSizes = device.accelerationStructureSizes(descriptor: topDescription)
        scratchSize = max(scratchSize, topSizes.buildScratchBufferSize)
        if scratch == nil || scratch!.length < scratchSize {
            scratch = device.makeBuffer(length: max(scratchSize, 256), options: .storageModePrivate)
        }
        if top == nil || top!.size < topSizes.accelerationStructureSize {
            top = device.makeAccelerationStructure(size: topSizes.accelerationStructureSize)
        }
        guard let scratch, let top, instances > 0 else { return }
        for (structure, description, fresh) in built {
            guard let encoder = commands.makeAccelerationStructureCommandEncoder() else { return }
            if fresh {
                encoder.build(accelerationStructure: structure, descriptor: description, scratchBuffer: scratch, scratchBufferOffset: 0)
            } else {
                encoder.refit(sourceAccelerationStructure: structure, descriptor: description, destinationAccelerationStructure: nil,
                              scratchBuffer: scratch, scratchBufferOffset: 0)
            }
            encoder.endEncoding()
        }
        guard let encoder = commands.makeAccelerationStructureCommandEncoder() else { return }
        encoder.build(accelerationStructure: top, descriptor: topDescription, scratchBuffer: scratch, scratchBufferOffset: 0)
        encoder.endEncoding()
    }

    private func bindScene(_ encoder: MTLComputeCommandEncoder, hardware: Bool) {
        for i in [0, 1, 2, 3, 4, 5, 6, 12, 13] { encoder.setBuffer(slot.buffers[i], offset: 0, index: i) }
        if hardware, let top {
            encoder.setAccelerationStructure(top, bufferIndex: 7)
            for structure in bottom { encoder.useResource(structure, usage: .read) }
        }
    }

    private func dispatch(_ encoder: MTLComputeCommandEncoder, _ state: MTLComputePipelineState, width: Int, height: Int) {
        encoder.setComputePipelineState(state)
        let w = state.threadExecutionWidth
        let h = max(state.maxTotalThreadsPerThreadgroup / w, 1)
        encoder.dispatchThreads(MTLSize(width: width, height: height, depth: 1), threadsPerThreadgroup: MTLSize(width: w, height: min(h, 8), depth: 1))
    }

    private func run(_ commands: MTLCommandBuffer, _ name: String, hardware: Bool = false, scene: Bool = false, textures names: [String],
                     constants: [(Int, [Float])] = [], integers: [(Int, Int32)] = [], extra: [(Int, MTLTexture)] = [], size: (Int, Int)? = nil) {
        guard let state = pipeline(name, hardware: hardware), let encoder = computeEncoder(commands) else { return }
        if scene { bindScene(encoder, hardware: hardware) } else { encoder.setBuffer(slot.buffers[6], offset: 0, index: 6) }
        for (i, name) in names.enumerated() { encoder.setTexture(texture(name), index: i) }
        for (index, value) in extra { encoder.setTexture(value, index: index) }
        for (index, values) in constants { values.withUnsafeBytes { encoder.setBytes($0.baseAddress!, length: $0.count, index: index) } }
        for (index, value) in integers {
            var v = value
            encoder.setBytes(&v, length: 4, index: index)
        }
        dispatch(encoder, state, width: size?.0 ?? width, height: size?.1 ?? height)
        encoder.endEncoding()
    }

    private func computeEncoder(_ commands: MTLCommandBuffer) -> MTLComputeCommandEncoder? {
        guard let timeCompute else { return commands.makeComputeCommandEncoder() }
        let pass = MTLComputePassDescriptor()
        timeCompute(pass, stage)
        return commands.makeComputeCommandEncoder(descriptor: pass)
    }

    private func drawSun(_ world: World, _ commands: MTLCommandBuffer) -> MTLTexture? {
        if sunState == nil, let lib = library(false) {
            let description = MTLRenderPipelineDescriptor()
            description.vertexFunction = lib.makeFunction(name: "sunVertex")
            description.fragmentFunction = lib.makeFunction(name: "sunFragment")
            description.colorAttachments[0].pixelFormat = .r32Float
            description.depthAttachmentPixelFormat = .depth32Float
            sunState = try? device.makeRenderPipelineState(descriptor: description)
        }
        guard let state = sunState, depthState != nil || gbufferPipeline() != nil else { return nil }
        let size = Int(nvmen.light.kSunMapSize)
        let map = sized("sun.map", size, size, .r32Float)
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = map
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColor(red: 1, green: 1, blue: 1, alpha: 1)
        pass.depthAttachment.texture = sized("sun.depth", size, size, .depth32Float)
        pass.depthAttachment.loadAction = .clear
        pass.depthAttachment.clearDepth = 1
        pass.depthAttachment.storeAction = .dontCare
        timeRender?(pass, stage)
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return nil }
        encoder.setRenderPipelineState(state)
        encoder.setDepthStencilState(depthState)
        encoder.setCullMode(.none)
        for i in [1, 3, 6] { encoder.setVertexBuffer(slot.buffers[i], offset: 0, index: i) }
        let frame = nvmen.light.frameOf(world)
        let on = frame.data.map { $0[(Int(nvmen.light.kFrameSunShadow) + 3) * 4 + 2] > 0.5 } ?? false
        let block = nvmen.light.instancesOf(world)
        if on, let data = block.data {
            for i in 0..<Int(world.packedInstanceCount()) {
                let info = data + (i * Int(nvmen.light.kInstanceTexels) + 9) * 4
                let first = Int(info[1]), count = Int(info[2])
                if count == 0 || (Int(info[5]) & 1) == 0 { continue }
                encoder.drawPrimitives(type: .triangle, vertexStart: first * 3, vertexCount: count * 3, instanceCount: 1, baseInstance: i)
            }
        }
        encoder.endEncoding()
        return map
    }

    private func rasterize(_ world: World, _ commands: MTLCommandBuffer) {
        guard let state = gbufferPipeline() else { return }
        let pass = MTLRenderPassDescriptor()
        let clears: [MTLClearColor] = [MTLClearColor(red: 0, green: 0, blue: 0, alpha: -1), MTLClearColor(red: 0, green: 0, blue: 0, alpha: -1),
                                       MTLClearColor(red: -1e4, green: -1e4, blue: 0, alpha: 0), MTLClearColor(red: 1, green: 1, blue: 1, alpha: 0)]
        for i in 0..<4 {
            pass.colorAttachments[i].texture = texture("g\(i)")
            pass.colorAttachments[i].loadAction = .clear
            pass.colorAttachments[i].storeAction = .store
            pass.colorAttachments[i].clearColor = clears[i]
        }
        pass.depthAttachment.texture = texture("depth")
        pass.depthAttachment.loadAction = .clear
        pass.depthAttachment.clearDepth = 1
        pass.depthAttachment.storeAction = .dontCare
        timeRender?(pass, stage)
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        encoder.setRenderPipelineState(state)
        encoder.setDepthStencilState(depthState)
        encoder.setCullMode(.none)
        for i in [1, 2, 3, 6, 13] { encoder.setVertexBuffer(slot.buffers[i], offset: 0, index: i) }
        for i in [4, 6] { encoder.setFragmentBuffer(slot.buffers[i], offset: 0, index: i) }
        let block = nvmen.light.instancesOf(world)
        if let data = block.data {
            for i in 0..<Int(world.packedInstanceCount()) {
                let info = data + (i * Int(nvmen.light.kInstanceTexels) + 9) * 4
                let first = Int(info[1]), count = Int(info[2])
                if count == 0 || info[6] > 0.5 { continue }
                encoder.drawPrimitives(type: .triangle, vertexStart: first * 3, vertexCount: count * 3, instanceCount: 1, baseInstance: i)
            }
        }
        encoder.endEncoding()
    }

    public func encode(_ world: World, commands: MTLCommandBuffer) {
        prepare(world, commands)
        let frame = nvmen.light.frameOf(world)
        guard let data = frame.data else { return }
        let w = Int(data[2 * 4 + 3]), h = Int(data[3 * 4 + 3])
        if w != width || h != height { history = false }
        width = w
        height = h
        let mode = LightMode(world.settings.mode)
        if mode != lastMode || data[28 * 4 + 2] < 0.5 { history = false }
        lastMode = mode
        let useHardware = hardware && hardwareSupported && mode != .raster
        if useHardware { buildAccelerations(world, commands) }
        topology = world.topologyVersion()
        geometry = world.geometryVersion()
        let index = Int(data[10 * 4])
        switch mode {
        case .path:
            run(commands, "pathKernel", hardware: useHardware, scene: true, textures: ["accumA", "accumB", "beauty", "g0", "g1", "g2", "g3"])
            swap("accumA", "accumB")
        case .hybrid:
            rasterize(world, commands)
            run(commands, "hybridKernel", hardware: useHardware, scene: true, textures: ["g0", "g1", "g2", "g3", "beauty"])
        case .raster:
            rasterize(world, commands)
            let map = drawSun(world, commands)
            run(commands, "rasterKernel", scene: true, textures: ["g0", "g1", "g2", "g3", "beauty"], extra: map.map { [(5, $0)] } ?? [])
        }
        let denoiseOn = data[30 * 4] > 0.5
        let denoise = denoiseOn && (mode == .hybrid || (mode == .path && Float(index + 1) < data[30 * 4 + 1]))
        if denoise {
            run(commands, "temporalKernel", textures: ["beauty", "g0", "g1", "g2", "g3", "pg0", "pg1", "history", "historyMoments", "tColour", "tMoments"],
                constants: [(11, [history ? 1 : 0, 0.2, 0, 0])])
            run(commands, "varianceKernel", textures: ["tColour", "tMoments", "g0", "g1", "workA"])
            for i in 0..<5 {
                run(commands, "atrousKernel", textures: ["workA", "g0", "g1", "workB", "tColour", "history"], integers: [(11, Int32(1 << i))])
                swap("workA", "workB")
            }
            swap("tMoments", "historyMoments")
            history = true
        } else {
            history = false
        }
        run(commands, "compositeKernel", textures: ["workA", "beauty", "g3", "linear", "display"], integers: [(11, denoise ? 1 : 0)])
        display = textures["display"]
        linear = textures["linear"]
        if denoise {
            swap("g0", "pg0")
            swap("g1", "pg1")
        }
        commands.addCompletedHandler { [weak self] buffer in
            let ms = (buffer.gpuEndTime - buffer.gpuStartTime) * 1000
            guard let self, ms > 0 else { return }
            self.timing.lock()
            self.gpuMilliseconds = ms
            self.timing.unlock()
        }
        pending = commands
    }

    public func present(into target: MTLTexture, commands: MTLCommandBuffer) {
        guard let display, let state = blit(target.pixelFormat) else { return }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = target
        pass.colorAttachments[0].loadAction = .dontCare
        pass.colorAttachments[0].storeAction = .store
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        encoder.setRenderPipelineState(state)
        encoder.setFragmentTexture(display, index: 0)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
    }

    public func render(_ world: World) {
        guard let commands = queue.makeCommandBuffer() else { return }
        encode(world, commands: commands)
        commands.commit()
        commands.waitUntilCompleted()
        pending = nil
    }

    private func readBack(_ texture: MTLTexture, bytesPerPixel: Int) -> [UInt8] {
        let row = texture.width * bytesPerPixel
        guard let buffer = device.makeBuffer(length: row * texture.height, options: .storageModeShared), let commands = queue.makeCommandBuffer(),
              let blit = commands.makeBlitCommandEncoder() else { return [] }
        blit.copy(from: texture, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(x: 0, y: 0, z: 0),
                  sourceSize: MTLSize(width: texture.width, height: texture.height, depth: 1), to: buffer, destinationOffset: 0,
                  destinationBytesPerRow: row, destinationBytesPerImage: row * texture.height)
        blit.endEncoding()
        commands.commit()
        commands.waitUntilCompleted()
        return Array(UnsafeBufferPointer(start: buffer.contents().assumingMemoryBound(to: UInt8.self), count: row * texture.height))
    }

    private func readFloats(_ texture: MTLTexture) -> [Float] {
        let bytes = readBack(texture, bytesPerPixel: 16)
        return bytes.withUnsafeBytes { Array($0.bindMemory(to: Float.self)) }
    }

    public func readLinear() -> [Float] {
        pending?.waitUntilCompleted()
        guard let linear else { return [] }
        return readFloats(linear)
    }

    public func readTexture(_ name: String) -> [Float] {
        pending?.waitUntilCompleted()
        guard let t = textures[name] else { return [] }
        if t.pixelFormat == .rgba16Float {
            let bytes = readBack(t, bytesPerPixel: 8)
            let halves = bytes.withUnsafeBytes { Array($0.bindMemory(to: UInt16.self)) }
            return halves.map { h in
                let sign: Float = h & 0x8000 != 0 ? -1 : 1
                let exponent = Int((h >> 10) & 0x1f), mantissa = Float(h & 0x3ff)
                if exponent == 0 { return sign * mantissa * Float(pow(2.0, -24.0)) }
                if exponent == 31 { return mantissa == 0 ? sign * .infinity : .nan }
                return sign * (1 + mantissa / 1024) * Float(pow(2.0, Double(exponent - 15)))
            }
        }
        guard t.pixelFormat == .rgba32Float else { return [] }
        return readFloats(t)
    }

    public func readDisplay() -> [UInt8] {
        pending?.waitUntilCompleted()
        guard let display else { return [] }
        return readBack(display, bytesPerPixel: 4)
    }

    public func trace(_ world: World, rays: [Float], hardware: Bool) -> (hits: [Float], milliseconds: Double) {
        let count = rays.count / 8
        guard count > 0, let commands = queue.makeCommandBuffer() else { return ([], 0) }
        prepare(world, commands)
        if hardware { buildAccelerations(world, commands) }
        topology = world.topologyVersion()
        geometry = world.geometryVersion()
        let rayBuffer = rays.withUnsafeBytes { device.makeBuffer(bytes: $0.baseAddress!, length: $0.count, options: .storageModeShared) }
        let hitBuffer = device.makeBuffer(length: count * 32, options: .storageModeShared)
        guard let state = pipeline("rayKernel", hardware: hardware), let encoder = commands.makeComputeCommandEncoder() else { return ([], 0) }
        bindScene(encoder, hardware: hardware)
        encoder.setBuffer(rayBuffer, offset: 0, index: 8)
        encoder.setBuffer(hitBuffer, offset: 0, index: 9)
        var n = UInt32(count)
        encoder.setBytes(&n, length: 4, index: 10)
        encoder.setComputePipelineState(state)
        encoder.dispatchThreads(MTLSize(width: count, height: 1, depth: 1), threadsPerThreadgroup: MTLSize(width: state.threadExecutionWidth, height: 1, depth: 1))
        encoder.endEncoding()
        commands.commit()
        commands.waitUntilCompleted()
        let ms = (commands.gpuEndTime - commands.gpuStartTime) * 1000
        guard let hitBuffer else { return ([], ms) }
        let pointer = hitBuffer.contents().bindMemory(to: Float.self, capacity: count * 8)
        return (Array(UnsafeBufferPointer(start: pointer, count: count * 8)), ms)
    }

    public struct Traced {
        public let shade: MTLTexture
        public let indirect: MTLTexture
        public let reflection: MTLTexture
    }

    private func guideState() -> MTLRenderPipelineState? {
        if let guidePipeline { return guidePipeline }
        guard let lib = library(false) else { return nil }
        let description = MTLRenderPipelineDescriptor()
        description.vertexFunction = lib.makeFunction(name: "gbufferVertex")
        description.fragmentFunction = lib.makeFunction(name: "guideFragment")
        description.colorAttachments[0].pixelFormat = .rgba32Float
        description.depthAttachmentPixelFormat = .depth32Float
        guidePipeline = try? device.makeRenderPipelineState(descriptor: description)
        if depthState == nil {
            let depth = MTLDepthStencilDescriptor()
            depth.depthCompareFunction = .less
            depth.isDepthWriteEnabled = true
            depthState = device.makeDepthStencilState(descriptor: depth)
        }
        return guidePipeline
    }

    private func cube() -> MTLTexture? {
        if let emptyCube { return emptyCube }
        let description = MTLTextureDescriptor.textureCubeDescriptor(pixelFormat: .rgba16Float, size: 1, mipmapped: false)
        description.usage = [.shaderRead]
        emptyCube = device.makeTexture(descriptor: description)
        return emptyCube
    }

    private func rasterizeGuide(_ world: World, _ commands: MTLCommandBuffer, width w: Int, height h: Int) {
        guard let state = guideState() else { return }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = sized("full.guide", w, h, .rgba32Float)
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: -1)
        pass.depthAttachment.texture = sized("full.depth", w, h, .depth32Float)
        pass.depthAttachment.loadAction = .clear
        pass.depthAttachment.clearDepth = 1
        pass.depthAttachment.storeAction = .dontCare
        timeRender?(pass, stage)
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        encoder.setRenderPipelineState(state)
        encoder.setDepthStencilState(depthState)
        encoder.setCullMode(.none)
        for i in [1, 2, 3, 6, 13] { encoder.setVertexBuffer(slot.buffers[i], offset: 0, index: i) }
        encoder.setFragmentBuffer(slot.buffers[6], offset: 0, index: 6)
        let block = nvmen.light.instancesOf(world)
        if let data = block.data {
            for i in 0..<Int(world.packedInstanceCount()) {
                let info = data + (i * Int(nvmen.light.kInstanceTexels) + 9) * 4
                let first = Int(info[1]), count = Int(info[2])
                if count == 0 || info[6] > 0.5 { continue }
                encoder.drawPrimitives(type: .triangle, vertexStart: first * 3, vertexCount: count * 3, instanceCount: 1, baseInstance: i)
            }
        }
        encoder.endEncoding()
    }

    private func denoiseSignal(_ commands: MTLCommandBuffer, _ signal: String, passes: Int) -> String {
        run(commands, "temporalKernel", textures: [signal, "g0", "g1", "g2", "white", "pg0", "pg1", signal + ".history", signal + ".historyMoments",
                                                   signal + ".tColour", signal + ".tMoments"],
            constants: [(11, [traceHistory ? 1 : 0, 0.1, 0, 0])])
        run(commands, "varianceKernel", textures: [signal + ".tColour", signal + ".tMoments", "g0", "g1", signal + ".workA"])
        for i in 0..<passes {
            run(commands, "atrousKernel", textures: [signal + ".workA", "g0", "g1", signal + ".workB", signal + ".tColour", signal + ".history"],
                integers: [(11, Int32(1 << i))])
            swap(signal + ".workA", signal + ".workB")
        }
        if passes == 0 { swap(signal + ".tColour", signal + ".history") }
        swap(signal + ".tMoments", signal + ".historyMoments")
        return passes == 0 ? signal + ".history" : signal + ".workA"
    }

    public func encodeTrace(_ world: World, commands: MTLCommandBuffer, fullWidth: Int, fullHeight: Int, environment: MTLTexture?) -> Traced? {
        prepare(world, commands)
        let frame = nvmen.light.frameOf(world)
        guard let data = frame.data else { return nil }
        let w = Int(data[2 * 4 + 3]), h = Int(data[3 * 4 + 3])
        if w != width || h != height || data[28 * 4 + 2] < 0.5 { traceHistory = false }
        if data[28 * 4 + 2] < 0.5 { probesValid = false }
        width = w
        height = h
        let useHardware = hardware && hardwareSupported
        if useHardware { buildAccelerations(world, commands) }
        topology = world.topologyVersion()
        geometry = world.geometryVersion()
        let flags = (data[31 * 4], data[31 * 4 + 1], data[31 * 4 + 2], data[31 * 4 + 3])
        guard let sky = environment ?? cube() else { return nil }
        stage = "trace.gbuffer"
        rasterize(world, commands)
        run(commands, "fillKernel", textures: ["white"], constants: [(11, [1, 1, 1, 1])])
        let probeRays = (Int(nvmen.light.kProbeRays), Int(nvmen.light.kProbeCount))
        let probeTexels = (Int(nvmen.light.kProbeTexels), Int(nvmen.light.kProbeCount))
        _ = sized("probes", probeTexels.0, probeTexels.1, .rgba32Float)
        _ = sized("probesNext", probeTexels.0, probeTexels.1, .rgba32Float)
        _ = sized("probeRays", probeRays.0, probeRays.1, .rgba32Float)
        if flags.2 > 0.5 {
            stage = "trace.probes"
            if !probesValid {
                run(commands, "fillKernel", textures: ["probes"], constants: [(11, [0, 0, 0, 0])], size: probeTexels)
                probesValid = true
            }
            run(commands, "probeRayKernel", hardware: useHardware, scene: true, textures: ["probes"], extra: [(1, sky), (2, texture("probeRays"))],
                size: probeRays)
            run(commands, "probeUpdateKernel", hardware: useHardware, scene: true, textures: ["probeRays", "probes", "probesNext"], size: probeTexels)
            swap("probes", "probesNext")
        }
        stage = "trace.rays"
        run(commands, "traceKernel", hardware: useHardware, scene: true, textures: ["g0", "g1", "g3", "probes"],
            extra: [(4, sky), (5, texture("t.shade")), (6, texture("t.indirect")), (7, texture("t.reflection")), (8, texture("t.weights"))])
        if data[37 * 4] > 1.5 || data[37 * 4 + 1] > 1.5 || data[37 * 4 + 2] > 1.5 {
            run(commands, "fillSkippedKernel", textures: ["t.shade", "t.indirect", "t.reflection", "g0", "g1", "f.shade", "f.indirect", "f.reflection"])
            swap("t.shade", "f.shade")
            swap("t.indirect", "f.indirect")
            swap("t.reflection", "f.reflection")
        }
        let denoise = data[30 * 4] > 0.5
        var shade = "t.shade", indirect = "t.indirect", reflection = "t.reflection"
        if denoise {
            stage = "trace.denoise"
            if flags.0 > 0.5 || flags.1 > 0.5 { shade = denoiseSignal(commands, "t.shade", passes: 2) }
            if flags.2 > 0.5 { indirect = denoiseSignal(commands, "t.indirect", passes: 2) }
            if flags.3 > 0.5 { reflection = denoiseSignal(commands, "t.reflection", passes: 1) }
            swap("g0", "pg0")
            swap("g1", "pg1")
            traceHistory = true
        } else {
            traceHistory = false
        }
        let lowG0 = denoise ? "pg0" : "g0", lowG1 = denoise ? "pg1" : "g1"
        stage = "trace.resolve"
        rasterizeGuide(world, commands, width: fullWidth, height: fullHeight)
        let outShade = sized("out.shade", fullWidth, fullHeight, .rgba16Float)
        let outIndirect = sized("out.indirect", fullWidth, fullHeight, .rgba16Float)
        let outReflection = sized("out.reflection", fullWidth, fullHeight, .rgba16Float)
        run(commands, "resolveKernel", textures: ["full.guide", lowG0, lowG1, shade, indirect, reflection, "t.weights"],
            constants: [(11, [Float(fullWidth), Float(fullHeight), 0, 0])], extra: [(7, outShade), (8, outIndirect), (9, outReflection)],
            size: (fullWidth, fullHeight))
        return Traced(shade: outShade, indirect: outIndirect, reflection: outReflection)
    }

    private func linearBlit(_ format: MTLPixelFormat) -> MTLRenderPipelineState? {
        if let found = linearBlits[format.rawValue] { return found }
        guard let lib = library(false) else { return nil }
        let description = MTLRenderPipelineDescriptor()
        description.vertexFunction = lib.makeFunction(name: "blitVertex")
        description.fragmentFunction = lib.makeFunction(name: "linearFragment")
        description.colorAttachments[0].pixelFormat = format
        let made = try? device.makeRenderPipelineState(descriptor: description)
        linearBlits[format.rawValue] = made
        return made
    }

    public func encodePath(_ world: World, commands: MTLCommandBuffer, into target: MTLTexture) {
        stage = "trace.path"
        encode(world, commands: commands)
        guard let linear, let state = linearBlit(target.pixelFormat) else { return }
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = target
        pass.colorAttachments[0].loadAction = .dontCare
        pass.colorAttachments[0].storeAction = .store
        timeRender?(pass, stage)
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        encoder.setRenderPipelineState(state)
        encoder.setFragmentTexture(linear, index: 0)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
    }
}
