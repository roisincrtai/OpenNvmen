import Metal
import NumenRender

final class MetalLighting {
    private let device: MTLDevice
    private let bake: MTLRenderPipelineState?
    private let filter: MTLRenderPipelineState?
    private let irradiance: MTLRenderPipelineState?
    private let caster: MTLRenderPipelineState?
    private let clearer: MTLRenderPipelineState?
    private let depthOn: MTLDepthStencilState?
    private let depthAlways: MTLDepthStencilState?
    var clock: MetalPassClock?
    var traced: TracedFrame<MTLTexture>?
    var occlusion: MTLTexture?
    var instanceWork: MetalInstances?
    private(set) var sky: MTLTexture?
    private(set) var environment: MTLTexture?
    private(set) var irradianceMap: MTLTexture?
    private(set) var levels = 0
    private(set) var cascadeAtlas: MTLTexture?
    private(set) var localAtlas: MTLTexture?
    let white: MTLTexture?
    let emptyCube: MTLTexture?
    let emptyDepth: MTLTexture?
    let emptyBuffer: MTLBuffer?
    private var textures: [ObjectIdentifier: (owner: Weak, texture: MTLTexture)] = [:]
    private var surfaces: [ObjectIdentifier: (owner: Weak, buffer: MTLBuffer, revision: Int)] = [:]
    private var rings: [[MTLBuffer?]] = Array(repeating: Array(repeating: nil, count: 4), count: 3)
    private var ringIndex = 0
    private(set) var lightBuffers: [MTLBuffer?] = [nil, nil, nil, nil]
    private var size = 0

    final class Weak {
        weak var value: AnyObject?
        init(_ value: AnyObject) { self.value = value }
    }

