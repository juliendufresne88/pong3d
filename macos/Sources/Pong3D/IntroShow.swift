import CPong3D
import CoreGraphics
import CoreText
import Foundation
import Metal
import simd

/// Niveau de qualité de l'intro (correspond à Léger / Moyen / Hard as Fuck).
enum IntroQuality: Int {
    case light = 0
    case medium = 1
    case hardAsFuck = 2
}

/// Un éclat individuel de cire blanche concassée (précalculé au démarrage, zéro alloc par image).
struct WaxRockPiece {
    var localPos: SIMD3<Float>
    var scale: SIMD3<Float>
    var rot: SIMD3<Float>
    var shade: Float      /* 0.90..1.00 : variation albédo cire / albâtre */
    var glow: Float       /* > 0 près de la fissure interne de l'emblème */
    var variant: UInt8    /* 0, 1 ou 2 : variante de géométrie polyédrique */
    var tierMask: UInt8   /* bit 0 = léger, bit 1 = moyen, bit 2 = hard as fuck */
    var driftDir: SIMD3<Float>
    var spinVel: SIMD3<Float>
}

/// État d'échange chorégraphié pour l'Acte 3 (30 prodiges & Ozzy).
struct IntroRallyPose {
    var active: Bool = false
    var ballPos = SIMD3<Float>(0, 1.4, 0)
    var padL = SIMD3<Float>(0, 1.3, -9.4)
    var padR = SIMD3<Float>(0, 1.3, 9.4)
    var hitL: Float = 0
    var hitR: Float = 0
}

@MainActor
final class IntroShow {
    private(set) var rockMeshes: [(MTLBuffer, Int)] = []
    private var pieces: [WaxRockPiece] = []
    private var dustSeeds: [(SIMD3<Float>, Float, Float)] = []
    private var rng: UInt32 = 0x5A17C0DE

    /* Repère figé de la caméra à t = 0 : le monument est ancré face à l'œil sur la frame 1,
     * puis la caméra orbite doucement autour pour révéler le relief 3D des roches. */
    private let stageOrigin: SIMD3<Float>
    private let stageRight: SIMD3<Float>
    private let stageUp: SIMD3<Float>
    private let stageFwd: SIMD3<Float>

    init?(device: MTLDevice) {
        let eye0 = SIMD3<Float>(13.3333, 16.3809, 38.0952)
        let tgt0 = SIMD3<Float>(0.0, 1.2, -0.87)
        let toTgt = simd_normalize(tgt0 - eye0)
        self.stageFwd = -toTgt /* vers la caméra */
        self.stageRight = simd_normalize(simd_cross(SIMD3<Float>(0, 1, 0), stageFwd))
        self.stageUp = simd_cross(stageFwd, stageRight)
        self.stageOrigin = eye0 + toTgt * 23.5 - stageUp * 0.4

        guard buildRockMeshes(device: device) else { return nil }
        buildMonumentPieces()
        buildDustSeeds()
    }

    private func rnd() -> Float {
        rng ^= rng << 13
        rng ^= rng >> 17
        rng ^= rng << 5
        return Float(rng & 0xFFFF) / 65535.0
    }

    // MARK: - Géométries 3D de roches facettées (cire concassée)

    private func buildRockMeshes(device: MTLDevice) -> Bool {
        let seeds: [UInt32] = [0x11A3B4C5, 0x29F0E1D3, 0x47C8A95B]
        let squash: [SIMD3<Float>] = [
            SIMD3<Float>(1.15, 0.88, 0.96),
            SIMD3<Float>(0.92, 1.16, 0.85),
            SIMD3<Float>(1.08, 0.78, 1.14)
        ]
        for (idx, seed) in seeds.enumerated() {
            let verts = makeFacetedRock(seed: seed, stretch: squash[idx])
            let byteCount = verts.count * MemoryLayout<PgVert>.stride
            guard let buf = device.makeBuffer(bytes: verts, length: byteCount, options: .storageModeShared) else {
                return false
            }
            rockMeshes.append((buf, verts.count))
        }
        return !rockMeshes.isEmpty
    }

