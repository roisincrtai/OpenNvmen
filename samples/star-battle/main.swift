import Foundation
import NumenHost
import NumenNavigation
import NumenPhysics
import NumenProcedural
import NumenRender
import NumenAudio
import NumenSound

typealias Vec3 = numen.Vec3
typealias Agent = numen.navigation.Agent

func v3(_ x: Float, _ y: Float, _ z: Float) -> Vec3 { Vec3(x: x, y: y, z: z) }
func unit(_ bits: UInt32) -> Float { numen.procedural.unit(numen.procedural.hash(bits)) }
func mixed(_ a: UInt32, _ b: Int) -> UInt32 { numen.procedural.hash(a &* 2654435761 &+ UInt32(truncatingIfNeeded: b)) }

func placed(_ position: Vec3, _ rotation: numen.Quat = numen.Quat(), _ scale: Vec3 = v3(1, 1, 1)) -> Transform {
    var t = Transform()
    t.position = position
    t.rotation = rotation
    t.scale = scale
    return t
}

func looked(_ kind: numen.render.LookKind, _ setup: (inout Look) -> Void) -> Material {
    var material = Material()
    material.look.kind = kind
    setup(&material.look)
    return material
}

let step: Float = 1.0 / 60.0
let perFleet = 16
let trailLength = 18
let trailEvery = 3
let checkpointEvery = 120
let shieldScale = [v3(150, 120, 360), v3(170, 110, 330)]
let fleetColours = [v3(0.35, 0.85, 1.0), v3(1.0, 0.55, 0.18)]
let boltColours = [v3(0.3, 1.0, 0.85), v3(1.0, 0.42, 0.12)]
let boltSpeed: Float = 620
let turretSpeed: Float = 430

func capitalPlace(_ fleet: Int, _ time: Float) -> (position: Vec3, forward: Vec3) {
    let sway = 140 * sin(time * 2 * .pi / 300 + Float(fleet) * 1.3)
    if fleet == 0 {
        return (v3(-720, -40, -120 + sway), numen.normalize(v3(0.08, 0, 1)))
    }
    return (v3(720, 90, 160 - sway), numen.normalize(v3(-0.1, 0, -1)))
}

func capitalTurn(_ fleet: Int, _ time: Float) -> numen.Quat {
    numen.navigation.orientation(capitalPlace(fleet, time).forward, v3(0, 1, 0))
}

let turretMounts: [[Vec3]] = [
    [v3(0, 34, -180), v3(0, 34, 160), v3(0, -34, 0), v3(95, 0, -150), v3(-95, 0, -150), v3(95, 0, 150), v3(-95, 0, 150), v3(0, 34, 0)],
    [v3(0, 52, -120), v3(0, 52, 120), v3(110, 0, -190), v3(-110, 0, -190), v3(105, 30, 60), v3(-105, 30, 60), v3(0, -40, 0), v3(0, 52, 0)]
]

struct Fighter {
    var agent = Agent()
    var previous = v3(0, 0, 0)
    var up = v3(0, 1, 0)
    var fleet = 0
    var wing = 0
    var place = 0
    var health = 3
    var alive = true
    var respawn: Float = 0
    var target = -1
    var cooldown: Float = 0
    var retarget: Float = 0
    var seed: UInt32 = 0
    var engaged = false
    var trail = [Vec3](repeating: v3(0, 0, 0), count: trailLength)
    var trailHead = 0
    var trailCount = 0
}

struct Bolt {
    var position: Vec3
    var velocity: Vec3
    var fleet: Int
    var life: Float
    var heavy: Bool
}

struct Blast {
    var position: Vec3
    var drift: Vec3
    var time: Float
    var size: Float
    var seed: UInt32
}

struct ShieldHit {
    var local: Vec3
    var time: Float
}

struct Battle {
    var steps = 0
    var fighters: [Fighter] = []
    var bolts: [Bolt] = []
    var blasts: [Blast] = []
    var hits: [[ShieldHit]] = [[], []]
    var hitCount = [0, 0]
    var blastCount = 0
    var shots = 0
    var fired: [(position: Vec3, heavy: Bool)] = []
    var time: Float { Float(steps) * step }

    mutating func fire(_ bolt: Bolt) {
        bolts.append(bolt)
        shots += 1
        fired.append((bolt.position, bolt.heavy))
        if fired.count > 24 { fired.removeFirst(fired.count - 24) }
    }

    init() {
        for fleet in 0..<2 {
            for k in 0..<perFleet {
                var f = Fighter()
                f.fleet = fleet
                f.wing = k / 4
                f.place = k % 4
                f.seed = UInt32(fleet * 1000 + k * 17 + 5)
                f.agent.maxSpeed = 150 + 20 * unit(f.seed)
                f.agent.maxForce = 190
                launch(&f, 0, formation: true)
                fighters.append(f)
            }
        }
    }

