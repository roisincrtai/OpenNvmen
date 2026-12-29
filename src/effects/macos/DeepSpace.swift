import Foundation
import NvmenEffectsCore
import NvmenHost

private func rowsBlock(_ context: FeatureContext, _ rows: [SIMD4<Float>]) -> FeatureBytes {
    let count = EffectsShading.encounterRows
    return context.bytes(count * 16) { pointer in
        pointer.initializeMemory(as: SIMD4<Float>.self, repeating: .zero, count: count)
        rows.withUnsafeBufferPointer { pointer.copyMemory(from: $0.baseAddress!, byteCount: min(rows.count, count) * 16) }
    }
}

public struct NebulaStar {
    public var position: SIMD3<Float>
    public var radius: Float
    public var colour: SIMD3<Float>

    public init(position: SIMD3<Float>, radius: Float, colour: SIMD3<Float>) {
        self.position = position
        self.radius = radius
        self.colour = colour
    }
}

public struct HeavenlyBody {
    public enum Kind: Int { case star = 1, giant, moon, ocean, galaxy, cluster, hole }

    public var kind: Kind
    public var position: SIMD3<Float>
    public var radius: Float
    public var colour: SIMD3<Float>
    public var second: SIMD3<Float>
    public var axis: SIMD3<Float>
    public var turn: Float
    public var ring: SIMD2<Float>
    public var lightning: Float = 0

    public init(kind: Kind, position: SIMD3<Float>, radius: Float, colour: SIMD3<Float>, second: SIMD3<Float> = SIMD3(0.5, 0.5, 0.5), axis: SIMD3<Float> = SIMD3(0, 1, 0), turn: Float = 0,
                ring: SIMD2<Float> = SIMD2(0, 0)) {
        self.kind = kind
        self.position = position
        self.radius = radius
        self.colour = colour
        self.second = second
        self.axis = axis
        self.turn = turn
        self.ring = ring
    }
}

public final class DeepSpace: Feature {
    public static let maximumStars = 6
    public static let maximumBodies = 5

    public var light = SIMD3<Float>(0.4, 0.6, -0.7)
    public var lightColour = SIMD3<Float>(1, 0.92, 0.84)
    public var disc: Float = 1
    public var stars: Float = 1
    public var band = SIMD3<Float>(0.25, 0.9, -0.35)
    public var bandStrength: Float = 1
    public var density: Float = 1.0 / 2200
    public var scale: Float = 1.0 / 5200
    public var coverage: Float = 0.3
    public var floor: Float = -2600
    public var thickness: Float = 2600
    public var brightness: Float = 1
    public var reach: Float = 90000
    public var inner = SIMD3<Float>(0.95, 0.24, 0.3)
    public var outer = SIMD3<Float>(0.12, 0.5, 0.62)
    public var dust = SIMD3<Float>(0.34, 0.2, 0.13)
    public var glowing: [NebulaStar] = []
    public var bodies: [HeavenlyBody] = []
    public var drift = SIMD3<Float>(0, 0, 0)
    public var seed: Float = 0
    public var clearing: Float = 0
    public var steps = 54
    public var resolution: Float = 0.36
    public var flash = SIMD4<Float>(0, 0, 0, 0)
    public var motes: Int = 0
    public var moteBox: Float = 260
    public var moteSize: Float = 0.05
    public var moteBrightness: Float = 1
    public var travel = SIMD3<Float>(0, 0, 0)
    private let rows = Locked<[SIMD4<Float>]>([])
    private let name: String

    public init(name: String = "deepspace") {
        self.name = name
    }

