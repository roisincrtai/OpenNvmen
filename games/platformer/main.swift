import Foundation
import NumenAudio
import NumenHost
import NumenPhysics2D
import NumenProcedural
import NumenRender
import NumenSound

final class Painted {
    var sprites: SpriteArt?
    var themes: [ThemeArt?] = [nil, nil, nil, nil]
    var sceneries: [SceneryArt?] = [nil, nil, nil, nil]
    var map: MapArt?
}

let painted = Locked(Painted())
DispatchQueue.concurrentPerform(iterations: 10) { job in
    switch job {
    case 0:
        let a = paintSprites()
        painted.set { $0.sprites = a }
    case 1, 2, 3, 4:
        let a = paintThemeArt(Theme(rawValue: job - 1) ?? .forest)
        painted.set { $0.themes[job - 1] = a }
    case 5, 6, 7, 8:
        let a = paintScenery(Theme(rawValue: job - 5) ?? .forest)
        painted.set { $0.sceneries[job - 5] = a }
    default:
        let a = paintMapArt()
        painted.set { $0.map = a }
    }
}

let canvas = Canvas(step: Double(step))
let done = painted.get
var spriteSheet = done.sprites ?? SpriteArt(sheet: Sheet(16, 16, unit: 1))
let spriteTexture = canvas.texture(spriteSheet.sheet.atlas)
spriteSheet.sheet.makeNormals(detail: 2.5)
let spriteNormals = canvas.texture(spriteSheet.sheet.atlas)
spriteSheet.sheet.atlas.dropImage()
let art = spriteSheet
var themeTextures: [Int] = []
var themeNormals: [Int] = []
var themeSheets: [ThemeArt] = []
for k in 0..<4 {
    var a = done.themes[k] ?? ThemeArt(sheet: Sheet(16, 16, unit: 1))
    themeTextures.append(canvas.texture(a.sheet.atlas))
    a.sheet.makeNormals(detail: 3)
    themeNormals.append(canvas.texture(a.sheet.atlas))
    a.sheet.atlas.dropImage()
    themeSheets.append(a)
}
let scenes = themeSheets
var sceneryTextures: [Int] = []
var sceneryNormals: [Int] = []
var scenerySheets: [SceneryArt] = []
for k in 0..<4 {
    var a = done.sceneries[k] ?? SceneryArt(sheet: Sheet(16, 16, unit: 1))
    sceneryTextures.append(canvas.texture(a.sheet.atlas))
    a.sheet.makeNormals(detail: 2)
    sceneryNormals.append(canvas.texture(a.sheet.atlas))
    a.sheet.atlas.dropImage()
    scenerySheets.append(a)
}
let sceneries = scenerySheets
var mapSheet = done.map ?? MapArt(sheet: Sheet(16, 16, unit: 1))
let mapTexture = canvas.texture(mapSheet.sheet.atlas)
mapSheet.sheet.atlas.dropImage()
let mapArt = mapSheet
painted.set { $0 = Painted() }

let game = Game()
let renderer = Renderer(canvas, sprites: spriteTexture, themes: themeTextures, sceneries: sceneryTextures, map: mapTexture, normals: (spriteNormals, themeNormals, sceneryNormals))
let audio = Audio()

canvas.clear = (0.02, 0.02, 0.04)
canvas.draw = { canvas in renderer.draw(canvas.aspect) }

let host = Host(title: "Sorrel - Open Numen", stage: .canvas(canvas))

func hudPoint() -> V2 { host.mouse.point(on: renderer.hud) }

host.mouse.onMove = { _ in game.hover(hudPoint(), renderer.width) }
host.mouse.onUp = { button, _ in
    if button == .left {
        game.click(hudPoint(), renderer.width)
        canvas.redrawNow()
    }
}

func musicFor() -> String? {
    switch game.phase {
    case .title: return "music.title"
    case .map: return "music.map"
    case .ending, .credits: return "music.ending"
    case .over: return nil
    default:
        if game.fight, let b = game.boss, b.state != .fleeing, b.state != .gone { return "music.boss" }
        return "music." + String(describing: game.theme)
    }
}

func sceneFor() -> String {
    switch game.phase {
    case .title: return "title"
    case .map: return "map"
    case .ending, .credits: return "ending"
    default: return String(describing: game.theme)
    }
}

canvas.tick = { _ in
    game.tick(host.input)
    audio.setMusic(game.music)
    audio.music(musicFor())
    audio.scene(sceneFor())
    let ear = game.phase == .ending ? renderer.endCamera.centre : game.camera.centre
    audio.listen(ear)
    let inWorld = game.phase != .map && game.phase != .credits && game.phase != .ending
    if inWorld && game.theme == .ruin {
        let near = game.torches.sorted { abs($0.x - ear.x) < abs($1.x - ear.x) }.prefix(3).map { v($0.x, $0.y + 0.6) }
        audio.torches(Array(near), waterfalls: [])
    } else if inWorld && game.theme == .stream {
        audio.torches([], waterfalls: game.waterfalls.filter { abs($0.0.x - ear.x) < 40 }.map { v($0.0.x, $0.0.y - $0.1) })
    } else {
        audio.torches([], waterfalls: [])
    }
    for cue in game.sounds { audio.cue(cue) }
    game.sounds.removeAll()
    audio.update()
}

