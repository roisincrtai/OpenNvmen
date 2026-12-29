import AppKit
import NvmenRender
import OpenGL.GL3

final class OpenGLGraphics: Graphics {
    let kind = GraphicsKind.opengl
    let view: NSView
    let retina: Bool
    private let surface: NSOpenGLView
    private var program: GLuint = 0
    private var vertexArray: GLuint = 0
    private var vertexBuffer: GLuint = 0
    private var scenery: OpenGLScenery?
    var frameBudget = 1000.0 / 60
    var adaptiveScale = false
    private var scale = RenderScale()
    var renderScale: Double { scale.value }
    var ready: (() -> Void)?
    private var sprites: OpenGLCanvas?
    private var queries: [GLuint] = [0, 0]
    private var queryUsed = [false, false]
    private var queryIndex = 0
    private var timings = Timings()
    private var fences: [GLsync] = []
    private static let framesInFlight = 1

    private static let vertexShader = """
    #version 410 core
    layout(location = 0) in vec2 point;
    layout(location = 1) in vec4 colour;
    out vec4 shade;
    void main() {
        gl_Position = vec4(point, 0.0, 1.0);
        shade = colour;
    }
    """

    private static let fragmentShader = """
    #version 410 core
    in vec4 shade;
    out vec4 result;
    void main() {
        result = shade;
    }
    """

    init?(frame: NSRect, retina: Bool) {
        let attributes = [NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion4_1Core, NSOpenGLPFAColorSize, 24, NSOpenGLPFAAlphaSize, 8,
                          NSOpenGLPFADoubleBuffer, NSOpenGLPFAAccelerated, 0]
        guard let format = NSOpenGLPixelFormat(attributes: attributes.map { NSOpenGLPixelFormatAttribute($0) }),
              let surface = NSOpenGLView(frame: frame, pixelFormat: format),
              let context = surface.openGLContext else { return nil }
        surface.wantsBestResolutionOpenGLSurface = retina
        self.retina = retina
        self.surface = surface
        self.view = surface
        context.makeCurrentContext()
        var interval: GLint = 0
        context.setValues(&interval, for: .swapInterval)
        guard let program = OpenGLGraphics.link(Self.vertexShader, Self.fragmentShader) else { return nil }
        self.program = program
        glGenVertexArrays(1, &vertexArray)
        glGenBuffers(1, &vertexBuffer)
        glBindVertexArray(vertexArray)
        glBindBuffer(GLenum(GL_ARRAY_BUFFER), vertexBuffer)
        let stride = GLsizei(Picture.floatsPerVertex * MemoryLayout<Float>.stride)
        glEnableVertexAttribArray(0)
        glVertexAttribPointer(0, 2, GLenum(GL_FLOAT), GLboolean(GL_FALSE), stride, nil)
        glEnableVertexAttribArray(1)
        glVertexAttribPointer(1, 4, GLenum(GL_FLOAT), GLboolean(GL_FALSE), stride, UnsafeRawPointer(bitPattern: 2 * MemoryLayout<Float>.stride))
        glBindVertexArray(0)
        glGenQueries(2, &queries)
    }

    private var clocked = false
    var gpuMilliseconds: Double { clocked ? (scenery?.clock?.totals.frameAverage ?? timings.average) : timings.average }
    var gpuPasses: [(name: String, milliseconds: Double)] { scenery?.clock?.totals.passes ?? [] }

    static func compile(_ stage: GLenum, _ source: String) -> GLuint? {
        let shader = glCreateShader(stage)
        source.withCString { text in
            var pointer: UnsafePointer<GLchar>? = text
            glShaderSource(shader, 1, &pointer, nil)
        }
        glCompileShader(shader)
        var compiled: GLint = 0
        glGetShaderiv(shader, GLenum(GL_COMPILE_STATUS), &compiled)
        if compiled == 0 {
            var log = [GLchar](repeating: 0, count: 4096)
            glGetShaderInfoLog(shader, 4096, nil, &log)
            FileHandle.standardError.write("opengl shader: \(String(cString: log))\n".data(using: .utf8)!)
            glDeleteShader(shader)
            return nil
        }
        return shader
    }

    static func link(_ vertexSource: String, _ fragmentSource: String) -> GLuint? {
        guard let vertex = compile(GLenum(GL_VERTEX_SHADER), vertexSource),
              let fragment = compile(GLenum(GL_FRAGMENT_SHADER), fragmentSource) else { return nil }
        let program = glCreateProgram()
        glAttachShader(program, vertex)
        glAttachShader(program, fragment)
        glLinkProgram(program)
        glDeleteShader(vertex)
        glDeleteShader(fragment)
        var linked: GLint = 0
        glGetProgramiv(program, GLenum(GL_LINK_STATUS), &linked)
        guard linked != 0 else {
            glDeleteProgram(program)
            return nil
        }
        return program
    }

    private func render(_ picture: Picture) {
        let (width, height) = pixelSize
        let (r, g, b, a) = picture.clear.unit
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        glDisable(GLenum(GL_DEPTH_TEST))
        glClearColor(r, g, b, a)
        glClear(GLbitfield(GL_COLOR_BUFFER_BIT))
        let vertices = picture.vertices
        guard !vertices.isEmpty else { return }
        glUseProgram(program)
        glBindVertexArray(vertexArray)
        glBindBuffer(GLenum(GL_ARRAY_BUFFER), vertexBuffer)
        vertices.withUnsafeBytes { bytes in
            glBufferData(GLenum(GL_ARRAY_BUFFER), bytes.count, bytes.baseAddress, GLenum(GL_STREAM_DRAW))
        }
        glDrawArrays(GLenum(GL_TRIANGLES), 0, GLsizei(vertices.count / Picture.floatsPerVertex))
        glBindVertexArray(0)
    }

    private func render(_ stage: Stage) {
        switch stage {
        case .picture(let picture):
            render(picture)
        case .scene(let scene):
            if scenery == nil { scenery = OpenGLScenery() }
            let (width, height) = pixelSize
            scenery?.render(scene, width: width, height: height)
        case .canvas(let canvas):
            if sprites == nil { sprites = OpenGLCanvas() }
            let (width, height) = pixelSize
            sprites?.render(canvas, width: width, height: height)
        case .custom(let drawing):
            let (width, height) = pixelSize
            drawing.drawOpenGL(width: width, height: height)
        }
    }

    private func collectTiming() {
        let index = queryIndex
        guard queryUsed[index] else { return }
        var available: GLint = 0
        glGetQueryObjectiv(queries[index], GLenum(GL_QUERY_RESULT_AVAILABLE), &available)
        guard available != 0 else { return }
        var nanoseconds: GLuint64 = 0
        glGetQueryObjectui64v(queries[index], GLenum(GL_QUERY_RESULT), &nanoseconds)
        queryUsed[index] = false
        timings.add(Double(nanoseconds) / 1_000_000)
    }

