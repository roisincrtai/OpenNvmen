import Foundation
import NumenAudio
import NumenHost

public typealias Samples = numen.audio.Samples
public typealias Mood = numen.audio.Mood
public typealias MusicStyle = numen.audio.Style

public final class Soundtrack {
    public var engine = numen.audio.Engine()
    public let rate: Int32
    private var named: [String: UInt32] = [:]
    private var levels: [String: Float] = [:]

    public init(master: Float = 0.7) {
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

    @discardableResult
    public func music(_ mood: Mood, volume: Float = 0.45, name: String = "music", fade: Float = 3) -> UInt32 {
        let song = numen.audio.compose(mood)
        if let old = named[name] { engine.stop(old, 1.5) }
        return bed(name, numen.audio.render(song, rate), volume: volume, fade: fade, bus: "music")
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
    public func emit(_ name: String, at p: numen.Vec3, volume: Float = 1, loop: Bool = false, near: Float = 1, far: Float = 100, bus: String = "effects",
                     key: String? = nil) -> UInt32 {
        let voice = engine.emit(std.string(name), std.string(bus), volume, p.x, p.y, p.z, loop, near, far)
        if let key { named[key] = voice }
        return voice
    }

    public func move(_ key: String, to p: numen.Vec3) {
        if let voice = named[key] { engine.move(voice, p.x, p.y, p.z, 0, 0, 0) }
    }

    public func listen(at p: numen.Vec3, facing f: numen.Vec3) {
        engine.setListener(p.x, p.y, p.z, f.x, f.y, f.z)
    }

    public func level(_ key: String, _ volume: Float) {
        guard let voice = named[key] else { return }
        if let last = levels[key], abs(last - volume) < 0.002 { return }
        levels[key] = volume
        engine.setVolume(voice, volume)
    }

    public func pitch(_ key: String, _ pitch: Float) {
        if let voice = named[key] { engine.setPitch(voice, pitch) }
    }

    public func stop(_ key: String, fade: Float = 0.5) {
        if let voice = named.removeValue(forKey: key) { engine.stop(voice, fade) }
    }

    public func update() { engine.update() }

    public func follow(_ scene: Scene, _ each: ((Scene) -> Void)? = nil) {
        let previous = scene.update
        scene.update = { [unowned self] s in
            previous?(s)
            let view = s.view
            var facing = numen.Vec3()
            facing.x = view.target.x - view.position.x
            facing.y = view.target.y - view.position.y
            facing.z = view.target.z - view.position.z
            self.listen(at: view.position, facing: numen.normalize(facing))
            each?(s)
            self.update()
        }
    }

    public func answer(_ arguments: [String]) -> String {
        var words = numen.audio.Words()
        for word in arguments { words.push_back(std.string(word)) }
        return String(engine.answer(words))
    }

    public func attach(to host: NumenHost.Host) {
        host.handle("audio") { [unowned self] arguments in self.answer(arguments) }
    }
}
