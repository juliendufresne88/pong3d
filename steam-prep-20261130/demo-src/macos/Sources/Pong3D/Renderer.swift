import CPong3D
import CoreGraphics
import CoreText
import Foundation
import Metal
import MetalKit
import simd

// v2 (intégration, Master-Bait) : matériaux + brouillard + ambiance hémisphérique,
// lueurs additives, balle sphérique avec traînée, particules, décor propre à
// chaque monde (pulsé sur le tempo de la musique), polices OFL (Audiowide, Exo 2)
// rendues par CoreText dans un atlas, HUD et menus à pages.

private let shaderSrc = """
#include <metal_stdlib>
using namespace metal;

struct Uniforms {
    float4x4 viewProj;
    float4 camera;
    float4 light;
    float4 params;     // x ambiant, y temps, z pulsation, w monde
    float4 lightColor;
    float4 fog;        // rgb, densité
    float4 bgTop;
    float4 bgBottom;
    float4 accent;
    float4 accent2;
    float4 screen;     // largeur, hauteur, rapport, 0
};
struct Instance {
    float4x4 model;
    float4 color;
    float4 extra;      // x lueur
};
struct VIn {
    float3 pos [[attribute(0)]];
    float3 nrm [[attribute(1)]];
};
struct VOut {
    float4 pos [[position]];
    float3 world;
    float3 nrm;
    float4 color;
    float4 extra;
};

vertex VOut meshVS(VIn in [[stage_in]],
                   constant Uniforms &u [[buffer(1)]],
                   const device Instance *inst [[buffer(2)]],
                   uint iid [[instance_id]]) {
    Instance it = inst[iid];
    VOut o;
    float4 w = it.model * float4(in.pos, 1.0);
    o.pos = u.viewProj * w;
    o.world = w.xyz;
    o.nrm = normalize((it.model * float4(in.nrm, 0.0)).xyz);
    o.color = it.color;
    o.extra = it.extra;
    return o;
}

fragment float4 litPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
    float3 n = normalize(i.nrm);
    float3 v = normalize(u.camera.xyz - i.world);
    float3 l = normalize(u.light.xyz);
    float ndl = saturate(dot(n, l));
    float3 h = normalize(l + v);
    float spec = pow(saturate(dot(n, h)), 48.0) * 0.6;
    float rim = pow(saturate(1.0 - dot(n, v)), 2.5);
    float a = max(u.params.x, 0.34);
    float3 hemi = mix(u.bgBottom.rgb, u.bgTop.rgb, n.y * 0.5 + 0.5);
    float3 base = i.color.rgb;
    float3 lc = u.lightColor.rgb;
    float glow = i.extra.x;
    float pulse = 0.75 + 0.5 * u.params.z;
    float fillL = saturate(dot(n, normalize(v + float3(0.0, 0.8, 0.0)))) * 0.22;
    float3 col = base * (a * (0.75 + 1.1 * hemi) + lc * ndl * (1.0 - a) + lc * fillL)
               + spec * lc + rim * 0.30 * mix(base, u.accent.rgb, 0.5)
               + base * glow * 0.65 * pulse;
    float d = length(u.camera.xyz - i.world);
    float f = saturate(1.0 - exp(-u.fog.w * max(d - 8.0, 0.0)));
    col = mix(col, u.fog.rgb, f * (1.0 - saturate(glow)));
    return float4(col, i.color.a);
}

fragment float4 glowPS(VOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
    float3 n = normalize(i.nrm);
    float3 v = normalize(u.camera.xyz - i.world);
    float k = pow(saturate(abs(dot(n, v))), 2.2);
    return float4(i.color.rgb * k * i.color.a, 0.0);
}

struct BgOut { float4 pos [[position]]; float2 uv; };
vertex BgOut bgVS(uint id [[vertex_id]]) {
    float2 p = float2(float((id << 1) & 2), float(id & 2));
    BgOut o;
    o.pos = float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 1.0, 1.0);
    o.uv = float2(p.x, 1.0 - p.y);
    return o;
}

static float hash21(float2 p) {
    p = fract(p * float2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
static float stars(float2 q, float k, float t, float th) {
    float2 c = floor(q * k);
    float2 f = fract(q * k) - 0.5;
    float h = hash21(c);
    if (h < th) return 0.0;
    float tw = 0.6 + 0.4 * sin(t * (1.0 + h * 3.0) + h * 40.0);
    return smoothstep(0.12, 0.0, length(f)) * tw;
}

fragment float4 bgPS(BgOut i [[stage_in]], constant Uniforms &u [[buffer(1)]]) {
    float2 uv = i.uv;
    float y = uv.y;
    float t = u.params.y;
    float beat = u.params.z;
    float asp = u.screen.z;
    float2 q = float2((uv.x - 0.5) * asp, y);
    int w = int(u.params.w + 0.5);
    float3 col = mix(u.bgBottom.rgb, u.bgTop.rgb, saturate(y));
    float3 A = u.accent.rgb, B = u.accent2.rgb;

    if (w == 0) {
        /* Néon : soleil rayé, horizon, grille en perspective qui défile. */
        float hz = 0.42;
        float2 sc = float2(0.0, hz + 0.13);
        float r = 0.20;
        float ds = length(q - sc);
        float sun = smoothstep(r, r - 0.004, ds);
        float cut = (q.y < sc.y && fract(q.y * 38.0) < 0.38 * (sc.y - q.y) / r * 1.6) ? 0.0 : 1.0;
        col += mix(float3(1.0, 0.85, 0.2), A, saturate((sc.y + r - q.y) / (2.0 * r))) * sun * cut;
        col += A * 0.35 * exp(-ds * 6.0) * (0.7 + 0.5 * beat);
        if (y < hz) {
            float dz = hz - y;
            float z = 1.0 / (dz + 0.015);
            float gx = (uv.x - 0.5) * asp * z * 0.9;
            float gz = z * 0.35 + t * 1.2;
            float lx = smoothstep(0.06, 0.0, abs(fract(gx) - 0.5) - 0.44);
            float lz = smoothstep(0.06, 0.0, abs(fract(gz) - 0.5) - 0.44);
            float fade = smoothstep(0.0, 0.25, dz);
            col = u.bgBottom.rgb * 0.7 + (B * lx + A * lz) * 0.65 * fade * (0.8 + 0.6 * beat);
        }
        col += A * 0.5 * smoothstep(0.012, 0.0, abs(y - hz));
    } else if (w == 1) {
        /* Espace : trois couches d'étoiles, nébuleuse, planète. */
        float s = stars(q + float2(t * 0.004, 0), 60.0, t, 0.965) + stars(q + float2(t * 0.009, 0), 120.0, t, 0.975) * 0.7
                + stars(q, 22.0, t, 0.985) * 1.3;
        col += float3(s) * (0.9 + 0.3 * beat) * (1.0 - 0.9 * u.screen.w); /* section 04 : vieilles étoiles atténuées */
        float neb = sin(q.x * 3.1 + sin(q.y * 4.0 + t * 0.05) * 1.5) * sin(q.y * 2.3 - q.x * 1.2 + t * 0.03);
        col += mix(A, B, saturate(q.y)) * saturate(neb) * 0.18;
        float2 pc = float2(asp * 0.32, 0.22);
        float dp = length(q - pc);
        float pl = smoothstep(0.17, 0.165, dp);
        float sh = saturate(dot(normalize(float3(q - pc, 0.12)), normalize(float3(-0.6, 0.5, 0.6))));
        col = mix(col, mix(B * 0.15, B * 0.9, sh), pl);
        col += A * smoothstep(0.03, 0.0, abs(dp - 0.17)) * 0.6;
    } else if (w == 2) {
        /* Plage : coucher de soleil, mer qui scintille, nuages. */
        float hz = 0.36;
        float2 sc = float2(-asp * 0.18, hz + 0.08);
        float ds = length(q - sc);
        col = mix(float3(1.0, 0.45, 0.35), u.bgTop.rgb, saturate((y - hz) * 1.6));
        col = mix(col, float3(0.35, 0.55, 0.95), saturate((y - 0.75) * 2.5));
        col += float3(1.0, 0.85, 0.45) * smoothstep(0.13, 0.125, ds) + float3(1.0, 0.6, 0.3) * exp(-ds * 4.0) * 0.5;
        float cl = sin(q.x * 6.0 + t * 0.05) * 0.5 + sin(q.x * 13.0 - t * 0.04) * 0.25;
        col = mix(col, float3(1.0, 0.85, 0.85), smoothstep(0.02, 0.0, abs(y - 0.68 - cl * 0.04)) * 0.25);
        if (y < hz) {
            float d = hz - y;
            float3 sea = mix(u.bgBottom.rgb, B * 0.6, saturate(d * 2.0));
            float wave = sin(20.8 / (d + 0.08) + t * 1.5 + sin(uv.x * 30.0) * 0.8);
            float glint = smoothstep(0.85, 1.0, wave) * exp(-abs(q.x - sc.x) * 3.0) * (0.6 + 0.6 * beat);
            col = sea + float3(1.0, 0.85, 0.55) * glint;
        }
    } else if (w == 3) {
        /* Rétro arcade : pixels, étoiles carrées, damier, lignes de balayage. */
        float2 px = floor(float2(uv.x * 100.0 * asp, y * 100.0));
        float h = hash21(px);
        col = float3(0.0);
        if (h > 0.985) col += float3(1.0) * (0.5 + 0.5 * step(0.5, fract(t * (0.5 + h) + h * 9.0))) * (1.0 - 0.85 * u.screen.w);
        if (y < 0.30) {
            float dd = 0.31 - y + 0.02;
            float2 g = floor(float2((uv.x - 0.5) * asp / dd * 2.0, 1.0 / dd + t * 3.0));
            float ch = fmod(abs(g.x + g.y), 2.0);
            col = mix(A * 0.25, B * 0.15, ch) * smoothstep(0.0, 0.2, 0.30 - y);
        }
        col += A * 0.35 * step(abs(y - 0.30), 0.003);
        float fr = step(min(min(uv.x, 1.0 - uv.x), min(y, 1.0 - y)), 0.012);
        col = mix(col, B * (0.6 + 0.4 * beat), fr);
        col *= 0.82 + 0.18 * sin(i.pos.y * 3.14159);
    } else {
        /* Disco : rayons tournants, projecteurs, plancher qui s'allume au tempo. */
        float2 o = q - float2(0.0, 1.05);
        float ang = atan2(o.x, -o.y);
        float rays = smoothstep(0.35, 0.5, abs(fract(ang * 2.2 + t * 0.08) - 0.5) * 2.0);
        col += mix(A, B, fract(ang * 0.5 + 0.5)) * rays * 0.16 * (0.6 + 0.8 * beat);
        for (int k = 0; k < 5; k++) {
            float fk = float(k);
            float2 c = float2(sin(t * (0.3 + fk * 0.07) + fk * 2.0) * asp * 0.4, 0.55 + 0.3 * sin(t * 0.21 + fk));
            float3 sc = (k % 2 == 0) ? A : B;
            col += sc * smoothstep(0.12, 0.0, length(q - c)) * 0.35;
        }
        if (y < 0.28) {
            float dd = 0.30 - y + 0.05;
            float2 g = floor(float2((uv.x - 0.5) * asp * 1.6 / dd, y * 6.0 / dd));
            float h = hash21(g + floor(t * 2.0));
            float on = step(0.55, h);
            col = mix(col * 0.4, mix(A, B, h), on * (0.35 + 0.5 * beat) * smoothstep(0.0, 0.1, 0.28 - y));
        }
    }
    float2 vq = uv - 0.5;
    col *= 1.0 - dot(vq, vq) * 0.9;
    return float4(col, 1.0);
}

struct UIIn {
    float2 pos [[attribute(0)]];
    float2 uv  [[attribute(1)]];
    float4 col [[attribute(2)]];
};
struct UIOut { float4 pos [[position]]; float2 uv; float4 col; };
vertex UIOut uiVS(UIIn i [[stage_in]], constant float2 &screen [[buffer(1)]]) {
    UIOut o;
    float2 ndc;
    ndc.x = (i.pos.x / screen.x) * 2.0 - 1.0;
    ndc.y = 1.0 - (i.pos.y / screen.y) * 2.0;
    o.pos = float4(ndc, 0, 1);
    o.uv = i.uv;
    o.col = i.col;
    return o;
}
fragment float4 uiPS(UIOut i [[stage_in]], texture2d<float> font [[texture(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float a = i.uv.x < -0.5 ? 1.0 : font.sample(s, i.uv).r;
    return float4(i.col.rgb, i.col.a * a);
}
"""

