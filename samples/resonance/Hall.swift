import Foundation
import NumenEffects
import NumenEffectsCore
import NumenHost
import NumenRender
import ResonanceCore

func v2(_ x: Float, _ y: Float) -> numen.Vec2 { numen.Vec2(x: x, y: y) }
func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }
func v4(_ x: Float, _ y: Float, _ z: Float, _ w: Float) -> numen.Vec4 { numen.Vec4(x: x, y: y, z: z, w: w) }
func polar(_ radius: Float, _ height: Float, _ angle: Float) -> numen.Vec3 { v3(radius * sin(angle), height, -radius * cos(angle)) }
func turned(_ axis: numen.Vec3, _ angle: Float) -> numen.Quat { numen.Quat.axisAngle(axis, angle) }
func simd(_ v: numen.Vec3) -> SIMD3<Float> { SIMD3(v.x, v.y, v.z) }

func placed(_ position: numen.Vec3, _ rotation: numen.Quat = numen.Quat(), scale: Float = 1) -> Transform {
    var t = Transform()
    t.position = position
    t.rotation = rotation
    t.scale = v3(scale, scale, scale)
    return t
}

extension numen.Vec3 {
    func mixed(_ o: numen.Vec3, _ k: Float) -> numen.Vec3 { v3(x + (o.x - x) * k, y + (o.y - y) * k, z + (o.z - z) * k) }
}

func flicker(_ time: Double, _ seed: Float) -> Float {
    let t = Float(time)
    return 1 + 0.11 * sin(t * 9.1 + seed * 5.3) + 0.08 * sin(t * 14.7 + seed * 9.7) + 0.06 * sin(t * 23.9 + seed * 2.1)
}

final class Finishes {
    let stone, wet, wall, vault, marble, bronze, gilt, iron, lacquer, oak, hide, robe, coal: (SurfaceTextures, Material)

    static func make(_ kind: SurfaceKind, _ seed: UInt32, size: Int32 = 1024, wear: Float? = nil, tint: (Float, Float, Float), roughness: Float = 1,
                     metalness: Float = 1, coat: Float = 0, bumps: Float = 1, colours: (numen.Vec3, numen.Vec3)? = nil) -> (SurfaceTextures, Material) {
        var recipe = numen.render.surfaceRecipe(kind, seed)
        recipe.size = size
        if let wear { recipe.wear = wear }
        if let colours {
            recipe.base = colours.0
            recipe.second = colours.1
        }
        var material = Material()
        material.surface.tint = v3(tint.0 * 2, tint.1 * 2, tint.2 * 2)
        material.surface.roughness = roughness
        material.surface.metalness = metalness
        material.surface.clearCoat = coat
        material.surface.normalScale = bumps
        return (SurfaceTextures.computed(recipe), material)
    }

    init() {
        stone = Self.make(.Concrete, 11, wear: 0.7, tint: (0.62, 0.58, 0.52), roughness: 0.55)
        wet = Self.make(.Concrete, 23, wear: 0.7, tint: (0.34, 0.32, 0.3), roughness: 0.26, bumps: 0.7)
        wall = Self.make(.Bricks, 12, wear: 0.9, tint: (1, 1, 1), roughness: 0.95, bumps: 1.3, colours: (v3(0.4, 0.35, 0.29), v3(0.2, 0.175, 0.15)))
        vault = Self.make(.Concrete, 13, wear: 0.8, tint: (0.78, 0.72, 0.64), roughness: 0.9)
        marble = Self.make(.Marble, 14, tint: (0.72, 0.66, 0.58), roughness: 2.2)
        bronze = Self.make(.Metal, 15, wear: 0.7, tint: (1.15, 0.72, 0.36), roughness: 1.1)
        gilt = Self.make(.Plaster, 22, size: 512, tint: (1.1, 0.7, 0.3), roughness: 0.6)
        iron = Self.make(.Rust, 16, wear: 0.6, tint: (0.45, 0.42, 0.4), roughness: 1.3)
        lacquer = Self.make(.Planks, 17, tint: (0.62, 0.12, 0.07), roughness: 0.8, coat: 0.7, bumps: 0.6)
        oak = Self.make(.Planks, 18, wear: 0.6, tint: (0.36, 0.28, 0.22), roughness: 1)
        hide = Self.make(.Plaster, 19, tint: (0.86, 0.72, 0.53), roughness: 0.6, bumps: 0.5)
        robe = Self.make(.Fleece, 20, size: 512, tint: (1, 1, 1), roughness: 1, colours: (v3(0.62, 0.52, 0.42), v3(0.74, 0.64, 0.52)))
        coal = Self.make(.Rock, 21, size: 512, tint: (0.09, 0.08, 0.075), roughness: 1)
    }
}

