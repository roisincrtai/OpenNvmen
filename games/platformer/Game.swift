import Foundation
import NumenHost
import NumenPhysics2D
import NumenRender

enum Foe { case walker, hopper, flyer }

enum Cell: UInt8 { case empty, solid, oneWay, hazard, rapids, shallow, entrance, exit }

struct Enemy {
    var species: Species
    var kind: Foe
    var body = numen.physics.Body2()
    var dir: Float = -1
    var alive = true
    var gone: Float = 0
    var timer: Float = 1
    var roll: Float = 0
    var squash: Float = 0
    var grounded = false
    var home = V2()
    var phase: Float = 0
    var swoop: Float = 0
    var target = V2()
    var stride: Float = 0
}

struct Seed {
    var position: V2
    var taken = false
    var phase: Float
    var rise: Float = 0
}

struct Crate {
    var column: Int
    var row: Int
    var broken = false
    var shake: Float = 0
}

struct Spring {
    var position: V2
    var squeeze: Float = 0
}

struct Mover {
    var base: V2
    var reach: V2
    var period: Float
    var box = numen.physics.Box2()
    var velocity = V2()
}

struct Firefly {
    var base: V2
    var phase: Float
    var speed: Float
    var size: Float
}

struct Debris {
    var body = numen.physics.Body2()
    var angle: Float = 0
    var spin: Float = 0
    var frame: Int32 = 0
    var size: Float = 0.4
    var life: Float = 5
    var rock = false
    var harmful = false
}

struct Faller {
    var column: Int
    var body = numen.physics.Body2()
    var falling = false
    var fallen = false
    var shake: Float = 0
}

struct Block {
    var body = numen.physics.Body2()
}

struct Drip {
    var x: Float
    var top: Float
    var floor: Float
    var y: Float
    var wait: Float
    var speed: Float = 0
}

enum BossState: String { case waiting, pacing, pawing, charging, dazed, hurt, fleeing, gone }

struct Boss {
    var body = numen.physics.Body2()
    var state = BossState.waiting
    var timer: Float = 0
    var dir: Float = -1
    var hits = 0
    var stride: Float = 0
    var flash: Float = 0
}

enum Phase: String { case title, map, playing, dying, cleared, over, ending, credits, paused }

struct SoundCue {
    var name: String
    var at: V2?
    var volume: Float
    var pitch: Float = 1
}

struct Button {
    var name: String
    var label: String
    var centre: V2
    var size: V2
    func contains(_ p: V2) -> Bool { abs(p.x - centre.x) <= size.x / 2 && abs(p.y - centre.y) <= size.y / 2 }
}

let step: Float = 1.0 / 120.0
let heroHalf = v(0.28, 0.45)
let wideAspect: Float = 16.0 / 9.0

final class Game {
    var level = 0
    var theme = Theme.forest
    var grid = numen.physics.TileGrid()
    var cells: [Cell] = []
    var tileFrames: [Int32] = []
    var depth: [UInt8] = []
    var decor: [(V2, Int32, Float, Float)] = []
    var backs: [(V2, Int32, V2)] = []
    var lips: [(V2, Bool)] = []
    var waiting = false
    var soil: [(V2, Int, Bool, Float)] = []
    var columns = 0
    var rows = 0
    var hero = numen.physics.PlatformerController()
    var seeds: [Seed] = []
    var enemies: [Enemy] = []
    var crates: [Crate] = []
    var springs: [Spring] = []
    var movers: [Mover] = []
    var checkpoints: [(V2, Bool)] = []
    var torches: [V2] = []
    var waterfalls: [(V2, Float)] = []
    var falls: [Faller] = []
    var blocks: [Block] = []
    var debris: [Debris] = []
    var drips: [Drip] = []
    var boss: Boss?
    var arena: (Float, Float) = (0, 0)
    var fight = false
    var goal = V2()
    var start = V2()
    var respawn = V2()
    var solids = numen.physics.Solids()
    var score = 0
    var lives = 3
    var collected = 0
    var total = 0
    var phase = Phase.title
    var resume = Phase.playing
    var timer: Float = 0
    var invulnerable: Float = 0
    var camera = Camera2D()
    var dust = numen.render.Particles2D(2400, 9)
    var lights = numen.render.Particles2D(2400, 21)
    var rng = Random(5)
    var clock: Float = 0
    var banner = ""
    var bannerTime: Float = 0
    var wasGrounded = false
    var tilt: Float = 0
    var squash = v(1, 1)
    var stride: Float = 0
    var deaths = 0
    var stomps = 0
    var broken = 0
    var bounces = 0
    var flies: [Firefly] = []
    var runDust: Float = 0
    var event = ""
    var sounds: [SoundCue] = []
    var controlsHeld = false
    var unlocked = 1
    var selected = 0
    var travel: Float = 1
    var travelFrom = 0
    var menu = 0
    var held: Set<String> = []
    var music = true
    var stepPhase: Float = 0
    var wading = false
    var landed: Float = 0
    var cleared: Set<Int> = []
    var levelScore = 0
    var levelSeeds = 0

    init() {
        load(0, fresh: true)
        phase = .title
        menu = 0
        banner = ""
        bannerTime = 0
    }

    func play(_ name: String, at: V2? = nil, volume: Float = 1, pitch: Float = 1) { sounds.append(SoundCue(name: name, at: at, volume: volume, pitch: pitch)) }

    func cell(_ c: Int, _ r: Int) -> Cell {
        guard c >= 0, c < columns, r >= 0, r < rows else { return r < 0 || c < 0 || c >= columns ? .solid : .empty }
        return cells[r * columns + c]
    }

    func cellAt(_ p: V2) -> Cell { cell(Int(floor(p.x)), Int(floor(p.y))) }

