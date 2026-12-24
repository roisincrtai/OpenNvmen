import Foundation

public enum FeatureSlot: Hashable { case compute, sky, opaque, offscreen, blended, post }
public enum FeatureBlend { case opaque, alpha, premultiplied, additive, minimum }
public enum FeatureFormat: Hashable { case r32Float, rgba16Float }
public protocol FeatureBytes {}
public protocol FeatureState {}
public protocol FeaturePipeline {}
public protocol FeatureTexture {}

public protocol Feature: AnyObject {
    var slots: Set<FeatureSlot> { get }
    var metalSource: String { get }
    var glslSource: String { get }
    func prepare(_ time: Double)
    func encode(_ slot: FeatureSlot, _ context: FeatureContext)
}

public protocol FeatureContext {
    var kind: GraphicsKind { get }
    var width: Int { get }
    var height: Int { get }
    func bytes(_ count: Int, _ fill: (UnsafeMutableRawPointer) -> Void) -> FeatureBytes
    func state(_ name: String, floatsPerItem: Int, items: Int, initial: ((UnsafeMutablePointer<Float>) -> Void)?) -> FeatureState
    func pipeline(vertex: String, fragment: String, blend: FeatureBlend, depthTest: Bool, depthWrite: Bool) -> FeaturePipeline
    func draw(_ pipeline: FeaturePipeline, vertexCount: Int, instanceCount: Int, bytes: [FeatureBytes], states: [FeatureState], textures: [FeatureTexture])
    func target(_ name: String, format: FeatureFormat, scale: Float) -> FeatureTexture
    func draw(_ pipeline: FeaturePipeline, into target: FeatureTexture, clear: SIMD4<Float>?, vertexCount: Int, instanceCount: Int,
              bytes: [FeatureBytes], states: [FeatureState], textures: [FeatureTexture])
    func step(_ state: FeatureState, function: String, bytes: [FeatureBytes], reads: [FeatureState], items: Int?)
    func read(_ state: FeatureState, _ done: @escaping ([Float]) -> Void)
    var depth: FeatureTexture { get }
    var hdr: FeatureTexture { get }
}

public extension FeatureContext {
    static var maximumReads: Int { 3 }
    static var maximumTextures: Int { 4 }

    func draw(_ pipeline: FeaturePipeline, vertexCount: Int, instanceCount: Int, bytes: [FeatureBytes], states: [FeatureState]) {
        draw(pipeline, vertexCount: vertexCount, instanceCount: instanceCount, bytes: bytes, states: states, textures: [])
    }

    func step(_ state: FeatureState, function: String, bytes: [FeatureBytes]) {
        step(state, function: function, bytes: bytes, reads: [], items: nil)
    }

    func step(_ state: FeatureState, function: String, bytes: [FeatureBytes], reads: [FeatureState]) {
        step(state, function: function, bytes: bytes, reads: reads, items: nil)
    }
}

public struct FeatureList {
    public private(set) var items: [Feature] = []
    public var off: Set<String> = []

    public static func name(_ feature: Feature) -> String {
        String(describing: type(of: feature))
    }

    public var names: [String] {
        var seen: [String] = []
        for feature in items where !seen.contains(Self.name(feature)) { seen.append(Self.name(feature)) }
        return seen
    }

    public init() {}

    public mutating func append(_ feature: Feature) {
        items.append(feature)
    }

    public mutating func removeAll() {
        items.removeAll()
    }

    public var isEmpty: Bool { items.allSatisfy { off.contains(Self.name($0)) } }

    func using(_ slot: FeatureSlot) -> [Feature] {
        items.filter { $0.slots.contains(slot) && !off.contains(Self.name($0)) }
    }

    func prepare(_ time: Double) {
        for feature in items { feature.prepare(time) }
    }
}

struct FeatureDescription: FeaturePipeline {
    let source: String
    let owner: ObjectIdentifier
    let vertex: String
    let fragment: String
    let blend: FeatureBlend
    let depthTest: Bool
    let depthWrite: Bool
}

struct FeatureTextureName: FeatureTexture {
    let name: String
}

func featureTargetSize(_ width: Int, _ height: Int, _ scale: Float) -> (width: Int, height: Int) {
    let s = Double(min(max(scale, 0.05), 1))
    return (max(Int((Double(width) * s).rounded()), 1), max(Int((Double(height) * s).rounded()), 1))
}

final class FeatureReports {
    static let shared = FeatureReports()
    private let lock = NSLock()
    private var ready: Set<String> = []
    private var failed: [String: [String]] = [:]

    func compiled(_ feature: Feature?) {
        guard let feature else { return }
        let name = FeatureList.name(feature)
        lock.lock()
        ready.insert(name)
        lock.unlock()
    }

    func failed(_ feature: Feature?, _ program: String) {
        guard let feature else { return }
        let name = FeatureList.name(feature)
        lock.lock()
        ready.insert(name)
        if !(failed[name] ?? []).contains(program) { failed[name, default: []].append(program) }
        lock.unlock()
    }

    func report(_ name: String) -> (ready: Bool, failed: [String]) {
        lock.lock()
        defer { lock.unlock() }
        return (ready.contains(name), failed[name] ?? [])
    }
}
