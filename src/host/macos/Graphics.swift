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
    var gpuPasses: [(name: String, milliseconds: Double)] { get }
    var frameBudget: Double { get set }
    var adaptiveScale: Bool { get set }
    var renderScale: Double { get }
    var ready: (() -> Void)? { get set }
    var recorder: Recorder? { get set }
    func draw(_ stage: Stage) -> Bool
    func read(_ stage: Stage) -> Pixels?
}

extension Graphics {
    var recorder: Recorder? {
        get { nil }
        set {}
    }

    var gpuPasses: [(name: String, milliseconds: Double)] { [] }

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

struct Recent {
    private var values: [(at: Date, value: Double)] = []

    mutating func add(_ value: Double, at: Date) {
        values.append((at, value))
        let oldest = at.addingTimeInterval(-10)
        if let first = values.firstIndex(where: { $0.at >= oldest }), first > 0 { values.removeFirst(first) }
    }

    func largest(within seconds: Double) -> Double {
        let since = Date().addingTimeInterval(-seconds)
        return values.filter { $0.at >= since }.map(\.value).max() ?? 0
    }
}

let multisamples = 1

struct RenderScale {
    private(set) var value = 1.0
    private var checked = Date()
    private var settled = false

    mutating func adapt(gpu: Double, budget: Double, enabled: Bool) {
        guard enabled else {
            value = 1
            return
        }
        let now = Date()
        guard now.timeIntervalSince(checked) >= (settled ? 3 : 1), gpu > 0, budget > 0 else { return }
        checked = now
        var next = value
        if !settled {
            settled = true
            if gpu > budget * 0.7 { next = (value * (budget * 0.6 / gpu).squareRoot() * 10).rounded(.down) / 10 }
        } else if gpu > budget * 0.9 {
            next = value - 0.1
        } else if gpu < budget * 0.4 {
            next = value + 0.1
        }
        value = min(1, max(0.6, (next * 10).rounded() / 10))
    }
}

func scaled(_ size: Int, _ scale: Double) -> Int {
    max(Int((Double(size) * scale).rounded()), 1)
}

func makeGraphics(_ kind: GraphicsKind, frame: NSRect, retina: Bool) -> Graphics? {
    switch kind {
    case .metal: return MetalGraphics(frame: frame, retina: retina)
    case .opengl: return OpenGLGraphics(frame: frame, retina: retina)
    }
}
