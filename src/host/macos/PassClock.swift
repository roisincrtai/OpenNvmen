import Foundation
import Metal
import OpenGL.GL3

final class PassTotals {
    private let lock = NSLock()
    private var totals: [String: Timings] = [:]
    private var order: [String] = []
    private var frames = Timings()

    var frameAverage: Double {
        lock.lock()
        defer { lock.unlock() }
        return frames.average
    }

    func add(_ frame: [(String, Double)]) {
        lock.lock()
        frames.add(frame.reduce(0) { $0 + $1.1 })
        lock.unlock()
        var summed: [String: Double] = [:]
        var names: [String] = []
        for (name, value) in frame {
            if summed[name] == nil { names.append(name) }
            summed[name, default: 0] += value
        }
        lock.lock()
        for name in names {
            if totals[name] == nil { order.append(name) }
            totals[name, default: Timings()].add(summed[name] ?? 0)
        }
        for name in order where summed[name] == nil { totals[name]?.add(0) }
        lock.unlock()
    }

    var passes: [(name: String, milliseconds: Double)] {
        lock.lock()
        defer { lock.unlock() }
        return order.map { ($0, totals[$0]?.average ?? 0) }
    }
}

final class MetalPassClock {
    private let device: MTLDevice
    private var buffers: [MTLCounterSampleBuffer] = []
    private var names: [[String]]
    private var slot = 0
    private var used = 0
    private let capacity = 128
    private var nanosecondsPerTick = 1.0
    private var calibration: (cpu: MTLTimestamp, gpu: MTLTimestamp) = (0, 0)
    let totals = PassTotals()

    init?(device: MTLDevice) {
        guard device.supportsCounterSampling(.atStageBoundary),
              let set = device.counterSets?.first(where: { $0.name == MTLCommonCounterSet.timestamp.rawValue }) else { return nil }
        self.device = device
        for _ in 0..<4 {
            let d = MTLCounterSampleBufferDescriptor()
            d.counterSet = set
            d.sampleCount = capacity
            d.storageMode = .shared
            guard let made = try? device.makeCounterSampleBuffer(descriptor: d) else { return nil }
            buffers.append(made)
        }
        names = Array(repeating: [], count: buffers.count)
        let (cpu, gpu) = device.sampleTimestamps()
        calibration = (cpu, gpu)
    }

    func begin() {
        slot = (slot + 1) % buffers.count
        used = 0
        names[slot] = []
        let (cpu, gpu) = device.sampleTimestamps()
        if gpu > calibration.gpu + 50_000_000, cpu > calibration.cpu {
            var base = mach_timebase_info_data_t()
            mach_timebase_info(&base)
            let cpuNanoseconds = Double(cpu - calibration.cpu) * Double(base.numer) / Double(base.denom)
            nanosecondsPerTick = cpuNanoseconds / Double(gpu - calibration.gpu)
            calibration = (cpu, gpu)
        }
    }

    func attach(_ pass: MTLRenderPassDescriptor, _ name: String) {
        guard used + 2 <= capacity, let attachment = pass.sampleBufferAttachments[0] else { return }
        attachment.sampleBuffer = buffers[slot]
        attachment.startOfVertexSampleIndex = MTLCounterDontSample
        attachment.endOfVertexSampleIndex = MTLCounterDontSample
        attachment.startOfFragmentSampleIndex = used
        attachment.endOfFragmentSampleIndex = used + 1
        names[slot].append(name)
        used += 2
    }

    func attach(_ pass: MTLComputePassDescriptor, _ name: String) {
        guard used + 2 <= capacity, let attachment = pass.sampleBufferAttachments[0] else { return }
        attachment.sampleBuffer = buffers[slot]
        attachment.startOfEncoderSampleIndex = used
        attachment.endOfEncoderSampleIndex = used + 1
        names[slot].append(name)
        used += 2
    }

    func finish(_ commands: MTLCommandBuffer) {
        let buffer = buffers[slot], labels = names[slot], count = used, scale = nanosecondsPerTick
        guard count > 0 else { return }
        let totals = self.totals
        commands.addCompletedHandler { _ in
            guard let data = try? buffer.resolveCounterRange(0..<count) else { return }
            let stamps = data.withUnsafeBytes { Array($0.bindMemory(to: MTLCounterResultTimestamp.self)) }
            var frame: [(String, Double)] = []
            let valid: (UInt64) -> Bool = { $0 != 0 && $0 != MTLCounterErrorValue }
            for (i, name) in labels.enumerated() where 2 * i + 1 < stamps.count {
                let start = stamps[2 * i].timestamp, end = stamps[2 * i + 1].timestamp
                guard valid(start), valid(end), end >= start else { continue }
                let milliseconds = Double(end - start) * scale / 1_000_000
                if milliseconds < 100 { frame.append((name, milliseconds)) }
            }
            totals.add(frame)
        }
    }
}

final class OpenGLPassClock {
    private var queries: [[GLuint]] = []
    private var labels: [[String]] = []
    private var pending: [Bool] = []
    private var slot = 0
    private var used = 0
    private let capacity = 32
    private var open = false
    let totals = PassTotals()

    init() {
        for _ in 0..<4 {
            var names = [GLuint](repeating: 0, count: capacity + 1)
            glGenQueries(GLsizei(names.count), &names)
            queries.append(names)
            labels.append([])
            pending.append(false)
        }
    }

    func begin() {
        collect()
        slot = (slot + 1) % queries.count
        if pending[slot] { collect(force: slot) }
        used = 0
        labels[slot] = []
        glBeginQuery(GLenum(GL_TIME_ELAPSED), queries[slot][0])
        open = true
    }

    func mark(_ name: String) {
        guard open, used < capacity else { return }
        glEndQuery(GLenum(GL_TIME_ELAPSED))
        labels[slot].append(name)
        used += 1
        glBeginQuery(GLenum(GL_TIME_ELAPSED), queries[slot][used])
    }

    func finish() {
        if open { glEndQuery(GLenum(GL_TIME_ELAPSED)) }
        open = false
        pending[slot] = !labels[slot].isEmpty
    }

    private func collect(force: Int? = nil) {
        for s in 0..<queries.count where pending[s] && (s != slot || force == s) {
            let count = labels[s].count
            var ready: GLint = 0
            glGetQueryObjectiv(queries[s][count], GLenum(GL_QUERY_RESULT_AVAILABLE), &ready)
            guard ready != 0 || force == s else { continue }
            var elapsed = [GLuint64](repeating: 0, count: count)
            for i in 0..<count { glGetQueryObjectui64v(queries[s][i], GLenum(GL_QUERY_RESULT), &elapsed[i]) }
            var frame: [(String, Double)] = []
            for (i, name) in labels[s].enumerated() {
                frame.append((name, Double(elapsed[i]) / 1_000_000))
            }
            totals.add(frame)
            pending[s] = false
        }
    }
}