func list(_ p: V2) -> String { String(format: "[%.3f,%.3f]", p.x, p.y) }

host.handle("hero") { _ in
    let h = game.hero
    return success([
        ("position", list(h.body.position)),
        ("velocity", list(h.body.velocity)),
        ("state", json(game.phase == .playing ? String(cString: numen.physics.motionName(h.motion)) : game.phase.rawValue)),
        ("grounded", h.grounded ? "true" : "false"),
        ("facing", json(h.facingRight ? "right" : "left")),
        ("jumps", String(h.jumps)),
        ("phase", json(game.phase.rawValue)),
        ("level", String(game.level + 1)),
        ("lives", String(game.lives)),
        ("score", String(game.score)),
        ("seeds", String(game.collected)),
        ("total", String(game.total)),
        ("deaths", String(game.deaths)),
        ("stomps", String(game.stomps)),
        ("crates", String(game.broken)),
        ("springs", String(game.bounces)),
        ("checkpoint", list(game.respawn)),
        ("goal", list(game.goal)),
        ("event", json(game.event)),
    ])
}

host.handle("world") { _ in
    let movers = game.movers.map { String(format: "[%.3f,%.3f,%.3f]", ($0.box.low.x + $0.box.high.x) / 2, $0.box.high.y, $0.velocity.y) }
    let enemies = game.enemies.map { String(format: "[%.3f,%.3f,%d]", $0.body.position.x, $0.body.position.y, $0.alive ? 1 : 0) }
    let blocks = game.blocks.map { list($0.body.position) }
    var boss = "null"
    if let b = game.boss {
        boss = "{\"position\":\(list(b.body.position)),\"state\":\(json(b.state.rawValue)),\"hits\":\(b.hits),\"fight\":\(game.fight ? "true" : "false")}"
    }
    return success([
        ("theme", json(String(describing: game.theme))),
        ("name", json(levels[game.level].name)),
        ("movers", "[" + movers.joined(separator: ",") + "]"),
        ("enemies", "[" + enemies.joined(separator: ",") + "]"),
        ("blocks", "[" + blocks.joined(separator: ",") + "]"),
        ("boss", boss),
        ("torches", String(game.torches.count)),
        ("falls", String(game.falls.filter { !$0.fallen }.count)),
        ("debris", String(game.debris.count)),
        ("columns", String(game.columns)),
        ("rows", String(game.rows)),
        ("particles", String(game.dust.live() + game.lights.live())),
    ])
}

host.handle("level") { arguments in
    guard arguments.count == 1, let n = Int(arguments[0]), (1...levels.count).contains(n) else { return failure("usage: level 1-\(levels.count)") }
    game.unlocked = max(game.unlocked, n)
    game.selected = n - 1
    game.load(n - 1, fresh: true)
    canvas.redrawNow()
    return success([("level", String(n)), ("name", json(levels[n - 1].name))])
}

host.handle("finish") { _ in
    guard game.phase == .playing else { return failure("finish: only while playing, now \(game.phase.rawValue)") }
    game.finish()
    return success([("level", String(game.level + 1)), ("phase", json(game.phase.rawValue))])
}

func windowBox(_ centre: V2, _ size: V2) -> String {
    _ = host.mouse.answer([])
    let sx = Double(host.mouse.width) / Double(renderer.width), sy = Double(host.mouse.height) / 9
    let x0 = Double(centre.x - size.x / 2) * sx, x1 = Double(centre.x + size.x / 2) * sx
    let y0 = Double(9 - centre.y - size.y / 2) * sy, y1 = Double(9 - centre.y + size.y / 2) * sy
    return String(format: "%.1f,%.1f,%.1f,%.1f", x0, y0, x1, y1)
}

host.handle("game") { _ in
    let width = renderer.width
    let buttons = game.buttons(width).map { "[\(json($0.name)),\(windowBox($0.centre, $0.size))]" }
    var nodes: [String] = []
    if game.phase == .map {
        for k in 0..<min(game.unlocked, levels.count) { nodes.append("[\(k + 1),\(windowBox(game.mapPoint(mapNodes[k], width), v(0.6, 0.6)))]") }
    }
    return success([
        ("phase", json(game.phase.rawValue)),
        ("level", String(game.level + 1)),
        ("levels", String(levels.count)),
        ("selected", String(game.selected + 1)),
        ("unlocked", String(game.unlocked)),
        ("cleared", "[" + game.cleared.sorted().map { String($0 + 1) }.joined(separator: ",") + "]"),
        ("theme", json(String(describing: game.theme))),
        ("music", json(musicFor() ?? "")),
        ("scene", json(sceneFor())),
        ("sound", game.music ? "true" : "false"),
        ("menu", String(game.menu)),
        ("buttons", "[" + buttons.joined(separator: ",") + "]"),
        ("nodes", "[" + nodes.joined(separator: ",") + "]"),
    ])
}

audio.sound.attach(to: host)

host.run()
