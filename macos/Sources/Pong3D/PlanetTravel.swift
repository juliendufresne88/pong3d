import CPong3D
import Foundation
import Metal
import MetalKit
import simd

/// Transition 3D salle ↔ planète (Julien, 14 h 03).
/// Salle → planète : la caméra recule et monte au-dessus de la ville, la salle rapetisse,
/// on traverse un voile de nuages (fondu enchaîné), la Terre apparaît centrée sur la vraie
/// position de l'arène (pg_arena_geo), dont le marqueur pulse aux couleurs du drapeau.
/// Planète → salle : l'inverse ; entre deux salles, arc géodésique au-dessus du globe puis plongée.
/// Globe : texture NASA (domaine public, assets/planete), nuages / atmosphère / étoiles procéduraux.
final class PlanetTravel {
    nonisolated(unsafe) static weak var shared: PlanetTravel?

    enum Leg { case up(Int), down(Int), arc(Int, Int), hold(Int) }
    private var legs: [(Leg, Float)] = []
    private var legT: Float = 0
    private var onSwitch: ((Int) -> Void)?
    private var onDone: (() -> Void)?
    private(set) var time: Float = 0

    /* Sorties de la frame courante */
    private(set) var planetAlpha: Float = 0
    private(set) var veil: Float = 0
    private(set) var streak: Float = 0
    private(set) var roomRise: Float = 0      /* 0 = caméra de jeu, 1 = très haut au-dessus de la ville */
    private(set) var focusArena = -1
    /// Plan p04 : le globe tient l'image sans lancer un voyage de tournoi.
    private var introGlobe = false
    private(set) var showNationLights = false
    private var camDir = SIMD3<Float>(0, 0, 1)
    private var camDist: Float = 3.2
    private var camTilt: Float = 0

    var active: Bool { !legs.isEmpty }
    var ready: Bool { pipe != nil }

    private var pipe: MTLRenderPipelineState?
    private var depthOff: MTLDepthStencilState?
    private var earth: MTLTexture?
    private var sampler: MTLSamplerState?
    private var ubufRing: RingBuffer?
    private var ubuf: MTLBuffer? { ubufRing?.current }

    // MARK: géographie

    static func dir(_ arena: Int) -> SIMD3<Float> {
        var la: Float = 0, lo: Float = 0
        _ = pg_arena_geo(Int32(arena), &la, &lo)
        return dir(lat: la, lon: lo)
    }
    static func dir(lat: Float, lon: Float) -> SIMD3<Float> {
        let a = lat * .pi / 180, o = lon * .pi / 180
        return SIMD3<Float>(cos(a) * cos(o), sin(a), -cos(a) * sin(o))
    }

    // MARK: commandes

    /// Salle → planète, puis reste au-dessus du globe.
    func toPlanet(from arena: Int) {
        legs = [(.up(arena), 3.6), (.hold(arena), 1e9)]
        legT = 0; onSwitch = nil; onDone = nil
    }
    /// Planète → salle (ou salle → salle si on n'est pas déjà sur le globe).
    func toRoom(_ arena: Int, from: Int, onSwitch: ((Int) -> Void)? = nil, onDone: (() -> Void)? = nil) {
        let onGlobe: Bool = { if case .hold = legs.first?.0 { return true }; return false }()
        var seq: [(Leg, Float)] = []
        if !onGlobe && from >= 0 { seq.append((.up(from), 3.4)) }
        let start = onGlobe ? focusArena : from
        if start >= 0 && start != arena { seq.append((.arc(start, arena), 2.6)) }
        seq.append((.down(arena), 3.4))
        legs = seq; legT = 0
        self.onSwitch = onSwitch; self.onDone = onDone
    }
    /// Voyage complet salle A → planète → arc → salle B.
    func travel(from: Int, to: Int, onSwitch: ((Int) -> Void)? = nil, onDone: (() -> Void)? = nil) {
        legs = []
        toRoom(to, from: from, onSwitch: onSwitch, onDone: onDone)
    }
    func cancel() { legs = []; planetAlpha = 0; veil = 0; streak = 0; roomRise = 0 }

