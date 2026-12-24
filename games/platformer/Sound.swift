import Foundation
import NumenAudio
import NumenSound

typealias Instrument = numen.audio.Instrument

struct Noise {
    var state: UInt32
    init(_ seed: UInt32) { state = seed == 0 ? 7 : seed }
    mutating func white() -> Float {
        state ^= state << 13
        state ^= state >> 17
        state ^= state << 5
        return Float(state >> 8) / 8388608 - 1
    }
    mutating func unit() -> Float { (white() + 1) / 2 }
    mutating func range(_ a: Float, _ b: Float) -> Float { a + (b - a) * unit() }
}

struct Pole {
    var y: Float = 0
    var a: Float
    init(_ cutoff: Float, _ rate: Float) { a = 1 - exp(-2 * .pi * cutoff / rate) }
    mutating func low(_ x: Float) -> Float {
        y += a * (x - y)
        return y
    }
    mutating func high(_ x: Float) -> Float { x - low(x) }
}

struct Band {
    var b0: Float = 0, b2: Float = 0, a1: Float = 0, a2: Float = 0
    var x1: Float = 0, x2: Float = 0, y1: Float = 0, y2: Float = 0
    init(_ centre: Float, _ q: Float, _ rate: Float) { set(centre, q, rate) }
    mutating func set(_ centre: Float, _ q: Float, _ rate: Float) {
        let w = 2 * Float.pi * min(centre, rate * 0.45) / rate
        let alphaQ = sin(w) / (2 * q)
        let a0 = 1 + alphaQ
        b0 = alphaQ / a0
        b2 = -alphaQ / a0
        a1 = -2 * cos(w) / a0
        a2 = (1 - alphaQ) / a0
    }
    mutating func run(_ x: Float) -> Float {
        let y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2
        x2 = x1
        x1 = x
        y2 = y1
        y1 = y
        return y
    }
}

func render(_ seconds: Float, _ rate: Int32, peak: Float = 0.8, _ body: (Float, Int) -> Float) -> Samples {
    let n = Int(seconds * Float(rate))
    var out = [Float](repeating: 0, count: n)
    var top: Float = 1e-6
    for i in 0..<n {
        let x = body(Float(i) / Float(rate), i)
        out[i] = x
        top = max(top, abs(x))
    }
    var s = Samples()
    s.reserve(n)
    let k = peak / top
    for x in out { s.push_back(x * k) }
    return s
}

func env(_ t: Float, attack: Float, decay: Float) -> Float { min(1, t / max(attack, 1e-4)) * exp(-max(0, t - attack) / decay) }

func combine(_ parts: [Samples], _ gains: [Float]) -> Samples {
    var result = parts[0]
    for k in 1..<parts.count { result = numen.audio.mixed(result, parts[k], k == 1 ? gains[0] : 1, gains[k]) }
    return numen.audio.normalised(result, 0.85)
}

func notes(_ kind: Instrument, _ list: [(Float, Float, Int32, Float)], tempo: Float, rate: Int32, seed: UInt32) -> Samples {
    let beat = 60 / tempo
    var end: Float = 0
    for n in list { end = max(end, (n.0 + n.1) * beat + 2.5) }
    let count = Int(end * Float(rate))
    var out = [Float](repeating: 0, count: count)
    for (k, n) in list.enumerated() {
        let note = numen.audio.instrument(kind, n.2, n.1 * beat, n.3, rate, seed &+ UInt32(k))
        let start = Int(n.0 * beat * Float(rate))
        var i = 0
        for x in note {
            if start + i < count { out[start + i] += x }
            i += 1
        }
    }
    var s = Samples()
    s.reserve(count)
    for x in out { s.push_back(x) }
    return numen.audio.normalised(s, 0.8)
}

func song(tempo: Float, beats: Int32, _ tracks: [(Instrument, Float, [(Float, Float, Int32, Float)])]) -> numen.audio.Song {
    var s = numen.audio.Song()
    s.tempo = tempo
    s.beats = beats
    for (kind, volume, list) in tracks {
        var t = numen.audio.Track()
        t.instrument = kind
        t.volume = volume
        for n in list {
            var note = numen.audio.Note()
            note.beat = n.0
            note.length = n.1
            note.pitch = n.2
            note.velocity = n.3
            t.notes.push_back(note)
        }
        s.tracks.push_back(t)
    }
    return s
}

