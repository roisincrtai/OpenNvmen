import Foundation
import NumenHost
import NumenProcedural
import NumenRender
import PlatformerPixels

typealias V2 = numen.Vec2
typealias Rgba = numen.procedural.Rgba
typealias Paint = numen.procedural.Paint
typealias Drawing = numen.procedural.Drawing
typealias Sprite = numen.render.Sprite

func v(_ x: Float, _ y: Float) -> V2 { V2(x: x, y: y) }
func hex(_ h: UInt32, _ a: Float = 1) -> Rgba {
    Rgba(r: Float((h >> 16) & 255) / 255, g: Float((h >> 8) & 255) / 255, b: Float(h & 255) / 255, a: a)
}
func fill(_ c: Rgba) -> Paint { Paint(c) }
func alpha(_ c: Rgba, _ a: Float) -> Rgba { Rgba(r: c.r, g: c.g, b: c.b, a: a) }
func blend(_ a: Rgba, _ b: Rgba, _ t: Float) -> Rgba {
    Rgba(r: a.r + (b.r - a.r) * t, g: a.g + (b.g - a.g) * t, b: a.b + (b.b - a.b) * t, a: a.a + (b.a - a.a) * t)
}
func scaled(_ c: Rgba, _ k: Float) -> Rgba { Rgba(r: c.r * k, g: c.g * k, b: c.b * k, a: c.a) }
func tinted(_ c: Rgba, _ t: Rgba) -> Rgba { Rgba(r: c.r * t.r, g: c.g * t.g, b: c.b * t.b, a: c.a * t.a) }
let white = Rgba(r: 1, g: 1, b: 1, a: 1)
let black = Rgba(r: 0, g: 0, b: 0, a: 1)
let clearColour = Rgba(r: 0, g: 0, b: 0, a: 0)

func clamp(_ x: Float, _ a: Float, _ b: Float) -> Float { min(max(x, a), b) }
func lerp(_ a: Float, _ b: Float, _ t: Float) -> Float { a + (b - a) * t }
func smooth(_ t: Float) -> Float {
    let u = clamp(t, 0, 1)
    return u * u * (3 - 2 * u)
}
func add(_ a: V2, _ b: V2) -> V2 { v(a.x + b.x, a.y + b.y) }
func sub(_ a: V2, _ b: V2) -> V2 { v(a.x - b.x, a.y - b.y) }
func mul(_ a: V2, _ k: Float) -> V2 { v(a.x * k, a.y * k) }
func mid(_ a: V2, _ b: V2, _ t: Float = 0.5) -> V2 { v(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t) }
func len(_ a: V2) -> Float { (a.x * a.x + a.y * a.y).squareRoot() }
func dir(_ angle: Float) -> V2 { v(cos(angle), sin(angle)) }
func turn(_ p: V2, _ about: V2, _ angle: Float) -> V2 {
    let c = cos(angle), s = sin(angle)
    let d = sub(p, about)
    return v(about.x + d.x * c - d.y * s, about.y + d.x * s + d.y * c)
}

func mixHash(_ a: UInt32, _ b: UInt32) -> UInt32 {
    var h = a &* 0x9E3779B1 ^ (b &+ 0x7F4A7C15) &* 0x85EBCA77
    h ^= h >> 15
    h = h &* 0x2C1B3C6D
    h ^= h >> 12
    h = h &* 0x297A2D39
    h ^= h >> 15
    return h
}
func noise1(_ x: Float, _ seed: UInt32) -> Float {
    let i = Int32(floor(x))
    let f = x - floor(x)
    let a = Float(mixHash(UInt32(bitPattern: i), seed) >> 8) / 16777216
    let b = Float(mixHash(UInt32(bitPattern: i &+ 1), seed) >> 8) / 16777216
    return a + (b - a) * smooth(f)
}

