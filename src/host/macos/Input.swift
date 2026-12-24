import AppKit
import GameController

public final class Input {
    public private(set) var held: Set<String> = []
    private var commanded: Set<String> = []
    private var typed: Set<String> = []
    private var pad: Set<String> = []
    public private(set) var stick: Float = 0
    private var monitor: Any?

    static let names: [UInt16: String] = [
        123: "left", 124: "right", 125: "down", 126: "up", 49: "space", 36: "return", 53: "escape",
        0: "a", 1: "s", 2: "d", 13: "w", 6: "z", 7: "x", 8: "c", 15: "r", 35: "p", 11: "b", 18: "1", 19: "2",
        20: "3", 21: "4", 23: "5", 22: "6", 26: "7", 28: "8",
    ]

    public static let keyNames: [String] = (Array(Set(names.values)) + ["shift"]).sorted()

    public init() {}

    func start() {
        GCController.shouldMonitorBackgroundEvents = true
        monitor = NSEvent.addLocalMonitorForEvents(matching: [.keyDown, .keyUp, .flagsChanged]) { [weak self] event in
            guard let self else { return event }
            switch event.type {
            case .flagsChanged:
                if event.modifierFlags.contains(.shift) { self.typed.insert("shift") } else { self.typed.remove("shift") }
            case .keyDown:
                if let name = Self.names[event.keyCode] { self.typed.insert(name) }
            case .keyUp:
                if let name = Self.names[event.keyCode] { self.typed.remove(name) }
            default:
                break
            }
            self.merge()
            return event.type == .flagsChanged || event.modifierFlags.contains(.command) ? event : nil
        }
    }

    func stop() {
        if let monitor { NSEvent.removeMonitor(monitor) }
        monitor = nil
    }

    func poll() {
        var now: Set<String> = []
        var axis: Float = 0
        for controller in GCController.controllers() {
            guard let gamepad = controller.extendedGamepad else { continue }
            let x = gamepad.leftThumbstick.xAxis.value
            if abs(x) > abs(axis) { axis = x }
            if gamepad.dpad.left.isPressed || x < -0.4 { now.insert("left") }
            if gamepad.dpad.right.isPressed || x > 0.4 { now.insert("right") }
            if gamepad.dpad.down.isPressed || gamepad.leftThumbstick.yAxis.value < -0.6 { now.insert("down") }
            if gamepad.dpad.up.isPressed { now.insert("up") }
            if gamepad.buttonA.isPressed { now.insert("space") }
            if gamepad.buttonX.isPressed || gamepad.rightTrigger.isPressed { now.insert("shift") }
            if gamepad.buttonMenu.isPressed { now.insert("p") }
        }
        stick = abs(axis) > 0.2 ? axis : 0
        if now != pad {
            pad = now
            merge()
        }
    }

    private func merge() {
        held = typed.union(commanded).union(pad)
    }

    public func isDown(_ name: String) -> Bool { held.contains(name) }

    private func heldList() -> String { "[" + held.sorted().map { json($0) }.joined(separator: ",") + "]" }

    public func answer(_ arguments: [String]) -> String {
        guard let verb = arguments.first else { return success([("held", heldList())]) }
        switch verb {
        case "down", "up":
            let keys = Array(arguments.dropFirst())
            guard !keys.isEmpty else { return failure("usage: key down|up NAME...") }
            if let unknown = keys.first(where: { !Self.keyNames.contains($0) }) { return failure("unknown key \(unknown)") }
            for name in keys {
                if verb == "down" { commanded.insert(name) } else { commanded.remove(name) }
            }
        case "release":
            guard arguments.count == 1 else { return failure("usage: key release") }
            commanded.removeAll()
        case "names":
            return success([("keys", "[" + Self.keyNames.map { json($0) }.joined(separator: ",") + "]")])
        default:
            return failure("usage: key [down NAME... | up NAME... | release | names]")
        }
        merge()
        return success([("held", heldList())])
    }
}