    func load(_ index: Int, fresh: Bool) {
        level = index
        let info = levels[index]
        theme = info.theme
        rows = info.rows.count
        columns = info.rows.map { $0.count }.max() ?? 0
        grid = numen.physics.TileGrid(Int32(columns), Int32(rows), 1)
        cells = Array(repeating: .empty, count: columns * rows)
        tileFrames = Array(repeating: -1, count: columns * rows)
        depth = Array(repeating: 0, count: columns * rows)
        seeds = []
        enemies = []
        crates = []
        springs = []
        movers = []
        checkpoints = []
        decor = []
        backs = []
        lips = []
        soil = []
        flies = []
        torches = []
        waterfalls = []
        falls = []
        blocks = []
        debris = []
        drips = []
        boss = nil
        fight = false
        arena = (0, 0)
        if fresh {
            score = 0
            lives = 3
            collected = 0
            deaths = 0
            stomps = 0
            broken = 0
            bounces = 0
        }
        levelScore = score
        levelSeeds = collected
        total = 0
        clock = 0
        stride = 0
        stepPhase = 0
        wading = false
        landed = 0
        tilt = 0
        controlsAxis = 0
        runDust = 0
        timer = 0
        event = ""
        sounds = []
        rng = Random(UInt32(5 + index))
        dust = numen.render.Particles2D(2400, UInt32(9 + index))
        lights = numen.render.Particles2D(2400, UInt32(21 + index))
        let raw: [[Character]] = info.rows.map { Array($0) + Array(repeating: " ", count: columns - $0.count) }
        func at(_ c: Int, _ r: Int) -> Character {
            if c < 0 || c >= columns || r < 0 { return "#" }
            if r >= rows { return " " }
            return raw[rows - 1 - r][c]
        }
        let themeArt = scenes[theme.rawValue]
        var decorRng = Random(UInt32(101 + index))
        var entranceLow: Float = 1e9, exitHigh: Float = -1e9
        for r in 0..<rows {
            for c in 0..<columns {
                let ch = at(c, r)
                let x = Float(c), y = Float(r)
                let i = r * columns + c
                switch ch {
                case "#":
                    grid.set(Int32(c), Int32(r), .Solid)
                    cells[i] = .solid
                    var mask = 0
                    if at(c, r + 1) != "#" { mask |= 1 }
                    if at(c + 1, r) != "#" { mask |= 2 }
                    if at(c, r - 1) != "#" { mask |= 4 }
                    if at(c - 1, r) != "#" { mask |= 8 }
                    tileFrames[i] = themeArt.tiles[Int(mixHash(UInt32(c), UInt32(r)) & 3)][mask]
                    if mask & 1 != 0 && mask & 2 != 0 && at(c + 1, r) == " " { lips.append((v(x + 1, y + 1), false)) }
                    if mask & 1 != 0 && mask & 8 != 0 && at(c - 1, r) == " " { lips.append((v(x, y + 1), true)) }
                    if mask & 1 != 0 && at(c, r + 1) == " " && decorRng.next() < 0.3 {
                        let kind = decorRng.index(themeArt.decor.count)
                        decor.append((v(x + 0.5 + decorRng.range(-0.25, 0.25), y + 1), themeArt.decor[kind], decorRng.range(0.7, 1.15), decorRng.range(0, 6)))
                    }
                    if mask & 1 != 0 && at(c, r + 1) == " " && decorRng.next() < 0.07 && !themeArt.backs.isEmpty {
                        let kind = decorRng.index(themeArt.backs.count)
                        backs.append((v(x + 0.5, y + 1 - 0.2), themeArt.backs[kind], themeArt.backSize[kind]))
                    }
                case "=":
                    grid.set(Int32(c), Int32(r), .OneWay)
                    cells[i] = .oneWay
                case "x":
                    grid.set(Int32(c), Int32(r), .Hazard)
                    cells[i] = .hazard
                case "~":
                    grid.set(Int32(c), Int32(r), .Hazard)
                    cells[i] = .rapids
                case "w":
                    cells[i] = .shallow
                case "o":
                    seeds.append(Seed(position: v(x + 0.5, y + 0.5), phase: Float(c) * 0.7))
                    total += 1
                case "B", "S", "V":
                    let kind: Foe = ch == "B" ? .walker : (ch == "S" ? .hopper : .flyer)
                    let species = speciesFor(theme, kind)
                    var e = Enemy(species: species, kind: kind)
                    e.body.position = v(x + 0.5, y)
                    e.body.half = kind == .walker ? v(0.36, 0.38) : (kind == .hopper ? v(0.4, 0.33) : v(0.4, 0.3))
                    e.timer = 0.6 + Float(c % 5) * 0.2
                    e.home = v(x + 0.5, y + 0.5)
                    e.phase = Float(c) * 0.37
                    enemies.append(e)
                case "C":
                    crates.append(Crate(column: c, row: r))
                    total += 1
                case "^":
                    springs.append(Spring(position: v(x + 0.5, y)))
                case "-":
                    movers.append(Mover(base: v(x + 0.5, y + 0.5), reach: v(2.5, 0), period: 4.2))
                case "|":
                    movers.append(Mover(base: v(x + 0.5, y), reach: v(0, 2.4), period: 3.6))
                case "K":
                    checkpoints.append((v(x + 0.5, y), false))
                case "G":
                    goal = v(x + 0.5, y)
                case "P":
                    start = v(x + 0.5, y)
                case "f", "*", "c":
                    decor.append((v(x + 0.5, y), themeArt.decor[ch == "f" ? 3 : (ch == "c" || theme == .cave ? 0 : 2)], 1.1, 0))
                case "t":
                    torches.append(v(x + 0.5, y + 0.3))
                case "F":
                    var floorY = y
                    while floorY > 0 && at(c, Int(floorY) - 1) == " " { floorY -= 1 }
                    waterfalls.append((v(x + 0.5, y + 1), y + 1 - floorY + 0.4))
                case "T":
                    var f = Faller(column: c)
                    f.body.position = v(x + 0.5, y)
                    f.body.half = v(0.22, 0.45)
                    falls.append(f)
                case "M":
                    var b = Block()
                    b.body.position = v(x + 0.5, y)
                    b.body.half = v(0.5, 0.5)
                    blocks.append(b)
                case "W":
                    var b = Boss()
                    b.body.position = v(x + 0.5, y)
                    b.body.half = v(1.0, 0.72)
                    boss = b
                case "E":
                    cells[i] = .entrance
                    entranceLow = min(entranceLow, x)
                case "D":
                    grid.set(Int32(c), Int32(r), .Solid)
                    cells[i] = .exit
                    exitHigh = max(exitHigh, x)
                default:
                    break
                }
            }
        }
        if boss != nil { arena = (entranceLow + 1, exitHigh) }
        for r in 0..<rows {
            for c in 0..<columns where cells[r * columns + c] == .solid {
                var d = 0
                search: for k in 1...4 {
                    for dr in -k...k {
                        for dc in -k...k where abs(dr) == k || abs(dc) == k {
                            let n = cell(c + dc, r + dr)
                            if n != .solid && n != .exit { break search }
                        }
                    }
                    d = k
                }
                depth[r * columns + c] = UInt8(d)
                let h = mixHash(UInt32(c) &* 7 &+ 3, UInt32(r) &* 13 &+ UInt32(level))
                if d >= 2 && h % 6 == 0 && !themeArt.soil.isEmpty {
                    soil.append((v(Float(c) + 0.5, Float(r) + 0.5), Int(h >> 8) % themeArt.soil.count, (h >> 4) & 1 == 0, Float(d)))
                }
            }
        }
        if theme == .cave {
            for c in 0..<columns {
                for r in 1..<rows where cell(c, r) == .solid && cell(c, r - 1) == .empty && mixHash(UInt32(c), 77) % 5 == 0 {
                    var floorY = Float(r - 1)
                    while floorY > 0 && cell(c, Int(floorY) - 1) == .empty { floorY -= 1 }
                    let top = Float(r) - 0.05
                    drips.append(Drip(x: Float(c) + 0.5, top: top, floor: floorY, y: top, wait: Float(mixHash(UInt32(c), 3) % 100) / 12))
                    break
                }
            }
        }
        var flyRng = Random(UInt32(7 + index * 3))
        let flyCount = theme == .forest ? Int(Float(columns) * 0.6) : (theme == .cave ? Int(Float(columns) * 0.25) : (theme == .ruin ? Int(Float(columns) * 0.3) : 0))
        for _ in 0..<flyCount {
            flies.append(Firefly(base: v(flyRng.range(0, Float(columns)), flyRng.range(2, Float(rows) - 3)), phase: flyRng.range(0, 6.28),
                                 speed: flyRng.range(0.3, 0.9), size: flyRng.range(0.25, 0.6)))
        }
        respawn = start
        camera = Camera2D()
        camera.height = 13
        camera.low = v(0, -1)
        camera.high = v(Float(columns), Float(rows) + 1)
        dust.clear()
        lights.clear()
        clock = 0
        banner = info.name
        bannerTime = 2.6
        phase = .playing
        timer = 0
        spawn()
        moveMovers()
    }

    func speciesFor(_ theme: Theme, _ kind: Foe) -> Species {
        switch (theme, kind) {
        case (.forest, .walker): return .hedgehog
        case (.forest, _): return .toad
        case (.cave, .walker): return .salamander
        case (.cave, .hopper): return .cricket
        case (.stream, .walker): return .crayfish
        case (.stream, .hopper): return .frog
        case (.ruin, .walker): return .rat
        case (.ruin, .hopper): return .toad
        default: return .bat
        }
    }