    // MARK: animation

    private static func ease(_ u: Float) -> Float {
        let x = min(max(u, 0), 1)
        return x < 0.5 ? 4 * x * x * x : 1 - pow(-2 * x + 2, 3) / 2
    }
    private static func smooth(_ a: Float, _ b: Float, _ x: Float) -> Float {
        let t = min(max((x - a) / (b - a), 0), 1); return t * t * (3 - 2 * t)
    }
    private static func slerp(_ a: SIMD3<Float>, _ b: SIMD3<Float>, _ t: Float) -> SIMD3<Float> {
        let d = min(max(simd_dot(a, b), -1), 1), th = acos(d)
        if th < 1e-4 { return a }
        return simd_normalize((sin((1 - t) * th) * a + sin(t * th) * b) / sin(th))
    }

    /// Mosaïque-monde de l'intro. 27 marqueurs d'arènes, 109 lueurs de nations dans le nuanceur.
    func syncIntroGlobe(on: Bool, unit: Float, arena: Int) {
        introGlobe = on
        showNationLights = on
        guard on else { return }
        let e = min(max(unit, 0), 1)
        let inn = Self.smooth(0.02, 0.28, e)
        let out = 1 - Self.smooth(0.78, 0.98, e)
        let k = inn * out
        focusArena = max(0, arena)
        roomRise = 0
        planetAlpha = k
        veil = exp(-pow((e - 0.5) / 0.2, 2)) * 0.25 * k
        streak = 0.12 * k
        camDir = Self.dir(max(0, arena))
        camDist = 2.15 + 0.85 * sin(.pi * e)
        camTilt = 0.15 * (1 - e)
    }

    func update(dt: Float) {
        time += dt
        if introGlobe { return }
        guard let (leg, dur) = legs.first else { planetAlpha = 0; veil = 0; streak = 0; roomRise = 0; return }
        legT += dt
        let u = min(1, legT / dur), e = Self.ease(u)
        let speed = 4 * u * (1 - u) /* cloche : vitesse apparente */
        switch leg {
        case .up(let a):
            focusArena = a
            roomRise = Self.smooth(0, 0.62, e)
            planetAlpha = Self.smooth(0.44, 0.64, e)
            veil = exp(-pow((e - 0.54) / 0.085, 2))
            camDir = Self.dir(a)
            camDist = 1.45 + 1.75 * Self.smooth(0.5, 1, e)
            camTilt = 0.55 * (1 - Self.smooth(0.5, 0.95, e))
            streak = speed * (1 - planetAlpha * 0.6)
        case .down(let a):
            if legT - dt <= 0, let f = onSwitch { f(a) }
            focusArena = a
            let r = 1 - e
            roomRise = Self.smooth(0, 0.62, r)
            planetAlpha = Self.smooth(0.44, 0.64, r)
            veil = exp(-pow((r - 0.54) / 0.085, 2))
            camDir = Self.dir(a)
            camDist = 1.45 + 1.75 * Self.smooth(0.5, 1, r)
            camTilt = 0.55 * (1 - Self.smooth(0.5, 0.95, r))
            streak = speed * (1 - planetAlpha * 0.6)
        case .arc(let a, let b):
            focusArena = u < 0.5 ? a : b
            roomRise = 1; planetAlpha = 1; veil = 0
            camDir = Self.slerp(Self.dir(a), Self.dir(b), e)
            camDist = 3.2 + 1.3 * sin(.pi * e)
            camTilt = 0
            streak = speed * 0.35
            if u >= 0.5 { focusArena = b }
        case .hold(let a):
            focusArena = a
            roomRise = 1; planetAlpha = 1; veil = 0; streak = 0
            camDir = Self.dir(a); camDist = 3.2; camTilt = 0
        }
        if u >= 1 {
            legs.removeFirst(); legT = 0
            if legs.isEmpty {
                planetAlpha = 0; veil = 0; streak = 0; roomRise = 0
                let d = onDone; onDone = nil; onSwitch = nil
                d?()
            }
        }
    }

