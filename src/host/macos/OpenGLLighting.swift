import Foundation
import NumenRender
import OpenGL.GL3

final class OpenGLLighting {
    static let albedoUnit: Int32 = 16
    static let environmentUnit: Int32 = 20
    static let bufferUnit: Int32 = 22
    static let localUnit: Int32 = 25
    static let shadowDataUnit: Int32 = 26
    static let tracedUnit: Int32 = 27
    static let occlusionUnit: Int32 = 31

    private var bake: GLuint = 0
    private var filter: GLuint = 0
    private var irradiance: GLuint = 0
    private(set) var caster: GLuint = 0
    private var bakeFace: GLint = -1
    private var filterFace: GLint = -1
    private var irradianceFace: GLint = -1
    private(set) var casterMatrix: GLint = -1
    private var framebuffer: GLuint = 0
    private var cascadeFramebuffer: GLuint = 0
    private var localFramebuffer: GLuint = 0
    private var emptyArray: GLuint = 0
    private(set) var sky: GLuint = 0
    private(set) var environment: GLuint = 0
    private(set) var irradianceMap: GLuint = 0
    private(set) var levels = 0
    private var size = 0
    private(set) var cascadeAtlas: GLuint = 0
    private var cascadeSize = 0
    private(set) var localAtlas: GLuint = 0
    private var localSize = 0
    private var hasLocal = false
    private var white: GLuint = 0
    var traced: TracedFrame<GLuint>?
    var occlusion: GLuint = 0
    private var emptyCube: GLuint = 0
    private var emptyDepth: GLuint = 0
    private var buffers: [GLuint] = [0, 0, 0, 0]
    private var bufferTextures: [GLuint] = [0, 0, 0, 0]
    private var textures: [ObjectIdentifier: (owner: Weak, name: GLuint)] = [:]

    final class Weak {
        weak var value: AnyObject?
        init(_ value: AnyObject) { self.value = value }
    }

