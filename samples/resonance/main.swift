import AppKit
import Foundation
import NumenHost
import NumenRender
import ResonanceCore

let names = ["Fire", "Drums", "Beacons", "Oath", "Bells", "Storm", "Dawn", "Silence"]
var flown: Flight?
let making = DispatchGroup()
DispatchQueue.global(qos: .userInitiated).async(group: making) { flown = Flight() }
let hall = Hall()
making.wait()
let flight = flown!
var show = resonance.Show()
if !show.start() {
    FileHandle.standardError.write("Resonance: \(String(show.error()))\n".data(using: .utf8)!)
}
let host = Host(title: "Resonance", scene: flight.scene)

struct Gaze {
    var yaw: Float = -0.35
    var pitch: Float = 0.42
    var held = -100.0
    var grip: SIMD2<Float>?
    var moved = false
}

typealias Look = (bar: Double, yaw: Float, pitch: Float)

let hallGuide: [Look] = [
    (0, -0.35, 0.42), (4, 0, 0.06), (8, 0.1, 0.08), (12, 0.9, 0.14), (16, 1.6, 0.34), (20, 2.2, 0.5), (24, 3.0, 0.55), (28, 4.2, 0.12), (32, 4.9, 0.1), (36, 5.6, 0.12), (40, 6.3, 0.1),
    (48, 7.4, 0.16), (52, 8.2, 0.1), (56, 8.8, 0.12), (58, 9.0, 0.35), (60, 9.2, 0.7),
    (96, 8.0, 0.5), (98, 8.1, 0.12), (106, 9.3, 0.14), (110, 9.9, 0.2), (118, 11.0, 0.4), (122, 4 * .pi, 0.26), (134, 13.2, 0.3), (144, 13.9, 0.5), (148, 14.2, 0.3),
    (155, 14.8, 0.12), (160, 15.7, 0.3), (168, 16.6, 0.75), (172, 17.2, 0.2), (180, 18.2, 0.3), (184.5, 18.5, 0.95),
    (204, 15.7, 0.12), (208, 16.9, 0.45), (212, 17.5, 0.12), (217, 18.5, 0.2), (220, 6 * .pi, 0.5), (224, 6 * .pi, 0.1), (234, 6 * .pi - 0.35, 0.42),
]
let flightGuide: [Look] = [(60, 0, 0.03), (66, -0.16, 0), (74, 0.18, 0), (82, -0.1, 0.02), (88, 0.12, 0), (96, 0, 0.02), (184.5, 0, 0.02), (190, 0.14, 0), (196, -0.05, 0), (200, 0.12, 0), (204, 0, 0.04)]

func guided(_ time: Double) -> SIMD2<Float> {
    let bar = time / resonance.barAt(1), guide = resonance.outside(time) ? flightGuide : hallGuide
    for k in 1..<guide.count where bar < guide[k].bar {
        let a = guide[k - 1], b = guide[k]
        let u = Float((bar - a.bar) / (b.bar - a.bar)), s = u * u * (3 - 2 * u)
        return SIMD2(a.yaw + (b.yaw - a.yaw) * s, a.pitch + (b.pitch - a.pitch) * s)
    }
    return SIMD2(guide[0].yaw, guide[0].pitch)
}

var gaze = Gaze()
var last = Date()
var output = Output.current()
var chosen: Bool?
var checked = Date()
var pressed: Set<String> = []
var shown = -1
var outside = false
var recordingDone = false
var note = ""
var captioned = Date.distantPast
let caption = NSTextField(labelWithString: "")
let hint = NSTextField(labelWithString: "")
let badge = NSImageView()
let emblem = NSImageView()
let credit = NSTextField(labelWithString: "Powered by Numen Engine ©")
let splashTime = 4.2
let countText = NSTextField(labelWithString: "")
var phase = Phase.splash(since: Date())
var lookedAt = false
var unveiled = Date.distantFuture

enum Phase: Equatable { case splash(since: Date), loading, counting(since: Date, said: Int), playing }

func applyOutput() {
    show.setHeadphones(chosen ?? output.headphones)
    show.setLatency(output.latency)
}

func beginRecording() {
    recordingDone = true
    guard host.options.record != "off" else { return }
    if let path = host.options.record {
        if let problem = host.startRecording(URL(fileURLWithPath: path)) { note = "Not recording: \(problem)" }
        return
    }
    for folder in [FileManager.SearchPathDirectory.downloadsDirectory, .moviesDirectory] {
        guard let url = Host.recordingPath("Resonance", in: folder) else { continue }
        guard let problem = host.startRecording(url) else {
            note = "Recording to \(url.deletingLastPathComponent().lastPathComponent)"
            return
        }
        note = "Not recording: \(problem)"
    }
}

