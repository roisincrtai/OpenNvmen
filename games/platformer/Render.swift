import Foundation
import NumenHost
import NumenProcedural
import NumenRender

struct Lamp {
    var position: V2
    var colour: Rgba
    var radius: Float
    var strength: Float
}

func sprite(_ frame: Int32, _ at: V2, _ size: V2, pivot: V2 = v(0.5, 0), rotation: Float = 0, flip: Bool = false, flipY: Bool = false,
            colour: Rgba = white) -> Sprite {
    var s = Sprite()
    s.frame = frame
    s.position = at
    s.size = size
    s.pivot = pivot
    s.rotation = rotation
    s.flipX = flip
    s.flipY = flipY
    s.colour = colour
    return s
}

func digits(_ value: Int, _ count: Int) -> String {
    let s = String(max(value, 0))
    return String(repeating: "0", count: max(0, count - s.count)) + s
}

let creditLines: [String] = [
    "SORREL", "", "A SMALL GAME FOR OPEN NUMEN", "", "", "THE TRAIL", "DUSK FOREST", "CRYSTAL HOLLOW", "MOUNTAIN STREAM", "OLD RUIN", "", "",
    "THE FOLK OF THE VALLEY", "SORREL THE RED FOX", "HEDGEHOGS AND COMMON TOADS", "CAVE OLMS AND CAVE CRICKETS", "BATS, CRAYFISH AND FROGS",
    "RATS OF THE BROKEN KEEP", "OLD TUSK THE WILD BOAR", "", "",
    "EVERY PICTURE, EVERY NOTE AND EVERY SOUND", "IS COMPUTED BY THE GAME AS IT STARTS", "", "",
    "MADE WITH NUMEN RENDER, NUMEN SOUND", "AND NUMEN PHYSICS", "", "", "", "THANK YOU FOR PLAYING",
]

final class Renderer {
    let canvas: Canvas
    let spriteTexture: Int
    let library: Library
    let spriteNormals: Int
    let mask: ShadowMask
    let sky: CanvasLayer
    let farGlow: CanvasLayer
    let strips: [CanvasLayer]
    let shafts: CanvasLayer
    let back: CanvasLayer
    let ground: CanvasLayer
    let actors: CanvasLayer
    let dust: CanvasLayer
    let glow: CanvasLayer
    let water: CanvasLayer
    let front: CanvasLayer
    let shade: CanvasLayer
    let map: CanvasLayer
    let hud: CanvasLayer
    var lamps: [Lamp] = []
    var themeAtlas = scenes[0].sheet.atlas
    var atlasTheme = 0
    var endCamera = Camera2D()
    var width: Float = 16

    var firstFrame = true
    var longestDraw: Double = 0
    var draws = 0

    init(_ canvas: Canvas, sprites slot: Slot, library: Library, map mapTexture: Int) {
        self.canvas = canvas
        let sprites = slot.colour
        spriteTexture = sprites
        self.library = library
        spriteNormals = slot.normals
        let themes = [library.sets[0].theme.colour], sceneries = [library.sets[0].scenery.colour]
        mask = ShadowMask(canvas)
        sky = canvas.layer(sprites)
        farGlow = canvas.layer(sprites, blend: .additive)
        strips = (0..<4).map { _ in canvas.layer(sceneries[0]) }
        shafts = canvas.layer(sprites, blend: .additive)
        back = canvas.layer(themes[0])
        ground = canvas.layer(themes[0])
        actors = canvas.layer(sprites)
        dust = canvas.layer(sprites)
        glow = canvas.layer(sprites, blend: .additive)
        water = canvas.layer(themes[0])
        front = canvas.layer(sceneries[0])
        shade = canvas.layer(sprites)
        map = canvas.layer(mapTexture)
        hud = canvas.layer(sprites)
        endCamera.height = 13
        endCamera.snap(v(24, 7.5), wideAspect)
    }

    var worldLayers: [CanvasLayer] { [sky, farGlow, shafts, back, ground, actors, dust, glow, water, front] + strips }

    func put(_ layer: CanvasLayer, _ s: Sprite) { layer.batch.add(art.sheet.atlas, s) }

    func tile(_ layer: CanvasLayer, _ theme: Theme, _ s: Sprite) { layer.batch.add(themeAtlas, s) }

    func wanted() -> (Theme, Theme?) {
        let k: Int
        switch game.phase {
        case .title, .ending, .credits: k = 0
        case .map: k = game.selected
        default: k = game.level
        }
        let current = game.phase == .ending || game.phase == .credits ? Theme.forest : levels[min(k, levels.count - 1)].theme
        let after = k + 1 < levels.count ? levels[k + 1].theme : nil
        return (current, after)
    }

    func use(_ theme: Theme) {
        guard atlasTheme != theme.rawValue else { return }
        themeAtlas = scenes[theme.rawValue].sheet.atlas
        atlasTheme = theme.rawValue
    }

    func text(_ layer: CanvasLayer, _ words: String, _ at: V2, _ height: Float, _ colour: Rgba = white, centred: Bool = false, shadow: Bool = true) {
        let advance = height * 0.62
        let start = centred ? at.x - Float(words.count) * advance / 2 : at.x
        if shadow {
            var x = start + height * 0.05
            for c in words {
                if let f = art.font[c] { put(layer, sprite(f, v(x, at.y - height * 0.06), v(height * 0.667, height), pivot: v(0, 0), colour: alpha(black, colour.a * 0.55))) }
                x += advance
            }
        }
        var x = start
        for c in words {
            if let f = art.font[c] { put(layer, sprite(f, v(x, at.y), v(height * 0.667, height), pivot: v(0, 0), colour: colour)) }
            x += advance
        }
    }

    func flicker(_ i: Int, _ t: Float) -> Float {
        let k = Float(i)
        return 0.82 + 0.08 * sin(t * 13 + k * 1.7) + 0.05 * sin(t * 31 + k * 4.1) + 0.1 * noise1(t * 9 + k * 7, 91)
    }

    func lit(_ p: V2, _ base: Rgba) -> Rgba { base }

    func strata(_ x: Float, _ y: Float) -> Float {
        let band = noise1(y * 0.55 + noise1(x * 0.08, 7) * 1.6, 13)
        let patch = noise1(x * 0.21 + y * 0.13, 29)
        return 0.84 + 0.2 * band + 0.1 * patch
    }

    func flyPosition(_ f: Firefly, _ t: Float) -> V2 {
        v(f.base.x + sin(t * f.speed + f.phase) * 1.6 + sin(t * f.speed * 2.3) * 0.4, f.base.y + sin(t * f.speed * 1.4 + f.phase * 2) * 0.8)
    }

    func shaftMotes(_ x: Float, _ top: Float, _ length: Float, _ rotation: Float, _ width: Float, _ seed: UInt32, _ colour: Rgba, _ strength: Float) {
        let t = game.clock
        let along = v(sin(rotation), -cos(rotation)), across = v(cos(rotation), sin(rotation))
        for i in 0..<18 {
            let h = mixHash(seed, UInt32(i))
            let u = Float(h % 1000) / 1000, w = Float((h >> 10) % 1000) / 1000 - 0.5
            let speed = 0.05 + Float((h >> 20) % 100) / 1000
            let s = (u + t * speed / length).truncatingRemainder(dividingBy: 1)
            let sway = sin(t * (0.4 + u) + Float(i)) * 0.12
            let p = add(v(x, top), add(mul(along, s * length), mul(across, w * width * 0.8 + sway)))
            let edge = 1 - abs(w) * 2
            let twinkle = 0.5 + 0.5 * sin(t * (1.3 + u * 2) + Float(i) * 2.1)
            let fade = smooth(s * 6) * smooth((1 - s) * 3)
            let k = strength * edge * fade * twinkle
            guard k > 0.02 else { continue }
            put(shafts, sprite(art.mote, p, v(0.09, 0.09), pivot: v(0.5, 0.5), colour: alpha(colour, k)))
        }
    }