func mat4(_ m: [Float]) -> float4x4 {
    return float4x4(
        SIMD4<Float>(m[0], m[1], m[2], m[3]),
        SIMD4<Float>(m[4], m[5], m[6], m[7]),
        SIMD4<Float>(m[8], m[9], m[10], m[11]),
        SIMD4<Float>(m[12], m[13], m[14], m[15])
    )
}

struct GPUUniforms {
    var viewProj: float4x4
    var camera: SIMD4<Float>
    var light: SIMD4<Float>
    var params: SIMD4<Float>
    var lightColor: SIMD4<Float>
    var fog: SIMD4<Float>
    var bgTop: SIMD4<Float>
    var bgBottom: SIMD4<Float>
    var accent: SIMD4<Float>
    var accent2: SIMD4<Float>
    var screen: SIMD4<Float>
}

struct GPUInstance {
    var model: float4x4
    var color: SIMD4<Float>
    var extra: SIMD4<Float>
}

struct UIVert {
    var pos: SIMD2<Float>
    var uv: SIMD2<Float>
    var col: SIMD4<Float>
}

/// Petits effets visuels pilotés par le client (valeurs 0...1 qui retombent à 0).
struct FeedbackFX {
    var flash: Float = 0
    var color = SIMD3<Float>(1, 1, 1)
    var padL: Float = 0
    var padR: Float = 0
    var ball: Float = 0
    var beat: Float = 0
    var dt: Float = 0
}

private struct Particle {
    var pos: SIMD3<Float>
    var vel: SIMD3<Float>
    var life: Float
    var maxLife: Float
    var color: SIMD3<Float>
    var size: Float
}

// MARK: - Polices (CoreText -> atlas)

private struct Glyph {
    var u0: Float, v0: Float, u1: Float, v1: Float
    var w: Float, h: Float, bx: Float, top: Float, adv: Float
}

enum FontKind: Int { case title = 0, body = 1 }

@MainActor
private final class FontAtlas {
    static let px: CGFloat = 64
    let texture: MTLTexture
    var glyphs: [[UInt32: Glyph]] = [[:], [:]]
    var ascent: [Float] = [48, 48]
    var loadedNames: [String] = ["", ""]

    static func fontDirs() -> [URL] {
        var dirs: [URL] = []
        if let r = Bundle.main.resourceURL { dirs.append(r.appendingPathComponent("fonts")) }
        let exe = URL(fileURLWithPath: CommandLine.arguments.first ?? ".").deletingLastPathComponent()
        dirs.append(exe.appendingPathComponent("../../assets/fonts"))
        dirs.append(URL(fileURLWithPath: FileManager.default.currentDirectoryPath).appendingPathComponent("assets/fonts"))
        return dirs
    }

    static func load(_ file: String, fallback: String, weight: Int?) -> (CTFont, String) {
        for d in fontDirs() {
            let url = d.appendingPathComponent(file)
            guard FileManager.default.fileExists(atPath: url.path),
                  let descs = CTFontManagerCreateFontDescriptorsFromURL(url as CFURL) as? [CTFontDescriptor],
                  var desc = descs.first else { continue }
            if let weight {
                /* Axe de graisse « wght » de la police variable. */
                let tag = NSNumber(value: 0x7767_6874 as UInt32)
                desc = CTFontDescriptorCreateCopyWithVariation(desc, tag, CGFloat(weight))
            }
            return (CTFontCreateWithFontDescriptor(desc, px, nil), file)
        }
        return (CTFontCreateWithName(fallback as CFString, px, nil), fallback)
    }

    init?(device: MTLDevice) {
        let W = 2048, H = 2048
        let (title, tn) = FontAtlas.load("Audiowide-Regular.ttf", fallback: "Avenir Next Heavy", weight: nil)
        let (body, bn) = FontAtlas.load("Exo2.ttf", fallback: "Avenir Next Demi Bold", weight: 600)
        loadedNames = [tn, bn]
        guard let ctx = CGContext(data: nil, width: W, height: H, bitsPerComponent: 8, bytesPerRow: W,
                                  space: CGColorSpaceCreateDeviceGray(), bitmapInfo: CGImageAlphaInfo.none.rawValue) else { return nil }
        ctx.setFillColor(gray: 0, alpha: 1)
        ctx.fill(CGRect(x: 0, y: 0, width: W, height: H))
        ctx.setFillColor(gray: 1, alpha: 1)
        ctx.setShouldAntialias(true)
        var chars: [UInt32] = Array(32...126)
        let extra = "àâäáçéèêëíîïñóôöùûüúÿœæÀÂÄÁÇÉÈÊËÍÎÏÑÓÔÖÙÛÜÚŸŒÆ«»’‘“”–—…·×←→↑↓•‹›%°"
        chars += extra.unicodeScalars.map { $0.value }
        let pad = 3
        var mx = 0, my = 0, rowH = 0
        for (fi, font) in [title, body].enumerated() {
            ascent[fi] = Float(CTFontGetAscent(font))
            for cp in chars {
                guard cp <= 0xFFFF else { continue }
                var uc = UniChar(cp)
                var g: CGGlyph = 0
                if !CTFontGetGlyphsForCharacters(font, &uc, &g, 1) || g == 0 { continue }
                var rect = CGRect.zero
                CTFontGetBoundingRectsForGlyphs(font, .horizontal, &g, &rect, 1)
                var adv = CGSize.zero
                CTFontGetAdvancesForGlyphs(font, .horizontal, &g, &adv, 1)
                if rect.width < 0.5 || rect.height < 0.5 {
                    glyphs[fi][cp] = Glyph(u0: 0, v0: 0, u1: 0, v1: 0, w: 0, h: 0, bx: 0, top: 0, adv: Float(adv.width))
                    continue
                }
                let cw = Int(ceil(rect.width)) + pad * 2
                let ch = Int(ceil(rect.height)) + pad * 2
                if mx + cw > W { mx = 0; my += rowH; rowH = 0 }
                if my + ch > H { break }
                let baseline = CGFloat(H - my - pad) - rect.maxY
                var pos = CGPoint(x: CGFloat(mx + pad) - rect.minX, y: baseline)
                CTFontDrawGlyphs(font, &g, &pos, 1, ctx)
                glyphs[fi][cp] = Glyph(
                    u0: Float(mx) / Float(W), v0: Float(my) / Float(H),
                    u1: Float(mx + cw) / Float(W), v1: Float(my + ch) / Float(H),
                    w: Float(cw), h: Float(ch), bx: Float(rect.minX) - Float(pad), top: Float(rect.maxY) + Float(pad),
                    adv: Float(adv.width))
                mx += cw
                rowH = max(rowH, ch)
            }
            mx = 0; my += rowH; rowH = 0
        }
        guard let data = ctx.data else { return nil }
        let desc = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .r8Unorm, width: W, height: H, mipmapped: false)
        desc.usage = [.shaderRead]
        desc.storageMode = .shared
        guard let tex = device.makeTexture(descriptor: desc) else { return nil }
        tex.replace(region: MTLRegionMake2D(0, 0, W, H), mipmapLevel: 0, withBytes: data, bytesPerRow: W)
        texture = tex
    }

    func glyph(_ cp: UInt32, _ f: Int) -> Glyph? {
        if let g = glyphs[f][cp] { return g }
        if let g = glyphs[1 - f][cp] { return g }
        let fold = pg_glyph_fold(cp)
        if let g = glyphs[f][fold] { return g }
        return glyphs[f][63]
    }
}

