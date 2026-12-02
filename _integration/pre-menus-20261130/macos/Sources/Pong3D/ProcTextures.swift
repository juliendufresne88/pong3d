import CoreGraphics
import Foundation
import ImageIO
import Metal
import simd

/* Textures procédurales haute résolution (1024 x 1024, tuilables) pour les raquettes et la balle.
 * Générées au lancement, sans aucun fichier externe (voir assets/LICENCES-textures.txt).
 * Chaque matériau produit : albédo RGB + alpha (découpe : cordage, trous de padel), normal map RGB + rugosité (alpha).
 * Tranches du tableau de textures : 0 bois, 1 caoutchouc à picots, 2 cordage tissé, 3 grip enroulé,
 * 4 métal brossé, 5 fibre de carbone sergé, 6 mousse EVA perforée (padel), 7 liège, 8 balle celluloïd. */
enum ProcTex {
    static let N = 1024
    static let sliceCount = 9
    static let names = ["bois", "caoutchouc-picots", "cordage", "grip-enroule", "metal-brosse",
                        "carbone", "mousse-padel", "liege", "balle"]

    struct Px { var c: SIMD3<Float>; var a: Float; var h: Float; var r: Float }

    @inline(__always) static func hash2(_ x: Int, _ y: Int, _ s: Int) -> Float {
        var h = UInt32(truncatingIfNeeded: x &* 374761393 &+ y &* 668265263 &+ s &* 1442695041)
        h = (h ^ (h >> 13)) &* 1274126177
        h ^= h >> 16
        return Float(h & 0xFFFFFF) / Float(0x1000000)
    }
    @inline(__always) static func wrap(_ a: Int, _ n: Int) -> Int { ((a % n) + n) % n }
    @inline(__always) static func sstep(_ a: Float, _ b: Float, _ x: Float) -> Float {
        if a == b { return x < a ? 0 : 1 }
        let t = min(max((x - a) / (b - a), 0), 1)
        return t * t * (3 - 2 * t)
    }
    @inline(__always) static func frac(_ x: Float) -> Float { x - floor(x) }

    /* Bruit de valeur périodique : fx x fy cellules par tuile. */
    static func vn(_ u: Float, _ v: Float, _ fx: Int, _ fy: Int, _ s: Int) -> Float {
        let x = u * Float(fx), y = v * Float(fy)
        let xi = Int(floor(x)), yi = Int(floor(y))
        let tx = x - floor(x), ty = y - floor(y)
        let ux = tx * tx * (3 - 2 * tx), uy = ty * ty * (3 - 2 * ty)
        let a = hash2(wrap(xi, fx), wrap(yi, fy), s)
        let b = hash2(wrap(xi + 1, fx), wrap(yi, fy), s)
        let c = hash2(wrap(xi, fx), wrap(yi + 1, fy), s)
        let d = hash2(wrap(xi + 1, fx), wrap(yi + 1, fy), s)
        return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy
    }
    static func fbm(_ u: Float, _ v: Float, _ fx: Int, _ fy: Int, _ s: Int, _ oct: Int) -> Float {
        var sum: Float = 0, amp: Float = 0.5, tot: Float = 0
        var ffx = fx, ffy = fy
        for o in 0..<oct {
            sum += amp * vn(u, v, ffx, ffy, s + o * 31)
            tot += amp
            amp *= 0.5
            ffx *= 2; ffy *= 2
        }
        return sum / tot
    }
    /* Centre le plus proche d'un pavage hexagonal périodique (nx colonnes, ny rangées paires). */
    static func hex(_ u: Float, _ v: Float, _ nx: Int, _ ny: Int) -> (d: Float, id: Int) {
        let j0 = Int(floor(v * Float(ny)))
        var best: Float = 1e9
        var bid = 0
        for dj in -1...1 {
            let j = j0 + dj
            let off: Float = (wrap(j, ny) & 1) == 1 ? 0.5 : 0
            let i0 = Int(floor(u * Float(nx) - off))
            for di in -1...1 {
                let i = i0 + di
                let cu = (Float(i) + off + 0.5) / Float(nx)
                let cv = (Float(j) + 0.5) / Float(ny)
                let dx = (u - cu) * Float(nx)
                let dy = (v - cv) * Float(nx)
                let d = (dx * dx + dy * dy).squareRoot()
                if d < best { best = d; bid = wrap(i, nx) + wrap(j, ny) * 4096 }
            }
        }
        return (best, bid)
    }

    // MARK: matériaux

