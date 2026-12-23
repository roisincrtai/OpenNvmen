import Foundation
import NumenEffectsCore
import NumenHost
import NumenProcedural
import NumenRender

typealias V2 = numen.Vec2
typealias V3 = numen.Vec3
typealias Rgba = numen.procedural.Rgba
typealias Drawing = numen.procedural.Drawing

func v(_ x: Float, _ y: Float) -> V2 { V2(x: x, y: y) }
func v3(_ x: Float, _ y: Float, _ z: Float) -> V3 { V3(x: x, y: y, z: z) }
func rgba(_ r: Float, _ g: Float, _ b: Float, _ a: Float = 1) -> Rgba { Rgba(r: r, g: g, b: b, a: a) }

var encounter = numen.effects.Encounter()
encounter.seed = 5
encounter.gasShare = 0.22
encounter.friction = 0.05
encounter.duration = 170
encounter.period = 200
encounter.first.position = v3(-26000, 0, -12000)
encounter.first.velocity = v3(380, 0, 0)
encounter.first.spin = numen.normalize(v3(0.1, 1, 0.15))
encounter.first.diskRadius = 9500
encounter.second.position = v3(26000, 2000, 12000)
encounter.second.velocity = v3(-380, 0, 0)
encounter.second.spin = numen.normalize(v3(0.8, 0.6, -0.3))
encounter.second.diskRadius = 8500
encounter.second.mass = 0.8
encounter.second.haloMass = 3.2

let speed: Float = 1.25
let starCount: Int32 = 48000
var merger = numen.effects.Merger(encounter, starCount)
var cycle = 0

var atlas = numen.render.Atlas(256, 256, 2)
func painted(_ pixels: Int32, _ build: (inout Drawing) -> Void) -> Int32 {
    let index = atlas.add(pixels, pixels)
    var d = Drawing()
    d.origin = v(0, 1)
    build(&d)
    atlas.paint(index, Float(pixels), d)
    return index
}
let dot = painted(16) { $0.glow(v(0.5, 0.5), 0.5, rgba(1, 1, 1), 2.6) }
let halo = painted(128) { $0.glow(v(0.5, 0.5), 0.5, rgba(1, 1, 1), 1.7) }

struct Backdrop {
    var position: V3
    var colour: Rgba
    var size: Float
}
var backdrop: [Backdrop] = []
var seed: UInt32 = 0x9e3779b9
func unit() -> Float {
    seed ^= seed << 13
    seed ^= seed >> 17
    seed ^= seed << 5
    return Float(seed >> 8) / 16777216
}
for _ in 0..<2600 {
    let z = unit() * 2 - 1, a = unit() * 2 * Float.pi, r = (1 - z * z).squareRoot()
    let warmth = unit()
    let level = 0.15 + 0.85 * pow(unit(), 3)
    let colour = rgba(0.75 + 0.25 * warmth, 0.8 + 0.1 * warmth, 1.0 - 0.3 * warmth, level)
    backdrop.append(Backdrop(position: v3(cos(a) * r * 300000, z * 300000, sin(a) * r * 300000), colour: colour, size: 0.7 + 1.1 * pow(unit(), 4)))
}
var distant: [Backdrop] = []
for _ in 0..<14 {
    let z = unit() * 1.6 - 0.8, a = unit() * 2 * Float.pi, r = (1 - z * z).squareRoot()
    let hue = unit()
    distant.append(Backdrop(position: v3(cos(a) * r * 300000, z * 300000, sin(a) * r * 300000),
                            colour: rgba(0.7 + 0.3 * hue, 0.6 + 0.2 * hue, 0.9 - 0.3 * hue, 0.12 + 0.12 * unit()), size: 7 + 16 * unit()))
}

let canvas = Canvas()
canvas.clear = (0.004, 0.005, 0.012)
let texture = canvas.texture(atlas)
let skyLayer = canvas.layer(texture, blend: .additive)
let starLayer = canvas.layer(texture, blend: .additive)
let glowLayer = canvas.layer(texture, blend: .additive)