    init() {
        bake = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslBakeFragment) ?? 0
        filter = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslFilterFragment) ?? 0
        irradiance = OpenGLGraphics.link(Shading.glslScreenVertex, Shading.glslIrradianceFragment) ?? 0
        caster = OpenGLGraphics.link(Shading.glslCasterVertex, Shading.glslShadowFragment) ?? 0
        OpenGLInstances.setUnit(caster)
        for program in [bake, filter, irradiance, caster] where program != 0 {
            let frame = glGetUniformBlockIndex(program, "FrameBlock")
            if frame != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(program, frame, 0) }
            let draw = glGetUniformBlockIndex(program, "DrawBlock")
            if draw != GLuint(GL_INVALID_INDEX) { glUniformBlockBinding(program, draw, 1) }
        }
        bakeFace = glGetUniformLocation(bake, "face")
        filterFace = glGetUniformLocation(filter, "face")
        irradianceFace = glGetUniformLocation(irradiance, "face")
        casterMatrix = glGetUniformLocation(caster, "caster")
        for program in [filter, irradiance] where program != 0 {
            glUseProgram(program)
            glUniform1i(glGetUniformLocation(program, "source"), 0)
        }
        glUseProgram(0)
        glGenFramebuffers(1, &framebuffer)
        glGenFramebuffers(1, &cascadeFramebuffer)
        glGenFramebuffers(1, &localFramebuffer)
        glGenVertexArrays(1, &emptyArray)
        glGenBuffers(4, &buffers)
        glGenTextures(4, &bufferTextures)
        glEnable(GLenum(GL_TEXTURE_CUBE_MAP_SEAMLESS))
        var pixel: [UInt8] = [255, 255, 255, 255]
        glGenTextures(1, &white)
        glBindTexture(GLenum(GL_TEXTURE_2D), white)
        glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_RGBA8, 1, 1, 0, GLenum(GL_RGBA), GLenum(GL_UNSIGNED_BYTE), &pixel)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_NEAREST)
        emptyCube = cubeTexture(1, levels: 1)
        emptyDepth = depthTexture(1)
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
    }

    static func setUnits(_ program: GLuint) {
        glUseProgram(program)
        let names = ["albedoMap", "normalMap", "ormMap", "emissiveMap", "environmentMap", "irradianceMap", "lightData", "clusterData", "lightIndex", "localShadows", "shadowData", "tracedShadeMap", "tracedIndirectMap", "tracedReflectionMap"]
        for (i, name) in names.enumerated() {
            let location = glGetUniformLocation(program, name)
            if location >= 0 { glUniform1i(location, albedoUnit + Int32(i)) }
        }
        let occlusionLocation = glGetUniformLocation(program, "occlusionMap")
        if occlusionLocation >= 0 { glUniform1i(occlusionLocation, occlusionUnit) }
        glUseProgram(0)
    }

    private func cubeTexture(_ edge: Int, levels: Int) -> GLuint {
        var name: GLuint = 0
        glGenTextures(1, &name)
        glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), name)
        for level in 0..<levels {
            let e = max(edge >> level, 1)
            for face in 0..<6 {
                glTexImage2D(GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + Int32(face)), GLint(level), GL_RGBA16F, GLsizei(e), GLsizei(e), 0, GLenum(GL_RGBA), GLenum(GL_HALF_FLOAT), nil)
            }
        }
        glTexParameteri(GLenum(GL_TEXTURE_CUBE_MAP), GLenum(GL_TEXTURE_MIN_FILTER), levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR)
        glTexParameteri(GLenum(GL_TEXTURE_CUBE_MAP), GLenum(GL_TEXTURE_MAG_FILTER), GL_LINEAR)
        glTexParameteri(GLenum(GL_TEXTURE_CUBE_MAP), GLenum(GL_TEXTURE_BASE_LEVEL), 0)
        glTexParameteri(GLenum(GL_TEXTURE_CUBE_MAP), GLenum(GL_TEXTURE_MAX_LEVEL), GLint(levels - 1))
        for wrap in [GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R] {
            glTexParameteri(GLenum(GL_TEXTURE_CUBE_MAP), GLenum(wrap), GL_CLAMP_TO_EDGE)
        }
        glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), 0)
        return name
    }

    private func depthTexture(_ edge: Int) -> GLuint {
        var name: GLuint = 0
        glGenTextures(1, &name)
        glBindTexture(GLenum(GL_TEXTURE_2D), name)
        glTexImage2D(GLenum(GL_TEXTURE_2D), 0, GL_DEPTH_COMPONENT32F, GLsizei(edge), GLsizei(edge), 0, GLenum(GL_DEPTH_COMPONENT), GLenum(GL_FLOAT), nil)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_NEAREST)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_CLAMP_TO_EDGE)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_COMPARE_MODE), GL_NONE)
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        return name
    }

    func texture(_ texture: Texture?) -> GLuint {
        guard let texture else { return white }
        let key = ObjectIdentifier(texture)
        if let found = textures[key], found.owner.value === texture { return found.name }
        if let found = textures[key] {
            var old = found.name
            glDeleteTextures(1, &old)
        }
        var name: GLuint = 0
        glGenTextures(1, &name)
        glBindTexture(GLenum(GL_TEXTURE_2D), name)
        glPixelStorei(GLenum(GL_UNPACK_ALIGNMENT), 1)
        let format = texture.encoding == .Srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8
        let count = max(texture.levels, 1)
        for level in 0..<count {
            let l = texture.level(level)
            glTexImage2D(GLenum(GL_TEXTURE_2D), GLint(level), format, GLsizei(l.width), GLsizei(l.height), 0, GLenum(GL_RGBA), GLenum(GL_UNSIGNED_BYTE), l.bytes)
        }
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAX_LEVEL), GLint(count - 1))
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MIN_FILTER), count > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_MAG_FILTER), GL_LINEAR)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_S), GL_REPEAT)
        glTexParameteri(GLenum(GL_TEXTURE_2D), GLenum(GL_TEXTURE_WRAP_T), GL_REPEAT)
        glTexParameterf(GLenum(GL_TEXTURE_2D), GLenum(0x84FE), 16)
        glBindTexture(GLenum(GL_TEXTURE_2D), 0)
        if textures.count > 256 {
            for (k, v) in textures where v.owner.value == nil {
                var n = v.name
                glDeleteTextures(1, &n)
                textures[k] = nil
            }
        }
        textures[key] = (Weak(texture), name)
        return name
    }

    private var boundMaps: [GLuint] = [0, 0, 0, 0]

    func bindMaterial(_ mesh: Mesh) {
        let t = mesh.textures
        let names = t.isEmpty ? [white, white, white, white] : [texture(t.albedo), texture(t.normal), texture(t.orm), texture(t.emissive)]
        guard names != boundMaps else { return }
        for (i, name) in names.enumerated() where boundMaps[i] != name {
            glActiveTexture(GLenum(GL_TEXTURE0 + Self.albedoUnit + Int32(i)))
            glBindTexture(GLenum(GL_TEXTURE_2D), name)
        }
        boundMaps = names
        glActiveTexture(GLenum(GL_TEXTURE0))
    }

    func bindLighting() {
        for i in 0..<4 {
            glActiveTexture(GLenum(GL_TEXTURE0 + Self.albedoUnit + Int32(i)))
            glBindTexture(GLenum(GL_TEXTURE_2D), white)
        }
        boundMaps = [white, white, white, white]
        glActiveTexture(GLenum(GL_TEXTURE0 + Self.environmentUnit))
        glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), environment != 0 ? environment : emptyCube)
        glActiveTexture(GLenum(GL_TEXTURE0 + Self.environmentUnit + 1))
        glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), irradianceMap != 0 ? irradianceMap : emptyCube)
        for i in 0..<4 {
            let unit = i < 3 ? Self.bufferUnit + Int32(i) : Self.shadowDataUnit
            glActiveTexture(GLenum(GL_TEXTURE0 + unit))
            glBindTexture(GLenum(GL_TEXTURE_BUFFER), bufferTextures[i])
        }
        glActiveTexture(GLenum(GL_TEXTURE0 + Self.localUnit))
        glBindTexture(GLenum(GL_TEXTURE_2D), hasLocal ? localAtlas : emptyDepth)
        let tracedMaps = traced.map { [$0.shade, $0.indirect, $0.reflection] } ?? [white, white, white]
        for (i, name) in tracedMaps.enumerated() {
            glActiveTexture(GLenum(GL_TEXTURE0 + Self.tracedUnit + Int32(i)))
            glBindTexture(GLenum(GL_TEXTURE_2D), name)
        }
        glActiveTexture(GLenum(GL_TEXTURE0 + Self.occlusionUnit))
        glBindTexture(GLenum(GL_TEXTURE_2D), occlusion != 0 ? occlusion : white)
        glActiveTexture(GLenum(GL_TEXTURE0))
    }

    func unbind() {
        for unit in Array(Self.albedoUnit...(Self.tracedUnit + 2)) + [Self.occlusionUnit] {
            glActiveTexture(GLenum(GL_TEXTURE0 + unit))
            glBindTexture(GLenum(GL_TEXTURE_2D), 0)
            glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), 0)
            glBindTexture(GLenum(GL_TEXTURE_BUFFER), 0)
        }
        glActiveTexture(GLenum(GL_TEXTURE0))
    }

    private func fill(_ index: Int, _ bytes: UnsafeRawPointer?, _ length: Int, _ format: Int32) {
        glBindBuffer(GLenum(GL_TEXTURE_BUFFER), buffers[index])
        if let bytes, length > 0 {
            glBufferData(GLenum(GL_TEXTURE_BUFFER), length, bytes, GLenum(GL_STREAM_DRAW))
        } else {
            var zero = [Float](repeating: 0, count: 4)
            glBufferData(GLenum(GL_TEXTURE_BUFFER), 16, &zero, GLenum(GL_STREAM_DRAW))
        }
        glBindTexture(GLenum(GL_TEXTURE_BUFFER), bufferTextures[index])
        glTexBuffer(GLenum(GL_TEXTURE_BUFFER), GLenum(format), buffers[index])
        glBindTexture(GLenum(GL_TEXTURE_BUFFER), 0)
        glBindBuffer(GLenum(GL_TEXTURE_BUFFER), 0)
    }

    func upload(_ lights: numen.render.LightList) {
        fill(0, numen.render.lightDataOf(lights), Int(lights.lightFloats()) * 4, GL_RGBA32F)
        fill(1, numen.render.clusterDataOf(lights), Int(lights.clusterCount()) * 8, GL_RG32UI)
        fill(2, numen.render.indexDataOf(lights), Int(lights.indexCount()) * 4, GL_R32UI)
        fill(3, numen.render.shadowDataOf(lights), Int(lights.shadowFloats()) * 4, GL_RGBA32F)
    }

    private func screen(_ program: GLuint) {
        glUseProgram(program)
        glBindVertexArray(emptyArray)
        glDrawArrays(GLenum(GL_TRIANGLES), 0, 3)
        glBindVertexArray(0)
    }

    func baked(_ requested: Int) -> Bool { sky != 0 && size == max(16, requested) }

    func bakeSky(size requested: Int, stages: Range<Int>) {
        guard !stages.isEmpty else { return }
        let edge = max(16, requested)
        if size != edge || sky == 0 {
            if sky != 0 { glDeleteTextures(1, &sky) }
            if environment != 0 { glDeleteTextures(1, &environment) }
            if irradianceMap != 0 { glDeleteTextures(1, &irradianceMap) }
            size = edge
            levels = min(6, Int(numen.render.mipCount(Int32(edge), Int32(edge))))
            sky = cubeTexture(edge, levels: Int(numen.render.mipCount(Int32(edge), Int32(edge))))
            environment = cubeTexture(edge, levels: levels)
            irradianceMap = cubeTexture(32, levels: 1)
        }
        guard bake != 0, filter != 0, irradiance != 0 else { return }
        glDisable(GLenum(GL_DEPTH_TEST))
        glDisable(GLenum(GL_BLEND))
        glDisable(GLenum(GL_SCISSOR_TEST))
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), framebuffer)
        if stages.contains(0) {
            glViewport(0, 0, GLsizei(edge), GLsizei(edge))
            for face in 0..<6 {
                glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + Int32(face)), sky, 0)
                glUseProgram(bake)
                glUniform4f(bakeFace, Float(face), Float(edge), 0, 0)
                screen(bake)
            }
            glActiveTexture(GLenum(GL_TEXTURE0))
            glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), sky)
            glGenerateMipmap(GLenum(GL_TEXTURE_CUBE_MAP))
        }
        glActiveTexture(GLenum(GL_TEXTURE0))
        glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), sky)
        let split = min(2, levels)
        var filtered: [Int] = []
        if stages.contains(1) { filtered += Array(0..<split) }
        if stages.contains(2) { filtered += Array(split..<levels) }
        for level in filtered {
            let e = max(edge >> level, 1)
            let roughness = levels > 1 ? Float(level) / Float(levels - 1) : 0
            glViewport(0, 0, GLsizei(e), GLsizei(e))
            for face in 0..<6 {
                glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + Int32(face)), environment, GLint(level))
                glUseProgram(filter)
                glUniform4f(filterFace, Float(face), Float(e), roughness, Float(edge))
                screen(filter)
            }
        }
        if stages.contains(3) {
            glViewport(0, 0, 32, 32)
            let lod = max(log2(Float(edge) / 8), 0)
            for face in 0..<6 {
                glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_CUBE_MAP_POSITIVE_X + Int32(face)), irradianceMap, 0)
                glUseProgram(irradiance)
                glUniform4f(irradianceFace, Float(face), 32, lod, Float(edge))
                screen(irradiance)
            }
        }
        glBindTexture(GLenum(GL_TEXTURE_CUBE_MAP), 0)
        glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_COLOR_ATTACHMENT0), GLenum(GL_TEXTURE_2D), 0, 0)
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), 0)
        glUseProgram(0)
    }

    private func atlas(_ framebuffer: GLuint, _ texture: inout GLuint, _ current: inout Int, _ edge: Int) -> Bool {
        var made = false
        if current != edge || texture == 0 {
            if texture != 0 { glDeleteTextures(1, &texture) }
            texture = depthTexture(edge)
            current = edge
            made = true
            glBindFramebuffer(GLenum(GL_FRAMEBUFFER), framebuffer)
            glFramebufferTexture2D(GLenum(GL_FRAMEBUFFER), GLenum(GL_DEPTH_ATTACHMENT), GLenum(GL_TEXTURE_2D), texture, 0)
            glDrawBuffer(GLenum(GL_NONE))
            glReadBuffer(GLenum(GL_NONE))
        }
        return made
    }

    private func tiles(_ framebuffer: GLuint, _ work: [(x: Int, y: Int, w: Int, item: ShadowWork)], draw: ([Mesh]) -> Void) {
        guard !work.isEmpty, caster != 0 else { return }
        glBindFramebuffer(GLenum(GL_FRAMEBUFFER), framebuffer)
        glEnable(GLenum(GL_DEPTH_TEST))
        glDepthFunc(GLenum(GL_LESS))
        glDepthMask(GLboolean(GL_TRUE))
        glEnable(GLenum(GL_SCISSOR_TEST))
        glUseProgram(caster)
        for (x, y, w, item) in work {
            glViewport(GLint(x), GLint(y), GLsizei(w), GLsizei(w))
            glScissor(GLint(x), GLint(y), GLsizei(w), GLsizei(w))
            glClear(GLbitfield(GL_DEPTH_BUFFER_BIT))
            var m = item.matrix
            withUnsafeBytes(of: &m) { glUniformMatrix4fv(casterMatrix, 1, GLboolean(GL_FALSE), $0.baseAddress!.assumingMemoryBound(to: GLfloat.self)) }
            glUseProgram(caster)
            draw(item.casters)
        }
        glDisable(GLenum(GL_SCISSOR_TEST))
    }

    func renderCascades(_ lighting: SceneLighting, draw: ([Mesh]) -> Void) -> GLuint {
        let cascades = lighting.cascades
        guard cascades.count > 0, caster != 0 else { return 0 }
        let edge = Int(cascades.tileSize)
        _ = atlas(cascadeFramebuffer, &cascadeAtlas, &cascadeSize, edge * 2)
        tiles(cascadeFramebuffer, lighting.dueCascades.map { ((($0.index % 2) * edge), (($0.index / 2) * edge), edge, $0) }, draw: draw)
        return cascadeAtlas
    }

    func renderLocalShadows(_ lighting: SceneLighting, _ scene: Scene, draw: ([Mesh]) -> Void) {
        let lights = lighting.lights
        hasLocal = lights.shadowTileCount() > 0 && caster != 0
        guard hasLocal else {
            lighting.forgetTiles()
            return
        }
        let edge = Int(lights.shadowAtlasSize())
        let made = atlas(localFramebuffer, &localAtlas, &localSize, edge)
        let work = lighting.dueTiles(scene, recreated: made).map { item -> (x: Int, y: Int, w: Int, item: ShadowWork) in
            let t = numen.render.shadowTileOf(lights, Int32(item.index))
            return (Int((t.rect.x * Float(edge)).rounded()), Int((t.rect.y * Float(edge)).rounded()), Int((t.rect.z * Float(edge)).rounded()), item)
        }
        tiles(localFramebuffer, work, draw: draw)
    }
}
