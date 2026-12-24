import Foundation
import NumenHost
import NumenProcedural
import NumenRender
import NumenAudio
import NumenSound

func v3(_ x: Float, _ y: Float, _ z: Float) -> numen.Vec3 { numen.Vec3(x: x, y: y, z: z) }

func placed(_ position: numen.Vec3, _ rotation: numen.Quat = numen.Quat(), _ scale: Float = 1) -> Transform {
    var t = Transform()
    t.position = position
    t.rotation = rotation
    t.scale = v3(scale, scale, scale)
    return t
}

func looked(_ kind: numen.render.LookKind, _ setup: (inout Look) -> Void) -> Material {
    var material = Material()
    material.look.kind = kind
    setup(&material.look)
    return material
}

let starRadius: Float = 2000
let giantOrbit: Float = 14000
let giantRadius: Float = 900
let moonOrbit: Float = 2600
let moonRadius: Float = 150
let up = v3(0, 1, 0)

let scene = Scene()
scene.space.enabled = true
scene.space.ambient = v3(0.004, 0.005, 0.008)
scene.space.light.point = true
scene.space.light.position = v3(0, 0, 0)
scene.space.light.colour = v3(1.0, 0.8, 0.62)
scene.space.light.intensity = 5
scene.space.stars.density = 1
scene.space.stars.brightness = 1.2
scene.space.stars.seed = 3
scene.space.stars.band = v3(0.25, 0.9, -0.35)
scene.space.stars.bandStrength = 0.7
scene.space.nebula.inner = v3(0.55, 0.10, 0.42)
scene.space.nebula.outer = v3(0.04, 0.30, 0.36)
scene.space.nebula.dust = v3(0.012, 0.006, 0.004)
scene.space.nebula.density = 0.62
scene.space.nebula.scale = 1.4
scene.space.nebula.seed = 5
scene.space.nebula.brightness = 0.22
scene.space.bloom.enabled = true
scene.space.bloom.threshold = 1.1
scene.space.bloom.strength = 0.16
scene.space.flare.strength = 0.7
scene.space.flare.threshold = 2
scene.environment.shadows.enabled = false
scene.environment.tone.exposure = 0.75

let star = scene.add(numen.render.icosphere(1, 6, v3(1, 1, 1), 1), material: looked(.Star) {
    $0.primary = v3(1.0, 0.64, 0.32)
    $0.secondary = v3(0.62, 0.14, 0.05)
    $0.accent = v3(1.0, 0.86, 0.6)
    $0.emission = 2.4
    $0.scale = 3.2
    $0.seed = 2
    $0.speed = 1
    $0.pulse = 0.08
})
star.transform = placed(v3(0, 0, 0), numen.Quat(), starRadius)
star.castsShadow = false

let corona = scene.add(numen.render.billboard(starRadius * 3.4, v3(1, 1, 1)), material: looked(.Corona) {
    $0.primary = v3(1.0, 0.62, 0.34)
    $0.secondary = v3(0.85, 0.28, 0.55)
    $0.emission = 2.2
    $0.radius = starRadius
    $0.reach = 1.5
    $0.seed = 4
    $0.speed = 1
    $0.pulse = 0.08
})

var prominences: [Mesh] = []
for index in 0..<7 {
    let h = numen.procedural.hash(UInt32(index * 31 + 7))
    let a = numen.procedural.unit(h) * 2 * .pi
    let z = numen.procedural.unit(numen.procedural.hash(h + 1)) * 1.6 - 0.8
    let s = sqrt(1 - z * z)
    let d = v3(s * cos(a), z, s * sin(a))
    let side = numen.normalize(numen.cross(d, v3(0.3, 1, 0.2)))
    let spread = 0.08 + 0.1 * numen.procedural.unit(numen.procedural.hash(h + 2))
    let from = numen.normalize(d - side * spread) * (starRadius * 0.99)
    let to = numen.normalize(d + side * spread) * (starRadius * 0.99)
    let lift = d * (starRadius * (0.22 + 0.25 * numen.procedural.unit(numen.procedural.hash(h + 3))))
    let loop = scene.add(numen.render.arc(from, to, lift, 28, 34, 8, v3(1, 1, 1)), material: looked(.Plasma) {
        $0.primary = v3(1.0, 0.38, 0.16)
        $0.accent = v3(1.0, 0.78, 0.42)
        $0.emission = 3.2
        $0.scale = 0.012
        $0.speed = 60
        $0.seed = Float(index) * 3.7
    })
    loop.castsShadow = false
    prominences.append(loop)
}

let giantTilt = numen.Quat.axisAngle(v3(0, 0, 1), -0.42)
let giant = scene.add(numen.render.icosphere(1, 6, v3(1, 1, 1), 0.8), material: looked(.GasGiant) {
    $0.primary = v3(0.50, 0.72, 0.74)
    $0.secondary = v3(0.20, 0.30, 0.52)
    $0.accent = v3(0.86, 0.80, 0.64)
    $0.glow = v3(0.82, 0.36, 0.28)
    $0.haze = v3(0.35, 0.65, 0.9)
    $0.scale = 7
    $0.seed = 1.3
    $0.speed = 1
    $0.radius = 1.35
    $0.reach = 2.4
    $0.density = 0.8
    $0.hazeDensity = 60
})
let ring = scene.add(numen.render.annulus(1.35, 2.4, 256, v3(1, 1, 1)), material: looked(.Ring) {
    $0.primary = v3(0.78, 0.70, 0.60)
    $0.secondary = v3(0.46, 0.40, 0.40)
    $0.radius = 1.35
    $0.reach = 2.4
    $0.scale = 60
    $0.seed = 1.3
    $0.density = 0.85
})
ring.castsShadow = false