struct Random {
    var state: UInt32
    init(_ seed: UInt32) { state = seed == 0 ? 1 : seed }
    mutating func next() -> Float {
        state ^= state << 13
        state ^= state >> 17
        state ^= state << 5
        return Float(state >> 8) / 16777216
    }
    mutating func range(_ a: Float, _ b: Float) -> Float { a + (b - a) * next() }
    mutating func chance(_ p: Float) -> Bool { next() < p }
    mutating func index(_ count: Int) -> Int { min(count - 1, Int(next() * Float(count))) }
    mutating func pick<T>(_ list: [T]) -> T { list[index(list.count)] }
    mutating func jitter(_ c: Rgba, _ amount: Float) -> Rgba { scaled(c, 1 + range(-amount, amount)) }
    mutating func fork() -> Random {
        _ = next()
        return Random(mixHash(state, 0x51ED27))
    }
}

extension Drawing {
    mutating func shape(_ points: [V2], _ paint: Paint) {
        for p in points { point(p) }
        fill(paint)
    }

    mutating func path(_ points: [V2], _ radius: Float, _ paint: Paint) {
        for p in points { point(p) }
        stroke(radius, paint)
    }

    mutating func strand(_ a: V2, _ b: V2, _ radius: Float, _ colour: Rgba) {
        taper(a, b, radius, radius * 0.2, Paint(colour))
    }

    mutating func soft(_ centre: V2, _ radii: V2, _ angle: Float, _ colour: Rgba, layers: Int = 4) {
        for k in 0..<layers {
            let f = 1 - Float(k) / Float(layers)
            ellipse(centre, v(radii.x * f, radii.y * f), angle, Paint(alpha(colour, colour.a / Float(layers))))
        }
    }

    mutating func vertical(_ low: V2, _ high: V2, _ bottom: Rgba, _ top: Rgba, corner: Float = 0) {
        rect(low, high, corner, gradient(bottom, top, v(0, low.y), v(0, high.y)))
    }
}

func wrapped(_ width: Float, _ body: (Float) -> Void) {
    for k in [-1, 0, 1] as [Float] { body(k * width) }
}

func wrapped(_ width: Float, _ rng: inout Random, _ body: (Float, inout Random) -> Void) {
    let snap = rng.fork()
    for k in [-1, 0, 1] as [Float] {
        var copy = snap
        body(k * width, &copy)
    }
}

struct Sheet {
    var atlas: Atlas
    let unit: Float
    var missing = 0
    var relief: [Int32: Float] = [:]
    let paints: Bool

    init(_ width: Int32, _ height: Int32, unit: Float, paints: Bool = true) {
        atlas = Atlas(width, height, 2)
        self.unit = unit
        self.paints = paints
    }

    mutating func frame(_ w: Float, _ h: Float, extrude: Bool = false, density: Float = 0, relief: Float = 1, blur: Int32 = 0, finish: ((V2, Rgba) -> Rgba)? = nil,
                        _ draw: (inout Drawing) -> Void) -> Int32 {
        let scale = density > 0 ? density : unit
        let index = atlas.add(Int32((w * scale).rounded(.up)), Int32((h * scale).rounded(.up)))
        if index < 0 {
            missing += 1
            return atlas.white()
        }
        if relief != 1 { self.relief[index] = relief }
        guard paints else { return index }
        var d = Drawing()
        d.origin = v(0, h)
        draw(&d)
        atlas.paint(index, scale, d)
        if let finish { texture(index, scale, finish) }
        if blur > 0 { platformer.blurFrame(&atlas, index, blur) }
        if extrude { atlas.extrude(index) }
        return index
    }
}

final class Locked<T> {
    private var value: T
    private let lock = NSLock()
    init(_ value: T) { self.value = value }
    func set(_ body: (inout T) -> Void) {
        lock.lock()
        body(&value)
        lock.unlock()
    }
    var get: T {
        lock.lock()
        defer { lock.unlock() }
        return value
    }
}

func note(_ text: String) {
    FileHandle.standardError.write((text + "\n").data(using: .utf8)!)
}
