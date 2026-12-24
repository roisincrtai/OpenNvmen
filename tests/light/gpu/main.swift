import AppKit
import Foundation
import Metal
import NumenLight
import NumenLightCore
import OpenGL.GL3

var checks = 0
var failures = 0

func check(_ condition: Bool, _ description: String) {
    checks += 1
    if !condition {
        failures += 1
        FileHandle.standardError.write("FAILED: \(description)\n".data(using: .utf8)!)
    }
}

func say(_ text: String) {
    print("  " + text)
    fflush(stdout)
}

struct Random {
    var state: UInt64
    mutating func next() -> Float {
        state = state &* 6364136223846793005 &+ 1442695040888963407
        return Float((state >> 40) & 0xffffff) / Float(1 << 24)
    }
}

func randomRays(_ count: Int, seed: UInt64, centre: (Float, Float, Float), spread: Float, any: Bool = false) -> [Float] {
    var random = Random(state: seed)
    var rays = [Float]()
    rays.reserveCapacity(count * 8)
    for _ in 0..<count {
        var d: (Float, Float, Float)
        var l: Float
        repeat {
            d = (random.next() * 2 - 1, random.next() * 2 - 1, random.next() * 2 - 1)
            l = d.0 * d.0 + d.1 * d.1 + d.2 * d.2
        } while l > 1 || l < 1e-3
        l = l.squareRoot()
        rays += [centre.0 + (random.next() * 2 - 1) * spread, centre.1 + (random.next() * 2 - 1) * spread, centre.2 + (random.next() * 2 - 1) * spread, 1e30,
                 d.0 / l, d.1 / l, d.2 / l, any ? 1 : 0]
    }
    return rays
}

struct Agreement {
    var rays = 0
    var hitAgree = 0
    var identical = 0
    var explained = 0
    var edges = 0
    var settled: Bool { identical + explained + edges == rays }
}

func onEdge(_ h: [Float], _ i: Int) -> Bool {
    let u = h[i * 8 + 4], v = h[i * 8 + 5]
    return min(u, min(v, 1 - u - v)) < 2e-4
}

func compare(_ a: [Float], _ b: [Float], tolerance: Float) -> Agreement {
    var out = Agreement()
    let count = min(a.count, b.count) / 8
    out.rays = count
    for i in 0..<count {
        let ta = a[i * 8], tb = b[i * 8]
        let hitA = a[i * 8 + 1] >= 0, hitB = b[i * 8 + 1] >= 0
        if hitA == hitB { out.hitAgree += 1 }
        if !hitA && !hitB {
            out.identical += 1
            continue
        }
        let grazing = (hitA && onEdge(a, i)) || (hitB && onEdge(b, i))
        guard hitA && hitB else {
            if grazing { out.edges += 1 }
            continue
        }
        let same = a[i * 8 + 1] == b[i * 8 + 1] && a[i * 8 + 2] == b[i * 8 + 2]
        let close = abs(ta - tb) <= tolerance * max(1, abs(tb))
        let near = abs(ta - tb) <= 10 * tolerance * max(1, abs(tb))
        if same && near { out.identical += 1 } else if close { out.explained += 1 } else if grazing { out.edges += 1 }
    }
    return out
}

func meanError(_ a: [Float], _ b: [Float], ceiling: Float = .infinity) -> Double {
    var sum = 0.0
    var n = 0
    for i in stride(from: 0, to: min(a.count, b.count), by: 4) {
        for k in 0..<3 {
            sum += Double(abs(min(a[i + k], ceiling) - min(b[i + k], ceiling)))
            n += 1
        }
    }
    return n > 0 ? sum / Double(n) : .infinity
}

func cornell(_ glass: Bool, size: Int, samples: Int, seed: UInt32) -> World {
    var world = numen.light.cornellWorld(glass, Int32(size), Int32(size))
    world.settings.mode = .Path
    world.settings.samplesPerFrame = Int32(samples)
    world.settings.maxBounces = 8
    world.settings.denoise = false
    world.settings.seed = seed
    world.commit()
    return world
}