    func launchPoint(_ f: Fighter, _ time: Float, formation: Bool) -> (Vec3, Vec3) {
        let (centre, forward) = capitalPlace(f.fleet, time)
        let toward = numen.normalize(capitalPlace(1 - f.fleet, time).position - centre)
        let side = numen.normalize(numen.cross(forward, v3(0, 1, 0)))
        if formation {
            let wingOffset = side * (Float(f.wing) - 1.5) * 150 + v3(0, (Float(f.wing % 2) - 0.5) * 80, 0)
            let slotOffset = side * (Float(f.place % 2) * 2 - 1) * Float(f.place == 0 ? 0 : 16) - toward * Float(f.place) * 14 + v3(0, Float(f.place) * 3, 0)
            return (centre + toward * 260 + wingOffset + slotOffset, toward)
        }
        let below = v3(0, -50, 0)
        return (centre + below + forward * (Float(f.place) * 40 - 60), numen.normalize(toward + v3(0, -0.2, 0)))
    }

    func launch(_ f: inout Fighter, _ time: Float, formation: Bool) {
        let (position, heading) = launchPoint(f, time, formation: formation)
        f.agent.position = position
        f.agent.velocity = heading * (formation ? 110 : 70)
        f.previous = position
        f.up = v3(0, 1, 0)
        f.health = 3
        f.alive = true
        f.engaged = !formation
        f.target = -1
        f.cooldown = 1 + unit(f.seed &+ UInt32(steps)) * 1.5
        f.trailCount = 0
        f.trailHead = 0
    }

    func leaderOf(_ index: Int) -> Int {
        let f = fighters[index]
        return f.fleet * perFleet + f.wing * 4
    }

    func nearestEnemy(_ index: Int, within range: Float) -> Int {
        let me = fighters[index]
        var best = -1
        var bestDistance = range
        for (k, other) in fighters.enumerated() where other.fleet != me.fleet && other.alive {
            let d = numen.length(other.agent.position - me.agent.position)
            if d < bestDistance {
                bestDistance = d
                best = k
            }
        }
        return best
    }

