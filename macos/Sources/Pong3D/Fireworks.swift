import CPong3D
import Foundation
import Metal
import simd

// Grand feu d'artifice (coupe du tournoi) + petit effet (série gagnée).
// Particules simulées sur le CPU (sans allocation par image), dessinées en une passe GPU
// instanciée : traînées étirées selon la vitesse à l'écran, halo doux, additif.
// Couleurs : PongFlagPalette.colors(arène) — même source que la table 08 et le phare 06.

private let fwShader = """
#include <metal_stdlib>
using namespace metal;
struct FwU { float4x4 vp; float4 screen; };   // screen : largeur, hauteur, échelle de taille, intensité
struct FwP { float4 pos; float4 vel; float4 col; }; // pos.w taille, vel.w durée de traînée (s), col.a éclat
struct FwOut { float4 pos [[position]]; float2 uv; float4 col; };
vertex FwOut fwVS(uint vid [[vertex_id]], uint iid [[instance_id]],
                  constant FwU &u [[buffer(1)]], const device FwP *ps [[buffer(2)]]) {
    FwP p = ps[iid];
    float3 a = p.pos.xyz;
    float3 b = a - p.vel.xyz * p.vel.w;
    float4 ca = u.vp * float4(a, 1.0);
    float4 cb = u.vp * float4(b, 1.0);
    FwOut o;
    if (ca.w < 0.2 || cb.w < 0.2) { o.pos = float4(4, 4, 0, 1); o.uv = 0; o.col = 0; return o; }
    float2 sa = ca.xy / ca.w, sb = cb.xy / cb.w;
    float2 asp = float2(u.screen.y / u.screen.x, 1.0);
    float2 d = (sa - sb) / asp;
    float len = length(d);
    float2 dir = len > 1e-5 ? d / len : float2(1, 0);
    float2 nrm = float2(-dir.y, dir.x);
    float r = p.pos.w * u.screen.z / ca.w;
    const float2 C[6] = { float2(0, -1), float2(0, 1), float2(1, 1), float2(0, -1), float2(1, 1), float2(1, -1) };
    float2 k = C[vid];
    float2 base = mix(sa, sb, k.x);
    float2 ext = dir * r * (k.x < 0.5 ? 1.0 : -1.0);
    float2 off = (nrm * r * k.y + ext) * asp;
    float z = clamp(ca.z / ca.w, 0.0, 0.9999);
    o.pos = float4(base + off, z, 1.0);
    o.uv = float2(k.x, k.y);
    o.col = p.col;
    return o;
}
fragment float4 fwPS(FwOut i [[stage_in]], constant FwU &u [[buffer(1)]]) {
    float across = exp(-i.uv.y * i.uv.y * 3.5);
    float along = pow(1.0 - i.uv.x, 1.6);
    float head = exp(-(i.uv.x * i.uv.x * 60.0 + i.uv.y * i.uv.y * 4.0));
    float a = across * (along * 0.75 + head * 1.4) * i.col.a * u.screen.w;
    float3 c = i.col.rgb * a + float3(1.0) * head * a * 0.35;
    return float4(c, 0.0);
}
"""

struct FwGPU { var pos: SIMD4<Float>; var vel: SIMD4<Float>; var col: SIMD4<Float> }
private struct FwU { var vp: float4x4; var screen: SIMD4<Float> }

private struct FwPart {
    var p: SIMD3<Float>; var v: SIMD3<Float>
    var life: Float; var maxLife: Float
    var col: SIMD3<Float>; var size: Float; var trail: Float
    var drag: Float; var grav: Float
    var twinkle: Bool
    var shell: Int      /* -1 = étincelle ; >= 0 = fusée qui montera puis éclatera (type) */
    var crackle: Bool
}

private struct FwEvent { var t: Float; var kind: Int; var pos: SIMD3<Float>; var scale: Float }

