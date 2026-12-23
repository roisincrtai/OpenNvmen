import Metal

public protocol Drawing: AnyObject {
    var name: String { get }
    func advance(by seconds: Double)
    func draw(into texture: MTLTexture, commands: MTLCommandBuffer)
    func drawOpenGL(width: Int, height: Int)
}