    func spawn() {
        hero = numen.physics.PlatformerController()
        hero.body.half = heroHalf
        hero.place(respawn)
        wasGrounded = false
        squash = v(1, 1)
        tilt = 0
        invulnerable = 1.2
        camera.snap(hero.body.position, wideAspect)
    }

    func moveMovers() {
        for i in movers.indices {
            let m = movers[i]
            let w = 2 * Float.pi / m.period
            let s = sin(clock * w), c = cos(clock * w)
            let centre = v(m.base.x + m.reach.x * s, m.base.y + m.reach.y * s)
            movers[i].box = numen.physics.Box2(low: v(centre.x - 1.5, centre.y - 0.5), high: v(centre.x + 1.5, centre.y))
            movers[i].velocity = v(m.reach.x * w * c, m.reach.y * w * c)
        }
        rebuildSolids()
    }

    func rebuildSolids() {
        solids.clear()
        for m in movers {
            solids.push_back(numen.physics.Solid2(box: m.box, velocity: m.velocity, oneWay: true, enabled: true))
        }
        for c in crates {
            let b = numen.physics.Box2(low: v(Float(c.column), Float(c.row)), high: v(Float(c.column + 1), Float(c.row + 1)))
            solids.push_back(numen.physics.Solid2(box: b, velocity: V2(), oneWay: false, enabled: !c.broken))
        }
        for b in blocks {
            solids.push_back(numen.physics.Solid2(box: b.body.box(), velocity: b.body.velocity, oneWay: false, enabled: true))
        }
    }

    func controls(_ input: Input) -> numen.physics.PlatformerInput {
        var i = numen.physics.PlatformerInput()
        var axis: Float = 0
        if input.isDown("right") || input.isDown("d") { axis += 1 }
        if input.isDown("left") || input.isDown("a") { axis -= 1 }
        if input.stick != 0 && axis == 0 { axis = input.stick }
        i.move = axis
        i.jump = input.isDown("space") || input.isDown("up") || input.isDown("w") || input.isDown("z")
        i.run = input.isDown("shift") || input.isDown("x")
        i.down = input.isDown("down") || input.isDown("s")
        return i
    }

    func pressed(_ input: Input, _ names: [String]) -> Bool {
        names.contains { input.isDown($0) && !held.contains($0) }
    }

    func tick(_ input: Input) {
        if waiting && phase != .title && phase != .map && phase != .credits {
            held = Set(Input.keyNames.filter { input.isDown($0) })
            return
        }
        clock += step
        bannerTime = max(0, bannerTime - step)
        switch phase {
        case .title: titleTick(input)
        case .map: mapTick(input)
        case .paused: pausedTick(input)
        case .ending: endingTick(input)
        case .credits: creditsTick(input)
        default: worldTick(input)
        }
        held = Set(Input.keyNames.filter { input.isDown($0) })
    }

    func worldTick(_ input: Input) {
        controlsAxis = controls(input).move
        if phase == .playing && pressed(input, ["escape", "p"]) {
            resume = phase
            phase = .paused
            menu = 0
            play("ui.open")
            return
        }
        if phase == .playing && pressed(input, ["r"]) {
            activate("restart")
            return
        }
        if phase == .over && pressed(input, ["return", "space"]) {
            activate("again")
            return
        }
        moveMovers()
        switch phase {
        case .playing: playing(controls(input))
        case .dying: dying()
        case .cleared: clearing()
        case .over: timer += step
        default: break
        }
        enemiesStep()
        bossStep()
        fallersStep()
        blocksStep()
        debrisStep()
        dripsStep()
        for i in springs.indices { springs[i].squeeze = max(0, springs[i].squeeze - step * 4) }
        for i in crates.indices { crates[i].shake = max(0, crates[i].shake - step * 4) }
        for i in seeds.indices where seeds[i].rise > 0 {
            seeds[i].position.y += seeds[i].rise * step
            seeds[i].rise = max(0, seeds[i].rise - 14 * step)
        }
        ambience()
        dust.update(step)
        lights.update(step)
        squash = v(squash.x + (1 - squash.x) * min(1, step * 12), squash.y + (1 - squash.y) * min(1, step * 12))
        let lean = hero.grounded ? 0 : clamp(hero.body.velocity.y * 0.018, -0.3, 0.3)
        tilt += (lean - tilt) * min(1, step * 10)
        camera.track(hero.body.position, hero.body.velocity, hero.grounded, step, wideAspect)
    }

    func titleTick(_ input: Input) {
        let count = buttons(wideAspect * 9).count
        if pressed(input, ["down", "s"]) { menu = (menu + 1) % count; play("ui.move") }
        if pressed(input, ["up", "w"]) { menu = (menu + count - 1) % count; play("ui.move") }
        if pressed(input, ["return", "space"]) { activate(buttons(wideAspect * 9)[min(menu, count - 1)].name) }
        moveMovers()
        enemiesStep()
        ambience()
        dust.update(step)
        lights.update(step)
        let drift = start.x + 6.5 + 1.5 * sin(clock * 0.05)
        camera.track(v(drift, start.y + 2.5), v(0, 0), true, step, wideAspect)
    }

    func mapTick(_ input: Input) {
        timer += step
        travel = min(1, travel + step / 2.2)
        if pressed(input, ["right", "d"]) && selected + 1 < unlocked { select(selected + 1) }
        if pressed(input, ["left", "a"]) && selected > 0 { select(selected - 1) }
        if pressed(input, ["return", "space"]) { activate("go") }
        if pressed(input, ["escape"]) { activate("title") }
    }

    func pausedTick(_ input: Input) {
        let count = buttons(wideAspect * 9).count
        if pressed(input, ["down", "s"]) { menu = (menu + 1) % count; play("ui.move") }
        if pressed(input, ["up", "w"]) { menu = (menu + count - 1) % count; play("ui.move") }
        if pressed(input, ["return", "space"]) { activate(buttons(wideAspect * 9)[min(menu, count - 1)].name) }
        if pressed(input, ["escape", "p"]) { activate("resume") }
    }

    func endingTick(_ input: Input) {
        timer += step
        if timer > 1.5 && pressed(input, ["return", "space", "escape"]) || timer > 11 { toCredits() }
    }

    func creditsTick(_ input: Input) {
        timer += step
        if timer > 1 && pressed(input, ["return", "space", "escape"]) || timer > creditsLength { activate("title") }
    }

    func toCredits() {
        phase = .credits
        timer = 0
        play("ui.open")
    }

    func select(_ index: Int) {
        guard index >= 0, index < unlocked, index != selected else { return }
        travelFrom = selected
        selected = index
        travel = 0
        play("ui.move")
    }

    func openMap(from: Int, to: Int) {
        phase = .map
        travelFrom = from
        selected = to
        level = to
        travel = from == to ? 1 : 0
        timer = 0
        play("ui.open")
    }

    func activate(_ name: String) {
        switch name {
        case "new":
            play("ui.press")
            unlocked = max(unlocked, 1)
            score = 0
            lives = 3
            collected = 0
            openMap(from: 0, to: 0)
        case "map":
            play("ui.press")
            openMap(from: selected, to: selected)
        case "sound":
            play("ui.press")
            music.toggle()
        case "go":
            play("ui.press")
            let fresh = lives <= 0
            load(selected, fresh: fresh)
        case "title":
            play("ui.press")
            load(0, fresh: true)
            phase = .title
            menu = 0
            banner = ""
            bannerTime = 0
        case "resume":
            play("ui.press")
            phase = resume
        case "restart":
            play("ui.press")
            score = levelScore
            collected = levelSeeds
            load(level, fresh: false)
        case "again":
            play("ui.press")
            load(level, fresh: true)
        default:
            break
        }
    }