    private func frameSlotFree() -> Bool {
        while let oldest = fences.first {
            let state = glClientWaitSync(oldest, 0, 0)
            if state == GLenum(GL_TIMEOUT_EXPIRED) { return fences.count < Self.framesInFlight }
            glDeleteSync(oldest)
            fences.removeFirst()
        }
        return true
    }

    func draw(_ stage: Stage) -> Bool {
        guard let context = surface.openGLContext else { return false }
        context.makeCurrentContext()
        guard frameSlotFree() else { return false }
        collectTiming()
        if case .scene = stage {
            clocked = scenery?.clock != nil
        } else {
            clocked = false
        }
        let timed = !clocked && !queryUsed[queryIndex]
        if case .scene = stage {
            scale.adapt(gpu: gpuMilliseconds, budget: frameBudget, enabled: adaptiveScale)
            scenery?.scale = scale.value
        }
        if timed { glBeginQuery(GLenum(GL_TIME_ELAPSED), queries[queryIndex]) }
        render(stage)
        if timed {
            glEndQuery(GLenum(GL_TIME_ELAPSED))
            queryUsed[queryIndex] = true
        }
        queryIndex = 1 - queryIndex
        context.flushBuffer()
        if let fence = glFenceSync(GLenum(GL_SYNC_GPU_COMMANDS_COMPLETE), 0) {
            fences.append(fence)
            glFlush()
        }
        return true
    }

    func read(_ stage: Stage) -> Pixels? {
        guard let context = surface.openGLContext else { return nil }
        context.makeCurrentContext()
        scenery?.scale = 1
        scenery?.exact = true
        render(stage)
        scenery?.exact = false
        scenery?.scale = scale.value
        let (width, height) = pixelSize
        var bytes = [UInt8](repeating: 0, count: width * height * 4)
        glBindFramebuffer(GLenum(GL_READ_FRAMEBUFFER), 0)
        glReadBuffer(GLenum(GL_BACK))
        glPixelStorei(GLenum(GL_PACK_ALIGNMENT), 1)
        glReadPixels(0, 0, GLsizei(width), GLsizei(height), GLenum(GL_RGBA), GLenum(GL_UNSIGNED_BYTE), &bytes)
        context.flushBuffer()
        let row = width * 4
        var flipped = [UInt8](repeating: 0, count: bytes.count)
        for y in 0..<height {
            let from = (height - 1 - y) * row
            flipped[(y * row)..<(y * row + row)] = bytes[from..<(from + row)]
        }
        return Pixels(width: width, height: height, rgba: flipped)
    }
}

final class OpenGLScenery {
    private struct Target {
        var framebuffer: GLuint = 0
        var colour: GLuint = 0
        var depth: GLuint = 0
        var textured = false
    }

    private var sky: GLuint = 0
    private var mesh: GLuint = 0
    private var water: GLuint = 0
    private var tone: GLuint = 0
    private var shadow: GLuint = 0
    private var shadowFramebuffer: GLuint = 0
    private var shadowMap: GLuint = 0
    private var shadowSize = 0
    private var noShadow: GLuint = 0
    private var ready = false
    private var emptyArray: GLuint = 0
    private var frameBuffers: [GLuint] = [0, 0]
    private var drawBuffer: GLuint = 0
    private var drawArena: GLuint = 0
    private var uniformAlignment = 0
    private var meshes: [ObjectIdentifier: (array: GLuint, vertices: GLuint, indices: GLuint, revision: Int)] = [:]
    private var surfaces: [ObjectIdentifier: GLuint] = [:]
    private var lighting: OpenGLLighting?
    private let sceneLighting = SceneLighting()
    private(set) var clock: OpenGLPassClock?
    var exact = false
    private var spaceWork: OpenGLSpace?
    private var featureWork: OpenGLFeatures?
    var scale = 1.0
    private var upscale: GLuint = 0
    private var upscaleInverse: GLint = -1
    private var low = Target()
    private var lowSize = (width: 0, height: 0)
    private var size = (width: 0, height: 0)
    private var multisampled = Target()
    private var multisamples = 1
    private var trace: OpenGLSceneTrace?
    private let instanceWork = OpenGLInstances()
    private var traceTried = false
    private var behind = Target()
    private var hdr = Target()
    private var mirrored = Target()
    private var histories = [Target(), Target()]
    private var historyIndex = 0
    private var temporalDepth = Target()
    private var temporal: GLuint = 0
    private var temporalInverse: GLint = -1
    private var temporalState: GLint = -1
    private var motionProgram: GLuint = 0
    private var motionCarry: GLint = -1
    private var motion = Target()
    private var occlusionDepth = Target()
    private var occlusionRaw = Target()
    private var occlusionMap = Target()
    private var occlusionSize = (width: 0, height: 0)
    private var occlusionProgram: GLuint = 0
    private var occlusionBlurProgram: GLuint = 0
    private var occlusionInverse: GLint = -1
    private var occlusionViewSize: GLint = -1
    private var occlusionBlurSize: GLint = -1
    private var lumaProgram: GLuint = 0
    private var exposureProgram: GLuint = 0
    private var meterLocations: [GLint] = []
    private var toneExposureLocation: GLint = -1
    private var lumaTarget = Target()
    private var exposureTargets = [Target(), Target()]
    private var exposureIndex = 0
    private var exposureValid = false
    private var exposureClock = CFAbsoluteTimeGetCurrent()