    mutating func advance() {
        let time = self.time
        let capitals = [capitalPlace(0, time), capitalPlace(1, time)]
        let snapshot = fighters
        for index in fighters.indices {
            var f = fighters[index]
            f.previous = f.agent.position
            if !f.alive {
                f.respawn -= step
                if f.respawn <= 0 { launch(&f, time, formation: false) }
                fighters[index] = f
                continue
            }
            f.retarget -= step
            f.cooldown -= step
            if f.retarget <= 0 || (f.target >= 0 && !snapshot[f.target].alive) {
                f.target = nearestEnemy(index, within: 1400)
                f.retarget = 0.9 + 0.6 * unit(mixed(f.seed, steps))
            }
            let leader = leaderOf(index)
            if !f.engaged {
                let enemy = nearestEnemy(index, within: 520)
                if enemy >= 0 || time > 9 || !snapshot[leader].alive || snapshot[leader].engaged { f.engaged = true }
            }
            var force = v3(0, 0, 0)
            let enemyCapital = capitals[1 - f.fleet].position
            if !f.engaged && f.place > 0 {
                let offset = v3(Float(f.place % 2) * 2 - 1, 0, 0) * Float(16 * ((f.place + 1) / 2)) + v3(0, Float(f.place) * 3, Float(f.place) * 14)
                force = numen.navigation.hold(f.agent, snapshot[leader].agent, v3(0, 1, 0), offset, 40)
            } else if !f.engaged {
                force = numen.navigation.seek(f.agent, enemyCapital)
            } else {
                var threat = -1
                for (k, other) in snapshot.enumerated() where other.fleet != f.fleet && other.alive {
                    if numen.navigation.threatened(f.agent, other.agent, 240, 0.35) {
                        threat = k
                        break
                    }
                }
                if threat >= 0 {
                    force = numen.navigation.evade(f.agent, snapshot[threat].agent, 1.2) * 1.3
                        + numen.navigation.wander(f.agent, f.seed, time, 1.2, 1.8) * 0.9
                } else if f.target >= 0 {
                    force = numen.navigation.pursue(f.agent, snapshot[f.target].agent, 1.0)
                } else {
                    let side = numen.normalize(numen.cross(capitals[1 - f.fleet].forward, v3(0, 1, 0)))
                    let pass = sin(time * 0.35 + Float(f.wing)) > 0 ? Float(1) : Float(-1)
                    force = numen.navigation.seek(f.agent, enemyCapital + side * (pass * 240) + v3(0, 60, 0))
                }
            }
            for (k, other) in snapshot.enumerated() where k != index && other.alive && other.fleet == f.fleet {
                force = force + numen.navigation.separate(f.agent, other.agent.position, 22) * 60
            }
            for c in 0..<2 {
                let radius = c == f.fleet ? Float(260) : Float(390)
                force = force + numen.navigation.avoid(f.agent, capitals[c].position, radius, 260) * 2
            }
            force = force + numen.navigation.contain(f.agent, v3(0, 0, 0), 1900, 400) * 1.5
            let before = f.agent.velocity
            numen.navigation.integrate(&f.agent, force, step)
            let acceleration = (f.agent.velocity - before) * (1 / step)
            f.up = numen.navigation.bank(f.up, f.agent.velocity, acceleration, 0.25, step)
            if steps % trailEvery == 0 {
                f.trail[f.trailHead] = f.agent.position
                f.trailHead = (f.trailHead + 1) % trailLength
                f.trailCount = min(f.trailCount + 1, trailLength)
            }
            if f.engaged && f.cooldown <= 0 {
                var aim = enemyCapital
                var aimVelocity = v3(0, 0, 0)
                var range: Float = 700
                if f.target >= 0 {
                    aim = snapshot[f.target].agent.position
                    aimVelocity = snapshot[f.target].agent.velocity
                    range = 560
                }
                let lead = numen.navigation.intercept(f.agent.position, f.agent.velocity, aim, aimVelocity, boltSpeed)
                if numen.navigation.inSights(f.agent, lead, range, 0.16) {
                    let direction = numen.normalize(lead - f.agent.position)
                    let wing = numen.normalize(numen.cross(direction, f.up)) * ((steps / 7) % 2 == 0 ? 2.2 : -2.2)
                    fire(Bolt(position: f.agent.position + direction * 6 + wing, velocity: f.agent.velocity + direction * boltSpeed, fleet: f.fleet, life: 1.4, heavy: false))
                    f.cooldown = 0.16 + 0.22 * unit(mixed(f.seed &+ 3, steps))
                }
            }
            fighters[index] = f
        }
        for fleet in 0..<2 {
            let (centre, _) = capitals[fleet]
            let turn = capitalTurn(fleet, time)
            for (mount, local) in turretMounts[fleet].enumerated() where (steps + mount * 9) % 36 == 0 {
                let origin = centre + turn.rotate(local)
                var best = -1
                var bestDistance: Float = 720
                for (k, other) in fighters.enumerated() where other.fleet != fleet && other.alive {
                    let d = numen.length(other.agent.position - origin)
                    if d < bestDistance {
                        bestDistance = d
                        best = k
                    }
                }
                if best < 0 { continue }
                let target = fighters[best].agent
                let lead = numen.navigation.intercept(origin, v3(0, 0, 0), target.position, target.velocity, turretSpeed)
                let h = mixed(UInt32(fleet * 31 + mount), steps)
                let jitter = v3(unit(h) - 0.5, unit(h &+ 1) - 0.5, unit(h &+ 2) - 0.5) * (bestDistance * 0.05)
                let direction = numen.normalize(lead + jitter - origin)
                fire(Bolt(position: origin + direction * 12, velocity: direction * turretSpeed, fleet: fleet, life: 1.9, heavy: true))
            }
        }
        var kept: [Bolt] = []
        kept.reserveCapacity(bolts.count)
        for var bolt in bolts {
            bolt.life -= step
            if bolt.life <= 0 { continue }
            let travel = bolt.velocity * step
            let distance = numen.length(travel)
            let direction = travel * (1 / max(distance, 0.0001))
            var struck = false
            for k in fighters.indices where fighters[k].alive && fighters[k].fleet != bolt.fleet {
                let found = numen.physics.raySphere(fighters[k].agent.position, 6, bolt.position, direction, distance)
                guard let hit = found.value else { continue }
                struck = true
                fighters[k].health -= bolt.heavy ? 3 : 1
                if fighters[k].health <= 0 {
                    fighters[k].alive = false
                    fighters[k].respawn = 6 + 3 * unit(mixed(fighters[k].seed, steps))
                    addBlast(fighters[k].agent.position, fighters[k].agent.velocity * 0.25, 26, mixed(fighters[k].seed, steps))
                } else {
                    addBlast(hit.point, fighters[k].agent.velocity * 0.8, 5, mixed(fighters[k].seed &+ 9, steps))
                }
                break
            }
            if !struck {
                let owner = 1 - bolt.fleet
                let (centre, _) = capitals[owner]
                let turn = capitalTurn(owner, time)
                let back = turn.conjugate()
                let scale = shieldScale[owner]
                let local = back.rotate(bolt.position - centre)
                let localTravel = back.rotate(travel)
                let origin = v3(local.x / scale.x, local.y / scale.y, local.z / scale.z)
                let stretched = v3(localTravel.x / scale.x, localTravel.y / scale.y, localTravel.z / scale.z)
                let span = numen.length(stretched)
                if span > 0, numen.length(origin) > 1 {
                    let found = numen.physics.raySphere(v3(0, 0, 0), 1, origin, stretched * (1 / span), span)
                    if let hit = found.value {
                        struck = true
                        let slot = hitCount[owner] % 3
                        let record = ShieldHit(local: hit.point, time: time)
                        if hits[owner].count < 3 { hits[owner].append(record) } else { hits[owner][slot] = record }
                        hitCount[owner] += 1
                        let world = centre + turn.rotate(v3(hit.point.x * scale.x, hit.point.y * scale.y, hit.point.z * scale.z))
                        addBlast(world, v3(0, 0, 0), bolt.heavy ? 9 : 6, mixed(UInt32(owner + 77), steps))
                    }
                }
            }
            if !struck {
                bolt.position = bolt.position + travel
                kept.append(bolt)
            }
        }
        bolts = kept
        if bolts.count > 600 { bolts.removeFirst(bolts.count - 600) }
        blasts.removeAll { time - $0.time > 4 }
        steps += 1
    }