func chords(_ roots: [[Int32]], beatsEach: Float, velocity: Float) -> [(Float, Float, Int32, Float)] {
    var out: [(Float, Float, Int32, Float)] = []
    for (i, chord) in roots.enumerated() {
        for p in chord { out.append((Float(i) * beatsEach, beatsEach * 0.98, p, velocity)) }
    }
    return out
}

func arpeggio(_ roots: [[Int32]], beatsEach: Float, step: Float, velocity: Float, octave: Int32 = 12) -> [(Float, Float, Int32, Float)] {
    var out: [(Float, Float, Int32, Float)] = []
    for (i, chord) in roots.enumerated() {
        let pattern = [chord[0], chord[1], chord[2], chord[0] + octave, chord[2], chord[1]]
        var b: Float = 0
        var k = 0
        while b < beatsEach - 0.01 {
            out.append((Float(i) * beatsEach + b, step * 1.6, pattern[k % pattern.count] + octave, velocity * (k % 2 == 0 ? 1 : 0.8)))
            b += step
            k += 1
        }
    }
    return out
}

func melody(_ line: [(Float, Int32)], start: Float = 0, velocity: Float = 0.7) -> [(Float, Float, Int32, Float)] {
    var out: [(Float, Float, Int32, Float)] = []
    var b = start
    for (length, pitch) in line {
        if pitch > 0 { out.append((b, length * 0.95, pitch, velocity)) }
        b += length
    }
    return out
}

func titleSong() -> numen.audio.Song {
    let prog: [[Int32]] = [[50, 53, 57], [46, 50, 53], [53, 57, 60], [48, 52, 55], [50, 53, 57], [46, 50, 53], [43, 46, 50], [45, 49, 52]]
    let tune: [(Float, Int32)] = [(1.5, 69), (0.5, 67), (1, 65), (1, 64), (2, 62), (1, 65), (1, 69), (3, 70), (1, 69), (1.5, 72), (0.5, 70), (1, 69), (1, 67), (4, 64),
                                  (1.5, 69), (0.5, 67), (1, 65), (1, 64), (2, 62), (1, 60), (1, 62), (2, 65), (2, 64), (1, 62), (1, 61), (2, 62), (4, 0)]
    var bass: [(Float, Float, Int32, Float)] = []
    for (i, c) in prog.enumerated() {
        bass.append((Float(i) * 4, 1.9, c[0] - 12, 0.7))
        bass.append((Float(i) * 4 + 2, 1.9, c[0] - 12, 0.55))
    }
    return song(tempo: 76, beats: 32, [
        (.Pad, 0.32, chords(prog, beatsEach: 4, velocity: 0.55)),
        (.Pluck, 0.22, arpeggio(prog, beatsEach: 4, step: 0.5, velocity: 0.5)),
        (.Bell, 0.3, melody(tune, velocity: 0.6)),
        (.Bass, 0.34, bass),
    ])
}

func endingSong() -> numen.audio.Song {
    let prog: [[Int32]] = [[50, 54, 57], [55, 59, 62], [47, 50, 54], [57, 61, 64], [50, 54, 57], [55, 59, 62], [57, 61, 64], [50, 54, 57]]
    let tune: [(Float, Int32)] = [(1.5, 66), (0.5, 64), (1, 62), (1, 66), (2, 69), (2, 71), (2, 74), (1, 73), (1, 71), (4, 69),
                                  (1.5, 66), (0.5, 67), (1, 69), (1, 71), (2, 74), (2, 73), (1, 71), (1, 69), (2, 73), (4, 74)]
    var bass: [(Float, Float, Int32, Float)] = []
    for (i, c) in prog.enumerated() { bass.append((Float(i) * 4, 3.8, c[0] - 12, 0.65)) }
    return song(tempo: 70, beats: 32, [
        (.Pad, 0.34, chords(prog, beatsEach: 4, velocity: 0.55)),
        (.Pluck, 0.2, arpeggio(prog, beatsEach: 4, step: 0.5, velocity: 0.45)),
        (.Bell, 0.32, melody(tune, velocity: 0.62)),
        (.Bass, 0.32, bass),
    ])
}

final class Audio {
    let sound = Soundtrack(master: 0.7)
    var rate: Int32 { sound.rate }
    private var stored: Set<String> = []
    private var wanted: String?
    private var playing: String?
    private var voice: UInt32 = 0
    private var beds: [String] = []
    private var bedScene = ""
    private var torchKeys: [String] = []
    private let making = DispatchQueue(label: "org.opennumen.games.platformer.music", qos: .utility)
    var musicOn = true