    /// Caméra de la salle : recule et monte à travers le toit, au-dessus de la ville futuriste.
    func applyRoomCamera(eye: inout [Float], tgt: inout [Float], fov: inout Float) {
        guard active, roomRise > 0 else { return }
        let r = roomRise
        var back = SIMD3<Float>(eye[0] - tgt[0], 0, eye[2] - tgt[2])
        if simd_length(back) < 0.01 { back = SIMD3(0, 0, 1) }
        back = simd_normalize(back)
        let up = 95 * pow(r, 1.6)
        eye[0] += back.x * 38 * r; eye[2] += back.z * 38 * r; eye[1] += up
        tgt[1] += up * 0.15
        tgt[0] -= back.x * 10 * r; tgt[2] -= back.z * 10 * r
        fov += 12 * r
    }

    // MARK: rendu

    func setup(device: MTLDevice) {
        guard pipe == nil else { return }
        do {
            let lib = try MetalPack.library(device: device, source: planetShader, needs: ["plVS", "plPS"], options: KrackheadM5Ceiling.compileOptions())
            let d = MTLRenderPipelineDescriptor()
            d.vertexFunction = lib.makeFunction(name: "plVS")
            d.fragmentFunction = lib.makeFunction(name: "plPS")
            RenderTarget.apply(d)
            d.colorAttachments[0].isBlendingEnabled = true
            d.colorAttachments[0].sourceRGBBlendFactor = .one
            d.colorAttachments[0].destinationRGBBlendFactor = .oneMinusSourceAlpha
            d.colorAttachments[0].sourceAlphaBlendFactor = .zero
            d.colorAttachments[0].destinationAlphaBlendFactor = .one
            pipe = try device.makeRenderPipelineState(descriptor: d)
            let ds = MTLDepthStencilDescriptor()
            ds.depthCompareFunction = .always
            ds.isDepthWriteEnabled = false
            depthOff = device.makeDepthStencilState(descriptor: ds)
            let sd = MTLSamplerDescriptor()
            sd.minFilter = .linear; sd.magFilter = .linear; sd.mipFilter = .linear
            sd.sAddressMode = .repeat; sd.tAddressMode = .clampToEdge
            sd.maxAnisotropy = GfxProfile.current.anisotropy
            sampler = device.makeSamplerState(descriptor: sd)
            ubufRing = RingBuffer(device: device, length: MemoryLayout<PlanetU>.stride, label: "planete")
            let names = GfxProfile.current.planetHiRes ? ["terre-3840.jpg", "terre-2048.jpg"] : ["terre-2048.jpg", "terre-3840.jpg"]
            search: for n in names {
                for d in AppPaths.assetDirs("planete") {
                    if let t = TextureLibrary.file(d + "/" + n) { earth = t; break search }
                }
            }
            if earth == nil { fputs("Planète : texture terre absente, continents procéduraux\n", stderr) }
            PlanetTravel.shared = self
        } catch {
            fputs("Planète : \(error)\n", stderr)
        }
    }

