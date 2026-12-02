import Foundation
import Metal
import simd

// A3 — Passe de textures des arènes (02) et des tables (08), Pong 3D alpha 1.0 (30 nov. 2026, La Tannante).
//
// Interface : `A3Textures.material("nom")` renvoie une texture Metal (albédo, mipmaps).
//   1. `A3Textures.provider` (nom → albédo) est branché automatiquement sur TextureLibrary (assets/textures-cc0,
//      Poly Haven / ambientCG, CC0) au setup ; l'intégrateur peut le remplacer. Chaque nom candidat lui est demandé.
//   2. Sinon, ou si aucun nom n'est trouvé : texture PROCÉDURALE de repli (256², tuilable, mipmaps), générée ici.
// Les textures sont mises en cache par nom de matériau (une seule copie, réutilisée par toutes les arènes).
//
// Rendu : « détail multiplicatif ». On dessine des plans fins (quads) sur le sol, le mur gauche, les gradins,
// le plafond et la table ; le fragment renvoie albédo / moyenne de l'albédo (mip le plus bas), donc une
// modulation centrée sur 1 qui ajoute grain, joints et fibres SANS changer la couleur moyenne ni l'éclairage
// déjà calculés. Une force (0…1) par surface règle l'effet ; la table reste très discrète (lisibilité de la balle).

// A3TEX-PURE-BEGIN  (génération procédurale sans Metal : testée seule par textures/test/run-test.sh)

/// Matériaux voulus. `candidates` = noms essayés auprès de la bibliothèque CC0 (voir textures-wishlist.txt).
enum A3Mat: Int, CaseIterable {
    case woodFloor, concrete, bleachers, fabric, tableFelt, brick, stone, tile, plaster, metal, cobble, logs, sandstone, adobe, terrazzo

    var key: String {
        ["wood_floor", "concrete", "bleachers", "seat_fabric", "table_felt", "brick", "stone_blocks", "tile",
         "plaster", "metal_plate", "cobblestone", "wood_logs", "sandstone", "adobe", "terrazzo"][rawValue]
    }
    var candidates: [String] {
        switch self {
        case .woodFloor: return ["wood_floor", "bois-parquet", "WoodFloor041", "wood_floor_deck"]
        case .concrete:  return ["concrete", "beton", "Concrete034"]
        case .bleachers: return ["bleachers", "bois-vieux", "beton-brosse", "MetalPlates006"]
        case .fabric:    return ["seat_fabric", "tissu-laine", "Fabric026"]
        case .tableFelt: return ["table_felt", "tissu-laine", "moquette", "Fabric030"]
        case .brick:     return ["brick", "brique-rouge", "brique", "Bricks076C"]
        case .stone:     return ["stone_blocks", "pierre", "castle_brick_07"]
        case .tile:      return ["tile", "carrelage-terracotta", "Tiles074"]
        case .plaster:   return ["plaster", "platre", "Plaster001"]
        case .metal:     return ["metal_plate", "metal-plaque", "Metal032"]
        case .cobble:    return ["cobblestone", "pave", "PavingStones070"]
        case .logs:      return ["wood_logs", "bois-planches", "Wood066"]
        case .sandstone: return ["sandstone", "pierre", "Rock030"]
        case .adobe:     return ["adobe", "argile-adobe", "Ground054"]
        case .terrazzo:  return ["terrazzo", "Terrazzo009"]
        }
    }
}

/// Jeu de matériaux d'une arène : sol, mur gauche, gradins, plafond.
struct A3RoomMats { let floor: A3Mat; let wall: A3Mat; let stands: A3Mat; let ceiling: A3Mat }

