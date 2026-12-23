import Foundation
import Metal
import NumenRender
import OpenGL.GL3

final class MetalSpace {
    private let device: MTLDevice
    private var sky: MTLRenderPipelineState?
    private var look: MTLRenderPipelineState?
    private var additive: MTLRenderPipelineState?
    private var alpha: MTLRenderPipelineState?
    private var first: MTLRenderPipelineState?
    private var down: MTLRenderPipelineState?
    private var up: MTLRenderPipelineState?
    private var tone: MTLRenderPipelineState?
    private var bake: MTLRenderPipelineState?
    private var glowCube: MTLTexture?
    private var bakedKey: [Float] = []
    private let depthOn: MTLDepthStencilState?
    private let depthRead: MTLDepthStencilState?
    private let depthOff: MTLDepthStencilState?
    private var levels: [MTLTexture] = []
    private var size = (width: 0, height: 0)

    init(device: MTLDevice) {
        self.device = device
        let on = MTLDepthStencilDescriptor()
        on.depthCompareFunction = .less
        on.isDepthWriteEnabled = true
        depthOn = device.makeDepthStencilState(descriptor: on)
        let read = MTLDepthStencilDescriptor()
        read.depthCompareFunction = .less
        read.isDepthWriteEnabled = false
        depthRead = device.makeDepthStencilState(descriptor: read)
        let off = MTLDepthStencilDescriptor()
        off.depthCompareFunction = .always
        off.isDepthWriteEnabled = false
        depthOff = device.makeDepthStencilState(descriptor: off)
        let options = MTLCompileOptions()
        if #available(macOS 15.0, *) {
            options.mathMode = .fast
        } else {
            options.fastMathEnabled = true
        }
        let library: MTLLibrary
        do {
            library = try device.makeLibrary(source: SpaceShading.metal, options: options)
        } catch {
            FileHandle.standardError.write("metal space shaders: \(error)\n".data(using: .utf8)!)
            return
        }
        func make(_ vertex: String, _ fragment: String, _ format: MTLPixelFormat, depth: Bool, blend: numen.render.Blend) -> MTLRenderPipelineState? {
            let description = MTLRenderPipelineDescriptor()
            description.vertexFunction = library.makeFunction(name: vertex)
            description.fragmentFunction = library.makeFunction(name: fragment)
            description.colorAttachments[0].pixelFormat = format
            if depth { description.depthAttachmentPixelFormat = .depth32Float }
            if blend != .Opaque {
                let attachment = description.colorAttachments[0]!
                attachment.isBlendingEnabled = true
                attachment.rgbBlendOperation = .add
                attachment.alphaBlendOperation = .add
                attachment.sourceRGBBlendFactor = .one
                attachment.sourceAlphaBlendFactor = .zero
                attachment.destinationRGBBlendFactor = blend == .Alpha ? .oneMinusSourceAlpha : .one
                attachment.destinationAlphaBlendFactor = .one
            }
            do {
                return try device.makeRenderPipelineState(descriptor: description)
            } catch {
                FileHandle.standardError.write("metal space pipeline \(fragment): \(error)\n".data(using: .utf8)!)
                return nil
            }
        }
        sky = make("space_screen_vertex", "space_sky_fragment", .rgba16Float, depth: true, blend: .Opaque)
        look = make("look_vertex", "look_fragment", .rgba16Float, depth: true, blend: .Opaque)
        additive = make("look_vertex", "glow_fragment", .rgba16Float, depth: true, blend: .Additive)
        alpha = make("look_vertex", "glow_fragment", .rgba16Float, depth: true, blend: .Alpha)
        first = make("space_screen_vertex", "bloom_first_fragment", .rgba16Float, depth: false, blend: .Opaque)
        down = make("space_screen_vertex", "bloom_down_fragment", .rgba16Float, depth: false, blend: .Opaque)
        up = make("space_screen_vertex", "bloom_up_fragment", .rgba16Float, depth: false, blend: .Additive)
        tone = make("space_screen_vertex", "space_tone_fragment", .bgra8Unorm, depth: false, blend: .Opaque)
        bake = make("space_screen_vertex", "space_bake_fragment", .rgba16Float, depth: false, blend: .Opaque)
    }

    func prepare(_ scene: Scene, _ commands: MTLCommandBuffer, _ space: inout [Float]) {
        guard scene.space.enabled, let bake else { return }
        let key = Array(space[0..<24])
        if glowCube != nil && key == bakedKey { return }
        let side = Int(numen.render.kSkyBakeSize)
        if glowCube == nil {
            let description = MTLTextureDescriptor.textureCubeDescriptor(pixelFormat: .rgba16Float, size: side, mipmapped: false)
            description.usage = [.renderTarget, .shaderRead]
            description.storageMode = .private
            glowCube = device.makeTexture(descriptor: description)
        }
        guard let glowCube else { return }
        for face in 0..<6 {
            let pass = MTLRenderPassDescriptor()
            pass.colorAttachments[0].texture = glowCube
            pass.colorAttachments[0].slice = face
            pass.colorAttachments[0].loadAction = .dontCare
            pass.colorAttachments[0].storeAction = .store
            guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
            var place: [Float] = [Float(face), Float(side), 0, 0]
            encoder.setRenderPipelineState(bake)
            encoder.setFragmentBytes(&space, length: space.count * 4, index: 3)
            encoder.setFragmentBytes(&place, length: 16, index: 6)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            encoder.endEncoding()
        }
        bakedKey = key
    }

    func drawSky(_ scene: Scene, _ encoder: MTLRenderCommandEncoder, _ space: inout [Float]) -> Bool {
        guard scene.space.enabled, let sky, let glowCube else { return false }
        encoder.setFragmentBytes(&space, length: space.count * 4, index: 3)
        encoder.setFragmentTexture(glowCube, index: 3)
        encoder.setRenderPipelineState(sky)
        encoder.setDepthStencilState(depthOff)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        return true
    }

    private func draw(_ scene: Scene, _ encoder: MTLRenderCommandEncoder, _ items: [Mesh], buffers: (Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)?) {
        var current: numen.render.Blend?
        for item in items {
            guard let found = buffers(item) else { continue }
            let blend = numen.render.blendOf(item.material.look.kind)
            if blend != current {
                current = blend
                switch blend {
                case .Opaque:
                    if let look { encoder.setRenderPipelineState(look) }
                    encoder.setDepthStencilState(depthOn)
                case .Alpha:
                    if let alpha { encoder.setRenderPipelineState(alpha) }
                    encoder.setDepthStencilState(depthRead)
                default:
                    if let additive { encoder.setRenderPipelineState(additive) }
                    encoder.setDepthStencilState(depthRead)
                }
            }
            var draw = scene.drawConstants(item)
            var look = scene.lookConstants(item)
            encoder.setVertexBuffer(found.vertices, offset: 0, index: 0)
            encoder.setVertexBytes(&draw, length: draw.count * 4, index: 2)
            encoder.setFragmentBytes(&draw, length: draw.count * 4, index: 2)
            encoder.setVertexBytes(&look, length: look.count * 4, index: 4)
            encoder.setFragmentBytes(&look, length: look.count * 4, index: 4)
            encoder.drawIndexedPrimitives(type: .triangle, indexCount: item.indexCount, indexType: .uint32, indexBuffer: found.indices, indexBufferOffset: 0)
        }
    }

    func drawLooks(_ scene: Scene, _ encoder: MTLRenderCommandEncoder, _ space: inout [Float], width: Int, height: Int,
                   buffers: (Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)?) {
        let items = scene.drawn(.looks, width: width, height: height)
        guard !items.isEmpty else { return }
        encoder.setFragmentBytes(&space, length: space.count * 4, index: 3)
        draw(scene, encoder, items, buffers: buffers)
    }

    func drawBlended(_ scene: Scene, _ encoder: MTLRenderCommandEncoder, _ space: inout [Float], width: Int, height: Int,
                     buffers: (Mesh) -> (vertices: MTLBuffer, indices: MTLBuffer)?) {
        let items = scene.drawn(.blended, width: width, height: height)
        guard !items.isEmpty else { return }
        encoder.setFragmentBytes(&space, length: space.count * 4, index: 3)
        draw(scene, encoder, items, buffers: buffers)
    }

    private func prepare(width: Int, height: Int, count: Int) {
        guard size.width != width || size.height != height || levels.count != count else { return }
        size = (width, height)
        levels = (0..<count).compactMap { level in
            let extent = numen.render.bloomExtent(Int32(width), Int32(height), Int32(level))
            let description = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba16Float, width: Int(extent.width), height: Int(extent.height), mipmapped: false)
            description.usage = [.renderTarget, .shaderRead]
            description.storageMode = .private
            return device.makeTexture(descriptor: description)
        }
    }

    private func screenPass(_ commands: MTLCommandBuffer, into target: MTLTexture, load: Bool, _ body: (MTLRenderCommandEncoder) -> Void) {
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = target
        pass.colorAttachments[0].loadAction = load ? .load : .dontCare
        pass.colorAttachments[0].storeAction = .store
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        body(encoder)
        encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        encoder.endEncoding()
    }

    func finish(_ scene: Scene, _ commands: MTLCommandBuffer, hdr: MTLTexture, into target: MTLTexture, _ frame: inout [Float], _ space: inout [Float]) -> Bool {
        guard scene.space.enabled || scene.space.bloom.enabled, let tone, let first, let down, let up else { return false }
        let width = hdr.width, height = hdr.height
        let count = scene.space.bloom.enabled ? Int(numen.render.bloomLevels(scene.space.bloom, Int32(width), Int32(height))) : 0
        prepare(width: width, height: height, count: count)
        if count > 0 && levels.count == count {
            for level in 0..<count {
                let source = level == 0 ? hdr : levels[level - 1]
                let target = levels[level]
                var step: [Float] = [1 / Float(source.width), 1 / Float(source.height), 1 / Float(target.width), 1 / Float(target.height)]
                screenPass(commands, into: target, load: false) { encoder in
                    encoder.setRenderPipelineState(level == 0 ? first : down)
                    encoder.setFragmentBytes(&space, length: space.count * 4, index: 3)
                    encoder.setFragmentBytes(&step, length: 16, index: 5)
                    encoder.setFragmentTexture(source, index: 0)
                }
            }
            for level in stride(from: count - 2, through: 0, by: -1) {
                let source = levels[level + 1]
                let target = levels[level]
                var step: [Float] = [1 / Float(source.width), 1 / Float(source.height), 1 / Float(target.width), 1 / Float(target.height)]
                screenPass(commands, into: target, load: true) { encoder in
                    encoder.setRenderPipelineState(up)
                    encoder.setFragmentBytes(&step, length: 16, index: 5)
                    encoder.setFragmentTexture(source, index: 0)
                }
            }
        }
        screenPass(commands, into: target, load: false) { encoder in
            encoder.setRenderPipelineState(tone)
            encoder.setFragmentBytes(&frame, length: frame.count * 4, index: 1)
            encoder.setFragmentBytes(&space, length: space.count * 4, index: 3)
            encoder.setFragmentTexture(hdr, index: 0)
            encoder.setFragmentTexture(levels.first ?? hdr, index: 1)
        }
        return true
    }
}