    init() {
        effects()
        let r = rate
        let moods: [(String, numen.audio.Mood)] = [
            ("music.forest", sound.mood(.Adventure, root: 57, minor: false, tempo: 92, bars: 16, energy: 0.42, seed: 3)),
            ("music.cave", sound.mood(.Space, root: 50, minor: true, tempo: 66, bars: 16, energy: 0.3, seed: 5)),
            ("music.stream", sound.mood(.Calm, root: 55, minor: false, tempo: 96, bars: 16, energy: 0.5, seed: 7)),
            ("music.ruin", sound.mood(.Night, root: 52, minor: true, tempo: 76, bars: 16, energy: 0.4, seed: 11)),
            ("music.boss", sound.mood(.Action, root: 52, minor: true, tempo: 140, bars: 8, energy: 0.9, seed: 13)),
            ("music.map", sound.mood(.Calm, root: 62, minor: false, tempo: 72, bars: 8, energy: 0.3, seed: 17)),
        ]
        let custom: [(String, numen.audio.Song)] = [("music.title", titleSong()), ("music.ending", endingSong())]
        making.async { [weak self] in
            for (name, s) in custom {
                let samples = numen.audio.render(s, r)
                DispatchQueue.main.async { self?.arrive(name, samples) }
            }
            for (name, mood) in moods {
                let samples = numen.audio.render(numen.audio.compose(mood), r)
                DispatchQueue.main.async { self?.arrive(name, samples) }
            }
        }
    }

    private func arrive(_ name: String, _ samples: Samples) {
        sound.store(name, samples, voices: 2)
        stored.insert(name)
        if wanted == name && playing != name { start(name) }
    }

    private func start(_ name: String) {
        if playing != nil { sound.engine.stop(voice, 2.0) }
        voice = sound.engine.loop(std.string(name), std.string("music"), 0.5, 2.5)
        playing = name
    }

    func music(_ name: String?) {
        guard name != wanted else { return }
        wanted = name
        guard let name else {
            if playing != nil { sound.engine.stop(voice, 2.0) }
            playing = nil
            return
        }
        if stored.contains(name) { start(name) }
    }

    func setMusic(_ on: Bool) {
        guard on != musicOn else { return }
        musicOn = on
        sound.engine.setBusVolume(std.string("music"), on ? 1 : 0)
    }

    func scene(_ key: String) {
        guard key != bedScene else { return }
        for b in beds { sound.stop(b, fade: 2.5) }
        beds = []
        bedScene = key
        let r = rate
        func bed(_ name: String, _ volume: Float, takes: Int = 3, at: numen.Vec3? = nil, near: Float = 1, far: Float = 100, _ make: @escaping (UInt32) -> Samples) {
            let k = key + "." + name
            sound.endless(k, takes: takes, volume: volume, fade: 3, drift: 0.3, at: at, near: near, far: far, make)
            beds.append(k)
        }
        switch key {
        case "forest", "title":
            bed("wind", 0.32) { numen.audio.wind(r, 14, 0.22, $0) }
            bed("birds", 0.2) { numen.audio.birds(r, 14, $0) }
            bed("crickets", 0.14) { crickets(r, 12, dense: true, $0) }
        case "cave":
            bed("drone", 0.16) { numen.audio.drone(r, 14, 49, $0) }
            bed("rumble", 0.12) { numen.audio.rumble(r, 14, $0) }
            bed("water", 0.07) { numen.audio.bubbling(r, 14, $0) }
        case "stream":
            bed("water", 0.42) { numen.audio.stream(r, 14, $0) }
            bed("wind", 0.24) { numen.audio.wind(r, 14, 0.35, $0) }
            bed("birds", 0.26) { numen.audio.birds(r, 14, $0) }
        case "ruin":
            bed("wind", 0.34) { numen.audio.wind(r, 14, 0.55, $0) }
            bed("crickets", 0.1) { crickets(r, 12, dense: false, $0) }
        case "map":
            bed("wind", 0.22) { numen.audio.wind(r, 14, 0.18, $0) }
        default:
            bed("wind", 0.2) { numen.audio.wind(r, 14, 0.15, $0) }
            bed("birds", 0.3) { numen.audio.birds(r, 14, $0) }
        }
    }

