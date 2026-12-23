import Foundation
import NumenHost
import NumenProcedural
import NumenRender
import NumenAudio
import NumenSound

typealias Vec3 = numen.Vec3

func v3(_ x: Float, _ y: Float, _ z: Float) -> Vec3 { Vec3(x: x, y: y, z: z) }
func unit(_ bits: UInt32) -> Float { numen.procedural.unit(numen.procedural.hash(bits)) }

func placed(_ position: Vec3, _ rotation: numen.Quat = numen.Quat(), _ scale: Float = 1) -> Transform {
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

func vertex(_ p: Vec3, _ n: Vec3, _ albedo: Vec3, _ mask: Float) -> numen.render.Vertex {
    var v = numen.render.Vertex()
    v.position = p
    v.normal = n
    v.albedo = albedo
    v.roughness = 0.5
    v.metalness = 0.7
    v.depth = mask
    return v
}

func addQuad(_ mesh: inout MeshData, _ a: Vec3, _ b: Vec3, _ c: Vec3, _ d: Vec3, _ n: Vec3, _ albedo: Vec3, _ mask: Float) {
    let i = UInt32(mesh.vertexCount())
    for p in [a, b, c, d] { mesh.add(vertex(p, n, albedo, mask)) }
    mesh.triangle(i, i + 1, i + 2)
    mesh.triangle(i, i + 2, i + 3)
}

func addBlock(_ mesh: inout MeshData, _ base: Vec3, _ up: Vec3, _ east: Vec3, _ size: Vec3, _ albedo: Vec3, _ mask: Float) {
    let north = numen.cross(up, east)
    let hx = east * (size.x * 0.5), hz = north * (size.z * 0.5), hy = up * size.y
    let b0 = base - hx - hz, b1 = base + hx - hz, b2 = base + hx + hz, b3 = base - hx + hz
    let t0 = b0 + hy, t1 = b1 + hy, t2 = b2 + hy, t3 = b3 + hy
    addQuad(&mesh, t0, t3, t2, t1, up, albedo, mask)
    addQuad(&mesh, b0, b1, t1, t0, north * -1, albedo, mask)
    addQuad(&mesh, b1, b2, t2, t1, east, albedo, mask)
    addQuad(&mesh, b2, b3, t3, t2, north, albedo, mask)
    addQuad(&mesh, b3, b0, t0, t3, east * -1, albedo, mask)
}

let radius: Float = 3000

func ground(_ x: Float, _ z: Float, _ height: Float) -> Vec3 {
    numen.normalize(v3(x, radius, z)) * (radius + height)
}

func upAt(_ x: Float, _ z: Float) -> Vec3 { numen.normalize(v3(x, radius, z)) }

func eastAt(_ x: Float, _ z: Float) -> Vec3 {
    let u = upAt(x, z)
    return numen.normalize(numen.cross(v3(0, 0, -1), u) * -1)
}

func frameAt(_ x: Float, _ z: Float, _ spin: Float) -> numen.Quat {
    let u = upAt(x, z)
    let tilt = numen.cross(v3(0, 1, 0), u)
    let lean = numen.length(tilt) > 1e-6 ? numen.Quat.axisAngle(numen.normalize(tilt), asin(min(numen.length(tilt), 1))) : numen.Quat()
    return lean * numen.Quat.axisAngle(v3(0, 1, 0), spin)
}

func city() -> MeshData {
    var mesh = MeshData()
    var count = 0
    var seed: UInt32 = 3
    while count < 420 {
        seed &+= 1
        let r = 40 + 760 * sqrt(unit(seed &* 5))
        let a = unit(seed &* 7) * 2 * .pi
        let x = cos(a) * r, z = sin(a) * r
        if abs(x) < 26 || abs(z) < 26 { continue }
        let near = 1 - r / 820
        let tall = 14 + 190 * pow(unit(seed &* 11), 2.2) * (0.3 + near)
        let width = 10 + 26 * unit(seed &* 13)
        let depth = 10 + 26 * unit(seed &* 17)
        let tone = 0.65 + 0.4 * unit(seed &* 19)
        let up = upAt(x, z), east = eastAt(x, z)
        addBlock(&mesh, ground(x, z, -2), up, east, v3(width, tall, depth), v3(tone, tone * 0.98, tone * 0.95), 1)
        if unit(seed &* 23) < 0.5 {
            addBlock(&mesh, ground(x, z, tall - 2), up, east, v3(width * 0.6, tall * 0.25, depth * 0.6), v3(tone, tone, tone), 1)
        }
        if unit(seed &* 29) < 0.25 {
            addBlock(&mesh, ground(x, z, tall - 2), up, east, v3(1.5, 30, 1.5), v3(0.8, 0.8, 0.8), 0.2)
        }
        count += 1
    }
    return mesh
}

func seams() -> MeshData {
    var mesh = MeshData()
    for k in 0..<18 {
        let a = Float(k) / 18 * 2 * .pi + 0.08
        for step in 0..<60 {
            let r0 = 30 + Float(step) * 14, r1 = r0 + 12
            let p0 = ground(cos(a) * r0, sin(a) * r0, 0.6), p1 = ground(cos(a) * r1, sin(a) * r1, 0.6)
            let up = upAt(cos(a) * r0, sin(a) * r0)
            let side = numen.normalize(numen.cross(p1 - p0, up)) * 1.2
            addQuad(&mesh, p0 - side, p1 - side, p1 + side, p0 + side, up, v3(0.3, 0.9, 1.0), 1)
        }
    }
    return mesh
}

let scene = Scene()
scene.space.enabled = true
scene.space.ambient = v3(0.01, 0.011, 0.016)
scene.space.light.point = false
scene.space.light.colour = v3(1.0, 0.9, 0.78)
scene.space.light.intensity = 3.2
scene.space.light.discRadius = 0.02
scene.space.light.discBrightness = 25
scene.space.stars.density = 1
scene.space.stars.brightness = 1
scene.space.stars.seed = 21
scene.space.stars.band = v3(0.6, 0.5, -0.6)
scene.space.stars.bandStrength = 0.3
scene.space.nebula.inner = v3(0.30, 0.16, 0.08)
scene.space.nebula.outer = v3(0.05, 0.08, 0.20)
scene.space.nebula.density = 0.4
scene.space.nebula.scale = 1.2
scene.space.nebula.seed = 8
scene.space.nebula.brightness = 0.1
scene.space.bloom.enabled = true
scene.space.bloom.threshold = 1.0
scene.space.bloom.strength = 0.13
scene.space.flare.strength = 0.35
scene.space.flare.threshold = 3
scene.environment.shadows.enabled = true
scene.environment.shadows.radius = 600
scene.environment.shadows.depth = 6000
scene.environment.shadows.size = 4096
scene.environment.shadows.normalOffset = 3
scene.environment.shadows.bias = 0.0006
scene.environment.tone.exposure = 1.0

let day: Float = 120
scene.sunPath = { time in
    let phase = 2 * Float.pi * Float(time) / day
    return Sun(azimuth: 1.9 + phase, elevation: 0.25)
}

let plates = looked(.Machine) {
    $0.primary = v3(0.46, 0.44, 0.42)
    $0.secondary = v3(0.62, 0.50, 0.34)
    $0.accent = v3(0.3, 0.85, 1.0)
    $0.glow = v3(1.0, 0.72, 0.42)
    $0.haze = v3(0.55, 0.65, 0.85)
    $0.hazeDensity = 1.0 / 40000
    $0.emission = 2.5
    $0.scale = 46
    $0.seed = 2
    $0.density = 0.6
    $0.speed = 1
}
var globe = MeshData()
numen.render.append(&globe, numen.render.icosphere(1, 7, v3(1, 1, 1), 0.6), Transform())
scene.add(globe, material: plates).transform = placed(v3(0, 0, 0), numen.Quat(), radius)

var close = plates
close.look.scale = 0.06
close.look.seed = 6
let deck = scene.add(numen.render.cap(radius + 0.4, v3(0, 1, 0), 0.32, 90, 240, v3(1, 1, 1), 0.6), material: close)
var towersLook = plates
towersLook.look.scale = 0.12
towersLook.look.seed = 9
towersLook.look.density = 0.75
let towers = scene.add(city(), material: towersLook)
let glowSeams = scene.add(seams(), material: looked(.Emissive) {
    $0.emission = 3
    $0.pulse = 0.6
    $0.speed = 3
})
glowSeams.castsShadow = false

struct Wheel {
    var mesh: Mesh
    var x: Float
    var z: Float
    var height: Float
    var rate: Float
    var upright: Bool
}

var gearLook = plates
gearLook.look.primary = v3(0.62, 0.56, 0.46)
gearLook.look.scale = 0.08
gearLook.look.seed = 17
var wheels: [Wheel] = []
let layout: [(Float, Float, Float, Int, Bool)] = [(-180, 120, 70, 24, false), (-62, 160, 50, 18, false), (-110, 40, 36, 14, false),
                                                  (220, -60, 90, 30, false), (110, -150, 58, 20, false), (300, 120, 46, 16, true),
                                                  (-260, -220, 64, 22, true), (40, 320, 80, 26, false), (-360, 60, 40, 14, true)]
for (index, item) in layout.enumerated() {
    let (x, z, size, teeth, upright) = item
    let mesh = scene.add(numen.render.gear(size, size * 0.22, upright ? 10 : 7, Int32(teeth), v3(1, 1, 1), 0.4), material: gearLook)
    let direction: Float = index % 2 == 0 ? 1 : -1
    wheels.append(Wheel(mesh: mesh, x: x, z: z, height: upright ? size * 0.55 : 3.5, rate: direction * 18 / size, upright: upright))
}

struct Slider {
    var mesh: Mesh
    var x: Float
    var z: Float
    var reach: Float
    var rate: Float
    var phase: Float
    var lift: Bool
}

var sliders: [Slider] = []
let sliderShape = numen.render.box(v3(34, 6, 14), v3(0.8, 0.7, 0.5), 0.4)
let pistonShape = numen.render.box(v3(12, 50, 12), v3(0.75, 0.75, 0.8), 0.4)
for k in 0..<22 {
    let h = UInt32(k * 131 + 9)
    let r = 60 + 520 * unit(h)
    let a = unit(h + 1) * 2 * .pi
    let lift = k % 3 == 0
    let mesh = scene.add(lift ? pistonShape : sliderShape, material: gearLook)
    sliders.append(Slider(mesh: mesh, x: cos(a) * r, z: sin(a) * r, reach: lift ? 22 : 30, rate: 0.6 + 0.8 * unit(h + 2), phase: unit(h + 3) * 6.28, lift: lift))
}

var beaconMesh = MeshData()
var pipeMesh = MeshData()
for k in 0..<90 {
    let h = UInt32(k * 71 + 3)
    let r = 50 + 700 * unit(h)
    let a = unit(h + 1) * 2 * .pi
    numen.render.addBillboard(&beaconMesh, ground(cos(a) * r, sin(a) * r, 40 + 150 * unit(h + 2) * (1 - r / 800)), 2.5,
                              k % 4 == 0 ? v3(0.3, 0.9, 1.0) : v3(1.0, 0.3, 0.2), unit(h + 3))
}
for k in 0..<14 {
    let h = UInt32(k * 53 + 1)
    let a = unit(h) * 2 * .pi, b = a + 0.4 + unit(h + 1)
    let r0 = 80 + 400 * unit(h + 2), r1 = 80 + 400 * unit(h + 3)
    let from = ground(cos(a) * r0, sin(a) * r0, 6), to = ground(cos(b) * r1, sin(b) * r1, 6)
    let lift = upAt(cos(a) * r0, sin(a) * r0) * (60 + 80 * unit(h + 4))
    numen.render.append(&pipeMesh, numen.render.arc(from, to, lift, 30, 3 + 3 * unit(h + 5), 10, v3(0.7, 0.66, 0.6)), Transform())
}
let beacons = scene.add(beaconMesh, material: looked(.Glow) {
    $0.emission = 6
    $0.pulse = 0.9
    $0.speed = 2.6
})
var pipeLook = gearLook
pipeLook.look.scale = 0.3
let pipes = scene.add(pipeMesh, material: pipeLook)

let air = scene.add(numen.render.icosphere(1, 6, v3(1, 1, 1), 1), material: looked(.Atmosphere) {
    $0.primary = v3(0.45, 0.62, 1.0)
    $0.accent = v3(1.0, 0.55, 0.32)
    $0.glow = v3(0.3, 0.5, 0.9)
    $0.reach = 1 / 1.035
    $0.hazeDensity = 1.2
    $0.emission = 0.3
})
air.transform = placed(v3(0, 0, 0), numen.Quat(), radius * 1.035)
air.castsShadow = false

let moon = scene.add(numen.render.icosphere(1, 5, v3(1, 1, 1), 0.9), material: looked(.Rocky) {
    $0.primary = v3(0.5, 0.48, 0.46)
    $0.secondary = v3(0.38, 0.36, 0.35)
    $0.accent = v3(0.22, 0.21, 0.22)
    $0.scale = 2.2
    $0.seed = 4
    $0.detail = 0.6
})
moon.castsShadow = false

func around(_ lat: Float, _ lon: Float, _ distance: Float) -> Vec3 {
    v3(cos(lat) * sin(lon), sin(lat), cos(lat) * cos(lon)) * distance
}

let site = v3(0, radius, 0)
scene.camera.nearPlane = 0.5
scene.camera.farPlane = 90000
scene.path.duration = 110
scene.path.add(around(0.35, 0.2, 12500), v3(0, 0, 0), 0.8)
scene.path.add(around(0.62, 0.1, 9000), v3(0, 600, 0), 0.8)
scene.path.add(around(0.95, 0.0, 5600), site, 0.82)
scene.path.add(around(1.32, -0.05, 3900), site, 0.85)
scene.path.add(ground(-80, 900, 420), ground(0, 200, 40), 0.9)
scene.path.add(ground(-160, 420, 120), ground(40, 0, 60), 0.95)
scene.path.add(ground(-60, 120, 48), ground(140, -160, 50), 1.0)
scene.path.add(ground(130, -140, 40), ground(300, -420, 70), 1.0)
scene.path.add(ground(380, -360, 140), ground(0, 0, 40), 0.95)
scene.path.add(ground(700, -520, 900), ground(0, 0, 0), 0.9)
scene.path.add(around(1.1, 2.4, 6800), site, 0.82)
scene.path.add(around(0.55, 1.2, 11500), v3(0, 0, 0), 0.8)

scene.update = { scene in
    let t = Float(scene.time)
    for wheel in wheels {
        let base = ground(wheel.x, wheel.z, wheel.height)
        var rotation = frameAt(wheel.x, wheel.z, wheel.upright ? 0 : t * wheel.rate)
        if wheel.upright {
            rotation = rotation * numen.Quat.axisAngle(v3(1, 0, 0), .pi / 2) * numen.Quat.axisAngle(v3(0, 1, 0), t * wheel.rate)
        }
        wheel.mesh.transform = placed(base, rotation)
    }
    for slider in sliders {
        let offset = slider.reach * sin(t * slider.rate + slider.phase)
        let east = eastAt(slider.x, slider.z)
        let up = upAt(slider.x, slider.z)
        let base = slider.lift ? ground(slider.x, slider.z, 20 + offset) : ground(slider.x, slider.z, 3) + east * offset
        slider.mesh.transform = placed(base, frameAt(slider.x, slider.z, 0))
        _ = up
    }
    let camera = scene.view
    let altitude = numen.length(camera.position) - radius
    deck.visible = altitude < 2500
    towers.visible = altitude < 9000
    glowSeams.visible = altitude < 6000
    pipes.visible = altitude < 4000
    beacons.visible = altitude < 9000
    let a = 1.0 + t * 0.02
    moon.transform = placed(v3(cos(a) * 26000, 7000, sin(a) * 26000), numen.Quat.axisAngle(v3(0, 1, 0), t * 0.01), 700)
}

let sound = Soundtrack()
sound.endless("works", volume: 0.3) { numen.audio.hum(sound.rate, 12, 60, $0) }
sound.endless("air", volume: 0.15) { numen.audio.wind(sound.rate, 12, 0.3, $0) }
sound.music(sound.mood(.Space, root: 48, minor: true, tempo: 76, bars: 16, energy: 0.4, seed: 9), volume: 0.16)
for (index, wheel) in wheels.prefix(6).enumerated() {
    sound.endless("gear\(index)", takes: 2, volume: 0.6, fade: 1.5, drift: 0.2, bus: "effects", at: ground(wheel.x, wheel.z, wheel.height), near: 20, far: 1200) {
        numen.audio.engine(sound.rate, 6, 0.6, $0)
    }
}
sound.follow(scene) { scene in
    let altitude = numen.length(scene.view.position) - radius
    sound.level("works", 0.35 * max(0.1, 1 - altitude / 8000))
    sound.level("air", 0.1 + 0.25 * min(altitude / 3000, 1))
}

let host = Host(title: "Machine World - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.run()