protocol Backend {
    var name: String { get }
    func render(_ world: World) -> Double
    func linear() -> [Float]
    func trace(_ world: World, _ rays: [Float]) -> ([Float], Double)
    func traceScene(_ world: World, width: Int, height: Int) -> Double
    func read(_ name: String) -> [Float]
}

final class MetalBackend: Backend {
    let light: MetalLight
    let hardware: Bool
    var name: String { hardware ? "Metal hardware" : "Metal tree walk" }
    init(_ light: MetalLight, hardware: Bool) {
        self.light = light
        self.hardware = hardware
    }
    func render(_ world: World) -> Double {
        light.hardware = hardware
        let started = Date()
        light.render(world)
        return Date().timeIntervalSince(started) * 1000
    }
    func linear() -> [Float] { light.readLinear() }
    func trace(_ world: World, _ rays: [Float]) -> ([Float], Double) { light.trace(world, rays: rays, hardware: hardware) }
    func traceScene(_ world: World, width: Int, height: Int) -> Double {
        light.hardware = hardware
        guard let commands = light.queue.makeCommandBuffer() else { return 0 }
        let started = Date()
        _ = light.encodeTrace(world, commands: commands, fullWidth: width, fullHeight: height, environment: nil)
        commands.commit()
        commands.waitUntilCompleted()
        return Date().timeIntervalSince(started) * 1000
    }
    func read(_ name: String) -> [Float] { light.readTexture(name) }
}

final class OpenGLBackend: Backend {
    let light: OpenGLLight
    var name: String { "OpenGL" }
    init(_ light: OpenGLLight) { self.light = light }
    func render(_ world: World) -> Double {
        light.render(world, wait: true)
        return light.milliseconds
    }
    func linear() -> [Float] { light.read() }
    func trace(_ world: World, _ rays: [Float]) -> ([Float], Double) { light.trace(world, rays: rays) }
    func traceScene(_ world: World, width: Int, height: Int) -> Double {
        let started = Date()
        _ = light.traceScene(world, fullWidth: width, fullHeight: height, environment: 0)
        glFinish()
        return Date().timeIntervalSince(started) * 1000
    }
    func read(_ name: String) -> [Float] { light.read(name) }
}