// MARK: - Noms des touches (codes clavier macOS, position QWERTY)

func pgKeyName(_ code: Int) -> String {
    let names: [Int: String] = [
        0: "A", 1: "S", 2: "D", 3: "F", 4: "H", 5: "G", 6: "Z", 7: "X", 8: "C", 9: "V", 11: "B", 12: "Q", 13: "W",
        14: "E", 15: "R", 16: "Y", 17: "T", 18: "1", 19: "2", 20: "3", 21: "4", 22: "6", 23: "5", 24: "=", 25: "9",
        26: "7", 27: "-", 28: "8", 29: "0", 30: "]", 31: "O", 32: "U", 33: "[", 34: "I", 35: "P", 37: "L", 38: "J",
        39: "'", 40: "K", 41: ";", 42: "\\", 43: ",", 44: "/", 45: "N", 46: "M", 47: ".", 50: "`",
        36: "Entrée", 48: "Tab", 49: "Espace", 51: "Effacer", 53: "Échap", 76: "Entrée pavé",
        123: "←", 124: "→", 125: "↓", 126: "↑", 115: "Début", 119: "Fin", 116: "Page ↑", 121: "Page ↓", 117: "Suppr",
        82: "Pavé 0", 83: "Pavé 1", 84: "Pavé 2", 85: "Pavé 3", 86: "Pavé 4", 87: "Pavé 5", 88: "Pavé 6",
        89: "Pavé 7", 91: "Pavé 8", 92: "Pavé 9", 65: "Pavé .", 67: "Pavé *", 69: "Pavé +", 75: "Pavé /", 78: "Pavé -",
        122: "F1", 120: "F2", 99: "F3", 118: "F4", 96: "F5", 97: "F6", 98: "F7", 100: "F8", 101: "F9", 109: "F10",
        103: "F11", 111: "F12",
    ]
    return names[code] ?? "Touche \(code)"
}

@MainActor
func pgActionKeys(_ game: UnsafeMutablePointer<PgGame>, _ action: Int) -> String {
    var parts: [String] = []
    for s in 0..<Int(PG_BIND_SLOTS) {
        let k = Int(pg_bind_get(game, Int32(action), Int32(s)))
        if k != Int(PG_KEYCODE_NONE) && k >= 0 { parts.append(pgKeyName(k)) }
    }
    return parts.isEmpty ? "-" : parts.joined(separator: " / ")
}

// MARK: - Rendu

@MainActor
final class MetalRenderer {
    let device: MTLDevice
    let queue: MTLCommandQueue
    let litPipeline: MTLRenderPipelineState
    let glowPipeline: MTLRenderPipelineState
    let bgPipeline: MTLRenderPipelineState
    let uiPipeline: MTLRenderPipelineState
    let depth: MTLDepthStencilState
    let depthRead: MTLDepthStencilState
    let depthOff: MTLDepthStencilState
    let cube: MTLBuffer
    let cubeCount: Int
    let sphere: MTLBuffer
    let sphereCount: Int
    let instances: MTLBuffer
    let uniforms: MTLBuffer
    let uiVerts: MTLBuffer
    private let atlas: FontAtlas
    let cap = 16384
    var sections: [PongSection] = []
    var sectionsReplace: Set<String> = []
    var sectionCtx: SectionContext?
    var quit = QuitDialog()
    let fireworks = FireworksShow()
    let planet = PlanetTravel()
    weak var tournament: TournamentController?
    var bevelFrames = true
    var depthResetPipeline: MTLRenderPipelineState?
    var depthAlwaysWrite: MTLDepthStencilState?
    var wirePipeline: MTLRenderPipelineState?
    var rackets: RacketKit?
    var starPipeline: MTLRenderPipelineState?
    var portraits: [Int: NSImage] = [:]
    var flagImgs: [String: NSImage] = [:]
    var loadShown: Double = 0
    let uiCap = 60000

    private var particles: [Particle] = []
    private var trail: [SIMD3<Float>] = []
    private var rng: UInt32 = 0x1234567
    var particlesOn = true
    var trailOn = true
    /* Pour la souris : lignes du menu (pixels du drawable : x, y, l, h) et caméra de la dernière image. */
    var menuRows: [(Int, SIMD4<Float>)] = []
    var lastViewProj = matrix_identity_float4x4
    var padName = ""
    /* Transition du feuilletage d'arènes (0...1 = terminé). */
    var arenaSlideFrom = 0
    var arenaSlideTo = 0
    var arenaSlide: Float = 1
    var arenaSlideDir: Float = 1
    var arenaSlideClock: Float = 0

    init?(device: MTLDevice) {
        self.device = device
        guard let queue = device.makeCommandQueue() else { return nil }
        self.queue = queue
        let lib: MTLLibrary
        do {
            lib = try device.makeLibrary(source: shaderSrc, options: MTLCompileOptions())
        } catch {
            fputs("Nuanceurs Metal : \(error)\n", stderr)
            return nil
        }

        let vd = MTLVertexDescriptor()
        vd.attributes[0].format = .float3
        vd.attributes[0].offset = 0
        vd.attributes[0].bufferIndex = 0
        vd.attributes[1].format = .float3
        vd.attributes[1].offset = 12
        vd.attributes[1].bufferIndex = 0
        vd.layouts[0].stride = 24

        func blended(_ d: MTLRenderPipelineDescriptor, additive: Bool) {
            d.colorAttachments[0].pixelFormat = .bgra8Unorm
            d.depthAttachmentPixelFormat = .depth32Float
            d.colorAttachments[0].isBlendingEnabled = true
            if additive {
                d.colorAttachments[0].sourceRGBBlendFactor = .one
                d.colorAttachments[0].destinationRGBBlendFactor = .one
                d.colorAttachments[0].sourceAlphaBlendFactor = .zero
                d.colorAttachments[0].destinationAlphaBlendFactor = .one
            } else {
                d.colorAttachments[0].sourceRGBBlendFactor = .sourceAlpha
                d.colorAttachments[0].destinationRGBBlendFactor = .oneMinusSourceAlpha
                d.colorAttachments[0].sourceAlphaBlendFactor = .one
                d.colorAttachments[0].destinationAlphaBlendFactor = .oneMinusSourceAlpha
            }
        }

        let litDesc = MTLRenderPipelineDescriptor()
        litDesc.vertexFunction = lib.makeFunction(name: "meshVS")
        litDesc.fragmentFunction = lib.makeFunction(name: "litPS")
        litDesc.vertexDescriptor = vd
        blended(litDesc, additive: false)

        let glowDesc = MTLRenderPipelineDescriptor()
        glowDesc.vertexFunction = lib.makeFunction(name: "meshVS")
        glowDesc.fragmentFunction = lib.makeFunction(name: "glowPS")
        glowDesc.vertexDescriptor = vd
        blended(glowDesc, additive: true)

        let bgDesc = MTLRenderPipelineDescriptor()
        bgDesc.vertexFunction = lib.makeFunction(name: "bgVS")
        bgDesc.fragmentFunction = lib.makeFunction(name: "bgPS")
        bgDesc.colorAttachments[0].pixelFormat = .bgra8Unorm
        bgDesc.depthAttachmentPixelFormat = .depth32Float

        let drDesc = MTLRenderPipelineDescriptor()
        drDesc.vertexFunction = lib.makeFunction(name: "bgVS")
        drDesc.fragmentFunction = lib.makeFunction(name: "bgPS")
        drDesc.colorAttachments[0].pixelFormat = .bgra8Unorm
        drDesc.colorAttachments[0].writeMask = []
        drDesc.depthAttachmentPixelFormat = .depth32Float
        let drPipe = try? device.makeRenderPipelineState(descriptor: drDesc)
        let uiVD = MTLVertexDescriptor()
        uiVD.attributes[0].format = .float2
        uiVD.attributes[0].offset = 0
        uiVD.attributes[0].bufferIndex = 0
        uiVD.attributes[1].format = .float2
        uiVD.attributes[1].offset = 8
        uiVD.attributes[1].bufferIndex = 0
        uiVD.attributes[2].format = .float4
        uiVD.attributes[2].offset = 16
        uiVD.attributes[2].bufferIndex = 0
        uiVD.layouts[0].stride = 32
        let uiDesc = MTLRenderPipelineDescriptor()
        uiDesc.vertexFunction = lib.makeFunction(name: "uiVS")
        uiDesc.fragmentFunction = lib.makeFunction(name: "uiPS")
        uiDesc.vertexDescriptor = uiVD
        blended(uiDesc, additive: false)

        do {
            litPipeline = try device.makeRenderPipelineState(descriptor: litDesc)
            glowPipeline = try device.makeRenderPipelineState(descriptor: glowDesc)
            bgPipeline = try device.makeRenderPipelineState(descriptor: bgDesc)
            uiPipeline = try device.makeRenderPipelineState(descriptor: uiDesc)
        } catch {
            fputs("Pipeline Metal : \(error)\n", stderr)
            return nil
        }

        let on = MTLDepthStencilDescriptor()
        on.depthCompareFunction = .less
        on.isDepthWriteEnabled = true
        let rd = MTLDepthStencilDescriptor()
        rd.depthCompareFunction = .less
        rd.isDepthWriteEnabled = false
        let off = MTLDepthStencilDescriptor()
        off.depthCompareFunction = .always
        off.isDepthWriteEnabled = false
        guard let depth = device.makeDepthStencilState(descriptor: on),
              let depthRead = device.makeDepthStencilState(descriptor: rd),
              let depthOff = device.makeDepthStencilState(descriptor: off) else { return nil }
        self.depth = depth
        self.depthRead = depthRead
        self.depthOff = depthOff
        let aw = MTLDepthStencilDescriptor()
        aw.depthCompareFunction = .always
        aw.isDepthWriteEnabled = true
        self.depthAlwaysWrite = device.makeDepthStencilState(descriptor: aw)
        self.depthResetPipeline = drPipe

        var cv = [PgVert](repeating: PgVert(), count: 64)
        let cn = Int(cv.withUnsafeMutableBufferPointer { pg_mesh_cube($0.baseAddress, 64) })
        let sn0 = Int(pg_mesh_sphere(nil, 0, 16, 24))
        var sv = [PgVert](repeating: PgVert(), count: max(sn0, 1))
        let sn = Int(sv.withUnsafeMutableBufferPointer { pg_mesh_sphere($0.baseAddress, Int32(sn0), 16, 24) })
        guard cn > 0, sn > 0,
              let cube = device.makeBuffer(bytes: cv, length: cn * MemoryLayout<PgVert>.stride, options: .storageModeShared),
              let sphere = device.makeBuffer(bytes: sv, length: sn * MemoryLayout<PgVert>.stride, options: .storageModeShared)
        else { return nil }
        self.cube = cube
        self.cubeCount = cn
        self.sphere = sphere
        self.sphereCount = sn

        guard let instances = device.makeBuffer(length: cap * MemoryLayout<GPUInstance>.stride, options: .storageModeShared),
              let uniforms = device.makeBuffer(length: MemoryLayout<GPUUniforms>.stride, options: .storageModeShared),
              let uiVerts = device.makeBuffer(length: uiCap * MemoryLayout<UIVert>.stride, options: .storageModeShared),
              let atlas = FontAtlas(device: device) else { return nil }
        self.instances = instances
        self.uniforms = uniforms
        self.uiVerts = uiVerts
        self.atlas = atlas
        self.rackets = RacketKit(device: device, queue: queue)
        if let r = self.rackets {
            fputs(String(format: "Raquettes 3D : textures procédurales prêtes en %.0f ms\n", r.texMs), stderr)
        }
        fireworks.setup(device: device)
        planet.setup(device: device)
        TextureLibrary.configure(device: device)
        let kit = SectionKit(device: device, queue: queue, cube: cube, cubeCount: cubeCount,
                             sphere: sphere, sphereCount: sphereCount, uniforms: uniforms)
        for sec in PongSectionRegistry.make() {
            if sec.setup(kit) {
                sections.append(sec)
                sectionsReplace.formUnion(sec.replaces)
                fputs("Section \(sec.id) branchée\n", stderr)
            } else {
                fputs("Section \(sec.id) ignorée (setup a échoué)\n", stderr)
            }
        }
    }

