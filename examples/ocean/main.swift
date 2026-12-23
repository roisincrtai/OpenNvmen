import Foundation
import NumenHost
import NumenProcedural
import NumenRender

let scene = Scene()
scene.environment.sun.azimuth = .pi * 1.06
scene.environment.sun.elevation = 0.3
scene.environment.atmosphere.turbidity = 1.8
scene.environment.fog.density = 0.00004
scene.environment.fog.falloff = 0.0015
scene.environment.clouds.coverage = 0.42
scene.environment.clouds.altitude = 1500
scene.environment.clouds.wind = numen.Vec2(x: 9, y: 3)
scene.environment.shadows.radius = 120
scene.environment.tone.exposure = 0.9

var sea = numen.procedural.Sea()
sea.seed = 11
sea.windAngle = -.pi * 0.5 + 0.25
sea.windSpeed = 10
sea.count = 28
sea.shortest = 0.35
sea.spread = 1.1
sea.choppiness = 0.95
scene.water.waves = numen.procedural.windWaves(sea)
scene.water.displacedWaves = 12
scene.water.ripple = 0.5
scene.water.rippleScale = 0.6
scene.water.wind = numen.Vec2(x: 2, y: -5)
scene.water.roughness = 0.05

var water = Material()
water.shading = .Water
water.followsCamera = true
water.snap = 4
scene.add(numen.render.ocean(0.6, 30000, 256, 1.06), material: water)

func buoy() -> MeshData {
    var mesh = MeshData()
    let red = numen.Vec3(x: 0.55, y: 0.05, z: 0.03)
    let white = numen.Vec3(x: 0.8, y: 0.8, z: 0.78)
    var place = Transform()
    place.position = numen.Vec3(x: 0, y: -0.9, z: 0)
    numen.render.append(&mesh, numen.render.cylinder(0.75, 1.3, 32, red, 0.45), place)
    place.position = numen.Vec3(x: 0, y: 0.4, z: 0)
    numen.render.append(&mesh, numen.render.cylinder(0.62, 0.45, 32, white, 0.4), place)
    place.position = numen.Vec3(x: 0, y: 0.85, z: 0)
    numen.render.append(&mesh, numen.render.cone(0.62, 0.9, 32, red, 0.45), place)
    place.position = numen.Vec3(x: 0, y: 1.75, z: 0)
    numen.render.append(&mesh, numen.render.cylinder(0.05, 0.9, 8, numen.Vec3(x: 0.15, y: 0.15, z: 0.15), 0.3), place)
    place.position = numen.Vec3(x: 0, y: 2.7, z: 0)
    numen.render.append(&mesh, numen.render.sphere(0.16, 16, 8, numen.Vec3(x: 0.9, y: 0.75, z: 0.2), 0.2), place)
    return mesh
}

let moorings: [numen.Vec2] = [numen.Vec2(x: 9, y: -38), numen.Vec2(x: -22, y: -85), numen.Vec2(x: 36, y: -128)]
let shape = buoy()
let buoys = moorings.map { _ in scene.add(shape) }

func float(_ at: numen.Vec2, _ time: Float) -> (numen.Vec3, numen.Vec3) {
    let sample = numen.procedural.gerstner(scene.water.waves, at, time, 10)
    let position = numen.Vec3(x: at.x + sample.displacement.x, y: sample.displacement.y, z: at.y + sample.displacement.z)
    return (position, sample.normal)
}

scene.sunPath = { time in
    let t = Float(time)
    return Sun(azimuth: .pi * 1.06 + 0.18 * sin(2 * .pi * t / 420), elevation: 0.3 + 0.08 * sin(2 * .pi * t / 300))
}

scene.update = { scene in
    let t = Float(scene.time)
    for (index, mooring) in moorings.enumerated() {
        let drift = numen.Vec2(x: mooring.x + 1.5 * sin(t * 0.05 + Float(index)), y: mooring.y + 1.5 * cos(t * 0.04 + Float(index)))
        let (position, normal) = float(drift, t)
        let (before, _) = float(drift, t - 0.15)
        let tilt = numen.Vec3(x: normal.z, y: 0, z: -normal.x)
        let angle = acos(min(max(normal.y, -1), 1)) * 0.8
        var transform = Transform()
        transform.position = position
        transform.rotation = numen.length(tilt) > 1e-5 ? numen.Quat.axisAngle(tilt, angle) : numen.Quat()
        buoys[index].transform = transform
        let speed = abs(position.y - before.y) / 0.15
        scene.water.setBody(Int32(index), numen.Vec2(x: position.x, y: position.z), 0.8, min(0.05 + speed * 0.12, 0.35))
    }
}

scene.camera.farPlane = 40000
scene.camera.nearPlane = 0.3
scene.camera.verticalFov = 0.75
scene.camera.position = numen.Vec3(x: 0, y: 7, z: 0)
scene.camera.target = numen.Vec3(x: 0, y: 2, z: -100)
scene.path.duration = 160
scene.path.add(numen.Vec3(x: 0, y: 6, z: 0), numen.Vec3(x: 10, y: 1, z: -100), 0.75)
scene.path.add(numen.Vec3(x: 22, y: 4, z: -10), numen.Vec3(x: 8, y: 0.5, z: -42), 0.7)
scene.path.add(numen.Vec3(x: 30, y: 9, z: -70), numen.Vec3(x: -20, y: 0, z: -110), 0.75)
scene.path.add(numen.Vec3(x: 5, y: 3.5, z: -100), numen.Vec3(x: 36, y: 0.5, z: -130), 0.7)
scene.path.add(numen.Vec3(x: -30, y: 14, z: -60), numen.Vec3(x: 10, y: 0, z: -200), 0.8)

Host(title: "Ocean - Open Numen", scene: scene).run()