    public var slots: Set<FeatureSlot> { [.sky, .offscreen, .blended] }
    public var metalSource: String { EffectsShading.metalEncounter(EffectsShading.screenMetal, EffectsShading.depthBody, Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glslEncounter(EffectsShading.screenGLSL, EffectsShading.depthBody, Self.body, Self.glsl) }

    public func prepare(_ time: Double) {
        let l = light / max((light * light).sum().squareRoot(), 1e-6), b = band / max((band * band).sum().squareRoot(), 1e-6)
        var r: [SIMD4<Float>] = [
            SIMD4(l, disc), SIMD4(lightColour, stars), SIMD4(b, bandStrength), SIMD4(density, scale, coverage, floor),
            SIMD4(thickness, brightness, reach, Float(steps)), SIMD4(inner, seed), SIMD4(outer, Float(min(glowing.count, Self.maximumStars))), SIMD4(dust, clearing),
            SIMD4(drift, 0), flash, SIMD4(travel, moteBox), SIMD4(moteSize, moteBrightness, 0, 0),
        ]
        for k in 0..<Self.maximumStars { r.append(k < glowing.count ? SIMD4(glowing[k].position, glowing[k].radius) : .zero) }
        for k in 0..<Self.maximumStars { r.append(k < glowing.count ? SIMD4(glowing[k].colour, 0) : .zero) }
        let shown = bodies.prefix(Self.maximumBodies)
        r.append(SIMD4(Float(shown.count), 0, 0, 0))
        for b in shown {
            let n = b.axis / max((b.axis * b.axis).sum().squareRoot(), 1e-6)
            r += [SIMD4(b.position, b.radius), SIMD4(b.colour, Float(b.kind.rawValue)), SIMD4(b.second, b.turn), SIMD4(n, b.lightning), SIMD4(b.ring.x, b.ring.y, 0, 0)]
        }
        rows.store(r)
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let block = rowsBlock(context, rows.load())
        switch slot {
        case .sky:
            let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_deep_sky", blend: .opaque, depthTest: true, depthWrite: false)
            context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block], states: [])
        case .offscreen:
            let small = context.target(name, format: .rgba16Float, scale: resolution)
            let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_deep_march", blend: .opaque, depthTest: false, depthWrite: false)
            context.draw(pipeline, into: small, clear: SIMD4<Float>(0, 0, 0, 1), vertexCount: 3, instanceCount: 1, bytes: [block], states: [], textures: [])
        case .blended:
            let small = context.target(name, format: .rgba16Float, scale: resolution)
            let pipeline = context.pipeline(vertex: "fx_screen_vertex", fragment: "fx_deep_over", blend: .premultiplied, depthTest: false, depthWrite: false)
            context.draw(pipeline, vertexCount: 3, instanceCount: 1, bytes: [block], states: [], textures: [small])
            if motes > 0 {
                let specks = context.pipeline(vertex: "fx_mote_vertex", fragment: "fx_mote_fragment", blend: .additive, depthTest: true, depthWrite: false)
                context.draw(specks, vertexCount: motes * 6, instanceCount: 1, bytes: [block], states: [])
            }
        default:
            break
        }
    }

    private static let body = """
    float fxStarLayer(float3 d, float cells, float share, float sharp, uint salt) {
        float3 p = d * cells;
        float3 cell = floor(p);
        uint h = fxMix(uint(int(cell.x)) * 73856093u ^ fxMix(uint(int(cell.y)) * 19349663u ^ fxMix(uint(int(cell.z)) * 83492791u + salt)));
        if (fxUnit(h) > share) {
            return 0.0;
        }
        float3 at = cell + float3(0.25, 0.25, 0.25) + 0.5 * float3(fxUnit(fxMix(h + 1u)), fxUnit(fxMix(h + 2u)), fxUnit(fxMix(h + 3u)));
        float3 way = normalize(at);
        float away = length(cross(d, way)) * sharp;
        float power = fxUnit(fxMix(h + 4u));
        return exp(-away * away) * (0.05 + 2.8 * power * power * power * power * power * power);
    }

    float3 fxStarTint(float3 d, float cells, uint salt) {
        float3 cell = floor(d * cells);
        uint h = fxMix(uint(int(cell.x)) * 73856093u ^ fxMix(uint(int(cell.y)) * 19349663u ^ fxMix(uint(int(cell.z)) * 83492791u + salt)));
        float t = fxUnit(fxMix(h + 5u));
        return t < 0.55 ? mix(float3(1.0, 0.72, 0.48), float3(1.0, 0.95, 0.88), t / 0.55) : mix(float3(1.0, 0.97, 0.95), float3(0.58, 0.74, 1.0), (t - 0.55) / 0.45);
    }

    float fxRingShade(float r, float inside, float outside, float grain) {
        float u = (r - inside) / max(outside - inside, 0.001);
        if (u <= 0.0 || u >= 1.0) {
            return 0.0;
        }
        float broad = fxNoise3(float3(u * 11.0, 3.7, 1.3));
        float middle = fxNoise3(float3(u * 47.0, 1.1, 5.2)) * exp(-grain * 47.0);
        float fine = fxNoise3(float3(u * 210.0, 7.1, 2.9)) * exp(-grain * 210.0);
        float d = 0.62 + 0.42 * broad + 0.36 * middle + 0.24 * fine;
        d *= 1.0 - 0.92 * smoothstep(0.026, 0.012, abs(u - 0.63));
        d *= 1.0 - 0.7 * smoothstep(0.012, 0.005, abs(u - 0.87));
        d *= smoothstep(0.0, 0.10, u) * smoothstep(1.0, 0.96, u) * (0.35 + 0.65 * smoothstep(0.05, 0.34, u));
        return clamp(d, 0.0, 1.0);
    }

    float fxGrains(float2 p, float grain) {
        float sum = 0.0;
        float f = 55.0;
        for (int i = 0; i < 5; i++) {
            float keep_ = clamp(1.7 - f * grain * 5.0, 0.0, 1.0);
            if (keep_ <= 0.0) {
                break;
            }
            float2 q = p * f + float(i) * 5.3;
            float2 cell = floor(q);
            uint h = fxMix(uint(int(cell.x) + 65536) * 73856093u ^ fxMix(uint(int(cell.y) + 65536) * 19349663u + uint(i)));
            float2 at = cell + 0.22 + 0.56 * float2(fxUnit(h), fxUnit(fxMix(h + 1u)));
            float bright = fxUnit(fxMix(h + 2u));
            float size = max(0.035 + 0.05 * bright, f * grain * 0.9);
            float r = length(q - at) / size;
            sum += bright * bright * bright * exp(-r * r * 1.6) * keep_ * min(1.0, 0.06 / size);
            f *= 2.3;
        }
        return sum;
    }

    float3 fxGalaxy(float3 to, float3 d, float3 axis, float3 warm, float3 blue, float2 shape, float grain) {
        float slope = dot(d, axis);
        float along = dot(to, d);
        float away = length(to);
        float miss = length(d * along - to);
        if (along <= 0.0 && away > 1.3 || along > 0.0 && miss > 1.6) {
            return float3(0.0, 0.0, 0.0);
        }
        miss = along > 0.0 ? miss : 2.0 * away - miss;
        float steep = max(abs(slope), 0.055);
        float3 c = warm * (1.5 * exp(-miss * miss * 90.0) + 0.42 * exp(-miss * 9.0)) * shape.y;
        float3 e1 = normalize(cross(axis, float3(0.31, 0.11, 0.94)));
        float3 e2 = cross(axis, e1);
        float middle = dot(to, axis) / (slope < 0.0 ? -steep : steep);
        for (int j = -1; j <= 1; j++) {
            float t = middle + float(j) * 0.012 / steep;
            if (t <= 0.0) {
                continue;
            }
            float3 p = d * t - to;
            float x = dot(p, e1);
            float y = dot(p, e2);
            float r = sqrt(x * x + y * y);
            if (r > 1.15) {
                continue;
            }
            float turn = atan2(y, x) + shape.x * log(max(r, 0.02));
            float3 q = float3(x, y, float(j) * 0.05) * 7.0;
            float wild = fxFbm3(q, 5);
            float fine = fxFbm3(q * 4.1 + 3.0, 4) * exp(-grain * 30.0);
            float arm = pow(0.5 + 0.5 * cos(2.0 * turn + 1.5 * wild), 2.4);
            float spur = pow(0.5 + 0.5 * cos(5.0 * turn - 3.0 * wild + 1.0), 3.0) * 0.35;
            float lane = pow(0.5 + 0.5 * cos(2.0 * turn + 1.5 * wild + 0.75), 7.0);
            float disc = exp(-r * 3.6) * smoothstep(1.12, 0.62, r + 0.12 * wild);
            float3 tint = mix(warm, blue, smoothstep(0.06, 0.42, r));
            float body = disc * (0.22 + 1.25 * (arm + spur) * (0.75 + 0.8 * fine + 0.4 * wild));
            float dust = clamp(lane * 0.95 + smoothstep(0.12, 0.5, fine + 0.4 * wild) * 0.55, 0.0, 0.92) * smoothstep(0.05, 0.14, r) * smoothstep(1.0, 0.5, r);
            c *= 1.0 - dust * 0.30 / (0.3 + 0.7 * steep) * exp(-r * 1.2) * 0.6;
            c += tint * max(body, 0.0) * (1.0 - dust) * min(0.36 / steep, 1.5);
            float knot = smoothstep(0.24, 0.72, fxFbm3(q * 2.7 + 9.0, 5) + 0.22 * fxFbm3(q * 17.0 + 2.0, 4)) * (0.7 + 0.9 * fine) * arm * smoothstep(0.12, 0.3, r) * smoothstep(1.0, 0.6, r);
            c += float3(1.0, 0.28, 0.46) * (knot * disc * 2.6);
            c += mix(warm, blue, 0.35 + 0.65 * arm) * (fxGrains(float2(x, y) + float(j) * 0.37, grain) * disc * (0.25 + arm) * 5.0 * (1.0 - 0.8 * dust));
        }
        return c;
    }

    float3 fxHole(FRAME_ARGS ENC_ARGS float3 to, float3 d, float3 axis, float3 hot, float3 sky, float time) {
        float along = dot(to, d);
        float here = length(to);
        float miss = along > 0.0 ? length(d * along - to) : here;
        if (miss > 11.0 && here > 12.0) {
            return sky;
        }
        float reach = 13.0;
        float3 p = d * max(along - reach, 0.0) - to;
        float3 v = d;
        float3 spin = cross(p, v);
        float h2 = dot(spin, spin);
        float3 glow = float3(0.0, 0.0, 0.0);
        float keep_ = 1.0;
        float high = dot(p, axis);
        float3 e1 = normalize(cross(axis, float3(0.31, 0.11, 0.94)));
        float3 e2 = cross(axis, e1);
        bool lost = false;
        for (int i = 0; i < 120; i++) {
            float r = length(p);
            if (r < 1.0) {
                lost = true;
                break;
            }
            if (r > reach + 1.5 && dot(p, v) > 0.0) {
                break;
            }
            float step_ = clamp(0.11 * r, 0.05, 0.7);
            v = normalize(v - p * (1.5 * h2 / (r * r * r * r * r) * step_));
            float3 next = p + v * step_;
            float now = dot(next, axis);
            if (now * high < 0.0) {
                float3 at = mix(p, next, high / (high - now));
                float q = length(at);
                if (q > 2.3 && q < 9.5) {
                    float x = dot(at, e1);
                    float y = dot(at, e2);
                    float around = atan2(y, x);
                    float rough = 0.0;
                    for (int layer = 0; layer < 2; layer++) {
                        float beat = time / 16.0 + 0.5 * float(layer);
                        float part = fract(beat);
                        float angle = around + (part - 0.5) * 38.0 / (q * sqrt(q));
                        float3 w = float3(cos(angle) * q, sin(angle) * q, q * 0.9 + 5.3 * float(int(beat) % 64) + 31.0 * float(layer));
                        w += 0.45 * float3(fxNoise3(w * 0.9), fxNoise3(w * 0.9 + 4.0), fxNoise3(w * 0.9 + 9.0));
                        rough += (1.0 - abs(2.0 * part - 1.0)) * (0.62 + 0.85 * fxFbm3(w * float3(0.8, 0.8, 1.9), 4));
                    }
                    float ring = 0.80 + 0.20 * fxNoise3(float3(q * 3.1, 0.0, 4.0));
                    float shine = pow(2.3 / q, 1.9) * smoothstep(2.3, 2.9, q) * smoothstep(9.5, 5.5, q) * rough * ring;
                    float3 way = normalize(cross(axis, at));
                    float beam = 1.0 / max(1.0 + 0.62 * dot(way, v) / sqrt(q * 0.5), 0.25);
                    beam = beam * beam * beam;
                    float3 tint = mix(hot * float3(1.0, 0.42, 0.14), mix(hot, float3(1.0, 0.94, 0.86), 0.6), clamp(shine * beam * 0.9, 0.0, 1.0));
                    float veil = clamp(shine * 1.5, 0.0, 0.93);
                    glow += tint * (shine * beam * 3.4 * keep_);
                    keep_ *= 1.0 - veil;
                }
            }
            high = now;
            p = next;
        }
        float3 behind = float3(0.0, 0.0, 0.0);
        if (!lost) {
            float sharp = F.viewport.y / max(F.forward.w, 0.05) * 0.62;
            float3 bent = fxStarTint(v, 46.0, 11u) * (fxStarLayer(v, 46.0, 0.16, sharp, 11u) * 2.6) + fxStarTint(v, 105.0, 23u) * (fxStarLayer(v, 105.0, 0.14, sharp, 23u) * 0.9);
            behind = mix(bent * ENC(1).w, sky, smoothstep(6.0, 11.0, miss));
        }
        return behind * keep_ + glow;
    }

    float fxFine(float3 p, float grain) {
        float sum = 0.0;
        float f = 46.0;
        float a = 0.5;
        for (int i = 0; i < 8; i++) {
            float keep_ = clamp(1.6 - f * grain * 2.4, 0.0, 1.0);
            if (keep_ <= 0.0) {
                break;
            }
            sum += fxNoise3(p * f + float(i) * 3.7) * a * keep_;
            f *= 2.17;
            a *= 0.62;
        }
        return sum;
    }

    float fxStrata(float3 p, float grain) {
        float sum = 0.0;
        float f = 3.0;
        float a = 0.24;
        for (int i = 0; i < 6; i++) {
            float keep_ = clamp(1.8 - f * grain * 5.0, 0.0, 1.0);
            if (keep_ <= 0.0) {
                break;
            }
            float fold = fxNoise3(p * f + float(i) * 7.3);
            float ridge = 1.12 - sqrt(fold * fold + 0.015);
            sum += ridge * ridge * keep_ * a;
            f *= 2.1;
            a *= 0.44;
        }
        for (int k = 0; k < 3; k++) {
            float3 seat = k == 0 ? float3(0.62, 0.44, 0.65) : k == 1 ? float3(-0.80, -0.20, 0.56) : float3(0.12, -0.64, -0.76);
            float away = length(p - normalize(seat)) / (0.30 - 0.06 * float(k)) + 0.10 * fxNoise3(p * 7.0);
            sum += 0.030 * (smoothstep(0.35, 1.0, away) - 1.0) + 0.010 * exp(-(away - 1.06) * (away - 1.06) * 30.0);
        }
        return sum;
    }

    float3 fxCorona(float3 rim, float away, float3 v, float3 colour, float time, float salt, float open_) {
        float3 sum = float3(0.0, 0.0, 0.0);
        if (away > 3.2 || open_ <= 0.0) {
            return sum;
        }
        float3 gold = mix(colour, float3(1.0, 0.55, 0.22), 0.35);
        float3 sway = 0.35 * float3(fxNoise3(rim * 2.0 + float3(time * 0.07, salt, 0.0)), fxNoise3(rim * 2.0 + float3(4.0, time * 0.06, salt)), fxNoise3(rim * 2.0 + float3(salt, 8.0, time * 0.05)));
        float3 lane = rim * 4.6 + sway * (0.6 + 1.6 * away) + float3(salt, 0.0, time * 0.05);
        float ray = 0.5 + 0.5 * fxFbm3(lane, 4) * 2.4;
        ray = clamp(ray, 0.0, 1.4);
        ray = ray * ray * ray;
        float gust = 0.55 + 0.9 * max(fxFbm3(rim * 6.5 + sway + float3(0.0, 0.0, away * 3.4 - time * 0.85), 4) + 0.28, 0.0);
        float fine = 0.7 + 0.6 * fxNoise3(rim * 30.0 + sway * 5.0 + float3(away * 7.0 - time * 1.9, 0.0, salt));
        sum += gold * (ray * gust * fine * 1.0 * exp(-away * 3.0));
        float veil = fxFbm3(rim * 2.7 + sway * 1.5 + float3(time * 0.045, away * 0.8 - time * 0.22, salt + 3.0), 4);
        float curtain = smoothstep(0.10, 0.46, veil) * (0.55 + 0.45 * sin(11.0 * veil + away * 5.0 - time * 1.1)) * (0.75 + 0.5 * fxNoise3(rim * 24.0 + sway * 6.0 + float3(0.0, away * 2.0 - time * 0.9, salt)));
        float3 glow = mix(mix(float3(1.0, 0.34, 0.42), float3(0.62, 0.36, 1.0), smoothstep(0.15, 0.8, away)), float3(0.18, 0.92, 0.72), smoothstep(0.6, 1.7, away + 0.5 * veil));
        sum += glow * (curtain * 0.62 * smoothstep(0.03, 0.30, away) * exp(-away * 1.15));
        for (int j = 0; j < 4; j++) {
            float beat = time / 8.5 + float(j) * 0.27 + salt * 0.31;
            float slot = floor(beat);
            float t = (beat - slot) * 8.5;
            uint h = fxMix(uint(int(slot)) * 19349663u ^ uint(j * 6151 + 29));
            float3 pick = float3(fxUnit(h), fxUnit(fxMix(h + 1u)), fxUnit(fxMix(h + 2u))) - 0.5;
            float3 seat = pick - v * dot(pick, v);
            seat = seat / max(length(seat), 0.02);
            float reach = (0.30 + 0.55 * fxUnit(fxMix(h + 3u))) * (1.0 - exp(-t * 0.62));
            float power = smoothstep(0.0, 0.5, t) * smoothstep(8.5, 4.2, t);
            float turn = dot(rim, cross(v, seat));
            float ahead = dot(rim, seat);
            if (ahead < 0.2 || away > reach * 1.7 + 0.1 || power < 0.004) {
                continue;
            }
            float2 at = float2(turn * (1.0 + away), away);
            float slant = (fxUnit(fxMix(h + 4u)) - 0.5) * 0.8;
            at.x += slant * at.y;
            float3 w = float3(at.x * 8.0, at.y * 8.0 - t * 0.75, float(j) * 5.0 + slot);
            float boil = fxFbm3(w, 4);
            float wide = reach * (0.30 + 0.22 * fxUnit(fxMix(h + 5u)));
            float2 bent = float2(at.x / wide, at.y / reach) * (1.0 + 0.30 * boil * smoothstep(0.0, 0.3, away));
            float r2 = length(bent);
            float fade = smoothstep(1.7, 1.15, r2) * smoothstep(0.2, 0.45, ahead);
            float arcs = exp(-(r2 - 1.0) * (r2 - 1.0) * 190.0) + 0.7 * exp(-(r2 - 0.74) * (r2 - 0.74) * 260.0) + 0.45 * exp(-(r2 - 0.50) * (r2 - 0.50) * 300.0);
            float strand = 1.0 - abs(fxFbm3(float3(atan2(bent.y, bent.x) * 3.0 - t * 0.5, r2 * 15.0, float(j) + slot), 4)) * 3.0;
            float spray = exp(-abs(at.x / wide) * 2.6) * exp(-r2 * 1.4) * max(0.25 + 1.6 * boil, 0.0);
            float body = (arcs * (0.35 + 1.5 * max(strand, 0.0)) + 0.30 * spray) * fade;
            sum += mix(float3(1.0, 0.25, 0.07), float3(1.0, 0.72, 0.42), clamp(arcs * strand, 0.0, 1.0)) * (body * power * 2.4 / (1.0 + 1.6 * reach));
        }
        return sum * open_;
    }

    float3 fxLightning(float3 n, float3 toward, float cloud, float time, float power) {
        float3 sum = float3(0.0, 0.0, 0.0);
        for (int j = 0; j < 5; j++) {
            float beat = time * 0.46 + float(j) * 0.37;
            float slot = floor(beat);
            float t = (beat - slot) / 0.46;
            uint h = fxMix(uint(int(slot)) * 73856093u ^ uint(j * 7919 + 13));
            float pulse = exp(-t * 13.0) + 0.85 * exp(-abs(t - 0.17) * 24.0) + 0.5 * exp(-abs(t - 0.33) * 17.0) + 0.12 * exp(-t * 3.0);
            if (pulse < 0.004) {
                continue;
            }
            float3 shift = float3(fxUnit(h), fxUnit(fxMix(h + 1u)), fxUnit(fxMix(h + 2u))) - 0.5;
            float3 at = normalize(toward + shift * 0.95);
            float3 off = n - at;
            float gap = dot(off, off);
            if (gap > 0.09) {
                continue;
            }
            float size = 260.0 + 900.0 * fxUnit(fxMix(h + 3u));
            float glow = exp(-gap * size) + 0.30 * exp(-gap * size * 0.18);
            float3 e1 = normalize(cross(at, shift + float3(0.11, 0.73, 0.29)));
            float3 e2 = cross(at, e1);
            float u = dot(off, e1);
            float v = dot(off, e2);
            float bolt = 0.0;
            for (int q = 0; q < 3; q++) {
                float lean = (float(q) - 1.0) * 0.55;
                float path = v - lean * max(u, 0.0) + 0.010 * fxNoise3(float3(u * 70.0, float(q) * 5.0, slot)) + 0.0035 * fxNoise3(float3(u * 260.0, float(q) * 9.0, slot + 4.0));
                float along = smoothstep(-0.045, -0.02, u) * smoothstep(0.075, 0.03, u);
                bolt += exp(-abs(path) * 1500.0) * along * (q == 1 ? 1.0 : 0.55 * smoothstep(0.0, 0.004, u));
            }
            sum += float3(0.62, 0.74, 1.0) * (pulse * (glow * cloud * 3.2 + bolt * 7.0));
        }
        return sum * power;
    }

    float3 fxBodies(FRAME_ARGS ENC_ARGS float3 d, float3 sky) {
        float3 c = sky;
        int count = int(ENC(24).x + 0.5);
        float pixel = 2.0 * F.forward.w * F.viewport.w;
        float time = F.eye.w;
        float3 L = ENC(0).xyz;
        for (int k = 0; k < count; k++) {
            float4 a = ENC(25 + k * 5);
            float4 one = ENC(26 + k * 5);
            float4 two = ENC(27 + k * 5);
            float3 axis = ENC(28 + k * 5).xyz;
            float4 ring = ENC(29 + k * 5);
            int kind = int(one.w + 0.5);
            float3 to = (a.xyz - F.eye.xyz) / a.w;
            float far = length(to);
            float along = dot(to, d);
            float3 off = d * along - to;
            float miss = along > 0.0 ? length(off) : 100.0;
            float grain = max(pixel * far, 0.00001);
            float solid = smoothstep(1.0 + grain, 1.0 - grain, miss);
            float3 rim = off / max(length(off), 0.0001);
            if (kind == 5) {
                float3 light = fxGalaxy(to, d, axis, one.xyz, two.xyz, ring.xy, grain);
                c = c * (1.0 - clamp(dot(light, float3(0.33, 0.33, 0.33)) * 0.6, 0.0, 0.8)) + light;
                continue;
            }
            if (kind == 6) {
                if (miss < 1.3) {
                    float sharp = F.viewport.y / max(F.forward.w, 0.05) * 0.62;
                    float crowd = exp(-miss * 4.6) * smoothstep(1.3, 0.8, miss) * mix(0.42, 1.0, smoothstep(0.5, 1.8, far));
                    c += one.xyz * (0.30 * exp(-miss * 6.5) + 0.05 * crowd);
                    c += mix(one.xyz, fxStarTint(d, 260.0, 51u), 0.7) * (fxStarLayer(d, 260.0, clamp(1.1 * crowd, 0.0, 0.9), sharp, 51u) * 2.4);
                    c += mix(one.xyz, fxStarTint(d, 480.0, 53u), 0.6) * (fxStarLayer(d, 480.0, clamp(1.2 * crowd, 0.0, 0.8), sharp, 53u) * 1.1);
                    c += mix(two.xyz, fxStarTint(d, 120.0, 57u), 0.5) * (fxStarLayer(d, 120.0, clamp(0.7 * crowd, 0.0, 0.8), sharp, 57u) * 3.4);
                }
                continue;
            }
            if (kind == 7) {
                c = fxHole(FRAME_PASS ENC_PASS to, d, axis, one.xyz, c, time);
                continue;
            }
            if (kind == 1) {
                float away = along > 0.0 ? max(miss - 1.0, 0.0) : max(length(to) - 1.0, 0.0) + max(length(to) - length(off), 0.0);
                float3 q = rim * 3.4 + float3(0.0, time * 0.05, float(k) * 5.0);
                float streak = 0.62 + 0.55 * fxFbm3(q + float3(away * 0.5, 0.0, 0.0), 4);
                float halo = 0.85 * exp(-away * 6.5) + 0.05 * exp(-away * 1.5) * streak + 0.006 / (away * away + 0.12);
                float tongue = 0.0;
                if (miss > 0.97 && miss < 1.5) {
                    float3 w = rim * 7.0 + float3(time * 0.06, away * 5.0 - time * 0.30, float(k) * 3.0);
                    w += 0.8 * float3(fxNoise3(w * 1.3), fxNoise3(w * 1.3 + 4.0), fxNoise3(w * 1.3 + 9.0));
                    float arch = 1.0 - abs(fxFbm3(w, 5)) * 3.2;
                    float seat = smoothstep(0.08, 0.5, fxFbm3(rim * 2.1 + float3(1.0, time * 0.004, 6.0), 3));
                    tongue = max(arch, 0.0) * seat * exp(-away * 13.0) * (1.0 - solid);
                }
                c = c * (1.0 - solid) + one.xyz * halo * (1.0 - solid) * 1.1;
                c += mix(one.xyz, float3(1.0, 0.32, 0.12), 0.55) * (tongue * 5.0);
                if (along > 0.0) {
                    c += fxCorona(rim, away, to / max(far, 0.0001), one.xyz, time, float(k) * 3.0 + 1.0, (1.0 - solid) * smoothstep(0.30, 0.02, grain * 14.0));
                }
                if (solid > 0.0) {
                    float deep = sqrt(max(1.0 - miss * miss, 0.0));
                    float3 n = off - d * deep;
                    float s = sin(two.w), co = cos(two.w);
                    n = float3(n.x * co - n.z * s, n.y, n.x * s + n.z * co);
                    float near = exp(-grain * 60.0);
                    float3 g = n * 23.0;
                    g += 0.7 * float3(fxNoise3(g * 0.6 + time * 0.26), fxNoise3(g * 0.6 + 7.0), fxNoise3(g * 0.6 + 13.0 - time * 0.22));
                    float cells = fxFbm3(g + float3(0.0, time * 0.32, 0.0), 4);
                    float net = 1.0 - abs(fxFbm3(n * 7.0 + float3(time * 0.07, 0.0, 3.0), 5)) * 2.2;
                    float limb = 0.30 + 0.70 * pow(deep, 0.55);
                    float swirl = fxFbm3(n * 3.1 + 0.9 * float3(net, cells, 0.0) + float3(0.0, time * 0.035, 5.0), 5);
                    float grains = fxFine(n + 0.004 * float3(cells, net, time * 0.5), pixel * max(along - deep, 0.0) / max(deep, 0.15));
                    float dim = smoothstep(0.24, 0.52, fxFbm3(n * 2.3 + float3(9.0, time * 0.006, 2.0), 4));
                    float heat = limb * (0.60 + (0.22 * cells + 0.52 * max(net, 0.0)) * (0.35 + 0.65 * near) + 0.34 * swirl + 0.50 * grains) * (1.0 - 0.30 * dim);
                    heat = max(heat, 0.05);
                    float3 tint = mix(one.xyz * one.xyz * float3(1.0, 0.42, 0.13), one.xyz * float3(1.0, 0.80, 0.52), smoothstep(0.35, 1.45, heat));
                    float spark = 0.0;
                    for (int j = 0; j < 3; j++) {
                        float beat = time / 5.3 + float(j) * 0.41;
                        float slot = floor(beat);
                        float t = (beat - slot) * 5.3;
                        uint h = fxMix(uint(int(slot)) * 83492791u ^ uint(j * 4099 + 7));
                        float3 at = normalize(float3(fxUnit(h), fxUnit(fxMix(h + 1u)), fxUnit(fxMix(h + 2u))) - 0.5);
                        float3 gap = n - at;
                        float ribbon = abs(dot(gap, normalize(cross(at, float3(0.3, 0.9, 0.2)))) + 0.05 * net) * 26.0;
                        spark += smoothstep(0.0, 0.35, t) * exp(-t * 0.9) * exp(-dot(gap, gap) * 34.0) * (exp(-ribbon * ribbon) * 2.6 + 0.5);
                    }
                    c += tint * ((0.35 + heat) * heat * 1.9 * solid) + mix(one.xyz, float3(1.0, 0.94, 0.84), 0.7) * (spark * 6.0 * solid);
                }
                continue;
            }
            float day = 1.0;
            if (solid > 0.0) {
                float deep = sqrt(max(1.0 - miss * miss, 0.0));
                float3 n = off - d * deep;
                float3 e1 = normalize(cross(axis, float3(0.31, 0.11, 0.94)));
                float3 e2 = cross(axis, e1);
                float s = sin(two.w), co = cos(two.w);
                float px = dot(n, e1), pz = dot(n, e2);
                float3 m = float3(px * co - pz * s, dot(n, axis), px * s + pz * co);
                float mu = dot(n, L);
                float close_ = clamp(pixel * max(along - deep, 0.0) / max(dot(n, -d), 0.12), 0.00001, grain * 4.0);
                float3 paint = one.xyz;
                float shine = 0.0;
                float3 veil = float3(0.0, 0.0, 0.0);
                if (kind == 2) {
                    float warp = fxFbm3(float3(m.x * 3.0, m.y * 9.0, m.z * 3.0) + float3(2.0, 0.0, 5.0), 5);
                    float curl = fxFbm3(float3(m.x * 9.0 + warp * 2.0, m.y * 34.0, m.z * 9.0), 5);
                    float lat = m.y + 0.028 * warp + 0.012 * curl;
                    float broad = 0.5 + 0.5 * sin(lat * 17.0 + 1.7 * sin(lat * 5.3 + 0.6));
                    float narrow = fxFbm3(float3(1.7, lat * 30.0, 4.1), 4);
                    paint = mix(one.xyz, two.xyz, clamp(broad + 0.75 * narrow + 0.30 * curl, 0.0, 1.0));
                    paint *= 0.80 + 0.42 * narrow + 0.24 * curl;
                    float3 strand = float3(m.x * 0.35 + 0.05 * warp, lat, m.z * 0.35);
                    float fine = fxFine(strand, close_);
                    paint *= 1.0 + 0.55 * fine;
                    float small = max(close_ * 2.0, 0.0006);
                    float3 mn = m + small * float3(dot(L, e1) * co - dot(L, e2) * s, dot(L, axis), dot(L, e1) * s + dot(L, e2) * co);
                    float slope = (fine - fxFine(float3(mn.x * 0.35 + 0.05 * warp, mn.y + 0.028 * warp + 0.012 * curl, mn.z * 0.35), close_)) / small * 0.0045;
                    float relief = 0.45 * slope / (1.0 + abs(slope));
                    float storm_ = ENC(28 + k * 5).w;
                    float2 eye = float2((atan2(m.z, m.x) - 0.9) * 0.55, (m.y + 0.33) * 1.6);
                    float storm = length(eye) * 6.2;
                    float swirl = 0.5 + 0.5 * sin(storm * 9.0 + 3.0 * atan2(eye.y, eye.x) + 4.0 * warp);
                    paint = mix(paint, mix(float3(0.72, 0.32, 0.16), float3(0.95, 0.82, 0.66), swirl), 0.8 * smoothstep(1.25, 0.8, storm));
                    float t = -dot(n, axis) / dot(L, axis);
                    if (ring.y > 0.0 && t > 0.0) {
                        day *= 1.0 - 0.82 * fxRingShade(length(n + L * t), ring.x, ring.y, grain);
                    }
                    day *= smoothstep(-0.06, 0.20, mu) * max(mu + 0.04 + relief * smoothstep(0.0, 0.3, mu), 0.0);
                    veil = mix(one.xyz, float3(1.0, 0.86, 0.70), 0.5) * (pow(1.0 - deep, 3.0) * 0.5 * smoothstep(-0.12, 0.4, mu));
                    if (storm_ > 0.0) {
                        veil += fxLightning(n, normalize(-to), 0.30 + 1.3 * clamp(0.45 + curl + 0.8 * fine, 0.0, 1.4), time, storm_);
                    }
                } else if (kind == 3) {
                    float h = fxFbm3(m * 2.6, 6);
                    float step_ = max(0.012, grain * 1.5);
                    float3 ml = m + step_ * float3(dot(L, e1) * co - dot(L, e2) * s, dot(L, axis), dot(L, e1) * s + dot(L, e2) * co);
                    float crack = 1.0 - abs(fxFbm3(m * 4.3 + h * 0.7, 6)) * 4.0;
                    float crack2 = 1.0 - abs(fxFbm3(ml * 4.3 + h * 0.7, 6)) * 4.0;
                    float bump = (fxFbm3(m * 5.0, 4) - fxFbm3(ml * 5.0, 4)) * 0.5 + (crack - crack2) * 0.22;
                    float small = max(close_ * 2.0, 0.0004);
                    float3 mn = m + small * float3(dot(L, e1) * co - dot(L, e2) * s, dot(L, axis), dot(L, e1) * s + dot(L, e2) * co);
                    float fine = fxFine(m, close_);
                    float rise = (fxStrata(m, close_) - fxStrata(mn, close_)) / small * 0.15 * (1.0 - ring.x) + (fine - fxFine(mn, close_)) / small * 0.0016;
                    bump += 0.34 * rise / (1.0 + abs(rise));
                    float broad = fxFbm3(m * 1.5 + 4.0, 3);
                    float flow = fxFbm3(float3(m.x * 2.2, m.y * 8.0, m.z * 2.2) + broad * 1.8, 4);
                    paint = mix(one.xyz, two.xyz, smoothstep(0.0, 1.0, 0.52 + 0.95 * broad + 0.62 * flow));
                    paint *= 0.93 + 0.09 * crack + 0.05 * fine;
                    mu += clamp(bump, -0.4, 0.4) * smoothstep(0.0, 0.45, mu);
                    day *= smoothstep(-0.02, 0.05, mu) * max(mu, 0.0);
                    shine = 0.10 * pow(max(dot(reflect(-L, n), -d), 0.0), 12.0);
                } else {
                    float ground = fxFbm3(m * 1.7 + float3(1.4, 7.0, 2.0), 7);
                    float fine = fxFine(m, close_);
                    ground += 0.022 * fine;
                    float land = smoothstep(0.045, 0.062, ground);
                    float dry = smoothstep(-0.15, 0.25, fxFbm3(m * 3.3 + 11.0, 4) + 0.25 - 0.9 * abs(abs(m.y) - 0.3));
                    float3 soil = mix(float3(0.05, 0.12, 0.035), float3(0.36, 0.25, 0.14), dry) * (0.75 + 0.9 * fxFbm3(m * 14.0, 4) + 0.7 * fine);
                    soil = mix(soil, float3(0.30, 0.28, 0.27), smoothstep(0.20, 0.34, ground));
                    float3 sea = mix(one.xyz, float3(0.02, 0.20, 0.24), smoothstep(-0.05, 0.05, ground));
                    paint = mix(sea, soil, land);
                    paint = mix(paint, float3(0.82, 0.88, 0.94), smoothstep(0.80, 0.86, abs(m.y) + 0.10 * ground));
                    float3 w = m * 2.7 + 0.5 * float3(fxFbm3(m * 2.1, 4), 0.0, fxFbm3(m * 2.1 + 5.0, 4)) + float3(time * 0.0012, 0.0, 0.0);
                    float cloud = smoothstep(0.02, 0.36, fxFbm3(w * float3(1.0, 1.7, 1.0), 7) - 0.03 + 0.13 * fxFine(w * 0.5, close_));
                    float3 half_ = normalize(L - d);
                    shine = (1.0 - land) * (1.0 - cloud) * (0.9 * pow(max(dot(n, half_), 0.0), 180.0) + 0.12 * pow(max(dot(n, half_), 0.0), 18.0));
                    paint = mix(paint, float3(0.66, 0.68, 0.71), cloud * 0.92);
                    day *= smoothstep(-0.04, 0.16, mu) * max(mu + 0.02, 0.0);
                    float3 dusk = mix(float3(1.0, 0.42, 0.16), two.xyz, smoothstep(-0.05, 0.32, mu));
                    veil = dusk * ((0.10 + 0.95 * pow(1.0 - deep, 2.4)) * smoothstep(-0.16, 0.30, mu) * 0.75);
                }
                float3 lit = paint * ENC(1).xyz * (day * 1.55) + ENC(1).xyz * (shine * day * 2.6) + veil + paint * 0.004;
                c = c * (1.0 - solid) + lit * solid;
            }
            float haze = along > 0.0 ? miss : max(2.0 * far - length(off), 1.0);
            if (kind == 4 && haze < 1.35) {
                float sun = smoothstep(-0.35, 0.45, dot(rim, L));
                float back = pow(max(dot(d, L), 0.0), 24.0);
                float3 air = mix(float3(1.0, 0.45, 0.2), two.xyz, smoothstep(-0.2, 0.35, dot(rim, L)));
                c += air * ((0.85 * exp(-(haze - 1.0) * 62.0) + 0.10 * exp(-(haze - 1.0) * 14.0)) * smoothstep(1.35, 1.1, haze) * (sun + back * 1.6) * (1.0 - solid));
            }
            if (ring.y > 0.0) {
                float slope = dot(d, axis);
                float t = abs(slope) > 0.00001 ? dot(to, axis) / slope : -1.0;
                bool hidden = miss < 1.0 && t > along - sqrt(max(1.0 - miss * miss, 0.0));
                if (t > 0.0 && !hidden) {
                    float3 p = d * t - to;
                    float r = length(p);
                    float blur = pixel * t / max(abs(slope), 0.02) / max(ring.y - ring.x, 0.01) * 0.5;
                    float dense = fxRingShade(r, ring.x, ring.y, blur);
                    float s = -dot(p, L);
                    float3 side = p + L * s;
                    float shade = s > 0.0 ? smoothstep(0.985, 1.03, length(side)) : 1.0;
                    float through = 0.55 + 0.9 * pow(max(dot(d, L), 0.0), 6.0);
                    float3 ice = mix(float3(0.62, 0.50, 0.38), float3(0.95, 0.90, 0.82), clamp(dense * 1.2, 0.0, 1.0));
                    c = mix(c, ice * ENC(1).xyz * (through * (0.03 + 0.97 * shade)), dense * 0.93);
                }
            }
        }
        return c;
    }

    float3 fxDeepSky(FRAME_ARGS ENC_ARGS float3 d) {
        float sharp = F.viewport.y / max(F.forward.w, 0.05) * 0.62;
        float across = dot(d, ENC(2).xyz);
        float cloud = fxFbm3(d * 3.1 + float3(ENC(5).w, 2.0, 7.0), 5);
        float lanes = fxFbm3(d * 7.3 + float3(1.0, ENC(5).w, 3.0) + cloud * 0.8, 5);
        float bandGlow = exp(-(across + cloud * 0.09) * (across + cloud * 0.09) * 26.0) * ENC(2).w;
        float dark = smoothstep(0.02, 0.38, lanes + 0.25 * exp(-across * across * 160.0));
        float3 c = mix(float3(0.10, 0.13, 0.22), float3(0.42, 0.33, 0.26), exp(-across * across * 90.0)) * (bandGlow * 0.11 * (0.55 + 0.9 * max(cloud + 0.35, 0.0)) * (1.0 - 0.86 * dark));
        float crowd = 1.0 + 2.2 * bandGlow * (1.0 - 0.8 * dark);
        c += fxStarTint(d, 46.0, 11u) * (fxStarLayer(d, 46.0, 0.085, sharp, 11u) * 2.6);
        c += fxStarTint(d, 105.0, 23u) * (fxStarLayer(d, 105.0, 0.055 * crowd, sharp, 23u) * 0.9);
        c += fxStarTint(d, 210.0, 37u) * (fxStarLayer(d, 210.0, 0.055 * crowd, sharp, 37u) * 0.34);
        c *= ENC(1).w;
        float mu = clamp(dot(d, ENC(0).xyz), -1.0, 1.0);
        float away = sqrt(max(2.0 - 2.0 * mu, 0.0));
        float disc = smoothstep(0.0098, 0.0082, away);
        float glow = 0.0011 / (away * away + 0.00022) + 0.012 / (away + 0.05);
        c += ENC(1).xyz * (ENC(0).w * (disc * 120.0 + glow));
        return fxBodies(FRAME_PASS ENC_PASS d, c);
    }

    float fxGasCoarse(ENC_ARGS float3 p) {
        float3 q = (p + ENC(8).xyz) * ENC(3).y + float3(ENC(5).w, 0.0, -ENC(5).w * 0.7);
        q += 0.34 * sin(q.zxy * 1.9 + float3(1.3, 4.1, 2.2)) + 0.13 * sin(q.yzx * 4.7 + float3(0.4, 2.0, 5.1));
        float h = (p.y - ENC(3).w) / ENC(4).x;
        float tall = fxNoise3(float3(q.x * 0.9, 0.35 * q.y, q.z * 0.9) + float3(9.0, 3.0, 5.0));
        float deep = 1.0 - smoothstep(-1.0, 0.75 + 1.1 * tall, h);
        float cover = ENC(3).z * (0.35 + 0.65 * smoothstep(-0.25, 0.4, tall)) + 0.5 * deep;
        if (cover < 0.13) {
            return 0.0;
        }
        float n = 0.5 + 0.5 * fxFbm3(q, 3);
        return clamp((n - (1.0 - cover)) / 0.32, 0.0, 1.0);
    }

    float fxGas(ENC_ARGS float3 p, float away) {
        float d = fxGasCoarse(ENC_PASS p);
        if (d <= 0.0 || d >= 0.995) {
            return d;
        }
        float3 q = (p + ENC(8).xyz) * (ENC(3).y * 6.3);
        q += 0.4 * sin(q.yzx * 1.3 + float3(2.0, 0.7, 4.4));
        float wisp = 1.0 - abs(fxFbm3(q, away < 26000.0 ? 4 : 2)) * 2.0;
        float ragged = 0.62 * (1.0 - 0.8 * smoothstep(16000.0, 60000.0, away));
        return clamp(d - (1.0 - d) * (0.08 + ragged * clamp(wisp, 0.0, 1.0)), 0.0, 1.0);
    }

    float fxWoven(float2 pixel, float time) {
        float2 at = pixel + 5.588238 * float(int(time * 60.0) % 64);
        return fract(52.9829189 * fract(dot(at, float2(0.06711056, 0.00583715))));
    }

    float4 fxDeepMarch(FRAME_ARGS ENC_ARGS float3 direction, float limit, float jitter) {
        int steps = int(ENC(4).w);
        float reach = ENC(4).z;
        float first = 120.0;
        float ratio = pow(reach / first, 1.0 / float(steps));
        float3 toLight = ENC(0).xyz;
        float mu = dot(direction, toLight);
        float phase = 0.55 + 1.9 * pow(clamp(0.5 + 0.5 * mu, 0.0, 1.0), 9.0);
        float tap = 0.17 / ENC(3).y;
        float3 light = float3(0.0, 0.0, 0.0);
        float keepAll = 1.0;
        float near = 0.0;
        float edge = first;
        int lamps = int(ENC(6).w);
        for (int i = 0; i < steps; i++) {
            float far = min(edge, limit);
            float span = far - near;
            if (span <= 0.0) {
                break;
            }
            float t = near + span * jitter;
            float3 p = F.eye.xyz + direction * t;
            float d = fxGas(ENC_PASS p, t);
            if (ENC(7).w > 0.0) {
                d *= smoothstep(0.25 * ENC(7).w, ENC(7).w, t);
            }
            if (d > 0.002) {
                float veil = fxGasCoarse(ENC_PASS p + toLight * tap) * (keepAll > 0.35 ? 1.0 : 1.7);
                if (keepAll > 0.35) {
                    veil += 0.7 * fxGasCoarse(ENC_PASS p + toLight * (tap * 2.6));
                }
                float open = exp(-2.3 * veil);
                float thin = 1.0 - smoothstep(0.0, 0.42, d);
                float3 gas = mix(ENC(5).xyz, ENC(6).xyz, thin);
                float3 glow = gas * ((0.10 + 1.15 * open) * (0.35 + 0.65 * (1.0 - d * 0.75)));
                glow += ENC(7).xyz * ENC(1).xyz * (phase * open * 0.75);
                for (int k = 0; k < lamps; k++) {
                    float3 to = ENC(12 + k).xyz - p;
                    float r2 = dot(to, to) / (ENC(12 + k).w * ENC(12 + k).w);
                    glow += ENC(18 + k).xyz * mix(gas, float3(0.8, 0.8, 0.8), 0.45) * (exp(-r2 * 0.12) / (0.06 + r2));
                }
                if (ENC(9).w > 0.0) {
                    float3 to = ENC(9).xyz - p;
                    glow += float3(0.62, 0.72, 1.0) * (ENC(9).w * open * 0.5 / (0.5 + dot(to, to) * 1.6e-6));
                }
                float keep = exp(-d * ENC(3).x * span);
                float fade = 1.0 - smoothstep(0.55, 1.0, t / reach);
                light += glow * (keepAll * (1.0 - keep) * ENC(4).y * fade);
                keepAll *= mix(1.0, keep, fade);
                if (keepAll < 0.02) {
                    break;
                }
            }
            if (far >= limit) {
                break;
            }
            near = far;
            edge = far * ratio;
        }
        return float4(light, keepAll);
    }

    struct FxMote {
        float4 clip;
        float2 at;
        float light;
    };

    FxMote fxMote(FRAME_ARGS ENC_ARGS int id) {
        int k = id / 6;
        int q = id - k * 6;
        float2 corner = float2(q == 1 || q == 2 || q == 4 ? 1.0 : -1.0, q == 2 || q == 4 || q == 5 ? 1.0 : -1.0);
        float box = ENC(10).w;
        float3 seat = float3(fxRandom(7u, uint(k), 0u, 1u), fxRandom(7u, uint(k), 0u, 2u), fxRandom(7u, uint(k), 0u, 3u)) * box;
        float3 local = seat - F.eye.xyz;
        local = local - box * floor(local / box) - 0.5 * box;
        float dist = length(local);
        float3 trail = ENC(10).xyz;
        float3 across = cross(local, trail);
        float wide = length(across);
        float pixel = dist * 2.0 * F.forward.w * F.viewport.w;
        float size = ENC(11).x * (0.4 + 1.6 * fxRandom(7u, uint(k), 0u, 4u));
        float shown = max(size, pixel * 0.75);
        across = wide > 0.0001 ? across / wide : F.right.xyz;
        float run = length(trail);
        float3 along = run > 0.0001 ? trail / run : F.up.xyz;
        float3 world = F.eye.xyz + local + across * (corner.x * shown) + along * (corner.y * (shown + run * 0.5));
        FxMote o;
        o.clip = F.viewProjection * float4(world, 1.0);
        o.at = corner;
        float dim = (size * size) / (shown * shown) * shown / (shown + run * 0.5);
        o.light = ENC(11).y * dim * smoothstep(0.5 * box, 0.3 * box, dist) * smoothstep(2.0, 8.0, dist);
        return o;
    }
    """

    private static let metal = """
    struct FxMoteOut {
        float4 clip [[position]];
        float2 at;
        float light;
    };

    fragment float4 fx_deep_sky(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        return float4(fxDeepSky(F, P, viewRay(F, in.ndc)), 1.0);
    }

    fragment float4 fx_deep_march(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]], depth2d<float> sceneDepth [[texture(5)]]) {
        float3 direction = viewRay(F, in.ndc);
        float2 size = float2(float(sceneDepth.get_width()), float(sceneDepth.get_height()));
        uint2 at = uint2(float2(in.ndc.x * 0.5 + 0.5, 0.5 - in.ndc.y * 0.5) * size);
        float limit = fxSceneDistance(F, direction, sceneDepth.read(at));
        return fxDeepMarch(F, P, direction, limit, fxWoven(in.clip.xy, F.eye.w));
    }

    fragment float4 fx_deep_over(FxScreen in [[stage_in]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]], depth2d<float> sceneDepth [[texture(5)]],
                                 texture2d<float> small [[texture(7)]]) {
        float3 direction = viewRay(F, in.ndc);
        float2 full = float2(float(sceneDepth.get_width()), float(sceneDepth.get_height()));
        float2 half_ = float2(float(small.get_width()), float(small.get_height()));
        float2 at = float2(in.ndc.x * 0.5 + 0.5, 0.5 - in.ndc.y * 0.5);
        float mine = fxSceneDistance(F, direction, sceneDepth.read(uint2(in.clip.xy)));
        float2 g = at * half_ - 0.5;
        float2 base = floor(g);
        float2 f = g - base;
        float4 sum = float4(0.0);
        float total = 0.0;
        for (int j = -1; j <= 2; j++) {
            for (int i = -1; i <= 2; i++) {
                float2 c = clamp(base + float2(float(i), float(j)), float2(0.0), half_ - 1.0);
                float2 middle = (c + 0.5) / half_;
                float other = fxSceneDistance(F, direction, sceneDepth.read(uint2(min(middle * full, full - 1.0))));
                float2 away = float2(float(i), float(j)) - f;
                float w = exp(-dot(away, away) * 0.5) * (abs(min(other, 60000.0) - min(mine, 60000.0)) < 0.18 * min(mine, 60000.0) + 1.0 ? 1.0 : 0.0005);
                sum += small.read(uint2(c)) * w;
                total += w;
            }
        }
        sum /= total;
        return float4(sum.xyz, 1.0 - sum.w);
    }

    vertex FxMoteOut fx_mote_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        FxMote m = fxMote(F, P, int(id));
        FxMoteOut o;
        o.clip = m.clip;
        o.at = m.at;
        o.light = m.light;
        return o;
    }

    fragment float4 fx_mote_fragment(FxMoteOut in [[stage_in]], constant float4 *P [[buffer(3)]]) {
        float r = dot(in.at, in.at);
        return float4(P[1].xyz * (in.light * max(1.0 - r, 0.0)), 0.0);
    }
    """

    private static let glsl = """
    #ifdef VERTEX_STAGE
    out vec2 fxAt;
    out float fxLight;
    void fx_mote_vertex() {
        FxMote m = fxMote(gl_VertexID);
        gl_Position = m.clip;
        fxAt = m.at;
        fxLight = m.light;
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxAt;
    in float fxLight;
    uniform sampler2D featureDepth;
    uniform sampler2D featureTexture0;

    void fx_deep_sky() {
        result = vec4(fxDeepSky(viewRay(fxNdc)), 1.0);
    }

    void fx_deep_march() {
        vec3 direction = viewRay(fxNdc);
        ivec2 at = ivec2((fxNdc * 0.5 + 0.5) * vec2(textureSize(featureDepth, 0)));
        float limit = fxSceneDistance(direction, texelFetch(featureDepth, at, 0).x);
        result = fxDeepMarch(direction, limit, fxWoven(gl_FragCoord.xy, F.eye.w));
    }

    void fx_deep_over() {
        vec3 direction = viewRay(fxNdc);
        vec2 full = vec2(textureSize(featureDepth, 0));
        vec2 small = vec2(textureSize(featureTexture0, 0));
        vec2 at = fxNdc * 0.5 + 0.5;
        float mine = fxSceneDistance(direction, texelFetch(featureDepth, ivec2(gl_FragCoord.xy), 0).x);
        vec2 g = at * small - 0.5;
        vec2 base = floor(g);
        vec2 f = g - base;
        vec4 sum = vec4(0.0);
        float total = 0.0;
        for (int j = -1; j <= 2; j++) {
            for (int i = -1; i <= 2; i++) {
                vec2 c = clamp(base + vec2(float(i), float(j)), vec2(0.0), small - 1.0);
                vec2 middle = (c + 0.5) / small;
                float other = fxSceneDistance(direction, texelFetch(featureDepth, ivec2(min(middle * full, full - 1.0)), 0).x);
                vec2 away = vec2(float(i), float(j)) - f;
                float w = exp(-dot(away, away) * 0.5) * (abs(min(other, 60000.0) - min(mine, 60000.0)) < 0.18 * min(mine, 60000.0) + 1.0 ? 1.0 : 0.0005);
                sum += texelFetch(featureTexture0, ivec2(c), 0) * w;
                total += w;
            }
        }
        sum /= total;
        result = vec4(sum.xyz, 1.0 - sum.w);
    }

    void fx_mote_fragment() {
        float r = dot(fxAt, fxAt);
        result = vec4(ENC(1).xyz * (fxLight * max(1.0 - r, 0.0)), 0.0);
    }
    #endif
    """
}