    mutating func addBlast(_ position: Vec3, _ drift: Vec3, _ size: Float, _ seed: UInt32) {
        blasts.append(Blast(position: position, drift: drift, time: time, size: size, seed: seed))
        blastCount += 1
    }
}

final class Timeline {
    var battle = Battle()
    var checkpoints: [Int: Battle] = [:]

    func seek(_ seconds: Double) {
        let wanted = max(Int((seconds / Double(step)).rounded(.down)), 0)
        if wanted < battle.steps {
            let key = (wanted / checkpointEvery) * checkpointEvery
            battle = checkpoints[key] ?? Battle()
        }
        while battle.steps < wanted {
            if battle.steps % checkpointEvery == 0 && checkpoints[battle.steps] == nil {
                checkpoints[battle.steps] = battle
            }
            battle.advance()
        }
    }
}

func box(_ size: Vec3, _ albedo: Vec3) -> MeshData { numen.render.box(size, albedo, 0.45) }

func turned(_ axis: Vec3, _ angle: Float) -> numen.Quat { numen.Quat.axisAngle(axis, angle) }

func arrowFighter() -> MeshData {
    var m = MeshData()
    let hull = v3(0.86, 0.88, 0.92), dark = v3(0.32, 0.34, 0.4)
    numen.render.append(&m, box(v3(1.8, 1.3, 7.5), hull), placed(v3(0, 0, 0.5)))
    numen.render.append(&m, numen.render.cone(0.95, 3.4, 12, hull, 0.4), placed(v3(0, 0, -3.25), turned(v3(1, 0, 0), -.pi / 2)))
    numen.render.append(&m, box(v3(1.1, 0.5, 2.0), v3(0.15, 0.3, 0.45)), placed(v3(0, 0.8, -0.6)))
    numen.render.append(&m, numen.render.torus(3.0, 0.28, 32, 8, dark, 0.4), placed(v3(0, 0, 3.0), turned(v3(1, 0, 0), .pi / 2)))
    for side: Float in [-1, 1] {
        numen.render.append(&m, box(v3(2.4, 0.22, 1.6), hull), placed(v3(side * 1.6, 0, 3.0)))
        numen.render.append(&m, numen.render.cylinder(0.45, 2.6, 10, dark, 0.4), placed(v3(side * 0.75, -0.35, 3.6), turned(v3(1, 0, 0), .pi / 2)))
    }
    numen.render.append(&m, box(v3(0.22, 2.4, 1.6), hull), placed(v3(0, 1.4, 3.0)))
    return m
}

func boomFighter() -> MeshData {
    var m = MeshData()
    let hull = v3(0.42, 0.40, 0.38), light = v3(0.7, 0.62, 0.52)
    for side: Float in [-1, 1] {
        numen.render.append(&m, numen.render.cylinder(0.55, 8.5, 10, hull, 0.4), placed(v3(side * 2.1, 0, 0.6), turned(v3(1, 0, 0), .pi / 2)))
        numen.render.append(&m, numen.render.cone(0.55, 1.6, 10, light, 0.4), placed(v3(side * 2.1, 0, -4.4), turned(v3(1, 0, 0), -.pi / 2)))
    }
    numen.render.append(&m, numen.render.sphere(1.25, 14, 10, light, 0.3), placed(v3(0, 0.2, -0.8)))
    numen.render.append(&m, box(v3(4.4, 0.35, 1.4), hull), placed(v3(0, 0, 0.4)))
    numen.render.append(&m, box(v3(6.4, 0.25, 1.8), light), placed(v3(0, 0.1, 4.2)))
    numen.render.append(&m, box(v3(0.25, 1.6, 1.4), hull), placed(v3(0, 0.8, 4.2)))
    return m
}

