import Foundation
import NvmenAudio
import NvmenHost

public typealias Samples = nvmen.audio.Samples
public typealias Mood = nvmen.audio.Mood
public typealias MusicStyle = nvmen.audio.Style

struct Dice {
    private var state: UInt64

    init(_ seed: UInt64) { state = seed == 0 ? 0x9E3779B97F4A7C15 : seed }

    mutating func unit() -> Float {
        state = state &* 6364136223846793005 &+ 1442695040888963407
        return Float(state >> 40) / 16777216
    }

    mutating func range(_ r: ClosedRange<Float>) -> Float { r.lowerBound + (r.upperBound - r.lowerBound) * unit() }

    mutating func pick(_ count: Int, avoiding last: Int) -> Int {
        guard count > 1 else { return 0 }
        let k = Int(unit() * Float(count - 1)) % (count - 1)
        return k >= last && last >= 0 ? k + 1 : k
    }
}

final class Layer {
    struct Take {
        var voice: UInt32
        var start: Double
        var end: Double
        var gain: Float
        var sent: Float
        var pitch: Float
    }

    let key: String
    let bus: String
    var names: [String] = []
    var lengths: [Double] = []
    var level: Float
    var pitch: Float = 1
    let fade: Double
    let drift: Float
    var at: nvmen.Vec3?
    let near: Float
    let far: Float
    var playing: [Take] = []
    var last = -1
    let periods: (Double, Double, Double)
    let phases: (Double, Double, Double)

    init(key: String, bus: String, level: Float, fade: Double, drift: Float, at: nvmen.Vec3?, near: Float, far: Float, dice: inout Dice) {
        self.key = key
        self.bus = bus
        self.level = level
        self.fade = fade
        self.drift = drift
        self.at = at
        self.near = near
        self.far = far
        periods = (Double(dice.range(17...29)), Double(dice.range(37...61)), Double(dice.range(83...131)))
        phases = (Double(dice.range(0...6.28)), Double(dice.range(0...6.28)), Double(dice.range(0...6.28)))
    }

    func swell(_ now: Double) -> Float {
        let a = sin(now * 2 * .pi / periods.0 + phases.0), b = sin(now * 2 * .pi / periods.1 + phases.1), c = sin(now * 2 * .pi / periods.2 + phases.2)
        return max(0, 1 + drift * Float(0.45 * a + 0.35 * b + 0.2 * c))
    }
}

public final class Soundtrack {
    public var engine = nvmen.audio.Engine()
    public let rate: Int32
    private var named: [String: UInt32] = [:]
    private var levels: [String: Float] = [:]
    private var layers: [String: Layer] = [:]
    private var variantCount: [String: Int] = [:]
    private var lastVariant: [String: Int] = [:]
    private var dice = Dice(UInt64(Date().timeIntervalSince1970 * 1000))
    private let clock = ProcessInfo.processInfo
    private let making = DispatchQueue(label: "org.opennvmen.sound.making", qos: .utility)

    public init(master: Float = 0.7, voices: Int32? = nil, delayLines: Int32 = 16, maxDelay: Float = 1.5) {
        if let voices { engine.reserve(voices, delayLines, maxDelay) }
        if !engine.start(std.string(""), 0, 512) {
            FileHandle.standardError.write("no audio device: \(String(engine.error()))\n".data(using: .utf8)!)
        }
        rate = engine.sampleRate() > 0 ? engine.sampleRate() : 48000
        engine.setBusVolume(std.string("master"), master)
    }

    public func store(_ name: String, _ samples: Samples, voices: Int32 = 4) {
        _ = engine.store(std.string(name), samples, voices)
    }

    @discardableResult
    public func bed(_ name: String, _ samples: Samples, volume: Float, fade: Float = 2, bus: String = "ambience") -> UInt32 {
        store(name, samples, voices: 1)
        let voice = engine.loop(std.string(name), std.string(bus), volume, fade)
        named[name] = voice
        levels[name] = volume
        return voice
    }

