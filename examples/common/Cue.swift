import Foundation

struct Cue {
    private var next: Double = -1
    private let low: Double
    private let high: Double
    private var state: UInt32

    init(_ low: Double, _ high: Double, seed: UInt32) {
        self.low = low
        self.high = high
        state = seed == 0 ? 1 : seed
    }

    mutating func unit() -> Float {
        state ^= state << 13
        state ^= state >> 17
        state ^= state << 5
        return Float(state >> 8) / 16777216
    }

    mutating func range(_ a: Float, _ b: Float) -> Float { a + (b - a) * unit() }

    mutating func due(_ time: Double) -> Bool {
        if next < 0 || time < next - high * 2 || time > next + high * 4 {
            next = time + low + (high - low) * Double(unit())
            return false
        }
        guard time >= next else { return false }
        next = time + low + (high - low) * Double(unit())
        return true
    }
}
