import Foundation
import NumenAudio
import NumenHost

struct Tone {
    static func wave(_ samples: [Float], rate: Int, to path: String) -> Bool {
        var data = Data()
        func put32(_ v: UInt32) { withUnsafeBytes(of: v.littleEndian) { data.append(contentsOf: $0) } }
        func put16(_ v: UInt16) { withUnsafeBytes(of: v.littleEndian) { data.append(contentsOf: $0) } }
        data.append(contentsOf: Array("RIFF".utf8))
        put32(UInt32(36 + samples.count * 2))
        data.append(contentsOf: Array("WAVEfmt ".utf8))
        put32(16)
        put16(1)
        put16(1)
        put32(UInt32(rate))
        put32(UInt32(rate * 2))
        put16(2)
        put16(16)
        data.append(contentsOf: Array("data".utf8))
        put32(UInt32(samples.count * 2))
        let words = samples.map { Int16(max(-32768, min(32767, ($0 * 32767).rounded()))).littleEndian }
        words.withUnsafeBufferPointer { data.append(Data(buffer: $0)) }
        return FileManager.default.createFile(atPath: path, contents: data)
    }

    static func drone(rate: Int) -> [Float] {
        let count = rate * 4
        return (0..<count).map { i in
            let t = Float(i) / Float(rate)
            let swell = 0.6 + 0.4 * sin(2 * Float.pi * 0.5 * t)
            var v: Float = 0
            for (k, a) in [(1, 0.5), (2, 0.25), (3, 0.18), (5, 0.1), (8, 0.05)] as [(Float, Float)] {
                v += a * sin(2 * Float.pi * 110 * k * t)
            }
            return 0.55 * swell * v
        }
    }

    static func wind(rate: Int) -> [Float] {
        let count = rate * 6
        var seed: UInt32 = 12345
        var low: Float = 0
        var slow: Float = 0
        var raw = [Float](repeating: 0, count: count)
        for i in 0..<count {
            seed = seed &* 1664525 &+ 1013904223
            let white = Float(seed >> 8) / Float(1 << 24) * 2 - 1
            low += 0.04 * (white - low)
            slow += 0.0005 * (white - slow)
            let gust = 0.5 + 0.5 * sin(2 * Float.pi * Float(i) / Float(count) * 2)
            raw[i] = low * (0.6 + 0.4 * gust) + slow * 2
        }
        let blend = rate / 2
        var out = Array(raw[blend..<count])
        for i in 0..<blend {
            let t = Float(i) / Float(blend)
            out[count - blend * 2 + i] = out[count - blend * 2 + i] * (1 - t) + raw[i] * t
        }
        return out.map { $0 * 1.6 }
    }

    static func chime(rate: Int) -> [Float] {
        let count = rate * 2
        return (0..<count).map { i in
            let t = Float(i) / Float(rate)
            var v: Float = 0
            for (f, a, d) in [(880, 0.4, 1.2), (1320, 0.25, 0.8), (2217, 0.15, 0.5), (3520, 0.08, 0.3)] as [(Float, Float, Float)] {
                v += a * sin(2 * Float.pi * f * t) * exp(-t / d)
            }
            return v * min(1, t * 400)
        }
    }

    static func music(rate: Int) -> [Float] {
        let chords: [[Float]] = [[220, 261.63, 329.63], [174.61, 220, 261.63], [196, 246.94, 293.66], [164.81, 207.65, 246.94]]
        let beat = rate / 4
        var out = [Float](repeating: 0, count: beat * 32)
        for n in 0..<32 {
            let chord = chords[n / 8]
            let f = chord[n % 3] * (n % 6 < 3 ? 1 : 2)
            for i in 0..<beat {
                let t = Float(i) / Float(rate)
                let pad = chord.reduce(Float(0)) { $0 + 0.05 * sin(2 * Float.pi * $1 * Float(n * beat + i) / Float(rate)) }
                out[n * beat + i] = 0.25 * sin(2 * Float.pi * f * t) * exp(-t * 6) + pad
            }
        }
        return out
    }
}