    private func makeFacetedRock(seed: UInt32, stretch: SIMD3<Float>) -> [PgVert] {
        /* Octaèdre subdivisé 1 fois (32 triangles) déformé en éclat anguleux de cire concassée. */
        let baseVerts: [SIMD3<Float>] = [
            SIMD3<Float>( 1,  0,  0), SIMD3<Float>(-1,  0,  0),
            SIMD3<Float>( 0,  1,  0), SIMD3<Float>( 0, -1,  0),
            SIMD3<Float>( 0,  0,  1), SIMD3<Float>( 0,  0, -1)
        ]
        let baseTris: [(Int, Int, Int)] = [
            (0, 2, 4), (4, 2, 1), (1, 2, 5), (5, 2, 0),
            (4, 3, 0), (1, 3, 4), (5, 3, 1), (0, 3, 5)
        ]
        func hashDir(_ p: SIMD3<Float>) -> Float {
            let qx = Int32(floor(p.x * 100 + 0.5))
            let qy = Int32(floor(p.y * 100 + 0.5))
            let qz = Int32(floor(p.z * 100 + 0.5))
            var h = UInt32(bitPattern: (qx &* 73856093) ^ (qy &* 19349663) ^ (qz &* 83492791)) ^ seed
            h ^= h >> 15; h &*= 0x2C1B3C6D
            h ^= h >> 12; h &*= 0x297A2D39
            h ^= h >> 15
            return Float(h & 0xFFFF) / 65535.0
        }
        func perturb(_ v: SIMD3<Float>) -> SIMD3<Float> {
            let n = simd_normalize(v)
            let r = 0.68 + 0.56 * hashDir(n)
            var p = n * r * stretch
            /* Plan de clivage net sur une face pour l'aspect concassé. */
            if p.y > 0.34 { p.y = 0.34 + (p.y - 0.34) * 0.35 }
            if p.z < -0.36 { p.z = -0.36 + (p.z + 0.36) * 0.40 }
            return p * 0.54
        }

        var tris: [(SIMD3<Float>, SIMD3<Float>, SIMD3<Float>)] = []
        for (ia, ib, ic) in baseTris {
            let a = baseVerts[ia], b = baseVerts[ib], c = baseVerts[ic]
            let ab = simd_normalize(a + b)
            let bc = simd_normalize(b + c)
            let ca = simd_normalize(c + a)
            tris.append((a, ab, ca))
            tris.append((ab, b, bc))
            tris.append((ca, bc, c))
            tris.append((ab, bc, ca))
        }

        var out: [PgVert] = []
        out.reserveCapacity(tris.count * 3)
        for (a0, b0, c0) in tris {
            let a = perturb(a0), b = perturb(b0), c = perturb(c0)
            let e1 = b - a, e2 = c - a
            var fn = simd_cross(e1, e2)
            if simd_length_squared(fn) < 1e-8 { fn = SIMD3<Float>(0, 1, 0) }
            else { fn = simd_normalize(fn) }
            /* Vérifie l'orientation sortante depuis l'origine. */
            if simd_dot(fn, (a + b + c) / 3) < 0 { fn = -fn }
            for p in [a, b, c] {
                out.append(PgVert(x: p.x, y: p.y, z: p.z, nx: fn.x, ny: fn.y, nz: fn.z))
            }
        }
        return out
    }

    // MARK: - Sculpture Krackhead Productions en roches de cire blanche

    private func loadDisplayFont(size: CGFloat) -> CTFont {
        for dir in AppPaths.assetDirs("fonts") {
            for name in ["Audiowide-Regular.ttf", "Exo2-Bold.ttf"] {
                let path = dir + "/" + name
                if let dp = CGDataProvider(filename: path),
                   let cgFont = CGFont(dp) {
                    return CTFontCreateWithGraphicsFont(cgFont, size, nil, nil)
                }
            }
        }
        return CTFontCreateWithName("HelveticaNeue-CondensedBlack" as CFString, size, nil)
    }

    private func rasterizeMask(text: String, width: Int, height: Int, fontSize: CGFloat, tracking: CGFloat) -> [UInt8] {
        var bytes = [UInt8](repeating: 0, count: width * height)
        let cs = CGColorSpaceCreateDeviceGray()
        guard let ctx = CGContext(data: &bytes, width: width, height: height,
                                  bitsPerComponent: 8, bytesPerRow: width,
                                  space: cs, bitmapInfo: CGImageAlphaInfo.none.rawValue) else {
            return bytes
        }
        ctx.setFillColor(gray: 0, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))

