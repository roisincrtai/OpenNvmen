import AppKit
import Metal
import NumenRender
import OpenGL.GL3

enum CanvasShading {
    static let metal = """
    #include <metal_stdlib>
    using namespace metal;

    struct SpriteVertex {
        packed_float2 point;
        packed_float2 uv;
        packed_float4 colour;
    };

    struct Placed {
        float4 clip [[position]];
        float2 uv;
        float4 colour;
    };

    struct LayerView {
        float4 row0;
        float4 row1;
    };

    vertex Placed sprite_vertex(uint id [[vertex_id]], const device SpriteVertex *vertices [[buffer(0)]], constant LayerView &view [[buffer(1)]]) {
        SpriteVertex v = vertices[id];
        float2 p = float2(v.point);
        Placed out;
        out.clip = float4(dot(view.row0.xy, p) + view.row0.z, dot(view.row1.xy, p) + view.row1.z, 0.0, 1.0);
        out.uv = float2(v.uv);
        out.colour = float4(v.colour);
        return out;
    }

    fragment float4 sprite_fragment(Placed in [[stage_in]], texture2d<float> image [[texture(0)]], sampler smooth [[sampler(0)]]) {
        return image.sample(smooth, in.uv) * in.colour;
    }
    """

    static let glslVertex = """
    #version 410 core
    layout(location = 0) in vec2 point;
    layout(location = 1) in vec2 uv;
    layout(location = 2) in vec4 colour;
    uniform vec4 row0;
    uniform vec4 row1;
    out vec2 vUV;
    out vec4 vColour;
    void main() {
        gl_Position = vec4(dot(row0.xy, point) + row0.z, dot(row1.xy, point) + row1.z, 0.0, 1.0);
        vUV = uv;
        vColour = colour;
    }
    """

    static let glslFragment = """
    #version 410 core
    in vec2 vUV;
    in vec4 vColour;
    uniform sampler2D image;
    out vec4 result;
    void main() {
        result = texture(image, vUV) * vColour;
    }
    """

    static let ring = 3

    static func capacity(for bytes: Int, current: Int) -> Int {
        var size = max(current, 1 << 18)
        while size < bytes { size *= 2 }
        return size
    }
}

final class MetalCanvas {
    private let device: MTLDevice
    private var alpha: MTLRenderPipelineState?
    private var additive: MTLRenderPipelineState?
    private var smooth: MTLSamplerState?
    private var sharp: MTLSamplerState?
    private var textures: [ObjectIdentifier: (texture: MTLTexture, version: Int)] = [:]
    private var ring: [MTLBuffer?] = Array(repeating: nil, count: CanvasShading.ring)
    private var slot = 0

    init(device: MTLDevice) {
        self.device = device
        guard let library = try? device.makeLibrary(source: CanvasShading.metal, options: nil) else { return }
        func make(_ additiveBlend: Bool) -> MTLRenderPipelineState? {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = library.makeFunction(name: "sprite_vertex")
            d.fragmentFunction = library.makeFunction(name: "sprite_fragment")
            guard let c = d.colorAttachments[0] else { return nil }
            c.pixelFormat = .bgra8Unorm
            c.isBlendingEnabled = true
            c.rgbBlendOperation = .add
            c.alphaBlendOperation = .add
            c.sourceRGBBlendFactor = .one
            c.sourceAlphaBlendFactor = .one
            c.destinationRGBBlendFactor = additiveBlend ? .one : .oneMinusSourceAlpha
            c.destinationAlphaBlendFactor = additiveBlend ? .one : .oneMinusSourceAlpha
            return try? device.makeRenderPipelineState(descriptor: d)
        }
        alpha = make(false)
        additive = make(true)
        for linear in [true, false] {
            let s = MTLSamplerDescriptor()
            s.minFilter = linear ? .linear : .nearest
            s.magFilter = linear ? .linear : .nearest
            s.sAddressMode = .clampToEdge
            s.tAddressMode = .clampToEdge
            if linear { smooth = device.makeSamplerState(descriptor: s) } else { sharp = device.makeSamplerState(descriptor: s) }
        }
    }