final class Hall {
    let scene = Scene()
    private let flames = Flames()
    private var skins: [Mesh] = []
    private var bodies: [Mesh] = []
    private var studs: [Mesh] = []
    private var mallets: [Mesh] = []
    private var bellMeshes: [Mesh] = []
    private var bellChains: [Mesh] = []
    private var censerMeshes: [Mesh] = []
    private var censerChains: [Mesh] = []
    private var censerCoals: [Mesh] = []
    private var bowlCoals: [Mesh] = []
    private var mirrored: [Mesh] = []
    private var falling: [Mesh] = []
    private let air: Particles
    private let rain = Rain()
    private let sparks: ParticleSystems
    private let spray: ParticleSystems
    private var lastGlow = [Float](repeating: 0, count: 8)
    private var trough = [Float](repeating: 0, count: 64)
    private var crown = [Float](repeating: 0, count: 64)
    private var bowls = [Float](repeating: 0, count: 8)
    private var strikes = 0
    private var struck = SIMD2<Float>(0, 0)
    private(set) var bursts = 0

    private static let drumCount = Int(resonance.drums())
    private static let bellCount = Int(resonance.bells())
    private static let bowlCount = Int(resonance.bowls())
    private static let tongueCount = Int(resonance.tongues())
    private static let crownLights = 8
    private static let bellScale: [Float] = [1.75, 1.5, 1.32, 1.18, 1.05]

    private static func tongue(_ k: Int) -> Float { Float(k) / Float(tongueCount) * 2 * .pi }
    private static func facing(_ p: numen.Vec3) -> numen.Quat { turned(v3(0, 1, 0), -atan2(p.x, -p.z)) }

    init() {
        air = Particles(Self.weather())
        sparks = ParticleSystems((0..<2).map { Self.trail(UInt32($0)) }, name: "resonance-trails")
        spray = ParticleSystems((0..<Self.drumCount).map { Self.splashing($0) }, name: "resonance-spray")
        atmosphere()
        let finishes = Finishes()
        building(finishes)
        drums(finishes)
        metalwork(finishes)
        water()
        reflections()
        scene.features.append(air)
        scene.features.append(sparks)
        scene.features.append(spray)
        scene.features.append(flames)
        rain.count = 28000
        rain.radius = 6.6
        rain.top = 38
        rain.rim = 0.1
        rain.steps = [(3.05, 0.8), (3.8, 0.49), (4.6, 0.19)]
        scene.features.append(rain)
        scene.camera.verticalFov = 1.12
        scene.camera.nearPlane = 0.2
        scene.camera.farPlane = 400
    }

    private func atmosphere() {
        scene.environment.sun = Sun(azimuth: 0.6, elevation: -0.35)
        scene.environment.atmosphere.brightness = 1
        scene.environment.clouds.coverage = 0.8
        scene.environment.fog.density = 0.004
        scene.environment.fog.falloff = 0.03
        scene.environment.shadows.enabled = false
        scene.environment.tone.exposure = 1
        scene.environment.tone.ambient = 6
        scene.space.bloom.enabled = true
        scene.space.bloom.threshold = 1.6
        scene.space.bloom.strength = 0.09
        scene.rendering.localShadows.normalOffset = 2
    }

    @discardableResult
    private func add(_ data: MeshData, _ finish: (SurfaceTextures, Material), _ transform: Transform = Transform(), scale: Float = 1, shadow: Bool = true) -> Mesh {
        let mesh = scene.add(data, material: finish.1)
        mesh.dress(finish.0, scale: scale)
        mesh.transform = transform
        mesh.castsShadow = shadow
        return mesh
    }

    @discardableResult
    private func many(_ data: MeshData, _ finish: (SurfaceTextures, Material), _ transforms: [Transform], scale: Float = 1, shadow: Bool = true) -> Mesh {
        let mesh = scene.instances(data, transforms: transforms, material: finish.1, fadeDistance: 400, cellSize: 80)
        mesh.dress(finish.0, scale: scale)
        mesh.castsShadow = shadow
        return mesh
    }