func spineCarrier() -> MeshData {
    var m = MeshData()
    let hull = v3(0.82, 0.84, 0.88), dark = v3(0.45, 0.47, 0.52)
    numen.render.append(&m, box(v3(46, 44, 560), hull), Transform())
    for z: Float in [-170, -10, 150] {
        numen.render.append(&m, numen.render.torus(96, 13, 64, 12, dark, 0.4), placed(v3(0, 0, z), turned(v3(1, 0, 0), .pi / 2)))
        for k in 0..<4 {
            let a = Float(k) * .pi / 2 + .pi / 4
            numen.render.append(&m, box(v3(8, 80, 8), dark), placed(v3(cos(a) * 52, sin(a) * 52, z), turned(v3(0, 0, 1), a - .pi / 2)))
        }
    }
    numen.render.append(&m, numen.render.sphere(40, 24, 16, hull, 0.35), placed(v3(0, 18, -270)))
    numen.render.append(&m, box(v3(80, 26, 120), dark), placed(v3(0, -36, 40)))
    numen.render.append(&m, box(v3(120, 60, 60), hull), placed(v3(0, 0, 270)))
    for x: Float in [-38, 0, 38] {
        numen.render.append(&m, numen.render.cylinder(17, 40, 18, dark, 0.4), placed(v3(x, 0, 315), turned(v3(1, 0, 0), .pi / 2)))
    }
    for mount in turretMounts[0] {
        numen.render.append(&m, numen.render.cylinder(7, 6, 12, dark, 0.4), placed(mount))
    }
    return m
}

func hammerBarge() -> MeshData {
    var m = MeshData()
    let hull = v3(0.36, 0.34, 0.33), light = v3(0.62, 0.55, 0.46)
    numen.render.append(&m, box(v3(120, 74, 430), hull), Transform())
    numen.render.append(&m, box(v3(230, 54, 76), light), placed(v3(0, 6, -240)))
    numen.render.append(&m, box(v3(10, 96, 170), hull), placed(v3(0, 70, 60)))
    for side: Float in [-1, 1] {
        numen.render.append(&m, numen.render.cylinder(26, 330, 20, light, 0.4), placed(v3(side * 115, -10, 40), turned(v3(1, 0, 0), .pi / 2)))
        for z: Float in [-60, 60, 170] {
            numen.render.append(&m, box(v3(70, 12, 20), hull), placed(v3(side * 80, -10, z)))
        }
        numen.render.append(&m, numen.render.cylinder(20, 20, 18, hull, 0.4), placed(v3(side * 115, -10, 215), turned(v3(1, 0, 0), .pi / 2)))
    }
    numen.render.append(&m, box(v3(90, 50, 40), light), placed(v3(0, 0, 230)))
    for mount in turretMounts[1] {
        numen.render.append(&m, numen.render.cylinder(8, 7, 12, hull, 0.4), placed(mount))
    }
    return m
}

let engineMounts: [[Vec3]] = [[v3(-38, 0, 336), v3(0, 0, 336), v3(38, 0, 336)], [v3(-115, -10, 226), v3(115, -10, 226), v3(0, 0, 252)]]

let scene = Scene()
scene.space.enabled = true
scene.space.ambient = v3(0.05, 0.05, 0.065)
scene.space.light.point = false
scene.space.light.colour = v3(1.0, 0.92, 0.82)
scene.space.light.intensity = 4.2
scene.space.light.discRadius = 0.015
scene.space.light.discBrightness = 30
scene.space.stars.density = 1.1
scene.space.stars.brightness = 1.1
scene.space.stars.seed = 41
scene.space.stars.band = v3(0.2, 0.7, 0.68)
scene.space.stars.bandStrength = 0.6
scene.space.nebula.inner = v3(0.62, 0.20, 0.18)
scene.space.nebula.outer = v3(0.10, 0.14, 0.42)
scene.space.nebula.dust = v3(0.01, 0.006, 0.006)
scene.space.nebula.density = 0.7
scene.space.nebula.scale = 1.3
scene.space.nebula.seed = 13
scene.space.nebula.brightness = 0.2
scene.space.bloom.enabled = true
scene.space.bloom.threshold = 1.0
scene.space.bloom.strength = 0.15
scene.space.flare.strength = 0.4
scene.space.flare.threshold = 3
scene.environment.sun.azimuth = 2.3
scene.environment.sun.elevation = 0.35
scene.environment.shadows.enabled = false
scene.environment.tone.exposure = 1.0