func traceTests(_ backends: [Backend]) {
    var scattered = numen.light.scatterWorld(17)
    scattered.commit()
    let scatterRays = randomRays(200_000, seed: 9, centre: (0, 0, 0), spread: 6)
    var scatterHits: [String: [Float]] = [:]
    for backend in backends {
        let (hits, _) = backend.trace(scattered, scatterRays)
        scatterHits[backend.name] = hits
    }
    let scatterReference = scatterRays.withUnsafeBufferPointer { Array(numen.light.traceBatch(scattered, $0.baseAddress, scatterRays.count / 8)) }
    for backend in backends {
        let a = compare(scatterHits[backend.name]!, scatterReference, tolerance: 1e-4)
        say("\(backend.name) against the processor among 60 moving instances: identical \(a.identical) of \(a.rays), equal-distance ties \(a.explained), edge grazes \(a.edges)")
        check(a.settled, "\(backend.name) finds the processor's hits among scattered instances, but for rays grazing an edge")
        check(a.identical >= a.rays - a.rays / 5000, "\(backend.name) hits the processor's very triangle but for edge ties")
    }
    if let hw = scatterHits["Metal hardware"], let sw = scatterHits["Metal tree walk"] {
        let a = compare(hw, sw, tolerance: 1e-4)
        say("Metal hardware against Metal tree walk among scattered instances: identical \(a.identical) of \(a.rays), equal-distance ties \(a.explained), edge grazes \(a.edges)")
        check(a.settled, "hardware and tree walk find identical hits, but for rays grazing an edge")
        check(a.identical >= a.rays - a.rays / 5000, "hardware and tree walk hit identical triangles but for edge ties")
    }
    var world = numen.light.cornellWorld(true, 64, 64)
    world.commit()
    let rays = randomRays(200_000, seed: 3, centre: (0, 1, 0), spread: 0.95)
    let reference = rays.withUnsafeBufferPointer { Array(numen.light.traceBatch(world, $0.baseAddress, rays.count / 8)) }
    var results: [String: [Float]] = [:]
    for backend in backends {
        let (hits, _) = backend.trace(world, rays)
        results[backend.name] = hits
        let a = compare(hits, reference, tolerance: 1e-4)
        say("\(backend.name) against the processor in the Cornell box: \(a.rays) rays, identical \(a.identical), ties on touching faces \(a.explained), edge grazes \(a.edges)")
        check(a.settled, "\(backend.name) finds the processor's hit distance on every ray but edge grazes")
        let anyRays = randomRays(50_000, seed: 4, centre: (0, 1, 0), spread: 0.95, any: true).enumerated().map { $0.offset % 8 == 3 ? Float(0.6) : $0.element }
        let anyReference = anyRays.withUnsafeBufferPointer { Array(numen.light.traceBatch(world, $0.baseAddress, anyRays.count / 8)) }
        let (anyHits, _) = backend.trace(world, anyRays)
        var agree = 0
        for i in 0..<(anyRays.count / 8) where (anyHits[i * 8] > 0.5) == (anyReference[i * 8] > 0.5) { agree += 1 }
        say("\(backend.name) any-hit within 0.6: \(agree) of \(anyRays.count / 8) agree")
        check(agree >= anyRays.count / 8 - 25, "\(backend.name) any-hit agrees with the processor")
    }
    if let hw = results["Metal hardware"], let sw = results["Metal tree walk"] {
        let a = compare(hw, sw, tolerance: 1e-4)
        say("Metal hardware against Metal tree walk in the Cornell box: identical \(a.identical) of \(a.rays), ties on touching faces \(a.explained), edge grazes \(a.edges)")
        check(a.settled, "hardware and tree walk find identical hit distances in the Cornell box")
    }
    let big = randomRays(1_000_000, seed: 5, centre: (0, 1, 0), spread: 0.95)
    for backend in backends {
        _ = backend.trace(world, Array(big.prefix(8 * 1000)))
        let (_, ms) = backend.trace(world, big)
        say(String(format: "%@: %.0f million rays a second (1M random closest-hit rays in %.1f ms)", backend.name, 1000.0 / ms, ms))
        check(ms > 0, "\(backend.name) traces a million rays")
    }
}

func pictureTests(_ backends: [Backend]) {
    let size = 96
    var reference = cornell(true, size: size, samples: 64, seed: 0)
    let referenceImage = Array(numen.light.referenceFrames(&reference, 16))
    say(String(format: "processor reference: Cornell box with glass, %dx%d at 1024 samples, %.0f ms, %.1f million rays a second", size, size,
               numen.light.referenceMilliseconds(), Double(numen.light.referenceRays()) / numen.light.referenceMilliseconds() / 1000))
    var same = cornell(true, size: size, samples: 16, seed: 0)
    let sameImage = Array(numen.light.referenceFrames(&same, 1))
    for backend in backends {
        var world = cornell(true, size: size, samples: 16, seed: 0)
        _ = backend.render(world)
        let sameError = meanError(backend.linear(), sameImage)
        var errors: [Double] = []
        world = cornell(true, size: size, samples: 64, seed: 7)
        var ms = 0.0
        for frame in 0..<16 {
            if frame > 0 {
                world.advance()
                world.commit()
            }
            ms += backend.render(world)
            if frame == 0 || frame == 15 { errors.append(meanError(backend.linear(), referenceImage)) }
        }
        say(String(format: "%@: same samples as the processor, mean error %.5f; other samples, error at 64 and 1024 samples %.5f %.5f (%.0f ms)",
                   backend.name, sameError, errors[0], errors[1], ms))
        check(sameError < 0.004, "\(backend.name) draws the processor's picture from the same samples")
        check(errors[1] < 0.006, "\(backend.name) converges to the processor reference within a mean error of 0.006")
        check(errors[1] < errors[0] * 0.5, "\(backend.name) error falls as samples accumulate")
    }
    for mode in [numen.light.Mode.Raster, .Hybrid] {
        var world = numen.light.cornellWorld(false, Int32(size), Int32(size))
        world.points.push_back(numen.light.PointLight(position: numen.Vec3(x: 0.3, y: 1.6, z: 0.4), colour: numen.Vec3(x: 1, y: 0.9, z: 0.7), intensity: 1.5,
                                                      radius: 0.05))
        world.settings.mode = mode
        world.settings.denoise = false
        world.commit()
        let cpu = Array(numen.light.referenceFrames(&world, 1))
        for backend in backends {
            _ = backend.render(world)
            let error = meanError(backend.linear(), cpu)
            say(String(format: "%@ %@ mode against the processor: mean error %.5f", backend.name, mode == .Raster ? "raster" : "hybrid", error))
            check(error < 0.002, "\(backend.name) \(mode == .Raster ? "raster" : "hybrid") mode matches the processor within 0.002")
        }
    }
}

