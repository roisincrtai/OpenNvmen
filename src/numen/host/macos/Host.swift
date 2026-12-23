import AppKit
import Foundation
import NumenControl

public struct Options {
    public var session = "default"
    public var graphics = GraphicsKind.metal
    public var width = 960
    public var height = 540

    static let usage = "usage: PROGRAM [--session NAME] [--graphics metal|opengl] [--size WIDTHxHEIGHT]\n"

    public static func parse(_ arguments: [String]) -> Options? {
        var options = Options()
        var words = arguments.makeIterator()
        while let word = words.next() {
            guard let value = words.next() else { return nil }
            switch word {
            case "--session":
                guard numen.control.validSession(std.string(value)) else { return nil }
                options.session = value
            case "--graphics":
                guard let kind = GraphicsKind(rawValue: value) else { return nil }
                options.graphics = kind
            case "--size":
                let parts = value.split(separator: "x").compactMap { Int($0) }
                guard parts.count == 2, (64...16384).contains(parts[0]), (64...16384).contains(parts[1]) else { return nil }
                options.width = parts[0]
                options.height = parts[1]
            default:
                return nil
            }
        }
        return options
    }
}

func json(_ text: String) -> String {
    var out = "\""
    for scalar in text.unicodeScalars {
        switch scalar {
        case "\"": out += "\\\""
        case "\\": out += "\\\\"
        case "\n": out += "\\n"
        case "\r": out += "\\r"
        case "\t": out += "\\t"
        default:
            if scalar.value < 0x20 {
                out += String(format: "\\u%04x", scalar.value)
            } else {
                out.unicodeScalars.append(scalar)
            }
        }
    }
    return out + "\""
}

public func success(_ fields: [(String, String)] = []) -> String {
    "{\"ok\":true" + fields.map { ",\(json($0.0)):\($0.1)" }.joined() + "}"
}

public func failure(_ message: String) -> String {
    "{\"ok\":false,\"error\":\(json(message))}"
}

public final class Host: NSObject, NSApplicationDelegate, NSWindowDelegate {
    public static let version = "0.1.0"
    public typealias Command = ([String]) -> String

    public var picture: Picture
    public let options: Options
    private let title: String
    private var commands: [String: Command] = [:]
    private var server = numen.control.Server()
    private var graphics: Graphics?
    private var window: NSWindow?
    private var timer: Timer?
    private var frames = 0
    private let started = Date()
    private var ending = false

    public init(title: String, picture: Picture, arguments: [String] = Array(CommandLine.arguments.dropFirst())) {
        guard let options = Options.parse(arguments) else {
            FileHandle.standardError.write(Options.usage.data(using: .utf8)!)
            exit(2)
        }
        self.title = title
        self.picture = picture
        self.options = options
        super.init()
    }

    public func handle(_ name: String, _ command: @escaping Command) {
        commands[name] = command
    }

    public func run() -> Never {
        let application = NSApplication.shared
        application.setActivationPolicy(.regular)
        application.delegate = self
        application.run()
        exit(0)
    }

    public func applicationDidFinishLaunching(_ notification: Notification) {
        let frame = NSRect(x: 0, y: 0, width: options.width, height: options.height)
        guard let graphics = makeGraphics(options.graphics, frame: frame) else {
            fail("\(options.graphics.rawValue) graphics could not start")
        }
        guard server.start(std.string(options.session)) else {
            fail(String(server.error()))
        }
        let window = NSWindow(contentRect: frame, styleMask: [.titled, .closable, .miniaturizable, .resizable],
                              backing: .buffered, defer: false)
        window.title = title
        window.contentView = graphics.view
        window.delegate = self
        window.isReleasedWhenClosed = false
        window.center()
        window.level = NSWindow.Level(rawValue: NSWindow.Level.normal.rawValue - 1)
        window.order(.below, relativeTo: 0)
        self.graphics = graphics
        self.window = window
        let timer = Timer(timeInterval: 1.0 / 60.0, repeats: true) { [weak self] _ in self?.tick() }
        RunLoop.main.add(timer, forMode: .common)
        self.timer = timer
    }