let planet = scene.add(numen.render.icosphere(1, 6, v3(1, 1, 1), 0.8), material: looked(.Planet) {
    $0.primary = v3(0.36, 0.26, 0.20)
    $0.secondary = v3(0.05, 0.12, 0.22)
    $0.accent = v3(0.72, 0.62, 0.5)
    $0.glow = v3(1.0, 0.65, 0.35)
    $0.haze = v3(0.5, 0.6, 0.95)
    $0.scale = 2.6
    $0.seed = 27
    $0.density = 0.5
    $0.detail = 0.8
    $0.emission = 1
    $0.speed = 1
})
let planetCentre = v3(5200, -9000, -21000)
planet.transform = placed(planetCentre, turned(v3(0.3, 1, 0.1), 0.8), v3(12000, 12000, 12000))
planet.castsShadow = false
let air = scene.add(numen.render.icosphere(1, 5, v3(1, 1, 1), 1), material: looked(.Atmosphere) {
    $0.primary = v3(0.45, 0.6, 1.0)
    $0.accent = v3(1.0, 0.5, 0.3)
    $0.reach = 1 / 1.03
    $0.hazeDensity = 8
    $0.emission = 1
})
air.transform = placed(planetCentre, numen.Quat(), v3(12360, 12360, 12360))
air.castsShadow = false

func plating(_ fleet: Int, _ scale: Float, _ seed: Float) -> Material {
    looked(.Machine) {
        $0.primary = fleet == 0 ? v3(0.62, 0.64, 0.68) : v3(0.42, 0.38, 0.35)
        $0.secondary = fleet == 0 ? v3(0.4, 0.44, 0.5) : v3(0.55, 0.42, 0.3)
        $0.accent = fleetColours[fleet]
        $0.glow = fleet == 0 ? v3(0.7, 0.9, 1.0) : v3(1.0, 0.7, 0.4)
        $0.emission = 2.4
        $0.scale = scale
        $0.seed = seed
        $0.density = 0.6
        $0.speed = 1
    }
}

let capitals = [scene.add(spineCarrier(), material: plating(0, 0.16, 4)), scene.add(hammerBarge(), material: plating(1, 0.16, 9))]
var shields: [[Mesh]] = [[], []]
for fleet in 0..<2 {
    for layer in 0..<3 {
        let shell = scene.add(numen.render.icosphere(1, 4, v3(1, 1, 1), 1), material: looked(.Shield) {
            $0.primary = fleetColours[fleet]
            $0.emission = 1.0
            $0.scale = 9
            $0.seed = Float(fleet * 3 + layer)
            $0.density = layer == 0 ? 1 : 0
            $0.speed = 1.6
            $0.start = -1000
            $0.life = 1.8
        })
        shell.castsShadow = false
        shields[fleet].append(shell)
    }
}

let fighterShapes = [arrowFighter(), boomFighter()]
var fighterMeshes: [Mesh] = []
for fleet in 0..<2 {
    for k in 0..<perFleet {
        let mesh = scene.add(fighterShapes[fleet], material: plating(fleet, 0.7, Float(k)))
        mesh.castsShadow = false
        fighterMeshes.append(mesh)
    }
}

func streaks(_ strength: Float) -> Material { looked(.Streak) { $0.emission = strength } }
let boltMeshes = [scene.add(MeshData(), material: streaks(1)), scene.add(MeshData(), material: streaks(1))]
let trailMeshes = [scene.add(MeshData(), material: streaks(1)), scene.add(MeshData(), material: streaks(1))]
let glowMesh = scene.add(MeshData(), material: looked(.Glow) { $0.emission = 1 })
let debrisMesh = scene.add(MeshData(), material: looked(.Emissive) { $0.emission = 0 })
for mesh in boltMeshes + trailMeshes + [glowMesh, debrisMesh] { mesh.castsShadow = false }

let blastPool = 20
var blastMeshes: [Mesh] = []
for k in 0..<blastPool {
    let mesh = scene.add(numen.render.sprites(150, UInt32(k * 13 + 1), 1, v3(1, 1, 1)), material: looked(.Particles) {
        $0.primary = v3(1.0, 0.55, 0.2)
        $0.secondary = v3(0.25, 0.08, 0.05)
        $0.accent = v3(1.0, 0.95, 0.8)
        $0.emission = 3
        $0.start = -1000
        $0.life = 2.2
        $0.reach = 1
    })
    mesh.castsShadow = false
    mesh.visible = false
    blastMeshes.append(mesh)
}
let shard = box(v3(1.6, 0.4, 1.0), v3(0.5, 0.48, 0.46))

let timeline = Timeline()

func shown(_ f: Fighter, _ alpha: Float) -> Vec3 { f.previous + (f.agent.position - f.previous) * alpha }