enum A3Regions {
    static func mats(_ ai: Int) -> A3RoomMats {
        func m(_ f: A3Mat, _ w: A3Mat, _ s: A3Mat = .bleachers, _ c: A3Mat = .metal) -> A3RoomMats {
            A3RoomMats(floor: f, wall: w, stands: s, ceiling: c)
        }
        switch ai {
        case 0:  return m(.woodFloor, .brick)                 /* Manhattan : parquet, brique */
        case 1:  return m(.sandstone, .adobe)                 /* Grand Canyon : grès, adobe */
        case 2:  return m(.woodFloor, .plaster)               /* Venice / SF : planches, stuc */
        case 3:  return m(.tile, .adobe, .bleachers, .logs)   /* San Antonio : tomettes, adobe, vigas */
        case 4:  return m(.terrazzo, .plaster)                /* Miami : terrazzo, stuc */
        case 5:  return m(.woodFloor, .brick)                 /* Chicago */
        case 6:  return m(.woodFloor, .brick)                 /* Boston */
        case 7:  return m(.sandstone, .sandstone)             /* Red Rocks */
        case 8:  return m(.stone, .stone)                     /* Chichén Itzá */
        case 9:  return m(.tile, .adobe)                      /* Guadalajara : talavera, adobe */
        case 10: return m(.terrazzo, .stone)                  /* CDMX : granito, tezontle */
        case 11: return m(.concrete, .stone)                  /* Monterrey */
        case 12: return m(.tile, .adobe)                      /* Oaxaca : tomettes, adobe */
        case 13: return m(.woodFloor, .logs, .bleachers, .logs) /* Baïkal : isba */
        case 14: return m(.cobble, .brick)                    /* Place Rouge */
        case 15: return m(.stone, .plaster)                   /* Saint-Pétersbourg */
        case 16: return m(.stone, .plaster)                   /* Kazan */
        case 17: return m(.concrete, .brick)                  /* Iekaterinbourg */
        case 18: return m(.cobble, .stone)                    /* Vieux-Québec */
        case 19: return m(.cobble, .brick)                    /* Gastown */
        case 20: return m(.woodFloor, .stone)                 /* Toronto / Ottawa */
        case 21: return m(.woodFloor, .logs, .bleachers, .logs) /* Calgary */
        case 22: return m(.woodFloor, .brick)                 /* Winnipeg */
        case 23: return m(.woodFloor, .stone)                 /* Peggy's Cove : quai, granit */
        case 24: return m(.sandstone, .logs)                  /* Hopewell / pont couvert */
        case 25: return m(.woodFloor, .logs, .bleachers, .logs) /* Saskatchewan : silo */
        case 26: return m(.woodFloor, .plaster)               /* St. John's */
        default: return m(.concrete, .concrete)
        }
    }
}

enum A3Proc {
    static let N = 256
    @inline(__always) static func h(_ x: Int, _ y: Int, _ s: Int) -> Float {
        var v = UInt32(truncatingIfNeeded: x &* 374761393 &+ y &* 668265263 &+ s &* 1442695041)
        v = (v ^ (v >> 13)) &* 1274126177
        v ^= v >> 16
        return Float(v & 0xFFFFFF) / Float(0x1000000)
    }
    /* bruit de valeur périodique */
    static func vn(_ u: Float, _ v: Float, _ f: Int, _ s: Int) -> Float {
        let x = u * Float(f), y = v * Float(f)
        let xi = Int(floor(x)), yi = Int(floor(y))
        let tx = x - floor(x), ty = y - floor(y)
        let ux = tx * tx * (3 - 2 * tx), uy = ty * ty * (3 - 2 * ty)
        func g(_ a: Int, _ b: Int) -> Float { h(((a % f) + f) % f, ((b % f) + f) % f, s) }
        let a = g(xi, yi), b = g(xi + 1, yi), c = g(xi, yi + 1), d = g(xi + 1, yi + 1)
        return (a + (b - a) * ux) * (1 - uy) + (c + (d - c) * ux) * uy
    }
    static func fbm(_ u: Float, _ v: Float, _ f: Int, _ s: Int) -> Float {
        var sum: Float = 0, amp: Float = 0.5, tot: Float = 0, ff = f
        for o in 0..<4 { sum += amp * vn(u, v, ff, s + o * 17); tot += amp; amp *= 0.5; ff *= 2 }
        return sum / tot
    }
    @inline(__always) static func ss(_ a: Float, _ b: Float, _ x: Float) -> Float {
        let t = min(max((x - a) / (b - a), 0), 1); return t * t * (3 - 2 * t)
    }
    /* joint de grille : 0 dans le mortier, 1 au cœur du bloc */
    @inline(__always) static func grout(_ fu: Float, _ fv: Float, _ w: Float) -> Float {
        let du = min(fu, 1 - fu), dv = min(fv, 1 - fv)
        return ss(0, w, min(du, dv))
    }

