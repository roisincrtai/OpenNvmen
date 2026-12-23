import Foundation
import OpenGL.GL3

struct OpenGLFeatureBytes: FeatureBytes {
    let buffer: GLuint
    let offset: Int
    let size: Int
}

final class OpenGLFeatureState: FeatureState {
    var buffers: [GLuint] = [0, 0]
    var textures: [GLuint] = [0, 0]
    var current = 0
    let items: Int
    let floatsPerItem: Int

    init(items: Int, floatsPerItem: Int, initial: ((UnsafeMutablePointer<Float>) -> Void)?) {
        self.items = items
        self.floatsPerItem = floatsPerItem
        let count = max(items * floatsPerItem, 4)
        var values = [Float](repeating: 0, count: count)
        values.withUnsafeMutableBufferPointer { initial?($0.baseAddress!) }
        glGenBuffers(2, &buffers)
        glGenTextures(2, &textures)
        for i in 0..<2 {
            glBindBuffer(GLenum(GL_TEXTURE_BUFFER), buffers[i])
            values.withUnsafeBytes { glBufferData(GLenum(GL_TEXTURE_BUFFER), $0.count, $0.baseAddress, GLenum(GL_DYNAMIC_COPY)) }
            glBindTexture(GLenum(GL_TEXTURE_BUFFER), textures[i])
            glTexBuffer(GLenum(GL_TEXTURE_BUFFER), GLenum(GL_RGBA32F), buffers[i])
        }
        glBindTexture(GLenum(GL_TEXTURE_BUFFER), 0)
        glBindBuffer(GLenum(GL_TEXTURE_BUFFER), 0)
    }

    deinit {
        glDeleteTextures(2, &textures)
        glDeleteBuffers(2, &buffers)
    }
}

final class OpenGLFeatures {
    private var programs: [String: GLuint] = [:]
    private var failed: Set<String> = []
    private var states: [String: OpenGLFeatureState] = [:]
    private var arena: GLuint = 0
    private var staging: [UInt8] = []
    private var alignment = 256
    private var feedback: GLuint = 0
    private(set) var emptyArray: GLuint = 0
    private(set) var depthCopy: GLuint = 0
    private var depthFramebuffer: GLuint = 0
    private(set) var colourCopy: GLuint = 0
    private var colourFramebuffer: GLuint = 0
    private var size = (width: 0, height: 0)

    init() {
        glGenVertexArrays(1, &emptyArray)
        glGenBuffers(1, &arena)
        glGenTransformFeedbacks(1, &feedback)
        var found: GLint = 256
        glGetIntegerv(GLenum(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT), &found)
        alignment = max(Int(found), 16)
    }

    func beginFrame() {
        staging.removeAll(keepingCapacity: true)
    }

    func bytes(_ count: Int, _ fill: (UnsafeMutableRawPointer) -> Void) -> OpenGLFeatureBytes {
        let offset = (staging.count + alignment - 1) / alignment * alignment
        let size = max((count + 15) / 16 * 16, 16)
        staging.append(contentsOf: repeatElement(0, count: offset + size - staging.count))
        staging.withUnsafeMutableBytes { fill($0.baseAddress!.advanced(by: offset)) }
        return OpenGLFeatureBytes(buffer: arena, offset: offset, size: size)
    }

