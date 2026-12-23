import Foundation
import NumenEffects
import NumenEffectsCore
import NumenHost
import NumenRender

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }

let scene = Scene()
scene.environment.atmosphere.brightness = 0
scene.environment.atmosphere.sunIntensity = 0
scene.environment.atmosphere.discBrightness = 0
scene.environment.atmosphere.glow = 0
scene.environment.clouds.coverage = 0
scene.environment.fog.density = 0
scene.environment.shadows.enabled = false
scene.environment.tone.exposure = 1.2
scene.environment.sun = Sun(azimuth: 0, elevation: 1.2)
scene.followsSunPath = false

var encounter = Encounter()
encounter.seed = 5
encounter.stars = 300000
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

var look = EncounterLook()
look.starSize = 55
look.brightness = 3
look.dustSize = 1100
look.dust = SIMD4(0.0, 0.0, 0.0, 0.004)
let galaxies = GalaxyEncounter(encounter, look: look)

let sky = NightSky(starDensity: 1.2, starBrightness: 0.6)
sky.allAround = true
sky.nebula = 0.05
sky.nebulaScale = 1.6
sky.nebulaTint = SIMD3(0.7, 0.18, 0.4)

scene.features.append(sky)
scene.features.append(galaxies)
scene.features.append(Bloom(threshold: 1.2, strength: 0.7, radius: 3))

scene.camera.nearPlane = 20
scene.camera.farPlane = 400000
scene.camera.verticalFov = 0.8
scene.camera.position = v3(0, 42000, 76000)
scene.camera.target = v3(0, 0, 0)
scene.path.duration = Float(encounter.period)
let keys = 24
for k in 0...keys {
    let u = Float(k) / Float(keys)
    let t = u * encounter.period
    let c = galaxies.orbit.at(min(t, encounter.duration))
    let middle = v3((c.first.x + c.second.x) / 2, (c.first.y + c.second.y) / 2, (c.first.z + c.second.z) / 2)
    let apart = numen.length(v3(c.first.x - c.second.x, c.first.y - c.second.y, c.first.z - c.second.z))
    let distance = 30000 + apart * 0.9
    let a = 0.6 + u * 2.4
    let rise = 0.45 + 0.2 * sin(u * 7)
    let eye = v3(middle.x + cos(a) * distance * cos(rise), middle.y + distance * sin(rise), middle.z + sin(a) * distance * cos(rise))
    scene.path.add(eye, middle, 0.8)
}

Host(title: "Galaxy Collision - Open Numen", scene: scene).run()