    /// Albédo RGB (0…1) du matériau procédural en (u, v) ∈ [0,1)².
    static func sample(_ m: A3Mat, _ u: Float, _ v: Float) -> SIMD3<Float> {
        let n = fbm(u, v, 8, m.rawValue * 11)
        switch m {
        case .woodFloor:
            /* lames de 1/6, décalées ; fibres et cernes le long de u */
            let row = Int(floor(v * 6)), off = h(row, 0, 3)
            let fu = (u * 2 + off).truncatingRemainder(dividingBy: 1), fv = v * 6 - Float(row)
            let gr = grout(fu, fv, 0.02)
            let fib = 0.5 + 0.5 * sin((v * 6 * 40) + fbm(u * 2, v, 4, row) * 9)
            let tone = 0.75 + 0.25 * h(row, Int(floor(u * 2 + off)) % 2, 5)   /* % 2 : tuilable */
            let b = (0.55 + 0.2 * fib + 0.15 * n) * tone
            return SIMD3(0.62, 0.42, 0.24) * b * (0.55 + 0.45 * gr) * 1.6
        case .concrete:
            let sp = h(Int(u * 256), Int(v * 256), 9) > 0.985 ? Float(0.7) : 1
            let b = 0.55 + 0.3 * n + 0.08 * vn(u, v, 64, 4)
            return SIMD3(0.58, 0.58, 0.56) * b * sp * 1.4
        case .bleachers:
            /* lattes alu horizontales + rivets */
            let fv = (v * 8).truncatingRemainder(dividingBy: 1)
            let slat = ss(0.0, 0.08, fv) * ss(1.0, 0.92, fv)
            let brush = 0.9 + 0.1 * vn(u, v, 64, 7)
            let fu = (u * 4).truncatingRemainder(dividingBy: 1)
            let rv = (abs(fu - 0.5) < 0.03 && abs(fv - 0.5) < 0.09) ? Float(0.6) : 1
            return SIMD3(0.7, 0.72, 0.75) * (0.45 + 0.55 * slat) * brush * rv
        case .fabric:
            let wx = 0.5 + 0.5 * sin(u * Float.pi * 2 * 64), wy = 0.5 + 0.5 * sin(v * Float.pi * 2 * 64)
            let over = (Int(u * 64) + Int(v * 64)) % 2 == 0 ? wx : wy
            return SIMD3(0.5, 0.5, 0.55) * (0.7 + 0.3 * over) * (0.9 + 0.2 * n)
        case .tableFelt:
            let b = 0.88 + 0.12 * vn(u, v, 128, 2) + 0.06 * (n - 0.5)
            return SIMD3(0.5, 0.5, 0.5) * b
        case .brick:
            let row = Int(floor(v * 8)), fv = v * 8 - Float(row)
            let fu0 = u * 4 + (row % 2 == 0 ? 0 : 0.5)
            let fu = fu0 - floor(fu0)
            let gr = grout(fu, fv, 0.06)
            let t = 0.7 + 0.3 * h(Int(floor(fu0)) & 3, row, 13)
            let brick = SIMD3<Float>(0.62, 0.27, 0.18) * t * (0.8 + 0.4 * n)
            return simd_mix(SIMD3(0.7, 0.68, 0.62) * (0.8 + 0.2 * n), brick, SIMD3(repeating: gr))
        case .stone:
            let row = Int(floor(v * 4)), fv = v * 4 - Float(row)
            let fu0 = u * 2 + h(row, 1, 21) * 0.5
            let fu = fu0 - floor(fu0)
            let gr = grout(fu, fv, 0.05)
            let t = 0.75 + 0.25 * h(Int(floor(fu0)) & 1, row, 23)
            let pit = 0.8 + 0.25 * fbm(u, v, 16, 31)
            return SIMD3(0.62, 0.6, 0.55) * t * pit * (0.45 + 0.55 * gr) * 1.2
        case .tile:
            let fu = (u * 4).truncatingRemainder(dividingBy: 1), fv = (v * 4).truncatingRemainder(dividingBy: 1)
            let gr = grout(fu, fv, 0.04)
            let glaze = 0.9 + 0.1 * h(Int(u * 4), Int(v * 4), 41)
            let motif = (abs(fu - 0.5) + abs(fv - 0.5) < 0.22) ? Float(0.82) : 1
            return SIMD3(0.75, 0.55, 0.42) * glaze * motif * (0.55 + 0.45 * gr) * 1.15
        case .plaster:
            let b = 0.7 + 0.3 * fbm(u, v, 6, 51) + 0.05 * vn(u, v, 96, 52)
            return SIMD3(0.8, 0.75, 0.66) * b
        case .metal:
            let fu = (u * 2).truncatingRemainder(dividingBy: 1), fv = (v * 2).truncatingRemainder(dividingBy: 1)
            let gr = grout(fu, fv, 0.015)
            let b = 0.8 + 0.12 * vn(u, v, 128, 61) + 0.1 * n
            return SIMD3(0.55, 0.57, 0.6) * b * (0.6 + 0.4 * gr)
        case .cobble:
            /* pavés en cellules (Voronoï simple 6x6) */
            let x = u * 6, y = v * 6
            let xi = Int(floor(x)), yi = Int(floor(y))
            var d1: Float = 9, d2: Float = 9, id = 0
            for j in -1...1 { for i in -1...1 {
                let cx = xi + i, cy = yi + j
                let wx = ((cx % 6) + 6) % 6, wy = ((cy % 6) + 6) % 6
                let px = Float(cx) + 0.25 + 0.5 * h(wx, wy, 71), py = Float(cy) + 0.25 + 0.5 * h(wx, wy, 72)
                let d = simd_length(SIMD2(px - x, py - y))
                if d < d1 { d2 = d1; d1 = d; id = wx * 7 + wy } else if d < d2 { d2 = d }
            } }
            let edge = ss(0.0, 0.12, d2 - d1)
            let t = 0.7 + 0.3 * h(id, 0, 73)
            return SIMD3(0.55, 0.53, 0.5) * t * (0.8 + 0.3 * n) * (0.4 + 0.6 * edge) * 1.25
        case .logs:
            let row = Int(floor(v * 5)), fv = v * 5 - Float(row)
            let round = sqrt(max(0, 1 - (2 * fv - 1) * (2 * fv - 1)))
            let bark = 0.8 + 0.2 * vn(u, v, 64, 81 + row)
            return SIMD3(0.5, 0.34, 0.2) * (0.35 + 0.65 * round) * bark * 1.4
        case .sandstone:
            let strata = 0.5 + 0.5 * sin(v * Float.pi * 2 * 9 + fbm(u, v, 4, 91) * 6)
            return SIMD3(0.78, 0.48, 0.3) * (0.7 + 0.18 * strata + 0.2 * (n - 0.5))
        case .adobe:
            /* briques de terre crue enduites, enduit écaillé par endroits */
            let row = Int(floor(v * 5)), fv = v * 5 - Float(row)
            let fu0 = u * 3 + (row % 2 == 0 ? 0 : 0.5)
            let gr = grout(fu0 - floor(fu0), fv, 0.05)
            let skin = ss(0.45, 0.6, fbm(u, v, 4, 101))
            let b = (0.7 + 0.25 * n) * (1 - (1 - gr) * (1 - skin) * 0.35)
            return SIMD3(0.76, 0.55, 0.38) * b
        case .terrazzo:
            let chip = h(Int(u * 96), Int(v * 96), 111) > 0.8 ? 0.7 + 0.5 * h(Int(u * 96), Int(v * 96), 112) : Float(1)
            return SIMD3(0.8, 0.78, 0.74) * (0.85 + 0.1 * n) * chip
        }
    }

