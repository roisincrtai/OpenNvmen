import AppKit
import Foundation
import NumenEffects
import NumenHost
import NumenRender
import ResonanceCore

let names = ["Fire", "Drums", "Beacons", "Oath", "Bells", "Storm", "Dawn", "Grace"]
var readyFlight: Flight?
var readySea: Sea?
let making = DispatchGroup()
DispatchQueue.global(qos: .userInitiated).async(group: making) { readyFlight = Flight() }
DispatchQueue.global(qos: .userInitiated).async(group: making) { readySea = Sea() }
let hall = Hall()
making.wait()
let flight = readyFlight!
let sea = readySea!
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
    (160, 15.4, 0.16), (162.5, 16.1, 0.5), (164.5, 16.2, 0.5), (166, 16.3, -0.2), (167.2, 16.35, -0.2), (169, 16.35, 0.58), (172, 16.2, 0.5), (176, 16.4, 0.36), (179, 16.3, 0.16), (181, 16.3, 0.12), (184.5, 16.3, 0.3),
    (204, 15.7, 0.12), (208, 16.9, 0.45), (212, 17.5, 0.12), (217, 18.5, 0.2), (221.6, 6 * .pi, 0.5),
]
func guided(_ time: Double) -> SIMD2<Float> {
    let trip = resonance.tripAt(time)
    if trip >= 0 { return SIMD2(0.16 * Float(sin((time - resonance.tripFrom(trip)) * 0.19)), 0) }
    let bar = time / resonance.barAt(1), guide = hallGuide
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
var here = resonance.Place.Night
var staged = false
var recordingDone = false
var note = ""
var captioned = Date.distantPast
var credited = false
let hint = NSTextField(labelWithString: "")
var phase = Phase.waiting

enum Phase: Equatable { case waiting, splash(since: Date), loading(since: Date), counting(since: Date, said: Int), playing }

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

func gold(_ red: Double, _ green: Double, _ blue: Double) -> NSColor { NSColor(srgbRed: red, green: green, blue: blue, alpha: 1) }

let lettering = Lettering()

func write() {
    let warm = gold(1, 0.86, 0.6)
    func font(_ size: Double) -> NSFont { NSFont(name: "TimesNewRomanPSMT", size: size) ?? NSFont.systemFont(ofSize: size, weight: .light) }
    var slow = Lettering.Style(), quick = Lettering.Style()
    slow.forming = resonance.kHeraldHit
    slow.leaving = 1.8
    slow.swirl = 1.4
    lettering.add("logo", size: SIMD2(0.54, 0.54), centre: SIMD2(0, 0.17), spacing: 1.7, style: slow) { size in
        Bundle.main.url(forResource: "01", withExtension: "svg").flatMap { NSImage(contentsOf: $0) }?.draw(in: NSRect(origin: .zero, size: size))
    }
    slow.flame = 0.05
    slow.swirl = 0.5
    slow.wind = SIMD2(0.16, 0.5)
    slow.forming = 2.2
    lettering.add("name", inscription: "NVMEN", height: 128, colour: warm, centre: SIMD2(0, -0.175), tracking: 0.26, style: slow)
    lettering.add("name2", inscription: "APERTVM", height: 58, colour: warm, centre: SIMD2(0, -0.272), tracking: 0.36, spacing: 1.3, style: slow)
    slow.forming = 1.6
    slow.flame = 0.018
    lettering.add("credit", inscription: "MACHINA NVMINIS MOTVM ©", height: 34, colour: gold(0.86, 0.88, 1), centre: SIMD2(0, -0.375), tracking: 0.3, depth: 0.3, spacing: 1.1, style: slow)
    lettering.add("headphones", size: SIMD2(0.24, 0.24), centre: SIMD2(0, 0.17), spacing: 1.6) { size in
        let look = NSImage.SymbolConfiguration(pointSize: 260, weight: .ultraLight).applying(NSImage.SymbolConfiguration(paletteColors: [warm]))
        guard let symbol = NSImage(systemSymbolName: "headphones", accessibilityDescription: nil)?.withSymbolConfiguration(look) else { return }
        let fit = min(size.width / symbol.size.width, size.height / symbol.size.height)
        let wide = symbol.size.width * fit, high = symbol.size.height * fit
        symbol.draw(in: NSRect(x: (size.width - wide) / 2, y: (size.height - high) / 2, width: wide, height: high))
    }
    var burning = Lettering.Style()
    burning.flame = 0.026
    burning.swirl = 0.5
    burning.wind = SIMD2(0.16, 0.5)
    lettering.add("notice", text: "Put on your headphones", font: font(62), colour: warm, centre: SIMD2(0, -0.29), tracking: 4, spacing: 1.3, style: burning)
    var small = burning
    small.flame = 0.015
    lettering.add("spatial", text: "This is spatial audio: the sound moves all around you", font: font(42), colour: warm, centre: SIMD2(0, -0.375), tracking: 3, spacing: 1.2, style: small)
    quick.forming = 0.42
    quick.leaving = 0.55
    quick.swirl = 0.4
    quick.wind = SIMD2(0.1, 0.5)
    quick.flame = 0.085
    for n in 1...3 { lettering.add("\(n)", text: "\(n)", font: font(240), colour: .white, centre: SIMD2(0, -0.1), spacing: 1.7, style: quick) }
    var title = Lettering.Style()
    title.brightness = 1.4
    title.flame = 0.06
    title.swirl = 0.5
    title.wind = SIMD2(0.16, 0.5)
    for name in names { lettering.add(name, text: name.uppercased(), font: font(136), colour: warm, centre: SIMD2(0, -0.3), tracking: 24, spacing: 1.5, style: title) }
    quick.forming = 0.7
    quick.flame = 0.04
    quick.brightness = 1.5
    for name in ["Paused", "Headphones", "Speakers"] { lettering.add(name, text: name.uppercased(), font: font(88), colour: warm, centre: SIMD2(0, -0.3), tracking: 14, spacing: 1.4, style: quick) }
}

func say(_ title: String, _ small: String) {
    lettering.hideAll()
    lettering.show(title, for: 4.4)
    hint.stringValue = small
    captioned = Date()
}

func layOut(_ window: NSWindow, _ content: NSView) {
    if hint.superview == nil {
        hint.font = NSFont.systemFont(ofSize: 13)
        hint.textColor = NSColor(white: 1, alpha: 0.75)
        hint.alignment = .center
        hint.wantsLayer = true
        let shadow = NSShadow()
        shadow.shadowColor = NSColor(white: 0, alpha: 0.8)
        shadow.shadowBlurRadius = 6
        hint.shadow = shadow
        hint.autoresizingMask = [.width, .maxYMargin]
        content.addSubview(hint)
        if host.options.width == 960, host.options.height == 540, let screen = window.screen {
            let width = min(1440, screen.visibleFrame.width * 0.85), height = min(width * 9 / 16, screen.visibleFrame.height * 0.85)
            window.setContentSize(NSSize(width: width, height: height))
            window.center()
        }
    }
    hint.frame = NSRect(x: 0, y: 36, width: content.bounds.width, height: 20)
}

func begin() {
    phase = .playing
    lettering.hideAll()
    captioned = .distantPast
}

func countdown(_ now: Date) {
    defer {
        switch phase {
        case .waiting: show.setOpening(0)
        case .splash: show.setOpening(1)
        case .loading: show.setOpening(2)
        case .counting: show.setOpening(3)
        case .playing: show.setOpening(4)
        }
    }
    switch phase {
    case .waiting:
        if show.heralded(), hint.superview != nil {
            phase = .splash(since: now)
            beginRecording()
            show.herald()
            lettering.show("logo", for: resonance.kHeraldLeaves)
            lettering.show("name", for: resonance.kHeraldLeaves)
            lettering.show("name2", for: resonance.kHeraldLeaves)
        }
    case .splash(let since):
        let gone = now.timeIntervalSince(since)
        if gone > resonance.kHeraldHit + 0.6, !credited {
            credited = true
            lettering.show("credit", for: resonance.kHeraldLeaves - gone)
        }
        if gone >= resonance.kHeraldLength {
            phase = .loading(since: now)
            lettering.show("headphones")
            lettering.show("notice")
            lettering.show("spatial")
        }
    case .loading(let since):
        if show.ready(), now.timeIntervalSince(since) > 2.6 { phase = .counting(since: now, said: 4) }
    case .counting(let since, let said):
        let gone = now.timeIntervalSince(since), number = 3 - Int(gone)
        if gone >= 3 {
            begin()
            show.play(0)
        } else if number < said {
            lettering.show("\(number)", for: 0.72)
            show.tick(Int32(number))
            phase = .counting(since: since, said: number)
        }
    case .playing:
        break
    }
}

func cutLight(_ clock: Double) -> Float {
    var light: Float = 1
    for k in 0..<Int32(resonance.kTripCount) {
        for (at, down, up) in [(resonance.tripFrom(k), 0.9, k == Int32(resonance.kTripCount) - 1 ? 6.0 : 1.3), (resonance.tripTo(k), 0.8, 0.9)] where at > 0 {
            let gone = clock - at
            if gone >= -down, gone < 0 { light *= Float(-gone / down) }
            if gone >= 0, gone < up { light *= Float(gone / up) }
        }
    }
    light *= Float(min(clock / 2.5, 1))
    let over = clock - resonance.showLength()
    if over > -2.5 { light *= over < 2 ? Float((2 - over) / 4.5) : Float(min(max((over - 4) / 5, 0), 1)) }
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

func stage(_ place: resonance.Place) -> Scene {
    switch place {
    case .Hall: return hall.scene
    case .SeaDusk, .SeaNoon, .SeaNight, .SeaStorm, .SeaDawn, .Glow: return sea.scene
    default: return flight.scene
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
    let clock = show.time(), trip = phase == .playing ? resonance.tripAt(clock) : 0, now_ = resonance.tripPlace(trip)
    if now_ != here || !staged {
        staged = true
        here = now_
        outside = here != .Hall
        host.stage = .scene(stage(here))
        if gaze.held < now.timeIntervalSinceReferenceDate {
            let want = guided(clock)
            gaze.yaw = want.x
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
    let current = stage(here), fade = phase == .playing ? cutLight(clock) : 0
    var exposure = fade
    if here == .Hall {
        hall.update(show)
        exposure *= hall.exposure
    } else if current === sea.scene {
        sea.update(show, clock, here, resonance.tripFrom(trip))
        exposure *= sea.exposure
    } else {
        flight.update(show, clock, here)
        exposure *= flight.exposure
    }
    exposure = max(exposure, 0.002)
    current.environment.tone.exposure = exposure
    lettering.exposure = exposure
    if !current.features.items.contains(where: { $0 === lettering }) { current.features.append(lettering) }

    if host.recording, clock > resonance.showLength() + 2.6 { host.stopRecording() }

    let movement = Int(show.movement())
    if movement != shown, show.playing(), phase == .playing, names.indices.contains(movement) {
        shown = movement
        say(names[movement], movement == 0 ? "\(mode()) · drag to turn your head · click a drum or lamp · 1–8 movements · space pause · B headphones or speakers" + (note.isEmpty ? "" : " · " + note) : "")
    }
    if let window = NSApplication.shared.windows.first(where: { $0.contentView != nil && $0.title == "Resonance" }), let content = window.contentView {
        layOut(window, content)
        let age = now.timeIntervalSince(captioned)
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
write()
hall.scene.update = step
flight.scene.cameraRig = { _ in flight.camera(SIMD2(gaze.yaw, gaze.pitch)) }
flight.scene.update = step
sea.scene.cameraRig = { _ in sea.camera(SIMD2(gaze.yaw, gaze.pitch)) }
sea.scene.update = step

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