public struct Thruster {
    public var position: SIMD3<Float>
    public var direction: SIMD3<Float>
    public var radius: Float
    public var length: Float
    public var colour: SIMD3<Float>
    public var power: Float
    public var start: Float
    public var reach: Float
    public var trail: Bool

    public init(position: SIMD3<Float>, direction: SIMD3<Float>, radius: Float, length: Float, colour: SIMD3<Float>, power: Float = 1, start: Float = 0, reach: Float = 1, trail: Bool = false) {
        self.position = position
        self.direction = direction
        self.radius = radius
        self.length = length
        self.colour = colour
        self.power = power
        self.start = start
        self.reach = reach
        self.trail = trail
    }
}

public struct Beacon {
    public var position: SIMD3<Float>
    public var size: Float
    public var colour: SIMD3<Float>

    public init(position: SIMD3<Float>, size: Float, colour: SIMD3<Float>) {
        self.position = position
        self.size = size
        self.colour = colour
    }
}

public final class Thrusters: Feature {
    public var plumes: [Thruster] = []
    public var beacons: [Beacon] = []
    private let rows = Locked<(rows: [SIMD4<Float>], plumes: Int, beacons: Int)>(([], 0, 0))
    private static let most = 300

    public init() {}

    public var slots: Set<FeatureSlot> { [.blended] }
    public var metalSource: String { EffectsShading.metalEncounter(Self.body, Self.metal) }
    public var glslSource: String { EffectsShading.glslEncounter(Self.body, Self.glsl) }