    func buttons(_ width: Float) -> [Button] {
        let cx = width / 2
        let size = v(3.6, 0.8)
        switch phase {
        case .title:
            return [Button(name: "new", label: "NEW GAME", centre: v(cx, 3.3), size: size),
                    Button(name: "map", label: "TRAIL MAP", centre: v(cx, 2.35), size: size),
                    Button(name: "sound", label: music ? "MUSIC: ON" : "MUSIC: OFF", centre: v(cx, 1.4), size: size)]
        case .map:
            return [Button(name: "go", label: "SET OFF", centre: v(cx + 2.1, 0.75), size: size),
                    Button(name: "title", label: "TITLE", centre: v(cx - 2.1, 0.75), size: size)]
        case .paused:
            return [Button(name: "resume", label: "RESUME", centre: v(cx, 5.6), size: size),
                    Button(name: "restart", label: "RESTART", centre: v(cx, 4.65), size: size),
                    Button(name: "map", label: "TRAIL MAP", centre: v(cx, 3.7), size: size),
                    Button(name: "title", label: "TITLE", centre: v(cx, 2.75), size: size)]
        case .over:
            return [Button(name: "again", label: "TRY AGAIN", centre: v(cx, 3.6), size: size),
                    Button(name: "title", label: "TITLE", centre: v(cx, 2.65), size: size)]
        case .credits:
            return [Button(name: "title", label: "TITLE", centre: v(width - 2.2, 0.75), size: size)]
        default:
            return []
        }
    }

    func mapPoint(_ p: V2, _ width: Float) -> V2 {
        let scale: Float = 7.4 / 9
        let left = width / 2 - 8 * scale
        return v(left + p.x * scale, 1.45 + p.y * scale)
    }

    func click(_ p: V2, _ width: Float) {
        if phase == .ending {
            if timer > 0.5 { toCredits() }
            return
        }
        for (i, b) in buttons(width).enumerated() where b.contains(p) {
            menu = i
            activate(b.name)
            return
        }
        if phase == .map {
            for k in 0..<min(unlocked, levels.count) where len(sub(mapPoint(mapNodes[k], width), p)) < 0.5 {
                select(k)
                return
            }
        }
    }

    func hover(_ p: V2, _ width: Float) {
        for (i, b) in buttons(width).enumerated() where b.contains(p) && menu != i {
            menu = i
            play("ui.move")
        }
    }

    func burst(_ at: V2, _ colour: Rgba, count: Int32, speed: Float, frame: Int32, life: Float = 0.6, size: Float = 0.2,
               gravity: Float = 6, glow: Bool = false, up: Float = 1, drag: Float = 2) {
        var b = numen.render.Burst()
        b.count = count
        b.position = at
        b.velocity = v(0, up)
        b.spread = v(speed, speed)
        b.life = life
        b.lifeSpread = life * 0.4
        b.size = size
        b.endSize = size * 0.2
        b.gravity = gravity
        b.drag = drag
        b.spin = 6
        b.frame = frame
        b.colour = colour
        b.endColour = alpha(colour, 0)
        if glow { lights.burst(b) } else { dust.burst(b) }
    }

    func heroBox() -> numen.physics.Box2 { hero.body.box() }

    func surface() -> String {
        if wading { return "step.water" }
        let p = hero.body.position
        let below = cell(Int(floor(p.x)), Int(floor(p.y - 0.1)))
        if hero.carrier >= 0 || below == .oneWay { return theme == .cave ? "step.stone" : "step.wood" }
        switch theme {
        case .forest: return "step.soft"
        case .cave: return "step.stone"
        case .stream: return "step.gravel"
        case .ruin: return "step.stone"
        }
    }

    func playing(_ input: numen.physics.PlatformerInput) {
        controlsHeld = input.jump
        let falling = hero.body.velocity.y
        let before = hero.jumps
        let contact = hero.step(input, step, grid, solids)
        let moverCount = movers.count, crateEnd = movers.count + crates.count
        let look = looks[theme.rawValue]
        if hero.jumps > before {
            play("jump", volume: 0.8)
            squash = v(0.9, 1.1)
            burst(hero.body.position, alpha(look.dust, 0.6), count: 6, speed: 1.5, frame: art.mote, life: 0.45, size: 0.22, gravity: 1)
        }
        if contact.ceilingSolid >= moverCount && contact.ceilingSolid < crateEnd {
            smash(Int(contact.ceilingSolid) - moverCount)
            hero.body.velocity.y = min(hero.body.velocity.y, -1)
        }
        if hero.grounded && hero.carrier >= moverCount && hero.carrier < crateEnd && falling < -9 && !crates[Int(hero.carrier) - moverCount].broken {
            smash(Int(hero.carrier) - moverCount)
            hero.launch(input.jump ? 15 : 11, true)
        }
        let p = hero.body.position
        let inWater = cellAt(v(p.x, p.y + 0.15)) == .shallow
        if inWater && !wading {
            play("splash", at: p, volume: min(1, 0.4 + abs(falling) * 0.04))
            burst(v(p.x, floor(p.y) + 0.6), alpha(hex(0xd8eef4), 0.8), count: 16, speed: 2.6, frame: art.drop, life: 0.6, size: 0.18, gravity: 14, up: 3)
        }
        wading = inWater
        if wading { hero.body.velocity.x = clamp(hero.body.velocity.x, -6, 6) }
        if hero.grounded && !wasGrounded && falling < -5 {
            let k = min(1, -falling / 24)
            play(surface(), at: p, volume: 0.6 + 0.5 * k, pitch: 0.85)
            play("land", at: p, volume: 0.3 + 0.7 * k)
            squash = v(1 + 0.12 * k, 1 - 0.12 * k)
            landed = 0.3
            burst(p, alpha(look.dust, 0.55), count: Int32(4 + 8 * k), speed: 2.5, frame: art.mote, life: 0.5, size: 0.26, gravity: 0.5, up: 0.6)
        }
        if hero.grounded && abs(hero.body.velocity.x) > 0.5 {
            let gallop = abs(hero.body.velocity.x) > 7.2
            let length: Float = gallop ? 1.6 : 1.0
            let before = stepPhase
            stepPhase += abs(hero.body.velocity.x) * step / length
            let falls: [Float] = gallop ? [0.04, 0.56] : [0.0, 0.5]
            for f in falls where floor(before - f) != floor(stepPhase - f) {
                play(surface(), at: p, volume: gallop ? 0.55 : 0.4, pitch: gallop ? 1.0 : 1.05)
            }
            if abs(hero.body.velocity.x) > 7 {
                runDust += step
                if runDust > 0.07 {
                    runDust = 0
                    if wading {
                        burst(v(p.x, floor(p.y) + 0.6), alpha(hex(0xd8eef4), 0.7), count: 3, speed: 1.4, frame: art.drop, life: 0.5, size: 0.14, gravity: 12, up: 2)
                    } else {
                        burst(v(p.x - (hero.facingRight ? 0.3 : -0.3), p.y + 0.05), alpha(look.dust, 0.4), count: 1, speed: 0.6, frame: art.mote, life: 0.6, size: 0.3, gravity: -0.4, up: 0.5)
                    }
                }
            }
        }
        wasGrounded = hero.grounded
        landed = max(0, landed - step)
        stride += abs(hero.body.velocity.x) * step
        invulnerable = max(0, invulnerable - step)
        let box = heroBox()
        for i in springs.indices {
            let s = springs[i]
            let pad = numen.physics.Box2(low: v(s.position.x - 0.42, s.position.y), high: v(s.position.x + 0.42, s.position.y + 0.55))
            if hero.body.velocity.y <= 0 && box.overlaps(pad) && hero.body.position.y > s.position.y - 0.05 {
                hero.launch(28, false)
                springs[i].squeeze = 1
                squash = v(0.85, 1.18)
                bounces += 1
                play("spring", at: s.position)
                burst(v(s.position.x, s.position.y + 0.7), alpha(hex(0xf0e0c0), 0.8), count: 14, speed: 2.4, frame: art.mote, life: 1.2, size: 0.16, gravity: -0.4, glow: true)
            }
        }
        for i in seeds.indices where !seeds[i].taken {
            let q = seeds[i].position
            let near = numen.physics.Box2(low: v(q.x - 0.35, q.y - 0.4), high: v(q.x + 0.35, q.y + 0.4))
            if box.overlaps(near) {
                seeds[i].taken = true
                collected += 1
                score += 10
                play("seed", at: q, volume: 0.7, pitch: 1 + Float(collected % 5) * 0.03)
                burst(q, hex(0xffd88a), count: 10, speed: 2.4, frame: art.spark, life: 0.5, size: 0.26, gravity: 0, glow: true, up: 0.5)
                if collected % 50 == 0 {
                    lives += 1
                    banner = "EXTRA LIFE"
                    bannerTime = 1.6
                    play("life")
                }
            }
        }
        for i in checkpoints.indices where !checkpoints[i].1 {
            let q = checkpoints[i].0
            if abs(hero.body.position.x - q.x) < 0.6 && abs(hero.body.position.y - q.y) < 2 {
                checkpoints[i].1 = true
                respawn = q
                play("checkpoint", at: q)
                banner = "CHECKPOINT"
                bannerTime = 1.4
                burst(v(q.x + 0.32, q.y + 1.4), hex(0xffc870), count: 18, speed: 2, frame: art.spark, life: 0.9, size: 0.24, gravity: -1, glow: true)
            }
        }
        let open = boss.map { $0.state == .fleeing || $0.state == .gone } ?? true
        if open && abs(hero.body.position.x - goal.x) < 0.9 && hero.body.position.y < goal.y + 3 && hero.body.position.y >= goal.y - 0.5 {
            finish()
            return
        }
        if let b = boss, !fight, b.state == .waiting, hero.body.position.x > arena.0 + 1.5 {
            startFight()
        }
        if contact.hazard && invulnerable <= 0 { hurt(water: cellAt(v(p.x, p.y - 0.2)) == .rapids) }
        if hero.body.position.y < -2 { hurt(fell: true) }
    }