let moon = scene.add(numen.render.icosphere(1, 5, v3(1, 1, 1), 0.9), material: looked(.Rocky) {
    $0.primary = v3(0.56, 0.53, 0.50)
    $0.secondary = v3(0.42, 0.40, 0.39)
    $0.accent = v3(0.24, 0.23, 0.25)
    $0.scale = 2.4
    $0.seed = 7
    $0.detail = 0.6
})

var belts: [Mesh] = []
for group in 0..<12 {
    var rocks = MeshData()
    for k in 0..<48 {
        let id = UInt32(group * 48 + k)
        let h = numen.procedural.hash(id &* 2654435761 &+ 17)
        let angle = (Float(group) + numen.procedural.unit(h)) / 12 * 2 * .pi
        let distance = 15600 + 2600 * numen.procedural.unit(numen.procedural.hash(h + 1))
        let lift = (numen.procedural.unit(numen.procedural.hash(h + 2)) - 0.5) * 420
        let size = 6 + 46 * pow(numen.procedural.unit(numen.procedural.hash(h + 3)), 3)
        let tone = 0.75 + 0.5 * numen.procedural.unit(numen.procedural.hash(h + 4))
        let spin = numen.Quat.axisAngle(numen.normalize(v3(numen.procedural.unit(h + 5) - 0.5, 1, 0.3)), numen.procedural.unit(numen.procedural.hash(h + 6)) * 6.28)
        let piece = numen.render.rock(size, 2, id, 0.45, v3(tone, tone * 0.96, tone * 0.92), 0.95)
        numen.render.append(&rocks, piece, placed(v3(cos(angle) * distance, lift, sin(angle) * distance), spin))
    }
    let belt = scene.add(rocks, material: looked(.Rocky) {
        $0.primary = v3(0.42, 0.38, 0.35)
        $0.secondary = v3(0.30, 0.27, 0.26)
        $0.accent = v3(0.20, 0.18, 0.18)
        $0.scale = 0.08
        $0.seed = Float(group)
        $0.detail = 0.5
    })
    belt.castsShadow = false
    belts.append(belt)
}

func giantCentre(_ t: Float) -> numen.Vec3 {
    let a = 0.6 + t * 0.0015
    return v3(cos(a) * giantOrbit, 0, sin(a) * giantOrbit)
}

func moonCentre(_ t: Float) -> numen.Vec3 {
    let a = 2.1 + t * 0.05
    let offset = giantTilt.rotate(v3(cos(a) * moonOrbit, 0, sin(a) * moonOrbit))
    return giantCentre(t) + offset
}

var rig = Camera()
rig.nearPlane = 4
rig.farPlane = 120000
rig.verticalFov = 0.9

scene.update = { scene in
    let t = Float(scene.time)
    star.transform.rotation = numen.Quat.axisAngle(up, t * 0.004)
    for (index, loop) in prominences.enumerated() {
        let breathe = 1 + 0.025 * sin(t * 0.21 + Float(index) * 1.7)
        loop.transform = placed(v3(0, 0, 0), numen.Quat.axisAngle(up, t * 0.004), breathe)
    }
    let g = giantCentre(t)
    giant.transform = placed(g, giantTilt * numen.Quat.axisAngle(up, t * 0.03), giantRadius)
    ring.transform = placed(g, giantTilt, giantRadius)
    moon.transform = placed(moonCentre(t), numen.Quat.axisAngle(up, t * 0.05), moonRadius)
    for (index, belt) in belts.enumerated() {
        belt.transform.rotation = numen.Quat.axisAngle(up, t * (0.0011 + 0.00004 * Float(index)))
    }
    let b = -0.5 + 0.3 * sin(t * 2 * .pi / 240)
    let toStar = numen.normalize(v3(0, 0, 0) - g)
    let side = numen.normalize(numen.cross(toStar, up))
    let around = side * cos(b) + toStar * sin(b)
    let height = 1300 + 600 * sin(t * 2 * .pi / 170)
    rig.position = g + numen.normalize(around) * 6200 + v3(0, height, 0)
    let toGiant = numen.normalize(g - rig.position)
    let toSun = numen.normalize(v3(0, 0, 0) - rig.position)
    rig.target = rig.position + numen.normalize(toGiant * 1.3 + toSun) * 1000
    rig.verticalFov = 0.95 + 0.08 * sin(t * 2 * .pi / 200)
}
scene.cameraRig = { _ in rig }
scene.camera = rig

let sound = Soundtrack()
sound.endless("deep", volume: 0.35) { numen.audio.drone(sound.rate, 16, 33, $0) }
sound.endless("plasma", volume: 0.2) { numen.audio.mixed(numen.audio.rumble(sound.rate, 12, $0), numen.audio.crackle(sound.rate, 12, $0 &+ 1), 0.7, 0.25) }
sound.music(sound.mood(.Space, root: 45, minor: false, tempo: 62, bars: 16, energy: 0.3, seed: 4), volume: 0.2)
sound.endless("ring", volume: 0.5, fade: 3, drift: 0.2, bus: "effects", at: giantCentre(0), near: 400, far: 9000) { numen.audio.hum(sound.rate, 10, 55, $0) }
sound.follow(scene) { scene in
    sound.move("ring", to: giantCentre(Float(scene.time)))
    let toStar = numen.length(scene.view.position)
    sound.level("plasma", 0.2 + 0.4 * max(0, 1 - toStar / 9000))
}

let host = Host(title: "Alien Star - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.run()
