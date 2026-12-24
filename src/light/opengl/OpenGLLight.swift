import Foundation
import NumenLightCore
import OpenGL.GL3

public final class OpenGLLight {
    public var mark: ((String) -> Void)?
    public private(set) var width = 0
    public private(set) var height = 0
    public private(set) var milliseconds: Double = 0
    public private(set) var display: GLuint = 0

    private var programs: [Int: GLuint] = [:]
    private var data: [Int: (texture: GLuint, rows: Int)] = [:]
    private var targets: [String: GLuint] = [:]
    private var fixed: [String: (width: Int, height: Int, format: GLint)] = [:]
    private var fullDepth: GLuint = 0
    private var fullDepthSize = (0, 0)
    private var traceHistory = false
    private var probesValid = false
    private static let localUnit: Int32 = 14
    private static let opennessUnit: Int32 = 16
    private static let cubeUnit: Int32 = 13
    private var framebuffer: GLuint = 0
    private var depth: GLuint = 0
    private var sunDepth: GLuint = 0
    private var depthSize = (0, 0)
    private var vertexArray: GLuint = 0
    private var topology: UInt64 = .max
    private var geometry: UInt64 = .max
    private var history = false
    private var lastMode: LightMode?
    private static let textureWidth = 4096
    private static let scratchUnit: Int32 = 15
    private static let halves: Set<String> = ["beauty", "tColour", "tMoments", "history", "historyMoments", "workA", "workB"]
    private static let sceneSamplers = ["nodeTexture", "triangleTexture", "normalTexture", "instanceTexture", "materialTexture", "lightTexture"]

    public init?() {
        guard program(.Path) != nil, program(.Gbuffer) != nil else { return nil }
        glGenFramebuffers(1, &framebuffer)
        glGenVertexArrays(1, &vertexArray)
    }

    deinit {
        for (_, p) in programs { glDeleteProgram(p) }
        for (_, d) in data { var t = d.texture; glDeleteTextures(1, &t) }
        for (_, t) in targets { var v = t; glDeleteTextures(1, &v) }
        glDeleteFramebuffers(1, &framebuffer)
        if depth != 0 { glDeleteRenderbuffers(1, &depth) }
        glDeleteVertexArrays(1, &vertexArray)
    }

    private static func compile(_ stage: GLenum, _ source: String) -> GLuint? {
        let shader = glCreateShader(stage)
        source.withCString { text in
            var pointer: UnsafePointer<GLchar>? = text
            glShaderSource(shader, 1, &pointer, nil)
        }
        glCompileShader(shader)
        var compiled: GLint = 0
        glGetShaderiv(shader, GLenum(GL_COMPILE_STATUS), &compiled)
        if compiled == 0 {
            var length: GLint = 0
            glGetShaderiv(shader, GLenum(GL_INFO_LOG_LENGTH), &length)
            var log = [GLchar](repeating: 0, count: Int(max(length, 1)))
            glGetShaderInfoLog(shader, length, nil, &log)
            let text = String(decoding: log.map { UInt8(bitPattern: $0) }.prefix(while: { $0 != 0 }), as: UTF8.self)
            FileHandle.standardError.write("light: an OpenGL shader did not compile: \(text)\n".data(using: .utf8)!)
            glDeleteShader(shader)
            return nil
        }
        return shader
    }

    private func program(_ pass: numen.light.Pass) -> GLuint? {
        let key = Int(pass.rawValue)
        if let found = programs[key] { return found }
        guard let vertex = Self.compile(GLenum(GL_VERTEX_SHADER), String(numen.light.openglVertexSource(pass))),
              let fragment = Self.compile(GLenum(GL_FRAGMENT_SHADER), String(numen.light.openglFragmentSource(pass))) else { return nil }
        let made = glCreateProgram()
        glAttachShader(made, vertex)
        glAttachShader(made, fragment)
        glLinkProgram(made)
        glDeleteShader(vertex)
        glDeleteShader(fragment)
        var linked: GLint = 0
        glGetProgramiv(made, GLenum(GL_LINK_STATUS), &linked)
        guard linked != 0 else {
            FileHandle.standardError.write("light: an OpenGL program did not link\n".data(using: .utf8)!)
            glDeleteProgram(made)
            return nil
        }
        programs[key] = made
        return made
    }