    /// Pixels BGRA8 (format Metal .bgra8Unorm) d'une tuile N×N.
    static func pixels(_ m: A3Mat, size: Int = N) -> [UInt8] {
        var px = [UInt8](repeating: 255, count: size * size * 4)
        for y in 0..<size {
            for x in 0..<size {
                let c = simd_clamp(sample(m, (Float(x) + 0.5) / Float(size), (Float(y) + 0.5) / Float(size)),
                                   SIMD3<Float>(repeating: 0), SIMD3<Float>(repeating: 1))
                let i = (y * size + x) * 4
                px[i] = UInt8(c.z * 255); px[i + 1] = UInt8(c.y * 255); px[i + 2] = UInt8(c.x * 255)
            }
        }
        return px
    }
}
// A3TEX-PURE-END

/// Point d'accès unique, que l'intégrateur relie à TextureLibrary (CC0) sans toucher aux sections.
enum A3Textures {
    /// Bibliothèque CC0 : nom → texture albédo (avec mipmaps de préférence). nil = repli procédural.
    nonisolated(unsafe) static var provider: ((String) -> MTLTexture?)? = nil
    nonisolated(unsafe) private static var cache: [Int: MTLTexture] = [:]
    nonisolated(unsafe) private static var sources: [Int: String] = [:]

