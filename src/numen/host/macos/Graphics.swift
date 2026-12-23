import AppKit

public enum GraphicsKind: String, CaseIterable {
    case metal
    case opengl
}

protocol Graphics: AnyObject {
    var kind: GraphicsKind { get }
    var view: NSView { get }
    var retina: Bool { get }
    var gpuMilliseconds: Double { get }
    var pacedByDisplay: Bool { get }
    func draw(_ stage: Stage)
    func read(_ stage: Stage) -> Pixels?
}

extension Graphics {
    var pixelSize: (width: Int, height: Int) {
        let size = retina ? view.convertToBacking(view.bounds).size : view.bounds.size
        return (max(Int(size.width.rounded()), 1), max(Int(size.height.rounded()), 1))
    }
}

struct Timings {
    private var values: [Double] = []

    mutating func add(_ value: Double) {
        values.append(value)
        if values.count > 60 { values.removeFirst(values.count - 60) }
    }

    var average: Double { values.isEmpty ? 0 : values.reduce(0, +) / Double(values.count) }
}

let multisamples = 4

func makeGraphics(_ kind: GraphicsKind, frame: NSRect, retina: Bool) -> Graphics? {
    switch kind {
    case .metal: return MetalGraphics(frame: frame, retina: retina)
    case .opengl: return OpenGLGraphics(frame: frame, retina: retina)
    }
}