    func finish() {
        phase = .cleared
        timer = 0
        score += 500 + lives * 100
        play("goal")
        banner = level + 1 < levels.count ? "LEVEL CLEAR" : "THE PASS IS OPEN"
        bannerTime = 3
        event = "cleared"
        cleared.insert(level)
    }

    func startFight() {
        fight = true
        boss?.state = .pacing
        boss?.timer = 1.6
        for r in 0..<rows {
            for c in 0..<columns where cells[r * columns + c] == .entrance {
                grid.set(Int32(c), Int32(r), .Solid)
            }
        }
        banner = "OLD TUSK"
        bannerTime = 2.4
        camera.shake(0.4)
        play("gate", at: v(arena.0, 5))
        play("boar.grunt", at: boss?.body.position, volume: 1)
    }

    func endFight() {
        fight = false
        for r in 0..<rows {
            for c in 0..<columns where cells[r * columns + c] == .entrance {
                grid.set(Int32(c), Int32(r), .Empty)
            }
        }
        if var b = boss, b.state != .fleeing, b.state != .gone {
            b.state = .waiting
            b.body.position = v(arena.1 - 6.5, 4)
            b.body.velocity = V2()
            boss = b
        }
        debris.removeAll { $0.rock }
    }

    func smash(_ index: Int) {
        guard index >= 0, index < crates.count, !crates[index].broken else { return }
        crates[index].broken = true
        broken += 1
        score += 50
        let centre = v(Float(crates[index].column) + 0.5, Float(crates[index].row) + 0.5)
        play("crate", at: centre)
        camera.shake(0.3)
        for k in 0..<7 {
            var d = Debris()
            d.body.position = v(centre.x + rng.range(-0.35, 0.35), centre.y - 0.2 + rng.range(-0.2, 0.3))
            d.body.half = v(0.12, 0.06)
            d.body.velocity = v(rng.range(-4, 4), rng.range(3, 9))
            d.spin = rng.range(-14, 14)
            d.frame = art.splinters[k % art.splinters.count]
            d.size = rng.range(0.35, 0.55)
            d.life = rng.range(3.5, 5)
            debris.append(d)
        }
        burst(centre, hex(0xb8885a), count: 14, speed: 3.5, frame: art.mote, life: 0.8, size: 0.2, gravity: 4, up: 1.5)
        seeds.append(Seed(position: centre, taken: false, phase: 0, rise: 4))
        rebuildSolids()
    }

    func hurt(fell: Bool = false, water: Bool = false) {
        guard phase == .playing else { return }
        phase = .dying
        timer = 0
        lives -= 1
        deaths += 1
        event = fell ? "fell" : (water ? "swept" : "hurt")
        play("hurt")
        if water {
            play("splash", at: hero.body.position, volume: 1)
            burst(hero.body.position, alpha(hex(0xd8eef4), 0.85), count: 26, speed: 3.5, frame: art.drop, life: 0.8, size: 0.2, gravity: 14, up: 4)
        }
        camera.shake(0.5)
        hero.body.velocity = v(hero.facingRight ? -3 : 3, fell || water ? 0 : 13)
        burst(v(hero.body.position.x, hero.body.position.y + 0.5), hex(0xffffff), count: 12, speed: 3, frame: art.mote, life: 0.6, size: 0.3, gravity: 0, glow: true)
    }

    func dying() {
        timer += step
        hero.body.velocity.y -= 40 * step
        hero.body.position = V2(x: hero.body.position.x + hero.body.velocity.x * step, y: hero.body.position.y + hero.body.velocity.y * step)
        if timer > 1.2 {
            if lives > 0 {
                phase = .playing
                if fight { endFight() }
                spawn()
            } else {
                phase = .over
                timer = 0
                menu = 0
                banner = "GAME OVER"
                bannerTime = 3
                play("over")
            }
        }
    }

    func clearing() {
        timer += step
        hero.body.velocity = v(0, 0)
        if Int(timer * 20) % 2 == 0 {
            burst(v(goal.x + rng.range(-0.9, 0.9), goal.y + rng.range(0.3, 2.8)), looks[theme.rawValue].glow, count: 1, speed: 0.6, frame: art.spark,
                  life: 0.9, size: 0.26, gravity: -1.5, glow: true)
        }
        if timer > 3 {
            if level + 1 >= levels.count {
                phase = .ending
                timer = 0
                event = "ending"
            } else {
                unlocked = max(unlocked, level + 2)
                openMap(from: level, to: level + 1)
            }
        }
    }