    func upload() {
        guard !staging.isEmpty else { return }
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), arena)
        staging.withUnsafeBytes { glBufferData(GLenum(GL_UNIFORM_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STREAM_DRAW)) }
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), 0)
    }

    func state(_ name: String, floatsPerItem: Int, items: Int, initial: ((UnsafeMutablePointer<Float>) -> Void)?) -> OpenGLFeatureState {
        if let found = states[name], found.items == items, found.floatsPerItem == floatsPerItem { return found }
        let made = OpenGLFeatureState(items: items, floatsPerItem: floatsPerItem, initial: initial)
        states[name] = made
        return made
    }

    private func bindLayout(_ program: GLuint) {
        let frame = glGetUniformBlockIndex(program, "FrameBlock")
        if frame != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(program, frame, 0) }
        for i in 0..<4 {
            let block = glGetUniformBlockIndex(program, "FeatureBlock\(i)")
            if block != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(program, block, GLuint(6 + i)) }
        }
        glUseProgram(program)
        let samplers: [(String, GLint)] = [("shadowMap", 2), ("featureDepth", 5), ("featureColour", 6)] + (0..<4).map { ("state\($0)", GLint(8 + $0)) }
        for (name, unit) in samplers {
            let location = glGetUniformLocation(program, name)
            if location >= 0 { glUniform1i(location, unit) }
        }
        glUseProgram(0)
    }

    func render(_ d: FeatureDescription) -> GLuint? {
        let key = "\(d.vertex)|\(d.fragment)|\(d.owner.hashValue)"
        if let found = programs[key] { return found }
        guard !failed.contains(key) else { return nil }
        let vertex = Shading.glslFeature("VERTEX_STAGE", d.source, main: "void main() { \(d.vertex)(); }")
        let fragment = Shading.glslFeature("FRAGMENT_STAGE", d.source, main: "void main() { \(d.fragment)(); }")
        guard let program = OpenGLGraphics.link(vertex, fragment) else {
            FileHandle.standardError.write("feature program \(d.vertex) \(d.fragment) did not link\n".data(using: .utf8)!)
            failed.insert(key)
            return nil
        }
        bindLayout(program)
        programs[key] = program
        return program
    }

    func step(_ source: String, owner: ObjectIdentifier, function: String, vectors: Int) -> GLuint? {
        let key = "step|\(function)|\(vectors)|\(owner.hashValue)"
        if let found = programs[key] { return found }
        guard !failed.contains(key) else { return nil }
        let inputs = (0..<vectors).map { "texelFetch(state0, gl_VertexID * \(vectors) + \($0))" }.joined(separator: ", ")
        let outputs = (0..<vectors).map { "fxStep\($0)" }.joined(separator: ", ")
        let declared = (0..<vectors).map { "out vec4 fxStep\($0);" }.joined(separator: "\n")
        let main = "\(declared)\nvoid main() { \(function)(gl_VertexID, \(inputs), \(outputs)); gl_Position = vec4(0.0, 0.0, 0.0, 1.0); }"
        let vertex = Shading.glslFeature("STEP_STAGE", source, main: main)
        let fragment = "#version 410 core\nout vec4 result;\nvoid main() { result = vec4(0.0); }"
        guard let vertexShader = OpenGLGraphics.compile(GLenum(GL_VERTEX_SHADER), vertex),
              let fragmentShader = OpenGLGraphics.compile(GLenum(GL_FRAGMENT_SHADER), fragment) else {
            failed.insert(key)
            return nil
        }
        let program = glCreateProgram()
        glAttachShader(program, vertexShader)
        glAttachShader(program, fragmentShader)
        let names = (0..<vectors).map { strdup("fxStep\($0)") }
        var pointers: [UnsafePointer<GLchar>?] = names.map { UnsafePointer($0) }
        glTransformFeedbackVaryings(program, GLsizei(vectors), &pointers, GLenum(GL_INTERLEAVED_ATTRIBS))
        names.forEach { free($0) }
        glLinkProgram(program)
        glDeleteShader(vertexShader)
        glDeleteShader(fragmentShader)
        var linked: GLint = 0
        glGetProgramiv(program, GLenum(GL_LINK_STATUS), &linked)
        guard linked != 0 else {
            var log = [GLchar](repeating: 0, count: 4096)
            glGetProgramInfoLog(program, 4096, nil, &log)
            FileHandle.standardError.write("feature step \(function): \(String(cString: log))\n".data(using: .utf8)!)
            glDeleteProgram(program)
            failed.insert(key)
            return nil
        }
        bindLayout(program)
        programs[key] = program
        return program
    }

    func run(_ program: GLuint, _ state: OpenGLFeatureState, bytes: [FeatureBytes]) {
        bindBytes(bytes)
        glUseProgram(program)
        glActiveTexture(GLenum(GL_TEXTURE8))
        glBindTexture(GLenum(GL_TEXTURE_BUFFER), state.textures[state.current])
        glEnable(GLenum(GL_RASTERIZER_DISCARD))
        glBindVertexArray(emptyArray)
        glBindTransformFeedback(GLenum(GL_TRANSFORM_FEEDBACK), feedback)
        glBindBufferBase(GLenum(GL_TRANSFORM_FEEDBACK_BUFFER), 0, state.buffers[1 - state.current])
        glBeginTransformFeedback(GLenum(GL_POINTS))
        glDrawArrays(GLenum(GL_POINTS), 0, GLsizei(state.items))
        glEndTransformFeedback()
        glBindBufferBase(GLenum(GL_TRANSFORM_FEEDBACK_BUFFER), 0, 0)
        glBindTransformFeedback(GLenum(GL_TRANSFORM_FEEDBACK), 0)
        glBindVertexArray(0)
        glDisable(GLenum(GL_RASTERIZER_DISCARD))
        glBindTexture(GLenum(GL_TEXTURE_BUFFER), 0)
        glActiveTexture(GLenum(GL_TEXTURE0))
        state.current = 1 - state.current
    }

    func bindBytes(_ bytes: [FeatureBytes]) {
        for (i, b) in bytes.prefix(4).enumerated() {
            guard let b = b as? OpenGLFeatureBytes else { continue }
            glBindBufferRange(GLenum(GL_UNIFORM_BUFFER), GLuint(6 + i), b.buffer, b.offset, b.size)
        }
    }

    private func parameters(_ values: [(Int32, Int32)]) {
        for (name, value) in values { glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(name), value) }
    }

    func prepare(width: Int, height: Int) {
        guard size.width != width || size.height != height else { return }
        size = (width, height)
        if depthCopy != 0 { glDeleteTextures(1, &depthCopy) }
        if colourCopy != 0 { glDeleteTextures(1, &colourCopy) }
        if depthFramebuffer == 0 { glGenFramebuffers(1, &depthFramebuffer) }
        if colourFramebuffer == 0 { glGenFramebuffers(1, &colourFramebuffer) }
        glGenTextures(1, &depthCopy)
        glBindTexture(GLenum(GL_TEXTURE_2D), depthCopy)
        glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_DEPTH_COMPONENT32F, GLsizei(width), GLsizei(height), 0, GLenum(GL_DEPTH_COMPONENT), GLenum(GL_FLOAT), nil)
        parameters([(GL_TEXTURE_MIN_FILTER, GL_NEAREST), (GL_TEXTURE_MAG_FILTER, GL_NEAREST), (GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE),
                    (GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE), (GL_TEXTURE_COMPARE_MODE, GL_NONE)])
        glGenTextures(1, &colourCopy)
        glBindTexture(GLenum(GL_TEXTURE_2D), colourCopy)
        glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA16F, GLsizei(width), GLsizei(height), 0, GLenum(GL_RGBA), GLenum(GL_HALF_FLOAT), nil)
        parameters([(GL_TEXTURE_MIN_FILTER, GL_LINEAR), (GL_TEXTURE_MAG_FILTER, GL_LINEAR), (GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE), (GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE)])
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), depthFramebuffer)
        glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_TEXTURE_2D), depthCopy, 0)
        glDrawBuffer(GLenum(GL_NONE))
        glReadBuffer(GLenum(GL_NONE))
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), colourFramebuffer)
        glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), colourCopy, 0)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
    }

    private func blit(from framebuffer: GLuint, into target: GLuint, _ mask: Int32) {
        glBindFramebuffer(GLenum(GL_READ_FRAMEBUFFER), framebuffer)
        glBindFramebuffer(GLenum(GL_DRAW_FRAMEBUFFER), target)
        glBlitFramebuffer(0, 0, GLint(size.width), GLint(size.height), 0, 0, GLint(size.width), GLint(size.height), GLbitfield(mask), GLenum(GL_NEAREST))
        glBindFramebuffer(GLenum(GL_READ_FRAMEBUFFER), 0)
        glBindFramebuffer(GLenum(GL_DRAW_FRAMEBUFFER), 0)
    }

    func copyDepth(from framebuffer: GLuint) {
        blit(from: framebuffer, into: depthFramebuffer, GL_DEPTH_BUFFER_BIT)
    }

    func copyColour(from framebuffer: GLuint) {
        blit(from: framebuffer, into: colourFramebuffer, GL_COLOR_BUFFER_BIT)
    }

    func bindCopies() {
        glActiveTexture(GLenum(GL_TEXTURE5))
        glBindTexture(GLenum(GL_TEXTURE_2D), depthCopy)
        glActiveTexture(GLenum(GL_TEXTURE6))
        glBindTexture(GLenum(GL_TEXTURE_2D), colourCopy)
        glActiveTexture(GLenum(GL_TEXTURE0))
    }

    func unbindCopies() {
        for unit in [GL_TEXTURE5, GL_TEXTURE6] {
            glActiveTexture(GLenum(unit))
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        }
        glActiveTexture(GLenum(GL_TEXTURE0))
    }
}