func words(_ list: [String]) -> resonance.Words {
    var out = resonance.Words()
    for word in list { out.push_back(std.string(word)) }
    return out
}

func say(_ title: String, _ small: String) {
    if phase == .loading || counting(), caption.stringValue == title, hint.stringValue == small { return }
    caption.stringValue = title
    hint.stringValue = small
    captioned = Date()
}

func layOut(_ window: NSWindow, _ content: NSView) {
    for (label, size, alpha) in [(caption, 30.0, 0.95), (hint, 13.0, 0.75)] as [(NSTextField, Double, Double)] where label.superview == nil {
        label.font = NSFont.systemFont(ofSize: size, weight: size > 20 ? .thin : .regular)
        label.textColor = NSColor(white: 1, alpha: alpha)
        label.alignment = .center
        label.wantsLayer = true
        let shadow = NSShadow()
        shadow.shadowColor = NSColor(white: 0, alpha: 0.8)
        shadow.shadowBlurRadius = 6
        label.shadow = shadow
        label.autoresizingMask = [.width, .maxYMargin]
        content.addSubview(label)
        if size > 20, host.options.width == 960, host.options.height == 540, let screen = window.screen {
            let width = min(1440, screen.visibleFrame.width * 0.85), height = min(width * 9 / 16, screen.visibleFrame.height * 0.85)
            window.setContentSize(NSSize(width: width, height: height))
            window.center()
        }
    }
    caption.frame = NSRect(x: 0, y: 62, width: content.bounds.width, height: 42)
    hint.frame = NSRect(x: 0, y: 36, width: content.bounds.width, height: 20)
}

func counting() -> Bool {
    if case .counting = phase { return true }
    return false
}

func laySplash(_ content: NSView, _ now: Date) {
    guard case .splash(let since) = phase else {
        emblem.isHidden = true
        credit.isHidden = true
        return
    }
    if emblem.superview == nil {
        emblem.image = Bundle.main.url(forResource: "logo", withExtension: "svg").flatMap { NSImage(contentsOf: $0) }
        emblem.imageScaling = .scaleProportionallyUpOrDown
        credit.font = NSFont.systemFont(ofSize: 22, weight: .light)
        credit.textColor = NSColor(white: 1, alpha: 0.88)
        credit.alignment = .center
        for view in [emblem, credit] as [NSView] {
            view.wantsLayer = true
            content.addSubview(view)
        }
    }
    let w = content.bounds.width, h = content.bounds.height, wide = min(w * 0.52, 680)
    emblem.frame = NSRect(x: (w - wide) / 2, y: h * 0.5 - 30, width: wide, height: wide * 240 / 760)
    credit.frame = NSRect(x: 0, y: h * 0.5 - 92, width: w, height: 32)
    let gone = now.timeIntervalSince(since)
    let light = max(0, min(min(gone / 0.9, 1), (splashTime - gone) / 0.7))
    emblem.alphaValue = light
    credit.alphaValue = max(0, min(min((gone - 0.5) / 0.9, 1), (splashTime - gone) / 0.7))
}

func layCountdown(_ content: NSView) {
    if badge.superview == nil {
        badge.image = NSImage(systemSymbolName: "headphones", accessibilityDescription: "Headphones")?
            .withSymbolConfiguration(NSImage.SymbolConfiguration(pointSize: 120, weight: .ultraLight))
        badge.contentTintColor = NSColor(calibratedRed: 1, green: 0.86, blue: 0.62, alpha: 1)
        countText.font = NSFont.monospacedDigitSystemFont(ofSize: 76, weight: .ultraLight)
        countText.textColor = .white
        countText.alignment = .center
        for view in [badge, countText] as [NSView] {
            view.wantsLayer = true
            content.addSubview(view)
        }
    }
    let w = content.bounds.width, h = content.bounds.height
    badge.frame = NSRect(x: w / 2 - 110, y: h * 0.5 - 10, width: 220, height: 170)
    countText.frame = NSRect(x: 0, y: h * 0.5 - 200, width: w, height: 100)
}

func begin() {
    phase = .playing
    emblem.isHidden = true
    credit.isHidden = true
    badge.isHidden = true
    countText.isHidden = true
    captioned = .distantPast
}

func countdown(_ now: Date) {
    switch phase {
    case .splash(let since):
        if !lookedAt {
            lookedAt = true
            phase = .splash(since: now)
        } else if now.timeIntervalSince(since) >= splashTime {
            phase = .loading
            unveiled = now
        }
    case .loading:
        countText.stringValue = ""
        say("Put on your headphones", "Preparing the sound")
        if show.ready() { phase = .counting(since: now.addingTimeInterval(0.15), said: 4) }
    case .counting(let since, let said):
        let gone = now.timeIntervalSince(since), number = 3 - Int(max(gone, 0))
        say("Put on your headphones", "")
        if gone >= 3 {
            begin()
            show.play(0)
        } else if gone >= 0, number < said {
            countText.stringValue = "\(number)"
            show.tick(Int32(number))
            phase = .counting(since: since, said: number)
        }
        countText.alphaValue = 1 - 0.75 * max(gone - gone.rounded(.down), 0)
    case .playing:
        break
    }
}

