import AppKit
import NumenRender

public enum MouseButton: String, CaseIterable {
    case left, right, middle
}

public struct MousePoint {
    public var x: Double
    public var y: Double

    public init(x: Double, y: Double) {
        self.x = x
        self.y = y
    }
}

public struct MouseDrag {
    public var button: MouseButton
    public var start: MousePoint
    public var current: MousePoint
    public var delta: MousePoint
    public var total: MousePoint { MousePoint(x: current.x - start.x, y: current.y - start.y) }
}

public final class Mouse {
    public private(set) var position = MousePoint(x: 0, y: 0)
    public private(set) var inside = false
    public private(set) var buttons: Set<MouseButton> = []
    public private(set) var drag: MouseDrag?
    public private(set) var width: Double = 1
    public private(set) var height: Double = 1

    public var onMove: ((MousePoint) -> Void)?
    public var onDown: ((MouseButton, MousePoint) -> Void)?
    public var onUp: ((MouseButton, MousePoint) -> Void)?
    public var onDragStart: ((MouseDrag) -> Void)?
    public var onDrag: ((MouseDrag) -> Void)?
    public var onDragEnd: ((MouseDrag) -> Void)?
    public var onScroll: ((MousePoint) -> Void)?
    public var onZoom: ((Double) -> Void)?

    private weak var view: NSView?
    private var monitor: Any?
    private var pressedAt: [MouseButton: MousePoint] = [:]
    private var script: Timer?
    static let dragThreshold = 3.0

    public init() {}

    public var ndc: numen.Vec2 {
        let x = position.x / max(width, 1) * 2 - 1
        let y = 1 - position.y / max(height, 1) * 2
        return numen.Vec2(x: Float(x), y: Float(y))
    }

    public func ray(_ scene: Scene) -> numen.Ray {
        scene.view.ray(ndc, Float(width / max(height, 1)))
    }

    public func point(on layer: CanvasLayer) -> numen.Vec2 {
        let m = layer.transform
        let n = ndc
        let determinant = m[0] * m[4] - m[1] * m[3]
        guard abs(determinant) > 1e-12 else { return numen.Vec2() }
        let x = n.x - m[2], y = n.y - m[5]
        return numen.Vec2(x: (m[4] * x - m[1] * y) / determinant, y: (m[0] * y - m[3] * x) / determinant)
    }

    func start(_ view: NSView) {
        self.view = view
        view.window?.acceptsMouseMovedEvents = true
        let kinds: NSEvent.EventTypeMask = [.mouseMoved, .leftMouseDown, .leftMouseUp, .leftMouseDragged, .rightMouseDown, .rightMouseUp,
                                            .rightMouseDragged, .otherMouseDown, .otherMouseUp, .otherMouseDragged, .scrollWheel, .magnify]
        monitor = NSEvent.addLocalMonitorForEvents(matching: kinds) { [weak self] event in
            guard let self, let view = self.view, event.window === view.window, self.script == nil else { return event }
            let local = view.convert(event.locationInWindow, from: nil)
            let at = MousePoint(x: Double(local.x), y: Double(view.bounds.height - local.y))
            self.measure()
            switch event.type {
            case .leftMouseDown: self.press(.left, at)
            case .rightMouseDown: self.press(.right, at)
            case .otherMouseDown: self.press(.middle, at)
            case .leftMouseUp: self.release(.left, at)
            case .rightMouseUp: self.release(.right, at)
            case .otherMouseUp: self.release(.middle, at)
            case .mouseMoved, .leftMouseDragged, .rightMouseDragged, .otherMouseDragged: self.move(at)
            case .scrollWheel:
                let scale = event.hasPreciseScrollingDeltas ? 1.0 : 10.0
                self.scroll(Double(event.scrollingDeltaX) * scale, Double(event.scrollingDeltaY) * scale)
            case .magnify: self.zoom(1 + Double(event.magnification))
            default: break
            }
            return event
        }
    }

    func stop() {
        if let monitor { NSEvent.removeMonitor(monitor) }
        monitor = nil
        script?.invalidate()
        script = nil
    }

    private func measure() {
        guard let view else { return }
        width = Double(view.bounds.width)
        height = Double(view.bounds.height)
    }

    private func press(_ button: MouseButton, _ at: MousePoint) {
        position = at
        inside = true
        buttons.insert(button)
        pressedAt[button] = at
        onDown?(button, at)
    }

    private func move(_ at: MousePoint) {
        let before = position
        position = at
        inside = at.x >= 0 && at.y >= 0 && at.x <= width && at.y <= height
        onMove?(at)
        if var current = drag {
            current.delta = MousePoint(x: at.x - before.x, y: at.y - before.y)
            current.current = at
            drag = current
            onDrag?(current)
            return
        }
        for button in MouseButton.allCases {
            guard buttons.contains(button), let from = pressedAt[button] else { continue }
            guard hypot(at.x - from.x, at.y - from.y) >= Self.dragThreshold else { continue }
            let started = MouseDrag(button: button, start: from, current: at, delta: MousePoint(x: at.x - from.x, y: at.y - from.y))
            drag = started
            onDragStart?(started)
            onDrag?(started)
            return
        }
    }