    func light(_ theme: Theme, _ camera: Camera2D, _ aspect: Float, level: Bool) {
        let c = camera.centre
        let (ambient, sun) = skyLight(theme, c, far: false)
        let near = lamps.sorted { len(sub($0.position, c)) < len(sub($1.position, c)) }.prefix(11)
        let lights = [sun] + near.map { lamp in
            pointLight(lamp.position, lamp.colour, height: lamp.radius * 0.16, radius: lamp.radius, flat: lamp.strength * 0.8, distance: lamp.radius * 0.2, size: 0.3)
        }
        if level { mask.update(game) }
        let shadows = level ? mask.shadows : nil
        for layer in [back, ground, actors, dust, water] {
            layer.ambient = ambient
            layer.lights = lights
            layer.shadows = nil
        }
        ground.shadows = shadows
        actors.shadows = shadows
        back.lights = Array(lights.prefix(7))
        dust.lights = Array(lights.prefix(7))
        back.ambient = (ambient.0 * 0.88, ambient.1 * 0.88, ambient.2 * 0.9)
        let set = library.set(for: theme) ?? library.sets[0]
        back.normals = set.theme.normals
        ground.normals = set.theme.normals
        water.normals = set.theme.normals
        actors.normals = spriteNormals
        dust.normals = spriteNormals
        let (farAmbient, farSun) = skyLight(theme, c, far: true)
        for layer in strips + [front] {
            layer.normals = set.scenery.normals
            layer.ambient = farAmbient
            layer.lights = [farSun]
            layer.shadows = nil
        }
    }

    func floorBelow(_ x: Float, _ y: Float) -> Float {
        var r = Int(floor(y - 0.01))
        let c = Int(floor(x))
        while r >= 0 {
            let k = game.cell(c, r)
            if k == .solid || k == .oneWay || k == .exit { return Float(r + 1) }
            r -= 1
        }
        return -10
    }

    func shadow(_ at: V2, _ size: Float, _ strength: Float) {
        let floorY = floorBelow(at.x, at.y + 0.05)
        let h = at.y - floorY
        guard h >= -0.05, h < 5 else { return }
        let k = max(0, 1 - h / 5)
        put(actors, sprite(art.shadow, v(at.x, floorY - 0.12), v(size * (1 - h * 0.08), size * 0.4 * (1 - h * 0.06)), pivot: v(0.5, 0), colour: alpha(white, strength * k)))
    }

    func draw(_ aspect: Float) {
        let began = Date()
        defer {
            longestDraw = max(longestDraw, Date().timeIntervalSince(began))
            draws += 1
        }
        if firstFrame {
            firstFrame = false
            note(String(format: "platformer: first frame drawn %.2f s after launch", Date().timeIntervalSince(launched)))
        }
        let (current, after) = wanted()
        library.poll(current: current, next: after)
        width = 9 * aspect
        for layer in worldLayers + [shade, map, hud] { layer.batch.clear() }
        map.visible = game.phase == .map
        let needed: Theme = game.phase == .ending ? .forest : game.theme
        let showWorld = game.phase != .map && game.phase != .credits && library.ready(needed)
        for layer in worldLayers { layer.visible = showWorld }
        if game.phase != .map && game.phase != .credits && !showWorld {
            drawCard()
            if game.phase == .title { drawOverlay(aspect) }
            return
        }
        shade.screen(width: width, height: 9)
        map.screen(width: width, height: 9)
        hud.screen(width: width, height: 9)
        if game.phase == .ending {
            drawEnding(aspect)
        } else if showWorld {
            drawWorld(aspect, game.theme, game.camera)
        }
        drawOverlay(aspect)
    }

    func drawCard() {
        shade.batch.gradient(art.sheet.atlas, v(0, 0), v(width, 9), hex(0x07060a), hex(0x15101c))
        let info = levels[min(game.level, levels.count - 1)]
        text(hud, info.name, v(width / 2, 4.45), 0.62, hex(0xfff0c0), centred: true)
        text(hud, info.place, v(width / 2, 3.75), 0.3, alpha(white, 0.6), centred: true)
    }

    func drawWorld(_ aspect: Float, _ theme: Theme, _ camera: Camera2D) {
        let t = game.clock
        let look = looks[theme.rawValue]
        let set = library.set(for: theme) ?? library.sets[0]
        use(theme)
        back.texture = set.theme.colour
        ground.texture = set.theme.colour
        water.texture = set.theme.colour
        for layer in strips { layer.texture = set.scenery.colour }
        front.texture = set.scenery.colour
        for layer in [back, ground, actors, dust, glow, water] { layer.view(camera, aspect: aspect) }
        let low = camera.viewLow(aspect, v(1, 1)), high = camera.viewHigh(aspect, v(1, 1))
        lamps = []
        for (i, p) in game.torches.enumerated() where p.x > low.x - 9 && p.x < high.x + 9 {
            lamps.append(Lamp(position: v(p.x, p.y + 0.55), colour: look.rim, radius: 7.5, strength: 1.05 * flicker(i, t)))
        }
        for (p, on) in game.checkpoints where on && p.x > low.x - 6 && p.x < high.x + 6 {
            lamps.append(Lamp(position: v(p.x + 0.3, p.y + 1.5), colour: hex(0xffb860), radius: 4.5, strength: 0.6 * flicker(Int(p.x), t)))
        }
        if theme == .cave {
            for (p, frame, _, _) in game.decor where frame == scenes[1].decor[0] && p.x > low.x - 5 && p.x < high.x + 5 {
                lamps.append(Lamp(position: v(p.x, p.y + 0.4), colour: hex(0x6ab0e0), radius: 3.6, strength: 0.45))
            }
        }
        for (k, f) in game.flies.enumerated() {
            let p = flyPosition(f, t)
            guard p.x > low.x - 2 && p.x < high.x + 2 && p.y > low.y - 1 && p.y < high.y + 1 else { continue }
            let blinkOn = max(0, sin(t * (0.8 + f.speed) + Float(k) * 1.7))
            guard blinkOn > 0.2 else { continue }
            let colour: Rgba = theme == .forest ? hex(0xd8ff80) : (theme == .cave ? hex(0x7ad0ff) : hex(0xffd890))
            lamps.append(Lamp(position: p, colour: colour, radius: 1.8, strength: 0.5 * blinkOn))
        }
        if abs(game.goal.x - camera.centre.x) < 22 {
            lamps.append(Lamp(position: v(game.goal.x, game.goal.y + 1.8), colour: look.glow, radius: 4.5, strength: 0.4))
        }
        light(theme, camera, aspect, level: true)
        drawSky(aspect, theme, camera)
        drawStrips(aspect, theme, camera)
        drawShafts(aspect, theme, camera)
        drawTerrain(theme, low, high, look)
        drawProps(theme, low, high, look)
        drawActors(theme, low, high, look)
        drawLights(theme, low, high, look)
        drawWater(theme, low, high, look)
        _ = game.dust.draw(&dust.batch, art.sheet.atlas)
        _ = game.lights.draw(&glow.batch, art.sheet.atlas)
    }

