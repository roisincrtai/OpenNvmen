import Foundation

public enum FeatureSlot: Hashable { case compute, sky, opaque, blended, post }
public enum FeatureBlend { case opaque, alpha, premultiplied, additive }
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
    func draw(_ pipeline: FeaturePipeline, vertexCount: Int, instanceCount: Int, bytes: [FeatureBytes], states: [FeatureState])
    func step(_ state: FeatureState, function: String, bytes: [FeatureBytes])
    var depth: FeatureTexture { get }
    var hdr: FeatureTexture { get }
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