    public func music(_ mood: Mood, volume: Float = 0.45, name: String = "music", fade: Float = 3) {
        let rate = self.rate
        making.async { [weak self] in
            let samples = nvmen.audio.render(nvmen.audio.compose(mood), rate)
            DispatchQueue.main.async {
                guard let self else { return }
                if let old = self.named[name] { self.engine.stop(old, 1.5) }
                self.bed(name, samples, volume: volume, fade: fade, bus: "music")
            }
        }
    }

    public func mood(_ style: MusicStyle, root: Int32, minor: Bool, tempo: Float, bars: Int32 = 8, energy: Float = 0.6, seed: UInt32 = 1) -> Mood {
        var m = Mood()
        m.style = style
        m.root = root
        m.minor = minor
        m.tempo = tempo
        m.bars = bars
        m.energy = energy
        m.seed = seed
        return m
    }

    @discardableResult
    public func play(_ name: String, volume: Float = 1, bus: String = "effects") -> UInt32 {
        engine.play(std.string(name), std.string(bus), volume)
    }

    @discardableResult
    public func emit(_ name: String, at p: nvmen.Vec3, volume: Float = 1, loop: Bool = false, near: Float = 1, far: Float = 100, bus: String = "effects",
                     key: String? = nil) -> UInt32 {
        let voice = engine.emit(std.string(name), std.string(bus), volume, p.x, p.y, p.z, loop, near, far)
        if let key { named[key] = voice }
        return voice
    }

    public func move(_ key: String, to p: nvmen.Vec3) {
        if let layer = layers[key] {
            layer.at = p
            for take in layer.playing { engine.move(take.voice, p.x, p.y, p.z, 0, 0, 0) }
            return
        }
        if let voice = named[key] { engine.move(voice, p.x, p.y, p.z, 0, 0, 0) }
    }

    public func listen(at p: nvmen.Vec3, facing f: nvmen.Vec3) {
        engine.setListener(p.x, p.y, p.z, f.x, f.y, f.z)
    }

    public func level(_ key: String, _ volume: Float) {
        if let layer = layers[key] {
            layer.level = volume
            return
        }
        guard let voice = named[key] else { return }
        if let last = levels[key], abs(last - volume) < 0.002 { return }
        levels[key] = volume
        engine.setVolume(voice, volume)
    }

    public func pitch(_ key: String, _ pitch: Float) {
        if let layer = layers[key] {
            guard abs(layer.pitch - pitch) > 0.001 else { return }
            layer.pitch = pitch
            for take in layer.playing { engine.setPitch(take.voice, take.pitch * pitch) }
            return
        }
        if let voice = named[key] { engine.setPitch(voice, pitch) }
    }

    public func stop(_ key: String, fade: Float = 0.5) {
        if let layer = layers.removeValue(forKey: key) {
            for take in layer.playing { engine.stop(take.voice, fade) }
        }
        if let voice = named.removeValue(forKey: key) { engine.stop(voice, fade) }
    }

    public func endless(_ key: String, takes: Int = 3, volume: Float, fade: Double = 3, drift: Float = 0.25, bus: String = "ambience",
                        at: nvmen.Vec3? = nil, near: Float = 1, far: Float = 100, _ make: @escaping (UInt32) -> Samples) {
        let layer = Layer(key: key, bus: bus, level: volume, fade: fade, drift: drift, at: at, near: near, far: far, dice: &dice)
        layers[key] = layer
        let seeds = (0..<max(takes, 1)).map { _ in UInt32(dice.unit() * 16777216) &+ 1 }
        add(layer, make(seeds[0]))
        for seed in seeds.dropFirst() {
            making.async { [weak self] in
                let samples = make(seed)
                DispatchQueue.main.async { self?.add(layer, samples) }
            }
        }
    }

    private func add(_ layer: Layer, _ samples: Samples) {
        guard samples.size() > 0 else { return }
        let name = "\(layer.key)~\(layer.names.count)"
        store(name, samples, voices: 3)
        layer.names.append(name)
        layer.lengths.append(Double(samples.size()) / Double(rate))
    }