func sceneTime(_ canvas: Canvas) -> Float { Float(Double(canvas.ticks) * canvas.step) * speed }

func camera(at t: Float, aspect: Float) -> numen.Mat4 {
    let u = t / encounter.period
    let a = merger.core(0, min(t, encounter.duration)), b = merger.core(1, min(t, encounter.duration))
    let middle = v3((a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2)
    let apart = numen.length(v3(a.x - b.x, a.y - b.y, a.z - b.z))
    let distance = 34000 + apart * 0.85
    let turn = 0.6 + u * 2.4
    let rise = 0.45 + 0.2 * sin(u * 7)
    var c = numen.render.Camera()
    c.position = v3(middle.x + cos(turn) * distance * cos(rise), middle.y + distance * sin(rise), middle.z + sin(turn) * distance * cos(rise))
    c.target = middle
    c.nearPlane = 20
    c.farPlane = 900000
    c.verticalFov = 0.8
    return c.viewProjection(aspect, .ZeroToOne)
}

func square(_ layer: CanvasLayer, _ frame: Int32, _ at: V2, _ halfX: Float, _ halfY: Float, _ colour: Rgba) {
    layer.batch.rect(atlas, frame, v(at.x - halfX, at.y - halfY), v(at.x + halfX, at.y + halfY), colour)
}

canvas.tick = { canvas in
    let t = sceneTime(canvas)
    let round = Int(t / encounter.period)
    if round != cycle {
        cycle = round
        merger = numen.effects.Merger(encounter, starCount)
    }
    merger.advanceTo(t - Float(round) * encounter.period)
}

canvas.draw = { canvas in
    let w = Float(canvas.width), h = Float(canvas.height)
    let scale = h / 720
    let t = merger.time()
    let vp = camera(at: t, aspect: canvas.aspect)
    for layer in [skyLayer, starLayer, glowLayer] { layer.batch.clear() }
    for s in backdrop {
        let p = numen.effects.project(vp, s.position)
        guard p.visible else { continue }
        let size = s.size * scale
        square(skyLayer, dot, p.ndc, size / w, size / h, s.colour)
    }
    for g in distant {
        let p = numen.effects.project(vp, g.position)
        guard p.visible else { continue }
        let size = g.size * scale
        square(skyLayer, halo, p.ndc, size * 1.6 / w, size / h, g.colour)
    }
    var look = numen.effects.MergerLook()
    look.starPixels = 1.7 * scale
    look.minimumPixels = 0.9 * scale
    look.maximumPixels = 6 * scale
    look.brightness = 0.42
    _ = merger.splat(&starLayer.batch, atlas, dot, vp, w, h, look)
    for which: Int32 in 0...1 {
        let c = merger.core(which, min(t, encounter.duration))
        let p = numen.effects.project(vp, c)
        guard p.visible else { continue }
        let size = min(900 * scale * 60000 / max(p.depth, 1), 260 * scale)
        square(glowLayer, halo, p.ndc, size / w, size / h, rgba(1.0, 0.82, 0.58, 0.55))
        square(glowLayer, halo, p.ndc, size * 0.32 / w, size * 0.32 / h, rgba(1.0, 0.95, 0.85, 0.9))
        square(glowLayer, halo, p.ndc, size * 2.4 / w, size * 2.4 / h, rgba(0.55, 0.45, 0.8, 0.16))
    }
}

let host = Host(title: "Galaxy Collision - Open Numen", stage: .canvas(canvas))

host.handle("merger") { _ in
    let t = merger.time()
    return success([
        ("time", String(format: "%.3f", t)),
        ("stars", String(merger.stars())),
        ("separation", String(format: "%.1f", merger.separation(min(t, encounter.duration)))),
        ("loose", String(merger.loose(1.6))),
        ("cycle", String(cycle)),
    ])
}

host.run()