    public func prepare(_ time: Double) {
        let a = plumes.prefix(Self.most / 2), b = beacons.prefix(Self.most / 2)
        var r: [SIMD4<Float>] = [SIMD4(Float(a.count), 0, 0, 0)]
        for p in a { r += [SIMD4(p.position, p.radius), SIMD4(p.direction, p.length), SIMD4(p.colour, p.power), SIMD4(p.start, p.reach, p.trail ? 1 : 0, 0)] }
        for b in b { r += [SIMD4(b.position, b.size), .zero, SIMD4(b.colour, 1), .zero] }
        rows.store((r, a.count, b.count))
    }

    public func encode(_ slot: FeatureSlot, _ context: FeatureContext) {
        let now = rows.load(), total = now.plumes * 2 + now.beacons
        guard total > 0 else { return }
        let pipeline = context.pipeline(vertex: "fx_plume_vertex", fragment: "fx_plume_fragment", blend: .additive, depthTest: true, depthWrite: false)
        context.draw(pipeline, vertexCount: total * 6, instanceCount: 1, bytes: [rowsBlock(context, now.rows)], states: [])
    }

    private static let body = """
    struct FxPlume {
        float4 clip;
        float2 at;
        float3 colour;
        float2 kind;
        float4 life;
    };

    FxPlume fxPlume(FRAME_ARGS ENC_ARGS int id) {
        int k = id / 6;
        int q = id - k * 6;
        float2 corner = float2(q == 1 || q == 2 || q == 4 ? 1.0 : -1.0, q == 2 || q == 4 || q == 5 ? 1.0 : -1.0);
        int count = int(ENC(0).x + 0.5);
        FxPlume o;
        bool ribbon = k < count;
        int item = ribbon ? k : k - count;
        float4 a = ENC(1 + item * 4);
        float4 b = ENC(2 + item * 4);
        float4 c = ENC(3 + item * 4);
        float4 e = ENC(4 + item * 4);
        bool engine = item < count;
        float3 world;
        float3 toEye = F.eye.xyz - a.xyz;
        float dist = max(length(toEye), 0.001);
        toEye = toEye / dist;
        if (ribbon) {
            float3 side = cross(b.xyz, toEye);
            float s = length(side);
            side = s > 0.0001 ? side / s : F.right.xyz;
            float along = 0.5 + 0.5 * corner.y;
            float wide = a.w * (1.9 + 3.2 * along);
            world = a.xyz + b.xyz * (along * b.w) + side * (corner.x * wide);
            o.at = float2(corner.x, along);
            o.colour = c.xyz * (c.w * smoothstep(0.02, 0.3, s));
            o.kind = float2(e.z > 0.5 ? 3.0 : 0.0, float(item) * 7.31);
            o.life = float4(e.x, e.y, b.w / max(a.w, 0.001), 0.0);
        } else {
            float size = engine ? a.w * 3.6 : a.w;
            float facing = engine ? smoothstep(-0.25, 0.55, dot(b.xyz, toEye)) : 1.0;
            float pixel = dist * 2.0 * F.forward.w * F.viewport.w;
            float shown = max(size, pixel * 2.5);
            float lift = engine ? 0.0 : min(a.w * 0.12, 3.0);
            world = a.xyz + toEye * lift + F.right.xyz * (corner.x * shown) + F.up.xyz * (corner.y * shown);
            o.at = corner;
            o.life = float4(0.0, 1.0, 0.0, 0.0);
            o.colour = c.xyz * ((e.z > 0.5 ? 0.0 : c.w) * facing * (size * size) / (shown * shown));
            o.kind = float2(engine ? 1.0 : 2.0, float(item) * 3.17);
        }
        o.clip = F.viewProjection * float4(world, 1.0);
        return o;
    }

    float4 fxPlumeColour(FRAME_ARGS float2 at, float3 colour, float2 kind, float4 life) {
        float t = F.eye.w;
        if (kind.x < 0.5 || kind.x > 2.5) {
            bool trail = kind.x > 2.5;
            float u = at.y;
            float s = kind.y;
            float x = at.x * (1.9 + 3.2 * u);
            float edge = 1.0 - smoothstep(0.7, 1.0, abs(at.x));
            float lit = smoothstep(life.x - 0.03, life.x + 0.06, u) * (1.0 - smoothstep(life.y - 0.10, life.y, u));
            if (lit <= 0.0) {
                return float4(0.0, 0.0, 0.0, 0.0);
            }
            if (trail) {
                float3 q = float3(x * 0.55 + s, u * 26.0 - t * 5.5, t * 0.5 + s);
                float sway = fxFbm3(float3(s, u * 7.0 - t * 1.5, t * 0.35), 3);
                float wisps = fxFbm3(q + float3(sway * 1.6, 0.0, 0.0), 4);
                float shape = exp(-(x - sway * 2.6 * u) * (x - sway * 2.6 * u) / (0.5 + 2.2 * u));
                float body = max(0.42 + 1.5 * wisps, 0.0) * shape * smoothstep(0.0, 0.05, u) * (1.0 - u) * (1.0 - u);
                return float4(colour * (body * edge * lit), 0.0);
            }
            float down = smoothstep(0.02, 0.75, u);
            float sway = fxFbm3(float3(s, u * 5.0 - t * 5.2, t * 0.9), 3);
            float lick = fxFbm3(float3(x * 1.7 + s, u * 6.5 - t * 9.0, t * 1.9 + s), 4);
            float curl = fxFbm3(float3(x * 4.2 - s, u * 15.0 - t * 19.0, t * 3.1), 3);
            float bent = x + down * (sway * 1.3 + lick * 0.75) + 0.12 * curl;
            float swell = 1.0 + 0.22 * fxNoise3(float3(s * 2.0, u * 4.0 - t * 6.5, 1.7));
            float body = (0.66 + 0.85 * u) * swell;
            float shell = exp(-bent * bent / (body * body) * 2.4);
            float torn = clamp(1.0 + down * (2.6 * lick + 1.3 * curl - 0.25), 0.0, 2.2);
            float jitter = 0.35 * fxNoise3(float3(t * 9.0, s, 3.0)) + 0.18 * fxNoise3(float3(t * 27.0, s, 8.0));
            float shocks = pow(0.5 + 0.5 * cos(u * 62.0 - 0.9 + jitter), 4.0) * exp(-u * 6.0);
            float waist = (0.30 + 0.20 * abs(sin(u * 31.0 - 0.45 + 0.5 * jitter))) * (1.0 + 0.5 * u);
            float core = exp(-bent * bent / (waist * waist) * 2.0) * exp(-u * 3.4) * (1.0 + 0.55 * curl);
            float rim = exp(-pow((abs(bent) - body * 0.62) / (0.16 + 0.3 * u), 2.0)) * max(lick * 1.8 + 0.25, 0.0);
            float fleck = fxNoise3(float3(bent * 17.0 + s, u * 46.0 - t * 33.0, s));
            float sparks = smoothstep(0.66, 0.9, fleck) * exp(-bent * bent * 1.3) * smoothstep(0.04, 0.3, u);
            float beat = 0.86 + 0.10 * fxNoise3(float3(t * 17.0, s * 3.0, 0.5)) + 0.09 * fxNoise3(float3(t * 41.0, s, 5.5));
            float fade = (1.0 - smoothstep(0.55, 1.0, u)) * exp(-u * 1.9) * smoothstep(0.0, 0.012, u);
            float3 hot = mix(colour, float3(1.0, 1.0, 1.0) * max(max(colour.x, colour.y), colour.z), 0.6);
            float3 far_ = mix(colour, float3(0.50, 0.46, 1.0) * colour.z, 0.40 * down);
            float3 c = far_ * (shell * torn * 0.62 + rim * 0.34) + hot * (core * (1.5 + 3.6 * shocks) + sparks * 0.9);
            return float4(c * (fade * beat * edge * lit), 0.0);
        }
        float r = length(at);
        if (r >= 1.0) {
            return float4(0.0, 0.0, 0.0, 0.0);
        }
        float rim = (1.0 - r) * (1.0 - r);
        float halo = 0.012 / (r * r + 0.012);
        float cross_ = kind.x > 1.5 ? 0.0 : 0.25 * exp(-abs(at.y) * 60.0) * rim;
        return float4(colour * (rim * (halo * 2.2 + 0.05) + cross_), 0.0);
    }
    """