    func enemiesStep() {
        let options = numen.physics.MoveOptions()
        for i in enemies.indices {
            var e = enemies[i]
            if !e.alive {
                e.gone += step
                e.body.velocity.y -= 30 * step
                e.body.position = V2(x: e.body.position.x + e.body.velocity.x * step, y: e.body.position.y + e.body.velocity.y * step)
                e.roll += step * 9
                enemies[i] = e
                continue
            }
            if abs(e.body.position.x - camera.centre.x) > 24 {
                continue
            }
            if e.kind == .flyer {
                flyerStep(&e)
            } else {
                e.body.velocity.y = max(e.body.velocity.y - 40 * step, -20)
                switch e.kind {
                case .walker:
                    e.body.velocity.x = e.dir * 2.4
                default:
                    if e.grounded {
                        e.body.velocity.x = 0
                        e.timer -= step
                        let dx = hero.body.position.x - e.body.position.x
                        if e.timer <= 0 && abs(dx) < 9 {
                            e.dir = dx >= 0 ? 1 : -1
                            e.body.velocity = v(e.dir * 3, 10.5)
                            e.timer = 1.5
                            e.squash = -0.35
                            if abs(dx) < 12 && phase == .playing { play(e.species == .cricket ? "cricket" : "hop", at: e.body.position, volume: 0.6) }
                        } else if e.timer <= 0 {
                            e.timer = 0.5
                        }
                    }
                }
                let contact = numen.physics.move(&e.body, e.body.velocity * step, grid, solids, options)
                let landed = contact.ground && !e.grounded
                e.grounded = contact.ground
                if contact.ground && e.body.velocity.y < 0 {
                    if landed && e.kind == .hopper {
                        e.squash = 0.35
                        if phase == .playing && abs(e.body.position.x - hero.body.position.x) < 12 { play("thud", at: e.body.position, volume: 0.35) }
                    }
                    e.body.velocity.y = 0
                }
                if contact.left || contact.right { e.dir = -e.dir }
                if e.kind == .walker && e.grounded {
                    let ahead = v(e.body.position.x + e.dir * (e.body.half.x + 0.1), e.body.position.y - 0.3)
                    let below = grid.atPoint(ahead)
                    if below == .Empty || below == .Hazard { e.dir = -e.dir }
                    e.roll -= e.body.velocity.x * step / 0.4
                    e.stride += abs(e.body.velocity.x) * step
                }
                e.squash += (0 - e.squash) * min(1, step * 8)
                if contact.hazard || e.body.position.y < -3 { e.alive = false }
            }
            if phase == .playing {
                let enemyBox = numen.physics.Box2(low: v(e.body.position.x - e.body.half.x * 0.85, e.body.position.y),
                                                  high: v(e.body.position.x + e.body.half.x * 0.85, e.body.position.y + e.body.half.y * 1.8))
                if heroBox().overlaps(enemyBox) {
                    let feet = hero.body.position.y
                    if hero.body.velocity.y < 0.5 && feet > e.body.position.y + e.body.half.y * 0.8 {
                        e.alive = false
                        e.body.velocity = v(hero.body.velocity.x * 0.4, 6)
                        stomps += 1
                        score += 100
                        hero.launch(controlsHeld ? 16 : 11, true)
                        squash = v(0.88, 1.14)
                        play("stomp", at: e.body.position)
                        play(cry(e.species), at: e.body.position, volume: 0.8)
                        camera.shake(0.2)
                        burst(v(e.body.position.x, e.body.position.y + 0.4), alpha(looks[theme.rawValue].dust, 0.7),
                              count: 12, speed: 3, frame: art.mote, life: 0.6, size: 0.24, gravity: 2, up: 1.5)
                    } else if invulnerable <= 0 {
                        enemies[i] = e
                        hurt()
                        continue
                    }
                }
            }
            enemies[i] = e
        }
    }

    func cry(_ species: Species) -> String {
        switch species {
        case .hedgehog, .rat: return "squeak"
        case .toad, .frog: return "croak"
        case .bat: return "bat"
        default: return "click"
        }
    }

    func flyerStep(_ e: inout Enemy) {
        e.phase += step
        let toHero = sub(hero.body.position, e.body.position)
        if e.swoop > 0 {
            e.swoop -= step
            let goal = e.swoop > 0.9 ? e.target : e.home
            let d = sub(goal, e.body.position)
            let l = max(len(d), 0.001)
            let speed: Float = e.swoop > 0.9 ? 7.5 : 3.5
            e.body.velocity = mul(d, min(speed, l * 6) / l)
            if e.swoop > 0.9 && l < 0.3 { e.swoop = 0.9 }
        } else {
            let wander = v(e.home.x + 2.4 * sin(e.phase * 0.8) - e.body.position.x, e.home.y + 0.6 * sin(e.phase * 1.9) - e.body.position.y)
            e.body.velocity = mul(wander, 2.5)
            e.timer -= step
            if phase == .playing && e.timer <= 0 && abs(toHero.x) < 6 && toHero.y < 1 && toHero.y > -7 {
                e.swoop = 2.2
                e.target = v(hero.body.position.x, hero.body.position.y + 0.4)
                e.timer = 3.5
                play("bat", at: e.body.position, volume: 0.7)
            }
        }
        e.dir = e.body.velocity.x >= 0 ? 1 : -1
        e.body.position = add(e.body.position, mul(e.body.velocity, step))
    }

    func bossStep() {
        guard var b = boss else { return }
        let options = numen.physics.MoveOptions()
        b.timer -= step
        b.flash = max(0, b.flash - step)
        let dx = hero.body.position.x - b.body.position.x
        var vx: Float = 0
        switch b.state {
        case .waiting:
            vx = 0
        case .pacing:
            b.dir = dx >= 0 ? 1 : -1
            vx = b.dir * 1.8
            if b.timer <= 0 {
                b.state = .pawing
                b.timer = b.hits >= 2 ? 0.6 : 0.9
                play("boar.grunt", at: b.body.position)
            }
        case .pawing:
            b.dir = dx >= 0 ? 1 : -1
            if Int(b.timer * 10) % 3 == 0 {
                burst(v(b.body.position.x + b.dir * 0.8, b.body.position.y + 0.05), alpha(looks[theme.rawValue].dust, 0.5), count: 2, speed: 1, frame: art.mote, life: 0.7, size: 0.3, gravity: -0.3, up: 0.6)
            }
            if b.timer <= 0 {
                b.state = .charging
                b.timer = 6
                play("boar.squeal", at: b.body.position)
            }
        case .charging:
            vx = b.dir * (b.hits >= 1 ? 13 : 11.5)
            if b.timer <= 0 {
                b.state = .pacing
                b.timer = 1
            }
        case .dazed:
            vx = 0
            if b.timer <= 0 {
                b.state = .pacing
                b.timer = 1.2
            }
        case .hurt:
            vx = -b.dir * 3 * b.timer
            if b.timer <= 0 {
                if b.hits >= 3 {
                    b.state = .fleeing
                    b.dir = 1
                    for r in 0..<rows {
                        for c in 0..<columns where cells[r * columns + c] == .exit {
                            grid.set(Int32(c), Int32(r), .Empty)
                        }
                    }
                    banner = "OLD TUSK FLEES"
                    bannerTime = 2.4
                    score += 2000
                    play("gate", at: v(arena.1, 5))
                    play("boar.squeal", at: b.body.position)
                } else {
                    b.state = .pacing
                    b.timer = 0.8
                }
            }
        case .fleeing:
            vx = 12
            if b.body.position.x > Float(columns) - 4.2 { b.state = .gone }
        case .gone:
            boss = b
            return
        }
        b.body.velocity.x = vx
        b.body.velocity.y = max(b.body.velocity.y - 40 * step, -20)
        let wasCharging = b.state == .charging
        let contact = numen.physics.move(&b.body, b.body.velocity * step, grid, numen.physics.Solids(), options)
        if contact.ground && b.body.velocity.y < 0 { b.body.velocity.y = 0 }
        if b.state == .pacing || b.state == .charging { b.stride += abs(vx) * step }
        if b.state == .charging && Int(b.stride / 0.8) != Int((b.stride - abs(vx) * step) / 0.8) {
            play("hoof", at: b.body.position, volume: 0.9)
        }
        if wasCharging && (contact.left || contact.right) {
            b.state = .dazed
            b.timer = 2.6
            camera.shake(0.9)
            play("impact", at: b.body.position, volume: 1)
            burst(v(b.body.position.x + b.dir * 1.0, b.body.position.y + 0.8), alpha(hex(0xa8a090), 0.7), count: 24, speed: 4, frame: art.mote, life: 0.9, size: 0.3, gravity: 3, up: 1)
            for _ in 0..<4 {
                var d = Debris()
                d.body.position = v(rng.range(arena.0 + 1, arena.1 - 1), Float(rows) - 4.3)
                d.body.half = v(0.18, 0.18)
                d.body.velocity = v(rng.range(-1, 1), rng.range(-2, 0))
                d.spin = rng.range(-6, 6)
                d.frame = art.rocks[rng.index(art.rocks.count)]
                d.size = rng.range(0.5, 0.75)
                d.life = 4
                d.rock = true
                d.harmful = true
                debris.append(d)
            }
        }
        if phase == .playing && b.state != .fleeing && b.state != .gone && b.state != .waiting {
            let box = numen.physics.Box2(low: v(b.body.position.x - b.body.half.x * 0.9, b.body.position.y),
                                         high: v(b.body.position.x + b.body.half.x * 0.9, b.body.position.y + b.body.half.y * 2))
            if heroBox().overlaps(box) {
                let above = hero.body.position.y > b.body.position.y + b.body.half.y * 1.4 && hero.body.velocity.y < 0.5
                if above && b.state == .dazed {
                    b.hits += 1
                    b.state = .hurt
                    b.timer = 0.7
                    b.flash = 0.4
                    stomps += 1
                    score += 500
                    hero.launch(controlsHeld ? 17 : 13, true)
                    play("stomp", at: b.body.position)
                    play("boar.squeal", at: b.body.position)
                    camera.shake(0.4)
                } else if above {
                    hero.launch(12, true)
                    play("thud", at: b.body.position)
                } else if b.state != .dazed && b.state != .hurt && invulnerable <= 0 {
                    boss = b
                    hurt()
                    return
                }
            }
        }
        boss = b
    }

