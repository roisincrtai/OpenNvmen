import Foundation
import NumenHost
import NumenProcedural
import NumenRender
import NumenAudio
import NumenSound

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

let fleet: [Ship] = [
    Ship(designs[1], scene: scene, centre: v2(-140, -430), radius: 260, speed: 2.4, phase: 0.6),
    Ship(designs[0], scene: scene, centre: v2(120, -250), radius: 150, speed: 2.0, phase: 2.2),
    Ship(designs[3], scene: scene, centre: v2(-30, -120), radius: 80, speed: 1.8, phase: 4.0),
    Ship(designs[2], scene: scene, centre: v2(260, -700), radius: 320, speed: 2.6, phase: 5.1),
]

func surfaceHeight(_ at: numen.Vec2, _ time: Float) -> Float {
    numen.procedural.gerstner(scene.water.waves, at, time, 14).displacement.y
}

func headingOf(_ ship: Ship, _ time: Float) -> (numen.Vec2, numen.Vec2) {
    let angle = ship.phase + ship.speed * time / ship.radius
    let at = v2(ship.centre.x + ship.radius * cos(angle), ship.centre.y + ship.radius * sin(angle))
    return (at, v2(-sin(angle), cos(angle)))
}

func float(_ ship: Ship, _ time: Float) {
    let (at, ahead) = headingOf(ship, time)
    let side = v2(ahead.y, -ahead.x)
    let reach = ship.design.length * 0.4, half = ship.design.beam * 0.45
    let bow = surfaceHeight(at + ahead * reach, time), stern = surfaceHeight(at - ahead * reach, time)
    let port = surfaceHeight(at - side * half, time), starboard = surfaceHeight(at + side * half, time)
    let middle = surfaceHeight(at, time)
    let heave = (bow + stern + port + starboard + middle * 2) / 6
    let pitch = atan2(bow - stern, reach * 2)
    let roll = atan2(port - starboard, half * 2)
    let yaw = atan2(ahead.x, ahead.y)
    var transform = Transform()
    transform.position = v3(at.x, heave - 0.15, at.y)
    transform.rotation = numen.Quat.axisAngle(v3(0, 1, 0), yaw) * numen.Quat.axisAngle(v3(1, 0, 0), -pitch) * numen.Quat.axisAngle(v3(0, 0, 1), -roll)
    ship.transform = transform
    ship.surface = middle
}

var fleetShown = true

scene.sunPath = { time in
    let t = Float(time)
    return Sun(azimuth: .pi * 1.06 + 0.18 * sin(2 * .pi * t / 420), elevation: 0.3 + 0.08 * sin(2 * .pi * t / 300))
}

scene.update = { scene in
    let t = Float(scene.time)
    for (index, ship) in fleet.enumerated() {
        float(ship, t)
        ship.body.transform = ship.transform
        for sail in ship.sails {
            var local = sail.local
            local.scale = v3(1, 1, sail.billow * (0.85 + 0.15 * sin(t * 0.37 + ship.phase + local.position.y * 0.1)))
            sail.mesh.transform = compose(ship.transform, local)
        }
        for (flag, top) in ship.pennants {
            var local = Transform()
            local.position = top
            let wind = atan2(scene.water.wind.x, scene.water.wind.y)
            let yaw = numen.Quat.axisAngle(v3(0, 1, 0), 0.25 * sin(t * 2.3 + ship.phase + top.z))
            local.rotation = numen.Quat.axisAngle(v3(0, 1, 0), wind - atan2(ship.transform.rotation.rotate(v3(0, 0, 1)).x, ship.transform.rotation.rotate(v3(0, 0, 1)).z)) * yaw
            flag.transform = compose(ship.transform, local)
        }
        for mesh in ship.meshes { mesh.visible = fleetShown }
        let (at, ahead) = headingOf(ship, t)
        let bow = at + ahead * (ship.design.length * 0.5)
        scene.water.setBody(Int32(index), bow, ship.design.beam * 0.45, fleetShown ? 0.35 + 0.1 * sin(t * 1.3 + ship.phase) : 0)
    }
}