let folder = FileManager.default.temporaryDirectory.appendingPathComponent("open-numen-soundscape-\(getpid())").path
try? FileManager.default.createDirectory(atPath: folder, withIntermediateDirectories: true)
var audio = numen.audio.Engine()
if !audio.start(std.string(""), 0, 256) {
    FileHandle.standardError.write("soundscape: no audio device: \(String(audio.error()))\n".data(using: .utf8)!)
}
let rate = Int(audio.sampleRate())
for (name, samples, voices, sourceRate) in [("drone", Tone.drone(rate: 48000), 2, 48000), ("wind", Tone.wind(rate: 48000), 1, 48000),
                                            ("chime", Tone.chime(rate: 44100), 6, 44100)] as [(String, [Float], Int32, Int)] {
    let path = "\(folder)/\(name).wav"
    if !Tone.wave(samples, rate: sourceRate, to: path) || !audio.load(std.string(name), std.string(path), voices) {
        FileHandle.standardError.write("soundscape: \(name): \(String(audio.error()))\n".data(using: .utf8)!)
    }
}
let musicPath = "\(folder)/music.wav"
if Tone.wave(Tone.music(rate: 44100), rate: 44100, to: musicPath) {
    _ = audio.loadMusic(std.string("theme"), std.string(musicPath), true)
}

audio.setBusVolume(std.string("master"), 0.5)
audio.setBusVolume(std.string("music"), 0.6)
audio.setBusVolume(std.string("ambience"), 0.5)
audio.setListener(0, 0, 0, 0, 0, -1)
audio.addZone(0, 0, 0, 4, 12, 1.6, 2.4, 0.35)
_ = audio.music(std.string("theme"), 2)
_ = audio.play(std.string("wind"), std.string("ambience"), 0.5)
let radius: Float = 8
let period: Double = 6
let drone = audio.playAt(std.string("drone"), std.string("effects"), 0.9, 0, 0, -radius, true)
_ = rate

struct Orbit {
    var angle: Double = 0
    var position = SIMD3<Float>(0, 0, -8)
    var occlusion: Float = 0
    var chimes = 0
    var lastChime: Double = 0
    var pulse: Double = 10
}

var orbit = Orbit()
let started = Date()
let aspect = Float(540.0 / 960.0)

func point(_ x: Float, _ z: Float) -> SIMD2<Float> { SIMD2(x / 11 * aspect, -z / 11) }

func quad(_ a: SIMD2<Float>, _ b: SIMD2<Float>, _ c: SIMD2<Float>, _ d: SIMD2<Float>, _ colour: Colour) -> [Triangle] {
    [Triangle(a, b, c, colour: colour), Triangle(a, c, d, colour: colour)]
}

func ring(_ cx: Float, _ cz: Float, _ r: Float, _ width: Float, _ colour: Colour, segments: Int = 72) -> [Triangle] {
    var out: [Triangle] = []
    for i in 0..<segments {
        let a0 = Float(i) / Float(segments) * 2 * .pi
        let a1 = Float(i + 1) / Float(segments) * 2 * .pi
        let inner = r - width / 2, outer = r + width / 2
        out += quad(point(cx + inner * cos(a0), cz + inner * sin(a0)), point(cx + outer * cos(a0), cz + outer * sin(a0)),
                    point(cx + outer * cos(a1), cz + outer * sin(a1)), point(cx + inner * cos(a1), cz + inner * sin(a1)), colour)
    }
    return out
}

func disc(_ cx: Float, _ cz: Float, _ r: Float, _ colour: Colour) -> [Triangle] {
    (0..<32).map { i in
        let a0 = Float(i) / 32 * 2 * .pi, a1 = Float(i + 1) / 32 * 2 * .pi
        return Triangle(point(cx, cz), point(cx + r * cos(a0), cz + r * sin(a0)), point(cx + r * cos(a1), cz + r * sin(a1)), colour: colour)
    }
}

func shade(_ base: (Float, Float, Float), _ level: Float) -> Colour {
    let k = min(1, 0.35 + level * 2.5)
    return Colour(UInt8(base.0 * k * 255), UInt8(base.1 * k * 255), UInt8(base.2 * k * 255))
}