func heading(_ f: Fighter) -> Vec3 { numen.normalize(f.agent.velocity + v3(0, 0, -0.0001)) }

func hero(_ battle: Battle, _ shot: Int) -> Int {
    let count = battle.fighters.count
    for k in 0..<count {
        let index = (shot * 7 + k * 5) % count
        if battle.fighters[index].alive && battle.fighters[index].engaged { return index }
    }
    return 0
}

scene.camera.nearPlane = 0.6
scene.camera.farPlane = 90000
scene.camera.verticalFov = 0.95
var rig = scene.camera

scene.update = { scene in
    timeline.seek(scene.time)
    let battle = timeline.battle
    let t = Float(scene.time)
    let alpha = min(max((t - battle.time) / step + 1, 0), 1)
    for fleet in 0..<2 {
        let (centre, _) = capitalPlace(fleet, t)
        let turn = capitalTurn(fleet, t)
        capitals[fleet].transform = placed(centre, turn)
        for (layer, shell) in shields[fleet].enumerated() {
            shell.transform = placed(centre, turn, shieldScale[fleet])
            if layer < battle.hits[fleet].count {
                let hit = battle.hits[fleet][layer]
                shell.material.look.point = hit.local
                shell.material.look.start = hit.time
            }
        }
    }
    var glows = MeshData()
    var trails = [MeshData(), MeshData()]
    for (index, f) in battle.fighters.enumerated() {
        let mesh = fighterMeshes[index]
        mesh.visible = f.alive
        guard f.alive else { continue }
        let at = shown(f, alpha)
        let forward = heading(f)
        mesh.transform = placed(at, numen.navigation.orientation(forward, f.up))
        let tail = at + forward * (f.fleet == 0 ? 4.8 : 4.6)
        numen.render.addBillboard(&glows, tail, f.fleet == 0 ? 2.6 : 2.2, fleetColours[f.fleet] * 3, 0)
        if f.trailCount > 1 {
            var points = numen.render.Path()
            points.push_back(tail)
            for k in 0..<f.trailCount {
                points.push_back(f.trail[(f.trailHead - 1 - k + trailLength * 2) % trailLength])
            }
            numen.render.addRibbon(&trails[f.fleet], points, 0.9, fleetColours[f.fleet] * 0.7, 1.4)
        }
    }
    for fleet in 0..<2 {
        let (centre, _) = capitalPlace(fleet, t)
        let turn = capitalTurn(fleet, t)
        for mount in engineMounts[fleet] {
            numen.render.addBillboard(&glows, centre + turn.rotate(mount + v3(0, 0, 6)), 34, fleetColours[fleet] * 2.4, 0)
        }
        trailMeshes[fleet].replace(trails[fleet])
    }
    var bolts = [MeshData(), MeshData()]
    let lag = (alpha - 1) * step
    for bolt in battle.bolts {
        let head = bolt.position + bolt.velocity * lag
        let direction = numen.normalize(bolt.velocity)
        let length: Float = bolt.heavy ? 26 : 16
        numen.render.addStreak(&bolts[bolt.fleet], head - direction * length, head, bolt.heavy ? 2.2 : 1.3, boltColours[bolt.fleet], bolt.heavy ? 5 : 4)
    }
    boltMeshes[0].replace(bolts[0])
    boltMeshes[1].replace(bolts[1])
    var debris = MeshData()
    for mesh in blastMeshes { mesh.visible = false }
    for (k, blast) in battle.blasts.enumerated() {
        let age = t - blast.time
        guard age >= 0 else { continue }
        let slot = (battle.blastCount - battle.blasts.count + k) % blastPool
        let mesh = blastMeshes[slot]
        mesh.visible = age < 2.6
        mesh.transform = placed(blast.position + blast.drift * age, numen.Quat(), v3(1, 1, 1) * (blast.size * 0.35))
        mesh.material.look.start = blast.time
        mesh.material.look.reach = 2.8
        let flash = exp(-age * 5)
        if flash > 0.01 {
            numen.render.addBillboard(&glows, blast.position + blast.drift * age, blast.size * (1.2 + age * 2), v3(1.0, 0.8, 0.55) * (6 * flash), 0)
        }
        if blast.size > 20 {
            for piece in 0..<10 {
                let h = mixed(blast.seed, piece)
                let direction = numen.normalize(v3(unit(h) - 0.5, unit(h &+ 1) - 0.5, unit(h &+ 2) - 0.5))
                let speed = 18 + 40 * unit(h &+ 3)
                let spin = turned(numen.normalize(v3(unit(h &+ 4) - 0.5, 1, unit(h &+ 5) - 0.5)), age * (2 + 6 * unit(h &+ 6)))
                let size = 0.6 + 1.4 * unit(h &+ 7)
                numen.render.append(&debris, shard, placed(blast.position + (blast.drift + direction * speed) * age, spin, v3(size, size, size)))
            }
        }
    }
    debrisMesh.replace(debris)
    glowMesh.replace(glows)

    let shotLength: Float = 8
    let shot = Int(t / shotLength)
    let within = t - Float(shot) * shotLength
    let kind = shot % 4
    let star = battle.fighters[hero(battle, shot)]
    let at = shown(star, alpha)
    let forward = heading(star)
    let frame = numen.navigation.frame(forward, star.up)
    switch kind {
    case 1:
        let a = 0.4 + t * 0.03
        rig.position = v3(cos(a) * 1650, 380 + 120 * sin(t * 0.05), sin(a) * 1650)
        rig.target = v3(0, 0, 0)
        rig.verticalFov = 0.8
    case 2:
        rig.position = at - forward * 26 + frame.up * 6 + frame.right * 7
        if star.target >= 0 && battle.fighters[star.target].alive {
            rig.target = shown(battle.fighters[star.target], alpha)
        } else {
            rig.target = at + forward * 80
        }
        rig.verticalFov = 0.9
    case 3:
        let (centre, _) = capitalPlace(1 - star.fleet, t)
        rig.position = centre + v3(0, 160 + within * 4, 0) + numen.normalize(at - centre) * 520
        rig.target = at
        rig.verticalFov = 0.75
    default:
        rig.position = at - forward * 30 + frame.up * 8
        rig.target = at + forward * 70
        rig.verticalFov = 1.0
    }
}
scene.cameraRig = { _ in rig }