    private func building(_ f: Finishes) {
        add(resonance.basin(), f.stone, shadow: false)
        add(resonance.platform(), f.wet)
        add(resonance.wall(), f.wall, scale: 0.28, shadow: false)
        add(resonance.arcade(), f.vault, scale: 0.7, shadow: false)
        add(resonance.cornice(), f.vault, shadow: false)
        add(resonance.dome(), f.vault, scale: 0.5)
        add(resonance.oculus(), f.iron)
        add(resonance.trough(), f.stone, shadow: false)
        let bays = Int(resonance.kBays)
        many(resonance.column(), f.marble, (0..<bays).map { k in
            let a = (Float(k) + 0.5) / Float(bays) * 2 * .pi
            return placed(polar(resonance.kColumnRing, 0, a), turned(v3(0, 1, 0), -a))
        }, shadow: false)
        many(resonance.rosette(), f.gilt, (0..<resonance.rosettes()).map { resonance.rosetteAt($0) }, shadow: false)
        for variant in 0..<4 {
            var stands: [Transform] = []
            for group in 0..<4 {
                for k in 0..<9 where (k + group) % 4 == variant {
                    let a = (Float(group) * 2 + 1) * .pi / 4 + (Float(k) - 4) * 0.046
                    let back: Float = k % 2 == 0 ? 26.2 : 27.0
                    stands.append(placed(polar(back, 11.4, a), turned(v3(0, 1, 0), -a), scale: 0.78 + 0.03 * Float((k * 7 + group * 3) % 4)))
                }
            }
            many(resonance.singer(Int32(variant)), f.robe, stands, shadow: false)
        }
    }

    private func drums(_ f: Finishes) {
        var foot: [Transform] = [], frames: [Transform] = []
        for k in 0..<Self.drumCount {
            let p = resonance.drumAt(Int32(k)), q = Self.facing(p)
            foot.append(placed(v3(p.x, 0, p.z), q))
            frames.append(placed(p, q))
            bodies.append(add(resonance.drumBody(), f.lacquer, placed(p, q)))
            skins.append(add(resonance.drumSkin(), f.hide, placed(p, q), shadow: false))
            studs.append(add(resonance.drumStuds(), f.bronze, placed(p, q), shadow: false))
            mallets.append(add(resonance.mallet(), f.oak, placed(p, q), shadow: false))
        }
        many(resonance.plinth(), f.stone, foot)
        many(resonance.drumFrame(), f.oak, frames)
    }

    private func metalwork(_ f: Finishes) {
        for k in 0..<Self.bellCount {
            let p = resonance.bellAt(Int32(k)), scale = Self.bellScale[k]
            bellMeshes.append(add(resonance.bell(), f.bronze, placed(p, Self.facing(p), scale: scale)))
            let reach = resonance.domeHeight(hypot(p.x, p.z)) - p.y - 0.6 * scale
            bellChains.append(add(resonance.chain(reach), f.iron, placed(v3(p.x, p.y + 0.6 * scale + reach, p.z)), shadow: false))
        }
        let rope = resonance.pivotHeight() - resonance.censerAt(0, 0).y
        _ = rope
        for _ in 0..<2 {
            censerMeshes.append(add(resonance.censer(), f.bronze, shadow: false))
            censerChains.append(add(resonance.chain(26.0), f.iron, shadow: false))
            censerCoals.append(add(resonance.coals(0.55), f.coal, shadow: false))
        }
        var stands: [Transform] = [], dishes: [Transform] = []
        for k in 0..<Self.bowlCount {
            let p = resonance.bowlAt(Int32(k)), q = Self.facing(p)
            stands.append(placed(v3(p.x, 0, p.z), q))
            dishes.append(placed(p, q))
            bowlCoals.append(add(resonance.coals(0.95), f.coal, placed(p, q), shadow: false))
        }
        many(resonance.pillar(), f.marble, stands, shadow: false)
        many(resonance.bowl(), f.bronze, dishes, shadow: false)
        many(resonance.coals(0.36), f.coal, (0..<144).map { k in
            let a = Float(k) / 144 * 2 * .pi
            return placed(polar(16.5, 0.6, a), turned(v3(0, 1, 0), Float(k) * 2.4))
        }, shadow: false)
        for list in [bowlCoals, censerCoals] {
            for mesh in list { mesh.material.surface.emissive = v3(1, 0.22, 0.03) }
        }
    }