    func drawSky(_ aspect: Float, _ theme: Theme, _ camera: Camera2D) {
        let look = looks[theme.rawValue]
        sky.screen(width: 1, height: 1)
        sky.batch.gradient(art.sheet.atlas, v(0, 0), v(1, 0.3), look.horizon, look.skyLow)
        sky.batch.gradient(art.sheet.atlas, v(0, 0.3), v(1, 0.62), look.skyLow, look.skyMid)
        sky.batch.gradient(art.sheet.atlas, v(0, 0.62), v(1, 1), look.skyMid, look.skyTop)
        let p: Float = 0.02
        farGlow.view(camera, aspect: aspect, parallax: v(p, p))
        let c = camera.centre
        let t = game.clock
        switch theme {
        case .forest:
            let sun = v(c.x * p + 3.5, c.y * p - 0.8)
            put(farGlow, sprite(art.glow, sun, v(22, 14), pivot: v(0.5, 0.5), colour: alpha(hex(0xff8a40), 0.4)))
            put(farGlow, sprite(art.glow, sun, v(6, 6), pivot: v(0.5, 0.5), colour: alpha(hex(0xffd090), 0.7)))
            put(farGlow, sprite(art.dot, sun, v(2.4, 2.4), pivot: v(0.5, 0.5), colour: alpha(hex(0xfff0d0), 0.95)))
        case .cave:
            for k in 0..<5 {
                let a = Float(k) * 1.3
                let q = v(c.x * p - 10 + Float(k) * 5, c.y * p + 2 * sin(a))
                put(farGlow, sprite(art.glow, q, v(9, 9), pivot: v(0.5, 0.5), colour: alpha(k % 2 == 0 ? hex(0x2a6a88) : hex(0x3a4a70), 0.16 + 0.05 * sin(t * 0.5 + a))))
            }
        case .stream:
            let sun = v(c.x * p + 5, c.y * p + 4.2)
            put(farGlow, sprite(art.glow, sun, v(16, 16), pivot: v(0.5, 0.5), colour: alpha(hex(0xfff0d0), 0.35)))
            put(farGlow, sprite(art.glow, sun, v(3.2, 3.2), pivot: v(0.5, 0.5), colour: alpha(white, 0.85)))
        case .ruin:
            let moon = v(c.x * p - 4, c.y * p + 3.6)
            put(farGlow, sprite(art.glow, moon, v(12, 12), pivot: v(0.5, 0.5), colour: alpha(hex(0x8aa0d0), 0.25)))
            put(farGlow, sprite(art.dot, moon, v(1.3, 1.3), pivot: v(0.5, 0.5), colour: alpha(hex(0xf0f0e6), 0.95)))
            put(farGlow, sprite(art.dot, v(moon.x + 0.18, moon.y + 0.12), v(0.3, 0.3), pivot: v(0.5, 0.5), colour: alpha(hex(0x9aa0a8), 0.25)))
        }
    }

    func drawStrips(_ aspect: Float, _ theme: Theme, _ camera: Camera2D) {
        let specs = stripSpecs[theme.rawValue]
        let frames = sceneries[theme.rawValue].strips
        let atlas = sceneries[theme.rawValue].sheet.atlas
        let look = looks[theme.rawValue]
        let count = specs.count - 1
        for (i, layer) in strips.enumerated() {
            guard i < count else { continue }
            fill(layer, atlas, frames[i], specs[i], camera, aspect, look)
        }
        fill(front, atlas, frames[count], specs[count], camera, aspect, look)
    }

    func fill(_ layer: CanvasLayer, _ atlas: Atlas, _ frame: Int32, _ spec: StripSpec, _ camera: Camera2D, _ aspect: Float, _ look: Look) {
        let p = spec.parallax
        layer.view(camera, aspect: aspect, parallax: v(p, p))
        let low = camera.viewLow(aspect, v(p, p)), high = camera.viewHigh(aspect, v(p, p))
        let c = camera.centre.y
        let y0 = c * p + spec.bottom - (c - 7.5) * 0.15
        if let base = spec.base { layer.batch.gradient(atlas, v(low.x - 1, low.y - 1), v(high.x + 1, y0 + 0.08), base, base) }
        var k = (low.x / spec.size.x).rounded(.down)
        while k * spec.size.x < high.x {
            layer.batch.add(atlas, sprite(frame, v(k * spec.size.x, y0), v(spec.size.x + 0.02, spec.size.y), pivot: v(0, 0)))
            k += 1
        }
        if spec.haze > 0 {
            let top = y0 + spec.size.y * 0.75
            layer.batch.gradient(atlas, v(low.x - 1, low.y - 1), v(high.x + 1, y0 + spec.size.y * 0.2), alpha(look.haze, spec.haze), alpha(look.haze, spec.haze * 0.8))
            layer.batch.gradient(atlas, v(low.x - 1, y0 + spec.size.y * 0.2), v(high.x + 1, top), alpha(look.haze, spec.haze * 0.8), alpha(look.haze, 0))
        }
    }

    func drawShafts(_ aspect: Float, _ theme: Theme, _ camera: Camera2D) {
        let p: Float = 0.7
        shafts.view(camera, aspect: aspect, parallax: v(p, p))
        let low = camera.viewLow(aspect, v(p, p)), high = camera.viewHigh(aspect, v(p, p))
        let t = game.clock
        let spacing: Float = theme == .cave ? 13 : 9
        var k = (low.x / spacing).rounded(.down) - 1
        while k * spacing < high.x + spacing {
            let h = mixHash(UInt32(bitPattern: Int32(k)), UInt32(17 + theme.rawValue))
            let x = k * spacing + Float(h % 400) / 100
            let breathe = 0.75 + 0.25 * sin(t * 0.35 + k * 1.9)
            switch theme {
            case .forest:
                put(shafts, sprite(art.beam, v(x, high.y + 1), v(2.6, 15), pivot: v(0.5, 1), rotation: 0.42, colour: alpha(hex(0xffb070), 0.13 * breathe)))
                shaftMotes(x, high.y + 1, 15, 0.42, 2.6, h, hex(0xffd8a0), 0.8 * breathe)
            case .cave where h % 3 == 0:
                put(shafts, sprite(art.beam, v(x, high.y + 0.5), v(1.6, 13), pivot: v(0.5, 1), rotation: 0.06, colour: alpha(hex(0xa8d4f0), 0.1 * breathe)))
                shaftMotes(x, high.y + 0.5, 13, 0.06, 1.6, h, hex(0xd8ecff), 0.6 * breathe)
            case .stream where h % 2 == 0:
                put(shafts, sprite(art.beam, v(x, high.y + 1), v(3.2, 15), pivot: v(0.5, 1), rotation: -0.3, colour: alpha(hex(0xfff6e0), 0.08 * breathe)))
                shaftMotes(x, high.y + 1, 15, -0.3, 3.2, h, hex(0xfff6e0), 0.6 * breathe)
            case .ruin where h % 3 == 1:
                put(shafts, sprite(art.beam, v(x, high.y + 1), v(2.4, 15), pivot: v(0.5, 1), rotation: 0.25, colour: alpha(hex(0x9ab0e0), 0.06 * breathe)))
                shaftMotes(x, high.y + 1, 15, 0.25, 2.4, h, hex(0xc8d4f0), 0.45 * breathe)
            default:
                break
            }
            k += 1
        }
    }