let sound = Soundtrack()
sound.endless("space", volume: 0.18) { numen.audio.drone(sound.rate, 16, 41, $0) }
sound.music(sound.mood(.Action, root: 50, minor: true, tempo: 132, bars: 16, energy: 0.75, seed: 11), volume: 0.22)
sound.variants("zap", count: 10, voices: 10) { numen.audio.zap(sound.rate, $0) }
sound.variants("cannon", count: 10, voices: 6) { numen.audio.blast(sound.rate, 0.5, $0) }
sound.variants("blast", count: 10, voices: 6) { numen.audio.blast(sound.rate, 1.2, $0) }
sound.store("engine", numen.audio.engine(sound.rate, 6, 1, 8), voices: 4)
for fleet in 0..<2 {
    sound.endless("capital\(fleet)", takes: 2, volume: 0.6, fade: 3, drift: 0.15, bus: "effects", at: capitals[fleet].transform.position, near: 120, far: 3000) {
        numen.audio.hum(sound.rate, 10, 46, $0)
    }
}
for k in 0..<4 { sound.emit("engine", at: v3(0, 0, 0), volume: 0, loop: true, near: 10, far: 400, key: "engine\(k)") }
var heardShots = -1
var heardBlasts = -1
sound.follow(scene) { scene in
    let battle = timeline.battle
    let view = scene.view
    for fleet in 0..<2 { sound.move("capital\(fleet)", to: capitals[fleet].transform.position) }
    let near = battle.fighters.enumerated().filter { $0.element.alive }
        .sorted { numen.length($0.element.agent.position - view.position) < numen.length($1.element.agent.position - view.position) }
    for k in 0..<4 {
        if k < near.count {
            let f = near[k].element
            sound.move("engine\(k)", to: f.agent.position)
            sound.level("engine\(k)", 0.5)
            sound.pitch("engine\(k)", 0.9 + 0.004 * numen.length(f.agent.velocity))
        } else {
            sound.level("engine\(k)", 0)
        }
    }
    if heardShots < 0 || battle.shots < heardShots { heardShots = battle.shots }
    let newShots = min(battle.shots - heardShots, battle.fired.count, 4)
    for shot in battle.fired.suffix(newShots) {
        sound.call(shot.heavy ? "cannon" : "zap", at: shot.position, volume: shot.heavy ? 0.7 : 0.45, near: shot.heavy ? 40 : 12, far: shot.heavy ? 2500 : 700)
    }
    heardShots = battle.shots
    if heardBlasts < 0 || battle.blastCount < heardBlasts { heardBlasts = battle.blastCount }
    let newBlasts = min(battle.blastCount - heardBlasts, battle.blasts.count, 3)
    for blast in battle.blasts.suffix(newBlasts) {
        sound.call("blast", at: blast.position, volume: min(0.5 + blast.size * 0.02, 1), near: 30, far: 3000)
    }
    heardBlasts = battle.blastCount
}

let host = Host(title: "Star Battle - Open Numen", scene: scene)
sound.attach(to: host)
let viewer = Viewer(scene, host: host)
host.run()