    func torches(_ near: [V2], waterfalls: [V2]) {
        let wantedKeys = near.indices.map { "torch\($0)" } + waterfalls.indices.map { "fall\($0)" }
        for k in torchKeys where !wantedKeys.contains(k) { sound.stop(k, fade: 1) }
        let r = rate
        for (i, p) in near.enumerated() {
            let k = "torch\(i)"
            if !torchKeys.contains(k) {
                sound.endless(k, takes: 2, volume: 0.5, fade: 1.5, drift: 0.2, bus: "ambience", at: numen.Vec3(x: p.x, y: p.y, z: 0), near: 1.5, far: 12) {
                    numen.audio.crackle(r, 9, $0)
                }
            }
            sound.move(k, to: numen.Vec3(x: p.x, y: p.y, z: 0))
        }
        for (i, p) in waterfalls.enumerated() {
            let k = "fall\(i)"
            if !torchKeys.contains(k) {
                sound.endless(k, takes: 2, volume: 0.6, fade: 2, drift: 0.2, bus: "ambience", at: numen.Vec3(x: p.x, y: p.y, z: 0), near: 2, far: 22) {
                    numen.audio.stream(r, 10, $0)
                }
            }
        }
        torchKeys = wantedKeys
    }

    func listen(_ at: V2) {
        sound.listen(at: numen.Vec3(x: at.x, y: at.y, z: 7), facing: numen.Vec3(x: 0, y: 0, z: -1))
    }

    func cue(_ c: SoundCue) {
        let range = (c.pitch * 0.94)...(c.pitch * 1.06)
        if let p = c.at {
            sound.call(c.name, at: numen.Vec3(x: p.x, y: p.y, z: 0), volume: c.volume, near: 5, far: 34, pitch: range)
        } else {
            sound.call(c.name, volume: c.volume, pitch: range)
        }
    }

    func update() { sound.update() }