    /// Texture du matériau : bibliothèque CC0 si branchée et si un nom candidat existe, sinon procédurale.
    static func material(_ m: A3Mat, _ k: SectionKit) -> MTLTexture? {
        if let t = cache[m.rawValue] { return t }
        if let p = provider {
            for n in m.candidates { if let t = p(n) { cache[m.rawValue] = t; sources[m.rawValue] = n; return t } }
        }
        guard let t = procedural(m, k) else { return nil }
        cache[m.rawValue] = t; sources[m.rawValue] = "procédural"
        return t
    }
    /// Branche automatiquement la bibliothèque CC0 du jeu (TextureLibrary, assets/textures-cc0) si personne ne l'a fait.
    /// `configure` est idempotent ; un nom absent (source « procédural ») renvoie nil → repli procédural A3.
    static func bindLibrary(_ k: SectionKit) {
        guard provider == nil else { return }
        TextureLibrary.configure(device: k.device)
        provider = { n in
            let m = TextureLibrary.material(n)
            return m.source == "procédural" ? nil : m.albedo
        }
    }
    /// Variante par nom (« wood_floor », « brick »…), comme TextureLibrary.material("nom").
    static func material(_ name: String, _ k: SectionKit) -> MTLTexture? {
        if let m = A3Mat.allCases.first(where: { $0.key == name || $0.candidates.contains(name) }) { return material(m, k) }
        return provider?(name)
    }
    /// D'où vient chaque texture (journal / README).
    static func sourceOf(_ m: A3Mat) -> String { sources[m.rawValue] ?? "?" }

    private static func procedural(_ m: A3Mat, _ k: SectionKit) -> MTLTexture? {
        let n = A3Proc.N
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: n, height: n, mipmapped: true)
        d.usage = [.shaderRead]
        d.storageMode = .shared
        guard let t = k.device.makeTexture(descriptor: d) else { return nil }
        let px = A3Proc.pixels(m)
        px.withUnsafeBytes { raw in
            t.replace(region: MTLRegionMake2D(0, 0, n, n), mipmapLevel: 0, withBytes: raw.baseAddress!, bytesPerRow: n * 4)
        }
        if let cb = k.queue.makeCommandBuffer(), let bl = cb.makeBlitCommandEncoder() {
            bl.generateMipmaps(for: t); bl.endEncoding(); cb.commit(); cb.waitUntilCompleted()
        }
        return t
    }
}

