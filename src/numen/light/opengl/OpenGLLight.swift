import Foundation
import NumenLightCore
import OpenGL.GL3

public final class OpenGLLight {
    public private(set) var width = 0
    public private(set) var height = 0
    public private(set) var milliseconds: Double = 0
    public private(set) var display: GLuint = 0

    private var programs: [Int: GLuint] = [:]
    private var data: [Int: (texture: GLuint, rows: Int)] = [:]
    private var targets: [String: GLuint] = [:]
    private var framebuffer: GLuint = 0
    private var depth: GLuint = 0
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
        for (_, t) in targets { var v = t; glDeleteTextures(1, &v) }
        targets = [:]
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
        let frame = numen.light.frameOf(world)
        if let pointer = frame.data {
            glUniform4fv(glGetUniformLocation(program, "frame"), GLsizei(frame.count), pointer)
        }
    }

    private func pass(_ which: numen.light.Pass, _ world: World, inputs: [(String, String)], outputs: [String],
                      floats: [(String, [Float])] = [], integers: [(String, Int32)] = [], banded: Bool = false) {
        guard let p = program(which) else { return }
        glUseProgram(p)
        bindScene(p, world)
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
                if count == 0 { continue }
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
            topology = world.topologyVersion()
            geometry = world.geometryVersion()
        }
        upload(4, numen.light.materialsOf(world))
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
            pass(.Raster, world, inputs: [("g0", "g0"), ("g1", "g1"), ("g2", "g2"), ("g3", "g3")], outputs: ["beauty"])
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
}
