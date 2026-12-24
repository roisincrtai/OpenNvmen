import CoreGraphics
import Foundation
import ImageIO
import NumenRender

public typealias TextureData = numen.render.TextureData
public typealias TextureEncoding = numen.render.Encoding
public typealias SurfaceKind = numen.render.SurfaceKind
public typealias SurfaceRecipe = numen.render.SurfaceRecipe
public typealias SurfaceLook = numen.render.SurfaceLook
public typealias Projection = numen.render.Projection

public final class Texture {
    public let data: TextureData

    public init(_ data: TextureData) {
        self.data = data
    }

    public convenience init?(width: Int, height: Int, rgba: [UInt8], encoding: TextureEncoding = .Srgb) {
        guard width > 0, height > 0, rgba.count >= width * height * 4 else { return nil }
        let made = rgba.withUnsafeBufferPointer { numen.render.textureFromBytes(Int32(width), Int32(height), encoding, $0.baseAddress) }
        guard !made.empty() else { return nil }
        self.init(made)
    }

    public var width: Int { Int(data.width) }
    public var height: Int { Int(data.height) }
    public var levels: Int { Int(data.levelCount()) }
    var encoding: TextureEncoding { data.encoding }

    func level(_ index: Int) -> (width: Int, height: Int, bytes: UnsafePointer<UInt8>?) {
        (Int(data.levelWidth(Int32(index))), Int(data.levelHeight(Int32(index))), numen.render.levelBytesOf(data, Int32(index)))
    }

    public static func load(_ url: URL, encoding: TextureEncoding = .Srgb) -> Texture? {
        guard let source = CGImageSourceCreateWithURL(url as CFURL, nil), let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else { return nil }
        return make(image, encoding: encoding)
    }

    public static func load(_ data: Data, encoding: TextureEncoding = .Srgb) -> Texture? {
        guard let source = CGImageSourceCreateWithData(data as CFData, nil), let image = CGImageSourceCreateImageAtIndex(source, 0, nil) else { return nil }
        return make(image, encoding: encoding)
    }

    static func make(_ image: CGImage, encoding: TextureEncoding) -> Texture? {
        let width = image.width, height = image.height
        guard width > 0, height > 0 else { return nil }
        let own = image.colorSpace.flatMap { $0.model == .rgb ? $0 : nil }
        let space: CGColorSpace
        if encoding == .Srgb {
            space = CGColorSpace(name: CGColorSpace.sRGB) ?? CGColorSpaceCreateDeviceRGB()
        } else {
            space = own ?? CGColorSpaceCreateDeviceRGB()
        }
        var pixels = [UInt8](repeating: 0, count: width * height * 4)
        let drawn = pixels.withUnsafeMutableBytes { raw -> Bool in
            guard let context = CGContext(data: raw.baseAddress, width: width, height: height, bitsPerComponent: 8, bytesPerRow: width * 4, space: space,
                                          bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return false }
            context.interpolationQuality = .none
            context.setBlendMode(.copy)
            context.draw(image, in: CGRect(x: 0, y: 0, width: width, height: height))
            return true
        }
        guard drawn else { return nil }
        for i in stride(from: 0, to: pixels.count, by: 4) {
            let a = Int(pixels[i + 3])
            guard a > 0 && a < 255 else { continue }
            for k in 0..<3 { pixels[i + k] = UInt8(min(255, (Int(pixels[i + k]) * 255 + a / 2) / a)) }
        }
        return Texture(width: width, height: height, rgba: pixels, encoding: encoding)
    }
}

public struct SurfaceTextures {
    public var albedo: Texture?
    public var normal: Texture?
    public var orm: Texture?
    public var emissive: Texture?
    public var tilesPerMetre: Float = 1

    public init(albedo: Texture? = nil, normal: Texture? = nil, orm: Texture? = nil, emissive: Texture? = nil) {
        self.albedo = albedo
        self.normal = normal
        self.orm = orm
        self.emissive = emissive
    }

    public var isEmpty: Bool { albedo == nil && normal == nil && orm == nil && emissive == nil }