/// Un plan texturé : origine (centre), axes U et V (longueur = taille), répétitions, force du détail.
struct A3Quad {
    var origin: SIMD4<Float>
    var axisU: SIMD4<Float>
    var axisV: SIMD4<Float>
    var params: SIMD4<Float>   // x répétitions U, y répétitions V, z force (0…1), w réservé
}

private let a3TexShader = """
#include <metal_stdlib>
using namespace metal;
struct Uniforms { float4x4 viewProj; float4 camera; float4 light; float4 params; float4 lightColor; float4 fog; };
struct Quad { float4 origin; float4 axisU; float4 axisV; float4 params; };
struct VO { float4 pos [[position]]; float2 uv; float3 world; float strength; };
vertex VO a3TexVS(uint vid [[vertex_id]], uint iid [[instance_id]],
                  constant Uniforms &u [[buffer(1)]], const device Quad *q [[buffer(2)]]) {
    const float2 c[6] = { float2(0,0), float2(1,0), float2(1,1), float2(0,0), float2(1,1), float2(0,1) };
    Quad Q = q[iid];
    float2 k = c[vid];
    float3 w = Q.origin.xyz + (k.x - 0.5) * Q.axisU.xyz + (k.y - 0.5) * Q.axisV.xyz;
    VO o;
    o.pos = u.viewProj * float4(w, 1.0);
    o.uv = k * Q.params.xy;
    o.world = w;
    o.strength = Q.params.z;
    return o;
}
fragment float4 a3TexPS(VO i [[stage_in]], constant Uniforms &u [[buffer(1)]],
                        texture2d<float> tex [[texture(0)]], sampler s [[sampler(0)]]) {
    float3 t = tex.sample(s, i.uv).rgb;
    float3 avg = tex.sample(s, float2(0.5), level(16.0)).rgb;      /* mip 1x1 = moyenne */
    float3 d = clamp(t / max(avg, float3(0.04)), 0.0, 2.0);
    d = mix(float3(1.0), d, i.strength);
    float dist = length(u.camera.xyz - i.world);
    float f = saturate(1.0 - exp(-u.fog.w * max(dist - 8.0, 0.0)));
    d = mix(d, float3(1.0), f);
    return float4(d * 0.5, 1.0);                                    /* fondu : 2 × src × dst = d × dst */
}
"""

/// Moteur de rendu partagé par 02 et 08 : un pipeline, un échantillonneur (mipmaps + anisotrope x8),
/// un état de profondeur en lecture seule. Un appel de dessin par matériau.
final class A3TexturePass {
    private var pipe: MTLRenderPipelineState?
    private var depth: MTLDepthStencilState?
    private var samp: MTLSamplerState?
    private var bufs: [MTLBuffer] = []
    private var ring = 0
    private(set) var kit: SectionKit?