    func draw(_ enc: MTLRenderCommandEncoder, W: Float, H: Float, beat: Float, envMap: MTLTexture? = nil) {
        guard active || introGlobe, planetAlpha > 0.001 || veil > 0.001 || streak > 0.001,
              let pipe, let ubuf, let sampler else { return }
        /* Caméra du globe : au-dessus de l'arène, légère inclinaison vers le nord quand on est bas. */
        let n = simd_normalize(camDir)
        var north = SIMD3<Float>(0, 1, 0) - n * n.y
        if simd_length(north) < 1e-3 { north = SIMD3(1, 0, 0) }
        north = simd_normalize(north)
        let pos = n * camDist - north * camTilt * 0.6
        var fwd = simd_normalize(-pos)
        fwd = simd_normalize(fwd + north * camTilt * 0.55)
        let right = simd_normalize(simd_cross(fwd, north))
        let up = simd_cross(right, fwd)
        let sun = simd_normalize(n * 0.75 + north * 0.35 + right * 0.45)
        var u = PlanetU()
        u.cam = SIMD4(pos, tan(0.5 * 42 * .pi / 180))
        u.fwd = SIMD4(fwd, W / max(H, 1))
        u.right = SIMD4(right, time)
        u.up = SIMD4(up, planetAlpha)
        u.sun = SIMD4(sun, veil)
        u.fx = SIMD4(streak, beat, earth == nil ? 0 : 1, Float(focusArena))
        u.pad0 = showNationLights ? 109 : 0
        u.pad1 = GfxProfile.current.level == Int(PG_GFX_HARD) ? 1 : 0
        /* Marqueurs : 27 arènes ; la sélection pulse aux couleurs du drapeau (≤ 1,25 changement / s). */
        let pal = focusArena >= 0 ? PongFlagPalette.colors(focusArena) : [SIMD3<Float>(1, 0.8, 0.3)]
        let pc = pal.isEmpty ? SIMD3<Float>(1, 0.8, 0.3) : pal[Int(floor(time * 1.25)) % pal.count]
        u.pulse = SIMD4(simd_length(pc) < 0.2 ? SIMD3(1, 0.85, 0.3) : pc, 0.5 + 0.5 * sin(time * 2 * .pi * 1.4))
        withUnsafeMutableBytes(of: &u.markers) { raw in
            let m = raw.bindMemory(to: SIMD4<Float>.self)
            for i in 0..<min(Int(PG_ARENA_COUNT), 32) {
                let d = Self.dir(i)
                m[i] = SIMD4(d, i == focusArena ? 1 : 0)
            }
        }
        u.count = Int32(min(Int(PG_ARENA_COUNT), 32))
        ubuf.contents().copyMemory(from: &u, byteCount: MemoryLayout<PlanetU>.stride)
        enc.setRenderPipelineState(pipe)
        if let depthOff { enc.setDepthStencilState(depthOff) }
        enc.setCullMode(.none)
        enc.setFragmentBuffer(ubuf, offset: 0, index: 0)
        if let earth { enc.setFragmentTexture(earth, index: 0) }
        enc.setFragmentTexture(envMap ?? TextureLibrary.neutralEnv, index: 5)
        enc.setFragmentSamplerState(sampler, index: 0)
        enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 3)
    }

    /// Cartouche sur le globe : salle, région, coordonnées réelles.
    func label() -> (String, String)? {
        guard active, planetAlpha > 0.6, focusArena >= 0 else { return nil }
        var la: Float = 0, lo: Float = 0
        _ = pg_arena_geo(Int32(focusArena), &la, &lo)
        let name = String(cString: pg_arena_name(Int32(focusArena)))
        let country = String(cString: pg_arena_country(Int32(focusArena)))
        let ns = la >= 0 ? "N" : "S", ew = lo >= 0 ? "E" : "O"
        let coord = String(format: "%.2f %@ · %.2f %@", abs(la), ns, abs(lo), ew).replacingOccurrences(of: ".", with: ",")
        return ("\(name) · \(country)", coord)
    }
}

struct PlanetU {
    var cam = SIMD4<Float>()
    var fwd = SIMD4<Float>()
    var right = SIMD4<Float>()
    var up = SIMD4<Float>()
    var sun = SIMD4<Float>()
    var fx = SIMD4<Float>()
    var pulse = SIMD4<Float>()
    var markers: (SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>,
                  SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>,
                  SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>,
                  SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>, SIMD4<Float>) =
        (.zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero,
         .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero, .zero)
    var count: Int32 = 0
    var pad0: Int32 = 0, pad1: Int32 = 0, pad2: Int32 = 0
}