    init(device: MTLDevice, library: MTLLibrary) {
        self.device = device
        func make(_ fragment: String) -> MTLRenderPipelineState? {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = library.makeFunction(name: "screen_vertex")
            d.fragmentFunction = library.makeFunction(name: fragment)
            d.colorAttachments[0].pixelFormat = .rgba16Float
            return try? device.makeRenderPipelineState(descriptor: d)
        }
        bake = make("env_bake_fragment")
        filter = make("env_filter_fragment")
        irradiance = make("env_irradiance_fragment")
        let depthOnly = MTLRenderPipelineDescriptor()
        depthOnly.vertexFunction = library.makeFunction(name: "caster_vertex")
        depthOnly.depthAttachmentPixelFormat = .depth32Float
        caster = try? device.makeRenderPipelineState(descriptor: depthOnly)
        let clearing = MTLRenderPipelineDescriptor()
        clearing.vertexFunction = library.makeFunction(name: "far_vertex")
        clearing.depthAttachmentPixelFormat = .depth32Float
        clearer = try? device.makeRenderPipelineState(descriptor: clearing)
        let on = MTLDepthStencilDescriptor()
        on.depthCompareFunction = .less
        on.isDepthWriteEnabled = true
        depthOn = device.makeDepthStencilState(descriptor: on)
        let always = MTLDepthStencilDescriptor()
        always.depthCompareFunction = .always
        always.isDepthWriteEnabled = true
        depthAlways = device.makeDepthStencilState(descriptor: always)
        let w = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: 1, height: 1, mipmapped: false)
        w.storageMode = .managed
        white = device.makeTexture(descriptor: w)
        var bytes: [UInt8] = [255, 255, 255, 255]
        white?.replace(region: MTLRegionMake2D(0, 0, 1, 1), mipmapLevel: 0, withBytes: &bytes, bytesPerRow: 4)
        let cube = MTLTextureDescriptor.textureCubeDescriptor(pixelFormat: .rgba16Float, size: 1, mipmapped: false)
        cube.usage = [.shaderRead, .renderTarget]
        cube.storageMode = .private
        emptyCube = device.makeTexture(descriptor: cube)
        let depth = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .depth32Float, width: 1, height: 1, mipmapped: false)
        depth.usage = [.shaderRead, .renderTarget]
        depth.storageMode = .private
        emptyDepth = device.makeTexture(descriptor: depth)
        emptyBuffer = device.makeBuffer(length: 256, options: .storageModeShared)
    }

    func texture(_ texture: Texture?) -> MTLTexture? {
        guard let texture else { return white }
        let key = ObjectIdentifier(texture)
        if let found = textures[key], found.owner.value === texture { return found.texture }
        let format: MTLPixelFormat = texture.encoding == .Srgb ? .rgba8Unorm_srgb : .rgba8Unorm
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: texture.width, height: texture.height, mipmapped: texture.levels > 1)
        d.mipmapLevelCount = max(texture.levels, 1)
        d.usage = [.shaderRead]
        d.storageMode = .managed
        guard let made = device.makeTexture(descriptor: d) else { return white }
        for level in 0..<max(texture.levels, 1) {
            let l = texture.level(level)
            guard let bytes = l.bytes else { continue }
            made.replace(region: MTLRegionMake2D(0, 0, l.width, l.height), mipmapLevel: level, withBytes: bytes, bytesPerRow: l.width * 4)
        }
        if textures.count > 256 { textures = textures.filter { $0.value.owner.value != nil } }
        textures[key] = (Weak(texture), made)
        return made
    }

    func surface(for mesh: Mesh) -> MTLBuffer? {
        guard mesh.surfaced else { return emptyBuffer }
        let key = ObjectIdentifier(mesh)
        if let found = surfaces[key], found.revision == mesh.revision, found.owner.value === mesh { return found.buffer }
        let floats = mesh.vertexCount * Int(numen.render.kSurfaceFloats)
        guard let buffer = device.makeBuffer(length: max(floats * 4, 16), options: .storageModeShared) else { return emptyBuffer }
        mesh.copySurface(into: buffer.contents().assumingMemoryBound(to: Float.self))
        if surfaces.count > 1024 { surfaces = surfaces.filter { $0.value.owner.value != nil } }
        surfaces[key] = (Weak(mesh), buffer, mesh.revision)
        return buffer
    }

    func bindMaterial(_ mesh: Mesh, _ encoder: MTLRenderCommandEncoder) {
        encoder.setVertexBuffer(surface(for: mesh), offset: 0, index: 8)
        let t = mesh.textures
        if t.isEmpty {
            for index in 9...12 { encoder.setFragmentTexture(white, index: index) }
            return
        }
        encoder.setFragmentTexture(texture(t.albedo), index: 9)
        encoder.setFragmentTexture(texture(t.normal), index: 10)
        encoder.setFragmentTexture(texture(t.orm), index: 11)
        encoder.setFragmentTexture(texture(t.emissive), index: 12)
    }

    func bindLighting(_ encoder: MTLRenderCommandEncoder) {
        encoder.setFragmentTexture(environment ?? emptyCube, index: 13)
        encoder.setFragmentTexture(irradianceMap ?? emptyCube, index: 14)
        encoder.setFragmentTexture(localAtlas ?? emptyDepth, index: 15)
        encoder.setFragmentTexture(traced?.shade ?? white, index: 16)
        encoder.setFragmentTexture(traced?.indirect ?? white, index: 17)
        encoder.setFragmentTexture(traced?.reflection ?? white, index: 18)
        encoder.setFragmentTexture(occlusion ?? white, index: 19)
        for (i, buffer) in lightBuffers.enumerated() { encoder.setFragmentBuffer(buffer ?? emptyBuffer, offset: 0, index: 10 + i) }
    }

    private func ring(_ kind: Int, _ bytes: UnsafeRawPointer?, _ length: Int) -> MTLBuffer? {
        guard let bytes, length > 0 else { return emptyBuffer }
        if let buffer = rings[ringIndex][kind], buffer.length >= length {
            buffer.contents().copyMemory(from: bytes, byteCount: length)
            return buffer
        }
        let buffer = device.makeBuffer(length: max(length * 2, 256), options: .storageModeShared)
        buffer?.contents().copyMemory(from: bytes, byteCount: length)
        rings[ringIndex][kind] = buffer
        return buffer
    }

    func upload(_ lights: numen.render.LightList) {
        ringIndex = (ringIndex + 1) % rings.count
        lightBuffers[0] = ring(0, numen.render.lightDataOf(lights), Int(lights.lightFloats()) * 4)
        lightBuffers[1] = ring(1, numen.render.clusterDataOf(lights), Int(lights.clusterCount()) * 8)
        lightBuffers[2] = ring(2, numen.render.indexDataOf(lights), Int(lights.indexCount()) * 4)
        lightBuffers[3] = ring(3, numen.render.shadowDataOf(lights), Int(lights.shadowFloats()) * 4)
    }

    private func cubes(_ size: Int) {
        guard self.size != size || sky == nil else { return }
        self.size = size
        let s = MTLTextureDescriptor.textureCubeDescriptor(pixelFormat: .rgba16Float, size: size, mipmapped: true)
        s.usage = [.shaderRead, .renderTarget]
        s.storageMode = .private
        sky = device.makeTexture(descriptor: s)
        levels = min(6, Int(numen.render.mipCount(Int32(size), Int32(size))))
        let e = MTLTextureDescriptor.textureCubeDescriptor(pixelFormat: .rgba16Float, size: size, mipmapped: true)
        e.mipmapLevelCount = levels
        e.usage = [.shaderRead, .renderTarget]
        e.storageMode = .private
        environment = device.makeTexture(descriptor: e)
        let i = MTLTextureDescriptor.textureCubeDescriptor(pixelFormat: .rgba16Float, size: 32, mipmapped: false)
        i.usage = [.shaderRead, .renderTarget]
        i.storageMode = .private
        irradianceMap = device.makeTexture(descriptor: i)
    }

    private func facePass(_ target: MTLTexture, face: Int, level: Int, on commands: MTLCommandBuffer, _ body: (MTLRenderCommandEncoder) -> Void) {
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = target
        pass.colorAttachments[0].slice = face
        pass.colorAttachments[0].level = level
        pass.colorAttachments[0].loadAction = .dontCare
        pass.colorAttachments[0].storeAction = .store
        clock?.attach(pass, "sky")
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        body(encoder)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
    }

    func baked(_ size: Int) -> Bool { sky != nil && self.size == max(16, size) }

    func bakeSky(_ frame: inout [Float], size: Int, stages: Range<Int>, on commands: MTLCommandBuffer) {
        guard !stages.isEmpty else { return }
        cubes(max(16, size))
        guard let bake, let filter, let irradiance, let sky, let environment, let irradianceMap else { return }
        if stages.contains(0) {
            for face in 0..<6 {
                var info: [Float] = [Float(face), Float(self.size), 0, 0]
                facePass(sky, face: face, level: 0, on: commands) { encoder in
                    encoder.setRenderPipelineState(bake)
                    encoder.setFragmentBytes(&frame, length: frame.count * 4, index: 1)
                    encoder.setFragmentBytes(&info, length: 16, index: 6)
                }
            }
            if let blit = commands.makeBlitCommandEncoder() {
                blit.generateMipmaps(for: sky)
                blit.endEncoding()
            }
        }
        let split = min(2, levels)
        var filtered: [Int] = []
        if stages.contains(1) { filtered += Array(0..<split) }
        if stages.contains(2) { filtered += Array(split..<levels) }
        for level in filtered {
            let edge = max(self.size >> level, 1)
            let roughness = levels > 1 ? Float(level) / Float(levels - 1) : 0
            for face in 0..<6 {
                var info: [Float] = [Float(face), Float(edge), roughness, Float(self.size)]
                facePass(environment, face: face, level: level, on: commands) { encoder in
                    encoder.setRenderPipelineState(filter)
                    encoder.setFragmentBytes(&info, length: 16, index: 6)
                    encoder.setFragmentTexture(sky, index: 0)
                }
            }
        }
        if stages.contains(3) {
            let lod = max(log2(Float(self.size) / 8), 0)
            for face in 0..<6 {
                var info: [Float] = [Float(face), 32, lod, Float(self.size)]
                facePass(irradianceMap, face: face, level: 0, on: commands) { encoder in
                    encoder.setRenderPipelineState(irradiance)
                    encoder.setFragmentBytes(&info, length: 16, index: 6)
                    encoder.setFragmentTexture(sky, index: 0)
                }
            }
        }
    }

    private func depthTexture(_ current: MTLTexture?, _ edge: Int) -> MTLTexture? {
        if let current, current.width == edge { return current }
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .depth32Float, width: edge, height: edge, mipmapped: false)
        d.usage = [.renderTarget, .shaderRead]
        d.storageMode = .private
        return device.makeTexture(descriptor: d)
    }

    private func drawCasters(_ scene: Scene, _ matrix: numen.Mat4, _ items: [Mesh], _ encoder: MTLRenderCommandEncoder,
                             buffers: (Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)?) {
        var m = matrix
        withUnsafeBytes(of: &m) { encoder.setVertexBytes($0.baseAddress!, length: 64, index: 3) }
        let clip = withUnsafeBytes(of: &m) { Array($0.bindMemory(to: Float.self).prefix(16)) }
        for item in items {
            guard let found = buffers(item) else { continue }
            let runs = instanceWork?.bind(item, eye: scene.view.position, within: clip, encoder) ?? [0..<1]
            guard !runs.isEmpty else { continue }
            var draw = scene.drawConstants(item)
            encoder.setVertexBuffer(found.vertices, offset: 0, index: 0)
            encoder.setVertexBytes(&draw, length: draw.count * 4, index: 2)
            for run in runs {
                encoder.drawIndexedPrimitives(type: .triangle, indexCount: item.indexCount, indexType: .uint32, indexBuffer: found.indices, indexBufferOffset: 0,
                                              instanceCount: run.count, baseVertex: 0, baseInstance: run.lowerBound)
            }
        }
    }

    private func tiles(_ atlas: MTLTexture, _ work: [(rect: MTLScissorRect, item: ShadowWork)], _ scene: Scene, _ frame: inout [Float], name: String,
                       on commands: MTLCommandBuffer, buffers: (Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)?) {
        guard !work.isEmpty, let caster, let clearer else { return }
        let pass = MTLRenderPassDescriptor()
        pass.depthAttachment.texture = atlas
        pass.depthAttachment.loadAction = .load
        pass.depthAttachment.storeAction = .store
        clock?.attach(pass, name)
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        encoder.setVertexBytes(&frame, length: frame.count * 4, index: 1)
        for (rect, item) in work {
            encoder.setViewport(MTLViewport(originX: Double(rect.x), originY: Double(rect.y), width: Double(rect.width), height: Double(rect.height), znear: 0, zfar: 1))
            encoder.setScissorRect(rect)
            encoder.setRenderPipelineState(clearer)
            encoder.setDepthStencilState(depthAlways)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            encoder.setRenderPipelineState(caster)
            encoder.setDepthStencilState(depthOn)
            drawCasters(scene, item.matrix, item.casters, encoder, buffers: buffers)
        }
        encoder.endEncoding()
    }

    func renderCascades(_ lighting: SceneLighting, _ scene: Scene, _ frame: inout [Float], on commands: MTLCommandBuffer,
                        buffers: (Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)?) -> MTLTexture? {
        let cascades = lighting.cascades
        guard cascades.count > 0 else { return nil }
        let tile = Int(cascades.tileSize)
        cascadeAtlas = depthTexture(cascadeAtlas, tile * 2)
        guard let atlas = cascadeAtlas else { return nil }
        let work = lighting.dueCascades.map { item in
            (MTLScissorRect(x: (item.index % 2) * tile, y: (item.index / 2) * tile, width: tile, height: tile), item)
        }
        tiles(atlas, work, scene, &frame, name: "cascades", on: commands, buffers: buffers)
        return atlas
    }

    func renderLocalShadows(_ lighting: SceneLighting, _ scene: Scene, _ frame: inout [Float], on commands: MTLCommandBuffer,
                            buffers: (Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)?) {
        let lights = lighting.lights
        guard lights.shadowTileCount() > 0 else {
            localAtlas = nil
            lighting.forgetTiles()
            return
        }
        let edge = Int(lights.shadowAtlasSize())
        let before = localAtlas
        localAtlas = depthTexture(localAtlas, edge)
        guard let atlas = localAtlas else { return }
        let work = lighting.dueTiles(scene, recreated: before !== atlas).map { item -> (rect: MTLScissorRect, item: ShadowWork) in
            let t = numen.render.shadowTileOf(lights, Int32(item.index))
            let x = Int((t.rect.x * Float(edge)).rounded()), y = Int((t.rect.y * Float(edge)).rounded()), w = Int((t.rect.z * Float(edge)).rounded())
            return (MTLScissorRect(x: x, y: y, width: w, height: w), item)
        }
        tiles(atlas, work, scene, &frame, name: "local shadows", on: commands, buffers: buffers)
    }
}