    static func wood(_ u: Float, _ v: Float) -> Px {
        let w = fbm(u, v, 3, 6, 11, 4)
        let d = v * 9 + (w - 0.5) * 1.7 + (vn(u, v, 2, 3, 5) - 0.5) * 0.6
        let ring = frac(d)
        let late = sstep(0.55, 0.97, ring) * (1 - sstep(0.97, 1.0, ring))
        let streak = fbm(u, v, 6, 200, 23, 3)
        let pore = vn(u, v, 48, 520, 41)
        let t = min(max(0.25 + late * 0.55 + (streak - 0.5) * 0.45, 0), 1)
        let light = SIMD3<Float>(0.86, 0.64, 0.38), dark = SIMD3<Float>(0.52, 0.31, 0.15)
        var c = light + (dark - light) * t
        c *= 0.94 + 0.12 * pore
        let h = 0.20 * streak + 0.10 * (1 - pore) + 0.2 * late
        return Px(c: c, a: 1, h: h, r: 0.50 + 0.25 * pore)
    }

    static func rubber(_ u: Float, _ v: Float) -> Px {
        let (d, id) = hex(u, v, 16, 18)
        let R: Float = 0.40
        var z: Float = 0
        if d < R { z = (1 - (d / R) * (d / R)).squareRoot() }
        let jitter = hash2(id, 3, 7)
        let grain = fbm(u, v, 64, 64, 9, 3)
        let lum = (0.42 + 0.52 * z) * (0.92 + 0.10 * jitter) * (0.92 + 0.14 * grain)
        let h = 0.9 * z + 0.05 * grain
        return Px(c: SIMD3<Float>(repeating: lum), a: 1, h: h, r: 0.72 - 0.30 * z)
    }

    static func stringMat(_ u: Float, _ v: Float) -> Px {
        let n: Float = 8
        let fu = frac(u * n), fv = frac(v * n)
        let i = Int(floor(u * n)), j = Int(floor(v * n))
        let s: Float = ((i + j) & 1) == 0 ? 1 : -1
        let hs = abs(fv - 0.5), vs = abs(fu - 0.5)
        let W: Float = 0.19
        let mH = sstep(W + 0.035, W - 0.035, hs)
        let mV = sstep(W + 0.035, W - 0.035, vs)
        let profH = (max(0, 1 - (hs / W) * (hs / W))).squareRoot()
        let profV = (max(0, 1 - (vs / W) * (vs / W))).squareRoot()
        let bumpH = exp(-pow((fu - 0.5) * 3.6, 2))
        let bumpV = exp(-pow((fv - 0.5) * 3.6, 2))
        let hH = mH * profH * (0.75 + 0.30 * s * bumpH)
        let hV = mV * profV * (0.75 - 0.30 * s * bumpV)
        let fibreH = vn(u, v, 12, 480, 17)
        let fibreV = vn(u, v, 480, 12, 19)
        let fib = hH >= hV ? fibreH : fibreV
        let col = SIMD3<Float>(0.93, 0.91, 0.80) * (0.88 + 0.16 * fib)
        return Px(c: col, a: max(mH, mV), h: max(hH, hV), r: 0.38)
    }

    static func grip(_ u: Float, _ v: Float) -> Px {
        let b = frac(u * 5 + v * 2)
        let ramp = sstep(0.0, 0.10, b) * (0.55 + 0.45 * b)
        let (d, _) = hex(u, v, 40, 16)
        let perf = d < 0.2 ? (1 - d / 0.2) : 0
        let leather = fbm(u, v, 60, 60, 29, 3)
        let h = ramp * 0.7 + leather * 0.15 - perf * 0.25
        let edge = 0.74 + 0.26 * sstep(0.0, 0.2, b)
        let lum = (0.56 + 0.14 * leather) * edge * (1 - 0.35 * perf)
        return Px(c: SIMD3<Float>(repeating: lum), a: 1, h: h, r: 0.82)
    }

    static func metal(_ u: Float, _ v: Float) -> Px {
        let n = fbm(u, v, 3, 300, 53, 3)
        let n2 = vn(u, v, 6, 700, 59)
        let lum = 0.66 + 0.30 * (n - 0.5) + 0.08 * (n2 - 0.5)
        return Px(c: SIMD3<Float>(0.80, 0.82, 0.86) * lum, a: 1, h: n * 0.2 + n2 * 0.1, r: 0.30 + 0.18 * n)
    }

