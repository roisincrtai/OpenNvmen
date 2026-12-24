public struct Colour: Equatable {
    public var red: UInt8
    public var green: UInt8
    public var blue: UInt8
    public var alpha: UInt8

    public init(_ red: UInt8, _ green: UInt8, _ blue: UInt8, _ alpha: UInt8 = 255) {
        self.red = red
        self.green = green
        self.blue = blue
        self.alpha = alpha
    }

    var unit: (Float, Float, Float, Float) {
        (Float(red) / 255, Float(green) / 255, Float(blue) / 255, Float(alpha) / 255)
    }
}

public struct Triangle {
    public var points: (SIMD2<Float>, SIMD2<Float>, SIMD2<Float>)
    public var colour: Colour

    public init(_ a: SIMD2<Float>, _ b: SIMD2<Float>, _ c: SIMD2<Float>, colour: Colour) {
        points = (a, b, c)
        self.colour = colour
    }
}

public struct Picture {
    public var clear: Colour
    public var triangles: [Triangle]

    public init(clear: Colour, triangles: [Triangle] = []) {
        self.clear = clear
        self.triangles = triangles
    }

    static let floatsPerVertex = 6

    var vertices: [Float] {
        var out: [Float] = []
        out.reserveCapacity(triangles.count * 3 * Self.floatsPerVertex)
        for triangle in triangles {
            let (r, g, b, a) = triangle.colour.unit
            for point in [triangle.points.0, triangle.points.1, triangle.points.2] {
                out += [point.x, point.y, r, g, b, a]
            }
        }
        return out
    }
}

struct Pixels {
    let width: Int
    let height: Int
    var rgba: [UInt8]

    func colour(x: Int, y: Int) -> Colour? {
        guard x >= 0, y >= 0, x < width, y < height else { return nil }
        let i = (y * width + x) * 4
        return Colour(rgba[i], rgba[i + 1], rgba[i + 2], rgba[i + 3])
    }
}