func denoiserTests(_ backends: [Backend]) {
    let size = 96
    for mode in [numen.light.Mode.Path, .Hybrid] {
        func make() -> World {
            var world = numen.light.cornellWorld(true, Int32(size), Int32(size))
            world.settings.mode = mode
            world.settings.samplesPerFrame = 1
            world.settings.denoise = true
            world.commit()
            return world
        }
        var reference = make()
        let cpu = Array(numen.light.referenceFrames(&reference, 4))
        var noisy = make()
        noisy.settings.denoise = false
        noisy.commit()
        let raw = Array(numen.light.referenceFrames(&noisy, 4))
        let name = mode == .Path ? "path" : "hybrid"
        for backend in backends {
            var world = make()
            for frame in 0..<4 {
                if frame > 0 {
                    world.advance()
                    world.commit()
                }
                _ = backend.render(world)
            }
            let error = meanError(backend.linear(), cpu)
            say(String(format: "%@ %@ mode, denoised over four frames, against the processor's denoiser: mean error %.5f (the noisy input differs from it by %.5f)",
                       backend.name, name, error, meanError(raw, cpu)))
            check(error < 0.003, "\(backend.name) denoises \(name) mode as the processor does")
        }
    }
}

func showWorld(_ scene: String, _ w: Int, _ h: Int, _ seconds: Double) -> World {
    scene == "palace" ? numen.light.palaceWorld(Int32(w), Int32(h), seconds) : numen.light.pharaohWorld(Int32(w), Int32(h), seconds)
}

func showTests(_ backends: [Backend], _ scene: String, _ seconds: Double) {
    let w = 256, h = 144
    for mode in [numen.light.Mode.Raster, .Hybrid, .Path] {
        let name = mode == .Raster ? "raster" : mode == .Hybrid ? "hybrid" : "path"
        func make() -> World {
            var world = showWorld(scene, w, h, seconds)
            world.settings.mode = mode
            world.settings.samplesPerFrame = mode == .Path ? 16 : 4
            world.settings.denoise = false
            world.commit()
            return world
        }
        var reference = make()
        let started = Date()
        let cpu = Array(numen.light.referenceFrames(&reference, 1))
        let cpuMs = Date().timeIntervalSince(started) * 1000
        for backend in backends {
            let world = make()
            _ = backend.render(world)
            let gpu = backend.linear()
            let ceiling = 4 / max(world.settings.exposure, 0.25)
            let error = meanError(gpu, cpu, ceiling: ceiling)
            var mean = 0.0
            for i in stride(from: 0, to: cpu.count, by: 4) { mean += Double(cpu[i] + cpu[i + 1] + cpu[i + 2]) / 3 }
            mean /= Double(w * h)
            say(String(format: "%@ %@ on %@ against the processor (%.0f ms): mean error %.5f, mean brightness %.3f", scene, name, backend.name, cpuMs, error, mean))
            check(error < (mode == .Raster ? 0.01 : mode == .Hybrid ? 0.025 : 0.04) * max(mean, 0.05), "\(backend.name) draws the \(scene) in \(name) mode as the processor does")
            if let folder = ProcessInfo.processInfo.environment["LIGHT_DUMP"] {
                cpu.withUnsafeBytes { try? Data($0).write(to: URL(fileURLWithPath: "\(folder)/\(scene)_\(Int(seconds))_\(name)_processor.raw")) }
                gpu.withUnsafeBytes { try? Data($0).write(to: URL(fileURLWithPath: "\(folder)/\(scene)_\(Int(seconds))_\(name)_\(backend.name.replacingOccurrences(of: " ", with: "_")).raw")) }
            }
        }
    }
}