    func drawTerrain(_ theme: Theme, _ low: V2, _ high: V2, _ look: Look) {
        let scene = scenes[theme.rawValue]
        let t = game.clock
        for (at, frame, size) in game.backs where at.x > low.x - size.x && at.x < high.x + size.x {
            tile(back, theme, sprite(frame, at, size, pivot: v(0.5, 0), colour: lit(v(at.x, at.y + 1), scaled(look.ambient, 0.82))))
        }
        let c0 = max(0, Int(floor(low.x)) - 1), c1 = min(game.columns - 1, Int(ceil(high.x)) + 1)
        let r0 = max(0, Int(floor(low.y)) - 1), r1 = min(game.rows - 1, Int(ceil(high.y)) + 1)
        guard c0 <= c1, r0 <= r1 else { return }
        let darkening: [Float] = [1, 0.78, 0.6, 0.48, 0.4]
        for r in r0...r1 {
            for c in c0...c1 {
                let i = r * game.columns + c
                let x = Float(c), y = Float(r)
                let centre = v(x + 0.5, y + 0.5)
                switch game.cells[i] {
                case .solid:
                    let k = darkening[Int(game.depth[i])] * strata(x, y)
                    tile(ground, theme, sprite(game.tileFrames[i], v(x, y), v(1.002, 1.002), pivot: v(0, 0), colour: lit(centre, scaled(look.ambient, k))))
                case .oneWay:
                    tile(ground, theme, sprite(scene.plank, v(x, y + 0.5), v(1.002, 0.5), pivot: v(0, 0), colour: lit(centre, look.ambient)))
                case .hazard:
                    tile(ground, theme, sprite(scene.hazard[0], v(x, y), v(1.002, 1), pivot: v(0, 0), colour: lit(centre, look.ambient)))
                case .rapids:
                    let top = game.cell(c, r + 1) != .rapids
                    if top && !scene.hazardTop.isEmpty {
                        let f = scene.hazardTop[(Int(t * 8) + c) % scene.hazardTop.count]
                        tile(water, theme, sprite(f, v(x, y), v(1.002, 1), pivot: v(0, 0), colour: look.ambient))
                    } else {
                        tile(water, theme, sprite(scene.hazard[0], v(x, y), v(1.002, 1.002), pivot: v(0, 0), colour: look.ambient))
                    }
                case .exit:
                    if game.grid.at(Int32(c), Int32(r)) == .Solid {
                        tile(ground, theme, sprite(scene.gate, v(x, y), v(1, 1), pivot: v(0, 0), colour: lit(centre, look.ambient)))
                    }
                case .entrance:
                    if game.fight {
                        tile(ground, theme, sprite(scene.gate, v(x, y), v(1, 1), pivot: v(0, 0), colour: lit(centre, look.ambient)))
                    }
                default:
                    break
                }
            }
        }
        for (at, kind, flip, depth) in game.soil where at.x > low.x - 1.5 && at.x < high.x + 1.5 && at.y > low.y - 1.5 && at.y < high.y + 1.5 {
            let k = darkening[min(Int(depth), darkening.count - 1)] * strata(at.x, at.y)
            tile(ground, theme, sprite(scene.soil[kind], at, v(2, 1.4), pivot: v(0.5, 0.5), flip: flip, colour: scaled(look.ambient, k)))
        }
        for (at, left) in game.lips where at.x > low.x - 1 && at.x < high.x + 1 && at.y > low.y - 1 && at.y < high.y + 1 {
            tile(ground, theme, sprite(scene.lip, at, v(0.8, 1.0), pivot: v(left ? 0.625 : 0.375, 0.9), flip: left, colour: look.ambient))
        }
        for m in game.movers where m.box.high.x > low.x && m.box.low.x < high.x {
            let at = v(m.box.low.x, m.box.high.y - 0.6)
            tile(ground, theme, sprite(scene.mover, at, v(3, 0.6), pivot: v(0, 0), colour: lit(v(at.x + 1.5, at.y), look.ambient)))
        }
        for (k, item) in game.decor.enumerated() where item.0.x > low.x - 1 && item.0.x < high.x + 1 {
            let (at, frame, size, phase) = item
            let sway = theme == .cave || theme == .ruin && frame == scene.decor[0] ? 0 : sin(t * 1.4 + at.x * 0.7 + phase) * 0.05
            tile(ground, theme, sprite(frame, v(at.x, at.y - 0.04), v(size, size), pivot: v(0.5, 0), rotation: sway, flip: k % 2 == 1, colour: lit(at, look.ambient)))
        }
        tile(ground, theme, sprite(scene.goal, game.goal, scene.goalSize, pivot: v(0.5, 0), colour: lit(v(game.goal.x, game.goal.y + 2), look.ambient)))
        for (i, f) in game.falls.enumerated() where !f.fallen && f.body.position.x > low.x - 1 && f.body.position.x < high.x + 1 {
            let jitter = f.falling ? 0 : sin(t * 70 + Float(i)) * 0.03 * min(1, f.shake * 4)
            tile(ground, theme, sprite(scene.stalactite, v(f.body.position.x + jitter, f.body.position.y - 0.2), v(0.6, 1.2), pivot: v(0.5, 0),
                                       colour: lit(f.body.position, look.ambient)))
        }
        for b in game.blocks {
            tile(ground, theme, sprite(scene.block, b.body.position, v(1, 1), pivot: v(0.5, 0), colour: lit(add(b.body.position, v(0, 0.5)), look.ambient)))
        }
        for p in game.torches where p.x > low.x - 1 && p.x < high.x + 1 {
            tile(ground, theme, sprite(scene.bracket, v(p.x, p.y - 0.3), v(0.6, 1.0), pivot: v(0.5, 0), colour: lit(p, look.ambient)))
        }
        for (top, length) in game.waterfalls where abs(top.x - (low.x + high.x) / 2) < 20 {
            let scroll = (t * 2.6).truncatingRemainder(dividingBy: 1)
            let count = Int(ceil(length)) + 1
            for k in 0..<count {
                let y = top.y - Float(k) - 1 + 1 - scroll
                let bottom = max(y, top.y - length)
                let h = min(y + 1, top.y) - bottom
                guard h > 0.02 else { continue }
                tile(water, theme, sprite(scene.fall, v(top.x, bottom), v(1.3, h), pivot: v(0.5, 0), colour: alpha(look.ambient, 0.85)))
            }
        }
    }

