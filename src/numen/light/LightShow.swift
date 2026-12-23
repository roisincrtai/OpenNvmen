import Foundation
import Metal
import NumenLightCore

public enum LightReply {
    case done([(String, String)])
    case refused(String)
}

public enum Showcase {
    case palace
    case pharaoh
}

public final class LightShow {
    public let name = "light"
    private var show: numen.light.Show
    private let clock = NSLock()
    private var seconds = 0.0
    private var held = false
    private var drawn = -1.0
    private var metal: MetalLight?
    private var opengl: OpenGLLight?
    private var lastMilliseconds = 0.0
    private var lastDraw: Date?
    private var shownWidth = 0
    private var shownHeight = 0
    private var interval = 0.0
    public var mode = LightMode.hybrid
    public var samples: Int32 = 1
    public var denoise = true
    public var hardware = true

    public init(_ kind: Showcase) {
        show = numen.light.makeShow(kind == .palace ? .Palace : .Pharaoh)
    }

    public var time: Double {
        get { clock.lock(); defer { clock.unlock() }; return seconds }
        set { clock.lock(); seconds = newValue; clock.unlock() }
    }

    public var paused: Bool {
        get { clock.lock(); defer { clock.unlock() }; return held }
        set { clock.lock(); held = newValue; clock.unlock() }
    }

    public func advance(by step: Double) {
        clock.lock()
        if !held { seconds += step }
        clock.unlock()
    }

    private func prepare(width: Int, height: Int) {
        let stamp = Date()
        if let lastDraw {
            let step = stamp.timeIntervalSince(lastDraw)
            interval = interval == 0 ? step : interval * 0.9 + step * 0.1
        }
        lastDraw = stamp
        let now = time
        if drawn != now {
            numen.light.animateShow(&show, now)
            drawn = now
        }
        show.world.settings.width = Int32(width)
        show.world.settings.height = Int32(height)
        show.world.settings.mode = mode.code
        show.world.settings.samplesPerFrame = samples
        show.world.settings.denoise = denoise
        show.world.commit()
    }

    public func draw(into texture: MTLTexture, commands: MTLCommandBuffer) {
        if metal == nil { metal = MetalLight(device: texture.device) }
        guard let metal else { return }
        let same = texture.width == shownWidth && texture.height == shownHeight && metal.hasFrame
        if same && ((texture.storageMode == .shared && drawn == time) || metal.framesInFlight >= 2) {
            metal.present(into: texture, commands: commands)
            return
        }
        shownWidth = texture.width
        shownHeight = texture.height
        metal.hardware = hardware
        prepare(width: texture.width, height: texture.height)
        let started = Date()
        metal.encode(show.world, commands: commands)
        metal.present(into: texture, commands: commands)
        lastMilliseconds = Date().timeIntervalSince(started) * 1000
        show.world.advance()
    }

    public func drawOpenGL(width: Int, height: Int) {
        if opengl == nil { opengl = OpenGLLight() }
        guard let opengl else { return }
        prepare(width: width, height: height)
        opengl.render(show.world)
        opengl.present(framebuffer: 0, width: width, height: height)
        lastMilliseconds = opengl.milliseconds
        show.world.advance()
    }

    public func report() -> [(String, String)] {
        [("mode", "\"\(mode.rawValue)\""), ("samples", String(samples)), ("time", String(format: "%.4f", time)),
         ("paused", paused ? "true" : "false"), ("denoise", denoise ? "true" : "false"), ("accumulated", String(show.world.accumulated())),
         ("triangles", String(show.world.triangles())), ("light_ms", String(format: "%.3f", lastMilliseconds)),
         ("fps", String(format: "%.1f", interval > 0 ? 1 / interval : 0)),
         ("hardware", metal.map { hardware && $0.hardwareSupported } == true ? "true" : "false")]
    }

    public func light(_ arguments: [String]) -> LightReply {
        guard let first = arguments.first else { return .done(report()) }
        func toggle(_ apply: (Bool) -> Void) -> LightReply {
            guard arguments.count == 2, arguments[1] == "on" || arguments[1] == "off" else { return .refused("usage: light \(first) on|off") }
            apply(arguments[1] == "on")
            return .done(report())
        }
        switch first {
        case "mode":
            guard arguments.count == 2, let chosen = LightMode(rawValue: arguments[1]) else { return .refused("usage: light mode raster|hybrid|path") }
            mode = chosen
            return .done(report())
        case "samples":
            guard arguments.count == 2, let n = Int32(arguments[1]), n >= 1, n <= 64 else { return .refused("usage: light samples N, with N from 1 to 64") }
            samples = n
            return .done(report())
        case "denoise":
            return toggle { denoise = $0 }
        case "hardware":
            return toggle { hardware = $0 }
        case "status":
            return .done(report())
        default:
            return .refused("usage: light [mode raster|hybrid|path | samples N | denoise on|off | hardware on|off | status]")
        }
    }

    public func pause() -> LightReply {
        paused = true
        return .done(report())
    }

    public func resume() -> LightReply {
        paused = false
        return .done(report())
    }

    public func setTime(_ arguments: [String]) -> LightReply {
        guard let first = arguments.first else { return .done(report()) }
        guard arguments.count == 1, let t = Double(first), t >= 0 else { return .refused("usage: time [SECONDS], not negative") }
        time = t
        return .done(report())
    }
}