    private func release(_ button: MouseButton, _ at: MousePoint) {
        if at.x != position.x || at.y != position.y { move(at) }
        buttons.remove(button)
        pressedAt[button] = nil
        if let ended = drag, ended.button == button {
            drag = nil
            onDragEnd?(ended)
        }
        onUp?(button, at)
    }

    private func scroll(_ x: Double, _ y: Double) {
        onScroll?(MousePoint(x: x, y: y))
        if y != 0 { onZoom?(pow(1.01, y)) }
    }

    private func zoom(_ factor: Double) {
        guard factor > 0 else { return }
        onZoom?(factor)
    }

    private func pointJSON(_ p: MousePoint) -> String {
        String(format: "[%.2f,%.2f]", p.x, p.y)
    }

    private func state() -> String {
        let n = ndc
        var fields: [(String, String)] = [
            ("position", pointJSON(position)),
            ("ndc", String(format: "[%.4f,%.4f]", n.x, n.y)),
            ("inside", inside ? "true" : "false"),
            ("buttons", "[" + buttons.map(\.rawValue).sorted().map { json($0) }.joined(separator: ",") + "]"),
            ("dragging", drag == nil ? "false" : "true"),
            ("scripted", script == nil ? "false" : "true"),
        ]
        if let drag {
            fields.append(("drag", "{\"button\":\(json(drag.button.rawValue)),\"start\":\(pointJSON(drag.start)),\"total\":\(pointJSON(drag.total))}"))
        }
        return success(fields)
    }

    public func answer(_ arguments: [String]) -> String {
        measure()
        guard let verb = arguments.first else { return state() }
        let numbers = arguments.dropFirst().compactMap { Double($0) }
        func button(_ index: Int) -> MouseButton? {
            arguments.count > index ? MouseButton(rawValue: arguments[index]) : .left
        }
        switch verb {
        case "move":
            guard arguments.count == 3, numbers.count == 2 else { return failure("usage: mouse move X Y") }
            move(MousePoint(x: numbers[0], y: numbers[1]))
        case "down", "up":
            guard arguments.count == 3 || arguments.count == 4, numbers.count >= 2,
                  let which = button(3) else { return failure("usage: mouse down|up X Y [left|right|middle]") }
            let at = MousePoint(x: numbers[0], y: numbers[1])
            if verb == "down" {
                if at.x != position.x || at.y != position.y { move(at) }
                press(which, at)
            } else {
                release(which, at)
            }
        case "drag":
            guard (5...7).contains(arguments.count), numbers.count >= 4 else { return failure("usage: mouse drag X0 Y0 X1 Y1 [MS] [left|right|middle]") }
            let duration = numbers.count >= 5 ? max(numbers[4], 0) : 200
            let which = arguments.count == 7 ? MouseButton(rawValue: arguments[6]) : .left
            guard let which, script == nil else { return failure(script == nil ? "unknown button" : "a drag is still running") }
            run(drag: MousePoint(x: numbers[0], y: numbers[1]), to: MousePoint(x: numbers[2], y: numbers[3]), milliseconds: duration, button: which)
        case "scroll":
            guard arguments.count == 3, numbers.count == 2 else { return failure("usage: mouse scroll DX DY") }
            scroll(numbers[0], numbers[1])
        case "zoom":
            guard arguments.count == 2, numbers.count == 1, numbers[0] > 0 else { return failure("usage: mouse zoom FACTOR") }
            zoom(numbers[0])
        default:
            return failure("usage: mouse [move X Y | down X Y [BUTTON] | up X Y [BUTTON] | drag X0 Y0 X1 Y1 [MS] [BUTTON] | scroll DX DY | zoom FACTOR]")
        }
        return state()
    }

    private func run(drag from: MousePoint, to: MousePoint, milliseconds: Double, button: MouseButton) {
        if from.x != position.x || from.y != position.y { move(from) }
        press(button, from)
        let steps = max(Int((milliseconds / 1000 * 60).rounded()), 1)
        if milliseconds <= 0 {
            release(button, to)
            return
        }
        var step = 0
        let timer = Timer(timeInterval: milliseconds / 1000 / Double(steps), repeats: true) { [weak self] timer in
            guard let self else {
                timer.invalidate()
                return
            }
            step += 1
            let t = Double(step) / Double(steps)
            let at = MousePoint(x: from.x + (to.x - from.x) * t, y: from.y + (to.y - from.y) * t)
            if step >= steps {
                timer.invalidate()
                self.script = nil
                self.release(button, at)
            } else {
                self.move(at)
            }
        }
        script = timer
        RunLoop.main.add(timer, forMode: .common)
    }
}