    func drawProps(_ theme: Theme, _ low: V2, _ high: V2, _ look: Look) {
        let t = game.clock
        for s in game.springs where s.position.x > low.x - 1 && s.position.x < high.x + 1 {
            put(actors, sprite(art.mushroom[s.squeeze > 0.3 ? 1 : 0], s.position, v(1, 1), pivot: v(0.5, 0), colour: lit(s.position, look.actors)))
        }
        for c in game.crates where !c.broken {
            let x = Float(c.column), y = Float(c.row)
            guard x > low.x - 1 && x < high.x + 1 else { continue }
            let wobble = sin(t * 50) * 0.04 * c.shake
            put(actors, sprite(art.crate, v(x + 0.5, y), v(1, 1), pivot: v(0.5, 0), rotation: wobble, colour: lit(v(x + 0.5, y + 0.5), look.actors)))
        }
        for (p, on) in game.checkpoints where p.x > low.x - 2 && p.x < high.x + 2 {
            put(actors, sprite(art.post, p, v(1, 2.2), pivot: v(0.5, 0), colour: lit(add(p, v(0, 1)), look.actors)))
            let swing = sin(t * 2.2 + p.x) * 0.08
            put(actors, sprite(art.lantern[on ? 1 : 0], v(p.x + 0.3, p.y + 1.95), v(0.5, 0.7), pivot: v(0.5, 1), rotation: swing,
                               colour: on ? white : lit(p, look.actors)))
        }
        for (i, s) in game.seeds.enumerated() where !s.taken && s.position.x > low.x - 1 && s.position.x < high.x + 1 {
            let bob = sin(t * 2.4 + s.phase) * 0.06
            let spin = sin(t * 1.3 + Float(i)) * 0.25
            put(actors, sprite(art.seed, v(s.position.x, s.position.y + bob), v(0.55, 0.55), pivot: v(0.5, 0.5), rotation: spin, colour: lit(s.position, look.actors)))
        }
        for d in game.debris {
            let fade = min(1, d.life)
            let frame = d.frame
            put(actors, sprite(frame, add(d.body.position, v(0, d.body.half.y)), v(d.size, d.rock ? d.size : d.size * 0.36), pivot: v(0.5, 0.5), rotation: d.angle,
                               colour: alpha(lit(d.body.position, look.actors), fade)))
        }
    }

    func drawActors(_ theme: Theme, _ low: V2, _ high: V2, _ look: Look) {
        let t = game.clock
        for e in game.enemies where e.body.position.x > low.x - 2 && e.body.position.x < high.x + 2 {
            guard e.gone < 2 else { continue }
            guard let frames = art.creatures[e.species] else { continue }
            let size = mul(frames.size, 0.85)
            let colour = lit(add(e.body.position, v(0, 0.4)), look.actors)
            if !e.alive {
                put(actors, sprite(frames.down, add(e.body.position, v(0, size.y * 0.5)), size, pivot: v(0.5, 0.5), rotation: e.roll, flip: e.dir < 0,
                                   colour: alpha(colour, max(0, 1 - e.gone))))
                continue
            }
            switch e.kind {
            case .flyer:
                let f = frames.moves[Int(t * 12 + e.phase * 3) % frames.moves.count]
                put(actors, sprite(f, add(e.body.position, v(0, e.body.half.y)), size, pivot: v(0.5, 0.5), rotation: clamp(e.body.velocity.y * 0.04, -0.4, 0.4),
                                   flip: e.dir < 0, colour: colour))
            case .walker:
                shadow(e.body.position, size.x * 0.8, 0.5)
                let f = frames.moves[Int(e.stride / 0.14) % frames.moves.count]
                put(actors, sprite(f, v(e.body.position.x, e.body.position.y - 0.02), size, pivot: v(0.5, 0), flip: e.dir < 0, colour: colour))
            case .hopper:
                shadow(e.body.position, size.x * 0.8, 0.5)
                let pose = !e.grounded ? 2 : (e.squash > 0.1 || e.timer < 0.25 ? 1 : 0)
                let f = frames.moves[min(pose, frames.moves.count - 1)]
                let k = 1 + e.squash * 0.25
                put(actors, sprite(f, v(e.body.position.x, e.body.position.y - 0.02), v(size.x * k, size.y / k), pivot: v(0.5, 0), flip: e.dir < 0, colour: colour))
            }
        }
        if let b = game.boss, b.state != .gone, b.body.position.x > low.x - 3, b.body.position.x < high.x + 3 {
            let size = mul(v(3.0, 1.8), 0.85)
            shadow(b.body.position, 2.4, 0.6)
            var frame = art.boar.walk[Int(b.stride / 0.3) % art.boar.walk.count]
            switch b.state {
            case .charging, .fleeing: frame = art.boar.charge[Int(b.stride / 0.4) % art.boar.charge.count]
            case .pawing: frame = art.boar.paw[Int(t * 6) % art.boar.paw.count]
            case .dazed, .hurt: frame = art.boar.dazed
            case .waiting: frame = art.boar.walk[0]
            default: break
            }
            var colour = lit(add(b.body.position, v(0, 0.8)), look.actors)
            if b.flash > 0 && Int(b.flash * 20) % 2 == 0 { colour = blend(colour, hex(0xffd0c0), 0.6) }
            let jolt: Float = b.state == .hurt ? sin(t * 60) * 0.06 : 0
            put(actors, sprite(frame, v(b.body.position.x + jolt, b.body.position.y - 0.03), size, pivot: v(0.5, 0), flip: b.dir < 0, colour: colour))
            if b.state == .dazed {
                for k in 0..<3 {
                    let a = t * 4 + Float(k) * 2.09
                    put(glow, sprite(art.spark, v(b.body.position.x + b.dir * 0.8 + cos(a) * 0.5, b.body.position.y + 1.7 + sin(a) * 0.15), v(0.35, 0.35),
                                     pivot: v(0.5, 0.5), rotation: a, colour: alpha(hex(0xfff0b0), 0.8)))
                }
            }
        }
        drawHero(theme, look)
    }

    func foxFrame() -> Int32 {
        let h = game.hero
        let fox = art.fox
        if game.phase == .title || game.phase == .ending { return fox.sit }
        if game.phase == .dying { return fox.hurt }
        if game.phase == .cleared { return fox.sit }
        if h.grounded {
            let speed = abs(h.body.velocity.x)
            if game.landed > 0 && speed < 3 {
                let k = Int((1 - game.landed / 0.3) * Float(fox.land.count))
                return fox.land[min(max(k, 0), fox.land.count - 1)]
            }
            if speed < 0.4 { return fox.idle[Int(game.clock * 5) % fox.idle.count] }
            let phase = game.stepPhase - floor(game.stepPhase)
            if speed > 7.2 { return fox.run[min(fox.run.count - 1, Int(phase * Float(fox.run.count)))] }
            return fox.trot[min(fox.trot.count - 1, Int(phase * Float(fox.trot.count)))]
        }
        let vy = h.body.velocity.y
        if h.airTime < 0.05 && vy > 3 { return fox.rise[0] }
        if vy > 9 { return fox.rise[1] }
        if vy > 5 { return fox.rise[2] }
        if vy > 2 { return fox.rise[3] }
        if vy > -2 { return fox.apex }
        if vy > -7 { return fox.fall[0] }
        if vy > -14 { return fox.fall[1] }
        return fox.fall[2]
    }

    func drawHero(_ theme: Theme, _ look: Look) {
        let h = game.hero
        let p = h.body.position
        if game.phase != .dying { shadow(p, 1.2, 0.55) }
        let blink = game.invulnerable > 0 && game.phase == .playing && Int(game.invulnerable * 14) % 2 == 0
        let base = lit(add(p, v(0, 0.5)), look.actors)
        let colour = blink ? alpha(base, 0.35) : base
        let scale: Float = 0.82
        let size = v(foxWidth * scale * game.squash.x, foxHeight * scale * game.squash.y)
        let rotation = game.phase == .dying ? game.timer * 5 : (h.grounded ? 0 : (h.facingRight ? game.tilt : -game.tilt))
        let frame = foxFrame()
        let at = v(p.x - (h.facingRight ? 0.12 : -0.12), p.y - 0.03)
        put(actors, sprite(frame, at, size, pivot: v(0.5, 0), rotation: rotation, flip: !h.facingRight, colour: colour))
        var warmth: Float = 0
        for lamp in lamps where lamp.colour.r > lamp.colour.b {
            let d = len(sub(lamp.position, add(p, v(0, 0.5))))
            warmth += max(0, 1 - d / lamp.radius) * lamp.strength
        }
        if warmth > 0.05 && !blink {
            put(glow, sprite(frame, at, size, pivot: v(0.5, 0), rotation: rotation, flip: !h.facingRight, colour: alpha(look.rim, min(0.2, warmth * 0.15))))
        }
        if game.wading {
            put(water, sprite(scenes[theme.rawValue].hazardTop.first ?? art.dot, v(p.x - 0.8, floor(p.y) + 0.0), v(1.6, 0.6), pivot: v(0, 0), colour: alpha(white, 0.5)))
        }
    }