    private func water() {
        scene.water.level = 0
        scene.water.planarReflection = true
        scene.water.ripple = 0.55
        scene.water.rippleScale = 1.3
        scene.water.roughness = 0.05
        scene.water.wind = v2(0.12, 0.05)
        scene.water.flow = 1
        scene.water.displacedWaves = 0
        scene.water.foam = 0
        scene.water.shoreFoam = 0
        scene.water.refraction = 0.03
        scene.water.scatter = v3(0.002, 0.005, 0.006)
        scene.water.subsurface = v3(0, 0, 0)
        scene.water.absorption = v3(0.7, 0.45, 0.4)
        scene.water.rainStrength = 0.4
        scene.water.rainScale = 3.5
        scene.water.rainRadius = 7
        var material = Material()
        material.shading = .Water
        scene.add(numen.render.water(nil, 0, v2(0, 0), v2(58, 58), 58, 58, v3(0, 1, 0)), material: material)
        for _ in 0..<3 {
            var drop = Material()
            drop.surface.emissive = v3(0.8, 0.86, 1)
            drop.surface.emissiveIntensity = 0.5
            let mesh = scene.add(numen.render.sphere(0.035, 12, 8, v3(0.5, 0.5, 0.5), 0.1), material: drop)
            mesh.castsShadow = false
            mesh.visible = false
            falling.append(mesh)
        }
    }

    private func reflections() {
        let count = Self.tongueCount * 2 + Self.bowlCount + 2
        for _ in 0..<count {
            var glow = Material()
            glow.surface.emissive = v3(1, 0.36, 0.06)
            let mesh = scene.add(resonance.ember(), material: glow)
            mesh.onlyReflected = true
            mesh.castsShadow = false
            mirrored.append(mesh)
        }
    }

    private static func ember(_ seed: UInt32, count: Int32, radius: Float, height: Float, rise: Float) -> Emitter {
        var e = Emitter()
        e.seed = seed
        e.count = count
        e.shape = numen.effects.Shape.Disc
        e.rim = true
        e.origin = v3(0, height, 0)
        e.extent = v3(radius, 0.1, radius)
        e.direction = v3(0, 1, 0)
        e.spread = 0.5
        e.speed = rise
        e.speedSpread = 0.6
        e.gravity = v3(0, 0.35, 0)
        e.drag = 0.4
        e.turbulence = 1.1
        e.turbulenceRate = 0.7
        e.lifetime = 5
        e.lifetimeSpread = 0.5
        e.sizeStart = 0.012
        e.sizeEnd = 0.005
        e.colourStart = v4(1, 0.5, 0.14, 1)
        e.colourEnd = v4(0.8, 0.12, 0.02, 0)
        e.brightness = 0
        e.flicker = 0.5
        e.stretch = 0.02
        return e
    }

    private static func weather() -> [Emitter] {
        var shaft = Emitter()
        shaft.seed = 8
        shaft.count = 90
        shaft.shape = numen.effects.Shape.Box
        shaft.origin = v3(0, 17, 0)
        shaft.extent = v3(4.4, 15, 4.4)
        shaft.direction = v3(0, -1, 0)
        shaft.spread = 0.8
        shaft.speed = 0.35
        shaft.gravity = v3(0, 0, 0)
        shaft.lifetime = 14
        shaft.sizeStart = 4.2
        shaft.sizeEnd = 5
        shaft.colourStart = v4(0.55, 0.68, 1, 1)
        shaft.colourEnd = v4(0.55, 0.68, 1, 0)
        shaft.fadeIn = 0.3
        shaft.brightness = 0
        return [ember(1, count: 700, radius: 16.5, height: 0.9, rise: 1.7), ember(2, count: 500, radius: 25, height: 12, rise: 1.2), shaft]
    }

    private static func trail(_ seed: UInt32) -> ParticleSystem {
        var e = Emitter()
        e.seed = 40 + seed
        e.shape = numen.effects.Shape.Disc
        e.extent = v3(0.45, 0.05, 0.45)
        e.spread = 1.1
        e.speed = 1.1
        e.speedSpread = 0.7
        e.gravity = v3(0, -1.6, 0)
        e.drag = 0.6
        e.turbulence = 1.4
        e.turbulenceRate = 1.2
        e.lifetime = 1.9
        e.lifetimeSpread = 0.6
        e.sizeStart = 0.02
        e.sizeEnd = 0.006
        e.brightness = 6
        e.fadeIn = 0
        var system = ParticleSystem(e)
        system.capacity = 3000
        system.rate = 0
        system.sprite = .Spark
        system.shutter = 1.0 / 40
        system.addColour(0, v4(1, 0.72, 0.35, 1))
        system.addColour(0.4, v4(1, 0.36, 0.08, 1))
        system.addColour(1, v4(0.5, 0.05, 0, 0))
        return system
    }

