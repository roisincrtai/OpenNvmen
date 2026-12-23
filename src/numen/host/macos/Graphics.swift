import AppKit

public enum GraphicsKind: String, CaseIterable {
    case metal
    case opengl
}

protocol Graphics: AnyObject {
    var kind: GraphicsKind { get }
    var view: NSView { get }
    func draw(_ picture: Picture)
    func read(_ picture: Picture) -> Pixels?
}

extension Graphics {
    var pixelSize: (width: Int, height: Int) {
        let size = view.convertToBacking(view.bounds).size
        return (max(Int(size.width.rounded()), 1), max(Int(size.height.rounded()), 1))
    }
}

func makeGraphics(_ kind: GraphicsKind, frame: NSRect) -> Graphics? {
    switch kind {
    case .metal: return MetalGraphics(frame: frame)
    case .opengl: return OpenGLGraphics(frame: frame)
    }
}