func draw() -> Picture {
    var triangles: [Triangle] = []
    triangles += ring(0, 0, 12, 0.08, Colour(40, 52, 88))
    triangles += ring(0, 0, 4, 0.08, Colour(56, 72, 120))
    triangles += ring(0, 0, radius, 0.05, Colour(70, 80, 110))
    triangles += quad(point(4.5, 2), point(10.5, 2), point(10.5, 2.6), point(4.5, 2.6), Colour(150, 140, 120))
    if orbit.pulse < 1.5 {
        let fade = Float(1 - orbit.pulse / 1.5)
        triangles += ring(orbit.position.x, orbit.position.z, 0.8 + Float(orbit.pulse) * 4, 0.12,
                          Colour(UInt8(250 * fade), UInt8(204 * fade), UInt8(21 * fade)))
    }
    let effects = audio.meter(std.string("effects"))
    let glow = 0.45 + effects * 1.5
    triangles += disc(orbit.position.x, orbit.position.z, glow, shade((0.98, 0.45, 0.2), effects))
    triangles += [Triangle(point(0, -0.9), point(-0.55, 0.5), point(0.55, 0.5), colour: Colour(99, 102, 241))]
    let names = ["master", "music", "effects", "voice", "ambience"]
    let colours: [(Float, Float, Float)] = [(0.9, 0.9, 0.9), (0.4, 0.8, 1), (1, 0.5, 0.2), (0.6, 1, 0.5), (0.7, 0.6, 1)]
    for (i, name) in names.enumerated() {
        let level = min(1, audio.meter(std.string(name)))
        let x0 = -0.95 + Float(i) * 0.05, x1 = x0 + 0.035
        let y0: Float = -0.95, y1 = y0 + 0.02 + level * 0.6
        triangles += quad(SIMD2(x0, y0), SIMD2(x1, y0), SIMD2(x1, y1), SIMD2(x0, y1), shade(colours[i], level))
    }
    return Picture(clear: Colour(14, 18, 34), triangles: triangles)
}

let host = Host(title: "Soundscape - Open Numen", picture: draw())

func step() {
    let t = Date().timeIntervalSince(started)
    orbit.angle = t / period * 2 * .pi
    let x = Float(sin(orbit.angle)) * radius
    let z = -Float(cos(orbit.angle)) * radius
    let speed = Float(2 * Double.pi / period) * radius
    let vx = Float(cos(orbit.angle)) * speed
    let vz = Float(sin(orbit.angle)) * speed
    orbit.position = SIMD3(x, 0, z)
    let behind = x > 4.5 && x < 10.5 && z > 2.3
    orbit.occlusion += ((behind ? 1 : 0) - orbit.occlusion) * 0.1
    audio.move(drone, x, 0, z, vx, 0, vz)
    audio.occlude(drone, orbit.occlusion)
    if t - orbit.lastChime > 4 {
        orbit.lastChime = t
        orbit.chimes += 1
        orbit.pulse = 0
        _ = audio.playAt(std.string("chime"), std.string("effects"), 0.7, x, 0, z, false)
    }
    orbit.pulse += 1.0 / 60.0
    audio.update()
    host.stage = .picture(draw())
}

host.handle("audio") { arguments in
    var words = numen.audio.Words()
    for word in arguments { words.push_back(std.string(word)) }
    return String(audio.answer(words))
}

host.handle("scene") { _ in
    success([
        ("emitter", "[\(orbit.position.x),\(orbit.position.y),\(orbit.position.z)]"),
        ("angle", String(format: "%.4f", orbit.angle.truncatingRemainder(dividingBy: 2 * .pi))),
        ("occlusion", String(format: "%.3f", orbit.occlusion)),
        ("chimes", String(orbit.chimes)),
        ("voice", String(drone)),
    ])
}

let timer = Timer(timeInterval: 1.0 / 60.0, repeats: true) { _ in step() }
RunLoop.main.add(timer, forMode: .common)
host.run()