final class OpenGLFeatureContext: FeatureContext {
    let kind = GraphicsKind.opengl
    let width: Int
    let height: Int
    let features: OpenGLFeatures
    var feature: Feature?
    var hasDepth = true
    var far = false
    private var steps: [() -> Void] = []
    private var draws: [() -> Void] = []

    init(features: OpenGLFeatures, width: Int, height: Int) {
        self.features = features
        self.width = width
        self.height = height
    }

    var depth: FeatureTexture { FeatureTextureName(name: "depth") }
    var hdr: FeatureTexture { FeatureTextureName(name: "hdr") }

    func bytes(_ count: Int, _ fill: (UnsafeMutableRawPointer) -> Void) -> FeatureBytes {
        features.bytes(count, fill)
    }

    func state(_ name: String, floatsPerItem: Int, items: Int, initial: ((UnsafeMutablePointer<Float>) -> Void)?) -> FeatureState {
        features.state(name, floatsPerItem: floatsPerItem, items: items, initial: initial)
    }

    func pipeline(vertex: String, fragment: String, blend: FeatureBlend, depthTest: Bool, depthWrite: Bool) -> FeaturePipeline {
        FeatureDescription(source: feature?.glslSource ?? "", owner: feature.map { ObjectIdentifier($0) } ?? ObjectIdentifier(features),
                           vertex: vertex, fragment: fragment, blend: blend, depthTest: depthTest, depthWrite: depthWrite)
    }