    private func effects() {
        let r = rate
        let fs = Float(r)
        sound.variants("step.soft", count: 10, voices: 4) { numen.audio.footstep(r, 0, $0) }
        sound.variants("step.stone", count: 10, voices: 4) { numen.audio.footstep(r, 1, $0) }
        sound.variants("step.gravel", count: 10, voices: 4) { numen.audio.footstep(r, 2, $0) }
        sound.variants("step.wood", count: 10, voices: 4) { numen.audio.footstep(r, 3, $0) }
        sound.variants("hoof", count: 8, voices: 4) { seed in
            let s = numen.audio.footstep(r, 1, seed)
            return numen.audio.mixed(s, thump(r, 70, 0.12, seed), 0.8, 0.9)
        }
        sound.variants("rock", count: 6, voices: 4) { seed in numen.audio.mixed(numen.audio.footstep(r, 1, seed), thump(r, 120, 0.08, seed), 0.7, 0.6) }
        sound.variants("step.water", count: 10, voices: 4) { seed in
            var n = Noise(seed)
            var band = Band(1400, 1.2, fs)
            var bubbles: [(Float, Float, Float)] = []
            for _ in 0..<5 { bubbles.append((n.range(0.0, 0.12), n.range(700, 2200), n.range(0.3, 0.8))) }
            return render(0.3, r) { t, _ in
                var x = band.run(n.white()) * env(t, attack: 0.004, decay: 0.05)
                for b in bubbles where t > b.0 {
                    let u = t - b.0
                    x += sin(2 * .pi * b.1 * (1 + u * 6) * u) * exp(-u / 0.02) * b.2 * 0.5
                }
                return x
            }
        }
        sound.variants("jump", count: 8, voices: 3) { seed in
            var n = Noise(seed)
            var scuff = Band(n.range(2500, 4200), 1.5, fs), air = Band(n.range(500, 900), 0.8, fs)
            let length = n.range(0.16, 0.24)
            return render(length, r) { t, _ in
                let s = scuff.run(n.white()) * env(t, attack: 0.002, decay: 0.025)
                let w = air.run(n.white()) * sin(.pi * min(1, t / length)) * 0.55
                return s + w
            }
        }
        sound.variants("land", count: 6, voices: 3) { seed in
            var n = Noise(seed)
            var low = Pole(600, fs)
            let f = n.range(70, 100)
            return render(0.2, r) { t, _ in
                sin(2 * .pi * f * (1 - t * 0.8) * t) * env(t, attack: 0.002, decay: 0.05) + low.low(n.white()) * env(t, attack: 0.001, decay: 0.04) * 1.5
            }
        }
        sound.variants("thud", count: 6, voices: 4) { seed in thump(r, 90, 0.07, seed) }
        sound.variants("hop", count: 6, voices: 4) { seed in
            var n = Noise(seed)
            var band = Band(700, 0.9, fs)
            return render(0.12, r) { t, _ in band.run(n.white()) * env(t, attack: 0.003, decay: 0.03) }
        }
        sound.variants("seed", count: 8, voices: 6) { seed in
            var n = Noise(seed)
            let base = n.range(1180, 1320)
            let a = numen.audio.chime(r, base, seed), b = numen.audio.chime(r, base * 1.5, seed &+ 1)
            return numen.audio.mixed(a, b, 0.6, 0.35)
        }
        sound.variants("life", count: 2, voices: 1) { seed in notes(.Bell, [(0, 0.4, 74, 0.7), (0.5, 0.4, 78, 0.7), (1, 0.4, 81, 0.7), (1.5, 1.2, 86, 0.8)], tempo: 220, rate: r, seed: seed) }
        sound.variants("goal", count: 2, voices: 1) { seed in
            notes(.Bell, [(0, 0.5, 62, 0.7), (0.5, 0.5, 66, 0.7), (1, 0.5, 69, 0.7), (1.5, 2.5, 74, 0.8), (1.5, 2.5, 66, 0.5)], tempo: 150, rate: r, seed: seed)
        }
        sound.variants("over", count: 1, voices: 1) { seed in
            notes(.Pad, [(0, 2, 57, 0.6), (0, 2, 60, 0.5), (2, 2, 55, 0.55), (2, 2, 58, 0.45), (4, 4, 50, 0.6), (4, 4, 53, 0.5), (4, 4, 57, 0.4)], tempo: 90, rate: r, seed: seed)
        }
        sound.variants("checkpoint", count: 3, voices: 2) { seed in
            combine([numen.audio.whoosh(r, 0.5, seed), numen.audio.crackle(r, 0.8, seed &+ 3), numen.audio.chime(r, 880, seed)], [0.5, 0.35, 0.25])
        }
        sound.variants("spring", count: 6, voices: 3) { seed in
            var n = Noise(seed)
            var low = Pole(900, fs)
            let f0 = n.range(80, 100)
            return render(0.35, r) { t, _ in
                let f = f0 * (1 + 0.8 * min(1, t / 0.12))
                return sin(2 * .pi * f * t) * env(t, attack: 0.004, decay: 0.09) + low.low(n.white()) * env(t, attack: 0.002, decay: 0.03)
            }
        }
        sound.variants("crate", count: 6, voices: 3) { seed in
            var n = Noise(seed)
            var cracks: [(Float, Band, Float)] = []
            for _ in 0..<9 { cracks.append((n.range(0, 0.18), Band(n.range(350, 1600), 4, fs), n.range(0.4, 1))) }
            var body = Pole(1200, fs)
            return render(0.5, r) { t, _ in
                var x = body.low(n.white()) * env(t, attack: 0.002, decay: 0.08) * 0.6
                for k in cracks.indices where t >= cracks[k].0 {
                    let u = t - cracks[k].0
                    let impulse: Float = u < 0.002 ? n.white() * 4 : 0
                    x += cracks[k].1.run(impulse + n.white() * 0.05 * exp(-u / 0.01)) * cracks[k].2
                }
                return x
            }
        }
        sound.variants("hurt", count: 4, voices: 2) { seed in yelp(r, seed) }
        sound.variants("splash", count: 6, voices: 3) { seed in
            var n = Noise(seed)
            var band = Band(1800, 0.7, fs), low = Pole(500, fs)
            let bubbles = numen.audio.bubbling(r, 0.6, seed)
            let s = render(0.7, r) { t, _ in band.run(n.white()) * env(t, attack: 0.005, decay: 0.12) + low.low(n.white()) * env(t, attack: 0.01, decay: 0.2) * 2 }
            return numen.audio.mixed(s, bubbles, 0.9, 0.35)
        }
        sound.variants("squeak", count: 6, voices: 2) { seed in
            var n = Noise(seed)
            let f0 = n.range(2600, 3600)
            return render(0.16, r) { t, _ in
                let f = f0 * (1 + 0.25 * sin(t * 60) + 0.3 * t / 0.16)
                return sin(2 * .pi * f * t) * sin(.pi * min(1, t / 0.16)) * (0.8 + 0.2 * n.white())
            }
        }
        sound.variants("croak", count: 6, voices: 2) { seed in
            var n = Noise(seed)
            let pulses = n.range(24, 34), length = n.range(0.25, 0.4)
            var body = Band(n.range(380, 520), 3, fs), throat = Band(n.range(1100, 1400), 4, fs)
            return render(length, r) { t, _ in
                let p = t * pulses
                let pulse: Float = (p - floor(p)) < 0.15 ? 1 : 0
                let src = pulse * (0.6 + 0.4 * n.unit())
                return (body.run(src) + throat.run(src) * 0.4) * sin(.pi * min(1, t / length))
            }
        }
        sound.variants("bat", count: 6, voices: 3) { seed in numen.audio.chirp(r, seed) }
        sound.variants("click", count: 6, voices: 3) { seed in
            var n = Noise(seed)
            var band = Band(n.range(3000, 5000), 3, fs)
            let gaps = [Float(0), n.range(0.03, 0.06), n.range(0.08, 0.12)]
            return render(0.2, r) { t, _ in
                var x: Float = 0
                for g in gaps where t >= g && t < g + 0.003 { x += n.white() * 3 }
                return band.run(x)
            }
        }
        sound.variants("cricket", count: 4, voices: 2) { seed in
            var n = Noise(seed)
            var band = Band(2600, 2, fs)
            return render(0.1, r) { t, _ in band.run(n.white()) * env(t, attack: 0.002, decay: 0.02) }
        }
        sound.variants("stomp", count: 6, voices: 3) { seed in
            var n = Noise(seed)
            var low = Pole(1400, fs)
            let f = n.range(110, 150)
            return render(0.2, r) { t, _ in sin(2 * .pi * f * t) * env(t, attack: 0.002, decay: 0.04) * 0.8 + low.low(n.white()) * env(t, attack: 0.001, decay: 0.035) * 1.6 }
        }
        sound.variants("gate", count: 2, voices: 2) { seed in
            var n = Noise(seed)
            var low = Pole(300, fs)
            let partials: [(Float, Float)] = [(212, 1.2), (518, 0.9), (847, 0.6), (1290, 0.4), (1903, 0.25)]
            return render(1.6, r) { t, _ in
                var x = low.low(n.white()) * env(t, attack: 0.05, decay: 0.5) * 3
                for (f, d) in partials { x += sin(2 * .pi * f * t) * exp(-t / d) * 0.15 * min(1, t * 300) }
                let rattle: Float = sin(t * 80) > 0.6 ? n.white() * 0.3 : 0
                return x + rattle * exp(-t / 0.6)
            }
        }
        sound.variants("boar.grunt", count: 4, voices: 2) { seed in
            var n = Noise(seed)
            let f0 = n.range(70, 95), length = n.range(0.35, 0.55)
            var f1 = Band(320, 2.5, fs), f2 = Band(780, 3, fs), hiss = Band(1500, 1, fs)
            var phase: Float = 0
            return render(length, r) { t, _ in
                phase += f0 * (1 - 0.25 * t / length) / fs
                let pulse: Float = phase - floor(phase) < 0.08 ? 1 : 0
                let src = pulse + n.white() * 0.25
                return (f1.run(src) + f2.run(src) * 0.6 + hiss.run(n.white()) * 0.15) * sin(.pi * min(1, t / length))
            }
        }
        sound.variants("boar.squeal", count: 3, voices: 2) { seed in
            var n = Noise(seed)
            let length = n.range(0.5, 0.7)
            var formant = Band(1800, 2, fs)
            var phase: Float = 0
            return render(length, r) { t, _ in
                let f = 620 + 380 * sin(.pi * t / length) + 20 * sin(t * 40)
                phase += f / fs
                let saw = 2 * (phase - floor(phase)) - 1
                return (formant.run(saw) * 1.5 + saw * 0.3 + n.white() * 0.15) * sin(.pi * min(1, t / length))
            }
        }
        sound.variants("impact", count: 3, voices: 2) { seed in combine([numen.audio.blast(r, 0.45, seed), thump(r, 55, 0.25, seed)], [0.6, 1]) }
        sound.variants("crack", count: 4, voices: 2) { seed in
            var n = Noise(seed)
            var high = Pole(2500, fs)
            return render(0.15, r) { t, _ in high.high(n.white()) * env(t, attack: 0.001, decay: 0.02) }
        }
        sound.variants("shatter", count: 4, voices: 3) { seed in
            var n = Noise(seed)
            var grains: [(Float, Float, Float)] = []
            for _ in 0..<26 { grains.append((n.range(0, 0.3), n.range(1800, 6500), n.range(0.3, 1))) }
            return render(0.5, r) { t, _ in
                var x: Float = 0
                for g in grains where t >= g.0 {
                    let u = t - g.0
                    x += sin(2 * .pi * g.1 * u) * exp(-u / 0.006) * g.2
                }
                return x + thumpValue(t, 140, 0.05) * 0.8
            }
        }
        sound.variants("scrape", count: 4, voices: 2) { seed in
            var n = Noise(seed)
            var band = Band(520, 1.2, fs)
            return render(0.35, r) { t, _ in band.run(n.white()) * (0.6 + 0.4 * sin(t * 90 + n.unit())) * sin(.pi * min(1, t / 0.35)) }
        }
        sound.variants("drip", count: 10, voices: 6) { seed in
            var n = Noise(seed)
            let f0 = n.range(700, 1100), f1 = n.range(1800, 2600)
            return render(0.12, r) { t, _ in
                let f = f0 + (f1 - f0) * min(1, t / 0.012)
                return sin(2 * .pi * f * t) * env(t, attack: 0.001, decay: 0.025)
            }
        }
        sound.variants("ui.move", count: 4, voices: 2) { seed in
            var n = Noise(seed)
            var band = Band(2200, 3, fs)
            return render(0.06, r, peak: 0.5) { t, _ in band.run(n.white()) * env(t, attack: 0.001, decay: 0.008) }
        }
        sound.variants("ui.press", count: 3, voices: 2) { seed in combine([numen.audio.footstep(r, 3, seed), numen.audio.chime(r, 660, seed)], [0.5, 0.25]) }
        sound.variants("ui.open", count: 3, voices: 2) { seed in numen.audio.whoosh(r, 0.4, seed) }
    }
}