    var mask: UInt32 {
        var m: UInt32 = 0
        if albedo != nil { m |= numen.render.kMapAlbedo }
        if normal != nil { m |= numen.render.kMapNormal }
        if orm != nil { m |= numen.render.kMapOrm }
        if emissive != nil { m |= numen.render.kMapEmissive }
        return m
    }

    private static var made: [String: SurfaceTextures] = [:]
    static let lock = NSLock()

    public static func computed(_ recipe: SurfaceRecipe) -> SurfaceTextures {
        let key = "\(recipe.kind.rawValue)/\(recipe.size)/\(recipe.seed)/\(recipe.base.x),\(recipe.base.y),\(recipe.base.z)/\(recipe.second.x),\(recipe.second.y),\(recipe.second.z)/\(recipe.wear)/\(recipe.roughness)"
        lock.lock()
        if let found = made[key] {
            lock.unlock()
            return found
        }
        lock.unlock()
        let maps = numen.render.computeSurface(recipe)
        var out = SurfaceTextures(albedo: Texture(maps.albedo), normal: Texture(maps.normal), orm: Texture(maps.orm),
                                  emissive: maps.emissive.empty() ? nil : Texture(maps.emissive))
        out.tilesPerMetre = numen.render.tilesPerMetre(maps)
        lock.lock()
        made[key] = out
        lock.unlock()
        return out
    }

    public static func computed(_ kind: SurfaceKind, seed: UInt32 = 1, size: Int = 512) -> SurfaceTextures {
        var recipe = numen.render.surfaceRecipe(kind, seed)
        recipe.size = Int32(size)
        return computed(recipe)
    }
}

extension SurfaceTextures {
    private static var atlases: [String: SurfaceTextures] = [:]

    static func maps(_ t: SurfaceTextures) -> numen.render.SurfaceMaps {
        var m = numen.render.SurfaceMaps()
        if let a = t.albedo { m.albedo = a.data }
        if let n = t.normal { m.normal = n.data }
        if let o = t.orm { m.orm = o.data }
        return m
    }

    static func terrain(_ layers: [SurfaceTextures], colours: [numen.Vec3]) -> SurfaceTextures {
        let key = layers.map { t in [t.albedo, t.normal, t.orm].map { $0.map { "\(ObjectIdentifier($0).hashValue)" } ?? "-" }.joined(separator: ",") }.joined(separator: "|")
            + colours.map { "\($0.x),\($0.y),\($0.z)" }.joined(separator: "|")
        lock.lock()
        if let found = atlases[key] {
            lock.unlock()
            return found
        }
        lock.unlock()
        let made = numen.render.terrainAtlas(maps(layers[0]), maps(layers[1]), maps(layers[2]), maps(layers[3]), colours[0], colours[1], colours[2], colours[3])
        let out = SurfaceTextures(albedo: Texture(made.albedo), normal: Texture(made.normal), orm: Texture(made.orm))
        lock.lock()
        atlases[key] = out
        lock.unlock()
        return out
    }
}

public extension Mesh {
    func dressTerrain(rock: SurfaceTextures = .computed(.Rock), ground: SurfaceTextures = .computed(.Grass), shore: SurfaceTextures = .computed(.Sand),
                      snow: SurfaceTextures = .computed(.Snow), matchPalette: Bool = true, scale: Float = 1) {
        let p = material.palette
        let keep = numen.Vec3(x: -1, y: -1, z: -1)
        let ground3 = numen.Vec3(x: (p.grass.x + p.meadow.x) * 0.5, y: (p.grass.y + p.meadow.y) * 0.5, z: (p.grass.z + p.meadow.z) * 0.5)
        let colours = matchPalette ? [p.rock, ground3, p.sand, p.snow] : [keep, keep, keep, keep]
        textures = SurfaceTextures.terrain([rock, ground, shore, snow], colours: colours)
        material.palette.layerTiles = numen.Vec4(x: rock.tilesPerMetre * scale, y: ground.tilesPerMetre * scale, z: shore.tilesPerMetre * scale,
                                                 w: snow.tilesPerMetre * scale)
    }

    func dress(_ textures: SurfaceTextures, scale: Float = 1) {
        self.textures = textures
        let tiles = textures.tilesPerMetre * scale
        material.surface.uvScale = numen.Vec2(x: tiles, y: tiles)
        material.surface.triplanarScale = 1
    }
}
