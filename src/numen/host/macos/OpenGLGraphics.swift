import AppKit
import OpenGL.GL3

final class OpenGLGraphics: Graphics {
    let kind = GraphicsKind.opengl
    let view: NSView
    private let surface: NSOpenGLView
    private var program: GLuint = 0
    private var vertexArray: GLuint = 0
    private var vertexBuffer: GLuint = 0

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

    init?(frame: NSRect) {
        let attributes = [NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion4_1Core, NSOpenGLPFAColorSize, 24, NSOpenGLPFAAlphaSize, 8,
                          NSOpenGLPFADoubleBuffer, NSOpenGLPFAAccelerated, 0]
        guard let format = NSOpenGLPixelFormat(attributes: attributes.map { NSOpenGLPixelFormatAttribute($0) }),
              let surface = NSOpenGLView(frame: frame, pixelFormat: format),
              let context = surface.openGLContext else { return nil }
        surface.wantsBestResolutionOpenGLSurface = true
        self.surface = surface
        self.view = surface
        context.makeCurrentContext()
        guard let vertex = Self.compile(GLenum(GL_VERTEX_SHADER), Self.vertexShader),
              let fragment = Self.compile(GLenum(GL_FRAGMENT_SHADER), Self.fragmentShader) else { return nil }
        program = glCreateProgram()
        glAttachShader(program, vertex)
        glAttachShader(program, fragment)
        glLinkProgram(program)
        glDeleteShader(vertex)
        glDeleteShader(fragment)
        var linked: GLint = 0
        glGetProgramiv(program, GLenum(GL_LINK_STATUS), &linked)
        guard linked != 0 else { return nil }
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
            glDeleteShader(shader)
            return nil
        }
        return shader
    }

    private func render(_ picture: Picture) {
        let (width, height) = pixelSize
        let (r, g, b, a) = picture.clear.unit
        glViewport(0, 0, GLsizei(width), GLsizei(height))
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

    func draw(_ picture: Picture) {
        guard let context = surface.openGLContext else { return }
        context.makeCurrentContext()
        render(picture)
        context.flushBuffer()
    }

    func read(_ picture: Picture) -> Pixels? {
        guard let context = surface.openGLContext else { return nil }
        context.makeCurrentContext()
        render(picture)
        let (width, height) = pixelSize
        var bytes = [UInt8](repeating: 0, count: width * height * 4)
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