func cutLight(_ clock: Double) -> Float {
    let bar = resonance.barAt(1)
    func since(_ b: Double) -> Double { clock - b * bar }
    var light: Float = 1
    for (b, down, up) in [(resonance.kToMountains, 1.5, 2.6), (resonance.kToHall, 1.5, 2.2), (resonance.kToDawn, 1.8, 3.6)] {
        if since(b) >= -down, since(b) < 0 { light *= Float(-since(b) / down) }
        if since(b) >= 0, since(b) < up { light *= Float(since(b) / up) }
    }
    let glory = since(resonance.kToFinale)
    if abs(glory) < 3 { light *= 1 + 5 * Float(exp(-abs(glory) / (glory < 0 ? 0.25 : 0.5))) }
    light *= Float(min(clock / 2.5, 1))
    return light
}

func mode() -> String { show.headphones() ? "Headphones" : "Speakers" }

func press(_ key: String) {
    switch key {
    case "1", "2", "3", "4", "5", "6", "7", "8":
        gaze.held = -100
        begin()
        show.jump(Int32(key)! - 1)
    case "space":
        show.pause(!show.paused())
        say(show.paused() ? "Paused" : names[Int(show.movement())], "")
    case "b":
        chosen = !show.headphones()
        applyOutput()
        say(mode(), show.headphones() ? "Sound is placed round your head" : "Sound is placed between your speakers")
    case "r":
        gaze.held = -100
    default:
        break
    }
}

func step(_ scene: Scene) {
    let now = Date(), dt = Float(min(now.timeIntervalSince(last), 0.1))
    last = now
    if now.timeIntervalSince(checked) > 1 {
        checked = now
        let found = Output.current()
        if found != output {
            if found.device != output.device { chosen = nil }
            output = found
            applyOutput()
        }
    }
    if show.playing(), phase != .playing { begin() }
    countdown(now)
    let clock = show.time(), away = phase != .playing || show.outside()
    if away != outside {
        outside = away
        host.stage = .scene(away ? flight.scene : hall.scene)
        if gaze.held < now.timeIntervalSinceReferenceDate {
            let want = guided(clock)
            gaze.yaw = away && phase != .playing ? 0 : want.x
            gaze.pitch = want.y
            gaze.held = -100
        }
    }
    for key in ["1", "2", "3", "4", "5", "6", "7", "8", "space", "b", "r"] {
        if host.input.isDown(key) {
            if pressed.insert(key).inserted { press(key) }
        } else {
            pressed.remove(key)
        }
    }
    let across = (host.input.isDown("right") ? 1 : 0) - (host.input.isDown("left") ? 1 : 0)
    let along = (host.input.isDown("up") ? 1 : 0) - (host.input.isDown("down") ? 1 : 0)
    if across != 0 || along != 0 {
        gaze.yaw += Float(across) * dt * 1.3
        gaze.pitch += Float(along) * dt * 0.9
        gaze.held = now.timeIntervalSinceReferenceDate
    }
    if gaze.grip == nil, now.timeIntervalSinceReferenceDate - gaze.held > 12 {
        let want = guided(show.time())
        let turn = (want.x - gaze.yaw).remainder(dividingBy: 2 * .pi)
        let ease = 1 - exp(-dt * 1.6)
        gaze.yaw += turn * ease
        gaze.pitch += (want.y - gaze.pitch) * ease
    }
    gaze.pitch = min(max(gaze.pitch, -1.2), 1.5)
    show.setHead(gaze.yaw, gaze.pitch)
    if away {
        flight.update(show, phase == .playing ? clock : resonance.barAt(Double(resonance.kSoar) + 2) + sin(now.timeIntervalSinceReferenceDate * 0.02))
        flight.scene.environment.tone.exposure = 1.15 * (phase == .playing ? cutLight(clock) : 0.3 * Float(min(max(now.timeIntervalSince(unveiled) / 1.2, 0), 1)))
    } else {
        hall.update(show)
        hall.scene.environment.tone.exposure = cutLight(clock)
    }

    if show.playing(), !recordingDone { beginRecording() }
    if host.recording, clock > resonance.showLength() + 2.6 { host.stopRecording() }

    let movement = Int(show.movement())
    if movement != shown, show.playing(), phase == .playing, names.indices.contains(movement) {
        shown = movement
        say(names[movement], movement == 0 ? "\(mode()) · drag to turn your head · click a drum or bell · 1–8 movements · space pause · B headphones or speakers" + (note.isEmpty ? "" : " · " + note) : "")
    }
    if let window = NSApplication.shared.windows.first(where: { $0.contentView != nil && $0.title == "Resonance" }), let content = window.contentView {
        layOut(window, content)
        laySplash(content, now)
        if phase == .loading || counting() { layCountdown(content) }
        let age = now.timeIntervalSince(captioned)
        caption.alphaValue = max(0, min(min(age / 0.8, 1), (5 - age) / 1.5))
        hint.alphaValue = max(0, min(min(age / 0.8, 1), (9 - age) / 1.5))
    }
}