    var fontNames: [String] { atlas.loadedNames }

    // MARK: particules

    private func rnd() -> Float {
        rng ^= rng << 13
        rng ^= rng >> 17
        rng ^= rng << 5
        return Float(rng & 0xFFFF) / 65535.0
    }

    func burst(at p: SIMD3<Float>, color: SIMD3<Float>, count: Int, speed: Float) {
        guard particlesOn else { return }
        for _ in 0..<count {
            if particles.count >= 500 { particles.removeFirst() }
            let th = rnd() * 6.2831853
            let ph = (rnd() - 0.5) * 3.1
            let s = speed * (0.4 + rnd() * 0.8)
            let v = SIMD3<Float>(cos(th) * cos(ph), abs(sin(ph)) * 0.8 + 0.3, sin(th) * cos(ph)) * s
            let life = 0.45 + rnd() * 0.6
            let tint = color + (SIMD3<Float>(1, 1, 1) - color) * (rnd() * 0.5)
            particles.append(Particle(pos: p, vel: v, life: life, maxLife: life, color: tint, size: 0.10 + rnd() * 0.14))
        }
    }

    private func stepParticles(_ dt: Float) {
        if !particlesOn { particles.removeAll(); return }
        guard dt > 0 else { return }
        var keep: [Particle] = []
        keep.reserveCapacity(particles.count)
        for var p in particles {
            p.life -= dt
            if p.life <= 0 { continue }
            p.vel.y -= 7.5 * dt
            p.vel *= (1 - 0.8 * dt)
            p.pos += p.vel * dt
            if p.pos.y < 0.05 { p.pos.y = 0.05; p.vel.y = abs(p.vel.y) * 0.45 }
            keep.append(p)
        }
        particles = keep
    }

    // MARK: géométrie

    func trs(_ x: Float, _ y: Float, _ z: Float, _ sx: Float, _ sy: Float, _ sz: Float, ry: Float = 0) -> float4x4 {
        var m = [Float](repeating: 0, count: 16)
        m.withUnsafeMutableBufferPointer { pg_mat4_trs($0.baseAddress, x, y, z, 0, ry, 0, sx, sy, sz) }
        return mat4(m)
    }

    func inst(_ m: float4x4, _ c: SIMD3<Float>, _ a: Float, glow: Float = 0) -> GPUInstance {
        GPUInstance(model: m, color: SIMD4<Float>(c, a), extra: SIMD4<Float>(glow, 0, 0, 0))
    }

    // MARK: texte

    func cstr(_ p: UnsafePointer<CChar>?) -> String {
        guard let p else { return "" }
        return String(cString: p)
    }