    func fallersStep() {
        let options = numen.physics.MoveOptions()
        for i in falls.indices where !falls[i].fallen {
            var f = falls[i]
            if !f.falling {
                let dx = abs(hero.body.position.x - f.body.position.x)
                if phase == .playing && dx < 1.4 && hero.body.position.y < f.body.position.y {
                    f.shake += step
                    if f.shake > 0.35 {
                        f.falling = true
                        play("crack", at: f.body.position, volume: 0.8)
                    }
                }
            } else {
                f.body.velocity.y = max(f.body.velocity.y - 40 * step, -26)
                let contact = numen.physics.move(&f.body, f.body.velocity * step, grid, solids, options)
                if phase == .playing && invulnerable <= 0 && heroBox().overlaps(f.body.box()) {
                    falls[i] = f
                    hurt()
                    return
                }
                if contact.ground || f.body.position.y < -3 {
                    f.fallen = true
                    play("shatter", at: f.body.position)
                    camera.shake(0.25)
                    for _ in 0..<5 {
                        var d = Debris()
                        d.body.position = add(f.body.position, v(rng.range(-0.2, 0.2), 0.2))
                        d.body.half = v(0.08, 0.08)
                        d.body.velocity = v(rng.range(-3.5, 3.5), rng.range(2, 6))
                        d.spin = rng.range(-12, 12)
                        d.frame = art.rocks[rng.index(art.rocks.count)]
                        d.size = rng.range(0.2, 0.35)
                        d.life = 3
                        d.rock = true
                        debris.append(d)
                    }
                    burst(add(f.body.position, v(0, 0.2)), alpha(hex(0xd8ccb0), 0.7), count: 14, speed: 2.5, frame: art.mote, life: 0.7, size: 0.22, gravity: 2)
                }
            }
            falls[i] = f
        }
    }

    func blocksStep() {
        guard !blocks.isEmpty else { return }
        let options = numen.physics.MoveOptions()
        var others = numen.physics.Solids()
        for m in movers { others.push_back(numen.physics.Solid2(box: m.box, velocity: m.velocity, oneWay: true, enabled: true)) }
        let hb = heroBox()
        for i in blocks.indices {
            var b = blocks[i]
            let bb = b.body.box()
            let side = hb.high.y > bb.low.y + 0.1 && hb.low.y < bb.high.y - 0.1
            var push: Float = 0
            if phase == .playing && side && hero.grounded {
                if abs(hb.high.x - bb.low.x) < 0.12 && hero.body.velocity.x >= 0 && controlsAxis > 0 { push = 2.6 }
                if abs(hb.low.x - bb.high.x) < 0.12 && hero.body.velocity.x <= 0 && controlsAxis < 0 { push = -2.6 }
            }
            b.body.velocity.x = push
            b.body.velocity.y = max(b.body.velocity.y - 40 * step, -20)
            let before = b.body.position.x
            let contact = numen.physics.move(&b.body, b.body.velocity * step, grid, others, options)
            if contact.ground && b.body.velocity.y < -6 {
                play("thud", at: b.body.position, volume: 1)
                camera.shake(0.2)
            }
            if contact.ground && b.body.velocity.y < 0 { b.body.velocity.y = 0 }
            if abs(b.body.position.x - before) > 0.001 && Int(clock * 4) != Int((clock - step) * 4) { play("scrape", at: b.body.position, volume: 0.5) }
            blocks[i] = b
        }
        rebuildSolids()
    }

    var controlsAxis: Float = 0

    func debrisStep() {
        guard !debris.isEmpty else { return }
        let options = numen.physics.MoveOptions()
        for i in debris.indices {
            var d = debris[i]
            d.life -= step
            d.body.velocity.y = max(d.body.velocity.y - 30 * step, -24)
            let fall = d.body.velocity.y
            let contact = numen.physics.move(&d.body, d.body.velocity * step, grid, solids, options)
            if contact.ground && fall < 0 {
                if fall < -3 {
                    d.body.velocity.y = -fall * 0.35
                    d.body.velocity.x *= 0.7
                    d.spin *= 0.6
                    if d.rock && fall < -8 { play("rock", at: d.body.position, volume: min(1, -fall * 0.06)) }
                } else {
                    d.body.velocity.y = 0
                    d.body.velocity.x *= 0.85
                    d.spin *= 0.8
                }
                d.harmful = false
            }
            if contact.left || contact.right { d.body.velocity.x = -d.body.velocity.x * 0.4 }
            d.angle += d.spin * step
            if d.harmful && phase == .playing && invulnerable <= 0 && heroBox().overlaps(d.body.box()) {
                debris[i] = d
                hurt()
                return
            }
            debris[i] = d
        }
        debris.removeAll { $0.life <= 0 || $0.body.position.y < -4 }
    }

    func dripsStep() {
        for i in drips.indices {
            var d = drips[i]
            if d.wait > 0 {
                d.wait -= step
                d.y = d.top
            } else {
                d.speed += 20 * step
                d.y -= d.speed * step
                if d.y <= d.floor + 0.02 {
                    if abs(d.x - camera.centre.x) < 14 {
                        play("drip", at: v(d.x, d.floor), volume: 0.6, pitch: 0.85 + Float(mixHash(UInt32(d.x * 10), UInt32(clock * 10)) % 40) / 100)
                        burst(v(d.x, d.floor + 0.05), alpha(hex(0xc8e4f0), 0.8), count: 7, speed: 1.3, frame: art.drop, life: 0.4, size: 0.09, gravity: 12, up: 1.8)
                        burst(v(d.x, d.floor + 0.04), alpha(hex(0xd8ecf4), 0.25), count: 2, speed: 0.3, frame: art.smoke, life: 0.8, size: 0.35, gravity: 0, up: 0.2, drag: 3)
                    }
                    d.y = d.top
                    d.speed = 0
                    d.wait = 2 + Float(mixHash(UInt32(d.x * 7), UInt32(clock * 3)) % 60) / 10
                }
            }
            drips[i] = d
        }
    }