    private static let metal = """
    struct FxPlumeOut {
        float4 clip [[position]];
        float2 at;
        float3 colour;
        float2 kind [[flat]];
        float4 life [[flat]];
    };

    vertex FxPlumeOut fx_plume_vertex(uint id [[vertex_id]], constant Frame &F [[buffer(1)]], constant float4 *P [[buffer(3)]]) {
        FxPlume d = fxPlume(F, P, int(id));
        FxPlumeOut o;
        o.clip = d.clip;
        o.at = d.at;
        o.colour = d.colour;
        o.kind = d.kind;
        o.life = d.life;
        return o;
    }

    fragment float4 fx_plume_fragment(FxPlumeOut in [[stage_in]], constant Frame &F [[buffer(1)]]) {
        return fxPlumeColour(F, in.at, in.colour, in.kind, in.life);
    }
    """

    private static let glsl = """
    #ifdef VERTEX_STAGE
    out vec2 fxAt;
    out vec3 fxTint;
    flat out vec2 fxKind;
    flat out vec4 fxLife;
    void fx_plume_vertex() {
        FxPlume d = fxPlume(gl_VertexID);
        gl_Position = d.clip;
        fxAt = d.at;
        fxTint = d.colour;
        fxKind = d.kind;
        fxLife = d.life;
    }
    #endif
    #ifdef FRAGMENT_STAGE
    in vec2 fxAt;
    in vec3 fxTint;
    flat in vec2 fxKind;
    flat in vec4 fxLife;
    out vec4 result;
    void fx_plume_fragment() {
        result = fxPlumeColour(fxAt, fxTint, fxKind, fxLife);
    }
    #endif
    """
}
