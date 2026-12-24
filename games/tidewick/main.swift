import AppKit
import Foundation
import NumenHost
import NumenRender
import NumenSound
import TidewickCore

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }

var game = tidewick.Game()

let canvas = Canvas()
canvas.clear = (0.015, 0.02, 0.03)
var textures: [Int] = []
for index in 0..<game.atlasCount() {
    textures.append(canvas.texture(game.atlas(index)))
}
var layers: [CanvasLayer] = []
for index in 0..<game.layerCount() {
    let texture = textures[Int(game.layerAtlas(index))]
    layers.append(canvas.layer(texture, blend: game.layerAdditive(index) ? .additive : .alpha))
}
var sceneryShown = game.sceneryVersion()
game.dropImages()

let host = Host(title: "Tidewick", stage: .canvas(canvas))
let sound = Soundtrack(master: 0.8)
sound.attach(to: host)
let rate = sound.rate

let beds: [(String, Bool)] = [("rain", false), ("downpour", false), ("wind", false), ("gale", false), ("sea", true), ("surf", true), ("gutter", false),
                              ("machines", false)]
for (name, placed) in beds {
    let key = name
    sound.endless(key, takes: 3, volume: 0, fade: 4, drift: 0.3, bus: "ambience", at: placed ? v3(0, -20, 0) : nil, near: 6, far: 70) { seed in
        tidewick.bed(std.string(key), rate, seed)
    }
}

let making = DispatchQueue(label: "org.opennumen.games.tidewick.making", qos: .utility)
let effectList: [String] = tidewick.effectNames().map { String($0) }
making.async {
    for name in effectList {
        let count = Int(tidewick.effectVariants(std.string(name)))
        var takes: [Samples] = []
        for k in 0..<count {
            takes.append(tidewick.effect(std.string(name), rate, UInt32(k) &* 7919 &+ 17))
        }
        DispatchQueue.main.async {
            var next = 0
            sound.variants(name, count: takes.count, voices: 3) { _ in
                let samples = takes[min(next, takes.count - 1)]
                next += 1
                return samples
            }
        }
    }
}

var music: [Int: Samples] = [:]
var playing = -1
making.async {
    for piece in 0..<Int(tidewick.musicPieces()) {
        let samples = tidewick.music(Int32(piece), rate)
        DispatchQueue.main.async { music[piece] = samples }
    }
}

func mixSound() {
    let mix = game.mix()
    let piece = Int(mix.music)
    if piece != playing, let samples = music[piece] {
        if playing >= 0 { sound.stop("music.\(playing)", fade: 2.5) }
        sound.bed("music.\(piece)", samples, volume: mix.musicVolume, fade: 3, bus: "music")
        playing = piece
    } else if piece == playing {
        sound.level("music.\(piece)", mix.musicVolume)
    }
    sound.level("rain", mix.rain)
    sound.level("downpour", mix.downpour)
    sound.level("wind", mix.wind)
    sound.level("gale", mix.gale)
    sound.level("sea", mix.sea)
    sound.level("surf", mix.surf)
    sound.level("gutter", mix.gutter)
    sound.level("machines", mix.machines)
    sound.move("sea", to: v3(mix.seaX, mix.seaY, 0))
    sound.move("surf", to: v3(mix.seaX + 12, mix.seaY, -6))
    sound.listen(at: v3(mix.listenerX, mix.listenerY, 8), facing: v3(0, 0, -1))
    sound.update()
    if mix.quit { NSApplication.shared.terminate(nil) }
}

let pulse = Timer(timeInterval: 1.0 / 30.0, repeats: true) { _ in mixSound() }
RunLoop.main.add(pulse, forMode: .common)

canvas.tick = { c in
    let keys = host.input
    var controls = tidewick.Controls()
    var move: Float = 0
    if keys.isDown("left") || keys.isDown("a") { move -= 1 }
    if keys.isDown("right") || keys.isDown("d") { move += 1 }
    if move == 0 { move = keys.stick }
    controls.move = move
    controls.jump = keys.isDown("space") || keys.isDown("z")
    controls.run = keys.isDown("shift")
    controls.down = keys.isDown("down") || keys.isDown("s")
    controls.up = keys.isDown("up") || keys.isDown("w")
    controls.hook = keys.isDown("x") || keys.isDown("c")
    controls.pause = keys.isDown("p") || keys.isDown("escape")
    controls.confirm = keys.isDown("return")
    controls.back = keys.isDown("escape")
    controls.aspect = c.aspect
    game.tick(controls)
    for cue in game.cues() {
        let name = String(cue.name)
        if cue.spatial {
            sound.call(name, at: v3(cue.x, cue.y, 0), volume: cue.volume, near: cue.near, far: cue.far, pitch: 0.94...1.06)
        } else {
            sound.call(name, volume: cue.volume, pitch: 0.97...1.03)
        }
    }
}

canvas.draw = { c in
    if game.sceneryVersion() != sceneryShown {
        sceneryShown = game.sceneryVersion()
        c.textures[textures[3]].replace(game.atlas(3))
        game.dropImages()
    }
    for index in 0..<layers.count {
        let layer = layers[index]
        layer.batch.clear()
        game.draw(Int32(index), c.aspect, &layer.batch)
        let m = game.view(Int32(index), c.aspect)
        layer.transform = [m[0], m[1], m[2], m[3], m[4], m[5]]
    }
}

host.mouse.onMove = { _ in
    let n = host.mouse.ndc
    game.pointer(n.x, n.y, false, false)
}
host.mouse.onDown = { button, _ in
    let n = host.mouse.ndc
    game.pointer(n.x, n.y, button == .left, false)
}
host.mouse.onUp = { button, _ in
    let n = host.mouse.ndc
    game.pointer(n.x, n.y, false, button == .left)
}

func forward(_ name: String, _ arguments: [String]) -> String {
    var words = tidewick.Words()
    words.push_back(std.string(name))
    for word in arguments { words.push_back(std.string(word)) }
    return String(game.command(words))
}

host.handle("game") { arguments in
    let text = forward("game", arguments)
    guard text.hasSuffix("}") else { return text }
    let view = String(format: ",\"view\":[%.1f,%.1f],\"music\":%d}", host.mouse.width, host.mouse.height, playing)
    return String(text.dropLast()) + view
}
for name in ["hero", "world", "level", "warp", "boss", "strike", "power", "lives", "choose", "pausemenu", "title"] {
    let command = name == "pausemenu" ? "pause" : name
    host.handle(name) { arguments in forward(command, arguments) }
}

host.run()
