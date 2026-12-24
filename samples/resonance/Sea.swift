import Foundation
import NumenEffects
import NumenHost
import NumenProcedural
import NumenRender
import ResonanceCore

final class Sea {
    let scene = Scene()
    private let calm: numen.procedural.Sea, swell: numen.procedural.Sea, wild: numen.procedural.Sea, still: numen.procedural.Sea
    private let rain = Rain()
    private let bolts: Lightning
    private let sky = NightSky(starDensity: 1, starBrightness: 1)
    private var lit: resonance.Place?
    private var began = 0.0
    private let tone: (scatter: numen.Vec3, subsurface: numen.Vec3)
    private(set) var place = SIMD3<Float>(0, 14, 0)
    private(set) var bank: Float = 0
    private(set) var slope: Float = 0
    private var strikes = -1
    private var bolt = -1

    init() {
        func sea(_ seed: UInt32, _ wind: Float, _ choppy: Float) -> numen.procedural.Sea {
            var s = numen.procedural.Sea()
            s.seed = seed
            s.windAngle = -.pi * 0.5 + 0.35
            s.windSpeed = wind
            s.count = 28
            s.shortest = 0.4
            s.spread = 1.05
            s.choppiness = choppy
            return s
        }
        calm = sea(11, 7.5, 0.85)
        swell = sea(12, 11, 0.95)
        wild = sea(13, 17, 1)
        still = sea(14, 3.6, 0.5)
        var recipes: [BoltRecipe] = []
        for k in 0..<8 {
            var r = BoltRecipe()
            r.seed = UInt32(900 + k)
            let a = (Float(k) - 3.5) * 0.17 + 0.05 * Float(k % 3), d: Float = 3200 + 700 * Float((k * 5) % 4)
            r.start = v3(d * sin(a) + 300, 1500, -d * cos(a) + 200)
            r.end = v3(d * sin(a), 0, -d * cos(a))
            r.branching = 0.45
            r.jag = 0.18
            recipes.append(r)
        }
        bolts = Lightning(recipes, name: "sea-bolts")
        tone = (scene.water.scatter, scene.water.subsurface)
        bolts.schedule.brightness = 90
        scene.water.displacedWaves = 12
        scene.water.ripple = 0.5
        scene.water.rippleScale = 0.6
        scene.water.wind = v2(2, -5)
        scene.water.roughness = 0.05
        var water = Material()
        water.shading = .Water
        water.followsCamera = true
        water.snap = 4
        scene.add(numen.render.ocean(0.6, 30000, 256, 1.06), material: water)
        scene.environment.fog.falloff = 0.0015
        scene.environment.shadows.enabled = false
        scene.space.bloom.enabled = true
        scene.space.bloom.threshold = 1.6
        scene.space.bloom.strength = 0.08
        scene.camera.verticalFov = 0.98
        scene.camera.nearPlane = 0.5
        scene.camera.farPlane = 60000
        rain.count = 14000
        rain.radius = 16
        rain.wind = SIMD2(1.5, 5)
        rain.near = 1
        rain.brightness = 0.8
    }

    private func enter(_ here: resonance.Place, _ from: Double) {
        lit = here
        began = from
        strikes = -1
        var e = scene.environment
        e.atmosphere = .init()
        e.clouds = .init()
        e.tone.ambient = 1
        scene.water.scatter = tone.scatter
        scene.water.subsurface = tone.subsurface
        scene.water.ripple = here == .Glow ? 0.28 : 0.5
        scene.water.roughness = here == .Glow ? 0.03 : 0.05
        scene.space.bloom.strength = here == .Glow ? 0.16 : 0.08
        switch here {
        case .SeaStorm:
            scene.water.waves = numen.procedural.windWaves(wild)
            scene.water.foam = 0.75
            e.atmosphere.turbidity = 2
            e.fog.density = 0.00016
            e.clouds.coverage = 0.74
            e.atmosphere.discBrightness = 0
            e.clouds.altitude = 1300
            e.clouds.scale = 1.0 / 2100
            e.clouds.density = 1.1
            e.clouds.wind = v2(24, 8)
        case .SeaNight:
            scene.water.waves = numen.procedural.windWaves(swell)
            scene.water.foam = 0.35
            e.atmosphere.tint = v3(0.5, 0.72, 1.15)
            e.atmosphere.turbidity = 1.6
            e.atmosphere.brightness = 0.13
            e.atmosphere.sunIntensity = 1.7
            e.atmosphere.discRadius = 0.016
            e.atmosphere.discBrightness = 9
            e.atmosphere.glow = 0.4
            e.fog.density = 0.00003
            e.clouds.coverage = 0.36
            e.clouds.altitude = 1700
            e.clouds.brightness = 0.12
            e.clouds.wind = v2(14, 5)
        case .SeaNoon:
            scene.water.waves = numen.procedural.windWaves(calm)
            scene.water.foam = 0.35
            scene.water.scatter = v3(0.004, 0.05, 0.06)
            scene.water.subsurface = v3(0.01, 0.09, 0.09)
            e.atmosphere.turbidity = 1.7
            e.fog.density = 0.00003
            e.clouds.coverage = 0.4
            e.clouds.altitude = 1700
            e.clouds.wind = v2(16, 5)
        case .Glow:
            scene.water.waves = numen.procedural.windWaves(still)
            scene.water.foam = 0
            e.atmosphere.turbidity = 3
            e.atmosphere.glow = 0.34
            e.fog.density = 0.0001
            e.fog.falloff = 0.004
            e.fog.sunScatter = 1
            e.clouds.coverage = 0.52
            e.clouds.altitude = 2100
            e.clouds.wind = v2(5, 2)
        default:
            scene.water.waves = numen.procedural.windWaves(calm)
            scene.water.foam = 0.3
            e.atmosphere.turbidity = 2.4
            e.fog.density = 0.00005
            e.clouds.coverage = 0.46
            e.clouds.altitude = 1900
            e.clouds.wind = v2(16, 5)
        }
        scene.environment = e
        scene.features.removeAll()
        if here == .SeaStorm {
            scene.features.append(bolts)
            scene.features.append(rain)
        } else if here == .SeaNight {
            scene.features.append(sky)
        }
    }