func thumpValue(_ t: Float, _ f: Float, _ decay: Float) -> Float { sin(2 * .pi * f * (1 - t * 1.5) * t) * env(t, attack: 0.002, decay: decay) }

func thump(_ r: Int32, _ f: Float, _ decay: Float, _ seed: UInt32) -> Samples {
    var n = Noise(seed)
    var low = Pole(f * 5, Float(r))
    return render(decay * 6, r) { t, _ in thumpValue(t, f, decay) + low.low(n.white()) * env(t, attack: 0.001, decay: decay * 0.6) }
}

func yelp(_ r: Int32, _ seed: UInt32) -> Samples {
    var n = Noise(seed)
    let fs = Float(r)
    let length = n.range(0.22, 0.32)
    var f1 = Band(n.range(900, 1200), 3, fs), f2 = Band(n.range(2200, 2800), 4, fs)
    var phase: Float = 0
    let top = n.range(1100, 1400)
    return render(length + 0.05, r) { t, _ in
        let u = min(1, t / length)
        let f = 700 + (top - 700) * sin(.pi * min(1, u * 1.4)) - 200 * u
        phase += f / fs
        let tone = sin(2 * .pi * phase) + 0.4 * sin(4 * .pi * phase) + 0.2 * sin(6 * .pi * phase)
        let breath = n.white() * 0.25
        return (tone * 0.6 + f1.run(tone + breath) + f2.run(tone) * 0.5) * sin(.pi * u)
    }
}

func crickets(_ r: Int32, _ seconds: Float, dense: Bool, _ seed: UInt32) -> Samples {
    var n = Noise(seed)
    var callers: [(Float, Float, Float, Float, Float)] = []
    for _ in 0..<(dense ? 6 : 3) {
        callers.append((n.range(3800, 5200), n.range(1.2, 2.8), n.range(0, 1), n.range(0.3, 1), n.range(14, 22)))
    }
    let s = render(seconds, r, peak: 0.6) { t, _ in
        var x: Float = 0
        for c in callers {
            let cycle = t * c.1 + c.2
            let within = cycle - floor(cycle)
            guard within < 0.32 else { continue }
            let pulse = within * c.4 * 3.2
            let gate = (pulse - floor(pulse)) < 0.55 ? Float(1) : 0
            x += sin(2 * .pi * c.0 * t) * gate * c.3 * sin(.pi * within / 0.32)
        }
        return x
    }
    return numen.audio.seamless(s, r, 0.5)
}