    private func texture(_ source: CanvasTexture) -> MTLTexture? {
        let key = ObjectIdentifier(source)
        if let found = textures[key], found.version == source.version { return found.texture }
        var target = textures[key]?.texture
        if target == nil || target?.width != source.width || target?.height != source.height {
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: source.width, height: source.height, mipmapped: false)
            d.usage = [.shaderRead]
            target = device.makeTexture(descriptor: d)
        }
        guard let t = target else { return nil }
        source.bytes.withUnsafeBytes {
            t.replace(region: MTLRegionMake2D(0, 0, source.width, source.height), mipmapLevel: 0, withBytes: $0.baseAddress!, bytesPerRow: source.width * 4)
        }
        textures[key] = (t, source.version)
        return t
    }

    private func vertices(_ bytes: Int) -> MTLBuffer? {
        slot = (slot + 1) % ring.count
        if let found = ring[slot], found.length >= bytes { return found }
        let size = CanvasShading.capacity(for: bytes, current: ring[slot]?.length ?? 0)
        ring[slot] = device.makeBuffer(length: size, options: .storageModeShared)
        return ring[slot]
    }

    func encode(_ canvas: Canvas, into target: MTLTexture, on commands: MTLCommandBuffer) {
        canvas.prepare(width: target.width, height: target.height)
        let pass = MTLRenderPassDescriptor()
        pass.colorAttachments[0].texture = target
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColor(red: Double(canvas.clear.0), green: Double(canvas.clear.1), blue: Double(canvas.clear.2), alpha: 1)
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        defer { encoder.endEncoding() }
        guard let alpha, let additive else { return }
        let layers = canvas.layers.filter { $0.visible && $0.floats > 0 && $0.texture < canvas.textures.count }
        let total = layers.reduce(0) { $0 + $1.floats } * 4
        guard total > 0, let buffer = vertices(total) else { return }
        let base = buffer.contents().assumingMemoryBound(to: Float.self)
        var offset = 0
        for layer in layers {
            let count = layer.floats
            defer { offset += count }
            guard let image = texture(canvas.textures[layer.texture]) else { continue }
            numen.render.copySprites(layer.batch, base + offset)
            encoder.setRenderPipelineState(layer.blend == .additive ? additive : alpha)
            encoder.setVertexBuffer(buffer, offset: offset * 4, index: 0)
            var view: (Float, Float, Float, Float, Float, Float, Float, Float) =
                (layer.transform[0], layer.transform[1], layer.transform[2], 0, layer.transform[3], layer.transform[4], layer.transform[5], 0)
            encoder.setVertexBytes(&view, length: 32, index: 1)
            encoder.setFragmentTexture(image, index: 0)
            encoder.setFragmentSamplerState(canvas.textures[layer.texture].smooth ? smooth : sharp, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: count / Int(numen.render.kSpriteFloats))
        }
    }
}

final class OpenGLCanvas {
    private var program: GLuint = 0
    private var arrays: [GLuint] = Array(repeating: 0, count: CanvasShading.ring)
    private var buffers: [GLuint] = Array(repeating: 0, count: CanvasShading.ring)
    private var sizes: [Int] = Array(repeating: 0, count: CanvasShading.ring)
    private var slot = 0
    private var staging: [Float] = []
    private var row0: GLint = 0
    private var row1: GLint = 0
    private var textures: [ObjectIdentifier: (name: GLuint, version: Int, width: Int, height: Int)] = [:]

    init() {
        guard let program = OpenGLGraphics.link(CanvasShading.glslVertex, CanvasShading.glslFragment) else { return }
        self.program = program
        row0 = glGetUniformLocation(program, "row0")
        row1 = glGetUniformLocation(program, "row1")
        glUseProgram(program)
        glUniform1i(glGetUniformLocation(program, "image"), 0)
        glUseProgram(0)
        glGenVertexArrays(GLsizei(arrays.count), &arrays)
        glGenBuffers(GLsizei(buffers.count), &buffers)
        let stride = GLsizei(Int(numen.render.kSpriteFloats) * 4)
        for i in 0..<arrays.count {
            glBindVertexArray(arrays[i])
            glBindBuffer(GLenum(GL_ARRAY_BUFFER), buffers[i])
            for (location, count, offset) in [(GLuint(0), GLint(2), 0), (1, 2, 2), (2, 4, 4)] {
                glEnableVertexAttribArray(location)
                glVertexAttribPointer(location, count, GLenum(GL_FLOAT), GLboolean(GL_FALSE), stride, UnsafeRawPointer(bitPattern: offset * 4))
            }
        }
        glBindVertexArray(0)
    }