    public func variants(_ name: String, count: Int = 8, voices: Int32 = 2, _ make: (UInt32) -> Samples) {
        for k in 0..<max(count, 1) {
            store("\(name)~\(k)", make(UInt32(dice.unit() * 16777216) &+ UInt32(k) &+ 1), voices: voices)
        }
        variantCount[name] = max(count, 1)
    }

    @discardableResult
    public func call(_ name: String, at p: nvmen.Vec3? = nil, volume: Float = 1, near: Float = 1, far: Float = 100, pitch: ClosedRange<Float> = 0.9...1.1,
                     bus: String = "effects") -> UInt32 {
        let count = variantCount[name] ?? 0
        let chosen = count > 0 ? "\(name)~\(dice.pick(count, avoiding: lastVariant[name] ?? -1))" : name
        if count > 0, let k = Int(chosen.split(separator: "~").last ?? "") { lastVariant[name] = k }
        let gain = volume * dice.range(0.7...1)
        let voice = p.map { engine.emit(std.string(chosen), std.string(bus), gain, $0.x, $0.y, $0.z, false, near, far) } ?? engine.play(std.string(chosen), std.string(bus), gain)
        engine.setPitch(voice, dice.range(pitch))
        return voice
    }

    private func turn(_ layer: Layer, _ now: Double) {
        guard !layer.names.isEmpty else { return }
        let due = layer.playing.last.map { now >= $0.end - layer.fade } ?? true
        if due {
            let k = dice.pick(layer.names.count, avoiding: layer.last)
            layer.last = k
            let pitch = dice.range(0.96...1.04)
            let length = layer.lengths[k] / Double(pitch * max(layer.pitch, 0.05))
            let name = std.string(layer.names[k])
            let voice = layer.at.map { engine.emit(name, std.string(layer.bus), 0, $0.x, $0.y, $0.z, true, layer.near, layer.far) }
                ?? engine.loop(name, std.string(layer.bus), 0, 0)
            engine.setPitch(voice, pitch * layer.pitch)
            let start = layer.playing.isEmpty ? now - layer.fade * 0.5 : now
            layer.playing.append(Layer.Take(voice: voice, start: start, end: start + max(length, layer.fade * 2.5), gain: dice.range(0.85...1), sent: -1,
                                            pitch: pitch))
        }
        let swell = layer.swell(now)
        layer.playing.removeAll { take in
            if now >= take.end {
                engine.stop(take.voice, 0.05)
                return true
            }
            return false
        }
        for index in layer.playing.indices {
            let take = layer.playing[index]
            let rise = min(max((now - take.start) / layer.fade, 0), 1), fall = min(max((take.end - now) / layer.fade, 0), 1)
            let envelope = Float(sin(min(rise, fall) * .pi / 2))
            let gain = layer.level * swell * take.gain * envelope
            if abs(gain - take.sent) > 0.001 {
                engine.setVolume(take.voice, gain)
                layer.playing[index].sent = gain
            }
        }
    }

    public func update() {
        let now = clock.systemUptime
        for layer in layers.values { turn(layer, now) }
        engine.update()
    }

    public func follow(_ scene: Scene, _ each: ((Scene) -> Void)? = nil) {
        let previous = scene.update
        scene.update = { [unowned self] s in
            previous?(s)
            let view = s.view
            var facing = nvmen.Vec3()
            facing.x = view.target.x - view.position.x
            facing.y = view.target.y - view.position.y
            facing.z = view.target.z - view.position.z
            self.listen(at: view.position, facing: nvmen.normalize(facing))
            each?(s)
            self.update()
        }
    }

    public func answer(_ arguments: [String]) -> String {
        var words = nvmen.audio.Words()
        for word in arguments { words.push_back(std.string(word)) }
        return String(engine.answer(words))
    }

    public func attach(to host: NvmenHost.Host) {
        host.handle("audio") { [unowned self] arguments in self.answer(arguments) }
    }
}