    var exposure: Float { lit == .SeaNight ? 1.7 : lit == .SeaStorm ? 1.6 : lit == .Glow ? 1.2 : lit == .SeaNoon ? 0.85 : lit == .SeaDusk ? 1.35 : 1.05 }

    func update(_ show: resonance.Show, _ clock: Double, _ here: resonance.Place, _ from: Double) {
        if lit != here || began != from { enter(here, from) }
        let t = Float(clock - from), storm = here == .SeaStorm, glow = here == .Glow
        let speed: Float = glow ? 11 : storm ? 34 : here == .SeaNight ? 46 : 38
        let height: Float = glow ? 4 + 0.3 * t : storm ? 15 + 4 * sin(t * 0.21) : here == .SeaNight ? 9 + 3 * sin(t * 0.33) : 7 + max(0, t - 6) * 1.1
        place = SIMD3(26 * sin(t * 0.17), height, -speed * t)
        bank = 0.1 * cos(t * 0.17) * (storm ? 1.6 : 1) + (storm ? 0.03 * sin(t * 1.3) : 0)
        if glow { bank *= 0.15 }
        slope = glow ? 0.045 : storm ? 0.015 + 0.02 * sin(t * 0.7) : 0.03
        let flash = show.flash()
        switch here {
        case .SeaStorm:
            scene.environment.sun = Sun(azimuth: .pi + 0.35, elevation: 0.42)
            scene.environment.atmosphere.tint = v3(0.62, 0.84, 1.15)
            scene.environment.atmosphere.brightness = 0.34 + 1.2 * flash
            scene.environment.atmosphere.sunIntensity = 1.5 + 2.6 * flash
            scene.environment.clouds.brightness = 0.75 + 2.2 * flash
            if show.flashCount() != Int32(strikes) {
                strikes = Int(show.flashCount())
                bolt = strikes * 3 % 8
            }
            bolts.forced = flash > 0.01 ? (bolt, min(flash, 1)) : (-1, 0)
            let pour = show.rain()
            rain.strength = max(pour, 0.35)
            rain.centre = SIMD2(place.x, place.z - 4)
            rain.top = place.y + 14
            rain.floor = min(0.5, place.y - 3)
            rain.splash = 2.6
            rain.ambient = SIMD3(0.12, 0.14, 0.17) + SIMD3(0.8, 0.88, 1) * 0.9 * flash
            scene.water.rainStrength = 1
            scene.water.rain = pour
            scene.water.rainHeavy = min(pour, 1)
        case .Glow:
            scene.environment.sun = Sun(azimuth: .pi + 0.05, elevation: 0.004 + 0.1 * (1 - exp(-t / 55)))
            scene.water.rain = 0
            scene.water.rainHeavy = 0
        case .SeaNoon:
            scene.environment.sun = Sun(azimuth: .pi + 0.7, elevation: 0.82)
            scene.water.rain = 0
            scene.water.rainHeavy = 0
        case .SeaNight:
            scene.environment.sun = Sun(azimuth: .pi - 0.22, elevation: 0.27)
            scene.water.rain = 0
            scene.water.rainHeavy = 0
        default:
            let late = here == .SeaDawn
            scene.environment.sun = Sun(azimuth: .pi + 0.16, elevation: late ? 0.13 + 0.004 * t : 0.085 - 0.0016 * t)
            scene.water.rain = 0
            scene.water.rainHeavy = 0
        }
    }

    func camera(_ gaze: SIMD2<Float>) -> Camera { flown(scene.camera, place, 0, slope, bank, gaze) }
}
