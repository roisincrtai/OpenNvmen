import Foundation
import NumenHost
import NumenProcedural
import NumenRender
import PlatformerPixels

extension Sheet {
    mutating func makeNormals(detail: Float) {
        var lifts = [Float](repeating: 1, count: Int(atlas.frames()))
        for (k, value) in relief where k >= 0 && Int(k) < lifts.count { lifts[Int(k)] = value }
        lifts.withUnsafeBufferPointer { platformer.normals(&atlas, $0.baseAddress, Int32($0.count), detail) }
    }
}

struct Slot {
    var colour = -1
    var normals = -1
}

let uploads = NSLock()

func upload(_ canvas: Canvas, _ sheet: inout Sheet, detail: Float, normals: Bool = true, into slot: Slot? = nil) -> Slot {
    var out = slot ?? Slot()
    uploads.lock()
    if let slot { canvas.textures[slot.colour].replace(sheet.atlas) } else { out.colour = canvas.texture(sheet.atlas) }
    uploads.unlock()
    if normals {
        sheet.makeNormals(detail: detail)
        uploads.lock()
        if let slot { canvas.textures[slot.normals].replace(sheet.atlas) } else { out.normals = canvas.texture(sheet.atlas) }
        uploads.unlock()
    }
    sheet.atlas.dropImage()
    return out
}

final class ShadowMask {
    static let columns: Int32 = 256, rows: Int32 = 32
    var atlas = Atlas(ShadowMask.columns, ShadowMask.rows, 0)
    let texture: Int
    let canvas: Canvas
    var key = ""

    init(_ canvas: Canvas) {
        self.canvas = canvas
        platformer.fillAlpha(&atlas, 0, 0, ShadowMask.columns, ShadowMask.rows, 0)
        texture = canvas.texture(atlas, smooth: true)
    }

    func update(_ game: Game) {
        let gates = game.fight ? "f" : "-"
        let open = game.boss.map { $0.state == .fleeing || $0.state == .gone } ?? false
        let next = "\(game.level):\(gates):\(open ? "o" : "c"):\(game.columns):\(game.rows)"
        guard next != key else { return }
        key = next
        for y in 0..<ShadowMask.rows {
            for x in 0..<ShadowMask.columns {
                var solid = false
                if Int(x) < game.columns && Int(y) < game.rows {
                    let c = game.cells[Int(y) * game.columns + Int(x)]
                    solid = c == .solid || (c == .exit && !open) || (c == .entrance && game.fight)
                }
                platformer.setPixel(&atlas, x, y, Rgba(r: 1, g: 1, b: 1, a: solid ? 1 : 0))
            }
        }
        canvas.textures[texture].replace(atlas)
    }

    var shadows: CanvasShadows { CanvasShadows(mask: texture, x: 0, y: 0, width: Float(ShadowMask.columns), height: Float(ShadowMask.rows)) }
}

func hue(_ c: Rgba) -> (Float, Float, Float) {
    let m = max(c.r, c.g, c.b, 0.001)
    return (c.r / m, c.g / m, c.b / m)
}

struct SkySpec {
    var offset: (Float, Float, Float)
    var colour: (Float, Float, Float)
    var share: Float
    var total: (Float, Float, Float)
}

let skySpecs: [SkySpec] = [
    SkySpec(offset: (40, 16, 20), colour: (1, 0.72, 0.5), share: 0.45, total: (1, 0.96, 0.95)),
    SkySpec(offset: (0, 30, 25), colour: (0.6, 0.75, 0.9), share: 0.3, total: (0.9, 0.92, 0.98)),
    SkySpec(offset: (25, 45, 35), colour: (1, 0.97, 0.9), share: 0.5, total: (1.02, 1.02, 1.02)),
    SkySpec(offset: (-35, 40, 30), colour: (0.7, 0.8, 1), share: 0.4, total: (0.95, 0.95, 1)),
]

func reach(_ dx: Float, _ dy: Float, _ height: Float, _ radius: Float) -> Float {
    let d2 = dx * dx + dy * dy
    let q = max(0, 1 - d2 / (radius * radius))
    return q * q * height / (d2 + height * height).squareRoot()
}

func skyLight(_ theme: Theme, _ centre: V2, far: Bool, dim: Float = 1) -> ((Float, Float, Float), CanvasLight) {
    let s = skySpecs[theme.rawValue]
    let k: Float = far ? 400 : 1
    let (dx, dy, h) = (s.offset.0 * k, s.offset.1 * k, s.offset.2 * k)
    let radius = (dx * dx + dy * dy + h * h).squareRoot() * (far ? 40 : 4.2)
    let intensity = s.share / max(reach(dx, dy, h, radius), 0.01)
    let ambient = ((s.total.0 - s.share * s.colour.0) * dim, (s.total.1 - s.share * s.colour.1) * dim, (s.total.2 - s.share * s.colour.2) * dim)
    let light = CanvasLight(x: centre.x + dx, y: centre.y + dy, height: h, colour: s.colour, radius: radius, intensity: intensity * dim, size: far ? 0 : 2.5)
    return (ambient, light)
}

func pointLight(_ at: V2, _ colour: Rgba, height: Float, radius: Float, flat: Float, distance: Float, size: Float) -> CanvasLight {
    let intensity = flat / max(reach(distance, 0, height, radius), 0.01)
    return CanvasLight(x: at.x, y: at.y, height: height, colour: hue(colour), radius: radius, intensity: intensity, size: size)
}