final class FireworksShow {
    private var pipe: MTLRenderPipelineState?
    private var bufRing: RingBuffer?
    private var buf: MTLBuffer? { bufRing?.current }
    private var ubufRing: RingBuffer?
    private var ubuf: MTLBuffer? { ubufRing?.current }
    private var depthRead: MTLDepthStencilState?
    private let cap = GfxProfile.current.fireworksCap
    /* Hard as Fuck : plancher à 1, la densité ne baisse jamais sur un accroc d'image. */
    private let minLod = GfxProfile.current.fireworksMinLod
    /* Gerbes plus fournies quand le tampon est plus grand (14 000 = densité d'origine). */
    private let density = Float(GfxProfile.current.fireworksCap) / 14000
    private var parts: [FwPart] = []
    private var events: [FwEvent] = []
    private(set) var active = false
    private(set) var grand = false
    private var t: Float = 0
    private var dur: Float = 10
    private var rng: UInt32 = 0x2545F491
    private var palette: [SIMD3<Float>] = [SIMD3(1, 1, 1)]
    var flashes: [(Float, SIMD3<Float>)] = []   /* (temps, couleur) des éclats majeurs */
    private var lastFlash: Float = -10
    private var basis = (SIMD3<Float>(0, 0, -1), SIMD3<Float>(1, 0, 0), SIMD3<Float>(0, 1, 0), SIMD3<Float>(0, 0, 0))
    var lod: Float = 1                           /* 0,4…1 : réduit si l'image ralentit */
    var count: Int { parts.count }
    var elapsed: Float { t }
    var duration: Float { dur }

    func setup(device: MTLDevice) {
        guard pipe == nil else { return }
        do {
            let lib = try MetalPack.library(device: device, source: fwShader, needs: ["fwVS", "fwPS"], options: KrackheadM5Ceiling.compileOptions())
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = lib.makeFunction(name: "fwVS")
            d.fragmentFunction = lib.makeFunction(name: "fwPS")
            RenderTarget.apply(d)
            d.colorAttachments[0].isBlendingEnabled = true
            d.colorAttachments[0].sourceRGBBlendFactor = .one
            d.colorAttachments[0].destinationRGBBlendFactor = .one
            d.colorAttachments[0].sourceAlphaBlendFactor = .zero
            d.colorAttachments[0].destinationAlphaBlendFactor = .one
            pipe = try device.makeRenderPipelineState(descriptor: d)
            bufRing = RingBuffer(device: device, length: cap * MemoryLayout<FwGPU>.stride, label: "feux")
            ubufRing = RingBuffer(device: device, length: MemoryLayout<FwU>.stride, label: "feux-u")
            let rd = MTLDepthStencilDescriptor()
            rd.depthCompareFunction = .lessEqual /* 02/12 : les gerbes respectent la profondeur (derrière le décor, jamais par-dessus) */
            rd.isDepthWriteEnabled = false
            depthRead = device.makeDepthStencilState(descriptor: rd)
            parts.reserveCapacity(cap)
        } catch {
            fputs("Feu d'artifice : \(error)\n", stderr)
        }
    }

    private func r() -> Float { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return Float(rng & 0xFFFFFF) / 16777215 }
    private func rs() -> Float { r() * 2 - 1 }
    private func randDir() -> SIMD3<Float> {
        let z = rs(), a = r() * 6.2831853, q = sqrt(max(0, 1 - z * z))
        return SIMD3<Float>(q * cos(a), z, q * sin(a))
    }
    private func pal(_ i: Int) -> SIMD3<Float> { palette[((i % palette.count) + palette.count) % palette.count] }