    init() {
        guard let sky = OpenGLGraphics.link(Shading.glslFarVertex, Shading.glslSkyFragment),
              let mesh = OpenGLGraphics.link(Shading.glslMeshVertex, Shading.glslMeshFragment),
              let water = OpenGLGraphics.link(Shading.glslMeshVertex, Shading.glslWaterFragment),
              let tone = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslToneFragment),
              let shadow = OpenGLGraphics.link(Shading.glslShadowVertex, Shading.glslShadowFragment) else { return }
        self.shadow = shadow
        self.sky = sky
        self.mesh = mesh
        self.water = water
        self.tone = tone
        if let upscale = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslUpscaleFragment) {
            self.upscale = upscale
            glUseProgram(upscale)
            glUniform1i(glGetUniformLocation(upscale, "picture"), 0)
            upscaleInverse = glGetUniformLocation(upscale, "inverse")
            glUseProgram(0)
        }
        for program in [sky, mesh, water, tone, shadow] {
            let frame = glGetUniformBlockIndex(program, "FrameBlock")
            if frame != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(program, frame, 0) }
            let draw = glGetUniformBlockIndex(program, "DrawBlock")
            if draw != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(program, draw, 1) }
        }
        glUseProgram(water)
        glUniform1i(glGetUniformLocation(water, "reflection"), 0)
        glUniform1i(glGetUniformLocation(water, "scene"), 1)
        glUniform1i(glGetUniformLocation(water, "shadowMap"), 2)
        glUseProgram(mesh)
        glUniform1i(glGetUniformLocation(mesh, "shadowMap"), 2)
        OpenGLLighting.setUnits(mesh)
        for program in [mesh, water, shadow] { OpenGLInstances.setUnit(program) }
        if let made = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslTemporalFragment) {
            temporal = made
            let block = glGetUniformBlockIndex(made, "FrameBlock")
            if block != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(made, block, 0) }
            glUseProgram(made)
            glUniform1i(glGetUniformLocation(made, "current"), 0)
            glUniform1i(glGetUniformLocation(made, "history"), 1)
            glUniform1i(glGetUniformLocation(made, "depthMap"), 3)
            glUniform1i(glGetUniformLocation(made, "motion"), 4)
            temporalInverse = glGetUniformLocation(made, "inverseView")
            temporalState = glGetUniformLocation(made, "state")
            glUseProgram(0)
        }
        if let made = OpenGLGraphics.link(Shading.glslMotionVertex, Shading.glslMotionFragment) {
            motionProgram = made
            OpenGLInstances.setUnit(made)
            for (name, unit) in [("FrameBlock", 0), ("DrawBlock", 1)] {
                let block = glGetUniformBlockIndex(made, name)
                if block != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(made, block, GLuint(unit)) }
            }
            motionCarry = glGetUniformLocation(made, "carry")
        }
        if let made = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslOcclusionFragment),
           let blur = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslOcclusionBlurFragment) {
            occlusionProgram = made
            occlusionBlurProgram = blur
            for program in [made, blur] {
                let block = glGetUniformBlockIndex(program, "FrameBlock")
                if block != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(program, block, 0) }
            }
            glUseProgram(made)
            glUniform1i(glGetUniformLocation(made, "depthMap"), 0)
            occlusionInverse = glGetUniformLocation(made, "inverseView")
            occlusionViewSize = glGetUniformLocation(made, "size")
            glUseProgram(blur)
            glUniform1i(glGetUniformLocation(blur, "source"), 0)
            occlusionBlurSize = glGetUniformLocation(blur, "size")
            glUseProgram(0)
        }
        lighting = OpenGLLighting()
        clock = OpenGLPassClock()
        glUseProgram(tone)
        glUniform1i(glGetUniformLocation(tone, "hdr"), 0)
        glUniform1i(glGetUniformLocation(tone, "exposureMap"), 4)
        toneExposureLocation = glGetUniformLocation(tone, "toneExposure")
        glUseProgram(0)
        if let luma = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslLumaFragment),
           let exposure = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslExposureFragment) {
            lumaProgram = luma
            exposureProgram = exposure
            glUseProgram(luma)
            glUniform1i(glGetUniformLocation(luma, "hdr"), 0)
            glUseProgram(exposure)
            glUniform1i(glGetUniformLocation(exposure, "lumaMap"), 0)
            glUniform1i(glGetUniformLocation(exposure, "earlier"), 1)
            meterLocations = ["meter.x", "meter.y", "meter.z"].map { name in name.withCString { glGetUniformLocation(exposure, $0) } }
            glUseProgram(0)
        }
        glGenVertexArrays(1, &emptyArray)
        glGenBuffers(2, &frameBuffers)
        glGenBuffers(1, &drawBuffer)
        glGenBuffers(1, &drawArena)
        for buffer in frameBuffers + [drawBuffer] {
            glBindBuffer(GLenum(GL_UNIFORM_BUFFER), buffer)
            glBufferData(GLenum(GL_UNIFORM_BUFFER), Int(nvmen.render.kFrameFloats) * 4, nil, GLenum(GL_DYNAMIC_DRAW))
        }
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), 0)
        noShadow = depthTexture(1)
        glGenFramebuffers(1, &shadowFramebuffer)
        ready = true
    }

    private func depthTexture(_ size: Int) -> GLuint {
        var name: GLuint = 0
        glGenTextures(1, &name)
        glBindTexture(GLenum(GL_TEXTURE_2D), name)
        glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_DEPTH_COMPONENT32F, GLsizei(size), GLsizei(size), 0, GLenum(GL_DEPTH_COMPONENT), GLenum(GL_FLOAT), nil)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_COMPARE_MODE), GL_NONE)
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        return name
    }

    private func renderShadows(_ scene: Scene, width: Int, height: Int) -> GLuint {
        if let lighting {
            lighting.renderLocalShadows(sceneLighting, scene) { items in items.forEach { self.drawItem(scene, $0) } }
            clock?.mark("local shadows")
        }
        guard scene.shadows else { return noShadow }
        if sceneLighting.cascades.count > 0, let lighting {
            let atlas = lighting.renderCascades(sceneLighting) { items in items.forEach { self.drawItem(scene, $0) } }
            clock?.mark("cascades")
            if atlas != 0 { return atlas }
        }
        let size = scene.shadowSize
        if shadowSize != size {
            if shadowMap != 0 { glDeleteTextures(1, &shadowMap) }
            shadowMap = depthTexture(size)
            shadowSize = size
            glBindFramebuffer(GLenum(GL_FRAMEBUFFER), shadowFramebuffer)
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_TEXTURE_2D), shadowMap, 0)
            glDrawBuffer(GLenum(GL_NONE))
            glReadBuffer(GLenum(GL_NONE))
        }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), shadowFramebuffer)
        glViewport(0, 0, GLsizei(size), GLsizei(size))
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthMask(GLboolean(GL_TRUE))
        glClear(GLbitfield(GL_DEPTH_BUFFER_BIT))
        glUseProgram(shadow)
        drawMeshes(scene, .shadow, width: width, height: height)
        return shadowMap
    }

    private func release(_ target: inout Target) {
        if target.framebuffer != 0 { glDeleteFramebuffers(1, &target.framebuffer) }
        if target.colour != 0 {
            if target.textured {
                glDeleteTextures(1, &target.colour)
            } else {
                glDeleteRenderbuffers(1, &target.colour)
            }
        }
        if target.depth != 0 { glDeleteRenderbuffers(1, &target.depth) }
        target = Target()
    }

    private func makeMultisampled(_ width: Int, _ height: Int) -> Target {
        var target = Target()
        glGenFramebuffers(1, &target.framebuffer)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), target.framebuffer)
        glGenRenderbuffers(1, &target.colour)
        glBindRenderbuffer(GLenum(GL_RENDERBUFFER), target.colour)
        glRenderbufferStorageMultisample(GLenum(GL_RENDERBUFFER), GLsizei(multisamples), GLenum(GL_RGBA16F), GLsizei(width), GLsizei(height))
        glFramebufferRenderbuffer(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_RENDERBUFFER), target.colour)
        glGenRenderbuffers(1, &target.depth)
        glBindRenderbuffer(GLenum(GL_RENDERBUFFER), target.depth)
        glRenderbufferStorageMultisample(GLenum(GL_RENDERBUFFER), GLsizei(multisamples), GLenum(GL_DEPTH_COMPONENT32F), GLsizei(width), GLsizei(height))
        glFramebufferRenderbuffer(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_RENDERBUFFER), target.depth)
        return target
    }

    private func makeTextured(_ width: Int, _ height: Int, depth: Bool) -> Target {
        var target = Target()
        target.textured = true
        glGenFramebuffers(1, &target.framebuffer)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), target.framebuffer)
        glGenTextures(1, &target.colour)
        glBindTexture(GLenum(GL_TEXTURE_2D), target.colour)
        glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA16F, GLsizei(width), GLsizei(height), 0, GLenum(GL_RGBA), GLenum(GL_HALF_FLOAT), nil)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_LINEAR)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_LINEAR)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_CLAMP_TO_EDGE)
        glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), target.colour, 0)
        if depth {
            glGenRenderbuffers(1, &target.depth)
            glBindRenderbuffer(GLenum(GL_RENDERBUFFER), target.depth)
            glRenderbufferStorage(GLenum(GL_RENDERBUFFER), GLenum(GL_DEPTH_COMPONENT32F), GLsizei(width), GLsizei(height))
            glFramebufferRenderbuffer(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_RENDERBUFFER), target.depth)
        }
        return target
    }

    private func prepare(width: Int, height: Int, samples: Int) {
        if samples != multisamples {
            var most: GLint = 1
            glGetIntegerv(GLenum(GL_MAX_SAMPLES), &most)
            let chosen = min(samples, Int(most))
            if chosen != multisamples {
                multisamples = chosen
                size = (0, 0)
            }
        }
        guard size.width != width || size.height != height else { return }
        size = (width, height)
        release(&multisampled)
        release(&behind)
        release(&hdr)
        release(&mirrored)
        release(&histories[0])
        release(&histories[1])
        release(&motion)
        if temporalDepth.framebuffer != 0 { glDeleteFramebuffers(1, &temporalDepth.framebuffer) }
        if temporalDepth.depth != 0 { glDeleteTextures(1, &temporalDepth.depth) }
        temporalDepth = Target()
        multisampled = makeMultisampled(width, height)
        behind = makeTextured(width, height, depth: false)
        hdr = makeTextured(width, height, depth: false)
        mirrored = makeTextured(max(width / 2, 1), max(height / 2, 1), depth: true)
        histories = [makeTextured(width, height, depth: false), makeTextured(width, height, depth: false)]
        glGenFramebuffers(1, &temporalDepth.framebuffer)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), temporalDepth.framebuffer)
        glGenTextures(1, &temporalDepth.depth)
        glBindTexture(GLenum(GL_TEXTURE_2D), temporalDepth.depth)
        glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_DEPTH_COMPONENT32F, GLsizei(width), GLsizei(height), 0, GLenum(GL_DEPTH_COMPONENT), GLenum(GL_FLOAT), nil)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_COMPARE_MODE), GL_NONE)
        glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_TEXTURE_2D), temporalDepth.depth, 0)
        glDrawBuffer(GLenum(GL_NONE))
        glReadBuffer(GLenum(GL_NONE))
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
    }

    private func arrays(for item: Mesh) -> (array: GLuint, vertices: GLuint, indices: GLuint) {
        let key = ObjectIdentifier(item)
        if let found = meshes[key] {
            if found.revision == item.revision { return (found.array, found.vertices, found.indices) }
            var (array, vertices, indices) = (found.array, found.vertices, found.indices)
            glDeleteVertexArrays(1, &array)
            glDeleteBuffers(1, &vertices)
            glDeleteBuffers(1, &indices)
            meshes[key] = nil
            if var surface = surfaces[key] {
                glDeleteBuffers(1, &surface)
                surfaces[key] = nil
            }
        }
        var array: GLuint = 0, vertices: GLuint = 0, indices: GLuint = 0
        glGenVertexArrays(1, &array)
        glBindVertexArray(array)
        glGenBuffers(1, &vertices)
        glBindBuffer(GLenum(GL_ARRAY_BUFFER), vertices)
        let floats = Int(nvmen.render.kVertexFloats)
        var vertexData = [Float](repeating: 0, count: item.vertexCount * floats)
        vertexData.withUnsafeMutableBufferPointer { item.copyVertices(into: $0.baseAddress!) }
        vertexData.withUnsafeBytes { glBufferData(GLenum(GL_ARRAY_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STATIC_DRAW)) }
        let stride = GLsizei(floats * 4)
        let layout: [(GLuint, GLint, Int)] = [(0, 3, 0), (1, 3, 3), (2, 3, 6), (3, 4, 9), (4, 1, 13)]
        for (location, count, offset) in layout {
            glEnableVertexAttribArray(location)
            glVertexAttribPointer(location, count, GLenum(GL_FLOAT), GLboolean(GL_FALSE), stride, UnsafeRawPointer(bitPattern: offset * 4))
        }
        if item.surfaced {
            var surface: GLuint = 0
            glGenBuffers(1, &surface)
            glBindBuffer(GLenum(GL_ARRAY_BUFFER), surface)
            let surfaceFloats = Int(nvmen.render.kSurfaceFloats)
            var surfaceData = [Float](repeating: 0, count: item.vertexCount * surfaceFloats)
            surfaceData.withUnsafeMutableBufferPointer { item.copySurface(into: $0.baseAddress!) }
            surfaceData.withUnsafeBytes { glBufferData(GLenum(GL_ARRAY_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STATIC_DRAW)) }
            let surfaceStride = GLsizei(surfaceFloats * 4)
            glEnableVertexAttribArray(5)
            glVertexAttribPointer(5, 2, GLenum(GL_FLOAT), GLboolean(GL_FALSE), surfaceStride, nil)
            glEnableVertexAttribArray(6)
            glVertexAttribPointer(6, 4, GLenum(GL_FLOAT), GLboolean(GL_FALSE), surfaceStride, UnsafeRawPointer(bitPattern: 2 * 4))
            surfaces[key] = surface
        }
        glGenBuffers(1, &indices)
        glBindBuffer(GLenum(GL_ELEMENT_ARRAY_BUFFER), indices)
        var indexData = [UInt32](repeating: 0, count: item.indexCount)
        indexData.withUnsafeMutableBufferPointer { item.copyIndices(into: $0.baseAddress!) }
        indexData.withUnsafeBytes { glBufferData(GLenum(GL_ELEMENT_ARRAY_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STATIC_DRAW)) }
        glBindVertexArray(0)
        meshes[key] = (array, vertices, indices, item.revision)
        return (array, vertices, indices)
    }

    private func occlusionTarget(_ width: Int, _ height: Int, depth: Bool, format: Int32 = GL_RG16F, channels: Int32 = GL_RG) -> Target {
        var target = Target()
        target.textured = true
        glGenFramebuffers(1, &target.framebuffer)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), target.framebuffer)
        var name: GLuint = 0
        glGenTextures(1, &name)
        glBindTexture(GLenum(GL_TEXTURE_2D), name)
        if depth {
            glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_DEPTH_COMPONENT32F, GLsizei(width), GLsizei(height), 0, GLenum(GL_DEPTH_COMPONENT), GLenum(GL_FLOAT), nil)
            glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_COMPARE_MODE), GL_NONE)
        } else {
            glTexImage2D(GLenum(GL_TEXTURE_2D), 0, format, GLsizei(width), GLsizei(height), 0, GLenum(channels), GLenum(GL_FLOAT), nil)
        }
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_CLAMP_TO_EDGE)
        if depth {
            target.depth = name
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_TEXTURE_2D), name, 0)
            glDrawBuffer(GLenum(GL_NONE))
            glReadBuffer(GLenum(GL_NONE))
        } else {
            target.colour = name
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), name, 0)
        }
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        return target
    }

    private func encodeOcclusion(_ scene: Scene, _ frame: [Float], width: Int, height: Int) -> Bool {
        guard occlusionProgram != 0, occlusionBlurProgram != 0, let lighting, lighting.caster != 0 else { return false }
        let w = max((width + 1) / 2, 1), h = max((height + 1) / 2, 1)
        if occlusionSize.width != w || occlusionSize.height != h {
            for index in 0..<3 {
                var target = [occlusionDepth, occlusionRaw, occlusionMap][index]
                if target.framebuffer != 0 { glDeleteFramebuffers(1, &target.framebuffer) }
                if target.colour != 0 { glDeleteTextures(1, &target.colour) }
                if target.depth != 0 { glDeleteTextures(1, &target.depth) }
            }
            occlusionDepth = occlusionTarget(w, h, depth: true)
            occlusionRaw = occlusionTarget(w, h, depth: false)
            occlusionMap = occlusionTarget(w, h, depth: false)
            occlusionSize = (w, h)
        }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), occlusionDepth.framebuffer)
        glViewport(0, 0, GLsizei(w), GLsizei(h))
        glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[0])
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthFunc(GLenum(GL_LESS))
        glDepthMask(GLboolean(GL_TRUE))
        glClear(GLbitfield(GL_DEPTH_BUFFER_BIT))
        glUseProgram(lighting.caster)
        let caster = Array(frame[0..<16])
        caster.withUnsafeBufferPointer { glUniformMatrix4fv(lighting.casterMatrix, 1, GLboolean(GL_FALSE), $0.baseAddress) }
        for item in scene.drawn(.main, width: width, height: height) where !item.blended {
            drawItem(scene, item)
        }
        clock?.mark("occlusion depth")
        glDisable(GLenum(GL_DEPTH_TEST))
        let size: [Float] = [Float(w), Float(h), 1 / Float(w), 1 / Float(h)]
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), occlusionRaw.framebuffer)
        glUseProgram(occlusionProgram)
        sceneLighting.temporalView.withUnsafeBufferPointer { glUniformMatrix4fv(occlusionInverse, 1, GLboolean(GL_FALSE), $0.baseAddress) }
        glUniform4f(occlusionViewSize, size[0], size[1], size[2], size[3])
        glActiveTexture(GLenum(GL_TEXTURE0))
        glBindTexture(GLenum(GL_TEXTURE_2D), occlusionDepth.depth)
        screen(occlusionProgram)
        clock?.mark("occlusion")
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), occlusionMap.framebuffer)
        glUseProgram(occlusionBlurProgram)
        glUniform4f(occlusionBlurSize, size[0], size[1], size[2], size[3])
        glBindTexture(GLenum(GL_TEXTURE_2D), occlusionRaw.colour)
        screen(occlusionBlurProgram)
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glUseProgram(0)
        clock?.mark("occlusion blur")
        return true
    }

    private func upload(_ values: [Float], to buffer: GLuint) {
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), buffer)
        values.withUnsafeBytes { glBufferData(GLenum(GL_UNIFORM_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STREAM_DRAW)) }
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), 0)
    }

    private func drawItem(_ scene: Scene, _ item: Mesh) {
        let copies = instanceWork.bind(item, eye: scene.view.position)
        guard copies > 0 else { return }
        let found = arrays(for: item)
        upload(scene.drawConstants(item), to: drawBuffer)
        glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 1, drawBuffer)
        glBindVertexArray(found.array)
        glDrawElementsInstanced(GLenum(GL_TRIANGLES), GLsizei(item.indexCount), GLenum(GL_UNSIGNED_INT), nil, GLsizei(copies))
        glBindVertexArray(0)
    }

    private func drawMeshes(_ scene: Scene, _ pass: Scene.Pass, width: Int, height: Int) {
        let items = scene.drawn(pass, width: width, height: height)
        guard !items.isEmpty else { return }
        if uniformAlignment == 0 {
            var alignment: GLint = 256
            glGetIntegerv(GLenum(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT), &alignment)
            uniformAlignment = max(Int(alignment), 16)
        }
        let constants = items.map { scene.drawConstants($0) }
        let size = (constants.map(\.count).max() ?? 0) * 4
        let stride = (size + uniformAlignment - 1) / uniformAlignment * uniformAlignment
        var packed = [UInt8](repeating: 0, count: stride * items.count)
        packed.withUnsafeMutableBytes { bytes in
            for (i, values) in constants.enumerated() {
                values.withUnsafeBytes { bytes.baseAddress!.advanced(by: i * stride).copyMemory(from: $0.baseAddress!, byteCount: $0.count) }
            }
        }
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), drawArena)
        packed.withUnsafeBytes { glBufferData(GLenum(GL_UNIFORM_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STREAM_DRAW)) }
        glBindBuffer(GLenum(GL_UNIFORM_BUFFER), 0)
        let textured = pass == .main || pass == .reflection
        for (i, item) in items.enumerated() {
            let found = arrays(for: item)
            if textured { lighting?.bindMaterial(item) }
            let copies = instanceWork.bind(item, eye: scene.view.position)
            guard copies > 0 else { continue }
            glBindBufferRange(GLenum(GL_UNIFORM_BUFFER), 1, drawArena, i * stride, size)
            glBindVertexArray(found.array)
            glDrawElementsInstanced(GLenum(GL_TRIANGLES), GLsizei(item.indexCount), GLenum(GL_UNSIGNED_INT), nil, GLsizei(copies))
        }
        glBindVertexArray(0)
    }

    private func drawFar(_ program: GLuint) {
        glDisable(GLenum(GL_BLEND))
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthFunc(GLenum(GL_LEQUAL))
        glDepthMask(GLboolean(GL_FALSE))
        screen(program)
        glDepthFunc(GLenum(GL_LESS))
        glDepthMask(GLboolean(GL_TRUE))
    }

    private func screen(_ program: GLuint) {
        glUseProgram(program)
        glBindVertexArray(emptyArray)
        glDrawArrays(GLenum(GL_TRIANGLES), 0, 3)
        glBindVertexArray(0)
    }

    private func resolve(into target: Target, width: Int, height: Int) {
        glBindFramebuffer(GLenum(GL_READ_FRAMEBUFFER), multisampled.framebuffer)
        glBindFramebuffer(GLenum(GL_DRAW_FRAMEBUFFER), target.framebuffer)
        glBlitFramebuffer(0, 0, GLint(width), GLint(height), 0, 0, GLint(width), GLint(height),
                          GLbitfield(GL_COLOR_BUFFER_BIT), GLenum(GL_NEAREST))
    }

    func render(_ scene: Scene, width: Int, height: Int) {
        guard ready else { return }
        let inner = (scaled(width, scale), scaled(height, scale))
        guard scale < 0.999, upscale != 0, inner.0 < width else {
            renderScene(scene, width: width, height: height, output: 0)
            return
        }
        if lowSize.width != inner.0 || lowSize.height != inner.1 {
            release(&low)
            low = makeTextured(inner.0, inner.1, depth: false)
            lowSize = (inner.0, inner.1)
        }
        renderScene(scene, width: inner.0, height: inner.1, output: low.framebuffer)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        glDisable(GLenum(GL_DEPTH_TEST))
        glDisable(GLenum(GL_BLEND))
        glUseProgram(upscale)
        glUniform2f(upscaleInverse, 1 / Float(width), 1 / Float(height))
        glActiveTexture(GLenum(GL_TEXTURE0))
        glBindTexture(GLenum(GL_TEXTURE_2D), low.colour)
        screen(upscale)
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
    }

    private func renderScene(_ scene: Scene, width: Int, height: Int, output: GLuint) {
        prepare(width: width, height: height, samples: SceneLighting.samples(scene))
        glDisable(GLenum(GL_CULL_FACE))
        glDisable(GLenum(GL_BLEND))
        glDepthFunc(GLenum(GL_LESS))
        clock?.begin()
        defer { clock?.finish() }
        let antiAliased = temporal != 0 && sceneLighting.temporal(scene, multisamples: multisamples)
        sceneLighting.prepare(scene, width: width, height: height, depth: .MinusOneToOne, exact: exact, temporal: antiAliased)
        let imageLit = sceneLighting.imageLit(scene)
        let levels = imageLit ? sceneLighting.environmentLevels(scene) : 0
        var frame = sceneLighting.constants(scene, width: width, height: height, depth: .MinusOneToOne, ySign: -1, reflection: false, levels: levels)
        upload(frame, to: frameBuffers[0])
        glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[0])
        lighting?.upload(sceneLighting.lights)
        if imageLit, let lighting {
            let size = Int(scene.rendering.image.size)
            lighting.bakeSky(size: size, stages: sceneLighting.skyStages(frame, baked: lighting.baked(size), exact: exact))
            glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[0])
        }
        clock?.mark("sky")
        if scene.tracing.path || scene.tracing.inFrame, !traceTried {
            traceTried = true
            trace = OpenGLSceneTrace()
            trace?.mark = { [weak self] name in self?.clock?.mark(name) }
        }
        if scene.tracing.path, let trace {
            lighting?.traced = nil
            trace.path(scene, width: width, height: height, into: hdr.framebuffer, environment: lighting?.environment ?? 0)
            restoreAfterTrace()
            toneOut(hdr.colour, output: output, width: width, height: height, scene: scene)
            return
        }
        lighting?.traced = scene.tracing.inFrame ? trace?.render(scene, width: width, height: height, environment: lighting?.environment ?? 0) : nil
        if let traced = lighting?.traced {
            let at = Int(nvmen.render.kFrameFloats) - 4
            frame[at] = traced.flags.x
            frame[at + 1] = traced.flags.y
            frame[at + 2] = traced.flags.z
            frame[at + 3] = traced.flags.w
            upload(frame, to: frameBuffers[0])
        }
        if scene.tracing.inFrame {
            restoreAfterTrace()
        }
        let occlusionAt = Int(nvmen.render.kFrameFloats) - 8
        let occluded = frame[occlusionAt] > 0.5 && (lighting?.traced?.flags.y ?? 0) < 0.5
            && encodeOcclusion(scene, frame, width: width, height: height)
        if !occluded && frame[occlusionAt] != 0 {
            frame[occlusionAt] = 0
            upload(frame, to: frameBuffers[0])
        }
        lighting?.occlusion = occluded ? occlusionMap.colour : 0
        if spaceWork == nil && (scene.space.enabled || scene.hasLooks || scene.space.bloom.enabled) { spaceWork = OpenGLSpace() }
        spaceWork?.bind(scene, width: width, height: height)
        let features = scene.features
        if !features.isEmpty && featureWork == nil { featureWork = OpenGLFeatures() }
        var context: OpenGLFeatureContext?
        if !features.isEmpty, let featureWork {
            featureWork.prepare(width: width, height: height)
            featureWork.beginFrame()
            let made = OpenGLFeatureContext(features: featureWork, width: width, height: height)
            for feature in features.using(.compute) {
                made.feature = feature
                feature.encode(.compute, made)
            }
            made.flush()
            context = made
        }
        func run(_ slot: FeatureSlot, depth: Bool) {
            guard let context else { return }
            context.hasDepth = depth
            context.far = slot == .sky
            for feature in features.using(slot) {
                context.feature = feature
                feature.encode(slot, context)
            }
            context.flush()
        }
        let lightMap = renderShadows(scene, width: width, height: height)
        clock?.mark("shadows")
        lighting?.bindLighting()
        glActiveTexture(GLenum(GL_TEXTURE2))
        glBindTexture(GLenum(GL_TEXTURE_2D), lightMap)
        glActiveTexture(GLenum(GL_TEXTURE0))
        if scene.reflects {
            upload(sceneLighting.constants(scene, width: width, height: height, depth: .MinusOneToOne, ySign: -1, reflection: true, levels: levels), to: frameBuffers[1])
            glBindFramebuffer(GLenum(GL_FRAMEBUFFER), mirrored.framebuffer)
            glViewport(0, 0, GLsizei(max(width / 2, 1)), GLsizei(max(height / 2, 1)))
            glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[1])
            glDepthMask(GLboolean(GL_TRUE))
            glClear(GLbitfield(GL_DEPTH_BUFFER_BIT))
            glEnable(GLenum(GL_DEPTH_TEST))
            glUseProgram(mesh)
            drawMeshes(scene, .reflection, width: width, height: height)
            drawFar(sky)
            run(.sky, depth: true)
            glDepthMask(GLboolean(GL_TRUE))
            glDepthFunc(GLenum(GL_LESS))
            clock?.mark("reflection")
        }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), multisampled.framebuffer)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[0])
        glDepthMask(GLboolean(GL_TRUE))
        glClear(GLbitfield(GL_DEPTH_BUFFER_BIT))
        glDisable(GLenum(GL_DEPTH_TEST))
        glDepthMask(GLboolean(GL_FALSE))
        let spaceSky = spaceWork?.drawSky(scene) == true
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthMask(GLboolean(GL_TRUE))
        glUseProgram(mesh)
        drawMeshes(scene, .main, width: width, height: height)
        spaceWork?.drawLooks(scene, width: width, height: height) { self.drawItem(scene, $0) }
        if !spaceSky { drawFar(sky) }
        run(.sky, depth: true)
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthMask(GLboolean(GL_TRUE))
        glDepthFunc(GLenum(GL_LESS))
        run(.opaque, depth: true)
        clock?.mark("opaque")
        if scene.hasWater {
            resolve(into: behind, width: width, height: height)
            glBindFramebuffer(GLenum(GL_FRAMEBUFFER), multisampled.framebuffer)
            glUseProgram(water)
            glActiveTexture(GLenum(GL_TEXTURE0))
            glBindTexture(GLenum(GL_TEXTURE_2D), scene.reflects ? mirrored.colour : behind.colour)
            glActiveTexture(GLenum(GL_TEXTURE1))
            glBindTexture(GLenum(GL_TEXTURE_2D), behind.colour)
            drawMeshes(scene, .water, width: width, height: height)
            glActiveTexture(GLenum(GL_TEXTURE1))
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
            clock?.mark("water")
        }
        if scene.hasBlended {
            glBindFramebuffer(GLenum(GL_FRAMEBUFFER), multisampled.framebuffer)
            spaceWork?.drawBlended(scene, width: width, height: height) { self.drawItem(scene, $0) }
            clock?.mark("blended")
        }
        if let context, let featureWork {
            let blended = features.using(.blended), post = features.using(.post)
            let offscreen = features.using(.offscreen)
            if !blended.isEmpty || !post.isEmpty || !offscreen.isEmpty || !features.using(.compute).isEmpty {
                featureWork.copyDepth(from: multisampled.framebuffer)
            }
            if !offscreen.isEmpty {
                featureWork.bindCopies()
                context.hasDepth = false
                for feature in offscreen {
                    context.feature = feature
                    feature.encode(.offscreen, context)
                }
                context.flush()
                glBindFramebuffer(GLenum(GL_FRAMEBUFFER), multisampled.framebuffer)
                glViewport(0, 0, GLsizei(width), GLsizei(height))
            }
            if !blended.isEmpty {
                glBindFramebuffer(GLenum(GL_FRAMEBUFFER), multisampled.framebuffer)
                glViewport(0, 0, GLsizei(width), GLsizei(height))
                featureWork.bindCopies()
                run(.blended, depth: true)
            }
            resolve(into: hdr, width: width, height: height)
            for feature in post {
                featureWork.copyColour(from: hdr.framebuffer)
                glBindFramebuffer(GLenum(GL_FRAMEBUFFER), hdr.framebuffer)
                glViewport(0, 0, GLsizei(width), GLsizei(height))
                featureWork.bindCopies()
                context.hasDepth = false
                context.feature = feature
                feature.encode(.post, context)
                context.flush()
            }
            featureWork.unbindCopies()
        } else {
            resolve(into: hdr, width: width, height: height)
        }
        clock?.mark("features")
        glDisable(GLenum(GL_DEPTH_TEST))
        var shown = hdr.colour
        if antiAliased {
            let next = histories[1 - historyIndex], previous = histories[historyIndex]
            glBindFramebuffer(GLenum(GL_READ_FRAMEBUFFER), multisampled.framebuffer)
            glBindFramebuffer(GLenum(GL_DRAW_FRAMEBUFFER), temporalDepth.framebuffer)
            glBlitFramebuffer(0, 0, GLint(width), GLint(height), 0, 0, GLint(width), GLint(height), GLbitfield(GL_DEPTH_BUFFER_BIT), GLenum(GL_NEAREST))
            let moving = drawMotion(scene, width: width, height: height)
            glBindFramebuffer(GLenum(GL_FRAMEBUFFER), next.framebuffer)
            glViewport(0, 0, GLsizei(width), GLsizei(height))
            glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[0])
            glUseProgram(temporal)
            sceneLighting.temporalView.withUnsafeBufferPointer { glUniformMatrix4fv(temporalInverse, 1, GLboolean(GL_FALSE), $0.baseAddress) }
            glUniform4f(temporalState, sceneLighting.history.valid ? 1 : 0, scene.rendering.post.taaBlend, moving ? 1 : 0, 0)
            glActiveTexture(GLenum(GL_TEXTURE0))
            glBindTexture(GLenum(GL_TEXTURE_2D), hdr.colour)
            glActiveTexture(GLenum(GL_TEXTURE1))
            glBindTexture(GLenum(GL_TEXTURE_2D), previous.colour)
            glActiveTexture(GLenum(GL_TEXTURE3))
            glBindTexture(GLenum(GL_TEXTURE_2D), temporalDepth.depth)
            glActiveTexture(GLenum(GL_TEXTURE4))
            glBindTexture(GLenum(GL_TEXTURE_2D), moving ? motion.colour : previous.colour)
            screen(temporal)
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
            glActiveTexture(GLenum(GL_TEXTURE3))
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
            glActiveTexture(GLenum(GL_TEXTURE1))
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
            glActiveTexture(GLenum(GL_TEXTURE0))
            shown = next.colour
            historyIndex = 1 - historyIndex
            clock?.mark("temporal")
        }
        if spaceWork?.finish(scene, hdr: hdr.colour, width: width, height: height, output: output) == true {
            glActiveTexture(GLenum(GL_TEXTURE2))
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
            glActiveTexture(GLenum(GL_TEXTURE0))
            return
        }
        toneOut(shown, output: output, width: width, height: height, scene: scene)
    }

    private func drawMotion(_ scene: Scene, width: Int, height: Int) -> Bool {
        let moved = scene.moved(width: width, height: height)
        scene.rememberPlaces()
        guard !moved.isEmpty, sceneLighting.history.valid, motionProgram != 0 else { return false }
        if motion.framebuffer == 0 {
            motion = makeTextured(width, height, depth: false)
            glBindFramebuffer(GLenum(GL_FRAMEBUFFER), motion.framebuffer)
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_TEXTURE_2D), temporalDepth.depth, 0)
        }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), motion.framebuffer)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        glClearColor(0, 0, 0, 0)
        glClear(GLbitfield(GL_COLOR_BUFFER_BIT))
        glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[0])
        glUseProgram(motionProgram)
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthFunc(GLenum(GL_LEQUAL))
        glDepthMask(GLboolean(GL_FALSE))
        glEnable(GLenum(GL_POLYGON_OFFSET_FILL))
        glPolygonOffset(-1, -4)
        for (item, carry) in moved {
            let found = arrays(for: item), copies = instanceWork.bind(item, eye: scene.view.position)
            guard copies > 0 else { continue }
            let draw = scene.drawConstants(item)
            glBindBuffer(GLenum(GL_UNIFORM_BUFFER), drawBuffer)
            draw.withUnsafeBytes { glBufferData(GLenum(GL_UNIFORM_BUFFER), $0.count, $0.baseAddress, GLenum(GL_STREAM_DRAW)) }
            glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 1, drawBuffer)
            carry.withUnsafeBufferPointer { glUniform4fv(motionCarry, 5, $0.baseAddress) }
            glBindVertexArray(found.array)
            glDrawElementsInstanced(GLenum(GL_TRIANGLES), GLsizei(item.indexCount), GLenum(GL_UNSIGNED_INT), nil, GLsizei(copies))
        }
        glBindVertexArray(0)
        glDisable(GLenum(GL_POLYGON_OFFSET_FILL))
        glDepthMask(GLboolean(GL_TRUE))
        glDepthFunc(GLenum(GL_LESS))
        glDisable(GLenum(GL_DEPTH_TEST))
        return true
    }

    private func restoreAfterTrace() {
        glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[0])
        glDisable(GLenum(GL_BLEND))
        glDisable(GLenum(GL_CULL_FACE))
        glDisable(GLenum(GL_SCISSOR_TEST))
        glDepthFunc(GLenum(GL_LESS))
        glDepthMask(GLboolean(GL_TRUE))
        glBindVertexArray(0)
        for unit in 0..<16 {
            glActiveTexture(GLenum(GL_TEXTURE0 + Int32(unit)))
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        }
        glActiveTexture(GLenum(GL_TEXTURE0))
    }

    private func meterExposure(_ scene: Scene, from shown: GLuint) -> GLuint {
        let settings = scene.rendering.post.exposure
        guard settings.automatic, lumaProgram != 0, exposureProgram != 0 else {
            exposureValid = false
            return 0
        }
        if lumaTarget.framebuffer == 0 {
            lumaTarget = occlusionTarget(32, 32, depth: false, format: GL_R16F, channels: GL_RED)
            exposureTargets = [occlusionTarget(1, 1, depth: false, format: GL_R32F, channels: GL_RED), occlusionTarget(1, 1, depth: false, format: GL_R32F, channels: GL_RED)]
        }
        let earlier = exposureTargets[exposureIndex], next = exposureTargets[1 - exposureIndex]
        let now = CFAbsoluteTimeGetCurrent()
        let elapsed = Float(min(max(now - exposureClock, 0), 0.25))
        exposureClock = now
        let settle = exact || !exposureValid
        glDisable(GLenum(GL_DEPTH_TEST))
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), lumaTarget.framebuffer)
        glViewport(0, 0, 32, 32)
        glActiveTexture(GLenum(GL_TEXTURE0))
        glBindTexture(GLenum(GL_TEXTURE_2D), shown)
        screen(lumaProgram)
        clock?.mark("exposure luma")
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), next.framebuffer)
        glViewport(0, 0, 1, 1)
        glUseProgram(exposureProgram)
        let meter: [[Float]] = [[settings.target, settings.minimum, settings.maximum, settings.compensation],
                                [settings.lowPercent, settings.highPercent, 0, 0],
                                [elapsed, settings.speedUp, settings.speedDown, settle ? 1 : 0]]
        for (location, values) in zip(meterLocations, meter) { glUniform4f(location, values[0], values[1], values[2], values[3]) }
        glBindTexture(GLenum(GL_TEXTURE_2D), lumaTarget.colour)
        glActiveTexture(GLenum(GL_TEXTURE1))
        glBindTexture(GLenum(GL_TEXTURE_2D), earlier.colour)
        screen(exposureProgram)
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glActiveTexture(GLenum(GL_TEXTURE0))
        clock?.mark("exposure")
        exposureIndex = 1 - exposureIndex
        exposureValid = true
        return next.colour
    }

    private func toneOut(_ shown: GLuint, output: GLuint, width: Int, height: Int, scene: Scene) {
        let metered = meterExposure(scene, from: shown)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), output)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        glBindBufferBase(GLenum(GL_UNIFORM_BUFFER), 0, frameBuffers[0])
        glActiveTexture(GLenum(GL_TEXTURE0))
        glBindTexture(GLenum(GL_TEXTURE_2D), shown)
        glActiveTexture(GLenum(GL_TEXTURE4))
        glBindTexture(GLenum(GL_TEXTURE_2D), metered != 0 ? metered : shown)
        glActiveTexture(GLenum(GL_TEXTURE0))
        glUseProgram(tone)
        glUniform4f(toneExposureLocation, metered != 0 ? 1 : 0, 0, 0, 0)
        screen(tone)
        glActiveTexture(GLenum(GL_TEXTURE4))
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glActiveTexture(GLenum(GL_TEXTURE0))
        clock?.mark("tone")
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glActiveTexture(GLenum(GL_TEXTURE2))
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        glActiveTexture(GLenum(GL_TEXTURE0))
    }
}