    func drawLights(_ theme: Theme, _ low: V2, _ high: V2, _ look: Look) {
        let t = game.clock
        for (i, p) in game.torches.enumerated() where p.x > low.x - 8 && p.x < high.x + 8 {
            let f = flicker(i, t)
            let flame = art.flames[(Int(t * 15) + i * 3) % art.flames.count]
            let base = v(p.x, p.y + 0.42)
            put(glow, sprite(art.glow, v(base.x, base.y + 0.3), v(9 * f, 9 * f), pivot: v(0.5, 0.5), colour: alpha(look.rim, 0.12 * f)))
            put(glow, sprite(art.glow, v(base.x, base.y + 0.3), v(2.2 * f, 2.6 * f), pivot: v(0.5, 0.5), colour: alpha(hex(0xffc070), 0.55 * f)))
            put(glow, sprite(flame, base, v(0.5 * f, 0.95 * f), pivot: v(0.5, 0.05), rotation: sin(t * 3 + Float(i)) * 0.08, colour: alpha(white, 0.95)))
            put(glow, sprite(flame, base, v(0.3, 0.55 * f), pivot: v(0.5, 0.05), colour: alpha(hex(0xfff0d0), 0.8)))
        }
        for (p, on) in game.checkpoints where on && p.x > low.x - 4 && p.x < high.x + 4 {
            let f = flicker(Int(p.x), t)
            let at = v(p.x + 0.3, p.y + 1.55)
            put(glow, sprite(art.glow, at, v(4.5 * f, 4.5 * f), pivot: v(0.5, 0.5), colour: alpha(hex(0xffa850), 0.3 * f)))
            put(glow, sprite(art.glow, at, v(0.9, 0.9), pivot: v(0.5, 0.5), colour: alpha(hex(0xffe0a0), 0.7 * f)))
        }
        for (i, s) in game.seeds.enumerated() where !s.taken && s.position.x > low.x - 1 && s.position.x < high.x + 1 {
            let pulse = 0.7 + 0.3 * sin(t * 3 + Float(i))
            put(glow, sprite(art.glow, s.position, v(1.3, 1.3), pivot: v(0.5, 0.5), colour: alpha(hex(0xffb850), 0.22 * pulse)))
        }
        if theme == .cave {
            let crystal = scenes[1].decor[0]
            for (k, item) in game.decor.enumerated() where item.1 == crystal && item.0.x > low.x - 3 && item.0.x < high.x + 3 {
                let at = v(item.0.x, item.0.y + 0.45)
                let pulse = 0.7 + 0.3 * sin(t * 0.9 + Float(k) * 1.3)
                put(glow, sprite(art.glow, at, v(3.4, 3.4), pivot: v(0.5, 0.5), colour: alpha(hex(0x4a9ad0), 0.3 * pulse)))
                let glint = max(0, sin(t * 1.7 + Float(k) * 2.3) - 0.94) * 16
                if glint > 0 {
                    put(glow, sprite(art.spark, v(at.x + 0.12, at.y + 0.2), v(0.5 * glint, 0.5 * glint), pivot: v(0.5, 0.5), rotation: t, colour: alpha(white, glint)))
                }
            }
        }
        for (k, f) in game.flies.enumerated() {
            let p = flyPosition(f, t)
            guard p.x > low.x - 1 && p.x < high.x + 1 && p.y > low.y && p.y < high.y else { continue }
            let blinkOn = max(0, sin(t * (0.8 + f.speed) + Float(k) * 1.7))
            let colour: Rgba = theme == .forest ? hex(0xd8ff80) : (theme == .cave ? hex(0x7ad0ff) : hex(0xffd890))
            put(glow, sprite(art.glow, p, v(f.size * 1.6, f.size * 1.6), pivot: v(0.5, 0.5), colour: alpha(colour, 0.35 * blinkOn)))
            put(glow, sprite(art.dot, p, v(0.08, 0.08), pivot: v(0.5, 0.5), colour: alpha(colour, 0.9 * blinkOn)))
        }
        let open = game.boss.map { $0.state == .fleeing || $0.state == .gone } ?? true
        let goalGlow = open ? 0.35 + 0.1 * sin(t * 1.7) : 0.08
        put(glow, sprite(art.glow, v(game.goal.x, game.goal.y + 1.8), v(4.4, 5), pivot: v(0.5, 0.5), colour: alpha(look.glow, goalGlow)))
        for d in game.drips where d.wait <= 0 && d.x > low.x && d.x < high.x {
            put(glow, sprite(art.drop, v(d.x, d.y), v(0.08, 0.16), pivot: v(0.5, 0.5), colour: alpha(hex(0xd8f0ff), 0.8)))
        }
    }

    func drawWater(_ theme: Theme, _ low: V2, _ high: V2, _ look: Look) {
        guard theme == .stream else { return }
        let scene = scenes[2]
        let t = game.clock
        let c0 = max(0, Int(floor(low.x)) - 1), c1 = min(game.columns - 1, Int(ceil(high.x)) + 1)
        guard c0 <= c1 else { return }
        for c in c0...c1 {
            for r in 0..<game.rows where game.cells[r * game.columns + c] == .shallow {
                let x = Float(c), y = Float(r)
                let top = game.cell(c, r + 1) != .shallow
                water.batch.gradient(themeAtlas, v(x, y), v(x + 1.002, y + (top ? 0.62 : 1.002)), alpha(hex(0x2a4a52), 0.7), alpha(hex(0x5a8a96), 0.45))
                if top {
                    let f = scene.hazardTop[(Int(t * 7) + c * 3) % scene.hazardTop.count]
                    tile(water, theme, sprite(f, v(x, y - 0.3), v(1.002, 1), pivot: v(0, 0), colour: alpha(look.ambient, 0.55)))
                }
            }
        }
    }