func means(_ image: [Float], _ mask: [Bool]) -> [Double] {
    var sum = [0.0, 0.0, 0.0, 0.0]
    var n = 0.0
    for (i, on) in mask.enumerated() where on && i * 4 + 3 < image.count {
        for k in 0..<4 { sum[k] += Double(image[i * 4 + k]) }
        n += 1
    }
    return sum.map { $0 / max(n, 1) }
}

func sceneTraceTests(_ backends: [Backend], _ scene: String, _ seconds: Double, sunlit: Bool) {
    let w = 160, h = 90
    func make(_ denoise: Bool) -> World {
        var world = showWorld(scene, w, h, seconds)
        world.settings.shadows = true
        world.settings.occlusion = true
        world.settings.indirect = true
        world.settings.reflections = true
        world.settings.occlusionRadius = 1.5
        world.settings.denoise = denoise
        world.commit()
        return world
    }
    let reference = make(false)
    var shade = [Float](), indirect = [Float](), weights = [Float](), mask = [Bool]()
    for y in 0..<h {
        for x in 0..<w {
            let t = numen.light.traceSample(reference, Int32(x), Int32(y), 0)
            shade += [t.shade.x, t.shade.y, t.shade.z, t.shade.w]
            indirect += [t.indirect.x, t.indirect.y, t.indirect.z, t.indirect.w]
            weights += [t.weights.x, t.weights.y, t.weights.z, t.weights.w]
            mask.append(t.surface)
        }
    }
    let cpuShade = means(shade, mask), cpuIndirect = means(indirect, mask), cpuWeights = means(weights, mask)
    check(sunlit == (cpuShade[0] > 0.05), "the processor finds the \(scene) view at \(Int(seconds)) s \(sunlit ? "in" : "out of") the sun")
    say(String(format: "%@ traced passes on the processor: sun %.3f, lamps %.3f, occlusion %.3f, indirect %.3f, reflection weight %.3f", scene,
               cpuShade[0], cpuShade[1], cpuShade[2], (cpuIndirect[0] + cpuIndirect[1] + cpuIndirect[2]) / 3, cpuWeights[0]))
    for backend in backends {
        let world = make(false)
        _ = backend.traceScene(world, width: w, height: h)
        let gpuShade = means(backend.read("t.shade"), mask), gpuIndirect = means(backend.read("t.indirect"), mask)
        let gpuWeights = means(backend.read("t.weights"), mask)
        say(String(format: "%@ traced passes on %@: sun %.3f, lamps %.3f, occlusion %.3f, indirect %.3f, reflection weight %.3f", scene, backend.name,
                   gpuShade[0], gpuShade[1], gpuShade[2], (gpuIndirect[0] + gpuIndirect[1] + gpuIndirect[2]) / 3, gpuWeights[0]))
        for (k, label) in ["sun shadows", "lamp shadows", "occlusion"].enumerated() {
            check(abs(gpuShade[k] - cpuShade[k]) < 0.03, "\(backend.name) traces \(scene) \(label) as the processor does")
        }
        check(abs(gpuWeights[0] - cpuWeights[0]) < 0.02, "\(backend.name) weighs \(scene) reflections as the processor does")
        let ratio = (gpuIndirect[0] + gpuIndirect[1] + gpuIndirect[2]) / max(cpuIndirect[0] + cpuIndirect[1] + cpuIndirect[2], 1e-6)
        check(ratio > 0.6 && ratio < 1.7, "\(backend.name) gathers \(scene) indirect light close to the processor, with its own irradiance cache")
        var split = make(false)
        let opengl = backend.name.contains("OpenGL")
        split.settings.indirectEvery = opengl ? 4 : 2
        split.settings.reflectionEvery = 2
        split.settings.occlusionEvery = opengl ? 4 : 2
        split.commit()
        _ = backend.traceScene(split, width: w, height: h)
        let splitShade = means(backend.read("t.shade"), mask), splitIndirect = means(backend.read("t.indirect"), mask)
        let splitReflection = backend.read("t.reflection")
        say(String(format: "%@ traced passes on %@ with rays taking turns between neighbours: occlusion %.3f, indirect %.3f", scene, backend.name,
                   splitShade[2], (splitIndirect[0] + splitIndirect[1] + splitIndirect[2]) / 3))
        check(abs(splitShade[2] - cpuShade[2]) < 0.05, "\(backend.name) fills \(scene) occlusion between pixels that take turns as the processor traces it")
        let splitRatio = (splitIndirect[0] + splitIndirect[1] + splitIndirect[2]) / max(cpuIndirect[0] + cpuIndirect[1] + cpuIndirect[2], 1e-6)
        check(splitRatio > 0.6 && splitRatio < 1.7, "\(backend.name) fills \(scene) indirect light between pixels that take turns close to the processor")
        check(splitReflection.allSatisfy { $0.isFinite } && stride(from: 3, to: splitReflection.count, by: 4).allSatisfy { splitReflection[$0] == 1 },
              "\(backend.name) leaves no \(scene) pixel without a reflection after the fill")
        var denoised = make(true)
        for frame in 0..<6 {
            if frame > 0 {
                denoised.advance()
                denoised.commit()
            }
            _ = backend.traceScene(denoised, width: w * 2, height: h * 2)
        }
        let full = backend.read("out.shade")
        check(full.count == w * h * 16, "\(backend.name) resolves the traced passes to the full picture size")
        check(full.allSatisfy { $0.isFinite } && backend.read("out.indirect").allSatisfy { $0.isFinite } && backend.read("out.reflection").allSatisfy { $0.isFinite },
              "\(backend.name) resolves finite traced passes")
        var lit = 0.0
        for i in stride(from: 0, to: full.count, by: 4) { lit += Double(full[i]) }
        lit /= Double(max(full.count / 4, 1))
        say(String(format: "%@ resolved sun visibility on %@ after six frames: %.3f", scene, backend.name, lit))
        if sunlit {
            check(lit > 0.02, "\(backend.name) resolves a sunlit \(scene)")
        } else {
            check(lit < 0.1, "\(backend.name) resolves the \(scene) view the processor finds out of the sun without letting sunlight in")
        }
        for sceneSettings in [false, true] {
            let low = sceneSettings && opengl ? (320, 180) : (640, 360)
            var timed = showWorld(scene, low.0, low.1, seconds)
            timed.settings.shadows = true
            timed.settings.occlusion = true
            timed.settings.indirect = true
            timed.settings.reflections = true
            if sceneSettings {
                timed.settings.probeInterval = opengl ? 8 : 4
                timed.settings.indirectEvery = opengl ? 4 : 2
                timed.settings.reflectionEvery = 2
                timed.settings.occlusionEvery = opengl ? 4 : 2
            }
            timed.commit()
            var best = Double.infinity
            for frame in 0..<10 {
                if frame > 0 {
                    timed.advance()
                    timed.commit()
                }
                let ms = backend.traceScene(timed, width: 1280, height: 720)
                if frame >= 2 { best = min(best, ms) }
            }
            say(String(format: "%@ traced passes for 1280x720 (traced at %dx%d%@) on %@: %.1f ms a frame at best", scene, low.0, low.1,
                       sceneSettings ? ", with the scene tracing settings" : ", every probe and every pixel each frame", backend.name, best))
        }
    }
}