    func setup(_ k: SectionKit) -> Bool {
        kit = k
        A3Textures.bindLibrary(k)
        /* Préchargement au setup (pas de saccade à la 1re apparition d'une arène) ; idempotent, cache partagé. */
        for m in A3Mat.allCases { _ = A3Textures.material(m, k) }
        do {
            let lib = try k.device.makeLibrary(source: a3TexShader, options: MTLCompileOptions())
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = lib.makeFunction(name: "a3TexVS")
            d.fragmentFunction = lib.makeFunction(name: "a3TexPS")
            d.colorAttachments[0].pixelFormat = k.colorFormat
            d.depthAttachmentPixelFormat = k.depthFormat
            d.colorAttachments[0].isBlendingEnabled = true
            d.colorAttachments[0].rgbBlendOperation = .add
            d.colorAttachments[0].sourceRGBBlendFactor = .destinationColor
            d.colorAttachments[0].destinationRGBBlendFactor = .sourceColor
            d.colorAttachments[0].alphaBlendOperation = .add
            d.colorAttachments[0].sourceAlphaBlendFactor = .zero
            d.colorAttachments[0].destinationAlphaBlendFactor = .one
            pipe = try k.device.makeRenderPipelineState(descriptor: d)
        } catch {
            fputs("A3 textures : pipeline : \(error)\n", stderr)
            return false
        }
        let ds = MTLDepthStencilDescriptor()
        ds.depthCompareFunction = .lessEqual
        ds.isDepthWriteEnabled = false
        depth = k.device.makeDepthStencilState(descriptor: ds)
        let sd = MTLSamplerDescriptor()
        sd.minFilter = .linear; sd.magFilter = .linear; sd.mipFilter = .linear
        sd.sAddressMode = .repeat; sd.tAddressMode = .repeat
        sd.maxAnisotropy = 8
        samp = k.device.makeSamplerState(descriptor: sd)
        /* 3 tampons tournants (images en vol), 64 plans chacun */
        for _ in 0..<3 {
            if let b = k.device.makeBuffer(length: MemoryLayout<A3Quad>.stride * 64, options: .storageModeShared) { bufs.append(b) }
        }
        return pipe != nil && depth != nil && samp != nil && bufs.count == 3
    }

    /// Dessine des groupes (matériau, plans). Décalage d'arène et alpha de transition appliqués ici.
    func draw(_ enc: MTLRenderCommandEncoder, _ c: SectionContext, _ groups: [(A3Mat, [A3Quad])], shift: Bool = true) {
        guard let pipe, let depth, let samp, let kit, bufs.count == 3 else { return }
        let total = groups.reduce(0) { $0 + $1.1.count }
        guard total > 0 && total <= 64 && (!shift || c.arenaAlpha > 0.01) else { return }
        let buf = bufs[ring]; ring = (ring + 1) % 3
        let p = buf.contents().bindMemory(to: A3Quad.self, capacity: 64)
        enc.setRenderPipelineState(pipe)
        enc.setDepthStencilState(depth)
        enc.setVertexBuffer(c.uniforms, offset: 0, index: 1)
        enc.setFragmentBuffer(c.uniforms, offset: 0, index: 1)
        enc.setFragmentSamplerState(samp, index: 0)
        var n = 0
        for (m, qs) in groups where !qs.isEmpty {
            guard let t = A3Textures.material(m, kit) else { continue }
            let first = n
            for var q in qs {
                if shift { q.origin.x += c.arenaOffsetX; q.params.z *= c.arenaAlpha }
                p[n] = q; n += 1
            }
            enc.setVertexBuffer(buf, offset: first * MemoryLayout<A3Quad>.stride, index: 2)
            enc.setFragmentTexture(t, index: 0)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: qs.count)
        }
    }

    /// Plan horizontal (normale +y) centré en (x, y, z), taille sx × sz, `tile` mètres par répétition.
    static func flat(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sz: Float, tile: Float, _ k: Float) -> A3Quad {
        A3Quad(origin: SIMD4(x, y, z, 1), axisU: SIMD4(sx, 0, 0, 0), axisV: SIMD4(0, 0, sz, 0),
               params: SIMD4(sx / tile, sz / tile, k, 0))
    }
    /// Plan vertical face à +x (mur gauche) : U le long de z, V vertical.
    static func wallX(_ x: Float, _ y: Float, _ z: Float, _ sz: Float, _ sy: Float, tile: Float, _ k: Float) -> A3Quad {
        A3Quad(origin: SIMD4(x, y, z, 1), axisU: SIMD4(0, 0, sz, 0), axisV: SIMD4(0, -sy, 0, 0),
               params: SIMD4(sz / tile, sy / tile, k, 0))
    }
}