    static func carbon(_ u: Float, _ v: Float) -> Px {
        let n: Float = 28
        let fu = frac(u * n), fv = frac(v * n)
        let i = Int(floor(u * n)), j = Int(floor(v * n))
        let warpOver = ((i + j) & 3) < 2
        let across = warpOver ? fu : fv
        let along = warpOver ? fv : fu
        let prof = sin(across * Float.pi)
        let fib = warpOver ? vn(u, v, 90, 6, 61) : vn(u, v, 6, 90, 67)
        let sheen = pow(prof, 2) * (0.5 + 0.5 * cos(along * 2 * Float.pi))
        let lum = 0.09 + 0.13 * prof + 0.08 * sheen + 0.04 * (fib - 0.5)
        let h = prof * 0.8 + 0.1 * fib
        return Px(c: SIMD3<Float>(lum, lum, lum * 1.05), a: 1, h: h, r: 0.26)
    }

    static func padelFoam(_ u: Float, _ v: Float) -> Px {
        let (d, _) = hex(u, v, 8, 10)
        let R: Float = 0.30
        let alpha = sstep(R, R + 0.03, d)
        let bevel = sstep(R, R + 0.12, d) * (1 - sstep(R + 0.12, R + 0.2, d)) * 0.5
        let grain = fbm(u, v, 128, 128, 71, 3)
        let sand = vn(u, v, 256, 256, 73)
        let lum = 0.56 * (0.80 + 0.30 * grain) * (0.9 + 0.2 * sand)
        let h = 0.5 * grain + 0.3 * sand + bevel
        return Px(c: SIMD3<Float>(repeating: lum), a: alpha, h: h, r: 0.85)
    }

    static func cork(_ u: Float, _ v: Float) -> Px {
        let n1 = fbm(u, v, 24, 24, 79, 3)
        let n2 = vn(u, v, 80, 80, 83)
        let speck = sstep(0.60, 0.72, n2)
        var c = SIMD3<Float>(0.68, 0.49, 0.30) * (0.72 + 0.55 * n1)
        c *= 1 - 0.45 * speck
        return Px(c: c, a: 1, h: n1 * 0.6 + n2 * 0.4 - speck * 0.2, r: 0.86)
    }

    static func ball(_ u: Float, _ v: Float) -> Px {
        let peel = fbm(u, v, 96, 48, 89, 3)
        let seam = sstep(0.006, 0.0, abs(v - 0.5))
        let dx = (u - 0.25) * 2, dy = v - 0.66
        let dd = (dx * dx + dy * dy).squareRoot()
        let ring = sstep(0.008, 0.0, abs(dd - 0.055)) + sstep(0.012, 0.0, dd)
        var c = SIMD3<Float>(repeating: 0.97 - 0.05 * peel)
        c = c * (1 - 0.5 * seam)
        c = c + (SIMD3<Float>(0.25, 0.32, 0.55) - c) * min(ring, 1) * 0.85
        return Px(c: c, a: 1, h: peel * 0.25 - seam * 0.5, r: 0.38)
    }

    static func gen(_ k: Int, _ u: Float, _ v: Float) -> Px {
        switch k {
        case 0: return wood(u, v)
        case 1: return rubber(u, v)
        case 2: return stringMat(u, v)
        case 3: return grip(u, v)
        case 4: return metal(u, v)
        case 5: return carbon(u, v)
        case 6: return padelFoam(u, v)
        case 7: return cork(u, v)
        default: return ball(u, v)
        }
    }
    static let strength: [Float] = [3.0, 9.0, 8.0, 6.0, 1.5, 4.0, 5.0, 4.0, 1.2]

    final class SliceBox: @unchecked Sendable {
        private let lock = NSLock()
        var items = [SliceData?](repeating: nil, count: ProcTex.sliceCount)
        func set(_ k: Int, _ s: SliceData) { lock.lock(); items[k] = s; lock.unlock() }
    }

    struct SliceData { var albedo: [UInt8]; var normal: [UInt8] }