func frameTimes(_ backends: [Backend], _ scene: String) {
    for (mode, denoise) in [(numen.light.Mode.Raster, true), (.Hybrid, true), (.Hybrid, false), (.Path, true)] {
        let name = mode == .Raster ? "raster" : mode == .Hybrid ? (denoise ? "hybrid" : "hybrid without the denoiser") : "path"
        for backend in backends {
            var world = showWorld(scene, 1280, 720, 20)
            world.settings.mode = mode
            world.settings.denoise = denoise
            world.settings.samplesPerFrame = 1
            world.commit()
            var best = Double.infinity
            for frame in 0..<12 {
                if frame > 0 {
                    world.advance()
                    world.commit()
                }
                let ms = backend.render(world)
                if frame >= 2 { best = min(best, ms) }
            }
            say(String(format: "%@ %@ at 1280x720 on %@: %.1f ms a frame at best", scene, name, backend.name, best))
        }
    }
}

let which = CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : "metal"
var backends: [Backend] = []
if which == "metal" {
    guard let light = MetalLight() else {
        check(false, "Metal light starts")
        exit(1)
    }
    say("Metal device \(light.device.name), hardware ray tracing \(light.hardwareSupported ? "available" : "not available")")
    if light.hardwareSupported { backends.append(MetalBackend(light, hardware: true)) }
    backends.append(MetalBackend(light, hardware: false))
    check(light.hardwareSupported || !light.device.supportsRaytracing, "hardware ray tracing is used where the GPU has it")
} else {
    let attributes: [Int] = [NSOpenGLPFAOpenGLProfile, NSOpenGLProfileVersion4_1Core, NSOpenGLPFAColorSize, 24, NSOpenGLPFAAlphaSize, 8,
                             NSOpenGLPFAAccelerated, 0]
    guard let format = NSOpenGLPixelFormat(attributes: attributes.map { NSOpenGLPixelFormatAttribute($0) }),
          let context = NSOpenGLContext(format: format, share: nil) else {
        check(false, "an OpenGL 4.1 context starts")
        exit(1)
    }
    context.makeCurrentContext()
    guard let light = OpenGLLight() else {
        check(false, "OpenGL light compiles its shaders")
        exit(1)
    }
    backends.append(OpenGLBackend(light))
}
traceTests(backends)
pictureTests(backends)
denoiserTests(backends)
if let preview = ProcessInfo.processInfo.environment["LIGHT_PREVIEW"], let folder = ProcessInfo.processInfo.environment["LIGHT_DUMP"] {
    let parts = preview.split(separator: ":")
    let scene = String(parts[0])
    for time in parts[1].split(separator: ",").compactMap({ Double($0) }) {
        for (mode, label) in [(numen.light.Mode.Path, "path"), (.Hybrid, "hybrid")] {
            var world = showWorld(scene, 640, 360, time)
            world.settings.mode = mode
            world.settings.samplesPerFrame = mode == .Path ? 16 : 1
            world.settings.denoise = mode == .Hybrid
            world.commit()
            for frame in 0..<(mode == .Path ? 1 : 12) {
                if frame > 0 {
                    world.advance()
                    world.commit()
                }
                _ = backends[0].render(world)
            }
            backends[0].linear().withUnsafeBytes { try? Data($0).write(to: URL(fileURLWithPath: "\(folder)/preview_\(scene)_\(label)_\(Int(time)).raw")) }
        }
    }
    exit(0)
}
sceneTraceTests(backends, "palace", 3, sunlit: true)
sceneTraceTests(backends, "pharaoh", 26, sunlit: true)
sceneTraceTests(backends, "pharaoh", 90, sunlit: false)
showTests(backends, "palace", 3)
showTests(backends, "pharaoh", 3)
showTests(backends, "pharaoh", 90)
frameTimes(backends, "palace")
frameTimes(backends, "pharaoh")
print("light.\(which): \(checks) checks, \(failures) failed")
exit(failures == 0 ? 0 : 1)