    func ambience() {
        let low = camera.viewLow(wideAspect, v(1, 1)), high = camera.viewHigh(wideAspect, v(1, 1))
        switch theme {
        case .forest:
            if rng.next() < 0.07 {
                var p = numen.render.Particle()
                p.position = v(rng.range(low.x, high.x + 4), high.y + 0.5)
                p.velocity = v(rng.range(-1.6, -0.6), rng.range(-1.2, -0.7))
                p.life = 9
                p.size = rng.range(0.2, 0.3)
                p.endSize = p.size
                p.spin = rng.range(-3, 3)
                p.drag = 0.1
                p.frame = art.leaves[rng.index(art.leaves.count)]
                let hue = rng.pick([hex(0xc8642e), hex(0xd89a3a), hex(0x9a4a2a), hex(0xb0802a)])
                p.colour = hue
                p.endColour = alpha(scaled(hue, 0.8), 0.7)
                dust.emit(p)
            }
            if rng.next() < 0.12 {
                var p = numen.render.Particle()
                p.position = v(rng.range(low.x, high.x), rng.range(low.y + 2, high.y))
                p.velocity = v(rng.range(-0.15, 0.15), rng.range(-0.05, 0.12))
                p.life = 5
                p.size = rng.range(0.05, 0.1)
                p.endSize = p.size
                p.frame = art.mote
                p.colour = alpha(hex(0xffd8a0), 0.0)
                p.endColour = alpha(hex(0xffd8a0), 0.6)
                lights.emit(p)
            }
            pollen(low, high, hex(0xf0e0a0))
        case .cave:
            if rng.next() < 0.06 {
                var p = numen.render.Particle()
                p.position = v(rng.range(low.x, high.x), rng.range(low.y + 1, high.y - 1))
                p.velocity = v(rng.range(-0.1, 0.1), rng.range(0.05, 0.2))
                p.life = 6
                p.size = rng.range(0.05, 0.09)
                p.endSize = 0.02
                p.frame = art.mote
                p.colour = alpha(hex(0xd8ecff), 0.5)
                p.endColour = alpha(hex(0xd8ecff), 0)
                lights.emit(p)
            }
        case .stream:
            for (top, length) in waterfalls where abs(top.x - camera.centre.x) < 16 && rng.next() < 0.5 {
                var p = numen.render.Particle()
                p.position = v(top.x + rng.range(-0.5, 0.5), top.y - length + 0.3)
                p.velocity = v(rng.range(-1.5, 1.5), rng.range(0.8, 2.4))
                p.life = 1.4
                p.size = rng.range(0.3, 0.6)
                p.endSize = p.size * 2.2
                p.drag = 1.5
                p.gravity = 1
                p.frame = art.smoke
                p.colour = alpha(hex(0xe8f2f6), 0.3)
                p.endColour = alpha(hex(0xe8f2f6), 0)
                dust.emit(p)
                var spray = numen.render.Particle()
                spray.position = v(top.x + rng.range(-0.45, 0.45), top.y - length + 0.15)
                spray.velocity = v(rng.range(-2.6, 2.6), rng.range(1.5, 4.2))
                spray.life = rng.range(0.4, 0.8)
                spray.size = rng.range(0.06, 0.12)
                spray.endSize = 0.03
                spray.gravity = 11
                spray.frame = art.drop
                spray.colour = alpha(hex(0xf0f8ff), 0.85)
                spray.endColour = alpha(hex(0xf0f8ff), 0)
                dust.emit(spray)
                if rng.next() < 0.25 {
                    var veil = numen.render.Particle()
                    veil.position = v(top.x + rng.range(-1.2, 1.2), top.y - length + rng.range(0.4, 1.8))
                    veil.velocity = v(rng.range(-0.3, 0.3), rng.range(0.1, 0.4))
                    veil.life = 3.5
                    veil.size = rng.range(1.0, 1.6)
                    veil.endSize = veil.size * 1.8
                    veil.drag = 0.8
                    veil.frame = art.smoke
                    veil.colour = alpha(hex(0xdce8ee), 0.12)
                    veil.endColour = alpha(hex(0xdce8ee), 0)
                    dust.emit(veil)
                }
            }
            pollen(low, high, hex(0xf8f0c8))
            if rng.next() < 0.3 {
                let x = rng.range(low.x, high.x)
                if cell(Int(x), 2) == .rapids && cell(Int(x), 3) != .rapids {
                    var p = numen.render.Particle()
                    p.position = v(x, 3.0)
                    p.velocity = v(rng.range(1.0, 2.6), rng.range(1.0, 2.6))
                    p.life = 0.6
                    p.size = rng.range(0.08, 0.15)
                    p.endSize = 0.04
                    p.gravity = 9
                    p.frame = art.drop
                    p.colour = alpha(white, 0.8)
                    p.endColour = alpha(white, 0)
                    dust.emit(p)
                }
            }
        case .ruin:
            break
        }
        if rng.next() < 0.04 && theme == .ruin {
            var p = numen.render.Particle()
            p.position = v(rng.range(low.x, high.x), high.y + 0.3)
            p.velocity = v(rng.range(-0.2, 0.2), rng.range(-0.5, -0.25))
            p.life = 8
            p.size = rng.range(0.03, 0.06)
            p.endSize = p.size
            p.drag = 0.3
            p.frame = art.dot
            p.colour = alpha(hex(0xb0a898), 0.7)
            p.endColour = alpha(hex(0xb0a898), 0)
            dust.emit(p)
        }
        do {
            for t in torches where abs(t.x - camera.centre.x) < 16 && rng.next() < 0.25 {
                var p = numen.render.Particle()
                p.position = v(t.x + rng.range(-0.08, 0.08), t.y + 0.75)
                p.velocity = v(rng.range(-0.3, 0.3), rng.range(1.0, 2.2))
                p.life = rng.range(1.0, 2.2)
                p.size = rng.range(0.04, 0.08)
                p.endSize = 0.01
                p.drag = 0.6
                p.gravity = -0.3
                p.frame = art.mote
                p.colour = hex(0xffc060)
                p.endColour = alpha(hex(0xff5a20), 0)
                lights.emit(p)
                if rng.next() < 0.3 {
                    var s = numen.render.Particle()
                    s.position = v(t.x, t.y + 1.0)
                    s.velocity = v(rng.range(-0.15, 0.15), rng.range(0.5, 0.9))
                    s.life = 2.4
                    s.size = 0.25
                    s.endSize = 0.9
                    s.drag = 0.4
                    s.frame = art.smoke
                    s.colour = alpha(hex(0x3a3634), 0.25)
                    s.endColour = alpha(hex(0x3a3634), 0)
                    dust.emit(s)
                }
            }
        }
    }

    func pollen(_ low: V2, _ high: V2, _ colour: Rgba) {
        guard rng.next() < 0.1 else { return }
        var p = numen.render.Particle()
        p.position = v(rng.range(low.x - 2, high.x), rng.range(low.y + 1, high.y))
        p.velocity = v(rng.range(0.2, 0.5), rng.range(-0.08, 0.1))
        p.life = 7
        p.size = rng.range(0.035, 0.06)
        p.endSize = p.size
        p.drag = 0.05
        p.spin = rng.range(-1, 1)
        p.frame = art.dot
        p.colour = alpha(colour, 0)
        p.endColour = alpha(colour, 0.8)
        dust.emit(p)
    }
}

let creditsLength: Float = 30
