import AppKit
import Foundation
import IOKit.pwr_mgt
import NvmenControl
import NvmenRender

public enum Resolution: String {
    case points
    case retina
}

public struct Options {
    public var session = "default"
    public var graphics = GraphicsKind.metal
    public var resolution: Resolution?
    public var adaptiveScale = false
    public var width = 960
    public var height = 540
    public var record: String?

    static let usage = "usage: PROGRAM [--session NAME] [--graphics metal|opengl] [--size WIDTHxHEIGHT] [--resolution points|retina] [--render-scale full|adaptive] [--record off|PATH]\n"

    public static func parse(_ arguments: [String]) -> Options? {
        var options = Options()
        var words = arguments.makeIterator()
        while let word = words.next() {
            guard let value = words.next() else { return nil }
            switch word {
            case "--session":
                guard nvmen.control.validSession(std.string(value)) else { return nil }
                options.session = value
            case "--graphics":
                guard let kind = GraphicsKind(rawValue: value) else { return nil }
                options.graphics = kind
            case "--resolution":
                guard let resolution = Resolution(rawValue: value) else { return nil }
                options.resolution = resolution
            case "--render-scale":
                guard value == "full" || value == "adaptive" else { return nil }
                options.adaptiveScale = value == "adaptive"
            case "--record":
                options.record = value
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

public func json(_ text: String) -> String {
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

    public var stage: Stage
    public let options: Options
    public let input = Input()
    public let mouse = Mouse()
    private let title: String
    private var commands: [String: Command] = [:]
    private var server = nvmen.control.Server()
    private var graphics: Graphics?
    private var window: NSWindow?
    private var timer: Timer?
    private var frames = 0
    private var skipped = 0
    private var missed = false
    private let started = Date()
    private var ending = false
    private var lastClock: Date?
    private var lastPresent: Date?
    private var lastLink = Date()
    private var intervals = Timings()
    private var work = Timings()
    private var gaps = Recent()
    private var draws = Recent()
    private var advances = Recent()
    private var prepares = Recent()
    private var renders = Recent()
    private var awake: NSObjectProtocol?
    private var critical: NSObjectProtocol?
    private static var lock: Int32 = -1
    private var link: CADisplayLink?
    private var label: NSTextField?
    private var overlay = true
    private var recorder: Recorder?
    private var saving: [DispatchSemaphore] = []
    public var sound: SoundTap?
    public private(set) var recorded: URL?
    public var onRecorded: ((URL, Bool) -> Void)?
    private var lastLabel = Date.distantPast

    public init(title: String, stage: Stage, arguments: [String] = Array(CommandLine.arguments.dropFirst())) {
        guard let options = Options.parse(arguments) else {
            FileHandle.standardError.write(Options.usage.data(using: .utf8)!)
            exit(2)
        }
        self.title = title
        self.stage = stage
        self.options = options
        super.init()
    }

    public convenience init(title: String, picture: Picture, arguments: [String] = Array(CommandLine.arguments.dropFirst())) {
        self.init(title: title, stage: .picture(picture), arguments: arguments)
    }

    public convenience init(title: String, scene: Scene, arguments: [String] = Array(CommandLine.arguments.dropFirst())) {
        self.init(title: title, stage: .scene(scene), arguments: arguments)
    }

    private var picture: Bool {
        if case .picture = stage { return true }
        return false
    }

    private var stageName: String {
        switch stage {
        case .picture: return "picture"
        case .scene: return "scene"
        case .canvas: return "canvas"
        case .custom(let drawing): return drawing.name
        }
    }

    public var scene: Scene? {
        if case .scene(let scene) = stage { return scene }
        return nil
    }

    public var canvas: Canvas? {
        if case .canvas(let canvas) = stage { return canvas }
        return nil
    }

    public func handle(_ name: String, _ command: @escaping Command) {
        commands[name] = command
    }

    static func lockPath() -> String {
        let environment = ProcessInfo.processInfo.environment["TMPDIR"] ?? ""
        let base = environment.isEmpty ? NSTemporaryDirectory() : environment
        let folder = (base as NSString).appendingPathComponent("open-nvmen-\(getuid())")
        mkdir(folder, 0o700)
        return (folder as NSString).appendingPathComponent("program.lock")
    }

    private static func takeLock() {
        let descriptor = open(lockPath(), O_RDWR | O_CREAT | O_CLOEXEC, 0o600)
        guard descriptor >= 0 else { return }
        if flock(descriptor, LOCK_EX | LOCK_NB) != 0 {
            if getppid() != 1 {
                var bytes = [UInt8](repeating: 0, count: 32)
                let count = pread(descriptor, &bytes, 31, 0)
                let holder = count > 0 ? String(decoding: bytes[0..<count], as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines) : "another program"
                FileHandle.standardError.write("waiting for \(holder)\n".data(using: .utf8)!)
            }
            while flock(descriptor, LOCK_EX) != 0 && errno == EINTR {}
        }
        ftruncate(descriptor, 0)
        let text = Array("\(getpid())\n".utf8)
        _ = text.withUnsafeBytes { pwrite(descriptor, $0.baseAddress, $0.count, 0) }
        lock = descriptor
    }

    public func run() -> Never {
        Self.takeLock()
        let application = NSApplication.shared
        application.setActivationPolicy(.regular)
        var woken: IOPMAssertionID = 0
        if IOPMAssertionDeclareUserActivity("showing a window" as CFString, kIOPMUserActiveLocal, &woken) == kIOReturnSuccess { IOPMAssertionRelease(woken) }
        awake = ProcessInfo.processInfo.beginActivity(options: [.userInitiated, .idleDisplaySleepDisabled], reason: "drawing a window")
        application.delegate = self
        application.run()
        exit(0)
    }

    public func applicationDidFinishLaunching(_ notification: Notification) {
        let frame = NSRect(x: 0, y: 0, width: options.width, height: options.height)
        let traced: Bool
        if case .custom = stage { traced = true } else { traced = false }
        let retina = (options.resolution ?? (traced ? .points : .retina)) == .retina
        guard let graphics = makeGraphics(options.graphics, frame: frame, retina: retina) else {
            fail("\(options.graphics.rawValue) graphics could not start")
        }
        graphics.adaptiveScale = options.adaptiveScale
        guard server.start(std.string(options.session)) else {
            fail(String(server.error()))
        }
        let window = NSWindow(contentRect: frame, styleMask: [.titled, .closable, .miniaturizable, .resizable],
                              backing: .buffered, defer: false)
        window.title = title
        let content = NSView(frame: frame)
        content.wantsLayer = graphics.kind == .metal
        graphics.view.frame = content.bounds
        graphics.view.autoresizingMask = [.width, .height]
        content.addSubview(graphics.view)
        let label = NSTextField(labelWithString: "")
        label.font = NSFont.monospacedDigitSystemFont(ofSize: 11, weight: .medium)
        label.textColor = NSColor(white: 1, alpha: 0.92)
        label.backgroundColor = NSColor(white: 0, alpha: 0.45)
        label.drawsBackground = true
        label.frame = NSRect(x: 6, y: frame.height - 22, width: 260, height: 16)
        label.autoresizingMask = [.minYMargin, .maxXMargin]
        content.addSubview(label)
        self.label = label
        window.contentView = content
        window.delegate = self
        window.isReleasedWhenClosed = false
        window.center()
        window.collectionBehavior.insert([.moveToActiveSpace, .fullScreenPrimary])
        if NSApplication.shared.mainMenu == nil { NSApplication.shared.mainMenu = menu(title) }
        window.makeKeyAndOrderFront(nil)
        window.orderFrontRegardless()
        NSApplication.shared.activate()
        graphics.ready = { [weak self] in self?.retry() }
        self.graphics = graphics
        self.window = window
        input.start()
        mouse.start(graphics.view)
        startLink()
        let timer = Timer(timeInterval: 0.1, repeats: true) { [weak self] _ in self?.watch() }
        timer.tolerance = 0.02
        RunLoop.main.add(timer, forMode: .common)
        self.timer = timer
        updateActivity()
    }

    private func menu(_ title: String) -> NSMenu {
        let bar = NSMenu(), program = NSMenu(), view = NSMenu(title: "View"), window = NSMenu(title: "Window")
        program.addItem(withTitle: "Hide", action: #selector(NSApplication.hide(_:)), keyEquivalent: "h")
        program.addItem(.separator())
        program.addItem(withTitle: "Quit", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")
        let full = view.addItem(withTitle: "Enter Full Screen", action: #selector(NSWindow.toggleFullScreen(_:)), keyEquivalent: "f")
        full.keyEquivalentModifierMask = [.command, .control]
        window.addItem(withTitle: "Minimize", action: #selector(NSWindow.performMiniaturize(_:)), keyEquivalent: "m")
        window.addItem(withTitle: "Zoom", action: #selector(NSWindow.performZoom(_:)), keyEquivalent: "")
        for part in [program, view, window] {
            let item = NSMenuItem()
            item.submenu = part
            bar.addItem(item)
        }
        return bar
    }

    private func fullscreen(_ arguments: [String]) -> String {
        guard let window else { return failure("there is no window") }
        let now = window.styleMask.contains(.fullScreen)
        if arguments == ["on"] || arguments == ["off"] {
            if now != (arguments[0] == "on") { window.toggleFullScreen(nil) }
        } else if !arguments.isEmpty {
            return failure("usage: fullscreen [on | off]")
        }
        let allowed = window.collectionBehavior.contains(.fullScreenPrimary) && window.standardWindowButton(.zoomButton)?.isEnabled == true
        return success([("fullscreen", now ? "true" : "false"), ("allowed", allowed ? "true" : "false")])
    }

    private func startLink() {
        guard let graphics else { return }
        link?.invalidate()
        let link = graphics.view.displayLink(target: self, selector: #selector(displayed(_:)))
        link.add(to: .main, forMode: .common)
        self.link = link
        lastLink = Date()
    }

    private var drawing: Bool {
        guard let window else { return false }
        return window.isVisible && !window.isMiniaturized && window.occlusionState.contains(.visible)
    }

    private func updateActivity() {
        let wanted = drawing && NSApplication.shared.isActive
        if wanted, critical == nil {
            critical = ProcessInfo.processInfo.beginActivity(options: [.latencyCritical], reason: "drawing the front window at the display's rate")
        } else if !wanted, let critical {
            ProcessInfo.processInfo.endActivity(critical)
            self.critical = nil
        }
    }

    public func applicationDidBecomeActive(_ notification: Notification) { updateActivity() }

    public func applicationDidResignActive(_ notification: Notification) { updateActivity() }

    public func windowDidChangeOcclusionState(_ notification: Notification) {
        if !drawing { lastPresent = nil }
        updateActivity()
    }

    private func fail(_ message: String) -> Never {
        FileHandle.standardError.write("\(title): \(message)\n".data(using: .utf8)!)
        exit(1)
    }

    public func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }

    public func applicationWillTerminate(_ notification: Notification) {
        stopRecording()
        for wait in saving { _ = wait.wait(timeout: .now() + 20) }
        timer?.invalidate()
        link?.invalidate()
        input.stop()
        mouse.stop()
        server.stop()
    }

    var refreshRate: Int { max(window?.screen?.maximumFramesPerSecond ?? 60, 1) }

    @objc private func displayed(_ link: CADisplayLink) {
        lastLink = Date()
        tick()
    }

    private func watch() {
        let now = Date()
        graphics?.frameBudget = 1000 / Double(refreshRate)
        advanceClock(now)
        if !drawing, let scene, scene.updatesUnseen { scene.update?(scene) }
        if drawing, now.timeIntervalSince(lastLink) > 1 {
            lastPresent = nil
            startLink()
        }
        serve()
    }

    private func advanceClock(_ now: Date) {
        input.poll()
        if let lastClock {
            let seconds = min(now.timeIntervalSince(lastClock), 0.25)
            scene?.advance(by: seconds)
            canvas?.advance(by: seconds)
            if case .custom(let drawing) = stage { drawing.advance(by: seconds) }
        }
        lastClock = now
    }

    private var fps: Double { intervals.average > 0 ? 1000 / intervals.average : 0 }

    private func showRate(_ now: Date) {
        guard let label, overlay, now.timeIntervalSince(lastLabel) >= 0.5, let graphics else { return }
        lastLabel = now
        label.stringValue = String(format: " %.0f fps · %.1f ms · GPU %.1f ms · %@ ", fps, intervals.average, graphics.gpuMilliseconds,
                                   graphics.kind == .metal ? "Metal" : "OpenGL")
        label.sizeToFit()
    }

    private func tick(again: Bool = false) {
        guard let graphics, !ending else { return }
        let now = Date()
        advanceClock(now)
        if drawing {
            let advanced = Date()
            scene?.prepare()
            let prepared = Date()
            let shown = graphics.draw(stage)
            let spent = Date().timeIntervalSince(now) * 1000
            draws.add(spent, at: now)
            advances.add(advanced.timeIntervalSince(now) * 1000, at: now)
            prepares.add(prepared.timeIntervalSince(advanced) * 1000, at: now)
            renders.add(Date().timeIntervalSince(prepared) * 1000, at: now)
            if shown {
                if let lastPresent {
                    let gap = now.timeIntervalSince(lastPresent) * 1000
                    intervals.add(gap)
                    gaps.add(gap, at: now)
                }
                lastPresent = now
                work.add(spent)
                frames += 1
            } else {
                if !again { skipped += 1 }
                missed = true
            }
            showRate(now)
        }
        serve()
    }

    private func retry() {
        guard missed, drawing, !ending else { return }
        missed = false
        tick(again: true)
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
        let request = nvmen.control.parse(std.string(line))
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
        case "fullscreen":
            return fullscreen(arguments)
        case "front":
            window?.orderFrontRegardless()
            return success([("drawing", drawing ? "true" : "false")])
        case "overlay":
            if arguments == ["on"] || arguments == ["off"] {
                overlay = arguments[0] == "on"
                label?.isHidden = !overlay
                lastLabel = .distantPast
            } else if !arguments.isEmpty {
                return failure("usage: overlay [on | off]")
            }
            return success([("overlay", overlay ? "true" : "false")])
        case "key":
            return input.answer(arguments)
        case "mouse":
            return mouse.answer(arguments)
        case "light":
            guard let scene else { return failure("this program shows no scene") }
            return tracingCommand(arguments, scene)
        case "pause", "resume", "time", "step":
            if let canvas { return canvasCommand(name, arguments, canvas) }
            guard let scene else { return failure("this program shows no scene") }
            return sceneCommand(name, arguments, scene)
        case "camera", "sun":
            guard let scene else { return failure("this program shows no scene") }
            return sceneCommand(name, arguments, scene)
        case "features":
            guard let scene else { return failure("this program shows no scene") }
            return featureCommand(arguments, scene)
        case "record":
            return recordCommand(arguments)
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
            ("engine", json("Open Nvmen")),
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
            ("key", window.isKeyWindow ? "true" : "false"),
            ("stage", json(stageName)),
            ("fps", String(format: "%.2f", fps)),
            ("refresh_hz", String(refreshRate)),
            ("render_scale", String(format: "%.2f", graphics.renderScale)),
            ("overlay", overlay ? "true" : "false"),
            ("drawing", drawing ? "true" : "false"),
            ("skipped", String(skipped)),
            ("gap_max_ms", String(format: "%.3f", gaps.largest(within: 5))),
            ("draw_max_ms", String(format: "%.3f", draws.largest(within: 5))),
            ("advance_max_ms", String(format: "%.3f", advances.largest(within: 5))),
            ("prepare_max_ms", String(format: "%.3f", prepares.largest(within: 5))),
            ("render_max_ms", String(format: "%.3f", renders.largest(within: 5))),
            ("frame_ms", String(format: "%.3f", intervals.average)),
            ("cpu_ms", String(format: "%.3f", work.average)),
            ("gpu_ms", String(format: "%.3f", graphics.gpuMilliseconds)),
            ("gpu_passes_ms", "{" + graphics.gpuPasses.map { "\"\($0.name)\":" + String(format: "%.3f", $0.milliseconds) }.joined(separator: ",") + "}"),
        ] + sceneFields())
    }

    private func sceneFields() -> [(String, String)] {
        if let canvas {
            return [
                ("time", String(format: "%.4f", canvas.time)),
                ("paused", canvas.paused ? "true" : "false"),
                ("ticks", String(canvas.ticks)),
                ("layers", String(canvas.layers.count)),
                ("sprites", String(canvas.quads)),
            ]
        }
        guard let scene else { return [] }
        return [
            ("time", String(format: "%.4f", scene.time)),
            ("paused", scene.paused ? "true" : "false"),
            ("meshes", String(scene.meshes.count)),
            ("triangles", String(scene.triangles)),
        ]
    }

    private func featureCommand(_ arguments: [String], _ scene: Scene) -> String {
        let names = scene.features.names
        if arguments.count == 2, arguments[1] == "on" || arguments[1] == "off" {
            let chosen = arguments[0] == "all" ? names : [arguments[0]]
            guard chosen.allSatisfy(names.contains) else { return failure("no feature named \(arguments[0])") }
            for one in chosen {
                if arguments[1] == "on" { scene.features.off.remove(one) } else { scene.features.off.insert(one) }
            }
        } else if !arguments.isEmpty {
            return failure("usage: features [<name> | all] [on | off]")
        }
        let list = names.map { name -> String in
            let report = FeatureReports.shared.report(name)
            let failed = report.failed.map(json).joined(separator: ",")
            return "{\"name\":\(json(name)),\"on\":\(scene.features.off.contains(name) ? "false" : "true"),\"ready\":\(report.ready),\"failed\":[\(failed)]}"
        }.joined(separator: ",")
        return success([("features", "[\(list)]")])
    }

    private func clock(_ scene: Scene) -> String {
        success([("time", String(format: "%.4f", scene.time)), ("paused", scene.paused ? "true" : "false")])
    }

    private func list(_ v: nvmen.Vec3) -> String {
        String(format: "[%.3f,%.3f,%.3f]", v.x, v.y, v.z)
    }

    private func canvasCommand(_ name: String, _ arguments: [String], _ canvas: Canvas) -> String {
        let clock = { success([("time", String(format: "%.4f", canvas.time)), ("paused", canvas.paused ? "true" : "false"), ("ticks", String(canvas.ticks))]) }
        switch name {
        case "pause", "resume":
            guard arguments.isEmpty else { return failure("usage: \(name)") }
            canvas.paused = name == "pause"
            return clock()
        case "time":
            guard arguments.isEmpty else { return failure("a canvas plays forward only: use step SECONDS") }
            return clock()
        default:
            guard arguments.count == 1, let seconds = Double(arguments[0]), seconds.isFinite, seconds >= 0, seconds <= 600 else {
                return failure("usage: step SECONDS")
            }
            input.poll()
            canvas.advanceSteps(Int((seconds / canvas.step).rounded()))
            return clock()
        }
    }

    private func sceneCommand(_ name: String, _ arguments: [String], _ scene: Scene) -> String {
        switch name {
        case "pause":
            guard arguments.isEmpty else { return failure("usage: pause") }
            scene.paused = true
            return clock(scene)
        case "resume":
            guard arguments.isEmpty else { return failure("usage: resume") }
            scene.paused = false
            return clock(scene)
        case "step":
            guard arguments.count == 1, let seconds = Double(arguments[0]), seconds.isFinite, seconds >= 0 else {
                return failure("usage: step SECONDS")
            }
            scene.time += seconds
            return clock(scene)
        case "time":
            if arguments.isEmpty { return clock(scene) }
            guard arguments.count == 1, let seconds = Double(arguments[0]), seconds.isFinite, seconds >= 0 else {
                return failure("usage: time [SECONDS]")
            }
            scene.time = seconds
            return clock(scene)
        case "camera":
            if arguments == ["path"] {
                guard scene.hasPath else { return failure("this scene has no camera path") }
                scene.followsPath = true
            } else if !arguments.isEmpty {
                let values = arguments.compactMap { Float($0) }
                guard values.count == arguments.count, values.count == 6 || values.count == 7, values.allSatisfy({ $0.isFinite }) else {
                    return failure("usage: camera [path | X Y Z TARGET_X TARGET_Y TARGET_Z [FOV_DEGREES]]")
                }
                var camera = scene.view
                camera.position = nvmen.Vec3(x: values[0], y: values[1], z: values[2])
                camera.target = nvmen.Vec3(x: values[3], y: values[4], z: values[5])
                if values.count == 7 {
                    guard (1...170).contains(values[6]) else { return failure("the field of view is 1 to 170 degrees") }
                    camera.verticalFov = values[6] * .pi / 180
                }
                guard nvmen.length(camera.target - camera.position) > 0 else { return failure("the camera cannot look at itself") }
                scene.camera = camera
                scene.followsPath = false
            }
            let camera = scene.view
            return success([("position", list(camera.position)), ("target", list(camera.target)),
                            ("fov", String(format: "%.3f", camera.verticalFov * 180 / .pi)),
                            ("path", scene.followsPath && scene.hasPath ? "true" : "false")])
        default:
            if arguments == ["path"] {
                guard scene.sunPath != nil else { return failure("this scene has no sun path") }
                scene.followsSunPath = true
                scene.prepare()
            } else if !arguments.isEmpty {
                guard arguments.count == 2, let azimuth = Float(arguments[0]), let elevation = Float(arguments[1]),
                      azimuth.isFinite, (-90...90).contains(elevation) else {
                    return failure("usage: sun [path | AZIMUTH_DEGREES ELEVATION_DEGREES]")
                }
                scene.followsSunPath = false
                scene.environment.sun.azimuth = azimuth * .pi / 180
                scene.environment.sun.elevation = elevation * .pi / 180
            }
            let sun = scene.environment.sun
            return success([("azimuth", String(format: "%.3f", sun.azimuth * 180 / .pi)),
                            ("elevation", String(format: "%.3f", sun.elevation * 180 / .pi)),
                            ("direction", list(sun.direction())),
                            ("path", scene.followsSunPath && scene.sunPath != nil ? "true" : "false")])
        }
    }

    private func pixel(_ arguments: [String]) -> String {
        guard arguments.count == 2, let x = Int(arguments[0]), let y = Int(arguments[1]) else {
            return failure("usage: pixel X Y")
        }
        scene?.prepare()
        guard let pixels = graphics?.read(stage) else { return failure("the picture could not be read") }
        guard let colour = pixels.colour(x: x, y: y) else {
            return failure("(\(x), \(y)) is outside the \(pixels.width)x\(pixels.height) picture")
        }
        return success([("rgba", "[\(colour.red),\(colour.green),\(colour.blue),\(colour.alpha)]")])
    }

    private func screenshot(_ arguments: [String]) -> String {
        guard arguments.count == 1 else { return failure("usage: screenshot PATH") }
        let path = (arguments[0] as NSString).expandingTildeInPath
        scene?.prepare()
        guard let pixels = graphics?.read(stage) else { return failure("the picture could not be read") }
        guard writePNG(pixels, to: path) else { return failure("cannot write \(path)") }
        return success([("path", json(path)), ("pixels", "[\(pixels.width),\(pixels.height)]")])
    }

    public var recording: Bool { recorder != nil }

    public static func recordingPath(_ title: String, in folder: FileManager.SearchPathDirectory = .downloadsDirectory) -> URL? {
        guard let place = FileManager.default.urls(for: folder, in: .userDomainMask).first else { return nil }
        let stamp = DateFormatter()
        stamp.locale = Locale(identifier: "en_US_POSIX")
        stamp.dateFormat = "yyyy-MM-dd 'at' HH.mm.ss"
        return place.appendingPathComponent("\(title) \(stamp.string(from: Date())).mp4")
    }

    @discardableResult
    public func startRecording(_ url: URL) -> String? {
        guard recorder == nil else { return "already recording" }
        guard let graphics, graphics.kind == .metal else { return "recording needs Metal graphics" }
        guard !FileManager.default.fileExists(atPath: url.path) else { return "\(url.path) is already there" }
        let size = graphics.pixelSize
        do {
            let made = try Recorder(url: url, width: size.width, height: size.height, rate: 60, sound: sound)
            recorder = made
            graphics.recorder = made
            return nil
        } catch {
            return error.localizedDescription
        }
    }

    public func stopRecording() {
        guard let done = recorder else { return }
        recorder = nil
        graphics?.recorder = nil
        let wait = DispatchSemaphore(value: 0)
        saving.append(wait)
        done.finish { ok in
            wait.signal()
            DispatchQueue.main.async {
                self.recorded = done.url
                self.onRecorded?(done.url, ok)
            }
        }
    }

    private func recordCommand(_ arguments: [String]) -> String {
        switch arguments.first {
        case nil:
            break
        case "start":
            guard arguments.count <= 2, let url = arguments.count == 2 ? URL(fileURLWithPath: (arguments[1] as NSString).expandingTildeInPath) : Self.recordingPath(title) else {
                return failure("usage: record [start [PATH] | stop]")
            }
            if let problem = startRecording(url) { return failure(problem) }
        case "stop":
            stopRecording()
        default:
            return failure("usage: record [start [PATH] | stop]")
        }
        let counts = recorder?.counts ?? (written: 0, dropped: 0)
        return success([("recording", recording ? "true" : "false"), ("path", json(recorder?.url.path ?? recorded?.path ?? "")),
                        ("seconds", String(format: "%.2f", recorder?.seconds ?? 0)), ("frames", String(counts.written)), ("dropped", String(counts.dropped)),
                        ("pixels", "[\(recorder?.width ?? 0),\(recorder?.height ?? 0)]")])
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