func list(_ v: numen.Vec3) -> String { String(format: "[%.3f,%.3f,%.3f]", v.x, v.y, v.z) }

func fittedNormal(_ ship: Ship, _ time: Float) -> numen.Vec3 {
    let (at, ahead) = headingOf(ship, time)
    let side = v2(ahead.y, -ahead.x)
    var sx: Float = 0, sz: Float = 0, sxx: Float = 0, szz: Float = 0
    for k in 0..<8 {
        let a = Float(k) * .pi / 4
        let offset = ahead * (cos(a) * ship.design.length * 0.4) + side * (sin(a) * ship.design.beam * 0.45)
        let h = surfaceHeight(at + offset, time)
        let along = cos(a) * ship.design.length * 0.4, across = sin(a) * ship.design.beam * 0.45
        sx += along * h
        sxx += along * along
        sz += across * h
        szz += across * across
    }
    let gradAhead = sx / sxx, gradSide = sz / szz
    let gradient = ahead * gradAhead + side * gradSide
    return numen.normalize(v3(-gradient.x, 1, -gradient.y))
}

let sound = Soundtrack()
sound.bed("surf", numen.audio.surf(sound.rate, 16, 3), volume: 0.55)
sound.bed("wind", numen.audio.wind(sound.rate, 12, 0.45, 5), volume: 0.22)
sound.store("gull", numen.audio.gull(sound.rate, 11), voices: 3)
sound.store("gull-far", numen.audio.gull(sound.rate, 12), voices: 3)
sound.store("creak", numen.audio.creak(sound.rate, 4), voices: 6)
sound.store("wash", numen.audio.stream(sound.rate, 6, 8), voices: 8)
for (index, ship) in fleet.enumerated() {
    sound.emit("wash", at: ship.transform.position, volume: 0.6, loop: true, near: 6, far: 240, key: "wash\(index)")
}
var gulls = Cue(5, 13, seed: 3)
var creaks = Cue(2, 6, seed: 9)
sound.follow(scene) { scene in
    let view = scene.view
    for (index, ship) in fleet.enumerated() {
        sound.move("wash\(index)", to: ship.transform.position)
        sound.level("wash\(index)", fleetShown ? 0.6 : 0)
    }
    if gulls.due(scene.time) {
        let at = view.position + numen.Vec3(x: gulls.range(-70, 70), y: gulls.range(20, 55), z: gulls.range(-90, 10))
        sound.emit(gulls.unit() < 0.5 ? "gull" : "gull-far", at: at, volume: 0.7, near: 8, far: 400)
    }
    if creaks.due(scene.time), fleetShown, !fleet.isEmpty {
        let ship = fleet[Int(creaks.unit() * Float(fleet.count)) % fleet.count]
        sound.emit("creak", at: ship.transform.position, volume: 0.5, near: 4, far: 160)
    }
}

let host = Host(title: "Ocean - Open Numen", scene: scene)
sound.attach(to: host)
host.handle("ships") { arguments in
    if arguments == ["hide"] || arguments == ["show"] {
        fleetShown = arguments[0] == "show"
    } else if !arguments.isEmpty {
        return "{\"ok\":false,\"error\":\"usage: ships [show | hide]\"}"
    }
    scene.update?(scene)
    let t = Float(scene.time)
    let entries = fleet.map { ship -> String in
        let up = ship.transform.rotation.rotate(v3(0, 1, 0))
        return "{\"design\":\"\(ship.design.name)\",\"position\":\(list(ship.transform.position)),\"surface\":\(String(format: "%.3f", ship.surface)),\"up\":\(list(up)),\"wave_up\":\(list(fittedNormal(ship, t))),\"length\":\(String(format: "%.1f", ship.design.length))}"
    }
    return "{\"ok\":true,\"shown\":\(fleetShown),\"ships\":[\(entries.joined(separator: ","))]}"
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

let viewer = Viewer(scene, host: host)
host.run()
