import NumenHost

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
    public mutating func append(_ feature: Feature) {}
}

extension Scene {
    public var features: FeatureList {
        get { FeatureList() }
        set {}
    }
}
