import Foundation
import NumenHost

final class Locked<Value> {
    private let lock = NSLock()
    private var value: Value

    init(_ value: Value) {
        self.value = value
    }

    func store(_ next: Value) {
        lock.lock()
        value = next
        lock.unlock()
    }

    func load() -> Value {
        lock.lock()
        defer { lock.unlock() }
        return value
    }
}

enum EffectsSources {
    static func bytes(_ context: FeatureContext, _ rows: [Float], from start: Int, count: Int) -> FeatureBytes {
        let size = max(count, EffectsShading.rows * 4)
        return context.bytes(size * 4) { pointer in
            pointer.initializeMemory(as: Float.self, repeating: 0, count: size)
            rows.withUnsafeBufferPointer { source in
                pointer.copyMemory(from: source.baseAddress! + start, byteCount: count * 4)
            }
        }
    }
}
