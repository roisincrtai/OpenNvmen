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

    struct LitPlaced {
        float4 clip [[position]];
        float2 uv;
        float4 colour;
        float2 point;
    };

    struct CanvasLit {
        float4 ambient;
        float4 info;
        float4 area;
        float4 lights[48];
    };

    vertex LitPlaced lit_vertex(uint id [[vertex_id]], const device SpriteVertex *vertices [[buffer(0)]], constant LayerView &view [[buffer(1)]]) {
        SpriteVertex v = vertices[id];
        float2 p = float2(v.point);
        LitPlaced out;
        out.clip = float4(dot(view.row0.xy, p) + view.row0.z, dot(view.row1.xy, p) + view.row1.z, 0.0, 1.0);
        out.uv = float2(v.uv);
        out.colour = float4(v.colour);
        out.point = p;
        return out;
    }

    float solid(texture2d<float> mask, sampler soft, float4 area, float2 p) {
        float2 q = (p - area.xy) / area.zw;
        if (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0) return 0.0;
        return mask.sample(soft, q).a;
    }

    float unshadowed(texture2d<float> mask, sampler soft, float4 area, float2 from, float2 to, float size) {
        float2 delta = to - from;
        float span = length(delta);
        if (span < 0.0001) return 1.0;
        float2 side = float2(-delta.y, delta.x) / span;
        bool outside = solid(mask, soft, area, from) < 0.5;
        float keep = 1.0;
        for (int s = 1; s <= 16; ++s) {
            float t = (float(s) - 0.5) / 16.0;
            float2 p = from + delta * t;
            float spread = size * t;
            float hit = (solid(mask, soft, area, p - side * spread) + solid(mask, soft, area, p) + solid(mask, soft, area, p + side * spread)) / 3.0;
            if (!outside) {
                outside = hit < 0.5;
                continue;
            }
            keep *= 1.0 - clamp(hit, 0.0, 1.0);
            if (keep < 0.01) return 0.0;
        }
        return keep;
    }

    fragment float4 lit_fragment(LitPlaced in [[stage_in]], texture2d<float> image [[texture(0)]], texture2d<float> normals [[texture(1)]],
                                 texture2d<float> mask [[texture(2)]], sampler smooth [[sampler(0)]], sampler soft [[sampler(1)]],
                                 constant CanvasLit &lit [[buffer(0)]]) {
        float4 c = image.sample(smooth, in.uv) * in.colour;
        if (c.a <= 0.0) return c;
        float3 n = float3(0.0, 0.0, 1.0);
        if (lit.info.y > 0.5) {
            float4 e = normals.sample(smooth, in.uv);
            if (e.a > 0.0) n = normalize(e.rgb / e.a * 2.0 - 1.0);
        }
        float3 light = lit.ambient.rgb;
        int count = int(lit.info.x);
        for (int i = 0; i < count; ++i) {
            float4 a = lit.lights[i * 2];
            float4 b = lit.lights[i * 2 + 1];
            float2 toward = a.xy - in.point;
            float d2 = dot(toward, toward);
            if (d2 >= a.w * a.w) continue;
            float q = 1.0 - d2 / (a.w * a.w);
            float lambert = max(dot(n, normalize(float3(toward, a.z))), 0.0);
            if (lambert <= 0.0) continue;
            float shade = lit.info.z > 0.5 ? unshadowed(mask, soft, lit.area, in.point, a.xy, b.w) : 1.0;
            light += b.rgb * (q * q * lambert * shade);
        }
        return float4(c.rgb * light, c.a);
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

    static let glslLitVertex = """
    #version 410 core
    layout(location = 0) in vec2 point;
    layout(location = 1) in vec2 uv;
    layout(location = 2) in vec4 colour;
    uniform vec4 row0;
    uniform vec4 row1;
    out vec2 vUV;
    out vec4 vColour;
    out vec2 vPoint;
    void main() {
        gl_Position = vec4(dot(row0.xy, point) + row0.z, dot(row1.xy, point) + row1.z, 0.0, 1.0);
        vUV = uv;
        vColour = colour;
        vPoint = point;
    }
    """

    static let glslLitFragment = """
    #version 410 core
    in vec2 vUV;
    in vec4 vColour;
    in vec2 vPoint;
    uniform sampler2D image;
    uniform sampler2D normals;
    uniform sampler2D mask;
    uniform vec4 ambient;
    uniform vec4 info;
    uniform vec4 area;
    uniform vec4 lights[48];
    out vec4 result;

    float solid(vec2 p) {
        vec2 q = (p - area.xy) / area.zw;
        if (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0) return 0.0;
        return texture(mask, q).a;
    }

    float unshadowed(vec2 from, vec2 to, float size) {
        vec2 delta = to - from;
        float span = length(delta);
        if (span < 0.0001) return 1.0;
        vec2 side = vec2(-delta.y, delta.x) / span;
        bool outside = solid(from) < 0.5;
        float keep = 1.0;
        for (int s = 1; s <= 16; ++s) {
            float t = (float(s) - 0.5) / 16.0;
            vec2 p = from + delta * t;
            float spread = size * t;
            float hit = (solid(p - side * spread) + solid(p) + solid(p + side * spread)) / 3.0;
            if (!outside) {
                outside = hit < 0.5;
                continue;
            }
            keep *= 1.0 - clamp(hit, 0.0, 1.0);
            if (keep < 0.01) return 0.0;
        }
        return keep;
    }

    void main() {
        vec4 c = texture(image, vUV) * vColour;
        if (c.a <= 0.0) {
            result = c;
            return;
        }
        vec3 n = vec3(0.0, 0.0, 1.0);
        if (info.y > 0.5) {
            vec4 e = texture(normals, vUV);
            if (e.a > 0.0) n = normalize(e.rgb / e.a * 2.0 - 1.0);
        }
        vec3 light = ambient.rgb;
        int count = int(info.x);
        for (int i = 0; i < count; ++i) {
            vec4 a = lights[i * 2];
            vec4 b = lights[i * 2 + 1];
            vec2 toward = a.xy - vPoint;
            float d2 = dot(toward, toward);
            if (d2 >= a.w * a.w) continue;
            float q = 1.0 - d2 / (a.w * a.w);
            float lambert = max(dot(n, normalize(vec3(toward, a.z))), 0.0);
            if (lambert <= 0.0) continue;
            float shade = info.z > 0.5 ? unshadowed(vPoint, a.xy, b.w) : 1.0;
            light += b.rgb * (q * q * lambert * shade);
        }
        result = vec4(c.rgb * light, c.a);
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
    private var litAlpha: MTLRenderPipelineState?
    private var litAdditive: MTLRenderPipelineState?
    private var smooth: MTLSamplerState?
    private var sharp: MTLSamplerState?
    private var textures: [ObjectIdentifier: (texture: MTLTexture, version: Int)] = [:]
    private var ring: [MTLBuffer?] = Array(repeating: nil, count: CanvasShading.ring)
    private var slot = 0

    init(device: MTLDevice) {
        self.device = device
        guard let library = try? device.makeLibrary(source: CanvasShading.metal, options: nil) else { return }
        func make(_ additiveBlend: Bool, lit: Bool = false) -> MTLRenderPipelineState? {
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = library.makeFunction(name: lit ? "lit_vertex" : "sprite_vertex")
            d.fragmentFunction = library.makeFunction(name: lit ? "lit_fragment" : "sprite_fragment")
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
        litAlpha = make(false, lit: true)
        litAdditive = make(true, lit: true)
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
            let lit = layer.lit ? (layer.blend == .additive ? litAdditive : litAlpha) : nil
            encoder.setRenderPipelineState(lit ?? (layer.blend == .additive ? additive : alpha))
            if lit != nil {
                var lighting = layer.lighting(textures: canvas.textures.count)
                encoder.setFragmentBytes(&lighting, length: lighting.count * 4, index: 0)
                let normals = layer.normals.flatMap { $0 >= 0 && $0 < canvas.textures.count ? texture(canvas.textures[$0]) : nil } ?? image
                let mask = layer.shadows.flatMap { $0.mask >= 0 && $0.mask < canvas.textures.count ? texture(canvas.textures[$0.mask]) : nil } ?? image
                encoder.setFragmentTexture(normals, index: 1)
                encoder.setFragmentTexture(mask, index: 2)
                encoder.setFragmentSamplerState(smooth, index: 1)
            }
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
    private var lit: GLuint = 0
    private var litRow0: GLint = 0
    private var litRow1: GLint = 0
    private var litAmbient: GLint = 0
    private var litInfo: GLint = 0
    private var litArea: GLint = 0
    private var litLights: GLint = 0
    private var textures: [ObjectIdentifier: (name: GLuint, version: Int, width: Int, height: Int)] = [:]

    init() {
        guard let program = OpenGLGraphics.link(CanvasShading.glslVertex, CanvasShading.glslFragment) else { return }
        self.program = program
        row0 = glGetUniformLocation(program, "row0")
        row1 = glGetUniformLocation(program, "row1")
        glUseProgram(program)
        glUniform1i(glGetUniformLocation(program, "image"), 0)
        if let lit = OpenGLGraphics.link(CanvasShading.glslLitVertex, CanvasShading.glslLitFragment) {
            self.lit = lit
            litRow0 = glGetUniformLocation(lit, "row0")
            litRow1 = glGetUniformLocation(lit, "row1")
            litAmbient = glGetUniformLocation(lit, "ambient")
            litInfo = glGetUniformLocation(lit, "info")
            litArea = glGetUniformLocation(lit, "area")
            litLights = glGetUniformLocation(lit, "lights")
            glUseProgram(lit)
            glUniform1i(glGetUniformLocation(lit, "image"), 0)
            glUniform1i(glGetUniformLocation(lit, "normals"), 1)
            glUniform1i(glGetUniformLocation(lit, "mask"), 2)
        }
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
            let image = texture(canvas.textures[layer.texture])
            let normals = layer.normals.flatMap { $0 >= 0 && $0 < canvas.textures.count ? texture(canvas.textures[$0]) : nil } ?? image
            let mask = layer.shadows.flatMap { $0.mask >= 0 && $0.mask < canvas.textures.count ? texture(canvas.textures[$0.mask]) : nil } ?? image
            glBindTexture(GLenum(GL_TEXTURE_2D), image)
            glBlendFunc(GLenum(GL_ONE), GLenum(layer.blend == .additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA))
            let t = layer.transform
            if layer.lit && lit != 0 {
                glUseProgram(lit)
                let lighting = layer.lighting(textures: canvas.textures.count)
                glUniform4f(litRow0, t[0], t[1], t[2], 0)
                glUniform4f(litRow1, t[3], t[4], t[5], 0)
                glUniform4f(litAmbient, lighting[0], lighting[1], lighting[2], lighting[3])
                glUniform4f(litInfo, lighting[4], lighting[5], lighting[6], lighting[7])
                glUniform4f(litArea, lighting[8], lighting[9], lighting[10], lighting[11])
                Array(lighting[12...]).withUnsafeBufferPointer { glUniform4fv(litLights, GLsizei(CanvasLayer.maximumLights * 2), $0.baseAddress) }
                glActiveTexture(GLenum(GL_TEXTURE1))
                glBindTexture(GLenum(GL_TEXTURE_2D), normals)
                glActiveTexture(GLenum(GL_TEXTURE2))
                glBindTexture(GLenum(GL_TEXTURE_2D), mask)
                glActiveTexture(GLenum(GL_TEXTURE0))
            } else {
                glUseProgram(program)
                glUniform4f(row0, t[0], t[1], t[2], 0)
                glUniform4f(row1, t[3], t[4], t[5], 0)
            }
            glDrawArrays(GLenum(GL_TRIANGLES), GLint(first / floatsPerVertex), GLsizei(count / floatsPerVertex))
        }
        glDisable(GLenum(GL_BLEND))
        for unit in [GL_TEXTURE2, GL_TEXTURE1, GL_TEXTURE0] {
            glActiveTexture(GLenum(unit))
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        }
        glBindVertexArray(0)
        glUseProgram(0)
    }
}