    func panel(_ ui: inout [UIVert], _ x: Float, _ y: Float, _ w: Float, _ h: Float, _ c: SIMD4<Float>) {
        let u = SIMD2<Float>(-1, -1)
        ui.append(UIVert(pos: SIMD2(x, y), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x + w, y), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x + w, y + h), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x, y), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x + w, y + h), uv: u, col: c))
        ui.append(UIVert(pos: SIMD2(x, y + h), uv: u, col: c))
    }

    func frame(_ ui: inout [UIVert], _ x: Float, _ y: Float, _ w: Float, _ h: Float, _ fill: SIMD4<Float>,
                       _ edge: SIMD4<Float>, _ t: Float) {
        /* Section 7 : tous les cadres de menu passent par le biseau en relief. */
        if bevelFrames { bevelFrame(&ui, x, y, w, h, fill, edge, t); return }
        let side = SIMD4<Float>(edge.x, edge.y, edge.z, edge.w * 0.6)
        panel(&ui, x, y, w, h, fill)
        panel(&ui, x, y, w, t, edge)
        panel(&ui, x, y + h - t, w, t, edge)
        panel(&ui, x, y, t, h, side)
        panel(&ui, x + w - t, y, t, h, side)
    }

    func measure(_ s: String, _ size: Float, _ f: FontKind = .body) -> Float {
        let k = size / Float(FontAtlas.px)
        var w: Float = 0
        for sc in s.unicodeScalars {
            if let g = atlas.glyph(sc.value, f.rawValue) { w += g.adv * k }
        }
        return w
    }

    /// y = haut de la ligne. Renvoie l'abscisse de fin.
    @discardableResult
    func text(_ ui: inout [UIVert], _ x: Float, _ y: Float, _ size: Float, _ s: String, _ c: SIMD4<Float>,
                      _ f: FontKind = .body, shadow: Bool = true) -> Float {
        let k = size / Float(FontAtlas.px)
        if shadow {
            let o = max(1.5, size * 0.05)
            text(&ui, x + o, y + o, size, s, SIMD4<Float>(0, 0, 0, c.w * 0.55), f, shadow: false)
        }
        var pen = x
        let base = y + atlas.ascent[f.rawValue] * k
        for sc in s.unicodeScalars {
            guard let g = atlas.glyph(sc.value, f.rawValue) else { continue }
            if g.w > 0 {
                let x0 = pen + g.bx * k
                let y0 = base - g.top * k
                let x1 = x0 + g.w * k
                let y1 = y0 + g.h * k
                ui.append(UIVert(pos: SIMD2(x0, y0), uv: SIMD2(g.u0, g.v0), col: c))
                ui.append(UIVert(pos: SIMD2(x1, y0), uv: SIMD2(g.u1, g.v0), col: c))
                ui.append(UIVert(pos: SIMD2(x1, y1), uv: SIMD2(g.u1, g.v1), col: c))
                ui.append(UIVert(pos: SIMD2(x0, y0), uv: SIMD2(g.u0, g.v0), col: c))
                ui.append(UIVert(pos: SIMD2(x1, y1), uv: SIMD2(g.u1, g.v1), col: c))
                ui.append(UIVert(pos: SIMD2(x0, y1), uv: SIMD2(g.u0, g.v1), col: c))
            }
            pen += g.adv * k
        }
        return pen
    }

    func textC(_ ui: inout [UIVert], _ cx: Float, _ y: Float, _ size: Float, _ s: String, _ c: SIMD4<Float>,
                       _ f: FontKind = .body) {
        text(&ui, cx - measure(s, size, f) * 0.5, y, size, s, c, f)
    }

    func textR(_ ui: inout [UIVert], _ rx: Float, _ y: Float, _ size: Float, _ s: String, _ c: SIMD4<Float>,
                       _ f: FontKind = .body) {
        text(&ui, rx - measure(s, size, f), y, size, s, c, f)
    }

    /// Titre lumineux : halo en couleur d'accent puis texte.
    func glowTitle(_ ui: inout [UIVert], _ cx: Float, _ y: Float, _ size: Float, _ s: String,
                           _ a: SIMD3<Float>, _ b: SIMD3<Float>, _ pulse: Float) {
        let w = measure(s, size, .title)
        let x = cx - w * 0.5
        let r = size * (0.035 + 0.02 * pulse)
        let offs: [(Float, Float)] = [(-r, 0), (r, 0), (0, -r), (0, r), (-r, -r), (r, r)]
        for (dx, dy) in offs {
            text(&ui, x + dx, y + dy, size, s, SIMD4<Float>(a, 0.22), .title, shadow: false)
        }
        text(&ui, x, y, size, s, SIMD4<Float>(b * 0.35 + SIMD3<Float>(repeating: 0.65), 1), .title)
    }

    // MARK: dessin

    func draw(view: MTKView, game: UnsafeMutablePointer<PgGame>, fx: FeedbackFX = FeedbackFX()) {
        guard let drawable = view.currentDrawable,
              let rpd = view.currentRenderPassDescriptor,
              let cmd = queue.makeCommandBuffer(),
              let enc = cmd.makeRenderCommandEncoder(descriptor: rpd) else { return }

        var bv = PgView()
        pg_view(game, &bv)
        var pal = PgPalette()
        pg_world_palette(bv.world, &pal)
        func v3(_ t: (Float, Float, Float)) -> SIMD3<Float> { SIMD3<Float>(t.0, t.1, t.2) }
        let accent = v3(pal.accent), accent2 = v3(pal.accent2)
        let beat = fx.beat

        var eye: [Float] = [0, 0, 0]
        var tgt: [Float] = [0, 0, 0]
        var upv: [Float] = [0, 1, 0]
        var fov: Float = 50
        var ldir: [Float] = [0, 1, 0]
        var lcol: [Float] = [1, 1, 1]
        var amb: Float = 0.18
        eye.withUnsafeMutableBufferPointer { e in
            tgt.withUnsafeMutableBufferPointer { t in
                upv.withUnsafeMutableBufferPointer { u in
                    pg_scene_camera(game, e.baseAddress, t.baseAddress, u.baseAddress, &fov)
                }
            }
        }
        applyTransitCamera(game, phase: bv.phase, eye: &eye, tgt: &tgt, fov: &fov)
        planet.update(dt: min(max(fx.dt, 0), 0.1))
        planet.applyRoomCamera(eye: &eye, tgt: &tgt, fov: &fov)
        ldir.withUnsafeMutableBufferPointer { d in
            lcol.withUnsafeMutableBufferPointer { c in
                pg_scene_light(game, d.baseAddress, c.baseAddress, &amb)
            }
        }

        let W = Float(view.drawableSize.width)
        let H = Float(view.drawableSize.height)
        let aspect = W / max(H, 1)
        var proj = [Float](repeating: 0, count: 16)
        var look = [Float](repeating: 0, count: 16)
        var vp = [Float](repeating: 0, count: 16)
        proj.withUnsafeMutableBufferPointer { pg_mat4_perspective($0.baseAddress, fov, aspect, 0.1, 300) }
        look.withUnsafeMutableBufferPointer { lk in
            eye.withUnsafeBufferPointer { e in
                tgt.withUnsafeBufferPointer { tg in
                    upv.withUnsafeBufferPointer { u in
                        pg_mat4_look_at(lk.baseAddress, e.baseAddress, tg.baseAddress, u.baseAddress)
                    }
                }
            }
        }
        vp.withUnsafeMutableBufferPointer { o in
            proj.withUnsafeBufferPointer { a in
                look.withUnsafeBufferPointer { b in
                    pg_mat4_mul(o.baseAddress, a.baseAddress, b.baseAddress)
                }
            }
        }

        lastViewProj = mat4(vp)
        menuRows.removeAll()
        var uni = GPUUniforms(
            viewProj: mat4(vp),
            camera: SIMD4<Float>(eye[0], eye[1], eye[2], 1),
            light: SIMD4<Float>(ldir[0], ldir[1], ldir[2], 1),
            params: SIMD4<Float>(amb, bv.time_sec, beat, Float(bv.world)),
            lightColor: SIMD4<Float>(lcol[0], lcol[1], lcol[2], 1),
            fog: SIMD4<Float>(v3(pal.fog), 0.025),
            bgTop: SIMD4<Float>(simd_min(v3(pal.bg_top) * 1.55 + SIMD3<Float>(0.025, 0.03, 0.05), SIMD3<Float>(repeating: 1)), 1),
            bgBottom: SIMD4<Float>(simd_min(v3(pal.bg_bottom) * 1.55 + SIMD3<Float>(0.025, 0.03, 0.05), SIMD3<Float>(repeating: 1)), 1),
            accent: SIMD4<Float>(accent, 1),
            accent2: SIMD4<Float>(accent2, 1),
            screen: SIMD4<Float>(W, H, aspect, sectionsReplace.contains("stars") ? 1 : 0)
        )
        uniforms.contents().copyMemory(from: &uni, byteCount: MemoryLayout<GPUUniforms>.stride)

        stepParticles(fx.dt)
        fireworks.update(dt: fx.dt)
        let ball = SIMD3<Float>(bv.ball.0, bv.ball.1, bv.ball.2)
        let playing = bv.phase == PG_PHASE_PLAY || bv.phase == PG_PHASE_PAUSE
        if bv.phase == PG_PHASE_PLAY && trailOn {
            if let last = trail.first, simd_distance(last, ball) > 4 { trail.removeAll() }
            trail.insert(ball, at: 0)
            if trail.count > 22 { trail.removeLast() }
        } else if !playing || !trailOn {
            trail.removeAll()
        }

        var opaqueCubes: [GPUInstance] = []
        var transCubes: [GPUInstance] = []
        var litSpheres: [GPUInstance] = []
        var transSpheres: [GPUInstance] = []
        var glow: [GPUInstance] = []

        var sceneBoxes = [PgSceneBox](repeating: PgSceneBox(), count: 32)
        let nBoxes = Int(sceneBoxes.withUnsafeMutableBufferPointer { pg_scene_boxes(game, $0.baseAddress, 32) })
        var tableBoxes: [GPUInstance] = []
        for k in 0..<min(nBoxes, sceneBoxes.count) {
            let b = sceneBoxes[k]
            tableBoxes.append(inst(trs(b.pos.0, b.pos.1, b.pos.2, b.size.0, b.size.1, b.size.2),
                                   SIMD3<Float>(b.rgba.0, b.rgba.1, b.rgba.2), b.rgba.3, glow: b.glow))
        }
        /* Contexte commun des sections (arène affichée, caméra, temps). */
        let ctx = makeSectionContext(game: game, bv: bv, dt: fx.dt, beat: beat, eye: eye, tgt: tgt,
                                     vp: mat4(vp), W: W, H: H, accent: accent, accent2: accent2)
        sectionCtx = ctx
        for sec in sections { sec.recolorTable(&tableBoxes, ctx) }
        for i in tableBoxes {
            if i.color.w >= 0.999 { opaqueCubes.append(i) } else { transCubes.append(i) }
        }

        /* Raquettes : matériau lumineux + halo additif. */
        func whiten(_ c: SIMD3<Float>, _ k: Float) -> SIMD3<Float> { c + (SIMD3<Float>(1, 1, 1) - c) * min(max(k, 0), 1) * 0.8 }
        let ps = SIMD3<Float>(bv.paddle_size.0, bv.paddle_size.1, bv.paddle_size.2)
        let padL = SIMD3<Float>(bv.paddle_l.0, bv.paddle_l.1, bv.paddle_l.2)
        let padR = SIMD3<Float>(bv.paddle_r.0, bv.paddle_r.1, bv.paddle_r.2)
        let colL = whiten(v3(pal.paddle_l), fx.padL), colR = whiten(v3(pal.paddle_r), fx.padR)
        let useRackets = rackets != nil
        if !useRackets {
            opaqueCubes.append(inst(trs(padL.x, padL.y, padL.z, ps.x, ps.y, ps.z), colL, 1, glow: 0.55 + fx.padL))
            opaqueCubes.append(inst(trs(padR.x, padR.y, padR.z, ps.x, ps.y, ps.z), colR, 1, glow: 0.55 + fx.padR))
        }
        let haloK: Float = useRackets ? 0.30 : 1.0
        glow.append(inst(trs(padL.x, padL.y, padL.z, ps.x * 1.5, ps.y * 1.9, 1.2), v3(pal.paddle_l), (0.35 + 0.6 * fx.padL) * haloK))
        glow.append(inst(trs(padR.x, padR.y, padR.z, ps.x * 1.5, ps.y * 1.9, 1.2), v3(pal.paddle_r), (0.35 + 0.6 * fx.padR) * haloK))

        /* Balle : sphère, ombre au sol, halo, traînée. */
        let rad = bv.ball_radius * (1 + 0.35 * fx.ball)
        let ballCol = whiten(v3(pal.ball), fx.ball)
        if !useRackets { litSpheres.append(inst(trs(ball.x, ball.y, ball.z, rad * 2, rad * 2, rad * 2), ballCol, 1, glow: 0.9 + fx.ball)) }
        let shadowK = max(0.15, 1 - ball.y / 6)
        /* Contour sombre derrière la balle (lisible sur les tables aux drapeaux clairs). */
        if playing {
            let toB = simd_normalize(ball - SIMD3<Float>(eye[0], eye[1], eye[2]))
            let cp = ball + toB * rad * 1.25
            let d = rad * 2.75
            transSpheres.append(inst(trs(cp.x, cp.y, cp.z, d, d, d), SIMD3<Float>(0.02, 0.02, 0.05), 0.62))
        }
        transSpheres.append(inst(trs(ball.x, 0.012, ball.z, rad * 2.6, 0.01, rad * 2.6), SIMD3<Float>(0, 0, 0), 0.45 * shadowK))
        glow.append(inst(trs(ball.x, ball.y, ball.z, rad * 5, rad * 5, rad * 5), v3(pal.ball), (0.55 + 0.4 * fx.ball + 0.2 * beat) * (useRackets ? 0.55 : 1)))
        if trail.count > 2 {
            let n = Float(trail.count)
            for (k, p) in trail.enumerated() where k > 0 {
                let f = 1 - Float(k) / n
                let c = accent * (1 - f) + v3(pal.ball) * f
                glow.append(inst(trs(p.x, p.y, p.z, rad * 2.4 * f, rad * 2.4 * f, rad * 2.4 * f), c, 0.55 * f))
            }
        }
        for p in particles {
            let f = p.life / p.maxLife
            let s = p.size * (0.4 + 0.6 * f)
            glow.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s * 2.5, s * 2.5, s * 2.5), p.color, f))
            litSpheres.append(inst(trs(p.pos.x, p.pos.y, p.pos.z, s, s, s), p.color, 1, glow: 1.2))
        }
        /* Aide de visée : pointillés lumineux de la trajectoire prévue après le coup. */
        if bv.phase == PG_PHASE_PLAY {
            var pts = [Float](repeating: 0, count: Int(PG_AIM_MAX) * 3)
            let na = Int(pts.withUnsafeMutableBufferPointer { buf in
                buf.baseAddress!.withMemoryRebound(to: (Float, Float, Float).self, capacity: Int(PG_AIM_MAX)) { p in
                    pg_aim_path(game, p, Int32(PG_AIM_MAX))
                }
            })
            if na >= 2 {
                let col = accent
                for i in 0..<(na - 1) {
                    /* Pointillés : un segment sur deux, qui s'estompent. */
                    if i % 2 == 1 { continue }
                    let a = SIMD3<Float>(pts[i * 3], pts[i * 3 + 1], pts[i * 3 + 2])
                    let b = SIMD3<Float>(pts[(i + 1) * 3], pts[(i + 1) * 3 + 1], pts[(i + 1) * 3 + 2])
                    let mid = (a + b) * 0.5
                    let d = simd_distance(a, b)
                    let fade = max(0.15, 1 - Float(i) / Float(max(na - 1, 1)))
                    let rads: Float = 0.11 + 0.04 * fade
                    glow.append(inst(trs(mid.x, mid.y, mid.z, rads * 2, rads * 2, max(d, 0.08)), col, 0.55 * fade + 0.15 * beat))
                    glow.append(inst(trs(a.x, a.y, a.z, rads * 2.8, rads * 2.8, rads * 2.8), col, 0.7 * fade))
                }
            }
        }
        /* Décor 3D propre au monde. */
        let t = bv.time_sec
        if bv.world == Int32(PG_WORLD_DISCO) {
            let y = bv.court_ht + 3.2
            litSpheres.append(inst(trs(0, y, 0, 2.2, 2.2, 2.2, ry: t * 0.8), SIMD3<Float>(0.85, 0.85, 0.9), 1, glow: 0.3 + beat))
            glow.append(inst(trs(0, y, 0, 6, 6, 6), accent, 0.25 + 0.35 * beat))
        } else if bv.world == Int32(PG_WORLD_NEON) || bv.world == Int32(PG_WORLD_RETRO) {
            /* Piliers lumineux aux quatre coins. */
            let hx = bv.court_wid * 0.5 + 0.6, hz = bv.court_len * 0.5 + 0.6
            let corners: [(Float, Float)] = [(-1, -1), (1, -1), (-1, 1), (1, 1)]
            for (sx, sz) in corners {
                opaqueCubes.append(inst(trs(sx * hx, bv.court_ht * 0.5, sz * hz, 0.25, bv.court_ht, 0.25),
                                        sz < 0 ? accent : accent2, 1, glow: 1.0))
            }
        } else if bv.world == Int32(PG_WORLD_PLAGE) {
            /* Ballons de plage posés hors du terrain. */
            let spots: [(Float, Float)] = [(-9.5, -4), (9.0, 3), (-8.5, 6)]
            for (k, s) in spots.enumerated() {
                litSpheres.append(inst(trs(s.0, 0.7, s.1, 1.4, 1.4, 1.4, ry: t * 0.3 + Float(k)),
                                       k % 2 == 0 ? accent : accent2, 1, glow: 0.1))
            }
        } else if bv.world == Int32(PG_WORLD_ESPACE) {
            for k in 0..<6 {
                let a = t * 0.15 + Float(k) * 1.047
                let p = SIMD3<Float>(cos(a) * 15, 4 + sin(a * 2) * 1.5, sin(a) * 15)
                litSpheres.append(inst(trs(p.x, p.y, p.z, 0.8, 0.8, 0.8), k % 2 == 0 ? accent : accent2, 1, glow: 0.6))
            }
        }
        if !sectionsReplace.contains("stars") { appendStars(&glow, time: t, beat: beat) }
        if !sectionsReplace.contains("wirecity") { appendWireCity(&glow, &opaqueCubes, time: t, accent: accent, accent2: accent2) }
        appendArena(&opaqueCubes, &glow, &transCubes, game: game, bv: bv, time: t, accent: accent, accent2: accent2)
        appendCameos(&opaqueCubes, &glow, &litSpheres, game: game, bv: bv, time: t)
        appendCharacters(&glow, &opaqueCubes, game: game, bv: bv, time: t)
        if !useRackets { appendPaddleModels(&opaqueCubes, game: game, bv: bv, colL: colL, colR: colR, ps: ps, padL: padL, padR: padR, fx: fx) }
        if !sections.isEmpty {
            let c2 = makeSectionContext(game: game, bv: bv, dt: fx.dt, beat: beat, eye: eye, tgt: tgt,
                                        vp: mat4(vp), W: W, H: H, accent: accent, accent2: accent2)
            sectionCtx = c2
            var sb = SectionBatches(opaqueCubes: opaqueCubes, litSpheres: litSpheres, transCubes: transCubes,
                                    transSpheres: transSpheres, glow: glow)
            for sec in sections { sec.append(&sb, c2) }
            opaqueCubes = sb.opaqueCubes; litSpheres = sb.litSpheres; transCubes = sb.transCubes
            transSpheres = sb.transSpheres; glow = sb.glow
        }

        /* Section 1 : pongiste qui pleure, dessiné après l'interface (par-dessus le voile). */
        var qCubes: [GPUInstance] = [], qSph: [GPUInstance] = [], qGlow: [GPUInstance] = []
        appendCryingPlayer(&qCubes, &qSph, &qGlow, eye: SIMD3<Float>(eye[0], eye[1], eye[2]), tgt: SIMD3<Float>(tgt[0], tgt[1], tgt[2]))

        /* Écriture des instances et dessin. */
        var all: [GPUInstance] = []
        var ranges: [(Int, Int)] = []
        for l in [opaqueCubes, litSpheres, transCubes, transSpheres, glow, qCubes, qSph, qGlow] {
            let start = all.count
            let room = max(0, cap - start)
            all.append(contentsOf: l.prefix(room))
            ranges.append((start, all.count - start))
        }
        if !all.isEmpty {
            all.withUnsafeBytes { raw in
                if let base = raw.baseAddress {
                    instances.contents().copyMemory(from: base, byteCount: all.count * MemoryLayout<GPUInstance>.stride)
                }
            }
        }

        if !sectionsReplace.contains("skybg") {
            enc.setRenderPipelineState(bgPipeline)
            enc.setDepthStencilState(depthOff)
            enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
        }
        let sc0 = sectionCtx
        if let c = sc0 {
            for sec in sections {
                enc.setDepthStencilState(depthOff)
                enc.setCullMode(.none)
                sec.drawSky(enc, c)
            }
        }

        let stride = MemoryLayout<GPUInstance>.stride
        func drawRange(_ r: (Int, Int), _ mesh: MTLBuffer, _ count: Int) {
            guard r.1 > 0 else { return }
            enc.setVertexBuffer(mesh, offset: 0, index: 0)
            enc.setVertexBuffer(uniforms, offset: 0, index: 1)
            enc.setVertexBuffer(instances, offset: r.0 * stride, index: 2)
            enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: count, instanceCount: r.1)
        }
        enc.setCullMode(.none)
        enc.setRenderPipelineState(litPipeline)
        enc.setDepthStencilState(depth)
        drawRange(ranges[0], cube, cubeCount)
        drawRange(ranges[1], sphere, sphereCount)
        if let rk = rackets {
            let mi = min(max(Int(pg_opt_get(game, Int32(PG_OPT_PADDLE_MODEL))), 0), rk.models.count - 1)
            let sc = ps.x / 2.2
            func rmat(_ p: SIMD3<Float>) -> float4x4 { trs(p.x, p.y, p.z, sc, sc, sc, ry: p.z > 0 ? Float.pi : 0) }
            rk.draw(enc, uniforms: uniforms, parts: rk.models[mi], model: rmat(padL), side: colL, flash: fx.padL)
            rk.draw(enc, uniforms: uniforms, parts: rk.models[mi], model: rmat(padR), side: colR, flash: fx.padR)
            /* Balle : sphère texturée qui roule selon son déplacement. */
            let q = simd_quatf(angle: ball.z / max(rad, 0.1) * 0.8, axis: SIMD3<Float>(1, 0, 0))
                  * simd_quatf(angle: -ball.x / max(rad, 0.1) * 0.8, axis: SIMD3<Float>(0, 0, 1))
            var bm = float4x4(q)
            bm.columns.0 *= rad * 2; bm.columns.1 *= rad * 2; bm.columns.2 *= rad * 2
            bm.columns.3 = SIMD4<Float>(ball.x, ball.y, ball.z, 1)
            rk.draw(enc, uniforms: uniforms, parts: rk.ballParts, model: bm, side: ballCol, flash: fx.ball, glow: 0.45)
            enc.setRenderPipelineState(litPipeline)
        }
        if let c = sc0, !sections.isEmpty {
            for sec in sections {
                enc.setDepthStencilState(depth)
                enc.setCullMode(.none)
                sec.drawOpaque(enc, c)
            }
            enc.setRenderPipelineState(litPipeline)
            enc.setCullMode(.none)
        }
        enc.setDepthStencilState(depthRead)
        drawRange(ranges[2], cube, cubeCount)
        drawRange(ranges[3], sphere, sphereCount)
        enc.setRenderPipelineState(glowPipeline)
        drawRange(ranges[4], sphere, sphereCount)
        if let c = sc0 {
            for sec in sections {
                enc.setDepthStencilState(depthRead)
                enc.setCullMode(.none)
                sec.drawAdditive(enc, c)
            }
        }
        fireworks.draw(enc, viewProj: mat4(vp), W: W, H: H, time: bv.time_sec)
        planet.draw(enc, W: W, H: H, beat: beat)

        // MARK: interface
        var ui: [UIVert] = []
        let u = H / 900
        let white = SIMD4<Float>(1, 1, 1, 1)
        let soft = SIMD4<Float>(0.86, 0.88, 0.95, 1)
        let dimText = SIMD4<Float>(0.70, 0.74, 0.82, 1)
        let panelFill = SIMD4<Float>(v3(pal.bg_bottom) * 0.6, 0.78)
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)

        if fx.flash > 0.01 {
            panel(&ui, 0, 0, W, H, SIMD4<Float>(fx.color, min(fx.flash, 1) * 0.28))
        }

        if bv.phase == PG_PHASE_INTRO {
            let it = cstr(bv.intro_text)
            textC(&ui, W * 0.5, H * 0.40, 54 * u, it, SIMD4<Float>(1, 0.95, 0.75, 1), .title)
            textC(&ui, W * 0.5, H - 70 * u, 22 * u, cstr(pg_ui(Int32(PG_UI_SKIP_HINT))), dimText)
        } else if bv.phase == PG_PHASE_TITLE {
            drawMenu(&ui, game: game, bv: bv, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat,
                     panelFill: panelFill)
        } else if bv.phase == PG_PHASE_SELECT {
            drawCharacterSelect(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill, time: bv.time_sec)
        } else if bv.phase == PG_PHASE_ARENA {
            drawArenaPick(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
        } else if bv.phase == PG_PHASE_BRIEFING {
            drawBriefing(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
        } else if bv.phase == PG_PHASE_TRANSIT {
            drawTransit(&ui, game: game, W: W, H: H, u: u, accent: accent)
        } else {
            /* Tableau des scores en haut au centre. */
            let bw = 720 * u, bh = 128 * u
            let bx = (W - bw) * 0.5, by = 18 * u
            frame(&ui, bx, by, bw, bh, panelFill, SIMD4<Float>(accent, 0.8), 3 * u)
            let cl = SIMD4<Float>(v3(pal.paddle_l), 1), cr = SIMD4<Float>(v3(pal.paddle_r), 1)
            var nl = cstr(bv.name_l), nr = cstr(bv.name_r)
            if bv.players == 1 {
                let lvl = cstr(pg_opt_text(Int32(PG_OPT_AI), bv.ai_level))
                if bv.ai_side == Int32(PG_SIDE_LEFT) { nl += " (\(lvl))" } else { nr += " (\(lvl))" }
            }
            text(&ui, bx + 24 * u, by + 14 * u, 22 * u, nl, cl)
            textR(&ui, bx + bw - 24 * u, by + 14 * u, 22 * u, nr, cr)
            let rL = hudRank(game, Int(PG_SIDE_LEFT)), rR = hudRank(game, Int(PG_SIDE_RIGHT))
            text(&ui, bx + 24 * u, by + 38 * u, 14 * u, rL, dimText)
            textR(&ui, bx + bw - 24 * u, by + 38 * u, 14 * u, rR, dimText)
            let ping = Int(pg_net_ping_ms(game))
            if pg_net_role(game) != Int32(PG_NET_OFF) {
                let ps = ping < 0 ? "Ping : —" : "Ping : \(ping) ms"
                textC(&ui, W * 0.5, by + bh + 4 * u, 14 * u, ps, dimText)
            }
            let sz: Float = 70 * u
            textR(&ui, W * 0.5 - 34 * u, by + 30 * u, sz, "\(bv.score_l)", white, .title)
            textC(&ui, W * 0.5, by + 30 * u, sz, "-", B4, .title)
            text(&ui, W * 0.5 + 34 * u, by + 30 * u, sz, "\(bv.score_r)", white, .title)
            var rule = "\(cstr(pg_ui(Int32(PG_UI_TARGET)))) \(bv.target)"
            if bv.win_by_2 != 0 { rule += ", \(cstr(pg_ui(Int32(PG_UI_WINBY2))))" }
            text(&ui, bx + 24 * u, by + bh - 36 * u, 20 * u, rule, dimText)
            if bv.series > 1 {
                textR(&ui, bx + bw - 24 * u, by + bh - 36 * u, 20 * u,
                      "\(cstr(pg_ui(Int32(PG_UI_SERIES)))) \(bv.games_l) - \(bv.games_r)  (sur \(bv.series))", dimText)
            }
            if bv.rally >= 2 {
                let pulse = 1 + 0.08 * beat
                text(&ui, 30 * u, H - 90 * u, 34 * u * pulse, "\(cstr(pg_ui(Int32(PG_UI_RALLY)))) \(bv.rally)", B4, .title)
            }
            if bv.phase == PG_PHASE_PLAY && bv.serve_ms > 0 {
                let n = max(1, (Int(bv.serve_ms) + 299) / 300)
                textC(&ui, W * 0.5, H * 0.46, 72 * u, "\(cstr(pg_ui(Int32(PG_UI_SERVE))))  \(n)", white, .title)
            }
            textR(&ui, W - 26 * u, H - 50 * u, 20 * u, "\(pgActionKeys(game, 8)) : pause", dimText)

            if bv.phase == PG_PHASE_PAUSE {
                let pw = 640 * u, ph = 260 * u
                let py = H * 0.36
                frame(&ui, (W - pw) * 0.5, py, pw, ph, panelFill, A4, 3 * u)
                glowTitle(&ui, W * 0.5, py + 24 * u, 76 * u, cstr(pg_ui(Int32(PG_UI_PAUSE))), accent, accent2, beat)
                textC(&ui, W * 0.5, py + 140 * u, 24 * u, "\(pgActionKeys(game, 8)) ou \(pgActionKeys(game, 9)) : reprendre", soft)
                textC(&ui, W * 0.5, py + 180 * u, 24 * u, "\(pgActionKeys(game, 11)) : revenir au menu", soft)
            } else if bv.phase == PG_PHASE_OVER {
                let pw = 880 * u, ph = 330 * u
                let py = H * 0.34
                frame(&ui, (W - pw) * 0.5, py, pw, ph, panelFill, A4, 3 * u)
                let wc = bv.winner == Int32(PG_SIDE_LEFT) ? v3(pal.paddle_l) : v3(pal.paddle_r)
                glowTitle(&ui, W * 0.5, py + 28 * u, 58 * u, cstr(bv.result_text), wc, wc, beat)
                textC(&ui, W * 0.5, py + 120 * u, 48 * u, "\(bv.score_l)  -  \(bv.score_r)", white, .title)
                let d = Int(pg_rank_player_delta(game))
                if d != 0 {
                    let s = d > 0 ? "Elo \(d > 0 ? "+" : "")\(d)" : "Elo \(d)"
                    textC(&ui, W * 0.5, py + 175 * u, 22 * u, s, d > 0 ? B4 : SIMD4<Float>(1, 0.5, 0.5, 1))
                }
                if bv.series > 1 {
                    textC(&ui, W * 0.5, py + 196 * u, 24 * u, "\(cstr(pg_ui(Int32(PG_UI_SERIES)))) \(bv.games_l) - \(bv.games_r)", soft)
                }
                let hint = (bv.series > 1 && bv.series_over == 0) ? PG_UI_NEXT_GAME : PG_UI_BACK_MENU
                if DemoMode.enabled {
                    textC(&ui, W * 0.5, py + 230 * u, 24 * u, DemoMode.wishlistFR, B4)
                    textC(&ui, W * 0.5, py + 262 * u, 20 * u, DemoMode.wishlistEN, soft)
                } else {
                    textC(&ui, W * 0.5, py + 250 * u, 24 * u, cstr(pg_ui(Int32(hint))), B4)
                }
            }
        }

        if let c = sc0 { for sec in sections { sec.drawUI(&ui, c) } }
        if fireworks.active {
            /* Éclats plein écran : au plus un toutes les 0,34 s (< 3 Hz), très doux. */
            let te = fireworks.elapsed
            for (ft, fc) in fireworks.flashes where te - ft >= 0 && te - ft < 0.14 {
                panel(&ui, 0, 0, W, H, SIMD4<Float>(fc, 0.07 * (1 - (te - ft) / 0.14)))
            }
            if fireworks.grand && te < fireworks.duration {
                let a = min(1, te / 0.6) * min(1, (fireworks.duration - te) / 0.8)
                glowTitle(&ui, W * 0.5, H * 0.165, 96 * u, "LA COUPE !", SIMD3<Float>(1, 0.8, 0.25), SIMD3<Float>(1, 1, 1), beat)
                textC(&ui, W * 0.5, H * 0.165 + 104 * u, 28 * u, "Champion du Tournoi des nations", SIMD4<Float>(1, 0.95, 0.8, a))
            }
        }
        if let tc = tournament {
            drawTournament(&ui, tc, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat)
        }
        if planet.active {
            /* Pendant le voyage : pas de menus, seulement le cartouche du globe. */
            ui.removeAll(keepingCapacity: true)
            if let (l1, l2) = planet.label() {
                let a = min(1, (planet.planetAlpha - 0.6) / 0.3)
                frame(&ui, W * 0.5 - 300 * u, H - 150 * u, 600 * u, 96 * u, SIMD4<Float>(0.02, 0.04, 0.10, 0.78 * a), SIMD4<Float>(accent, a), bv.time_sec)
                textC(&ui, W * 0.5, H - 132 * u, 34 * u, l1, SIMD4<Float>(1, 1, 1, a))
                textC(&ui, W * 0.5, H - 88 * u, 22 * u, l2, SIMD4<Float>(0.75, 0.85, 1, a))
            }
        }
        if DemoMode.enabled, bv.phase == PG_PHASE_TITLE, !planet.active {
            textC(&ui, W * 0.5, 28 * u, 20 * u, "DÉMO — 3 arènes, matchs simples  ·  DEMO — 3 arenas, single matches", SIMD4<Float>(1, 0.9, 0.55, 0.9))
        }
        if DemoMode.lockedNotice {
            let pw = 920 * u, ph = 220 * u
            let py = H * 0.38
            frame(&ui, (W - pw) * 0.5, py, pw, ph, panelFill, A4, 3 * u)
            textC(&ui, W * 0.5, py + 40 * u, 28 * u, DemoMode.lockedFR, white)
            textC(&ui, W * 0.5, py + 90 * u, 22 * u, DemoMode.lockedEN, soft)
            textC(&ui, W * 0.5, py + 150 * u, 20 * u, "Entrée pour fermer  ·  Enter to close", B4)
        }
        var uiTop: [UIVert] = []
        drawQuitConfirm(&ui, &uiTop, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat)

        if !ui.isEmpty {
            let n = min(ui.count, uiCap)
            ui.withUnsafeBytes { raw in
                if let base = raw.baseAddress {
                    uiVerts.contents().copyMemory(from: base, byteCount: n * MemoryLayout<UIVert>.stride)
                }
            }
            var screen = SIMD2<Float>(W, H)
            enc.setRenderPipelineState(uiPipeline)
            enc.setDepthStencilState(depthOff)
            enc.setVertexBuffer(uiVerts, offset: 0, index: 0)
            enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
            enc.setFragmentTexture(atlas.texture, index: 0)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n)
        }
        if quit.open {
            /* Pongiste 3D au-dessus du voile (profondeur effacée pour lui : il est devant tout). */
            enc.setCullMode(.none)
            if let dr = depthResetPipeline, let aw = depthAlwaysWrite {
                enc.setRenderPipelineState(dr)
                enc.setDepthStencilState(aw)
                enc.setFragmentBuffer(uniforms, offset: 0, index: 1)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
            }
            enc.setRenderPipelineState(litPipeline)
            enc.setDepthStencilState(depth)
            drawRange(ranges[5], cube, cubeCount)
            drawRange(ranges[6], sphere, sphereCount)
            enc.setRenderPipelineState(glowPipeline)
            enc.setDepthStencilState(depthRead)
            drawRange(ranges[7], sphere, sphereCount)
            let off = min(ui.count, uiCap)
            let n2 = min(uiTop.count, uiCap - off)
            if n2 > 0 {
                uiTop.withUnsafeBytes { raw in
                    if let base = raw.baseAddress {
                        (uiVerts.contents() + off * MemoryLayout<UIVert>.stride).copyMemory(from: base, byteCount: n2 * MemoryLayout<UIVert>.stride)
                    }
                }
                var screen = SIMD2<Float>(W, H)
                enc.setRenderPipelineState(uiPipeline)
                enc.setDepthStencilState(depthOff)
                enc.setVertexBuffer(uiVerts, offset: off * MemoryLayout<UIVert>.stride, index: 0)
                enc.setVertexBytes(&screen, length: MemoryLayout<SIMD2<Float>>.stride, index: 1)
                enc.setFragmentTexture(atlas.texture, index: 0)
                enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n2)
            }
        }

        enc.endEncoding()
        cmd.present(drawable)
        cmd.commit()
    }

    private func drawMenu(_ ui: inout [UIVert], game: UnsafeMutablePointer<PgGame>, bv: PgView, W: Float, H: Float, u: Float,
                          accent: SIMD3<Float>, accent2: SIMD3<Float>, beat: Float, panelFill: SIMD4<Float>) {
        if pg_menu_page(game) == Int32(PG_PAGE_ARENA) {
            drawArenaPick(&ui, game: game, W: W, H: H, u: u, accent: accent, accent2: accent2, beat: beat, panelFill: panelFill)
            return
        }
        let A4 = SIMD4<Float>(accent, 1), B4 = SIMD4<Float>(accent2, 1)
        let soft = SIMD4<Float>(0.88, 0.90, 0.96, 1)
        let dimText = SIMD4<Float>(0.66, 0.70, 0.80, 1)
        glowTitle(&ui, W * 0.5, 46 * u, 118 * u, cstr(pg_ui(Int32(PG_UI_TITLE))).uppercased(), accent, accent2, beat)
        textC(&ui, W * 0.5, 186 * u, 26 * u, cstr(pg_ui(Int32(PG_UI_COMPANY))), B4)

        let page = Int(pg_menu_page(game))
        let n = Int(pg_menu_count(game))
        let cur = Int(pg_menu_cursor(game))
        let rowH: Float = n > 9 ? 40 * u : 50 * u
        let pw: Float = 840 * u
        let px = (W - pw) * 0.5
        let py: Float = 250 * u
        let ph = 76 * u + Float(n) * rowH + 20 * u
        frame(&ui, px, py, pw, ph, panelFill, SIMD4<Float>(accent, 0.85), 3 * u)
        let ptitle = page == Int(PG_PAGE_MAIN) ? "Menu" : cstr(pg_menu_page_title(Int32(page)))
        text(&ui, px + 30 * u, py + 18 * u, 34 * u, ptitle, A4, .title)
        if page != Int(PG_PAGE_MAIN) {
            textR(&ui, px + pw - 30 * u, py + 28 * u, 20 * u, "\(pgActionKeys(game, 9)) : retour", dimText)
        }
        let fs: Float = n > 9 ? 23 * u : 27 * u
        for i in 0..<n {
            let y = py + 76 * u + Float(i) * rowH
            let kind = Int(pg_menu_kind(game, Int32(i)))
            let arg = Int(pg_menu_arg(game, Int32(i)))
            let sel = i == cur
            menuRows.append((i, SIMD4<Float>(px + 14 * u, y - 4 * u, pw - 28 * u, rowH - 4 * u)))
            if sel {
                let a = 0.22 + 0.10 * beat
                panel(&ui, px + 14 * u, y - 4 * u, pw - 28 * u, rowH - 4 * u, SIMD4<Float>(accent, a))
                panel(&ui, px + 14 * u, y - 4 * u, 6 * u, rowH - 4 * u, B4)
            }
            let label = cstr(pg_menu_label(game, Int32(i)))
            let lc = sel ? SIMD4<Float>(1, 1, 1, 1) : soft
            var lx = px + 36 * u
            if kind == Int(PG_ITEM_WORLD) {
                var wp = PgPalette()
                pg_world_palette(Int32(arg), &wp)
                panel(&ui, lx, y + 4 * u, 14 * u, fs * 0.9, SIMD4<Float>(wp.accent.0, wp.accent.1, wp.accent.2, 1))
                panel(&ui, lx + 16 * u, y + 4 * u, 14 * u, fs * 0.9, SIMD4<Float>(wp.accent2.0, wp.accent2.1, wp.accent2.2, 1))
                lx += 42 * u
            }
            if kind == Int(PG_ITEM_PLAY) {
                text(&ui, lx, y - 3 * u, fs * 1.15, label, sel ? B4 : soft, .title)
            } else {
                text(&ui, lx, y, fs, label, lc)
            }
            var value: String
            if kind == Int(PG_ITEM_BIND) {
                value = Int(bv.bind_capture) == arg ? "…" : pgActionKeys(game, arg)
            } else {
                value = cstr(pg_menu_value(game, Int32(i)))
            }
            if kind == Int(PG_ITEM_PAGE) { value += value.isEmpty ? "›" : "  ›" }
            if sel && (kind == Int(PG_ITEM_OPTION) || kind == Int(PG_ITEM_PLAY)) && !value.isEmpty {
                value = "‹  " + value + "  ›"
            }
            if !value.isEmpty {
                textR(&ui, px + pw - 36 * u, y, fs, value, sel ? B4 : dimText)
            }
        }
        textC(&ui, W * 0.5, H - 58 * u, 20 * u, cstr(pg_ui(Int32(PG_UI_MENU_HINT))), dimText)
        let devices = padName.isEmpty ? "Souris : survol pour choisir, clic pour valider" : "Manette : \(padName)   ·   Souris : survol + clic"
        textC(&ui, W * 0.5, H - 30 * u, 17 * u, devices, dimText)

        if bv.bind_capture >= 0 {
            panel(&ui, 0, 0, W, H, SIMD4<Float>(0, 0, 0, 0.55))
            let cw = 900 * u, ch = 230 * u
            frame(&ui, (W - cw) * 0.5, (H - ch) * 0.5, cw, ch, panelFill, B4, 3 * u)
            textC(&ui, W * 0.5, (H - ch) * 0.5 + 34 * u, 40 * u, cstr(pg_action_name(bv.bind_capture)), A4, .title)
            textC(&ui, W * 0.5, (H - ch) * 0.5 + 120 * u, 25 * u, cstr(pg_ui(Int32(PG_UI_CAPTURE))), soft)
        }
    }
}