    /// Lance le spectacle. grand = coupe (≈ 9,5 s), sinon petit effet de série (≈ 3 s).
    func start(arena: Int, grand: Bool, eye: SIMD3<Float>, target: SIMD3<Float>, seed: UInt32) {
        palette = PongFlagPalette.colors(arena)
        if palette.isEmpty { palette = [SIMD3(1, 1, 1)] }
        /* Le blanc pur d'un drapeau garde un léger reflet chaud (plus beau en additif). */
        palette = palette.map { simd_length($0) > 1.6 ? SIMD3<Float>(1, 0.95, 0.85) : simd_max($0, SIMD3<Float>(repeating: 0.06)) }
        rng = seed | 1
        self.grand = grand
        active = true
        t = 0
        dur = grand ? 10 : 3.2
        parts.removeAll(keepingCapacity: true)
        events.removeAll()
        flashes.removeAll()
        lastFlash = -10
        var f = target - eye
        f.y = 0
        if simd_length(f) < 1e-3 { f = SIMD3<Float>(0, 0, -1) }
        f = simd_normalize(f)
        let right = simd_normalize(simd_cross(f, SIMD3<Float>(0, 1, 0)))
        basis = (f, right, SIMD3<Float>(0, 1, 0), eye)
        func sky(_ x: Float, _ y: Float, _ depth: Float) -> SIMD3<Float> { eye + f * depth + right * x + SIMD3<Float>(0, y, 0) }
        if grand {
            /* Salves : ouverture, montée, bouquet final (≈ 30 bombes) + étoiles du ciel qui éclatent. */
            var tt: Float = 0.2
            var i = 0
            while tt < 7.0 {
                let kind = [0, 1, 2, 0, 3, 1, 0, 2][i % 8]
                events.append(FwEvent(t: tt, kind: kind, pos: sky(rs() * 26, 9 + r() * 10, 42 + r() * 14), scale: 0.9 + r() * 0.5))
                tt += (i % 4 == 3) ? 0.9 : 0.35 + r() * 0.25
                i += 1
            }
            for k in 0..<12 {
                events.append(FwEvent(t: 7.1 + Float(k) * 0.12 + r() * 0.08, kind: [0, 2, 1][k % 3],
                                      pos: sky(rs() * 30, 8 + r() * 12, 40 + r() * 16), scale: 1.1 + r() * 0.4))
            }
            for k in 0..<10 {
                /* Étoile du ciel : scintille fort 0,5 s puis éclate en gerbe. */
                events.append(FwEvent(t: 0.8 + Float(k) * 0.7 + r() * 0.3, kind: 10,
                                      pos: sky(rs() * 40, 20 + r() * 10, 60 + r() * 15), scale: 0.6))
            }
        } else {
            for k in 0..<4 {
                events.append(FwEvent(t: 0.1 + Float(k) * 0.45, kind: k % 2 == 0 ? 0 : 2,
                                      pos: sky(rs() * 22, 9 + r() * 6, 42), scale: 0.75))
            }
        }
        events.sort { $0.t < $1.t }
    }

    func stop() { active = false; parts.removeAll(keepingCapacity: true); events.removeAll() }

    private func add(_ p: FwPart) { if parts.count < Int(Float(cap) * lod) { parts.append(p) } }

    private func launch(_ e: FwEvent) {
        /* Fusée : monte du sol de la ville vers le point d'éclatement (1,1 s). */
        let start = SIMD3<Float>(e.pos.x + rs() * 4, -2, e.pos.z + rs() * 4)
        let up: Float = 1.1
        let v = (e.pos - start) / up + SIMD3<Float>(0, 0.5 * 9 * up, 0)
        add(FwPart(p: start, v: v, life: up, maxLife: up, col: SIMD3(1, 0.8, 0.5), size: 0.35, trail: 0.12,
                   drag: 0, grav: 9, twinkle: false, shell: e.kind * 100 + Int(e.scale * 10), crackle: false))
    }