    private func fail(_ message: String) -> Never {
        FileHandle.standardError.write("\(title): \(message)\n".data(using: .utf8)!)
        exit(1)
    }

    public func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }

    public func applicationWillTerminate(_ notification: Notification) {
        timer?.invalidate()
        server.stop()
    }

    private func tick() {
        guard let graphics, !ending else { return }
        graphics.draw(picture)
        frames += 1
        serve()
    }

    private func serve() {
        while true {
            let pending = server.take()
            if pending.id == 0 { break }
            server.answer(pending.id, std.string(respond(String(pending.line))))
            if ending {
                DispatchQueue.main.async {
                    self.server.stop()
                    NSApplication.shared.terminate(nil)
                }
                return
            }
        }
    }

    private func respond(_ line: String) -> String {
        let request = numen.control.parse(std.string(line))
        guard request.valid else { return failure("cannot read the command") }
        let name = String(request.command)
        let arguments = request.arguments.map { String($0) }
        if let command = commands[name] { return command(arguments) }
        switch name {
        case "ping":
            return success()
        case "status":
            return status()
        case "pixel":
            return pixel(arguments)
        case "screenshot":
            return screenshot(arguments)
        case "resize":
            return resize(arguments)
        case "quit":
            ending = true
            return success()
        default:
            return failure("unknown command \(name)")
        }
    }

    private func status() -> String {
        guard let graphics, let window else { return failure("the window is not open") }
        let size = window.contentLayoutRect.size
        let pixels = graphics.pixelSize
        return success([
            ("engine", json("Open Numen")),
            ("version", json(Self.version)),
            ("session", json(options.session)),
            ("title", json(title)),
            ("graphics", json(graphics.kind.rawValue)),
            ("frames", String(frames)),
            ("seconds", String(format: "%.3f", Date().timeIntervalSince(started))),
            ("size", "[\(Int(size.width.rounded())),\(Int(size.height.rounded()))]"),
            ("pixels", "[\(pixels.width),\(pixels.height)]"),
            ("scale", String(format: "%g", window.backingScaleFactor)),
            ("visible", window.isVisible ? "true" : "false"),
            ("active", NSApplication.shared.isActive ? "true" : "false"),
            ("level", String(window.level.rawValue)),
        ])
    }

    private func pixel(_ arguments: [String]) -> String {
        guard arguments.count == 2, let x = Int(arguments[0]), let y = Int(arguments[1]) else {
            return failure("usage: pixel X Y")
        }
        guard let pixels = graphics?.read(picture) else { return failure("the picture could not be read") }
        guard let colour = pixels.colour(x: x, y: y) else {
            return failure("(\(x), \(y)) is outside the \(pixels.width)x\(pixels.height) picture")
        }
        return success([("rgba", "[\(colour.red),\(colour.green),\(colour.blue),\(colour.alpha)]")])
    }

    private func screenshot(_ arguments: [String]) -> String {
        guard arguments.count == 1 else { return failure("usage: screenshot PATH") }
        let path = (arguments[0] as NSString).expandingTildeInPath
        guard let pixels = graphics?.read(picture) else { return failure("the picture could not be read") }
        guard writePNG(pixels, to: path) else { return failure("cannot write \(path)") }
        return success([("path", json(path)), ("pixels", "[\(pixels.width),\(pixels.height)]")])
    }

    private func resize(_ arguments: [String]) -> String {
        guard arguments.count == 2, let width = Int(arguments[0]), let height = Int(arguments[1]),
              (64...16384).contains(width), (64...16384).contains(height) else {
            return failure("usage: resize WIDTH HEIGHT")
        }
        window?.setContentSize(NSSize(width: width, height: height))
        return success()
    }

    public func windowWillClose(_ notification: Notification) {
        ending = true
    }
}