final class OpenGLSpace {
    private var sky: GLuint = 0
    private var look: GLuint = 0
    private var glow: GLuint = 0
    private var first: GLuint = 0
    private var down: GLuint = 0
    private var up: GLuint = 0
    private var tone: GLuint = 0
    private var bake: GLuint = 0
    private var glowCube: GLuint = 0
    private var bakeFramebuffer: GLuint = 0
    private var bakedKey: [Float] = []
    private var spaceBuffer: GLuint = 0
    private var lookBuffer: GLuint = 0
    private var emptyArray: GLuint = 0
    private var levels: [(framebuffer: GLuint, texture: GLuint, width: Int, height: Int)] = []
    private var size = (width: 0, height: 0)
    private var ready = false

    init() {
        guard let sky = OpenGLGraphics.link(SpaceShading.glslScreenVertex, SpaceShading.glslSkyFragment),
              let look = OpenGLGraphics.link(SpaceShading.glslLookVertex, SpaceShading.glslLookFragment),
              let glow = OpenGLGraphics.link(SpaceShading.glslLookVertex, SpaceShading.glslGlowFragment),
              let first = OpenGLGraphics.link(SpaceShading.glslScreenVertex, SpaceShading.glslBloomFirstFragment),
              let down = OpenGLGraphics.link(SpaceShading.glslScreenVertex, SpaceShading.glslBloomDownFragment),
              let up = OpenGLGraphics.link(SpaceShading.glslScreenVertex, SpaceShading.glslBloomUpFragment),
              let tone = OpenGLGraphics.link(SpaceShading.glslScreenVertex, SpaceShading.glslToneFragment),
              let bake = OpenGLGraphics.link(SpaceShading.glslScreenVertex, SpaceShading.glslBakeFragment) else { return }
        (self.sky, self.look, self.glow, self.first, self.down, self.up, self.tone, self.bake) = (sky, look, glow, first, down, up, tone, bake)
        for program in [sky, look, glow, first, down, up, tone, bake] {
            for (name, binding) in [("FrameBlock", 0), ("DrawBlock", 1), ("SpaceBlock", 2), ("LookBlock", 3)] {
                let index = glGetUniformBlockIndex(program, name)
                if index != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(program, index, GLuint(binding)) }
            }
            glUseProgram(program)
            glUniform1i(glGetUniformLocation(program, "shadowMap"), 2)
            glUniform1i(glGetUniformLocation(program, "source"), 0)
            glUniform1i(glGetUniformLocation(program, "hdr"), 0)
            glUniform1i(glGetUniformLocation(program, "bloom"), 1)
            glUniform1i(glGetUniformLocation(program, "glowCube"), 3)
        }
        glUseProgram(0)
        glGenBuffers(1, &spaceBuffer)
        glGenBuffers(1, &lookBuffer)
        glGenVertexArrays(1, &emptyArray)
        ready = true
    }

    private func upload(_ values: [Float], to buffer: GLuint, binding: GLuint) {
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), buffer)
        values.withUnsafeBytes { glBufferData(GLenum(GL_UNIFORM_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STREAM_DRAW)) }
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), 0)
        glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), binding, buffer)
    }

    func bind(_ scene: Scene, width: Int, height: Int) {
        guard ready else { return }
        let space = scene.spaceConstants(width: width, height: height)
        upload(space, to: spaceBuffer, binding: 2)
        if scene.space.enabled { bakeSky(Array(space[0..<24])) }
    }

    private func bakeSky(_ key: [Float]) {
        if glowCube != 0 && key == bakedKey { return }
        let side = GLsizei(numen.render.kSkyBakeSize)
        if glowCube == 0 {
            glGenTextures(1, &glowCube)
            glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), glowCube)
            for face in 0..<6 {
                glTexImage2D(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + Int32(face)), 0, GL_RGBA16F, side, side, 0, GLenum(GL_RGBA), GLenum(GL_HALF_FLOAT), nil)
            }
            glTexParameteri(GLenum(GL_TEXTURE_CUBE_MAP), GLenum(GL_TEXTURE_MIN_FILTER), GL_LINEAR)
            glTexParameteri(GLenum(GL_TEXTURE_CUBE_MAP), GLenum(GL_TEXTURE_MAG_FILTER), GL_LINEAR)
            for axis in [GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R] {
                glTexParameteri(GLenum(GL_TEXTURE_CUBE_MAP), GLenum(axis), GL_CLAMP_TO_EDGE)
            }
            glEnable(GLenum(GL_TEXTURE_CUBE_MAP_SEAMLESS))
            glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), 0)
            glGenFramebuffers(1, &bakeFramebuffer)
        }
        var previous: GLint = 0
        glGetIntegerv(GLenum(GL_FRAMEBUFFER_BINDING), &previous)
        var viewport = [GLint](repeating: 0, count: 4)
        glGetIntegerv(GLenum(GL_VIEWPORT), &viewport)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), bakeFramebuffer)
        glViewport(0, 0, side, side)
        glDisable(GLenum(GL_DEPTH_TEST))
        glDisable(GLenum(GL_BLEND))
        glUseProgram(bake)
        let place = glGetUniformLocation(bake, "bakeFace")
        for face in 0..<6 {
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + Int32(face)), glowCube, 0)
            glUniform4f(place, Float(face), Float(side), 0, 0)
            screen(bake)
        }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), GLuint(previous))
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3])
        bakedKey = key
    }

    private func screen(_ program: GLuint) {
        glUseProgram(program)
        glBindVertexArray(emptyArray)
        glDrawArrays(GLenum(GL_TRIANGLES), 0, 3)
        glBindVertexArray(0)
    }

    func drawSky(_ scene: Scene) -> Bool {
        guard ready, scene.space.enabled, glowCube != 0 else { return false }
        glActiveTexture(GLenum(GL_TEXTURE3))
        glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), glowCube)
        glActiveTexture(GLenum(GL_TEXTURE0))
        screen(sky)
        return true
    }

    private func draw(_ scene: Scene, _ items: [Mesh], drawOne: (Mesh) -> Void) {
        var current: numen.render.Blend?
        for item in items {
            let blend = numen.render.blendOf(item.material.look.kind)
            if blend != current {
                current = blend
                switch blend {
                case .Opaque:
                    glDisable(GLenum(GL_BLEND))
                    glDepthMask(GLboolean(GL_TRUE))
                    glUseProgram(look)
                case .Alpha:
                    glEnable(GLenum(GL_BLEND))
                    glBlendFuncSeparate(GLenum(GL_ONE), GLenum(GL_ONE_MINUS_SRC_ALPHA), GLenum(GL_ZERO), GLenum(GL_ONE))
                    glDepthMask(GLboolean(GL_FALSE))
                    glUseProgram(glow)
                default:
                    glEnable(GLenum(GL_BLEND))
                    glBlendFuncSeparate(GLenum(GL_ONE), GLenum(GL_ONE), GLenum(GL_ZERO), GLenum(GL_ONE))
                    glDepthMask(GLboolean(GL_FALSE))
                    glUseProgram(glow)
                }
            }
            upload(scene.lookConstants(item), to: lookBuffer, binding: 3)
            drawOne(item)
        }
        glDisable(GLenum(GL_BLEND))
        glDepthMask(GLboolean(GL_TRUE))
    }

    func drawLooks(_ scene: Scene, width: Int, height: Int, drawOne: (Mesh) -> Void) {
        guard ready else { return }
        draw(scene, scene.drawn(.looks, width: width, height: height), drawOne: drawOne)
    }

    func drawBlended(_ scene: Scene, width: Int, height: Int, drawOne: (Mesh) -> Void) {
        guard ready else { return }
        draw(scene, scene.drawn(.blended, width: width, height: height), drawOne: drawOne)
    }

    private func prepare(width: Int, height: Int, count: Int) {
        guard size.width != width || size.height != height || levels.count != count else { return }
        size = (width, height)
        for var level in levels {
            glDeleteFramebuffers(1, &level.framebuffer)
            glDeleteTextures(1, &level.texture)
        }
        levels = (0..<count).map { level in
            let extent = numen.render.bloomExtent(Int32(width), Int32(height), Int32(level))
            var framebuffer: GLuint = 0, texture: GLuint = 0
            glGenFramebuffers(1, &framebuffer)
            glBindFramebuffer(GLenum(GL_FRAMEBUFFER), framebuffer)
            glGenTextures(1, &texture)
            glBindTexture(GLenum(GL_TEXTURE_2D), texture)
            glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA16F, GLsizei(extent.width), GLsizei(extent.height), 0, GLenum(GL_RGBA), GLenum(GL_HALF_FLOAT), nil)
            glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_LINEAR)
            glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_LINEAR)
            glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_CLAMP_TO_EDGE)
            glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_CLAMP_TO_EDGE)
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), texture, 0)
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
            return (framebuffer, texture, Int(extent.width), Int(extent.height))
        }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
    }

    private func setStep(_ program: GLuint, source: (Int, Int), target: (Int, Int)) {
        glUseProgram(program)
        glUniform4f(glGetUniformLocation(program, "step"), 1 / Float(source.0), 1 / Float(source.1), 1 / Float(target.0), 1 / Float(target.1))
    }

    func finish(_ scene: Scene, hdr: GLuint, width: Int, height: Int, output: GLuint = 0) -> Bool {
        guard ready, scene.space.enabled || scene.space.bloom.enabled else { return false }
        let count = scene.space.bloom.enabled ? Int(numen.render.bloomLevels(scene.space.bloom, Int32(width), Int32(height))) : 0
        prepare(width: width, height: height, count: count)
        glDisable(GLenum(GL_DEPTH_TEST))
        glDisable(GLenum(GL_BLEND))
        glActiveTexture(GLenum(GL_TEXTURE0))
        if count > 0 {
            for level in 0..<count {
                let target = levels[level]
                let source = level == 0 ? (hdr, width, height) : (levels[level - 1].texture, levels[level - 1].width, levels[level - 1].height)
                glBindFramebuffer(GLenum(GL_FRAMEBUFFER), target.framebuffer)
                glViewport(0, 0, GLsizei(target.width), GLsizei(target.height))
                glBindTexture(GLenum(GL_TEXTURE_2D), source.0)
                setStep(level == 0 ? first : down, source: (source.1, source.2), target: (target.width, target.height))
                screen(level == 0 ? first : down)
            }
            glEnable(GLenum(GL_BLEND))
            glBlendFuncSeparate(GLenum(GL_ONE), GLenum(GL_ONE), GLenum(GL_ZERO), GLenum(GL_ONE))
            for level in stride(from: count - 2, through: 0, by: -1) {
                let target = levels[level], source = levels[level + 1]
                glBindFramebuffer(GLenum(GL_FRAMEBUFFER), target.framebuffer)
                glViewport(0, 0, GLsizei(target.width), GLsizei(target.height))
                glBindTexture(GLenum(GL_TEXTURE_2D), source.texture)
                setStep(up, source: (source.width, source.height), target: (target.width, target.height))
                screen(up)
            }
            glDisable(GLenum(GL_BLEND))
        }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), output)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        glActiveTexture(GLenum(GL_TEXTURE1))
        glBindTexture(GLenum(GL_TEXTURE_2D), levels.first?.texture ?? hdr)
        glActiveTexture(GLenum(GL_TEXTURE0))
        glBindTexture(GLenum(GL_TEXTURE_2D), hdr)
        screen(tone)
        glActiveTexture(GLenum(GL_TEXTURE1))
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glActiveTexture(GLenum(GL_TEXTURE0))
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        return true
    }
}