    private func burst(at c: SIMD3<Float>, kind: Int, scale: Float) {
        let ci = Int(r() * 97)
        let a = pal(ci), b = pal(ci + 1)
        let lodN: Float = lod * density
        switch kind {
        case 1: /* palmier : quelques grosses branches dorées qui retombent */
            let n = Int(14 * lodN) + 6
            for _ in 0..<n {
                var d = randDir(); d.y = abs(d.y) * 0.6 + 0.25; d = simd_normalize(d)
                add(FwPart(p: c, v: d * 15 * scale, life: 2.6, maxLife: 2.6, col: mix(a, SIMD3(1, 0.8, 0.4), t: 0.35),
                           size: 0.55, trail: 0.5, drag: 0.9, grav: 6, twinkle: false, shell: -1, crackle: true))
            }
            add(FwPart(p: c, v: .zero, life: 0.5, maxLife: 0.5, col: SIMD3(1, 0.9, 0.7), size: 4.5 * scale, trail: 0, drag: 0, grav: 0, twinkle: false, shell: -1, crackle: false))
        case 2: /* anneau dans un plan incliné, double couleur */
            let n = Int(90 * lodN) + 20
            let ax = simd_normalize(SIMD3<Float>(rs() * 0.5, 1, rs() * 0.5) + basis.0 * 0.6)
            let u0 = simd_normalize(simd_cross(ax, SIMD3<Float>(0.3, 0.1, 1)))
            let v0 = simd_cross(ax, u0)
            for k in 0..<n {
                let th = Float(k) / Float(n) * 6.2831853
                let d = u0 * cos(th) + v0 * sin(th)
                add(FwPart(p: c, v: d * 17 * scale, life: 1.9, maxLife: 1.9, col: k % 2 == 0 ? a : b,
                           size: 0.32, trail: 0.22, drag: 1.3, grav: 3, twinkle: true, shell: -1, crackle: false))
            }
            for _ in 0..<Int(30 * lodN) {
                add(FwPart(p: c, v: randDir() * 5 * scale, life: 1.4, maxLife: 1.4, col: SIMD3(1, 1, 1),
                           size: 0.22, trail: 0.1, drag: 1.5, grav: 2, twinkle: true, shell: -1, crackle: false))
            }
        case 3: /* saule : longue traîne qui pleure */
            let n = Int(120 * lodN) + 20
            for _ in 0..<n {
                add(FwPart(p: c, v: randDir() * 11 * scale, life: 3.2, maxLife: 3.2, col: mix(a, SIMD3(1, 0.75, 0.35), t: 0.5),
                           size: 0.26, trail: 0.7, drag: 1.1, grav: 4.5, twinkle: true, shell: -1, crackle: false))
            }
        case 10: /* éclat d'étoile du ciel : petite gerbe blanc-bleuté + couleur */
            for _ in 0..<Int(70 * lodN) + 10 {
                add(FwPart(p: c, v: randDir() * 9, life: 1.5, maxLife: 1.5, col: r() < 0.5 ? SIMD3(0.85, 0.92, 1) : a,
                           size: 0.24, trail: 0.25, drag: 1.4, grav: 2.5, twinkle: true, shell: -1, crackle: false))
            }
        default: /* chrysanthème : sphère dense, cœur d'une autre couleur, scintillement en fin de vie */
            let n = Int(220 * lodN) + 30
            for k in 0..<n {
                let d = randDir() * (0.85 + r() * 0.3)
                add(FwPart(p: c, v: d * 19 * scale, life: 2.0 + r() * 0.5, maxLife: 2.4, col: k % 5 == 0 ? b : a,
                           size: 0.30, trail: 0.30, drag: 1.25, grav: 4, twinkle: true, shell: -1, crackle: false))
            }
            for _ in 0..<Int(50 * lodN) {
                add(FwPart(p: c, v: randDir() * 8 * scale, life: 1.3, maxLife: 1.3, col: b,
                           size: 0.28, trail: 0.15, drag: 1.4, grav: 3, twinkle: false, shell: -1, crackle: false))
            }
        }
        /* Éclat lumineux (bloom maîtrisé) + flash plein écran limité à 3 Hz. */
        add(FwPart(p: c, v: .zero, life: 0.35, maxLife: 0.35, col: mix(a, SIMD3(1, 1, 1), t: 0.5), size: 7 * scale,
                   trail: 0, drag: 0, grav: 0, twinkle: false, shell: -1, crackle: false))
        if t - lastFlash >= 0.34 && kind != 10 {
            lastFlash = t
            flashes.append((t, a))
        }
    }