    private func upload(_ slot: Int, _ block: numen.light.Block) {
        let texels = max(Int(block.count), 1)
        let rows = (texels + Self.textureWidth - 1) / Self.textureWidth
        var entry = data[slot] ?? (0, 0)
        if entry.texture == 0 {
            glGenTextures(1, &entry.texture)
        }
        glActiveTexture(GLenum(GL_TEXTURE0 + Self.scratchUnit))
        glBindTexture(GLenum(GL_TEXTURE_2D), entry.texture)
        if entry.rows < rows {
            glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_NEAREST)
            glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_NEAREST)
            glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA32F, GLsizei(Self.textureWidth), GLsizei(rows), 0, GLenum(GL_RGBA), GLenum(GL_FLOAT), nil)
            entry.rows = rows
        }
        if let pointer = block.data, block.count > 0 {
            let count = Int(block.count)
            let full = count / Self.textureWidth
            if full > 0 {
                glTexSubImage2D(GLenum(GL_TEXTURE_2D), 0, 0, 0, GLsizei(Self.textureWidth), GLsizei(full), GLenum(GL_RGBA), GLenum(GL_FLOAT), pointer)
            }
            let rest = count - full * Self.textureWidth
            if rest > 0 {
                glTexSubImage2D(GLenum(GL_TEXTURE_2D), 0, 0, GLint(full), GLsizei(rest), 1, GLenum(GL_RGBA), GLenum(GL_FLOAT),
                                pointer + full * Self.textureWidth * 4)
            }
        }
        data[slot] = entry
    }

    private func sized(_ name: String, _ w: Int, _ h: Int, _ format: GLint) -> GLuint {
        if let made = fixed[name], made.width == w, made.height == h, made.format == format, let found = targets[name] { return found }
        if var old = targets[name] { glDeleteTextures(1, &old) }
        var t: GLuint = 0
        glGenTextures(1, &t)
        glActiveTexture(GLenum(GL_TEXTURE0 + Self.scratchUnit))
        glBindTexture(GLenum(GL_TEXTURE_2D), t)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_CLAMP_TO_EDGE)
        glTexImage2D(GLenum(GL_TEXTURE_2D), 0, format, GLsizei(w), GLsizei(h), 0, GLenum(GL_RGBA), GLenum(GL_FLOAT), nil)
        targets[name] = t
        fixed[name] = (w, h, format)
        return t
    }

    private func target(_ name: String) -> GLuint {
        if let found = targets[name] { return found }
        var t: GLuint = 0
        glGenTextures(1, &t)
        glActiveTexture(GLenum(GL_TEXTURE0 + Self.scratchUnit))
        glBindTexture(GLenum(GL_TEXTURE_2D), t)
        let filter = name == "display" ? GL_LINEAR : GL_NEAREST
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), filter)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), filter)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_CLAMP_TO_EDGE)
        if name == "display" {
            glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA8, GLsizei(width), GLsizei(height), 0, GLenum(GL_RGBA), GLenum(GL_UNSIGNED_BYTE), nil)
        } else if Self.halves.contains(name) {
            glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA16F, GLsizei(width), GLsizei(height), 0, GLenum(GL_RGBA), GLenum(GL_FLOAT), nil)
        } else {
            glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA32F, GLsizei(width), GLsizei(height), 0, GLenum(GL_RGBA), GLenum(GL_FLOAT), nil)
        }
        targets[name] = t
        return t
    }

    private func resize(_ w: Int, _ h: Int) {
        guard w != width || h != height else { return }
        for (name, t) in targets where fixed[name] == nil {
            var v = t
            glDeleteTextures(1, &v)
            targets[name] = nil
        }
        width = w
        height = h
        history = false
    }

    private func swap(_ a: String, _ b: String) {
        let t = target(a)
        targets[a] = target(b)
        targets[b] = t
    }

    private func bindScene(_ program: GLuint, _ world: World) {
        for (i, name) in Self.sceneSamplers.enumerated() {
            let location = glGetUniformLocation(program, name)
            guard location >= 0 else { continue }
            glActiveTexture(GLenum(GL_TEXTURE0 + Int32(i)))
            glBindTexture(GLenum(GL_TEXTURE_2D), data[i]?.texture ?? 0)
            glUniform1i(location, GLint(i))
        }
        let open = glGetUniformLocation(program, "opennessTexture")
        if open >= 0 {
            glActiveTexture(GLenum(GL_TEXTURE0 + Self.opennessUnit))
            glBindTexture(GLenum(GL_TEXTURE_2D), data[13]?.texture ?? 0)
            glUniform1i(open, GLint(Self.opennessUnit))
        }
        let local = glGetUniformLocation(program, "localTexture")
        if local >= 0 {
            glActiveTexture(GLenum(GL_TEXTURE0 + Self.localUnit))
            glBindTexture(GLenum(GL_TEXTURE_2D), data[12]?.texture ?? 0)
            glUniform1i(local, GLint(Self.localUnit))
        }
        let frame = numen.light.frameOf(world)
        if let pointer = frame.data {
            glUniform4fv(glGetUniformLocation(program, "frame"), GLsizei(frame.count), pointer)
        }
    }

    private func pass(_ which: numen.light.Pass, _ world: World, inputs: [(String, String)], outputs: [String],
                      floats: [(String, [Float])] = [], integers: [(String, Int32)] = [], banded: Bool = false, size: (Int, Int)? = nil,
                      cube: GLuint? = nil) {
        guard let p = program(which) else { return }
        glUseProgram(p)
        bindScene(p, world)
        if let cube {
            let location = glGetUniformLocation(p, "environmentCube")
            if location >= 0 {
                glActiveTexture(GLenum(GL_TEXTURE0 + Self.cubeUnit))
                glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), cube)
                glUniform1i(location, GLint(Self.cubeUnit))
            }
        }
        let (width, height) = size ?? (self.width, self.height)
        for (i, input) in inputs.enumerated() {
            let location = glGetUniformLocation(p, input.0)
            guard location >= 0 else { continue }
            let texture = target(input.1)
            glActiveTexture(GLenum(GL_TEXTURE0 + Int32(6 + i)))
            glBindTexture(GLenum(GL_TEXTURE_2D), texture)
            glUniform1i(location, GLint(6 + i))
        }
        for (name, values) in floats { glUniform4fv(glGetUniformLocation(p, name), 1, values) }
        for (name, value) in integers { glUniform1i(glGetUniformLocation(p, name), value) }
        if size != nil { glUniform2i(glGetUniformLocation(p, "fullSize"), GLint(width), GLint(height)) }
        attach(outputs)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        glDisable(GLenum(GL_DEPTH_TEST))
        glDisable(GLenum(GL_BLEND))
        glBindVertexArray(vertexArray)
        guard banded, height > OpenGLLight.bandRows(width) else {
            glDrawArrays(GLenum(GL_TRIANGLES), 0, 3)
            return
        }
        let rows = OpenGLLight.bandRows(width)
        glEnable(GLenum(GL_SCISSOR_TEST))
        var y = 0
        while y < height {
            glScissor(0, GLint(y), GLsizei(width), GLsizei(min(rows, height - y)))
            glDrawArrays(GLenum(GL_TRIANGLES), 0, 3)
            glFlush()
            y += rows
        }
        glDisable(GLenum(GL_SCISSOR_TEST))
    }

    static func bandRows(_ width: Int) -> Int { max(16, 65536 / max(width, 1)) }

    private func attach(_ outputs: [String], depthBuffer: Bool = false) {
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), framebuffer)
        for i in 0..<8 {
            let texture: GLuint = i < outputs.count ? target(outputs[i]) : 0
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0 + Int32(i)), GLenum(GL_TEXTURE_2D), texture, 0)
        }
        if depthBuffer {
            if depth == 0 { glGenRenderbuffers(1, &depth) }
            if depthSize != (width, height) {
                glBindRenderbuffer(GLenum(GL_RENDERBUFFER), depth)
                glRenderbufferStorage(GLenum(GL_RENDERBUFFER), GLenum(GL_DEPTH_COMPONENT32F), GLsizei(width), GLsizei(height))
                depthSize = (width, height)
            }
        }
        glFramebufferRenderbuffer(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_RENDERBUFFER), depthBuffer ? depth : 0)
        var buffers = (0..<outputs.count).map { GLenum(GL_COLOR_ATTACHMENT0 + Int32($0)) }
        glDrawBuffers(GLsizei(buffers.count), &buffers)
    }

    private func drawSun(_ world: World) {
        let size = Int(numen.light.kSunMapSize)
        let map = sized("sun.map", size, size, GL_R32F)
        guard let p = program(.SunShadow) else { return }
        glUseProgram(p)
        bindScene(p, world)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), framebuffer)
        glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), map, 0)
        for i in 1..<8 {
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0 + Int32(i)), GLenum(GL_TEXTURE_2D), 0, 0)
        }
        if sunDepth == 0 {
            glGenRenderbuffers(1, &sunDepth)
            glBindRenderbuffer(GLenum(GL_RENDERBUFFER), sunDepth)
            glRenderbufferStorage(GLenum(GL_RENDERBUFFER), GLenum(GL_DEPTH_COMPONENT32F), GLsizei(size), GLsizei(size))
        }
        glFramebufferRenderbuffer(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_RENDERBUFFER), sunDepth)
        var buffers = [GLenum(GL_COLOR_ATTACHMENT0)]
        glDrawBuffers(1, &buffers)
        glViewport(0, 0, GLsizei(size), GLsizei(size))
        var clear: [Float] = [1, 1, 1, 1]
        glClearBufferfv(GLenum(GL_COLOR), 0, &clear)
        var one: Float = 1
        glClearBufferfv(GLenum(GL_DEPTH), 0, &one)
        let frame = numen.light.frameOf(world)
        let on = frame.data.map { $0[(Int(numen.light.kFrameSunShadow) + 3) * 4 + 2] > 0.5 } ?? false
        if on {
            glEnable(GLenum(GL_DEPTH_TEST))
            glDepthFunc(GLenum(GL_LESS))
            glDepthMask(GLboolean(GL_TRUE))
            glDisable(GLenum(GL_CULL_FACE))
            glDisable(GLenum(GL_BLEND))
            glBindVertexArray(vertexArray)
            let location = glGetUniformLocation(p, "instanceIndex")
            let block = numen.light.instancesOf(world)
            if let data = block.data {
                for i in 0..<Int(world.packedInstanceCount()) {
                    let info = data + (i * Int(numen.light.kInstanceTexels) + 9) * 4
                    let first = Int(info[1]), count = Int(info[2])
                    if count == 0 || (Int(info[5]) & 1) == 0 { continue }
                    glUniform1i(location, GLint(i))
                    glDrawArrays(GLenum(GL_TRIANGLES), GLint(first * 3), GLsizei(count * 3))
                }
            }
            glDisable(GLenum(GL_DEPTH_TEST))
        }
        glViewport(0, 0, GLsizei(width), GLsizei(height))
    }

    private func rasterize(_ world: World) {
        guard let p = program(.Gbuffer) else { return }
        glUseProgram(p)
        bindScene(p, world)
        attach(["g0", "g1", "g2", "g3"], depthBuffer: true)
        glViewport(0, 0, GLsizei(width), GLsizei(height))
        var clears: [[Float]] = [[0, 0, 0, -1], [0, 0, 0, -1], [-1e4, -1e4, 0, 0], [1, 1, 1, 0]]
        for i in 0..<4 { glClearBufferfv(GLenum(GL_COLOR), GLint(i), &clears[i]) }
        var one: Float = 1
        glClearBufferfv(GLenum(GL_DEPTH), 0, &one)
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthFunc(GLenum(GL_LESS))
        glDepthMask(GLboolean(GL_TRUE))
        glDisable(GLenum(GL_CULL_FACE))
        glBindVertexArray(vertexArray)
        let location = glGetUniformLocation(p, "instanceIndex")
        let block = numen.light.instancesOf(world)
        if let data = block.data {
            for i in 0..<Int(world.packedInstanceCount()) {
                let info = data + (i * Int(numen.light.kInstanceTexels) + 9) * 4
                let first = Int(info[1]), count = Int(info[2])
                if count == 0 || info[6] > 0.5 { continue }
                glUniform1i(location, GLint(i))
                glDrawArrays(GLenum(GL_TRIANGLES), GLint(first * 3), GLsizei(count * 3))
            }
        }
        glDisable(GLenum(GL_DEPTH_TEST))
    }

    public func render(_ world: World, wait: Bool = false) {
        let started = Date()
        let frame = numen.light.frameOf(world)
        guard let values = frame.data else { return }
        resize(Int(values[2 * 4 + 3]), Int(values[3 * 4 + 3]))
        if world.topologyVersion() != topology || world.geometryVersion() != geometry {
            upload(0, numen.light.nodesOf(world))
            upload(1, numen.light.trianglesOf(world))
            upload(2, numen.light.normalsOf(world))
            upload(3, numen.light.instancesOf(world))
            upload(5, numen.light.lightsOf(world))
            upload(13, numen.light.opennessOf(world))
            topology = world.topologyVersion()
            geometry = world.geometryVersion()
        }
        upload(4, numen.light.materialsOf(world))
        upload(12, numen.light.localsOf(world))
        let mode = LightMode(world.settings.mode)
        if mode != lastMode || values[28 * 4 + 2] < 0.5 { history = false }
        lastMode = mode
        let index = Int(values[10 * 4])
        switch mode {
        case .path:
            pass(.Path, world, inputs: [("accumulated", "accumA")], outputs: ["accumB", "beauty", "g0", "g1", "g2", "g3"], banded: true)
            swap("accumA", "accumB")
        case .hybrid:
            rasterize(world)
            pass(.Hybrid, world, inputs: [("g0", "g0"), ("g1", "g1"), ("g2", "g2"), ("g3", "g3")], outputs: ["beauty"], banded: true)
        case .raster:
            rasterize(world)
            drawSun(world)
            pass(.Raster, world, inputs: [("g0", "g0"), ("g1", "g1"), ("g2", "g2"), ("g3", "g3"), ("sunMap", "sun.map")], outputs: ["beauty"])
        }
        let denoise = values[30 * 4] > 0.5 && (mode == .hybrid || (mode == .path && Float(index + 1) < values[30 * 4 + 1]))
        if denoise {
            pass(.Temporal, world, inputs: [("beauty", "beauty"), ("g0", "g0"), ("g1", "g1"), ("g2", "g2"), ("g3", "g3"), ("pg0", "pg0"), ("pg1", "pg1"),
                                            ("history", "history"), ("historyMoments", "historyMoments")],
                 outputs: ["tColour", "tMoments"], floats: [("control", [history ? 1 : 0, 0.2, 0, 0])])
            pass(.Variance, world, inputs: [("colour", "tColour"), ("moments", "tMoments"), ("g0", "g0"), ("g1", "g1")], outputs: ["workA"])
            for i in 0..<5 {
                pass(.Atrous, world, inputs: [("colour", "workA"), ("g0", "g0"), ("g1", "g1"), ("temporal", "tColour")],
                     outputs: i == 0 ? ["workB", "history"] : ["workB"], integers: [("spacing", Int32(1 << i))])
                swap("workA", "workB")
            }
            swap("tMoments", "historyMoments")
            history = true
        } else {
            history = false
        }
        pass(.Composite, world, inputs: [("filtered", "workA"), ("beauty", "beauty"), ("g3", "g3")], outputs: ["linear", "display"],
             integers: [("denoised", denoise ? 1 : 0)])
        if denoise {
            swap("g0", "pg0")
            swap("g1", "pg1")
        }
        display = target("display")
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        if wait { glFinish() }
        milliseconds = Date().timeIntervalSince(started) * 1000
    }

    public func present(framebuffer target: GLuint, width w: Int, height h: Int) {
        guard let p = program(.Blit) else { return }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), target)
        glViewport(0, 0, GLsizei(w), GLsizei(h))
        glUseProgram(p)
        glActiveTexture(GLenum(GL_TEXTURE0))
        glBindTexture(GLenum(GL_TEXTURE_2D), display)
        glUniform1i(glGetUniformLocation(p, "image"), 0)
        glUniform2f(glGetUniformLocation(p, "viewport"), GLfloat(w), GLfloat(h))
        glDisable(GLenum(GL_DEPTH_TEST))
        glBindVertexArray(vertexArray)
        glDrawArrays(GLenum(GL_TRIANGLES), 0, 3)
    }

    public func read(_ name: String = "linear") -> [Float] {
        guard let t = targets[name], name != "display" else { return [] }
        let (width, height) = fixed[name].map { ($0.width, $0.height) } ?? (self.width, self.height)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), framebuffer)
        glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), t, 0)
        glReadBuffer(GLenum(GL_COLOR_ATTACHMENT0))
        var bytes = [Float](repeating: 0, count: width * height * 4)
        glReadPixels(0, 0, GLsizei(width), GLsizei(height), GLenum(GL_RGBA), GLenum(GL_FLOAT), &bytes)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        var flipped = [Float](repeating: 0, count: bytes.count)
        let row = width * 4
        for y in 0..<height {
            let from = (height - 1 - y) * row
            flipped[(y * row)..<(y * row + row)] = bytes[from..<(from + row)]
        }
        return flipped
    }

    public func trace(_ world: World, rays: [Float]) -> (hits: [Float], milliseconds: Double) {
        let count = rays.count / 8
        guard count > 0, let p = program(.Rays) else { return ([], 0) }
        if world.topologyVersion() != topology || world.geometryVersion() != geometry {
            upload(0, numen.light.nodesOf(world))
            upload(1, numen.light.trianglesOf(world))
            upload(2, numen.light.normalsOf(world))
            upload(3, numen.light.instancesOf(world))
            upload(5, numen.light.lightsOf(world))
            upload(13, numen.light.opennessOf(world))
            upload(4, numen.light.materialsOf(world))
            topology = world.topologyVersion()
            geometry = world.geometryVersion()
        }
        let w = 1024
        let h = (count + w - 1) / w
        var origins = [Float](repeating: 0, count: w * h * 4)
        var directions = [Float](repeating: 0, count: w * h * 4)
        for i in 0..<count {
            for k in 0..<4 {
                origins[i * 4 + k] = rays[i * 8 + k]
                directions[i * 4 + k] = rays[i * 8 + 4 + k]
            }
        }
        let saved = (width, height)
        resize(w, h)
        func make(_ name: String, _ values: [Float]?) {
            let t = target(name)
            glActiveTexture(GLenum(GL_TEXTURE0 + Self.scratchUnit))
            glBindTexture(GLenum(GL_TEXTURE_2D), t)
            if let values {
                glTexSubImage2D(GLenum(GL_TEXTURE_2D), 0, 0, 0, GLsizei(w), GLsizei(h), GLenum(GL_RGBA), GLenum(GL_FLOAT), values)
            }
        }
        make("rayOrigins", origins)
        make("rayDirections", directions)
        glFinish()
        let started = Date()
        glUseProgram(p)
        bindScene(p, world)
        attach(["hits", "bary"])
        for (i, name) in ["rayOrigins", "rayDirections"].enumerated() {
            let texture = target(name)
            glActiveTexture(GLenum(GL_TEXTURE0 + Int32(6 + i)))
            glBindTexture(GLenum(GL_TEXTURE_2D), texture)
            glUniform1i(glGetUniformLocation(p, name), GLint(6 + i))
        }
        glViewport(0, 0, GLsizei(w), GLsizei(h))
        glBindVertexArray(vertexArray)
        glDrawArrays(GLenum(GL_TRIANGLES), 0, 3)
        glFinish()
        let ms = Date().timeIntervalSince(started) * 1000
        var hits = [Float](repeating: 0, count: w * h * 4)
        var bary = [Float](repeating: 0, count: w * h * 4)
        glReadBuffer(GLenum(GL_COLOR_ATTACHMENT0))
        glReadPixels(0, 0, GLsizei(w), GLsizei(h), GLenum(GL_RGBA), GLenum(GL_FLOAT), &hits)
        glReadBuffer(GLenum(GL_COLOR_ATTACHMENT1))
        glReadPixels(0, 0, GLsizei(w), GLsizei(h), GLenum(GL_RGBA), GLenum(GL_FLOAT), &bary)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        var out = [Float](repeating: 0, count: count * 8)
        for i in 0..<count {
            for k in 0..<4 {
                out[i * 8 + k] = hits[i * 4 + k]
                out[i * 8 + 4 + k] = bary[i * 4 + k]
            }
        }
        resize(saved.0, saved.1)
        return (out, ms)
    }

    public struct Traced {
        public let shade: GLuint
        public let indirect: GLuint
        public let reflection: GLuint
    }

    private func fill(_ name: String, _ value: [Float]) {
        attach([name])
        var v = value
        glClearBufferfv(GLenum(GL_COLOR), 0, &v)
    }

    private func rasterizeGuide(_ world: World, width w: Int, height h: Int) {
        guard let p = program(.TraceGuide) else { return }
        glUseProgram(p)
        bindScene(p, world)
        let guide = sized("full.guide", w, h, GL_RGBA32F)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), framebuffer)
        glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), guide, 0)
        for i in 1..<8 {
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0 + Int32(i)), GLenum(GL_TEXTURE_2D), 0, 0)
        }
        if fullDepth == 0 { glGenRenderbuffers(1, &fullDepth) }
        if fullDepthSize != (w, h) {
            glBindRenderbuffer(GLenum(GL_RENDERBUFFER), fullDepth)
            glRenderbufferStorage(GLenum(GL_RENDERBUFFER), GLenum(GL_DEPTH_COMPONENT32F), GLsizei(w), GLsizei(h))
            fullDepthSize = (w, h)
        }
        glFramebufferRenderbuffer(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_RENDERBUFFER), fullDepth)
        var buffers = [GLenum(GL_COLOR_ATTACHMENT0)]
        glDrawBuffers(1, &buffers)
        glViewport(0, 0, GLsizei(w), GLsizei(h))
        var clear: [Float] = [0, 0, 0, -1]
        glClearBufferfv(GLenum(GL_COLOR), 0, &clear)
        var one: Float = 1
        glClearBufferfv(GLenum(GL_DEPTH), 0, &one)
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthFunc(GLenum(GL_LESS))
        glDepthMask(GLboolean(GL_TRUE))
        glDisable(GLenum(GL_CULL_FACE))
        glDisable(GLenum(GL_BLEND))
        glBindVertexArray(vertexArray)
        let location = glGetUniformLocation(p, "instanceIndex")
        let block = numen.light.instancesOf(world)
        if let data = block.data {
            for i in 0..<Int(world.packedInstanceCount()) {
                let info = data + (i * Int(numen.light.kInstanceTexels) + 9) * 4
                let first = Int(info[1]), count = Int(info[2])
                if count == 0 || info[6] > 0.5 { continue }
                glUniform1i(location, GLint(i))
                glDrawArrays(GLenum(GL_TRIANGLES), GLint(first * 3), GLsizei(count * 3))
            }
        }
        glDisable(GLenum(GL_DEPTH_TEST))
        glFramebufferRenderbuffer(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_RENDERBUFFER), 0)
    }

    private func denoiseSignal(_ world: World, _ signal: String, passes: Int) -> String {
        pass(.Temporal, world, inputs: [("beauty", signal), ("g0", "g0"), ("g1", "g1"), ("g2", "g2"), ("g3", "white"), ("pg0", "pg0"), ("pg1", "pg1"),
                                        ("history", signal + ".history"), ("historyMoments", signal + ".historyMoments")],
             outputs: [signal + ".tColour", signal + ".tMoments"], floats: [("control", [traceHistory ? 1 : 0, 0.1, 0, 0])])
        pass(.Variance, world, inputs: [("colour", signal + ".tColour"), ("moments", signal + ".tMoments"), ("g0", "g0"), ("g1", "g1")],
             outputs: [signal + ".workA"])
        for i in 0..<passes {
            pass(.Atrous, world, inputs: [("colour", signal + ".workA"), ("g0", "g0"), ("g1", "g1"), ("temporal", signal + ".tColour")],
                 outputs: i == 0 ? [signal + ".workB", signal + ".history"] : [signal + ".workB"], integers: [("spacing", Int32(1 << i))])
            swap(signal + ".workA", signal + ".workB")
        }
        if passes == 0 { swap(signal + ".tColour", signal + ".history") }
        swap(signal + ".tMoments", signal + ".historyMoments")
        return passes == 0 ? signal + ".history" : signal + ".workA"
    }

    private func uploadScene(_ world: World) {
        if world.topologyVersion() != topology || world.geometryVersion() != geometry {
            upload(0, numen.light.nodesOf(world))
            upload(1, numen.light.trianglesOf(world))
            upload(2, numen.light.normalsOf(world))
            upload(3, numen.light.instancesOf(world))
            upload(5, numen.light.lightsOf(world))
            upload(13, numen.light.opennessOf(world))
            topology = world.topologyVersion()
            geometry = world.geometryVersion()
        }
        upload(4, numen.light.materialsOf(world))
        upload(12, numen.light.localsOf(world))
    }

    public func traceScene(_ world: World, fullWidth: Int, fullHeight: Int, environment: GLuint) -> Traced? {
        let frame = numen.light.frameOf(world)
        guard let values = frame.data else { return nil }
        let w = Int(values[2 * 4 + 3]), h = Int(values[3 * 4 + 3])
        if w != width || h != height || values[28 * 4 + 2] < 0.5 { traceHistory = false }
        if values[28 * 4 + 2] < 0.5 { probesValid = false }
        resize(w, h)
        uploadScene(world)
        let flags = (values[31 * 4], values[31 * 4 + 1], values[31 * 4 + 2], values[31 * 4 + 3])
        rasterize(world)
        fill("white", [1, 1, 1, 1])
        mark?("trace.gbuffer")
        let rays = (Int(numen.light.kProbeRays), Int(numen.light.kProbeCount))
        let texels = (Int(numen.light.kProbeTexels), Int(numen.light.kProbeCount))
        _ = sized("probes", texels.0, texels.1, GL_RGBA32F)
        _ = sized("probesNext", texels.0, texels.1, GL_RGBA32F)
        _ = sized("probeRays", rays.0, rays.1, GL_RGBA32F)
        if flags.2 > 0.5 {
            if !probesValid {
                fill("probes", [0, 0, 0, 0])
                probesValid = true
            }
            pass(.ProbeRays, world, inputs: [("probes", "probes")], outputs: ["probeRays"], size: rays, cube: environment)
            pass(.ProbeUpdate, world, inputs: [("rays", "probeRays"), ("previous", "probes")], outputs: ["probesNext"], size: texels)
            swap("probes", "probesNext")
            mark?("trace.probes")
        }
        pass(.Trace, world, inputs: [("g0", "g0"), ("g1", "g1"), ("g3", "g3"), ("probes", "probes")],
             outputs: ["t.shade", "t.indirect", "t.reflection", "t.weights"], banded: true, cube: environment)
        if values[37 * 4] > 1.5 || values[37 * 4 + 1] > 1.5 || values[37 * 4 + 2] > 1.5 {
            pass(.FillSkipped, world, inputs: [("shade", "t.shade"), ("indirect", "t.indirect"), ("reflection", "t.reflection"), ("g0", "g0"), ("g1", "g1")],
                 outputs: ["f.shade", "f.indirect", "f.reflection"])
            swap("t.shade", "f.shade")
            swap("t.indirect", "f.indirect")
            swap("t.reflection", "f.reflection")
        }
        mark?("trace.rays")
        let denoise = values[30 * 4] > 0.5
        var shade = "t.shade", indirect = "t.indirect", reflection = "t.reflection"
        if denoise {
            if flags.0 > 0.5 || flags.1 > 0.5 { shade = denoiseSignal(world, "t.shade", passes: 1) }
            if flags.2 > 0.5 { indirect = denoiseSignal(world, "t.indirect", passes: 2) }
            if flags.3 > 0.5 { reflection = denoiseSignal(world, "t.reflection", passes: 1) }
            swap("g0", "pg0")
            swap("g1", "pg1")
            traceHistory = true
            mark?("trace.denoise")
        } else {
            traceHistory = false
        }
        let lowG0 = denoise ? "pg0" : "g0", lowG1 = denoise ? "pg1" : "g1"
        rasterizeGuide(world, width: fullWidth, height: fullHeight)
        let outShade = sized("out.shade", fullWidth, fullHeight, GL_RGBA16F)
        let outIndirect = sized("out.indirect", fullWidth, fullHeight, GL_RGBA16F)
        let outReflection = sized("out.reflection", fullWidth, fullHeight, GL_RGBA16F)
        pass(.Resolve, world, inputs: [("guideFull", "full.guide"), ("g0", lowG0), ("g1", lowG1), ("shade", shade), ("indirect", indirect),
                                       ("reflection", reflection), ("weights", "t.weights")],
             outputs: ["out.shade", "out.indirect", "out.reflection"], size: (fullWidth, fullHeight))
        mark?("trace.resolve")
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        return Traced(shade: outShade, indirect: outIndirect, reflection: outReflection)
    }

    public func path(_ world: World, into target: GLuint, width w: Int, height h: Int) {
        render(world)
        glBindFramebuffer(GLenum(GL_READ_FRAMEBUFFER), framebuffer)
        glFramebufferTexture2D(GLenum(GL_READ_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), self.target("linear"), 0)
        glReadBuffer(GLenum(GL_COLOR_ATTACHMENT0))
        glBindFramebuffer(GLenum(GL_DRAW_FRAMEBUFFER), target)
        glBlitFramebuffer(0, 0, GLsizei(width), GLsizei(height), 0, 0, GLsizei(w), GLsizei(h), GLbitfield(GL_COLOR_BUFFER_BIT), GLenum(GL_NEAREST))
        mark?("trace.path")
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
    }
}