    func drawEnding(_ aspect: Float) {
        let t = game.timer
        let theme = Theme.forest
        let look = looks[0]
        let camera = endCamera
        lamps = []
        light(theme, camera, aspect, level: false)
        use(theme)
        let set = library.set(for: .forest) ?? library.sets[0]
        for layer in strips { layer.texture = set.scenery.colour }
        front.texture = set.scenery.colour
        back.texture = set.theme.colour
        ground.texture = set.theme.colour
        water.texture = set.theme.colour
        for layer in [back, ground, actors, dust, glow, water] { layer.view(camera, aspect: aspect) }
        let dawn = smooth(t / 8)
        sky.screen(width: 1, height: 1)
        sky.batch.gradient(art.sheet.atlas, v(0, 0), v(1, 0.35), blend(hex(0x8a5a6a), hex(0xffd0a0), dawn), blend(hex(0x4a3a5a), hex(0xf0a880), dawn))
        sky.batch.gradient(art.sheet.atlas, v(0, 0.35), v(1, 1), blend(hex(0x4a3a5a), hex(0xf0a880), dawn), blend(hex(0x101830), hex(0x5a78a8), dawn))
        farGlow.view(camera, aspect: aspect, parallax: v(0.02, 0.02))
        let sun = v(camera.centre.x * 0.02 + 2, camera.centre.y * 0.02 - 3.6 + 2.2 * dawn)
        put(farGlow, sprite(art.glow, sun, v(26, 16), pivot: v(0.5, 0.5), colour: alpha(hex(0xffa860), 0.45 * dawn)))
        put(farGlow, sprite(art.glow, sun, v(6, 6), pivot: v(0.5, 0.5), colour: alpha(hex(0xffe0b0), 0.8 * dawn)))
        put(farGlow, sprite(art.dot, sun, v(2.2, 2.2), pivot: v(0.5, 0.5), colour: alpha(hex(0xfff6e0), dawn)))
        let tint = blend(hex(0x6a6a8a), white, dawn)
        let specs = stripSpecs[0]
        let atlas = sceneries[0].sheet.atlas
        for (i, layer) in strips.enumerated() where i < specs.count - 1 {
            fill(layer, atlas, sceneries[0].strips[i], specs[i], camera, aspect, look)
        }
        let low = camera.viewLow(aspect, v(1, 1)), high = camera.viewHigh(aspect, v(1, 1))
        let scene = scenes[0]
        var c = Int(floor(low.x)) - 1
        while Float(c) < high.x + 1 {
            for r in 0..<4 {
                let frame = scene.tiles[Int(mixHash(UInt32(bitPattern: Int32(c + 100)), UInt32(r)) & 1)][r == 3 ? 1 : 0]
                tile(ground, theme, sprite(frame, v(Float(c), Float(r)), v(1.002, 1.002), pivot: v(0, 0), colour: tinted(scaled(white, r == 3 ? 1 : 0.7 - Float(3 - r) * 0.1), tint)))
            }
            if mixHash(UInt32(bitPattern: Int32(c + 300)), 5) % 3 == 0 {
                tile(ground, theme, sprite(scene.decor[Int(mixHash(UInt32(bitPattern: Int32(c)), 9) % 4)], v(Float(c) + 0.5, 4), v(1, 1), pivot: v(0.5, 0),
                                           rotation: sin(game.clock * 1.2 + Float(c)) * 0.05, colour: tint))
            }
            c += 1
        }
        tile(back, theme, sprite(scene.backs[0], v(19.5, 4), scene.backSize[0], pivot: v(0.5, 0), colour: tinted(scaled(white, 0.85), tint)))
        tile(back, theme, sprite(scene.backs[1], v(29, 4), scene.backSize[1], pivot: v(0.5, 0), colour: tinted(scaled(white, 0.8), tint)))
        tile(ground, theme, sprite(scene.goal, v(26.5, 4), scene.goalSize, pivot: v(0.5, 0), colour: tint))
        let walk = min(1, t / 3.5)
        let foxAt = v(lerp(18.5, 24.6, walk), 4)
        put(actors, sprite(art.shadow, v(foxAt.x, 3.9), v(1.2, 0.4), pivot: v(0.5, 0), colour: alpha(white, 0.5)))
        if walk < 1 {
            let phase = (t * 2.2).truncatingRemainder(dividingBy: 1)
            let f = art.fox.trot[min(art.fox.trot.count - 1, Int(phase * Float(art.fox.trot.count)))]
            put(actors, sprite(f, foxAt, v(foxWidth * 0.82, foxHeight * 0.82), pivot: v(0.5, 0), colour: tint))
        } else {
            put(actors, sprite(art.fox.sit, foxAt, v(foxWidth * 0.82, foxHeight * 0.82), pivot: v(0.5, 0), colour: tint))
        }
        fill(front, atlas, sceneries[0].strips[specs.count - 1], specs[specs.count - 1], camera, aspect, look)
        _ = game.dust.draw(&dust.batch, art.sheet.atlas)
        _ = game.lights.draw(&glow.batch, art.sheet.atlas)
    }

    func button(_ b: Button, hover: Bool) {
        put(hud, sprite(art.button[hover ? 1 : 0], b.centre, b.size, pivot: v(0.5, 0.5)))
        text(hud, b.label, v(b.centre.x, b.centre.y - 0.17), 0.36, hover ? hex(0xfff0c8) : hex(0xe8d8c0), centred: true, shadow: false)
    }

    func dim(_ a: Float) {
        guard a > 0.001 else { return }
        shade.batch.gradient(art.sheet.atlas, v(0, 0), v(width, 9), alpha(black, min(1, a)), alpha(black, min(1, a)))
    }

    func drawOverlay(_ aspect: Float) {
        let w = width
        let atlas = art.sheet.atlas
        let phase = game.phase
        let worldShown = phase != .map && phase != .credits
        if worldShown {
            shade.batch.gradient(atlas, v(0, 0), v(w, 1.6), alpha(black, 0.42), alpha(black, 0))
            shade.batch.gradient(atlas, v(0, 7.4), v(w, 9), alpha(black, 0), alpha(black, 0.36))
            if game.theme == .cave && phase != .ending { shade.batch.gradient(atlas, v(0, 6), v(w, 9), alpha(black, 0), alpha(black, 0.3)) }
            if game.theme == .ruin && phase != .ending { dim(0.1) }
        }
        let buttons = game.buttons(w)
        switch phase {
        case .title:
            shade.batch.gradient(atlas, v(0, 4), v(w, 9), alpha(black, 0), alpha(black, 0.35))
            put(hud, sprite(art.logo, v(w / 2, 5.5), v(4.6 * 1.45, 1.3 * 1.45), pivot: v(0.5, 0)))
            text(hud, "A FOX'S LONG WAY HOME", v(w / 2, 5.0), 0.34, hex(0xf0dcc0), centred: true)
            for (i, b) in buttons.enumerated() { button(b, hover: i == game.menu) }
            text(hud, "ARROWS OR A/D MOVE   SPACE JUMP   SHIFT RUN   ESC PAUSE", v(w / 2, 0.35), 0.24, alpha(white, 0.7), centred: true)
        case .map:
            drawMap(w)
            for (i, b) in buttons.enumerated() { button(b, hover: i == game.menu) }
        case .paused:
            drawHud(w)
            dim(0.55)
            text(hud, "PAUSED", v(w / 2, 6.6), 0.7, hex(0xfff0c8), centred: true)
            for (i, b) in buttons.enumerated() { button(b, hover: i == game.menu) }
        case .over:
            drawHud(w)
            dim(min(0.7, game.timer))
            text(hud, "GAME OVER", v(w / 2, 5.2), 0.8, hex(0xffd8b0), centred: true)
            text(hud, "SCORE " + digits(game.score, 6), v(w / 2, 4.5), 0.36, alpha(white, 0.85), centred: true)
            for (i, b) in buttons.enumerated() { button(b, hover: i == game.menu) }
        case .ending:
            let t = game.timer
            dim(max(0, 1 - t / 1.5))
            let a = clamp((t - 3.6) / 1.2, 0, 1)
            text(hud, "HOME AT LAST", v(w / 2, 6.6), 0.8, alpha(hex(0xfff0d0), a), centred: true)
            text(hud, "SORREL IS BACK IN THE DEN UNDER THE BEECHES", v(w / 2, 5.9), 0.3, alpha(hex(0xf0e0c8), a), centred: true)
            text(hud, "SCORE " + digits(game.score, 6) + "   SEEDS " + String(game.collected), v(w / 2, 5.35), 0.3, alpha(white, a * 0.9), centred: true)
            if t > 5 { text(hud, "PRESS RETURN OR CLICK", v(w / 2, 0.4), 0.24, alpha(white, 0.5 + 0.3 * sin(t * 3)), centred: true) }
            if t > 10 { dim((t - 10) / 1) }
        case .credits:
            drawCredits(w)
            for (i, b) in buttons.enumerated() { button(b, hover: i == game.menu) }
        default:
            drawHud(w)
        }
        if phase == .playing || phase == .dying || phase == .cleared {
            if game.clock < 0.6 { dim(1 - game.clock / 0.6) }
            if phase == .dying { dim(max(0, game.timer - 0.7) / 0.5) }
            if phase == .cleared && game.timer > 2.4 { dim((game.timer - 2.4) / 0.6) }
        }
        if phase == .map && game.timer < 0.5 { dim(1 - game.timer / 0.5) }
    }

