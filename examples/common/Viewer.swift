import Foundation
import NumenHost
import NumenRender

final class Viewer {
    private(set) var yaw: Float = 0
    private(set) var pitch: Float = 0
    private(set) var zoom: Float = 1
    private var grip: (yaw: Float, pitch: Float)?
    private let scene: Scene
    private var still: Camera
    private let pitchLimit: Float
    private let zoomRange: ClosedRange<Float>

    init(_ scene: Scene, host: NumenHost.Host, pitchLimit: Float = 1.2, zoomRange: ClosedRange<Float> = 0.25...4) {
        self.scene = scene
        self.still = scene.camera
        self.pitchLimit = pitchLimit
        self.zoomRange = zoomRange
        if scene.hasPath {
            let base: (Scene) -> Camera = scene.cameraRig ?? { s in s.path.empty() ? s.camera : s.path.sample(Float(s.time), s.camera) }
            scene.cameraRig = { [unowned self] s in self.turned(base(s)) }
        }
        host.mouse.onDragStart = { [unowned self] drag in
            guard drag.button == .left else { return }
            self.grip = (self.yaw, self.pitch)
        }
        host.mouse.onDrag = { [unowned self] drag in
            guard drag.button == .left, let grip = self.grip else { return }
            self.yaw = grip.yaw
            self.pitch = grip.pitch
            self.turn(Float(drag.total.x) * 0.006, Float(drag.total.y) * 0.005)
        }
        host.mouse.onDragEnd = { [unowned self] _ in self.grip = nil }
        host.mouse.onScroll = { [unowned self] delta in self.scale(exp(Float(-delta.y) * 0.04)) }
        host.mouse.onZoom = { [unowned self] factor in self.scale(1 / Float(max(factor, 0.05))) }
        host.mouse.onDown = { [unowned self] button, _ in
            if button == .right { self.reset() }
        }
        host.handle("view") { [unowned self] arguments in
            if arguments == ["reset"] { self.reset() }
            else if !arguments.isEmpty { return failure("usage: view [reset]") }
            return success([("yaw", String(format: "%.4f", self.yaw)), ("pitch", String(format: "%.4f", self.pitch)), ("zoom", String(format: "%.4f", self.zoom))])
        }
    }

    func turn(_ dyaw: Float, _ dpitch: Float) {
        yaw += dyaw
        pitch = min(max(pitch + dpitch, -pitchLimit), pitchLimit)
        settle()
    }

    func scale(_ factor: Float) {
        zoom = min(max(zoom * factor, zoomRange.lowerBound), zoomRange.upperBound)
        settle()
    }

    func reset() {
        yaw = 0
        pitch = 0
        zoom = 1
        settle()
    }

    private func settle() {
        if !scene.hasPath { scene.camera = turned(still) }
    }

    func turned(_ camera: Camera) -> Camera {
        guard yaw != 0 || pitch != 0 || zoom != 1 else { return camera }
        var c = camera
        let offset = c.position - c.target
        let up = numen.Vec3(x: 0, y: 1, z: 0)
        var d = numen.Quat.axisAngle(up, -yaw).rotate(offset)
        let side = numen.cross(d, up)
        if numen.length(side) > 1e-4 {
            let level = asin(min(max(numen.normalize(d).y, -1), 1))
            let allowed = min(max(level + pitch, -1.45), 1.45) - level
            d = numen.Quat.axisAngle(numen.normalize(side), allowed).rotate(d)
        }
        c.position = c.target + d * zoom
        return c
    }
}