    func update(dt rawDt: Float) {
        guard active else { return }
        let dt = min(max(rawDt, 0), 0.05)
        if rawDt > 0.022 { lod = max(minLod, lod - 0.05) } else if lod < 1 { lod = min(1, lod + 0.01) }
        t += dt
        while let e = events.first, e.t <= t {
            events.removeFirst()
            if e.kind == 10 {
                /* étoile : scintillement montant 0,5 s puis éclatement */
                add(FwPart(p: e.pos, v: .zero, life: 0.5, maxLife: 0.5, col: SIMD3(0.9, 0.95, 1), size: 1.2,
                           trail: 0, drag: 0, grav: 0, twinkle: true, shell: 1000, crackle: false))
            } else {
                launch(e)
            }
        }
        var i = 0
        var pending: [(SIMD3<Float>, Int, Float)] = []
        while i < parts.count {
            var p = parts[i]
            p.life -= dt
            if p.life <= 0 {
                if p.shell >= 1000 { pending.append((p.p, 10, 0.6)) }
                else if p.shell >= 0 { pending.append((p.p, p.shell / 100, Float(p.shell % 100) / 10)) }
                if p.crackle && r() < 0.5 {
                    for _ in 0..<3 {
                        pending.append((p.p, -1, 0))
                    }
                }
                parts[i] = parts[parts.count - 1]
                parts.removeLast()
                continue
            }
            p.v.y -= p.grav * dt
            p.v *= max(0, 1 - p.drag * dt)
            p.p += p.v * dt
            parts[i] = p
            i += 1
        }
        for (pos, kind, sc) in pending {
            if kind < 0 {
                add(FwPart(p: pos, v: randDir() * 2.5, life: 0.35, maxLife: 0.35, col: SIMD3(1, 0.95, 0.7), size: 0.18,
                           trail: 0.05, drag: 2, grav: 1, twinkle: true, shell: -1, crackle: false))
            } else {
                burst(at: pos, kind: kind, scale: sc)
            }
        }
        if t > dur && events.isEmpty && parts.isEmpty { active = false }
        if t > dur + 4 { stop() }
    }

    func draw(_ enc: MTLRenderCommandEncoder, viewProj: float4x4, W: Float, H: Float, time: Float) {
        guard active, let pipe, let buf, let ubuf, !parts.isEmpty else { return }
        let n = min(parts.count, cap)
        let g = buf.contents().bindMemory(to: FwGPU.self, capacity: cap)
        for k in 0..<n {
            let p = parts[k]
            let f = p.life / p.maxLife
            var a = min(1, f * 1.6)
            if p.twinkle && f < 0.45 { a *= 0.35 + 0.65 * (sin(time * 38 + Float(k) * 1.7) * 0.5 + 0.5) }
            if p.shell >= 1000 { a = (1 - f) * 1.4 } /* étoile qui gonfle avant d'éclater */
            /* Palette de drapeau : sRGB 0…1. Hard as Fuck linéarise une fois
               avant l'écriture dans rgba16Float. Léger et Moyen gardent l'affichage. */
            var rgb = p.col
            if GfxProfile.current.level == Int(PG_GFX_HARD) {
                rgb = SIMD3<Float>(pow(max(rgb.x, 0), 2.2), pow(max(rgb.y, 0), 2.2), pow(max(rgb.z, 0), 2.2))
            }
            g[k] = FwGPU(pos: SIMD4<Float>(p.p, p.size * (0.6 + 0.4 * f)),
                         vel: SIMD4<Float>(p.v, p.trail),
                         col: SIMD4<Float>(rgb, a))
        }
        var u = FwU(vp: viewProj, screen: SIMD4<Float>(W, H, 4.2, grand ? 1.0 : 0.85))
        ubuf.contents().copyMemory(from: &u, byteCount: MemoryLayout<FwU>.stride)
        enc.setRenderPipelineState(pipe)
        if let depthRead { enc.setDepthStencilState(depthRead) }
        enc.setCullMode(.none)
        enc.setVertexBuffer(ubuf, offset: 0, index: 1)
        enc.setFragmentBuffer(ubuf, offset: 0, index: 1)
        enc.setVertexBuffer(buf, offset: 0, index: 2)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6, instanceCount: n)
    }
}

private func mix(_ a: SIMD3<Float>, _ b: SIMD3<Float>, t: Float) -> SIMD3<Float> { a + (b - a) * t }
