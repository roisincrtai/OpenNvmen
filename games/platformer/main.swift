import Foundation
import NumenAudio
import NumenHost
import NumenPhysics2D
import NumenProcedural
import NumenRender
import NumenSound

let launched = Date()
let canvas = Canvas(step: Double(step))

func layout<T>(_ make: () -> T, _ sheet: (inout T) -> Void) -> T {
    var a = make()
    sheet(&a)
    return a
}

let scenes: [ThemeArt] = Theme.allCases.map { theme in layout({ paintThemeArt(theme, paints: false) }) { $0.sheet.atlas.dropImage() } }
let sceneries: [SceneryArt] = Theme.allCases.map { theme in layout({ paintScenery(theme, paints: false) }) { $0.sheet.atlas.dropImage() } }

final class Startup {
    var sprites = SpriteArt(sheet: Sheet(16, 16, unit: 1))
    var map = MapArt(sheet: Sheet(16, 16, unit: 1))
    var spriteSlot = Slot()
    var themeSlot = Slot()
    var scenerySlot = Slot()
    var mapSlot = Slot()
}

let startup = Locked(Startup())
DispatchQueue.concurrentPerform(iterations: 4) { job in
    switch job {
    case 0:
        var a = paintSprites()
        let slot = upload(canvas, &a.sheet, detail: 2.5)
        startup.set { $0.sprites = a; $0.spriteSlot = slot }
    case 1:
        var a = paintThemeArt(.forest)
        let slot = upload(canvas, &a.sheet, detail: 3)
        startup.set { $0.themeSlot = slot }
    case 2:
        var a = paintScenery(.forest)
        let slot = upload(canvas, &a.sheet, detail: 2)
        startup.set { $0.scenerySlot = slot }
    default:
        var a = paintMapArt()
        let slot = upload(canvas, &a.sheet, detail: 0, normals: false)
        startup.set { $0.map = a; $0.mapSlot = slot }
    }
}
let ready = startup.get
let art = ready.sprites
let mapArt = ready.map
note(String(format: "platformer: painted the sprites, the forest and the map in %.2f s", Date().timeIntervalSince(launched)))

let game = Game()
func blank(_ width: Int32, _ height: Int32) -> Slot {
    var a = Atlas(width, height, 2)
    let slot = Slot(colour: canvas.texture(a), normals: canvas.texture(a))
    a.dropImage()
    return slot
}

let library = Library(canvas, current: ThemeSet(theme: ready.themeSlot, scenery: ready.scenerySlot, holds: .forest),
                      spare: ThemeSet(theme: blank(2048, 2048), scenery: blank(2048, 2560), holds: nil))
let renderer = Renderer(canvas, sprites: ready.spriteSlot, library: library, map: ready.mapSlot.colour)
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
    game.waiting = !library.ready(game.phase == .ending ? .forest : game.theme)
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
        ("ready", library.ready(game.phase == .ending ? .forest : (game.phase == .map ? levels[game.selected].theme : game.theme)) ? "true" : "false"),
        ("painting", json(library.job.map { String(describing: $0.theme) } ?? "")),
    ])
}

host.handle("frames") { arguments in
    if arguments.first == "reset" {
        renderer.longestDraw = 0
        renderer.draws = 0
        library.longestStep = 0
    }
    return success([
        ("draws", String(renderer.draws)),
        ("longest_ms", String(format: "%.2f", renderer.longestDraw * 1000)),
        ("longest_install_ms", String(format: "%.2f", library.longestStep * 1000)),
        ("held", json(library.sets.map { $0.holds.map { String(describing: $0) } ?? "-" }.joined(separator: ","))),
    ])
}

audio.sound.attach(to: host)

host.run()