    private func texture(_ source: CanvasTexture) -> GLuint {
        let key = ObjectIdentifier(source)
        if let found = textures[key], found.version == source.version { return found.name }
        var name = textures[key]?.name ?? 0
        let fresh = name == 0 || textures[key]?.width != source.width || textures[key]?.height != source.height
        if name == 0 { glGenTextures(1, &name) }
        glBindTexture(GLenum(GL_TEXTURE_2D), name)
        let filter = source.smooth ? GL_LINEAR : GL_NEAREST
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), filter)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), filter)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_CLAMP_TO_EDGE)
        glPixelStorei(GLenum(GL_UNPACK_ALIGNMENT), 1)
        source.bytes.withUnsafeBytes {
            if fresh {
                glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA8, GLsizei(source.width), GLsizei(source.height), 0, GLenum(GL_RGBA),
                             GLenum(GL_UNSIGNED_BYTE), $0.baseAddress)
            } else {
                glTexSubImage2D(GLenum(GL_TEXTURE_2D), 0, 0, 0, GLsizei(source.width), GLsizei(source.height), GLenum(GL_RGBA),
                                GLenum(GL_UNSIGNED_BYTE), $0.baseAddress)
            }
        }
        textures[key] = (name, source.version, source.width, source.height)
        return name
    }

    func render(_ canvas: Canvas, width: Int, height: Int) {
        canvas.prepare(width: width, height: height)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        glDisable(GLenum(GL_DEPTH_TEST))
        glDisable(GLenum(GL_CULL_FACE))
        glClearColor(canvas.clear.0, canvas.clear.1, canvas.clear.2, 1)
        glClear(GLbitfield(GL_COLOR_BUFFER_BIT))
        guard program != 0 else { return }
        let layers = canvas.layers.filter { $0.visible && $0.floats > 0 && $0.texture < canvas.textures.count }
        let total = layers.reduce(0) { $0 + $1.floats }
        guard total > 0 else { return }
        slot = (slot + 1) % buffers.count
        let largest = layers.reduce(0) { max($0, $1.floats) }
        if staging.count < largest { staging = [Float](repeating: 0, count: CanvasShading.capacity(for: largest, current: staging.count)) }
        glUseProgram(program)
        glBindVertexArray(arrays[slot])
        glBindBuffer(GLenum(GL_ARRAY_BUFFER), buffers[slot])
        if sizes[slot] < total * 4 {
            sizes[slot] = CanvasShading.capacity(for: total * 4, current: sizes[slot])
            glBufferData(GLenum(GL_ARRAY_BUFFER), sizes[slot], nil, GLenum(GL_DYNAMIC_DRAW))
        }
        glEnable(GLenum(GL_BLEND))
        glBlendEquation(GLenum(GL_FUNC_ADD))
        glActiveTexture(GLenum(GL_TEXTURE0))
        let floatsPerVertex = Int(numen.render.kSpriteFloats)
        var first = 0
        for layer in layers {
            let count = layer.floats
            defer { first += count }
            staging.withUnsafeMutableBufferPointer { numen.render.copySprites(layer.batch, $0.baseAddress!) }
            glBufferSubData(GLenum(GL_ARRAY_BUFFER), first * 4, count * 4, staging)
            glBindTexture(GLenum(GL_TEXTURE_2D), texture(canvas.textures[layer.texture]))
            glBlendFunc(GLenum(GL_ONE), GLenum(layer.blend == .additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA))
            let t = layer.transform
            glUniform4f(row0, t[0], t[1], t[2], 0)
            glUniform4f(row1, t[3], t[4], t[5], 0)
            glDrawArrays(GLenum(GL_TRIANGLES), GLint(first / floatsPerVertex), GLsizei(count / floatsPerVertex))
        }
        glDisable(GLenum(GL_BLEND))
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glBindVertexArray(0)
        glUseProgram(0)
    }
}