    private static func splashing(_ drum: Int) -> ParticleSystem {
        let p = resonance.drumAt(Int32(drum))
        let inward = numen.normalize(v3(-p.x, 0, -p.z))
        var e = Emitter()
        e.seed = 60 + UInt32(drum)
        e.shape = numen.effects.Shape.Sphere
        e.origin = v3(p.x + inward.x * 1.1, p.y, p.z + inward.z * 1.1)
        e.extent = v3(0.95 * abs(inward.z) + 0.04, 0.95, 0.95 * abs(inward.x) + 0.04)
        e.direction = v3(inward.x, 0.35, inward.z)
        e.spread = 0.75
        e.speed = 3.1
        e.speedSpread = 0.7
        e.gravity = v3(0, -9.81, 0)
        e.drag = 0.7
        e.lifetime = 0.9
        e.lifetimeSpread = 0.4
        e.sizeStart = 0.02
        e.sizeEnd = 0.01
        e.brightness = 0.9
        e.fadeIn = 0
        var system = ParticleSystem(e)
        system.capacity = 1200
        system.rate = 0
        system.sprite = .Spark
        system.shutter = 1.0 / 60
        system.addColour(0, v4(1, 0.78, 0.55, 0.9))
        system.addColour(1, v4(0.8, 0.55, 0.35, 0))
        return system
    }

    private func reflect(_ index: Int, _ at: numen.Vec3, height: Float, width: Float, strength: Float) {
        let mesh = mirrored[index]
        mesh.visible = strength > 0.03
        guard mesh.visible else { return }
        var t = Transform()
        t.position = at
        t.scale = v3(width, height, width)
        mesh.transform = t
        mesh.material.surface.emissiveIntensity = 5 * strength
    }