        let font = loadDisplayFont(size: fontSize)
        let attrs: [NSAttributedString.Key: Any] = [
            NSAttributedString.Key(kCTFontAttributeName as String): font,
            NSAttributedString.Key(kCTForegroundColorAttributeName as String): CGColor(gray: 1, alpha: 1),
            NSAttributedString.Key(kCTKernAttributeName as String): tracking
        ]
        let attrStr = NSAttributedString(string: text, attributes: attrs)
        let line = CTLineCreateWithAttributedString(attrStr)
        var ascent: CGFloat = 0, descent: CGFloat = 0, leading: CGFloat = 0
        let lineW = CGFloat(CTLineGetTypographicBounds(line, &ascent, &descent, &leading))
        let x = (CGFloat(width) - lineW) * 0.5
        let y = (CGFloat(height) - (ascent + descent)) * 0.5 + descent

        ctx.textMatrix = .identity
        ctx.textPosition = CGPoint(x: x, y: y)
        CTLineDraw(line, ctx)
        return bytes
    }

    private func addTextRocks(text: String, maskW: Int, maskH: Int, fontSize: CGFloat, tracking: CGFloat,
                              worldWidth: Float, centerY: Float, zDepth: Float,
                              minStep: Int, chunkBase: Float) {
        let mask = rasterizeMask(text: text, width: maskW, height: maskH, fontSize: fontSize, tracking: tracking)
        let scaleXY = worldWidth / Float(maskW)
        let step = max(2, minStep)
        var idx = 0
        for py in stride(from: 1, to: maskH - 1, by: step) {
            for px in stride(from: 1, to: maskW - 1, by: step) {
                let v = mask[py * maskW + px]
                if v < 110 { continue }

                /* Vérifie la proximité du contour pour sculpter des arêtes nettes et des gros éclats au cœur. */
                var neighborsOn = 0
                for dy in -2...2 {
                    for dx in -2...2 {
                        let nx = min(max(px + dx * 2, 0), maskW - 1)
                        let ny = min(max(py + dy * 2, 0), maskH - 1)
                        if mask[ny * maskW + nx] >= 110 { neighborsOn += 1 }
                    }
                }
                let isEdge = neighborsOn < 21
                let coreFrac = Float(neighborsOn) / 25.0

                let jx = (rnd() - 0.5) * Float(step) * 0.65
                let jy = (rnd() - 0.5) * Float(step) * 0.65
                let wx = (Float(px) + jx - Float(maskW) * 0.5) * scaleXY
                /* CGContext a y vers le haut en mémoire inversée selon la matrice texte :
                 * py = 0 est le haut du tampon si on lit par lignes -> on inverse y pour le 3D. */
                let wy = centerY + (Float(maskH) * 0.5 - (Float(py) + jy)) * scaleXY

                /* Relief en dôme : plus épais au centre des traits, effilé sur les bords. */
                let dome = (0.35 + 0.65 * coreFrac) * zDepth
                let layers = (coreFrac > 0.78 && (idx % 2 == 0)) ? 2 : 1
                for layer in 0..<layers {
                    let zOff = layer == 0 ? (dome * (0.2 + 0.8 * rnd())) : (-dome * (0.15 + 0.55 * rnd()))
                    let sMul = chunkBase * (isEdge ? (0.68 + 0.34 * rnd()) : (0.95 + 0.55 * rnd()))
                    let sx = sMul * (0.80 + 0.45 * rnd())
                    let sy = sMul * (0.78 + 0.45 * rnd())
                    let sz = sMul * (0.85 + 0.50 * rnd())

                    /* Tous les contours restent présents dès le mode Léger ; le cœur s'étoffe en Moyen / Hard. */
                    var tMask: UInt8 = 0b100
                    if isEdge ? (idx % 2 == 0) : (idx % 5 == 0) { tMask |= 0b001 }
                    if isEdge || (idx % 2 == 0) { tMask |= 0b010 }

                    let drift = simd_normalize(SIMD3<Float>(wx * 0.12 + (rnd() - 0.5) * 1.4,
                                                            1.4 + rnd() * 2.2,
                                                            0.6 + rnd() * 1.8))
                    pieces.append(WaxRockPiece(
                        localPos: SIMD3<Float>(wx, wy, zOff),
                        scale: SIMD3<Float>(sx, sy, sz),
                        rot: SIMD3<Float>(rnd() * 6.28, rnd() * 6.28, rnd() * 6.28),
                        shade: 0.91 + 0.09 * rnd(),
                        glow: 0,
                        variant: UInt8(idx % 3),
                        tierMask: tMask,
                        driftDir: drift,
                        spinVel: SIMD3<Float>((rnd() - 0.5) * 3.0, (rnd() - 0.5) * 3.0, (rnd() - 0.5) * 3.0)
                    ))
                    idx += 1
                }
            }
        }
    }

    private func buildEmblemRocks() {
        /* Emblème « Krackhead » au-dessus du titre : anneau octogonal fracturé + sphère / couronne de cire. */
        let cy: Float = 3.85
        let ringR: Float = 2.35
        let segs = 168
        for i in 0..<segs {
            let a = Float(i) / Float(segs) * 6.2831853
            /* Fissure diagonale marquée (en haut à droite et en bas à gauche) : identité « Krackhead ». */
            let crackDistA = abs(sin(a - 0.72))
            if crackDistA < 0.085 { continue }

            let nearCrack = crackDistA < 0.22
            let subCount = nearCrack ? 5 : 4
            for k in 0..<subCount {
                let rad = ringR + (rnd() - 0.5) * 0.42 + (k == 0 ? 0 : (rnd() - 0.5) * 0.28)
                let z = (rnd() - 0.5) * 0.72
                let px = cos(a) * rad
                let py = cy + sin(a) * rad
                let s = (nearCrack ? 0.18 : 0.23) * (0.7 + 0.65 * rnd())
                var tMask: UInt8 = 0b100
                if k < 2 { tMask |= 0b010 }
                if k == 0 && (i % 2 == 0) { tMask |= 0b001 }
                pieces.append(WaxRockPiece(
                    localPos: SIMD3<Float>(px, py, z),
                    scale: SIMD3<Float>(s * (0.8 + 0.4 * rnd()), s * (0.8 + 0.4 * rnd()), s * (0.85 + 0.4 * rnd())),
                    rot: SIMD3<Float>(rnd() * 6.28, rnd() * 6.28, rnd() * 6.28),
                    shade: 0.92 + 0.08 * rnd(),
                    glow: nearCrack ? 0.55 : 0.05,
                    variant: UInt8((i + k) % 3),
                    tierMask: tMask,
                    driftDir: simd_normalize(SIMD3<Float>(cos(a) * 1.4, sin(a) * 1.1 + 1.2, 0.8 + rnd())),
                    spinVel: SIMD3<Float>((rnd() - 0.5) * 3.6, (rnd() - 0.5) * 3.6, (rnd() - 0.5) * 3.6)
                ))
            }
        }

        /* Balle centrale fissurée + éclats de couronne sculptés à l'intérieur de l'anneau. */
        let orbCount = 260
        for i in 0..<orbCount {
            let u = Float(i) / Float(orbCount)
            let phi = acos(1 - 2 * u)
            let theta = 2.3999632 * Float(i) /* spirale de Fibonacci */
            let r: Float = 1.08 + (rnd() - 0.5) * 0.14
            var p = SIMD3<Float>(sin(phi) * cos(theta), cos(phi), sin(phi) * sin(theta)) * r
            /* Séparation nette le long de la fissure diagonale. */
            let split = p.x * 0.75 + p.y * 0.66
            if abs(split) < 0.09 { continue }
            p += SIMD3<Float>(split > 0 ? 0.12 : -0.12, split > 0 ? 0.09 : -0.09, 0)
            p.y += cy
            let s: Float = 0.16 + 0.12 * rnd()
            var tMask: UInt8 = 0b100
            if i % 2 == 0 { tMask |= 0b010 }
            if i % 4 == 0 { tMask |= 0b001 }
            pieces.append(WaxRockPiece(
                localPos: p,
                scale: SIMD3<Float>(s, s * (0.82 + 0.35 * rnd()), s),
                rot: SIMD3<Float>(rnd() * 6.28, rnd() * 6.28, rnd() * 6.28),
                shade: 0.93 + 0.07 * rnd(),
                glow: abs(split) < 0.24 ? 0.72 : 0.08,
                variant: UInt8(i % 3),
                tierMask: tMask,
                driftDir: simd_normalize(SIMD3<Float>(p.x * 0.4, 1.5 + rnd(), 1.2 + rnd())),
                spinVel: SIMD3<Float>((rnd() - 0.5) * 4.0, (rnd() - 0.5) * 4.0, (rnd() - 0.5) * 4.0)
            ))
        }

        /* Trois pointes de couronne fracturée au sommet de l'emblème. */
        let spikes: [(Float, Float, Float)] = [(-0.78, 0.95, -0.35), (0.0, 1.35, 0.0), (0.78, 0.95, 0.35)]
        for (sx, sy, tilt) in spikes {
            for k in 0..<28 {
                let f = Float(k) / 27.0
                let w = (1.0 - f) * 0.36 + 0.05
                let px = sx * (1.0 - f * 0.22) + (rnd() - 0.5) * w + tilt * f * 0.25
                let py = cy + 2.45 + f * sy + (rnd() - 0.5) * 0.10
                let pz = (rnd() - 0.5) * (0.35 * (1.0 - f * 0.5))
                let sc = (0.19 - 0.08 * f) * (0.8 + 0.4 * rnd())
                var tMask: UInt8 = 0b100
                if k % 2 == 0 { tMask |= 0b010 }
                if k % 3 == 0 { tMask |= 0b001 }
                pieces.append(WaxRockPiece(
                    localPos: SIMD3<Float>(px, py, pz),
                    scale: SIMD3<Float>(sc, sc * 1.15, sc),
                    rot: SIMD3<Float>(rnd() * 6.28, rnd() * 6.28, rnd() * 6.28),
                    shade: 0.94 + 0.06 * rnd(),
                    glow: 0.12,
                    variant: UInt8(k % 3),
                    tierMask: tMask,
                    driftDir: simd_normalize(SIMD3<Float>(px * 0.2, 2.0 + rnd(), 0.9)),
                    spinVel: SIMD3<Float>((rnd() - 0.5) * 3.0, (rnd() - 0.5) * 3.0, (rnd() - 0.5) * 3.0)
                ))
            }
        }
    }

    private func buildRubbleBase() {
        /* Éboulis de petites roches de cire concassée sous le mot-symbole. */
        for i in 0..<240 {
            let spreadX = (rnd() - 0.5) * 20.5
            let spreadZ = (rnd() - 0.5) * 4.5
            let py = -4.25 + (rnd() - 0.5) * 0.45 - abs(spreadX) * 0.025
            let s = 0.07 + 0.16 * pow(rnd(), 1.6)
            var tMask: UInt8 = 0b100
            if i % 2 == 0 { tMask |= 0b010 }
            if i % 5 == 0 { tMask |= 0b001 }
            pieces.append(WaxRockPiece(
                localPos: SIMD3<Float>(spreadX, py, spreadZ),
                scale: SIMD3<Float>(s * 1.3, s * 0.65, s * 1.1),
                rot: SIMD3<Float>(rnd() * 6.28, rnd() * 6.28, rnd() * 6.28),
                shade: 0.88 + 0.12 * rnd(),
                glow: 0,
                variant: UInt8(i % 3),
                tierMask: tMask,
                driftDir: SIMD3<Float>((rnd() - 0.5) * 0.8, 1.1 + rnd(), (rnd() - 0.5) * 0.8),
                spinVel: SIMD3<Float>((rnd() - 0.5) * 2.0, (rnd() - 0.5) * 2.0, (rnd() - 0.5) * 2.0)
            ))
        }
    }

    private func buildMonumentPieces() {
        pieces.removeAll(keepingCapacity: true)
        buildEmblemRocks()
        /* KRACKHEAD : large, épais, lisible instantanément à t = 0. */
        addTextRocks(text: "KRACKHEAD", maskW: 760, maskH: 132, fontSize: 94, tracking: 4.0,
                     worldWidth: 19.8, centerY: -0.65, zDepth: 0.56, minStep: 3, chunkBase: 0.115)
        /* PRODUCTIONS : plus fin, espacé, sous KRACKHEAD. */
        addTextRocks(text: "PRODUCTIONS", maskW: 720, maskH: 96, fontSize: 48, tracking: 10.5,
                     worldWidth: 14.4, centerY: -2.80, zDepth: 0.34, minStep: 3, chunkBase: 0.072)
        buildRubbleBase()
    }

    private func buildDustSeeds() {
        dustSeeds.removeAll(keepingCapacity: true)
        for _ in 0..<420 {
            let p = SIMD3<Float>((rnd() - 0.5) * 26.0, (rnd() - 0.5) * 14.0, (rnd() - 0.5) * 8.0)
            dustSeeds.append((p, 0.025 + rnd() * 0.055, rnd() * 6.28))
        }
    }

    private func worldMatrix(_ localPos: SIMD3<Float>, rot: SIMD3<Float>, scale: SIMD3<Float>) -> float4x4 {
        let wp = stageOrigin + stageRight * localPos.x + stageUp * localPos.y + stageFwd * localPos.z
        /* Orientation locale de l'éclat + alignement sur le repère du monument. */
        let mLocal = trsMatrix(0, 0, 0, rot.x, rot.y, rot.z, scale.x, scale.y, scale.z)
        let basis = float4x4(
            SIMD4<Float>(stageRight, 0),
            SIMD4<Float>(stageUp, 0),
            SIMD4<Float>(stageFwd, 0),
            SIMD4<Float>(wp, 1)
        )
        return basis * mLocal
    }

    // MARK: - Rendu des actes

    /// Ajoute les roches de cire blanche (groupées par variante 0..2) et la poussière pendant l'Acte 0.
    /// À t = 0 : 100 % opaque, zéro fondu depuis 0.
    func appendAct0(bv: PgView, quality: IntroQuality,
                    waxBatches: inout [[GPUInstance]], glow: inout [GPUInstance]) {
        guard bv.phase == PG_PHASE_INTRO, bv.intro_act == Int32(PG_INTRO_ACT_STUDIO) else { return }
        let p = bv.intro_act_progress
        let tierBit: UInt8 = 1 << UInt8(quality.rawValue)

        /* Dispersion finale dans les 0,9 dernières secondes de l'Acte 0 (t > 0,82) ; jamais à t = 0 ! */
        let lift = max(0, min(1, (p - 0.82) / 0.18))
        let liftEase = lift * lift * (3 - 2 * lift)
        let alpha = 1.0 - liftEase * liftEase
        if alpha <= 0.01 { return }

        for piece in pieces {
            if (piece.tierMask & tierBit) == 0 { continue }
            let lpBase = piece.localPos
            var lp = lpBase
            var rot = piece.rot
            let sc = piece.scale * (1.0 - 0.35 * liftEase)
            if liftEase > 0 {
                lp += piece.driftDir * (liftEase * 7.5)
                rot += piece.spinVel * (liftEase * 2.2)
            }
            let c = SIMD3<Float>(piece.shade, piece.shade * 0.992, piece.shade * 0.975)
            let v = Int(piece.variant)
            waxBatches[v].append(GPUInstance(
                model: worldMatrix(lp, rot: rot, scale: sc),
                color: SIMD4<Float>(c, alpha),
                extra: SIMD4<Float>(piece.glow + liftEase * 0.35, 0, 0, 0)
            ))
        }

        /* Lueur discrète dans la fissure de l'emblème + poussière de cire en suspension dans la lumière rasante. */
        let t = bv.time_sec
        let seamWorld = stageOrigin + stageUp * 3.85 + stageFwd * 0.15
        let pulse = 0.78 + 0.22 * sin(t * 2.4)
        glow.append(GPUInstance(
            model: trsMatrix(seamWorld.x, seamWorld.y, seamWorld.z, 0, 0, 0, 4.2, 4.2, 2.5),
            color: SIMD4<Float>(0.55, 0.86, 1.0, 0.18 * pulse * alpha),
            extra: SIMD4<Float>(1.0, 0, 0, 0)
        ))

        let dustCap = quality == .hardAsFuck ? dustSeeds.count : (quality == .medium ? 180 : 60)
        for i in 0..<min(dustCap, dustSeeds.count) {
            let (base, sz, ph) = dustSeeds[i]
            let drift = SIMD3<Float>(sin(t * 0.35 + ph) * 0.45,
                                     (t * 0.28 + Float(i) * 0.03).truncatingRemainder(dividingBy: 4.0) - 1.5,
                                     cos(t * 0.30 + ph) * 0.35)
            let lp = base + drift
            let wp = stageOrigin + stageRight * lp.x + stageUp * lp.y + stageFwd * lp.z
            let tw = 0.45 + 0.55 * sin(t * 1.9 + ph)
            let a = (0.14 + 0.24 * tw) * alpha
            glow.append(GPUInstance(
                model: trsMatrix(wp.x, wp.y, wp.z, 0, 0, 0, sz, sz, sz),
                color: SIMD4<Float>(0.98, 0.96, 0.90, a),
                extra: SIMD4<Float>(0.9, 0, 0, 0)
            ))
        }
    }

    /// Ajoute les décors narratifs des Actes 1..5 (portails quantiques, faisceau des 27 salles,
    /// échange rapide des 30 prodiges, résonance des 5 mondes) à l'échelle de `quality`.
    func appendStoryActs(bv: PgView, quality: IntroQuality, accent: SIMD3<Float>, accent2: SIMD3<Float>,
                         opaqueCubes: inout [GPUInstance], litSpheres: inout [GPUInstance],
                         glow: inout [GPUInstance]) -> IntroRallyPose {
        var rally = IntroRallyPose()
        guard bv.phase == PG_PHASE_INTRO else { return rally }
        let act = Int(bv.intro_act)
        let ap = bv.intro_act_progress
        let t = bv.time_sec
        let segMul: Float = quality == .hardAsFuck ? 1.0 : (quality == .medium ? 0.65 : 0.38)

        if act == Int(PG_INTRO_ACT_CITY) {
            /* Acte 1 : trois grands anneaux-portails quantiques au-dessus de la Cité cybernétique. */
            let fade = min(1, ap / 0.14) * min(1, (1 - ap) / 0.12 + 0.25)
            let rings: [(Float, SIMD3<Float>, Float, SIMD3<Float>)] = [
                (11.5, SIMD3<Float>(0, 8.2, -16),  0.42, accent),
                ( 8.6, SIMD3<Float>(0, 8.2, -16), -0.68, accent2),
                ( 5.8, SIMD3<Float>(0, 8.2, -16),  1.05, SIMD3<Float>(0.92, 0.96, 1.0))
            ]
            for (rIdx, (radius, center, speed, col)) in rings.enumerated() {
                let baseCount = Float(48 - rIdx * 8)
                let n = max(12, Int(baseCount * segMul))
                for k in 0..<n {
                    let a = Float(k) / Float(n) * 6.2831853 + t * speed
                    let tilt = Float(rIdx) * 0.32 * sin(t * 0.4 + Float(rIdx))
                    let x = center.x + cos(a) * radius
                    let y = center.y + sin(a) * radius * cos(tilt)
                    let z = center.z + sin(a) * radius * sin(tilt)
                    let segLen: Float = 6.2831853 * radius / Float(n) * 0.72
                    opaqueCubes.append(GPUInstance(
                        model: trsMatrix(x, y, z, 0, 0, a, 0.26, segLen, 0.26),
                        color: SIMD4<Float>(col, min(1, fade)),
                        extra: SIMD4<Float>(1.1, 0, 0, 0)
                    ))
                    if k % 2 == 0 {
                        glow.append(GPUInstance(
                            model: trsMatrix(x, y, z, 0, 0, 0, 0.9, 0.9, 0.9),
                            color: SIMD4<Float>(col, 0.28 * fade),
                            extra: SIMD4<Float>(1.0, 0, 0, 0)
                        ))
                    }
                }
            }
        } else if act == Int(PG_INTRO_ACT_ARENAS) {
            /* Acte 2 : 27 balises de régions en orbite + faisceau de téléportation (« le grand service »). */
            let fade = min(1, ap / 0.14)
            let arenaCount = 27
            let activeIdx = Int(ap * 9.0) % arenaCount
            for i in 0..<arenaCount {
                let a = Float(i) / Float(arenaCount) * 6.2831853 + t * 0.32
                let rad: Float = 13.5 + 1.4 * sin(Float(i) * 1.3 + t)
                let x = cos(a) * rad
                let z = sin(a) * rad
                let y: Float = 6.8 + 0.9 * sin(a * 2.0 + t * 1.4)
                let cols = PongFlagPalette.colors(i)
                let c = cols[i % cols.count]
                let hot: Float = (i == activeIdx) ? 1.55 : 1.0
                litSpheres.append(GPUInstance(
                    model: trsMatrix(x, y, z, 0, 0, 0, 0.45 * hot, 0.45 * hot, 0.45 * hot),
                    color: SIMD4<Float>(c, fade),
                    extra: SIMD4<Float>(i == activeIdx ? 1.2 : 0.4, 0, 0, 0)
                ))
                if i == activeIdx || (quality != .light && i % 3 == 0) {
                    glow.append(GPUInstance(
                        model: trsMatrix(x, y, z, 0, 0, 0, 1.35 * hot, 1.35 * hot, 1.35 * hot),
                        color: SIMD4<Float>(c, (i == activeIdx ? 0.52 : 0.18) * fade),
                        extra: SIMD4<Float>(1.0, 0, 0, 0)
                    ))
                }
            }
            /* Colonne quantique verticale au centre de l'arène en cours de matérialisation. */
            let beamH: Float = 18.0
            let colNow = PongFlagPalette.colors(activeIdx).first ?? accent
            glow.append(GPUInstance(
                model: trsMatrix(0, beamH * 0.5, 0, 0, 0, 0, 3.8, beamH, 3.8),
                color: SIMD4<Float>(colNow, 0.14 * fade),
                extra: SIMD4<Float>(1.0, 0, 0, 0)
            ))
        } else if act == Int(PG_INTRO_ACT_LEAGUE) {
            /* Acte 3 : échange chorégraphié à haute vitesse entre deux prodiges devant Ozzy. */
            rally.active = true
            let hz: Float = 9.2
            let cycle = (t * 1.65).truncatingRemainder(dividingBy: 2.0)
            let forward = cycle < 1.0
            let u = forward ? cycle : (cycle - 1.0)
            let z = forward ? (-hz + u * (2.0 * hz)) : (hz - u * (2.0 * hz))
            let arc = sin(u * .pi) * 1.45
            let x = sin(t * 2.1) * 3.6 * cos(u * .pi * 0.5)
            rally.ballPos = SIMD3<Float>(x, 1.25 + arc, z)
            let xL = sin((t - 0.15) * 2.1) * 3.2
            let xR = sin((t + 0.15) * 2.1) * 3.2
            rally.padL = SIMD3<Float>(xL, 1.45 + 0.35 * cos(t * 3.0), -9.4)
            rally.padR = SIMD3<Float>(xR, 1.45 - 0.35 * cos(t * 3.0),  9.4)
            rally.hitL = (!forward && u > 0.85) ? (u - 0.85) / 0.15 : 0
            rally.hitR = ( forward && u > 0.85) ? (u - 0.85) / 0.15 : 0

            /* Traînée lumineuse de l'échange. */
            let steps = quality == .hardAsFuck ? 18 : (quality == .medium ? 11 : 6)
            for s in 1...steps {
                let back = Float(s) * 0.018
                let ct = max(0, t - back)
                let cyc = (ct * 1.65).truncatingRemainder(dividingBy: 2.0)
                let fwd = cyc < 1.0
                let uu = fwd ? cyc : (cyc - 1.0)
                let zz = fwd ? (-hz + uu * (2.0 * hz)) : (hz - uu * (2.0 * hz))
                let yy = 1.25 + sin(uu * .pi) * 1.45
                let xx = sin(ct * 2.1) * 3.6 * cos(uu * .pi * 0.5)
                let fade = 1.0 - Float(s) / Float(steps + 1)
                let c = accent * (1 - fade) + accent2 * fade
                glow.append(GPUInstance(
                    model: trsMatrix(xx, yy, zz, 0, 0, 0, 0.45 * fade + 0.12, 0.45 * fade + 0.12, 0.45 * fade + 0.12),
                    color: SIMD4<Float>(c, 0.52 * fade),
                    extra: SIMD4<Float>(1.0, 0, 0, 0)
                ))
            }
        } else if act == Int(PG_INTRO_ACT_WORLDS) {
            /* Acte 4 : arcs énergétiques tournants pendant la résonance des 5 mondes. */
            let n = max(8, Int(28 * segMul))
            for k in 0..<n {
                let a = Float(k) / Float(n) * 6.2831853 + t * 1.35
                let r: Float = 11.2 + sin(t * 3.0 + Float(k)) * 0.6
                let x = cos(a) * r
                let z = sin(a) * r
                let y = 2.4 + 2.2 * abs(sin(a * 2.0 + t * 2.0))
                let c = (k % 2 == 0) ? accent : accent2
                glow.append(GPUInstance(
                    model: trsMatrix(x, y, z, 0, 0, 0, 1.1, 1.1, 1.1),
                    color: SIMD4<Float>(c, 0.42),
                    extra: SIMD4<Float>(1.0, 0, 0, 0)
                ))
            }
        }
        return rally
    }
}