private let planetShader = """
#include <metal_stdlib>
using namespace metal;

static float3 plLin(float3 c, int hard) {
    if (hard > 0) return pow(max(c, float3(0.0)), float3(2.2));
    return c;
}

struct U {
    float4 cam, fwd, right, up, sun, fx, pulse;
    float4 markers[32];
    int count, p0, p1, p2;
};
struct VO { float4 pos [[position]]; float2 ndc; };
vertex VO plVS(uint vid [[vertex_id]]) {
    float2 p = float2((vid << 1) & 2, vid & 2) * 2.0 - 1.0;
    VO o; o.pos = float4(p, 0, 1); o.ndc = p; return o;
}
float h31(float3 p) { p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float n3(float3 x) {
    float3 i = floor(x), f = fract(x); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(h31(i), h31(i + float3(1,0,0)), f.x), mix(h31(i + float3(0,1,0)), h31(i + float3(1,1,0)), f.x), f.y),
               mix(mix(h31(i + float3(0,0,1)), h31(i + float3(1,0,1)), f.x), mix(h31(i + float3(0,1,1)), h31(i + float3(1,1,1)), f.x), f.y), f.z);
}
float fbm(float3 p) { float a = 0.5, s = 0.0; for (int i = 0; i < 5; i++) { s += a * n3(p); p = p * 2.03 + 11.7; a *= 0.5; } return s; }
float2 equi(float3 n) { return float2(atan2(-n.z, n.x) / 6.2831853 + 0.5, 0.5 - asin(clamp(n.y, -1.0, 1.0)) / 3.1415927); }

fragment float4 plPS(VO in [[stage_in]], constant U& u [[buffer(0)]],
                     texture2d<float> earth [[texture(0)]],
                     texture2d<float> envMap [[texture(5)]],
                     sampler sm [[sampler(0)]]) {
    float alpha = u.up.w, veil = u.sun.w, streak = u.fx.x, t = u.right.w;
    float3 ro = u.cam.xyz;
    float3 rd = normalize(u.fwd.xyz + in.ndc.x * u.cam.w * u.fwd.w * u.right.xyz + in.ndc.y * u.cam.w * u.up.xyz);
    float3 sun = u.sun.xyz;
    /* Étoiles */
    float3 sd = rd * 260.0;
    float st = h31(floor(sd));
    /* Fond, JPEG terre, constantes et marqueurs : affichage. Hard as Fuck
       (p1) linéarise chaque teinte une fois. L'océan se lit encore sur
       l'échantillon d'affichage. Léger et Moyen gardent le sRGB. */
    int hard = u.p1;
    float3 col = plLin(float3(0.004, 0.008, 0.02), hard) + plLin(float3(0.9, 0.95, 1.0), hard) * step(0.9965, st) * (0.5 + 0.5 * sin(t * 2.0 + st * 80.0));
    /* Sphère */
    float b = dot(ro, rd), c = dot(ro, ro) - 1.0, disc = b * b - c;
    float closest = length(ro - rd * b);
    if (disc > 0.0 && -b - sqrt(disc) > 0.0) {
        float3 p = ro + rd * (-b - sqrt(disc));
        float3 n = normalize(p);
        float3 alb;
        if (u.fx.z > 0.5) {
            alb = earth.sample(sm, equi(n)).rgb;
        } else {
            float land = smoothstep(0.52, 0.56, fbm(n * 2.2));
            alb = mix(float3(0.02, 0.10, 0.28), mix(float3(0.18, 0.35, 0.12), float3(0.55, 0.48, 0.32), fbm(n * 9.0)), land);
        }
        float ocean = smoothstep(0.02, 0.10, alb.b - max(alb.r, alb.g));
        alb = plLin(alb, hard);
        float dif = max(dot(n, sun), 0.0);
        float3 h = normalize(sun - rd);
        float spec = pow(max(dot(n, h), 0.0), 60.0) * ocean * 0.6;
        float3 lit = alb * (0.10 + 1.05 * dif) + spec * plLin(float3(1.0, 0.95, 0.85), hard);
        /* Côté nuit : lumières de ville procédurales sur les terres */
        float night = smoothstep(0.05, -0.15, dot(n, sun));
        float city = step(0.86, n3(n * 160.0)) * (1.0 - ocean) * night;
        lit += city * plLin(float3(1.0, 0.75, 0.4), hard) * 0.6;
        /* 109 nations : une cellule, pas 109 boucles. Seulement pendant p04 (p0 == 109). */
        if (u.p0 == 109) {
            float3 g = n * 9.5;
            float slot = h31(floor(g)) * 160.0;
            if (slot < 109.0 && ocean < 0.45) {
                float2 f = fract(g.xz) - 0.5;
                float glow = exp(-dot(f, f) * 28.0) * max(night, 0.35);
                lit += plLin(float3(0.65, 0.82, 1.0), hard) * glow * 1.35;
            }
        }
        /* Nuages légers (fbm qui dérive), ombre douce */
        float cl = smoothstep(0.55, 0.85, fbm(n * 5.0 + float3(t * 0.012, 0.0, t * 0.008)));
        lit = mix(lit, float3(1.0) * (0.15 + 0.95 * dif), cl * 0.75);
        /* Rim light atmosphérique */
        float fr = pow(1.0 - max(dot(n, -rd), 0.0), 3.0);
        lit += plLin(float3(0.30, 0.55, 1.0), hard) * fr * (0.35 + 0.9 * max(dot(n, sun) + 0.3, 0.0));
        if (u.p1 > 0) {
            float3 R = reflect(rd, n);
            float lod = mix(0.08, 0.55, 1.0 - ocean) * float(max(envMap.get_num_mip_levels(), 1u) - 1u);
            float3 env = envMap.sample(sm, equi(R), level(lod)).rgb;
            lit += env * (0.12 + 0.55 * ocean) * (0.35 + 0.65 * fr);
        }
        col = lit;
    }
    /* Halo d'atmosphère autour du disque */
    if (closest > 1.0 && dot(-ro, rd) > 0.0) {
        float g = exp(-(closest - 1.0) * 22.0);
        col += plLin(float3(0.25, 0.5, 1.0), hard) * g * 0.9;
    }
    /* Marqueurs des arènes (vraies latitudes / longitudes) */
    for (int i = 0; i < u.count; i++) {
        float3 m = u.markers[i].xyz * 1.004;
        float3 v = m - ro;
        float dist = length(v);
        v /= dist;
        /* visible si du côté de la caméra */
        if (dot(m, ro - m) <= 0.0) continue;
        if (disc > 0.0) { float tHit = -b - sqrt(max(disc, 0.0)); if (tHit > 0.0 && tHit < dist - 0.01) continue; }
        float ang = 1.0 - dot(rd, v);
        float sel = u.markers[i].w;
        float k = sel > 0.5 ? (1.0 + 1.2 * u.pulse.w) : 1.0;
        float core = exp(-ang * dist * dist * 3.0e4 / (k * k));
        float halo = exp(-ang * dist * dist * 2.0e3 / (k * k)) * (sel > 0.5 ? 0.9 : 0.35);
        float3 mc = plLin(sel > 0.5 ? u.pulse.rgb : float3(1.0, 0.82, 0.45), hard);
        col += mc * (core * 1.6 + halo);
        if (sel > 0.5) { float ring = exp(-pow((sqrt(ang) * dist * 120.0 - 2.5 - 3.0 * fract(t * 0.9)) , 2.0) * 1.5) * (1.0 - fract(t * 0.9)); col += mc * ring * 0.6; }
    }
    /* Voile de nuages au passage de l'atmosphère (fondu enchaîné) */
    float3 vp = float3(in.ndc * float2(u.fwd.w, 1.0) * 2.2, t * 0.9);
    float vn = fbm(vp + float3(0.0, t * 1.4, 0.0));
    float va = clamp(veil * (0.55 + 0.75 * vn), 0.0, 1.0);
    float3 vc = mix(plLin(float3(0.80, 0.86, 0.95), hard), float3(1.0), vn);
    /* Traînées radiales (flou de mouvement léger) */
    float r = length(in.ndc * float2(u.fwd.w, 1.0));
    float an = atan2(in.ndc.y, in.ndc.x);
    float lines = pow(n3(float3(an * 40.0, r * 3.0 - t * 18.0, 0.0)), 6.0) * smoothstep(0.25, 1.2, r);
    float3 sk = plLin(float3(0.85, 0.92, 1.0), hard) * lines * streak * 0.55;
    float3 outc = col * alpha * (1.0 - va) + vc * va + sk;
    float outa = clamp(alpha + va * (1.0 - alpha), 0.0, 1.0);
    return float4(outc, outa);
}
"""