    func update(_ show: resonance.Show) {
        let clock = show.time(), t = scene.time
        let fire = v3(1, 0.54, 0.24), flash = show.flash()
        var fires: [Flame] = []
        var lights: [SceneLight] = []

        for k in 0..<Self.drumCount {
            let drum = Int32(k), p = resonance.drumAt(drum), q = Self.facing(p)
            let motion = show.drumMotion(drum), glow = show.drumGlow(drum), arm = show.drumArm(drum)
            let outward = numen.normalize(v3(p.x, 0, p.z))
            let push = motion * 0.05
            skins[k].transform = placed(v3(p.x + outward.x * push, p.y, p.z + outward.z * push), q)
            let shake = placed(v3(p.x + outward.x * push * 0.25, p.y, p.z + outward.z * push * 0.25), q)
            bodies[k].transform = shake
            studs[k].transform = shake
            let pivot = v3(p.x - outward.x * 1.42, p.y + 2.42, p.z - outward.z * 1.42)
            mallets[k].transform = placed(pivot, q * turned(v3(1, 0, 0), -(0.06 + 0.95 * arm)))
            if glow > lastGlow[k] + 0.15 {
                spray.burst(k, Int(90 + 260 * glow))
                bursts += 1
            }
            lastGlow[k] = glow
        }

        for k in 0..<Self.tongueCount {
            let a = Self.tongue(k), drum = Int((Float(k) / 8).rounded()) % 8
            let near = max(0, 1 - abs(Float(k) - (Float(k) / 8).rounded() * 8) / 3.5)
            trough[k] = min(show.troughFlame(Int32(k)), 1.9) * (1 + 0.9 * near * lastGlow[drum])
            crown[k] = min(show.crownFlame(Int32(k)), 1.9)
            let s = Float((k * 37) % 64) * 0.71
            for (which, level) in [trough[k], crown[k]].enumerated() {
                let at = which == 0 ? polar(16.5, 0.62, a) : polar(25, 11.8, a)
                let size: Float = which == 0 ? 1 : 1.15
                let height = (0.8 + 2.1 * level) * size * (0.85 + 0.3 * Float((k * 13) % 7) / 6)
                if level > 0.02 {
                    fires.append(Flame(position: simd(at), height: height, width: 1.35 * size, strength: min(level * 1.6, 1.1), heat: 0.8 + 0.2 * min(level, 1), seed: s + Float(which) * 50))
                }
                reflect(which * Self.tongueCount + k, at, height: height * 0.75, width: 0.85, strength: level * flicker(t, s))
            }
        }

        for k in 0..<Self.bowlCount {
            let p = resonance.bowlAt(Int32(k)), level = show.bowlFlame(Int32(k))
            bowls[k] = level
            bowlCoals[k].material.surface.emissiveIntensity = 3.5 * level * flicker(t * 0.4, Float(k))
            if level > 0.02 {
                for j in 0..<4 {
                    let a = Float(j) * 1.7 + Float(k)
                    let r: Float = j == 0 ? 0 : 0.42
                    fires.append(Flame(position: SIMD3(p.x + r * cos(a), p.y + 0.02, p.z + r * sin(a)), height: (j == 0 ? 2.6 : 1.7) * (0.35 + 0.65 * level),
                                       width: j == 0 ? 1.5 : 1.05, strength: min(level * 1.2, 0.9), seed: Float(k * 4 + j) * 3.1))
                }
            }
            let shine = level * flicker(t, Float(k) * 1.7)
            reflect(Self.tongueCount * 2 + k, v3(p.x, p.y, p.z), height: 1.9 * (0.4 + 0.6 * level), width: 1.7, strength: shine)
            let low = average(trough, k * 8 + 1, 7)
            let whole = 95 * shine + 75 * low * flicker(t, Float(k) + 30)
            let height = 1.9 + 4.4 * shine / max(shine + low, 0.01)
            lights.append(.point(v3(p.x * 0.93, height, p.z * 0.93), colour: fire, intensity: whole, range: 17, shadows: false))
        }

        for k in 0..<Self.crownLights {
            let level = average(crown, k * 8, 8), a = Self.tongue(k * 8 + 4) - Self.tongue(1) * 0.5
            lights.append(.point(polar(23.4, 13.6, a), colour: fire, intensity: 150 * level * flicker(t, Float(k) + 60), range: 17, shadows: false))
        }

        for k in 0..<2 {
            let censer = Int32(k), at = resonance.censerAt(censer, clock), level = show.censerFlame(censer)
            let top = v3(0, resonance.pivotHeight(), 0)
            let up = numen.normalize(v3(top.x - at.x, top.y - at.y, top.z - at.z))
            let tilt = resonance.censerTilt(censer, clock)
            let axis = k == 0 ? v3(0, 0, 1) : v3(1, 0, 0)
            let straight = turned(axis, tilt), back = turned(axis, -tilt)
            let test = straight.rotate(v3(0, 1, 0))
            let q = abs(test.x - up.x) + abs(test.z - up.z) < 0.02 ? straight : back
            let present = level > 0.01
            for mesh in [censerMeshes[k], censerChains[k], censerCoals[k]] { mesh.visible = present || k == 0 }
            censerMeshes[k].transform = placed(at, q)
            censerCoals[k].transform = placed(at, q)
            censerChains[k].transform = placed(top, q)
            censerCoals[k].material.surface.emissiveIntensity = 5 * level
            let before = resonance.censerAt(censer, clock - 0.03)
            let speed = v3((at.x - before.x) / 0.03, (at.y - before.y) / 0.03, (at.z - before.z) / 0.03)
            if level > 0.02 {
                let lean = SIMD3(-speed.x, -speed.y * 0.5, -speed.z) * 0.085
                for j in 0..<3 {
                    let a = Float(j) * 2.1
                    fires.append(Flame(position: SIMD3(at.x + 0.25 * cos(a), at.y + 0.1, at.z + 0.25 * sin(a)), height: (j == 0 ? 2.3 : 1.6) * (0.4 + 0.6 * level), width: 1.0,
                                       strength: min(level, 1), seed: 200 + Float(k * 5 + j) * 2.3, lean: lean))
                }
            }
            sparks.systems[k].source.origin = v3(at.x, at.y + 0.25, at.z)
            sparks.systems[k].rate = level > 0.05 ? 350 + 900 * level : 0
            reflect(Self.tongueCount * 2 + Self.bowlCount + k, v3(at.x, at.y, at.z), height: 1.6, width: 1.4, strength: level)
            lights.append(.point(v3(at.x + up.x * 0.9, at.y + up.y * 0.9, at.z + up.z * 0.9), colour: fire, intensity: 150 * level * flicker(t, Float(k) + 90), range: 34, shadows: level > 0.05))
        }

        for k in 0..<Self.bellCount {
            let p = resonance.bellAt(Int32(k)), swing = show.bellMotion(Int32(k)), q = Self.facing(p)
            bellMeshes[k].transform = placed(p, q * turned(v3(1, 0, 0), swing * 0.3), scale: Self.bellScale[k])
        }

        if show.flashCount() != Int32(strikes) {
            strikes = Int(show.flashCount())
            let a = Float(strikes) * 2.4
            struck = SIMD2(sin(a), cos(a)) * 12
        }
        let morning = min(max(Float((clock - resonance.barAt(Double(resonance.kDawn))) / 20), 0), 1)
        let sky = v3(0.62 + 0.38 * morning, 0.74 - 0.03 * morning, 1 - 0.58 * morning)
        lights.append(.spot(v3(7, 60, 9), toward: v3(-1.5, 0, -2), colour: sky, intensity: 14000 + 30000 * morning, angle: 0.36, range: 90))
        if flash > 0.004 {
            lights.append(.spot(v3(struck.x, 60, struck.y), toward: v3(-struck.x * 0.12, 0, -struck.y * 0.12), colour: v3(0.7, 0.8, 1), intensity: 42000 * flash, angle: 0.4, range: 120))
            lights.append(.point(v3(0, 27, 0), colour: v3(0.7, 0.8, 1), intensity: 900 * flash, range: 45, shadows: false))
        }
        let lit = average(trough, 0, 64) + average(crown, 0, 64) + average(bowls, 0, 8)
        lights.append(.point(v3(0, 9, 0), colour: v3(0.45, 0.58, 1).mixed(v3(1, 0.56, 0.28), min(lit * 2, 1)), intensity: 60 + 190 * min(lit, 2.4), range: 48, shadows: false))
        scene.lights = lights
        flames.flames = fires

        let pour = show.rain()
        air.emitters[0].brightness = 5 * min(average(trough, 0, 64) * 1.4, 1.4)
        air.emitters[1].brightness = 5 * min(average(crown, 0, 64) * 1.4, 1.4)
        air.emitters[2].brightness = 0.0025 + 0.004 * pour + 0.12 * flash
        rain.strength = pour
        rain.ambient = SIMD3(0.012, 0.016, 0.024) + SIMD3(1, 0.6, 0.32) * 0.02 * min(lit, 2) + SIMD3(0.75, 0.85, 1) * 1.6 * flash
        rain.lights = lights.filter { $0.light.kind == .Point && $0.light.intensity > 1 }.prefix(Rain.maximumLights).map {
            RainLight(position: simd($0.position), colour: simd($0.light.colour) * $0.light.intensity)
        }
        scene.water.rain = pour * 1.7
        drops(show, clock)
    }