    func drawHud(_ w: Float) {
        put(hud, sprite(art.seed, v(0.5, 8.38), v(0.55, 0.55), pivot: v(0.5, 0.5)))
        text(hud, "x" + digits(game.collected, 3), v(0.85, 8.14), 0.46)
        put(hud, sprite(art.fox.head, v(3.5, 8.05), v(0.8, 0.62), pivot: v(0.5, 0)))
        text(hud, "x" + String(max(game.lives, 0)), v(3.95, 8.14), 0.46)
        text(hud, digits(game.score, 6), v(w - 0.3 - 6 * 0.46 * 0.62, 8.14), 0.46)
        text(hud, levels[game.level].name, v(w / 2, 8.22), 0.32, alpha(white, 0.75), centred: true)
        if game.fight, let b = game.boss, b.state != .gone {
            let left = w / 2 - 2.2
            text(hud, "OLD TUSK", v(w / 2, 7.4), 0.3, hex(0xffd0a0), centred: true)
            for k in 0..<3 {
                let alive = k >= b.hits
                let x0 = left + Float(k) * 1.5
                shade.batch.gradient(art.sheet.atlas, v(x0, 7.08), v(x0 + 1.35, 7.28), alpha(black, 0.6), alpha(black, 0.6))
                if alive { shade.batch.gradient(art.sheet.atlas, v(x0 + 0.04, 7.11), v(x0 + 1.31, 7.25), hex(0x8a2a1a), hex(0xd8603a)) }
            }
        }
        if game.bannerTime > 0 {
            let a = min(1, game.bannerTime * 2)
            shade.batch.gradient(art.sheet.atlas, v(0, 4.0), v(w, 4.6), alpha(black, 0), alpha(black, 0.45 * a))
            shade.batch.gradient(art.sheet.atlas, v(0, 4.6), v(w, 5.3), alpha(black, 0.45 * a), alpha(black, 0))
            text(hud, game.banner, v(w / 2, 4.45), 0.62, alpha(hex(0xfff0c0), a), centred: true)
            if game.banner == levels[game.level].name {
                text(hud, levels[game.level].place, v(w / 2, 4.0), 0.28, alpha(hex(0xf0e0c8), a * 0.9), centred: true)
            }
        }
    }

    func drawMap(_ w: Float) {
        let scale: Float = 7.4 / 9
        let left = w / 2 - 8 * scale
        shade.batch.gradient(art.sheet.atlas, v(0, 0), v(w, 9), hex(0x1a120c), hex(0x2a1e14))
        map.batch.add(mapArt.sheet.atlas, sprite(mapArt.picture, v(left, 1.45), v(16 * scale, 9 * scale), pivot: v(0, 0)))
        text(hud, "THE TRAIL HOME", v(w / 2, 8.5), 0.4, hex(0xf0dcb8), centred: true)
        let reach = Float(max(game.unlocked - 1, 0)) / 4
        var s: Float = 0
        while s <= 1 {
            let p = game.mapPoint(trail(s), w)
            let on = s <= reach + 0.001
            put(hud, sprite(art.dot, p, v(0.09, 0.09), pivot: v(0.5, 0.5), colour: on ? alpha(hex(0x3a1e0c), 0.9) : alpha(hex(0x3a2a1c), 0.35)))
            s += 0.008
        }
        for k in 0..<mapNodes.count {
            let p = game.mapPoint(mapNodes[k], w)
            let open = k < game.unlocked && k < levels.count
            let done = game.cleared.contains(k)
            let colour = done ? hex(0xffd070) : (open ? white : alpha(hex(0x8a8070), 0.8))
            let size: Float = k == game.selected ? 0.62 : 0.48
            put(hud, sprite(art.marker, p, v(size, size), pivot: v(0.5, 0.5), colour: colour))
            if k < levels.count { text(hud, String(k + 1), v(p.x, p.y - 0.12), 0.24, alpha(black, 0.85), centred: true, shadow: false) }
        }
        let a = Float(game.travelFrom) / 4, b = Float(game.selected) / 4
        let u = smooth(game.travel)
        let at = game.mapPoint(trail(lerp(a, b, u)), w)
        let ahead = game.mapPoint(trail(lerp(a, b, min(1, u + 0.02))), w)
        let moving = game.travel < 1
        let frame = moving ? art.fox.trot[Int(game.clock * 10) % art.fox.trot.count] : art.fox.sit
        put(hud, sprite(art.shadow, v(at.x, at.y - 0.05), v(0.7, 0.22), pivot: v(0.5, 0), colour: alpha(white, 0.6)))
        put(hud, sprite(frame, v(at.x, at.y), v(foxWidth * 0.42, foxHeight * 0.42), pivot: v(0.5, 0), flip: moving ? ahead.x < at.x : b < a))
        let info = levels[min(game.selected, levels.count - 1)]
        shade.batch.gradient(art.sheet.atlas, v(0, 1.2), v(w, 1.45), alpha(black, 0), alpha(black, 0.3))
        text(hud, String(game.selected + 1) + "  " + info.name, v(w / 2, 7.75 - 0.05), 0.42, hex(0xfff0d0), centred: true)
        text(hud, info.place, v(w / 2, 7.3), 0.26, hex(0xe8d8c0), centred: true)
        text(hud, "SEEDS " + digits(game.collected, 3) + "   LIVES " + String(max(game.lives, 0)) + "   SCORE " + digits(game.score, 6), v(w / 2, 0.15), 0.22,
             alpha(white, 0.7), centred: true)
    }

    func drawCredits(_ w: Float) {
        let t = game.timer
        shade.batch.gradient(art.sheet.atlas, v(0, 0), v(w, 9), hex(0x080608), hex(0x1a1410))
        let rise = t * 0.95
        for (i, line) in creditLines.enumerated() {
            let y = rise - 1 - Float(i) * 0.72
            guard y > -1, y < 9.5 else { continue }
            let edge = min(1, min(y + 0.6, 8.6 - y) / 1.2)
            let big = i == 0 || line == "THANK YOU FOR PLAYING"
            let heading = i > 0 && i + 1 < creditLines.count && creditLines[i - 1].isEmpty && !creditLines[i + 1].isEmpty && !big
            let colour = big ? hex(0xffd890) : (heading ? hex(0xf0c890) : hex(0xe8e0d4))
            text(hud, line, v(w / 2, y), big ? 0.62 : 0.32, alpha(colour, max(0, edge)), centred: true)
        }
        put(hud, sprite(art.fox.sit, v(w - 1.6, 1.4), v(foxWidth * 0.6, foxHeight * 0.6), pivot: v(0.5, 0)))
    }
}