hall.scene.cameraRig = { scene in
    var camera = scene.camera
    let c = cos(gaze.pitch)
    camera.position = v3(0, resonance.headHeight(), 0)
    camera.target = v3(sin(gaze.yaw) * c, resonance.headHeight() + sin(gaze.pitch), -cos(gaze.yaw) * c)
    camera.up = v3(-sin(gaze.yaw) * sin(gaze.pitch), c, cos(gaze.yaw) * sin(gaze.pitch))
    return camera
}
hall.scene.update = step
flight.scene.cameraRig = { _ in flight.camera(SIMD2(gaze.yaw, gaze.pitch)) }
flight.scene.update = step

func aimed() -> (kind: String, index: Int32)? {
    let ray = host.mouse.ray(hall.scene)
    var best: (String, Int32)?, nearest = Float.infinity
    func test(_ kind: String, _ index: Int32, _ centre: numen.Vec3, _ radius: Float) {
        let to = v3(centre.x - ray.origin.x, centre.y - ray.origin.y, centre.z - ray.origin.z)
        let along = numen.dot(to, ray.direction)
        guard along > 0, along < nearest, numen.dot(to, to) - along * along < radius * radius else { return }
        nearest = along
        best = (kind, index)
    }
    for k in 0..<resonance.drums() { test("drum", k, resonance.drumAt(k), 1.6) }
    for k in 0..<resonance.bells() {
        let p = resonance.bellAt(k)
        test("bell", k, v3(p.x, p.y - 1, p.z), 1.8)
    }
    return best
}

host.mouse.onDown = { button, _ in
    guard button == .left else { return }
    gaze.moved = false
}
host.mouse.onDragStart = { drag in
    guard drag.button == .left else { return }
    gaze.grip = SIMD2(gaze.yaw, gaze.pitch)
}
host.mouse.onDrag = { drag in
    guard drag.button == .left, let grip = gaze.grip else { return }
    gaze.yaw = grip.x - Float(drag.total.x) * 0.0032
    gaze.pitch = min(max(grip.y + Float(drag.total.y) * 0.0032, -1.2), 1.5)
    if abs(drag.total.x) + abs(drag.total.y) > 5 { gaze.moved = true }
}
host.mouse.onDragEnd = { _ in
    gaze.grip = nil
    gaze.held = Date().timeIntervalSinceReferenceDate
}
host.mouse.onUp = { button, _ in
    guard button == .left, !gaze.moved, !outside, let hit = aimed() else { return }
    if hit.kind == "drum" { show.hitDrum(hit.index) } else { show.hitBell(hit.index) }
}

host.handle("audio") { String(show.answer(words($0))) }
host.handle("show") { arguments in
    if arguments.first == "headphones" || arguments.first == "speakers" { chosen = arguments[0] == "headphones" }
    return String(show.command(words(arguments)))
}
host.handle("head") { arguments in
    if arguments == ["guide"] {
        gaze.held = -100
    } else if arguments.count == 2, let yaw = Float(arguments[0]), let pitch = Float(arguments[1]) {
        gaze.yaw = yaw
        gaze.pitch = pitch
        gaze.held = Date().timeIntervalSinceReferenceDate + 3600
    } else if !arguments.isEmpty {
        return failure("usage: head [guide | YAW PITCH]")
    }
    return success([("yaw", String(format: "%.3f", gaze.yaw)), ("pitch", String(format: "%.3f", gaze.pitch)), ("output", json(output.name)),
                    ("latency", String(format: "%.4f", output.latency)), ("bursts", String(hall.bursts))])
}

let tape = show
host.sound = SoundTap(rate: 48000, latency: { output.latency }, begin: { tape.record(20) }, end: { tape.record(0) },
                      read: { samples, frames in Int(tape.recorded(samples, Int32(frames))) }, age: { tape.recordedFor() })
host.onRecorded = { url, ok in say(ok ? "Saved" : "The recording failed", ok ? "\(url.lastPathComponent) in \(url.deletingLastPathComponent().lastPathComponent)" : "") }
applyOutput()
host.run()