    func draw(_ pipeline: FeaturePipeline, vertexCount: Int, instanceCount: Int, bytes: [FeatureBytes], states: [FeatureState]) {
        guard let d = pipeline as? FeatureDescription, vertexCount > 0, instanceCount > 0 else { return }
        let features = self.features, hasDepth = self.hasDepth, far = self.far
        let streams = states.compactMap { $0 as? OpenGLFeatureState }
        draws.append {
            guard let program = features.render(d) else { return }
            features.bindBytes(bytes)
            glUseProgram(program)
            for (i, s) in streams.prefix(4).enumerated() {
                glActiveTexture(GLenum(GL_TEXTURE8 + Int32(i)))
                glBindTexture(GLenum(GL_TEXTURE_BUFFER), s.textures[s.current])
            }
            glActiveTexture(GLenum(GL_TEXTURE0))
            switch d.blend {
            case .opaque:
                glDisable(GLenum(GL_BLEND))
            case .alpha:
                glEnable(GLenum(GL_BLEND))
                glBlendFuncSeparate(GLenum(GL_SRC_ALPHA), GLenum(GL_ONE_MINUS_SRC_ALPHA), GLenum(GL_ONE), GLenum(GL_ONE_MINUS_SRC_ALPHA))
            case .premultiplied:
                glEnable(GLenum(GL_BLEND))
                glBlendFuncSeparate(GLenum(GL_ONE), GLenum(GL_ONE_MINUS_SRC_ALPHA), GLenum(GL_ONE), GLenum(GL_ONE_MINUS_SRC_ALPHA))
            case .additive:
                glEnable(GLenum(GL_BLEND))
                glBlendFuncSeparate(GLenum(GL_ONE), GLenum(GL_ONE), GLenum(GL_ZERO), GLenum(GL_ONE))
            }
            if hasDepth && (d.depthTest || far) {
                glEnable(GLenum(GL_DEPTH_TEST))
                glDepthFunc(GLenum(GL_LEQUAL))
            } else {
                glDisable(GLenum(GL_DEPTH_TEST))
            }
            glDepthMask(GLboolean(hasDepth && d.depthWrite && !far ? GL_TRUE : GL_FALSE))
            glBindVertexArray(features.emptyArray)
            if instanceCount > 1 {
                glDrawArraysInstanced(GLenum(GL_TRIANGLES), 0, GLsizei(vertexCount), GLsizei(instanceCount))
            } else {
                glDrawArrays(GLenum(GL_TRIANGLES), 0, GLsizei(vertexCount))
            }
            glBindVertexArray(0)
            for i in 0..<min(streams.count, 4) {
                glActiveTexture(GLenum(GL_TEXTURE8 + Int32(i)))
                glBindTexture(GLenum(GL_TEXTURE_BUFFER), 0)
            }
            glActiveTexture(GLenum(GL_TEXTURE0))
        }
    }

    func step(_ state: FeatureState, function: String, bytes: [FeatureBytes]) {
        guard let s = state as? OpenGLFeatureState, s.items > 0, let feature else { return }
        let features = self.features, source = feature.glslSource, owner = ObjectIdentifier(feature)
        steps.append {
            guard let program = features.step(source, owner: owner, function: function, vectors: max(s.floatsPerItem / 4, 1)) else { return }
            features.run(program, s, bytes: bytes)
        }
    }

    func flush() {
        features.upload()
        let pending = steps + draws
        steps.removeAll()
        draws.removeAll()
        for work in pending { work() }
        glDisable(GLenum(GL_BLEND))
        glDepthFunc(GLenum(GL_LESS))
        glDepthMask(GLboolean(GL_TRUE))
        glEnable(GLenum(GL_DEPTH_TEST))
        glUseProgram(0)
    }
}
