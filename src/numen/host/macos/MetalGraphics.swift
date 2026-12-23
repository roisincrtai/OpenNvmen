import AppKit
import Metal
import MetalKit

final class MetalGraphics: Graphics {
    let kind = GraphicsKind.metal
    let view: NSView
    private let surface: MTKView
    private let device: MTLDevice
    private let queue: MTLCommandQueue
    private let pipeline: MTLRenderPipelineState

    private static let shaders = """
    #include <metal_stdlib>
    using namespace metal;

    struct Vertex {
        packed_float2 point;
        packed_float4 colour;
    };

    struct Shaded {
        float4 position [[position]];
        float4 colour;
    };

    vertex Shaded shape_vertex(uint id [[vertex_id]], const device Vertex *vertices [[buffer(0)]]) {
        Shaded out;
        out.position = float4(float2(vertices[id].point), 0.0, 1.0);
        out.colour = float4(vertices[id].colour);
        return out;
    }

    fragment float4 shape_fragment(Shaded in [[stage_in]]) {
        return in.colour;
    }
    """

    init?(frame: NSRect) {
        guard let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue() else { return nil }
        guard let library = try? device.makeLibrary(source: Self.shaders, options: nil),
              let vertex = library.makeFunction(name: "shape_vertex"),
              let fragment = library.makeFunction(name: "shape_fragment") else { return nil }
        let description = MTLRenderPipelineDescriptor()
        description.vertexFunction = vertex
        description.fragmentFunction = fragment
        description.colorAttachments[0].pixelFormat = .bgra8Unorm
        guard let pipeline = try? device.makeRenderPipelineState(descriptor: description) else { return nil }
        let surface = MTKView(frame: frame, device: device)
        surface.colorPixelFormat = .bgra8Unorm
        surface.isPaused = true
        surface.enableSetNeedsDisplay = false
        surface.autoResizeDrawable = true
        self.device = device
        self.queue = queue
        self.pipeline = pipeline
        self.surface = surface
        self.view = surface
    }

    private func encode(_ picture: Picture, into texture: MTLTexture, on commands: MTLCommandBuffer) {
        let pass = MTLRenderPassDescriptor()
        let (r, g, b, a) = picture.clear.unit
        pass.colorAttachments[0].texture = texture
        pass.colorAttachments[0].loadAction = .clear
        pass.colorAttachments[0].storeAction = .store
        pass.colorAttachments[0].clearColor = MTLClearColor(red: Double(r), green: Double(g), blue: Double(b), alpha: Double(a))
        guard let encoder = commands.makeRenderCommandEncoder(descriptor: pass) else { return }
        let vertices = picture.vertices
        if !vertices.isEmpty,
           let buffer = device.makeBuffer(bytes: vertices, length: vertices.count * MemoryLayout<Float>.stride, options: .storageModeShared) {
            encoder.setRenderPipelineState(pipeline)
            encoder.setVertexBuffer(buffer, offset: 0, index: 0)
            encoder.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: vertices.count / Picture.floatsPerVertex)
        }
        encoder.endEncoding()
    }

    func draw(_ picture: Picture) {
        guard let drawable = surface.currentDrawable, let commands = queue.makeCommandBuffer() else { return }
        encode(picture, into: drawable.texture, on: commands)
        commands.present(drawable)
        commands.commit()
    }

    func read(_ picture: Picture) -> Pixels? {
        let (width, height) = pixelSize
        let description = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: width, height: height, mipmapped: false)
        description.usage = [.renderTarget]
        description.storageMode = .shared
        guard let texture = device.makeTexture(descriptor: description), let commands = queue.makeCommandBuffer() else { return nil }
        encode(picture, into: texture, on: commands)
        commands.commit()
        commands.waitUntilCompleted()
        var bytes = [UInt8](repeating: 0, count: width * height * 4)
        texture.getBytes(&bytes, bytesPerRow: width * 4, from: MTLRegionMake2D(0, 0, width, height), mipmapLevel: 0)
        for i in stride(from: 0, to: bytes.count, by: 4) { bytes.swapAt(i, i + 2) }
        return Pixels(width: width, height: height, rgba: bytes)
    }
}
