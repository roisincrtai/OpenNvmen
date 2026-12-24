import Foundation
import NumenAudio
import NumenHost

public final class SoundSpace {
    public var engine: numen.audio.Engine
    public var occlusion: ((numen.Vec3, numen.Vec3) -> Float)?
    public private(set) var listener = numen.Vec3()
    public var drives = true
    private let ear: UInt32
    private var hearing: (() -> (position: numen.Vec3, forward: numen.Vec3)?)?
    private var items: [UInt32: Item] = [:]

    private final class Item {
        weak var mesh: Mesh?
        let follow: (() -> numen.Vec3?)?
        let offset: numen.Vec3
        var voices: [UInt32] = []

        init(mesh: Mesh?, follow: (() -> numen.Vec3?)?, offset: numen.Vec3) {
            self.mesh = mesh
            self.follow = follow
            self.offset = offset
        }
    }

    public init(_ engine: numen.audio.Engine, scene: Scene? = nil) {
        var shared = engine
        let id = shared.target()
        shared.listenTo(id)
        self.engine = shared
        ear = id
        if let scene { follow(scene) }
    }

    public convenience init(_ track: Soundtrack, scene: Scene) {
        self.init(track.engine)
        drives = false
        hearing = nil
        let previous = scene.update
        scene.update = { [weak self] s in
            previous?(s)
            if let self {
                self.listener = s.view.position
                self.update()
            }
        }
    }

    public func follow(_ scene: Scene) {
        hearing = { [weak scene] in
            guard let scene else { return nil }
            let view = scene.view
            return (view.position, view.forward())
        }
        let previous = scene.update
        scene.update = { [weak self] s in
            previous?(s)
            self?.update()
        }
    }

    public func listen(_ follow: @escaping () -> (position: numen.Vec3, forward: numen.Vec3)?) {
        hearing = follow
    }

    @discardableResult
    public func attach(_ voice: UInt32, to mesh: Mesh, offset: numen.Vec3 = numen.Vec3()) -> UInt32 {
        add(voice, Item(mesh: mesh, follow: nil, offset: offset))
    }

    @discardableResult
    public func attach(_ voice: UInt32, follow: @escaping () -> numen.Vec3?) -> UInt32 {
        add(voice, Item(mesh: nil, follow: follow, offset: numen.Vec3()))
    }

    @discardableResult
    public func carry(_ name: String, to mesh: Mesh, volume: Float = 1, loop: Bool = true, near: Float = 1, far: Float = 10000,
                      bus: String = "effects") -> UInt32 {
        let target = add(0, Item(mesh: mesh, follow: nil, offset: numen.Vec3()))
        let voice = engine.carry(std.string(name), std.string(bus), volume, target, loop, near, far)
        items[target]?.voices.append(voice)
        return voice
    }

    @discardableResult
    public func carry(_ name: String, follow: @escaping () -> numen.Vec3?, volume: Float = 1, loop: Bool = true, near: Float = 1,
                      far: Float = 10000, bus: String = "effects") -> UInt32 {
        let target = add(0, Item(mesh: nil, follow: follow, offset: numen.Vec3()))
        let voice = engine.carry(std.string(name), std.string(bus), volume, target, loop, near, far)
        items[target]?.voices.append(voice)
        return voice
    }

    public func detach(_ voice: UInt32) {
        engine.detach(voice)
        for item in items.values { item.voices.removeAll { $0 == voice } }
    }

    @discardableResult
    public func thunder(_ points: [numen.Vec3], seed: UInt32, volume: Float = 1) -> UInt32 {
        var flat = numen.audio.Samples()
        for p in points {
            flat.push_back(p.x)
            flat.push_back(p.y)
            flat.push_back(p.z)
        }
        return engine.thunder(flat, seed, volume, 0)
    }

    public func update() {
        if let heard = hearing?() {
            listener = heard.position
            engine.pose(ear, heard.position.x, heard.position.y, heard.position.z, heard.forward.x, heard.forward.y, heard.forward.z)
        }
        for (target, item) in items {
            guard let place = locate(item) else {
                engine.lose(target)
                items.removeValue(forKey: target)
                continue
            }
            engine.pose(target, place.position.x, place.position.y, place.position.z, place.forward.x, place.forward.y, place.forward.z)
            if let occlusion {
                let amount = occlusion(listener, place.position)
                for voice in item.voices { engine.occlude(voice, amount) }
            }
        }
        if drives { engine.update() }
    }

    private func add(_ voice: UInt32, _ item: Item) -> UInt32 {
        let target = engine.target()
        items[target] = item
        if let place = locate(item) {
            engine.pose(target, place.position.x, place.position.y, place.position.z, place.forward.x, place.forward.y, place.forward.z)
        }
        if voice != 0 {
            _ = engine.attach(voice, target, item.offset.x, item.offset.y, item.offset.z)
            item.voices.append(voice)
        }
        return target
    }

    private func locate(_ item: Item) -> (position: numen.Vec3, forward: numen.Vec3)? {
        var ahead = numen.Vec3()
        ahead.z = -1
        if let follow = item.follow {
            guard let p = follow() else { return nil }
            return (p, ahead)
        }
        guard let mesh = item.mesh else { return nil }
        let t = mesh.transform
        return (t.position, t.rotation.rotate(ahead))
    }
}