    static func makeSlice(_ k: Int) -> SliceData {
        let n = N
        var alb = [UInt8](repeating: 0, count: n * n * 4)
        var nrm = [UInt8](repeating: 0, count: n * n * 4)
        var hgt = [Float](repeating: 0, count: n * n)
        for y in 0..<n {
            let v = (Float(y) + 0.5) / Float(n)
            for x in 0..<n {
                let u = (Float(x) + 0.5) / Float(n)
                let p = gen(k, u, v)
                let o = (y * n + x) * 4
                alb[o] = UInt8(min(max(p.c.x, 0), 1) * 255)
                alb[o + 1] = UInt8(min(max(p.c.y, 0), 1) * 255)
                alb[o + 2] = UInt8(min(max(p.c.z, 0), 1) * 255)
                alb[o + 3] = UInt8(min(max(p.a, 0), 1) * 255)
                hgt[y * n + x] = p.h
                nrm[o + 3] = UInt8(min(max(p.r, 0), 1) * 255)
            }
        }
        let S = strength[k] * 6
        for y in 0..<n {
            for x in 0..<n {
                let xl = wrap(x - 1, n), xr = wrap(x + 1, n), yu = wrap(y - 1, n), yd = wrap(y + 1, n)
                let dx = (hgt[y * n + xr] - hgt[y * n + xl]) * 0.5 * S
                let dy = (hgt[yd * n + x] - hgt[yu * n + x]) * 0.5 * S
                let l = (dx * dx + dy * dy + 1).squareRoot()
                let o = (y * n + x) * 4
                nrm[o] = UInt8(min(max((-dx / l * 0.5 + 0.5), 0), 1) * 255)
                nrm[o + 1] = UInt8(min(max((-dy / l * 0.5 + 0.5), 0), 1) * 255)
                nrm[o + 2] = UInt8(min(max((1 / l * 0.5 + 0.5), 0), 1) * 255)
            }
        }
        return SliceData(albedo: alb, normal: nrm)
    }

    static func savePNG(_ bytes: [UInt8], to path: String) {
        let n = N
        guard let prov = CGDataProvider(data: Data(bytes) as CFData),
              let img = CGImage(width: n, height: n, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: n * 4,
                                space: CGColorSpaceCreateDeviceRGB(),
                                bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedLast.rawValue),
                                provider: prov, decode: nil, shouldInterpolate: false, intent: .defaultIntent),
              let dest = CGImageDestinationCreateWithURL(URL(fileURLWithPath: path) as CFURL, "public.png" as CFString, 1, nil)
        else { return }
        CGImageDestinationAddImage(dest, img, nil)
        CGImageDestinationFinalize(dest)
    }

    /* Construit les deux tableaux de textures (albédo, normales) avec mipmaps. */
    static func build(device: MTLDevice, queue: MTLCommandQueue) -> (albedo: MTLTexture, normal: MTLTexture, ms: Double)? {
        let t0 = Date()
        let box = SliceBox()
        DispatchQueue.concurrentPerform(iterations: sliceCount) { k in
            let s = makeSlice(k)
            box.set(k, s)
        }
        let slices = box.items
        let d = MTLTextureDescriptor()
        d.textureType = .type2DArray
        d.pixelFormat = .rgba8Unorm
        d.width = N; d.height = N
        d.arrayLength = sliceCount
        d.mipmapLevelCount = Int(log2(Float(N))) + 1
        d.usage = [.shaderRead]
        d.storageMode = .shared
        guard let ta = device.makeTexture(descriptor: d), let tn = device.makeTexture(descriptor: d) else { return nil }
        ta.label = "raquettes-albedo"; tn.label = "raquettes-normales"
        let region = MTLRegionMake2D(0, 0, N, N)
        for k in 0..<sliceCount {
            guard let s = slices[k] else { return nil }
            s.albedo.withUnsafeBytes { ta.replace(region: region, mipmapLevel: 0, slice: k, withBytes: $0.baseAddress!, bytesPerRow: N * 4, bytesPerImage: N * N * 4) }
            s.normal.withUnsafeBytes { tn.replace(region: region, mipmapLevel: 0, slice: k, withBytes: $0.baseAddress!, bytesPerRow: N * 4, bytesPerImage: N * N * 4) }
        }
        if let dir = ProcessInfo.processInfo.environment["PONG3D_DUMP_TEX"] {
            for k in 0..<sliceCount {
                if let s = slices[k] {
                    savePNG(s.albedo, to: "\(dir)/tex-\(names[k])-albedo.png")
                    savePNG(s.normal, to: "\(dir)/tex-\(names[k])-normale.png")
                }
            }
        }
        if let cb = queue.makeCommandBuffer(), let blit = cb.makeBlitCommandEncoder() {
            blit.generateMipmaps(for: ta)
            blit.generateMipmaps(for: tn)
            blit.endEncoding()
            cb.commit()
            cb.waitUntilCompleted()
        }
        return (ta, tn, Date().timeIntervalSince(t0) * 1000)
    }
}