    private func average(_ values: [Float], _ from: Int, _ count: Int) -> Float {
        values[from..<(from + count)].reduce(0, +) / Float(count)
    }

    private func drops(_ show: resonance.Show, _ clock: Double) {
        for mesh in falling { mesh.visible = false }
        var next = 0, rings: [(Double, numen.Vec3)] = []
        for i in 0..<show.dropCount() {
            let at = show.dropTime(i), since = clock - at
            guard since > -2.6, since < 4 else { continue }
            let p = show.dropPlace(i)
            if since >= 0 {
                rings.append((since, p))
            } else if next < falling.count {
                falling[next].visible = true
                var t = placed(v3(p.x, Float(0.5 * 9.81 * since * since), p.z))
                t.scale = v3(1, 1.5 + Float(-since) * 2.5, 1)
                falling[next].transform = t
                next += 1
            }
        }
        rings.sort { $0.0 < $1.0 }
        for slot in 0..<4 {
            if slot < rings.count {
                let since = Float(rings[slot].0), p = rings[slot].1
                scene.water.setBody(Int32(slot), v2(p.x, p.z), 0.16, 0.6 * exp(-since * 0.9) * min(since * 8, 1))
            } else {
                scene.water.setBody(Int32(slot), v2(0, 0), 0.16, 0)
            }
        }
    }
}
